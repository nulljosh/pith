// The model for the small mode: slower, and the smallest files pith can make.
//
// These blocks are not sorted. The walk starts at the middle byte, goes to the
// end, then does the first half, and one model learns from all of it. Each
// byte is guessed from the ones before it, what followed them last time and the
// longest stretch that has been seen before. In text it also looks at the words
// and at the line above. In other files it looks at the place in a group of
// four, and at the record above if there are records.
//
// Integer arithmetic only, like the rest.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#include "model.hpp"

namespace pith {

// What is known at one bit in one context: how likely a 1 is, how often it was
// asked, and the last seven answers behind a leading 1. All zeros is new.
struct Note {
    uint16_t odds;  // with the top bit flipped
    uint8_t seen, past;
    int p() const { return odds ^ 0x8000; }
};

// Looked up in place of worked out, so there is nothing to branch on.
struct NoteTables {
    int32_t rate[256];
    uint8_t seen[256], shift[256], past[256][2];
    constexpr NoteTables() : rate(), seen(), shift(), past() {
        for (int i = 0; i < 256; i++) {
            rate[i] = 131072 / (2 * i + 3);
            seen[i] = uint8_t(i < 250 ? i + 1 : i);
            shift[i] = i < 4 ? 6 : 5;
            for (int bit = 0; bit < 2; bit++) {
                const int h = i ? i : 1;
                past[i][bit] = uint8_t(h & 128 ? 128 | ((h << 1 | bit) & 127) : h << 1 | bit);
            }
        }
    }
};
static constexpr NoteTables kNotes;

// The 15 bits of half a byte, in one cache line.
struct Page {
    uint16_t check;
    uint8_t used, spare;
    Note note[15];
};
static_assert(sizeof(Page) == 64, "a page is one cache line");

// Tables picked for one block, in place of two of the usual ones. A recipe says
// what its table goes by: bits 0 to 7 are the last eight bytes, the newest
// lowest, bit 8 is the place in a record (or in a group of four) and bit 9 the
// byte one record up. 0 leaves the usual table where it is.
struct Own {
    static constexpr int kCount = 2;
    static constexpr uint32_t kPlace = 1 << 8, kAbove = 1 << 9, kEnd = 1 << 10;
    uint32_t recipe[kCount] = {};
    bool any() const { return recipe[0] || recipe[1]; }
    static uint32_t context(uint32_t recipe, uint64_t past, uint32_t place, uint32_t above) {
        uint32_t h = recipe;
        for (int i = 0; i < 8; i++)
            if (recipe >> i & 1) h = (h + uint32_t(past >> (8 * i) & 255)) * 0x2F0B4C47u;
        if (recipe & kPlace) h = (h + place) * 0x2F0B4C47u;
        if (recipe & kAbove) h = (h + above) * 0x2F0B4C47u;
        return h;
    }
};

// The recipes that would help most with n bytes in records of this width, or 0
// for none, best first. Each is asked to name the next byte from what came
// after the same things before. It gains a point when it is sure and right, and
// loses one when it is sure and wrong, but only where no table already in use
// was right.
inline Own pick_tables(const uint8_t* s, size_t n, size_t width) {
    struct Guess {
        uint16_t check;
        uint8_t byte, sure;
    };
    std::vector<uint8_t> known(n);
    auto ask = [&](uint32_t recipe, bool keep) {
        std::vector<Guess> seen(65536);
        uint64_t past = 0;
        int64_t points = 0;
        for (size_t i = 0; i < n; i++) {
            const uint32_t place = uint32_t(width ? i % width : i & 3), above = width && i >= width ? s[i - width] : 0;
            uint32_t h = Own::context(recipe, past, place, above) * 0x9E3779B1u;
            h = (h ^ h >> 15) * 0x85EBCA6Bu;
            Guess& g = seen[h >> 16];
            if (g.check != uint16_t(h)) g.check = uint16_t(h), g.sure = 0;
            const bool right = g.sure > 0 && g.byte == s[i];
            if (g.sure > 1 && !known[i]) {
                points += right ? 1 : -1;
                if (keep && right) known[i] = 1;
            }
            if (right) g.sure = uint8_t(g.sure < 3 ? g.sure + 1 : 3);
            else if (g.sure > 1) g.sure--;
            else g.byte = s[i], g.sure = 1;
            past = past << 8 | s[i];
        }
        return points;
    };
    // What the usual tables go by, as far as a recipe can say it.
    for (uint32_t usual : {0x03u, 0x07u, 0x0Fu, 0x3Fu, 0x06u, 0x09u, 0x88u | Own::kPlace}) ask(usual, true);
    if (width) {
        for (uint32_t usual : {0x01u | Own::kPlace, Own::kAbove | Own::kPlace, 0x01u | Own::kAbove}) ask(usual, true);
    } else {
        ask(0x09u | Own::kPlace, true);
    }
    Own best;
    for (uint32_t& pick : best.recipe) {
        int64_t most = 0;
        for (uint32_t recipe = 1; recipe < (width ? Own::kEnd : Own::kAbove); recipe++) {
            if (ones_in(recipe) > 3) continue;  // a longer one comes up too seldom to learn from
            const int64_t points = ask(recipe, false);
            if (points > most) most = points, pick = recipe;
        }
        if (!pick) break;
        ask(pick, true);
    }
    return best;
}

struct DeepModel {
    static const int kContexts = 10;
    static const int kInputs = 32;  // three for each context, and two more
    static const int kSets = 4;     // blends, each picking its weights another way
    static const int kMostBits = 19;  // pages for each context, as a power of two. A block past 16 MiB gets one more
    static const int kMatchBits = 20;
    static const int kLongest = 400;
    static const int32_t kMostWeight = (1 << 18) - 1;  // 65536 is 1

    int bits = 10;
    Table<Page> pages[kContexts];
    Table<uint16_t> history;  // how each run of answers went on
    Table<Prob> after_last, after_match;
    Table<int32_t> weights[kSets];
    std::vector<int32_t> top;
    Corrector fix_last, fix_three;
    std::vector<uint32_t> places;
    size_t whole;                // the length of the block
    bool binary;                 // not text
    size_t width;                // of a record, or 0 for none
    Own own;                     // tables picked for this block, if it is not text
    size_t match = 0;            // the byte that followed the last time these ones came up
    int length = 0;              // how many bytes before that agree
    uint32_t after[256] = {};    // the last four bytes that came after each byte
    uint32_t above = 0;          // the byte in this place, one line or record up
    int64_t asked = 0;
    int pace = 256;              // how fast the weights move: slower as more is known
    // In text: this word so far and the one before it, hashed, the kinds of the
    // last eight bytes, four bits each, and where this line and the last began.
    uint32_t word = 0, before = 0, looks = 0;
    size_t line = 0, last_line = 0;
    // In other files: the place in a group of four and in a record, the byte
    // after `above`, and the one two records up.
    uint32_t place = 0, column = 0, beside = 0, higher = 0;

    explicit DeepModel(size_t n, bool is_binary = false, size_t record = 0, const Own& tables = Own())
        : top(256 * kSets, 65536 / kSets), fix_last(65536), fix_three(65536), places(size_t(1) << kMatchBits),
          whole(n), binary(is_binary), width(record), own(tables) {
        const int most = n > (size_t(16) << 20) ? kMostBits + 1 : kMostBits;
        while (bits < most && (size_t(2) << bits) < n) bits++;
        for (Table<Page>& t : pages) t.resize(size_t(1) << bits);
        history.resize(256 * kContexts * 256);
        after_last.resize(65536);
        after_match.resize(64);
        static const size_t sets[kSets] = {256 * 4, 256, 32 * 16, 256};
        for (int s = 0; s < kSets; s++) {
            weights[s].resize(sets[s] * kInputs);
            for (size_t i = 0; i < sets[s] * kInputs; i++) weights[s][i] = 9000;
        }
    }

    // The page for a context. If neither of two belongs to it, the one used less
    // is cleared and taken.
    Page* page(int which, uint32_t h) {
        const size_t i = slot(h);
        const uint16_t check = uint16_t(h | 1);
        Page* a = &pages[which][i];
        if (a->check != check) {
            Page* b = &pages[which][i ^ 1];
            if (b->check == check) {
                a = b;
            } else {
                if (b->used < a->used) a = b;
                else if (b->used) b->used--;
                memset(static_cast<void*>(a), 0, sizeof(Page));
                a->check = check;
            }
        }
        if (a->used < 255) a->used++;
        return a;
    }

    static int blend(const int32_t* w, const int16_t* x) {
#if defined(__SSE2__)
        __m128i sum = _mm_setzero_si128();
        for (int k = 0; k < kInputs; k += 8) {
            const __m128i a = _mm_srai_epi32(_mm_load_si128(reinterpret_cast<const __m128i*>(w + k)), 4);
            const __m128i b = _mm_srai_epi32(_mm_load_si128(reinterpret_cast<const __m128i*>(w + k + 4)), 4);
            sum = _mm_add_epi32(sum, _mm_madd_epi16(_mm_packs_epi32(a, b), _mm_load_si128(reinterpret_cast<const __m128i*>(x + k))));
        }
        sum = _mm_add_epi32(sum, _mm_shuffle_epi32(sum, 0x4E));
        sum = _mm_add_epi32(sum, _mm_shuffle_epi32(sum, 0xB1));
        return squash(_mm_cvtsi128_si32(sum) >> 12);
#elif defined(__ARM_NEON)
        int32x4_t sum = vdupq_n_s32(0);
        for (int k = 0; k < kInputs; k += 4) sum = vmlal_s16(sum, vshrn_n_s32(vld1q_s32(w + k), 4), vld1_s16(x + k));
        const int32x2_t two = vadd_s32(vget_low_s32(sum), vget_high_s32(sum));
        return squash(vget_lane_s32(vpadd_s32(two, two), 0) >> 12);
#else
        int32_t sum = 0;
        for (int k = 0; k < kInputs; k++) sum += (w[k] >> 4) * x[k];
        return squash(sum >> 12);
#endif
    }
    // Move the weights toward the inputs that were right. They stay under 4 so
    // that blend fits in 32 bits.
    static void lean(int32_t* w, const int16_t* x, int16_t err) {
#if defined(__SSE2__)
        const __m128i e = _mm_set1_epi16(err), half = _mm_set1_epi32(1 << 11);
        const __m128i most = _mm_set1_epi32(kMostWeight), least = _mm_set1_epi32(-kMostWeight);
        auto step = [&](int32_t* at, __m128i by) {
            __m128i* v = reinterpret_cast<__m128i*>(at);
            __m128i to = _mm_add_epi32(_mm_load_si128(v), _mm_srai_epi32(_mm_add_epi32(by, half), 12));
            const __m128i over = _mm_cmpgt_epi32(to, most), under = _mm_cmpgt_epi32(least, to);
            to = _mm_or_si128(_mm_andnot_si128(over, to), _mm_and_si128(over, most));
            to = _mm_or_si128(_mm_andnot_si128(under, to), _mm_and_si128(under, least));
            _mm_store_si128(v, to);
        };
        for (int k = 0; k < kInputs; k += 8) {
            const __m128i in = _mm_load_si128(reinterpret_cast<const __m128i*>(x + k));
            const __m128i low = _mm_mullo_epi16(in, e), high = _mm_mulhi_epi16(in, e);
            step(w + k, _mm_unpacklo_epi16(low, high));
            step(w + k + 4, _mm_unpackhi_epi16(low, high));
        }
#else
        for (int k = 0; k < kInputs; k++) {
            const int32_t to = w[k] + ((int32_t(x[k]) * err + (1 << 11)) >> 12);
            w[k] = to < -kMostWeight ? -kMostWeight : to > kMostWeight ? kMostWeight : to;
        }
#endif
    }

    static int kind(int c) {
        return c >= 'a' && c <= 'z' ? 1 : c >= 'A' && c <= 'Z' ? 2 : c >= '0' && c <= '9' ? 3 : c == ' ' ? 4 : c == '\n' ? 5 : c < 32 ? 6 : c >= 128 ? 7 : 8 + (c & 7);
    }

    // All that is known about a byte before its first bit is guessed.
    struct Sight {
        uint32_t h[kContexts];
        uint32_t last4;
        int likely, reach, trusted;
        size_t spot;
    };

    template <class Coder>
    void walk(Coder& c, uint8_t* b, size_t count, Progress* progress = nullptr, uint64_t unit = 4) {
        uint64_t past = 0;
        walk_part(c, b, 0, count, past, progress, unit);
    }

    // The bytes from one place to another. past is the last eight, and is kept up.
    template <class Coder>
    void walk_part(Coder& c, uint8_t* b, size_t from, size_t to, uint64_t& past, Progress* progress, uint64_t unit) {
        for (size_t i = from; i < to; i++) {
            const Sight at = look(b, i, past);
            b[i] = uint8_t(symbol(c, b[i], at));
            keep_up(b, i, past);
            if (progress && (i % 8192 == 8191 || i + 1 == to)) progress->add(unit * (i % 8192 + 1));
        }
    }

    // A packer has every byte already, and what one context knows never depends
    // on another or on the blend. So the contexts can be asked about a stretch
    // of bytes ahead of time, each on a thread of its own, and blended after.
    // The bytes written are the same as from walk.
    struct Ahead {
        size_t from = 0, count = 0;
        std::vector<Sight> sight;
        std::vector<int16_t> in[kContexts];   // three inputs for each bit
        std::vector<uint8_t> met[kContexts];  // for each half byte, whether its page was used before
    };
    static constexpr size_t kAhead = 8192;  // bytes in a stretch

    // First, in order: what is known before each byte.
    void look_ahead(Ahead& a, const uint8_t* b, size_t from, size_t count, uint64_t& past) {
        a.from = from, a.count = count;
        if (a.sight.size() < count) {
            a.sight.resize(count);
            for (int k = 0; k < kContexts; k++) a.in[k].resize(count * 8 * 3), a.met[k].resize(count * 2);
        }
        for (size_t i = 0; i < count; i++) {
            a.sight[i] = look(b, from + i, past);
            keep_up(b, from + i, past);
        }
    }

    // Then each context, all at once if there are threads for it.
    void ask_ahead(Ahead& a, const uint8_t* b, int k) {
        const size_t early = 8;  // how many bytes ahead pages are fetched
        int16_t* x = a.in[k].data();
        for (size_t i = 0; i < a.count; i++) {
            if (i + early < a.count) {
                const uint32_t h = a.sight[i + early].h[k];
                __builtin_prefetch(&pages[k][slot(stir(h, 0))]);
                __builtin_prefetch(&pages[k][slot(stir(h, 16 | b[a.from + i + early] >> 4))]);
            }
            const int sym = b[a.from + i];
            int node = 1;
            for (int half = 0; half < 2; half++) {
                Page* const p = page(k, stir(a.sight[i].h[k], half ? node : 0));
                a.met[k][i * 2 + size_t(half)] = p->used > 1;
                int leaf = 1;
                for (int j = 3; j >= 0; j--, x += 3) {
                    const int bit = sym >> (half ? j : j + 4) & 1;
                    tell(ask(p, k, node, leaf, x), bit);
                    leaf = leaf * 2 + bit;
                    node = node * 2 + bit;
                }
            }
        }
    }

    // Last, in order: blend and write.
    template <class Coder>
    void write_ahead(Coder& c, const Ahead& a, const uint8_t* b) {
        for (size_t i = 0; i < a.count; i++) {
            const Sight& at = a.sight[i];
            const int sym = b[a.from + i];
            slow_down();
            int node = 1;
            for (int half = 0; half < 2; half++) {
                int known = 0;
                for (int k = 0; k < kContexts; k++) known += a.met[k][i * 2 + size_t(half)];
                for (int j = 3; j >= 0; j--) {
                    fetch_fixes(at, node);
                    const int shift = half ? j : j + 4;
                    alignas(16) int16_t x[kInputs];
                    for (int k = 0; k < kContexts; k++) {
                        const int16_t* from = &a.in[k][(i * 8 + size_t(7 - shift)) * 3];
                        for (int v = 0; v < 3; v++) x[k * 3 + v] = from[v];
                    }
                    node = node * 2 + settle(c, sym, at, node, shift, known, x);
                }
            }
        }
    }

    // Byte i is now known: take it in.
    void keep_up(const uint8_t* b, size_t i, uint64_t& past) {
        const int now = b[i];
        uint32_t& next = after[past & 255];
        next = next << 8 | uint32_t(now);
        past = past << 8 | uint64_t(now);
        if (!binary) read_text(b, i + 1, now);
        follow(b, i + 1, past);
    }

    // Keep up with the words and the lines. n bytes are written, now is the last.
    void read_text(const uint8_t* b, size_t n, int now) {
        looks = looks << 4 | uint32_t(kind(now));
        const int low = now >= 'A' && now <= 'Z' ? now + 32 : now;
        if ((low >= 'a' && low <= 'z') || low >= 128) word = (word + uint32_t(low)) * 0x2F0B4C47u + 1;
        else if (word) before = word, word = 0;
        if (now == '\n') last_line = line, line = n;
        const size_t up = last_line + (n - line);
        above = up < line ? b[up] : 0;
    }

    // i is how many bytes are written. The first of them came from the middle.
    void find_place(const uint8_t* b, size_t i) {
        const size_t mid = whole / 2, at = i < whole - mid ? mid + i : i - (whole - mid);
        place = uint32_t(at & 3);
        if (width == 0) return;
        column = uint32_t(at % width);
        above = i >= width ? b[i - width] : 0;
        beside = i >= width ? b[i - width + 1] : 0;
        higher = i >= 2 * width ? b[i - 2 * width] : 0;
    }

    void follow(const uint8_t* b, size_t n, uint64_t past) {
        if (length && b[match] == uint8_t(past)) length++, match++;
        else length = 0;
        if (n < 8) return;
        const uint32_t h = (uint32_t(past) + uint32_t(past >> 32 & 0xFF) * 0x1000193u) * 0x9E3779B1u;
        uint32_t& place = places[h >> (32 - kMatchBits)];
        if (!length && place) {
            match = place;
            while (length < kLongest && size_t(length) < match && b[match - 1 - size_t(length)] == b[n - 1 - size_t(length)]) length++;
        }
        place = uint32_t(n);
    }

    // What is known before byte i, from the bytes written so far.
    Sight look(const uint8_t* b, size_t i, uint64_t past) {
        if (binary) find_place(b, i);
        const uint32_t last4 = uint32_t(past), last = last4 & 255;
        const uint32_t w = word * 0x2F0B4C47u, w1 = (w + before) * 0x1000193u;
        Sight at = {{
            last4 & 0xFFFF,
            last4 & 0xFFFFFF,
            last4,
            looks * 0x1000193u + last,
            (after[last] & 0xFFFFFF) * 0x2F0B4C47u + last,
            w + last,
            w1 + last,
            last4 & 0xFFFF00,
            above * 0x3D4D51CBu + (last4 & 0xFFFF) * 0x1000193u,
            (last4 * 0x2F0B4C47u + uint32_t(past >> 32 & 0xFFFF)) * 0x1000193u,
        }, last4, length ? b[match] : -1, 0, 0, 0};
        uint32_t* h = at.h;
        if (binary) {
            const uint32_t far = uint32_t(past >> 32);
            h[3] = last | place << 8 | (last4 >> 24) << 16;
            h[5] = last4 >> 8 & 0xFFFF;
            h[6] = last4 >> 24 | (far >> 24) << 8 | place << 16;
            h[7] = (last4 & 0xF0F0F0F0u) * 7 + (far & 0xF0);
            h[8] = last4 & 0xFF0000FF;
            if (width) {
                h[3] = last | column << 8;
                h[4] = above | beside << 8;
                h[8] = above | column << 8;
                h[9] = above | last << 8 | higher << 16;
            }
            if (own.recipe[0]) h[7] = Own::context(own.recipe[0], past, width ? column : place, above);
            if (own.recipe[1]) h[5] = Own::context(own.recipe[1], past, width ? column : place, above);
        }
        for (int k = 0; k < kContexts; k++) {
            h[k] = (h[k] + uint32_t(k) * 0x3C6EF372u) * 0x9E3779B1u;
            h[k] ^= h[k] >> 15;
        }
        at.reach = length < 16 ? length : length < 32 ? 16 + (length - 16) / 4 : length < kLongest ? 20 + length / 40 : 31;
        at.trusted = length < 12 ? 1 : length < 28 ? 2 : 3;
        at.spot = !binary ? (word ? 1 : 0) + 2 * (looks & 15) + 32 * (looks >> 4 & 7) : width ? column & 255 : place * 64 + (last >> 2);
        return at;
    }

    // A context and the first half of the byte, or 0 while that is not known.
    static uint32_t stir(uint32_t h, int node) {
        const uint32_t m = (h + uint32_t(node) * 0xD6E8FEB9u) * 0x85EBCA6Bu;
        return m ^ m >> 15;
    }
    size_t slot(uint32_t h) const { return (h * 0x9E3779B1u) >> (32 - bits); }

    // One more byte: the weights move slower.
    void slow_down() {
        asked += 8;
        if (asked > 32768) pace = int(std::max<int64_t>(32, (int64_t(256) << 15) / asked));
    }

    // What one context makes of the next bit: three inputs, and where they came from.
    struct Asked {
        Note* note;
        uint16_t* went;
    };
    Asked ask(Page* page, int k, int node, int leaf, int16_t* x) {
        Note& a = page->note[leaf - 1];
        uint16_t& went = history[size_t(node * kContexts + k) * 256 + a.past];
        const int v = a.p();
        x[0] = int16_t(stretch(v));
        x[1] = int16_t((v - 32768) >> kNotes.shift[a.seen]);
        x[2] = int16_t(stretch(went ^ 0x8000));
        return {&a, &went};
    }
    static void tell(const Asked& q, int bit) {
        const int goal = bit ? 65503 : 32;
        Note& a = *q.note;
        const int was = a.p(), o = *q.went ^ 0x8000;
        a.odds = uint16_t((was + (((goal - was) * kNotes.rate[a.seen]) >> 16)) ^ 0x8000);
        a.seen = kNotes.seen[a.seen];
        a.past = kNotes.past[a.past][bit];
        *q.went = uint16_t((o + ((goal - o) >> 6)) ^ 0x8000);
    }

    static size_t last_three(const Sight& at, int node) {
        const uint32_t three = (at.last4 & 0xFFFFFF) * 0x9E3779B1u;
        return ((three >> 16) ^ uint32_t(node) * 0x2F0Bu) & 0xFFFF;
    }
    void fetch_fixes(const Sight& at, int node) {
        __builtin_prefetch(&fix_last.t[((at.last4 & 255) * 256 + size_t(node)) * 33 + 16]);
        __builtin_prefetch(&fix_three.t[last_three(at, node) * 33 + 16]);
    }

    template <class Coder>
    int symbol(Coder& c, int sym, const Sight& at) {
        slow_down();
        int node = 1;
        for (int half = 0; half < 2; half++) {
            Page* page_of[kContexts];
            uint32_t mixed[kContexts];
            for (int k = 0; k < kContexts; k++) {
                mixed[k] = stir(at.h[k], half ? node : 0);
                __builtin_prefetch(&pages[k][slot(mixed[k])]);
            }
            int known = 0;
            for (int k = 0; k < kContexts; k++) {
                page_of[k] = page(k, mixed[k]);
                known += page_of[k]->used > 1;
            }
            int leaf = 1;
            for (int i = 3; i >= 0; i--) {
                fetch_fixes(at, node);
                alignas(16) int16_t x[kInputs];
                Asked from[kContexts];
                for (int k = 0; k < kContexts; k++) from[k] = ask(page_of[k], k, node, leaf, x + k * 3);
                const int bit = settle(c, sym, at, node, half ? i : i + 4, known, x);
                for (int k = 0; k < kContexts; k++) tell(from[k], bit);
                leaf = leaf * 2 + bit;
                node = node * 2 + bit;
            }
        }
        return node - 256;
    }

    // Blend what the contexts said, with two more inputs, write or read the bit
    // and learn from it. known is how many of the contexts had been here before.
    template <class Coder>
    int settle(Coder& c, int sym, const Sight& at, int node, int shift, int known, int16_t* x) {
        const uint32_t last = at.last4 & 255;
        const bool matching = at.likely >= 0 && ((at.likely | 256) >> (shift + 1)) == node;
        Prob& plain = after_last[last * 256 + size_t(node)];
        x[30] = int16_t(stretch(plain.p()));
        Prob* follows = matching ? &after_match[size_t(at.reach * 2 + (at.likely >> shift & 1))] : nullptr;
        x[31] = follows ? int16_t(stretch(follows->p())) : int16_t(0);

        int32_t* use[kSets] = {
            &weights[0][size_t(node + 256 * (matching ? at.trusted : 0)) * kInputs],
            &weights[1][at.spot * kInputs],
            &weights[2][size_t((matching ? at.reach : 0) * 16 + known) * kInputs],
            &weights[3][size_t(shift * 32 + int(last >> 3)) * kInputs],
        };
        int p[kSets], s[kSets];
        int32_t* t = &top[size_t(node) * kSets];
        int64_t sum = 0;
        for (int j = 0; j < kSets; j++) {
            p[j] = blend(use[j], x);
            s[j] = stretch(p[j]);
            sum += int64_t(t[j]) * s[j];
        }
        const int all = squash(int(sum >> 16));
        const int q = (fix_last.refine(all, last * 256 + size_t(node)) + fix_three.refine(all, last_three(at, node))) / 2;
        const int bit = c.code(sym >> shift & 1, uint32_t(q));

        const int target = bit << 16;
        for (int j = 0; j < kSets; j++) {
            if (abs(target - p[j]) >= 200) lean(use[j], x, int16_t(((target - p[j]) * pace) >> 10));
            t[j] += (s[j] * ((target - all) >> 2)) >> 15;
        }
        fix_last.learn(bit);
        fix_three.learn(bit);
        plain.update(bit);
        if (follows) follows->update(bit);
        return bit;
    }
};

}  // namespace pith
