// Files that are packed already, by deflate: PNG pictures, and ZIP files, which
// is what a Word, Excel or PowerPoint file is. Deflate leaves nothing to guess
// from, so its streams are undone here and what was inside is packed instead.
//
// The file has to come back byte for byte, so the choices the first packer made
// must come back too. Nearly all of them follow from zlib's own method at one
// of its nine levels. So: make the choice zlib would make at every step, and
// write down only where the stream differs. Any packer can be followed that
// way. One that is nothing like zlib is left as it was.
//
// Four streams come out, each packed like a block of its own: the bytes that
// were not deflated, what was inside, how it was cut up, and the wrong guesses.
//
// Nothing here throws. A web page has no way to catch it, and most of what
// looks like a stream while packing is not one.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "mesh.hpp"

namespace pith {
namespace opened {

const size_t kMostPlain = size_t(32) << 20;  // the most that is taken out of one block
const size_t kLeastPacked = 256;             // a shorter stream is not worth opening
const size_t kBetween = 12;                  // from one IDAT chunk's data to the next: check, length and name
const size_t kSample = 16384;                // tokens looked at to pick a level

enum Stream { kRest, kPlain, kRecipe, kMisses, kStreams };

using mesh::put_count;

// ---- bits, lowest first --------------------------------------------------

struct BitIn {
    const uint8_t* p;
    size_t size;  // in bits
    size_t at = 0;
    bool bad = false;
    BitIn(const uint8_t* from, size_t bits) : p(from), size(bits) {}
    uint32_t get(int k) {
        if (size_t(k) > size - at) bad = true;
        if (bad) return 0;
        uint32_t v = 0;
        for (int i = 0; i < k; i++, at++) v |= uint32_t(p[at >> 3] >> (at & 7) & 1) << i;
        return v;
    }
    uint32_t to_byte() { return get(int((8 - (at & 7)) & 7)); }
};

struct BitOut {
    std::vector<uint8_t> b;
    size_t bits = 0;
    void put(uint32_t v, int k) {
        for (int i = 0; i < k; i++, bits++) {
            if ((bits & 7) == 0) b.push_back(0);
            b[bits >> 3] = uint8_t(b[bits >> 3] | (v >> i & 1) << (bits & 7));
        }
    }
};

// Numbers written by put_count.
struct Counts {
    const uint8_t* p;
    const uint8_t* end;
    bool bad = false;
    explicit Counts(const std::vector<uint8_t>& v) : p(v.data()), end(v.data() + v.size()) {}
    uint32_t get() {
        uint32_t v = 0;
        for (int shift = 0; shift < 35 && p != end; shift += 7) {
            const uint8_t b = *p++;
            v |= uint32_t(b & 0x7F) << shift;
            if (!(b & 0x80)) return v;
        }
        bad = true;
        return 0;
    }
};

// ---- deflate's codes -----------------------------------------------------

const int kLits = 286, kDists = 30, kLens = 19, kEnd = 256;
const size_t kMostHead = 8192;  // bits. No real one is longer

static constexpr uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static constexpr uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static constexpr uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static constexpr uint8_t kLenOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

inline int len_code(uint32_t len) {
    int c = 28;
    while (kLenBase[c] > len) c--;
    return c;
}
inline int dist_code(uint32_t dist) {
    int c = 29;
    while (kDistBase[c] > dist) c--;
    return c;
}

// One step of a stream: a byte as it is (len 1), or len bytes from dist back.
struct Token {
    uint16_t len = 0, dist = 0;
    bool operator==(const Token& o) const { return len == o.len && dist == o.dist; }
};

// The lengths of the codes in a block, for literals and for distances.
struct Lengths {
    uint8_t lit[288] = {}, dist[32] = {};
    void fixed() {
        for (int i = 0; i < 288; i++) lit[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        for (int i = 0; i < 32; i++) dist[i] = 5;
    }
};

struct ReadCode {
    uint16_t count[16] = {}, symbol[288] = {};
    // False if there are more codes than bits to tell them apart.
    bool build(const uint8_t* len, int n) {
        for (int i = 0; i < n; i++) count[len[i]]++;
        int left = 1;
        uint16_t at[16] = {};
        for (int b = 1; b < 16; b++) {
            left = left * 2 - count[b];
            if (left < 0) return false;
            if (b < 15) at[b + 1] = uint16_t(at[b] + count[b]);
        }
        for (int i = 0; i < n; i++)
            if (len[i]) symbol[at[len[i]]++] = uint16_t(i);
        return true;
    }
    // -1 if there is no such code.
    int read(BitIn& in) const {
        int code = 0, first = 0, index = 0;
        for (int b = 1; b < 16; b++) {
            code |= int(in.get(1));
            if (in.bad) return -1;
            if (code - first < count[b]) return symbol[index + code - first];
            index += count[b];
            first = (first + count[b]) * 2;
            code *= 2;
        }
        return -1;
    }
};

struct WriteCode {
    uint16_t code[288] = {};
    const uint8_t* len;
    WriteCode(const uint8_t* lengths, int n) : len(lengths) {
        uint32_t count[16] = {}, next[16] = {};
        for (int i = 0; i < n; i++) count[len[i]]++;
        count[0] = 0;
        for (int b = 1; b < 16; b++) next[b] = (next[b - 1] + count[b - 1]) * 2;
        for (int i = 0; i < n; i++) {
            uint32_t c = len[i] ? next[len[i]]++ : 0;
            for (int b = 0; b < len[i]; b++, c >>= 1) code[i] = uint16_t(code[i] << 1 | (c & 1));
        }
    }
    bool put(BitOut& out, int symbol) const {
        out.put(code[symbol], len[symbol]);
        return len[symbol] != 0;
    }
};

// The code lengths at the head of a block.
inline bool read_head(BitIn& in, Lengths& to) {
    const int lits = int(in.get(5)) + 257, dists = int(in.get(5)) + 1, lens = int(in.get(4)) + 4;
    if (in.bad || lits > kLits || dists > kDists) return false;
    uint8_t len[kLens] = {}, all[kLits + kDists] = {};
    for (int i = 0; i < lens; i++) len[kLenOrder[i]] = uint8_t(in.get(3));
    ReadCode code;
    if (in.bad || !code.build(len, kLens)) return false;
    for (int i = 0; i < lits + dists;) {
        const int s = code.read(in);
        if (s < 0 || (s == 16 && i == 0)) return false;
        if (s < 16) {
            all[i++] = uint8_t(s);
            continue;
        }
        const uint8_t again = s == 16 ? all[i - 1] : 0;
        int times = s == 16 ? 3 + int(in.get(2)) : s == 17 ? 3 + int(in.get(3)) : 11 + int(in.get(7));
        if (in.bad || times > lits + dists - i) return false;
        while (times-- > 0) all[i++] = again;
    }
    memcpy(to.lit, all, size_t(lits));
    memcpy(to.dist, all + lits, size_t(dists));
    return to.lit[kEnd] != 0;
}

// ---- the code lengths zlib would pick ------------------------------------

// zlib's build_tree and gen_bitlen. Ties are settled by the order of its heap,
// so this has to go through the same moves. Gives back the last symbol used.
inline int tree_lengths(const uint32_t* counts, int n, int longest, uint8_t* len) {
    const int kSize = 2 * kLits + 1;
    uint32_t freq[kSize] = {};
    int heap[kSize + 1] = {}, depth[kSize] = {}, dad[kSize] = {}, bits[kSize] = {};
    int in_heap = 0, top = kSize, last = -1;
    for (int i = 0; i < n; i++) {
        len[i] = 0;
        freq[i] = counts[i];
        if (freq[i]) heap[++in_heap] = last = i;
    }
    while (in_heap < 2) {  // zlib always has two codes
        const int node = last < 2 ? ++last : 0;
        heap[++in_heap] = node;
        freq[node] = 1;
    }
    auto smaller = [&](int a, int b) { return freq[a] < freq[b] || (freq[a] == freq[b] && depth[a] <= depth[b]); };
    auto sink = [&](int k) {
        const int v = heap[k];
        for (int j = k * 2; j <= in_heap; j *= 2) {
            if (j < in_heap && smaller(heap[j + 1], heap[j])) j++;
            if (smaller(v, heap[j])) break;
            heap[k] = heap[j];
            k = j;
        }
        heap[k] = v;
    };
    for (int k = in_heap / 2; k >= 1; k--) sink(k);
    int node = n;
    do {
        const int a = heap[1];
        heap[1] = heap[in_heap--];
        sink(1);
        const int b = heap[1];
        heap[--top] = a;
        heap[--top] = b;
        freq[node] = freq[a] + freq[b];
        depth[node] = std::max(depth[a], depth[b]) + 1;
        dad[a] = dad[b] = node;
        heap[1] = node++;
        sink(1);
    } while (in_heap >= 2);
    heap[--top] = heap[1];

    int count[16] = {}, over = 0, h = top + 1;
    for (; h < kSize; h++) {  // the root has length 0
        const int i = heap[h];
        bits[i] = bits[dad[i]] + 1;
        if (bits[i] > longest) bits[i] = longest, over++;
        if (i < n) count[bits[i]]++;
    }
    if (over > 0) {
        do {
            int b = longest - 1;
            while (count[b] == 0) b--;
            count[b]--;
            count[b + 1] += 2;
            count[longest]--;
            over -= 2;
        } while (over > 0);
        for (int b = longest; b > 0; b--)
            for (int k = count[b]; k > 0;) {
                const int i = heap[--h];
                if (i >= n) continue;
                bits[i] = b;
                k--;
            }
    }
    for (int i = 0; i <= last; i++) len[i] = uint8_t(freq[i] ? bits[i] : 0);
    return last;
}

// The lengths as zlib writes them: a symbol, plus 32 times its extra bits.
inline void put_runs(const uint8_t* len, int last, std::vector<uint16_t>& out) {
    int before = -1, count = 0;
    int most = len[0] ? 7 : 138, least = len[0] ? 4 : 3;
    for (int i = 0; i <= last; i++) {
        const int now = len[i], next = i < last ? len[i + 1] : -1;
        if (++count < most && now == next) continue;
        if (count < least) {
            for (; count > 0; count--) out.push_back(uint16_t(now));
        } else if (now != 0) {
            if (now != before) out.push_back(uint16_t(now)), count--;
            out.push_back(uint16_t(16 + 32 * (count - 3)));
        } else if (count <= 10) {
            out.push_back(uint16_t(17 + 32 * (count - 3)));
        } else {
            out.push_back(uint16_t(18 + 32 * (count - 11)));
        }
        count = 0, before = now;
        most = next == 0 ? 138 : now == next ? 6 : 7;
        least = next == 0 || now == next ? 3 : 4;
    }
}

// How often each symbol comes up in a block.
struct Freqs {
    uint32_t lit[kLits] = {}, dist[kDists] = {};
    Freqs() { lit[kEnd] = 1; }
    void add(Token t, uint8_t byte) {
        if (t.len == 1) {
            lit[byte]++;
        } else {
            lit[257 + len_code(t.len)]++;
            dist[dist_code(t.dist)]++;
        }
    }
};

inline BitOut zlib_head(const Freqs& f) {
    uint8_t lit[kLits], dist[kDists], len[kLens];
    const int lits = tree_lengths(f.lit, kLits, 15, lit), dists = tree_lengths(f.dist, kDists, 15, dist);
    std::vector<uint16_t> runs;
    put_runs(lit, lits, runs);
    put_runs(dist, dists, runs);
    uint32_t freq[kLens] = {};
    for (uint16_t r : runs) freq[r & 31]++;
    tree_lengths(freq, kLens, 7, len);
    int lens = kLens - 1;
    while (lens > 3 && len[kLenOrder[lens]] == 0) lens--;
    BitOut out;
    out.put(uint32_t(lits - 256), 5);
    out.put(uint32_t(dists), 5);
    out.put(uint32_t(lens - 3), 4);
    for (int i = 0; i <= lens; i++) out.put(len[kLenOrder[i]], 3);
    const WriteCode code(len, kLens);
    for (uint16_t r : runs) {
        const int s = r & 31;
        code.put(out, s);
        out.put(uint32_t(r >> 5), s == 16 ? 2 : s == 17 ? 3 : s == 18 ? 7 : 0);
    }
    return out;
}

// ---- the matches zlib would pick -----------------------------------------

struct Level {
    int good, lazy, nice, chain;
};
static constexpr Level kLevels[10] = {{0, 0, 0, 0}, {4, 4, 8, 4}, {4, 5, 16, 8}, {4, 6, 32, 32}, {4, 4, 16, 16}, {8, 16, 32, 32}, {8, 16, 128, 128}, {8, 32, 128, 256}, {32, 128, 258, 1024}, {32, 258, 258, 4096}};

// How a stream was made: zlib's level, plus these.
const uint32_t kFiltered = 16;  // the setting libpng uses for photos
const uint32_t kWide = 32;      // more memory, the setting Python's picture library uses
inline bool known_way(uint32_t way) { return way < 64 && (way & 15) >= 1 && (way & 15) <= 9; }

// Goes through the bytes the way zlib does, and says what it would do next.
struct Guesser {
    static const size_t kWindow = 32768, kReach = kWindow - 262;
    const uint8_t* s;
    const size_t n;
    const Level level;
    const bool slow, filtered;
    const int shift;
    std::vector<uint32_t> head, prev;  // places with the same three bytes. As in zlib, 0 means none
    size_t at = 0, entered = 0;
    Token now, next;     // the matches here and one byte on
    bool known = false;  // whether now is up to date

    Guesser(const uint8_t* from, size_t size, uint32_t way)
        : s(from), n(size), level(kLevels[way & 15]), slow((way & 15) > 3), filtered((way & kFiltered) != 0), shift(way & kWide ? 6 : 5),
          head(way & kWide ? 65536 : 32768), prev(kWindow) {}

    void enter(size_t p) {
        for (; entered <= p; entered++) {
            uint32_t& before = prev[entered % kWindow];
            before = 0;
            if (entered + 3 > n) continue;
            const uint8_t* b = s + entered;
            uint32_t& h = head[(uint32_t(b[0]) << 2 * shift ^ uint32_t(b[1]) << shift ^ b[2]) & (head.size() - 1)];
            before = h;
            h = uint32_t(entered);
        }
    }

    // The best match at p that is longer than `best`, or one of length 0.
    Token search(size_t p, int best) {
        Token found;
        enter(p);
        const int left = int(std::min<size_t>(n - p, 258));
        if (best >= left) return found;
        const int nice = std::min(level.nice, left);
        int chain = best >= level.good ? level.chain >> 2 : level.chain;
        size_t reach = kReach;
        for (size_t q = prev[p % kWindow]; q != 0 && chain > 0 && p - q <= reach; q = prev[q % kWindow], chain--) {
            reach = kReach - 1;  // only the first may be as far as that
            const uint8_t *a = s + p, *b = s + q;
            if (a[best] != b[best]) continue;
            int len = 0;
            while (len < left && a[len] == b[len]) len++;
            if (len <= best) continue;
            best = len;
            found.len = uint16_t(len), found.dist = uint16_t(p - q);
            if (len >= nice) break;
        }
        if (slow && found.len <= 5 && (filtered || (found.len == 3 && found.dist > 4096))) return Token();
        return found;
    }

    // Only while at < n.
    Token guess() {
        if (!known) now = search(at, 2);
        known = true;
        next = Token();
        if (slow && now.len < level.lazy) next = search(at + 1, std::max<int>(now.len, 2));
        if (now.len >= 3 && next.len <= now.len) return now;
        Token one;
        one.len = 1;
        return one;
    }

    // What the stream did, and whether that was the guess.
    void take(Token t, bool right) {
        at += t.len;
        known = slow && right && t.len == 1;
        if (known) now = next;
        if (!slow && t.len > level.lazy) entered = std::max(entered, at);  // zlib does not look inside these
    }
    void skip(size_t count) {
        at += count;
        known = false;
    }
};

// ---- taking streams out --------------------------------------------------

struct Block {
    uint32_t type = 0;
    bool last = false;
    size_t count = 0;                // tokens, or bytes if they are stored
    size_t head = 0, head_bits = 0;  // where its code lengths are
};

struct Parsed {
    std::vector<Token> tokens;
    std::vector<Block> blocks;
    size_t used = 0;  // bytes
};

// Undo the stream at p, adding at most room bytes to plain. False if it is not
// one, does not end, or was written in a way that no packer uses.
inline bool read_stream(const uint8_t* p, size_t n, size_t room, std::vector<uint8_t>& plain, Parsed& out) {
    BitIn in(p, n * 8);
    const size_t from = plain.size();
    for (bool last = false; !last;) {
        Block b;
        b.last = last = in.get(1) != 0;
        b.type = in.get(2);
        if (in.bad || b.type == 3) return false;
        if (b.type == 0) {
            if (in.to_byte() != 0) return false;
            b.count = in.get(16);
            const uint32_t check = in.get(16);
            if (in.bad || check != (b.count ^ 0xFFFF) || b.count > (in.size - in.at) / 8 || b.count > room - (plain.size() - from)) return false;
            const uint8_t* raw = p + in.at / 8;
            plain.insert(plain.end(), raw, raw + b.count);
            in.at += 8 * b.count;
            out.blocks.push_back(b);
            continue;
        }
        Lengths lengths;
        b.head = in.at;
        if (b.type == 1) lengths.fixed();
        else if (!read_head(in, lengths)) return false;
        b.head_bits = in.at - b.head;
        ReadCode lit, dist;
        if (!lit.build(lengths.lit, 288) || !dist.build(lengths.dist, 32)) return false;
        for (;; b.count++) {
            const int s = lit.read(in);
            if (s < 0 || s >= kLits) return false;
            if (s == kEnd) break;
            const size_t done = plain.size() - from;
            Token t;
            t.len = 1;
            if (s < kEnd) {
                if (done >= room) return false;
                plain.push_back(uint8_t(s));
            } else {
                const uint32_t len = kLenBase[s - 257] + in.get(kLenExtra[s - 257]);
                const int d = dist.read(in);
                if (d < 0 || d >= kDists || (len == 258 && s != 285)) return false;
                const uint32_t back = kDistBase[d] + in.get(kDistExtra[d]);
                if (in.bad || back > done || len > room - done) return false;
                for (uint32_t k = 0; k < len; k++) {
                    const uint8_t c = plain[plain.size() - back];
                    plain.push_back(c);
                }
                t.len = uint16_t(len), t.dist = uint16_t(back);
            }
            out.tokens.push_back(t);
        }
        out.blocks.push_back(b);
    }
    if (in.to_byte() != 0) return false;
    out.used = in.at / 8;
    return true;
}

// Wrong guesses in the first kSample tokens, giving up at `most`.
inline size_t count_misses(const uint8_t* s, size_t n, const Parsed& one, uint32_t way, size_t most) {
    Guesser g(s, n, way);
    size_t t = 0, misses = 0;
    for (const Block& b : one.blocks) {
        if (b.type == 0) {
            g.skip(b.count);
            continue;
        }
        for (size_t i = 0; i < b.count; i++, t++) {
            if (t == kSample || misses >= most) return misses;
            const bool right = g.guess() == one.tokens[t];
            misses += !right;
            g.take(one.tokens[t], right);
        }
    }
    return misses;
}

// The way that guesses best, trying the last one first: a ZIP is mostly made
// one way. False if none does well enough to be worth it.
inline bool pick_way(const uint8_t* s, size_t n, const Parsed& one, uint32_t& way) {
    const uint32_t before = way;
    size_t least = count_misses(s, n, one, before, size_t(-1));
    for (uint32_t wide : {uint32_t(0), kWide})
        for (uint32_t level = 1; level <= 9; level++)
            for (uint32_t kind : {uint32_t(0), kFiltered}) {
                const uint32_t other = level | kind | wide;
                if (least == 0) return true;
                if (other == before || (kind && level <= 3)) continue;
                const size_t misses = count_misses(s, n, one, other, least);
                if (misses < least) least = misses, way = other;
            }
    return least * 4 <= std::min(one.tokens.size(), kSample);
}

// Write down how the stream at body was made, given what was inside.
inline void put_recipe(const uint8_t* s, size_t n, const uint8_t* body, const Parsed& one, uint32_t way, std::vector<uint8_t>& recipe,
                       std::vector<uint8_t>& misses) {
    put_count(recipe, way);
    Guesser g(s, n, way);
    size_t t = 0;
    uint32_t right = 0;  // in a row
    for (const Block& b : one.blocks) {
        const uint32_t kind = b.type | (b.last ? 4 : 0);
        if (b.type == 0) {
            put_count(recipe, kind);
            put_count(recipe, uint32_t(b.count));
            g.skip(b.count);
            continue;
        }
        Freqs freqs;
        for (size_t i = 0; i < b.count; i++, t++) {
            const Token want = one.tokens[t];
            const bool hit = g.guess() == want;
            freqs.add(want, s[g.at]);
            if (hit) {
                right++;
            } else {
                put_count(misses, right);
                put_count(misses, want.len);
                if (want.len > 1) put_count(misses, want.dist);
                right = 0;
            }
            g.take(want, hit);
        }
        BitIn was(body, b.head + b.head_bits);
        was.at = b.head;
        bool same = false;
        if (b.type == 2) {
            const BitOut head = zlib_head(freqs);
            same = head.bits == b.head_bits;
            for (size_t k = 0; k < head.bits && same; k++) same = was.get(1) == uint32_t(head.b[k >> 3] >> (k & 7) & 1);
        }
        put_count(recipe, kind | (same ? 8 : 0));
        put_count(recipe, uint32_t(b.count));
        if (b.type == 1 || same) continue;
        was.at = b.head;
        put_count(recipe, uint32_t(b.head_bits));
        for (size_t k = 0; k < b.head_bits; k += 8) recipe.push_back(uint8_t(was.get(int(std::min<size_t>(8, b.head_bits - k)))));
    }
    put_count(misses, right);
}

struct Piece {
    size_t at, len;
};

inline bool starts_png(const uint8_t* s, size_t n) { return n >= 8 && memcmp(s, "\x89PNG\r\n\x1a\n", 8) == 0; }
inline bool starts_zip(const uint8_t* s, size_t n) { return n >= 4 && memcmp(s, "PK\3\4", 4) == 0; }

// Where the deflated bytes of the PNG at `at` are: in its IDAT chunks, after
// two bytes that say how they were packed.
inline std::vector<Piece> png_pieces(const uint8_t* s, size_t n, size_t at) {
    std::vector<Piece> out;
    at += 8;
    while (n - at > kBetween) {
        const uint8_t* c = s + at;
        const size_t len = size_t(c[0]) << 24 | size_t(c[1]) << 16 | size_t(c[2]) << 8 | c[3], left = n - at - 8;
        const bool data = memcmp(c + 4, "IDAT", 4) == 0;
        if (data ? len == 0 : !out.empty()) break;
        if (data) {
            const size_t skip = out.empty() ? 2 : 0, have = std::min(len, left);
            if (have <= skip || (skip && (c[8] & 15) != 8)) break;
            out.push_back({at + 8 + skip, have - skip});
        }
        if (len + 4 > left) break;
        at += kBetween + len;
    }
    return out;
}

// The same for the file in a ZIP whose header is at `at`. Its size may not be
// in the header, but the stream knows where it ends.
inline std::vector<Piece> zip_pieces(const uint8_t* s, size_t n, size_t at) {
    std::vector<Piece> out;
    if (n - at < 30) return out;
    const uint8_t* h = s + at;
    const size_t body = 30 + (size_t(h[26]) | size_t(h[27]) << 8) + (size_t(h[28]) | size_t(h[29]) << 8);
    const bool locked = h[6] & 1, deflated = h[8] == 8 && h[9] == 0;
    if (!locked && deflated && body < n - at) out.push_back({at + body, n - at - body});
    return out;
}

// Take a block apart. False if there is nothing in it to open.
inline bool take_out(const uint8_t* s, size_t n, std::vector<uint8_t> (&out)[kStreams]) {
    size_t pos = 0;  // everything before it is dealt with
    uint32_t way = 6;
    for (size_t i = 0; i < n;) {
        const bool png = s[i] == 0x89 && starts_png(s + i, n - i);
        if (!png && !(s[i] == 'P' && starts_zip(s + i, n - i))) {
            i++;
            continue;
        }
        std::vector<Piece> pieces = png ? png_pieces(s, n, i) : zip_pieces(s, n, i);
        i += 4;
        if (pieces.empty()) continue;
        std::vector<uint8_t> joined;
        const uint8_t* body = s + pieces[0].at;
        size_t size = pieces[0].len;
        if (pieces.size() > 1) {
            for (const Piece& p : pieces) joined.insert(joined.end(), s + p.at, s + p.at + p.len);
            body = joined.data(), size = joined.size();
        }
        const size_t before = out[kPlain].size();
        Parsed one;
        uint32_t made = way;
        if (!read_stream(body, size, kMostPlain - before, out[kPlain], one) || one.used < kLeastPacked ||
            !pick_way(out[kPlain].data() + before, out[kPlain].size() - before, one, made)) {
            out[kPlain].resize(before);
            continue;
        }
        way = made;
        size_t count = 0;
        for (size_t left = one.used; left > 0; count++) {
            pieces[count].len = std::min(pieces[count].len, left);
            left -= pieces[count].len;
        }
        put_count(out[kRecipe], uint32_t(pieces[0].at - pos));
        put_count(out[kRecipe], uint32_t(count));
        for (size_t k = 0; k < count; k++) {
            put_count(out[kRecipe], uint32_t(pieces[k].len));
            out[kRest].insert(out[kRest].end(), s + pos, s + pieces[k].at);
            pos = pieces[k].at + pieces[k].len;
        }
        const size_t inside = out[kPlain].size() - before;
        put_count(out[kRecipe], uint32_t(inside));
        put_recipe(out[kPlain].data() + before, inside, body, one, way, out[kRecipe], out[kMisses]);
        i = pos;
    }
    out[kRest].insert(out[kRest].end(), s + pos, s + n);
    return !out[kRecipe].empty() && out[kRecipe].size() <= n && out[kMisses].size() <= n;
}

// The most each stream can be, for a block of n bytes.
inline size_t most(int stream, size_t n) { return stream == kPlain ? kMostPlain : n; }

// ---- putting them back ---------------------------------------------------

// Make the stream again from what was inside. False if the recipe is damaged,
// or if it would come to more than `room` bytes.
inline bool write_stream(Counts& recipe, Counts& misses, const uint8_t* s, size_t n, size_t room, BitOut& out) {
    const uint32_t way = recipe.get();
    if (recipe.bad || !known_way(way)) return false;
    Guesser g(s, n, way);
    uint32_t right = misses.get();
    std::vector<Token> tokens;
    for (bool last = false; !last;) {
        const uint32_t kind = recipe.get(), type = kind & 3, count = recipe.get();
        if (recipe.bad || misses.bad || kind > 15 || type == 3 || count > n - g.at || out.b.size() > room) return false;
        last = (kind & 4) != 0;
        out.put(last, 1);
        out.put(type, 2);
        if (type == 0) {
            if (count > 0xFFFF) return false;
            out.put(0, int((8 - (out.bits & 7)) & 7));
            out.put(count, 16);
            out.put(count ^ 0xFFFF, 16);
            for (uint32_t k = 0; k < count; k++) out.put(s[g.at + k], 8);
            g.skip(count);
            continue;
        }
        const size_t from = g.at;
        Freqs freqs;
        tokens.clear();
        for (uint32_t i = 0; i < count; i++) {
            if (g.at >= n) return false;
            Token t = g.guess();
            const bool hit = right > 0;
            if (hit) {
                right--;
            } else {
                const uint32_t len = misses.get(), dist = len > 1 ? misses.get() : 0;
                right = misses.get();
                if (misses.bad || len == 0 || len == 2 || len > 258 || len > n - g.at) return false;
                if (len > 1 && (dist == 0 || dist > Guesser::kWindow || dist > g.at)) return false;
                t.len = uint16_t(len), t.dist = uint16_t(dist);
            }
            freqs.add(t, s[g.at]);
            tokens.push_back(t);
            g.take(t, hit);
        }
        Lengths lengths;
        if (type == 1) {
            lengths.fixed();
        } else {
            BitOut head;
            if (kind & 8) {
                head = zlib_head(freqs);
            } else {
                const uint32_t bits = recipe.get();
                if (recipe.bad || bits > kMostHead || (bits + 7) / 8 > size_t(recipe.end - recipe.p)) return false;
                for (uint32_t k = 0; k < bits; k += 8) head.put(*recipe.p++, int(std::min<uint32_t>(8, bits - k)));
            }
            BitIn in(head.b.data(), head.bits);
            if (!read_head(in, lengths) || in.at != head.bits) return false;
            for (size_t k = 0; k < head.bits; k++) out.put(uint32_t(head.b[k >> 3] >> (k & 7) & 1), 1);
        }
        const WriteCode lit(lengths.lit, 288), dist(lengths.dist, 32);
        size_t at = from;
        for (const Token& t : tokens) {
            if (t.len == 1) {
                if (!lit.put(out, s[at])) return false;
            } else {
                const int l = len_code(t.len), d = dist_code(t.dist);
                if (!lit.put(out, 257 + l)) return false;
                out.put(uint32_t(t.len - kLenBase[l]), kLenExtra[l]);
                if (!dist.put(out, d)) return false;
                out.put(uint32_t(t.dist - kDistBase[d]), kDistExtra[d]);
            }
            at += t.len;
        }
        if (!lit.put(out, kEnd)) return false;
    }
    return right == 0 && g.at == n;
}

// Put a block of n bytes back together. The streams may say anything: check
// all of it. False if they are damaged.
inline bool put_back(const std::vector<uint8_t> (&in)[kStreams], size_t n, std::vector<uint8_t>& out) {
    out.assign(n, uint8_t(0));
    Counts recipe(in[kRecipe]), misses(in[kMisses]);
    size_t pos = 0, rest = 0, plain = 0;
    auto keep = [&](size_t bytes) {
        if (bytes > n - pos || bytes > in[kRest].size() - rest) return false;
        if (bytes) memcpy(out.data() + pos, in[kRest].data() + rest, bytes);
        pos += bytes, rest += bytes;
        return true;
    };
    while (recipe.p != recipe.end) {
        const size_t gap = recipe.get(), count = recipe.get();
        if (recipe.bad || count == 0 || count > size_t(recipe.end - recipe.p)) return false;
        std::vector<size_t> pieces(count);
        size_t total = 0;
        for (size_t& p : pieces) {
            p = recipe.get();
            if (recipe.bad || p == 0 || p > n - total) return false;
            total += p;
        }
        const size_t inside = recipe.get();
        if (recipe.bad || total < kLeastPacked || inside > in[kPlain].size() - plain) return false;
        BitOut body;
        if (!write_stream(recipe, misses, in[kPlain].data() + plain, inside, total, body) || body.b.size() != total) return false;
        plain += inside;
        if (!keep(gap)) return false;
        const uint8_t* from = body.b.data();
        for (size_t k = 0; k < count; k++) {
            if ((k > 0 && !keep(kBetween)) || pieces[k] > n - pos) return false;
            memcpy(out.data() + pos, from, pieces[k]);
            pos += pieces[k], from += pieces[k];
        }
    }
    return keep(n - pos) && rest == in[kRest].size() && plain == in[kPlain].size() && misses.p == misses.end;
}

}  // namespace opened
}  // namespace pith
