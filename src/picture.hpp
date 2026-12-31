// Pictures. Each pixel is guessed from the ones around it, and only how far the
// guess was off is written, with pith's coder. It is all whole-number math, so a
// file packed on one machine opens on any other.
//
// The guess starts as a blend of simple ones (the pixel above, the one to the
// left, the slope between them and so on), trusting whichever has been closest
// nearby. Two short sets of weights that keep learning then correct it, and so
// does the average miss seen before in places that looked the same. Green is
// coded first; red and blue are coded as how far they are from it.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>
#if defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#include "coder.hpp"

namespace pith {
namespace picture {

// Guesses and values carry 3 binary places.
const int kGuesses = 13;   // simple guesses that are blended
const int kPad = 4;        // room kept beside each row
const int kMissCap = 2047;  // how far off a simple guess can count as being

// The curve from "how strongly yes" (in 1/256ths, -2048 to 2047) to the chance
// of a yes out of 65536, and back.
struct Curve {
    int16_t back[4096];
    static int up(int x) {
        static const int32_t kPoint[33] = {22,    36,    60,    98,    162,   267,   439,   720,   1179,  1921,  3108,
                                           4971,  7812,  11955, 17625, 24743, 32768, 40793, 47911, 53581, 57724, 60565,
                                           62428, 63615, 64357, 64816, 65097, 65269, 65374, 65438, 65476, 65500, 65514};
        x = std::max(-2048, std::min(2047, x)) + 2048;
        const int i = x >> 7, f = x & 127;
        return (kPoint[i] * (128 - f) + kPoint[i + 1] * f + 64) >> 7;
    }
    Curve() {
        int at = 0;
        for (int x = -2047; x <= 2047; x++) {
            const int to = up(x) >> 4;
            for (; at <= to && at < 4096; at++) back[at] = int16_t(x);
        }
        for (; at < 4096; at++) back[at] = 2047;
    }
};

inline const Curve& curve() {
    static const Curve c;
    return c;
}

// A chance that moves toward what it sees, quickly at first and slowly later.
struct Odds {
    uint16_t p = 32768, n = 0;
};

const int kSettled = 250;  // after this many the steps stop getting smaller

struct Steps {
    int32_t of[kSettled + 1];
    Steps() {
        for (int n = 0; n <= kSettled; n++) of[n] = 655360 / (10 * n + 16);
    }
};

// A whole number near zero, one yes or no at a time. Nine descriptions of the
// neighbourhood each keep their own chances, and a small learned mix of the nine
// is what goes to the coder.
struct Number {
    static const int kNodes = 96, kSets = 9, kMixes = 24, kLong = 9;
    static const int kInputs = kSets + 1;  // the descriptions, and one that never changes
    static const int32_t kHeaviest = 1 << 22;  // 65536 is 1
    static size_t size_of(int s) {  // how many cases each description tells apart
        static const size_t kSize[kSets] = {24, 256, 256, 2187, 2187, 128 * 24, 256 * 16, 512, 768};
        return kSize[s];
    }

    std::vector<Odds> table[kSets];
    std::vector<int32_t> weight;
    uint32_t at[kSets] = {};
    uint32_t mix = 0;
    const Curve& shape = curve();
    Steps steps;

    Number() : weight(size_t(kMixes) * kNodes * kInputs, 13107) {
        for (int s = 0; s < kSets; s++) table[s].resize(size_of(s) * kNodes);
    }
    void forget() {  // as if new
        for (auto& t : table) std::fill(t.begin(), t.end(), Odds{});
        std::fill(weight.begin(), weight.end(), 13107);
        std::fill(at, at + kSets, 0u);
        mix = 0;
    }

    // Each weight times its input, added up: eight together where the chip can,
    // then the rest one by one.
    static int64_t blend(const int32_t* w, const int16_t* x) {
        int64_t dot = 0;
        int s = 0;
#if defined(__SSE2__)
        // SSE2 only multiplies 16 bits at a time, so a weight goes in as its low
        // 15 bits and what is above them.
        const __m128i in = _mm_loadu_si128(reinterpret_cast<const __m128i*>(x)), bottom = _mm_set1_epi32(0x7FFF);
        const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(w));
        const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(w + 4));
        auto total = [](__m128i v) {
            v = _mm_add_epi32(v, _mm_shuffle_epi32(v, 0x4E));
            return _mm_cvtsi128_si32(_mm_add_epi32(v, _mm_shuffle_epi32(v, 0xB1)));
        };
        const int low = total(_mm_madd_epi16(_mm_packs_epi32(_mm_and_si128(a, bottom), _mm_and_si128(b, bottom)), in));
        const int high = total(_mm_madd_epi16(_mm_packs_epi32(_mm_srai_epi32(a, 15), _mm_srai_epi32(b, 15)), in));
        dot = int64_t(high) * 32768 + low;
        s = 8;
#elif defined(__ARM_NEON)
        int64x2_t sum = vdupq_n_s64(0);
        for (; s < 8; s += 4) {
            const int32x4_t in = vmovl_s16(vld1_s16(x + s)), v = vld1q_s32(w + s);
            sum = vmlal_s32(sum, vget_low_s32(v), vget_low_s32(in));
            sum = vmlal_s32(sum, vget_high_s32(v), vget_high_s32(in));
        }
        dot = vgetq_lane_s64(sum, 0) + vgetq_lane_s64(sum, 1);
#endif
        for (; s < kInputs; s++) dot += int64_t(w[s]) * x[s];
        return dot;
    }
    // Move the weights toward the inputs that were right. An input is within
    // 2047 of 0 and a miss within 65535, so five times both fits in 32 bits.
    static void lean(int32_t* w, const int16_t* x, int32_t miss) {
        int s = 0;
#if defined(__SSE2__)
        // The miss has 17 bits, so this is 10x * (miss >> 1) + 5x * (miss & 1).
        const __m128i in = _mm_loadu_si128(reinterpret_cast<const __m128i*>(x));
        const __m128i five = _mm_mullo_epi16(in, _mm_set1_epi16(5)), ten = _mm_add_epi16(five, five);
        const __m128i by = _mm_set1_epi32(((miss >> 1) & 0xFFFF) | (miss & 1) << 16), half = _mm_set1_epi32(1 << 17);
        const __m128i most = _mm_set1_epi32(kHeaviest), least = _mm_set1_epi32(-kHeaviest);
        auto step = [&](int32_t* at, __m128i pairs) {
            __m128i* v = reinterpret_cast<__m128i*>(at);
            __m128i to = _mm_add_epi32(_mm_loadu_si128(v), _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(pairs, by), half), 18));
            const __m128i over = _mm_cmpgt_epi32(to, most), under = _mm_cmpgt_epi32(least, to);
            to = _mm_or_si128(_mm_andnot_si128(over, to), _mm_and_si128(over, most));
            to = _mm_or_si128(_mm_andnot_si128(under, to), _mm_and_si128(under, least));
            _mm_storeu_si128(v, to);
        };
        step(w, _mm_unpacklo_epi16(ten, five));
        step(w + 4, _mm_unpackhi_epi16(ten, five));
        s = 8;
#elif defined(__ARM_NEON)
        const int32x4_t most = vdupq_n_s32(kHeaviest), least = vdupq_n_s32(-kHeaviest);
        for (; s < 8; s += 4) {
            const int32x4_t by = vrshrq_n_s32(vmulq_n_s32(vmovl_s16(vld1_s16(x + s)), miss * 5), 18);  // rounds as the others do
            vst1q_s32(w + s, vmaxq_s32(least, vminq_s32(most, vaddq_s32(vld1q_s32(w + s), by))));
        }
#endif
        for (; s < kInputs; s++) {
            const int32_t to = w[s] + ((miss * 5 * x[s] + (1 << 17)) >> 18);
            w[s] = to < -kHeaviest ? -kHeaviest : to > kHeaviest ? kHeaviest : to;
        }
    }

    template <class C>
    int bit(C& coder, int b, int node) {
        Odds* k[kSets];
        int16_t x[kInputs];
        int32_t* w = &weight[(size_t(mix) * kNodes + node) * kInputs];
        for (int s = 0; s < kSets; s++) {
            k[s] = &table[s][size_t(at[s]) * kNodes + node];
            x[s] = shape.back[k[s]->p >> 4];
        }
        x[kSets] = 77;
        const int p = Curve::up(int(std::max<int64_t>(-2048, std::min<int64_t>(2047, blend(w, x) >> 16))));
        b = coder.code(b, uint32_t(std::min(65503, std::max(32, p))));
        lean(w, x, (b << 16) - p);
        for (int s = 0; s < kSets; s++) {
            Odds& o = *k[s];
            const int target = b ? 65535 : 0;
            o.p = uint16_t(o.p + ((int64_t(target - o.p) * steps.of[o.n]) >> 16));
            if (o.n < kSettled) o.n++;
        }
        return b;
    }

    // Writes v, or reads a number when coder is a decoder and v is 0.
    template <class C>
    int32_t code(C& coder, int32_t v) {
        if (bit(coder, v == 0, 0)) return 0;
        const int below = bit(coder, v < 0, 1);
        const uint32_t m = v ? uint32_t(std::abs(v)) - 1 : 0;
        int length = 0;
        while (length < kLong && m >> length) length++;
        int told = 0;
        while (told < kLong && bit(coder, told < length, 2 + told)) told++;
        uint32_t got = told ? 1 : 0;
        for (int i = told - 2, k = 0, node = 1; i >= 0; i--, k++) {
            int b = m >> i & 1;
            if (k < 3) {
                b = bit(coder, b, 16 + told * 8 + node - 1);
                node = node * 2 + b;
            } else {
                b = coder.code(b, 32768);
            }
            got = got * 2 + uint32_t(b);
        }
        const int32_t a = int32_t(got) + 1;
        return below ? -a : a;
    }
};

// Least mean squares: after each guess the weights move toward what would have
// been right.
template <int Max, int Rate>
struct Learner {
    int32_t w[Max] = {}, h[Max] = {};
    int n = 0;
    int64_t energy = 0;

    void add(int32_t v) {
        h[n++] = v;
        energy += int64_t(v) * v;
    }
    void start() { n = 0, energy = 0; }
    int32_t guess() const {
        int64_t sum = 0;
        for (int i = 0; i < n; i++) sum += int64_t(w[i]) * h[i];
        return int32_t(std::max<int64_t>(-65535, std::min<int64_t>(65535, (sum + 32768) >> 16)));
    }
    void learn(int32_t miss) {
        const int64_t g = int64_t(miss) * Rate * 65536 / (4096 + energy);
        for (int i = 0; i < n; i++) {
            const int64_t v = w[i] + ((g * h[i] + 32768) >> 16);
            w[i] = int32_t(std::max<int64_t>(-(1 << 22), std::min<int64_t>(1 << 22, v)));
        }
    }
};

// What is kept of one channel: three rows of each thing, this one and two above.
struct Plane {
    std::vector<int32_t> value[3], miss[3], size[3], off[3];  // off: of each simple guess
    Number numbers;
    Learner<24, 700> near;  // the pixels around
    Learner<8, 1800> after;  // the misses around
    int32_t base = 0;

    void open(size_t width) {
        for (int r = 0; r < 3; r++) {
            value[r].assign(width + 2 * kPad, 0);
            miss[r].assign(width + 2 * kPad, 0);
            size[r].assign(width + 2 * kPad, 0);
            off[r].assign((width + 2 * kPad) * kGuesses, 0);
        }
    }
    void turn() {
        std::swap(value[2], value[1]), std::swap(value[1], value[0]);
        std::swap(miss[2], miss[1]), std::swap(miss[1], miss[0]);
        std::swap(size[2], size[1]), std::swap(size[1], size[0]);
        std::swap(off[2], off[1]), std::swap(off[1], off[0]);
    }
};

// The tables are large and a file can hold many small pictures, so one walk
// hands them to the next to be wiped rather than made again.
using Planes = std::vector<std::unique_ptr<Plane>>;

// How big a miss, in 16 steps.
inline int step(int v) {
    v = v / 6 + 1;
    int top = 0;
    while (v >> (top + 1)) top++;
    return std::min(15, top * 2 + (top ? v >> (top - 1) & 1 : 0));
}

// How big a slope and which way, in 9 steps.
inline int slope(int v) {
    v /= 8;
    const int a = std::abs(v);
    const int m = a == 0 ? 0 : a <= 2 ? 1 : a <= 6 ? 2 : a <= 16 ? 3 : 4;
    return 4 + (v < 0 ? -m : m);
}

struct Blend {
    uint64_t trust[6 * kMissCap + 5];
    Blend() {
        trust[0] = 0;
        for (uint64_t e = 1; e < 6 * kMissCap + 5; e++) trust[e] = (uint64_t(1) << 40) / e / e + 1;
    }
};

// One walk over a picture `width` wide and `rows` high, of 1, 3 or 4 bytes to a
// pixel, each row `stride` bytes after the last. Packing, `in` holds it and
// `out` is null; unpacking, `out` takes it and `in` is null.
// tick is told the bytes done, now and then. `kept` saves making the tables anew.
template <class C, class Tick>
void walk(C& coder, const uint8_t* in, uint8_t* out, size_t width, size_t rows, size_t channels, size_t stride, Tick tick,
          Planes* kept = nullptr) {
    static const int kByte[4] = {1, 0, 2, 3};  // green first
    static const int kAround[12][2] = {{0, -1}, {-1, 0}, {-1, -1}, {1, -1}, {0, -2}, {-2, 0},
                                       {1, -2}, {-1, -2}, {-2, -1}, {2, -1}, {2, -2}, {-3, 0}};
    static const Blend blend;
    Planes own_planes;
    Planes& planes = kept ? *kept : own_planes;
    // A walk before this one may have left more planes than this picture has
    // channels, with rows of another width. Only the first `channels` are touched.
    for (size_t c = 0; c < std::min(planes.size(), channels); c++) {
        Plane& p = *planes[c];
        p.numbers.forget(), p.near = {}, p.after = {}, p.base = 0;
    }
    while (planes.size() < channels) planes.emplace_back(new Plane);
    for (size_t c = 0; c < channels; c++) planes[c]->open(width);
    std::vector<int32_t> bias(channels * 4096, 0), seen(channels * 4096, 0);
    const int w = int(width);

    for (size_t y = 0; y < rows; y++) {
        for (size_t c = 0; c < channels; c++) {
            Plane* const p = planes[c].get();
            p->turn();
            const int32_t first = y ? p->value[1][kPad] : 0;
            for (int i = 0; i < kPad; i++) p->value[0][i] = first;
        }
        if (y == 1)
            for (size_t c = 0; c < channels; c++) planes[c]->value[2] = planes[c]->value[1];
        for (int x = 0; x < w; x++) {
            const int i = x + kPad;
            int pixel[4] = {};
            for (int c = 0; c < int(channels); c++) {
                Plane& own = *planes[c];
                int32_t* cur = own.value[0].data();
                int32_t* up = own.value[1].data();
                int32_t* up2 = own.value[2].data();
                if (!y) {
                    // No rows above yet: act as if they all held the pixel to the left.
                    for (int k = i - 1; k <= i + 2; k++) up[k] = up2[k] = cur[i - 1];
                }
                const int N = up[i], W = x || !y ? cur[i - 1] : N;
                const int NW = up[i - 1], NE = up[i + 1];
                const int WW = cur[i - 2], NN = up2[i], NNE = up2[i + 1], NNW = up2[i - 1];
                const int guesses[kGuesses] = {W + NE - N, N,      W,          W + N - NW,     NE,
                                               N + NE - NNE, W + N - NW, (W + NE) / 2, NW, N + NW - NNW,
                                               2 * N - NN, 2 * W - WW, NE + NE - NNE};

                const int32_t* left = &own.off[0][size_t(i - 1) * kGuesses];
                const int32_t* left2 = &own.off[0][size_t(i - 2) * kGuesses];
                const int32_t* above = &own.off[1][size_t(i) * kGuesses];
                const int32_t* aboveLeft = &own.off[1][size_t(i - 1) * kGuesses];
                const int32_t* aboveRight = &own.off[1][size_t(i + 1) * kGuesses];
                const int32_t* above2 = &own.off[2][size_t(i) * kGuesses];
                uint64_t sum = 0, total = 0;
                int best = 1 << 30;
                for (int k = 0; k < kGuesses; k++) {
                    const uint64_t t = blend.trust[4 + left[k] + left2[k] + above[k] + aboveLeft[k] + aboveRight[k] + above2[k]];
                    sum += t * uint64_t(int64_t(guesses[k]) + 32768);
                    total += t;
                    best = std::min(best, left[k] + above[k] + aboveRight[k]);
                }
                own.base = int32_t(sum / total) - 32768;
                const int base = own.base;

                auto at = [&](const Plane& q, int k) {
                    const int dx = kAround[k][0], dy = kAround[k][1];
                    return q.value[-dy][size_t(i + dx)];
                };
                own.near.start();
                for (int k = 0; k < 12; k++) own.near.add(at(own, k) - base);
                for (int o = 0; o < c; o++) {
                    const Plane& q = *planes[o];
                    own.near.add(q.value[0][i] - q.base);
                    for (int k = 0; k < 2; k++) own.near.add(q.value[0][i] - at(q, k) + at(own, k) - base);
                }
                own.near.add(32);
                const int p1 = own.near.guess();

                const int32_t* m0 = own.miss[0].data();
                const int32_t* m1 = own.miss[1].data();
                own.after.start();
                own.after.add(m0[i - 1]);
                own.after.add(m1[i]);
                own.after.add(m1[i - 1]);
                own.after.add(m1[i + 1]);
                own.after.add(c ? planes[0]->miss[0][i] : 0);
                own.after.add(c >= 2 ? planes[1]->miss[0][i] : 0);
                own.after.add(m0[i - 2]);
                own.after.add(own.miss[2][i]);
                const int p2 = own.after.guess();
                int p = base + p1 + p2;

                // How rough it is here.
                const int eW = own.size[0][i - 1], eN = own.size[1][i];
                const int eNW = own.size[1][i - 1], eNE = own.size[1][i + 1];
                int rough = 2 * eW + 2 * eN + eNW + eNE;
                const int e0 = c ? planes[0]->size[0][i] : 0;
                const int e1 = c >= 2 ? planes[c - 1]->size[0][i] : 0;
                if (c) rough = (rough + 3 * e0 + 3 * e1) * 6 / (c >= 2 ? 12 : 9);
                int ctx;
                {
                    const int v = rough / 6 + 2;
                    int top = 1;
                    while (v >> (top + 1)) top++;
                    ctx = std::min(23, (top - 1) * 2 + (v >> (top - 1) & 1));
                }
                const int shape = (N > p) | (W > p) << 1 | (NW > p) << 2 | (NE > p) << 3 | (NN > p) << 4 | (WW > p) << 5 |
                                  (2 * N - NN > p) << 6 | (2 * W - WW > p) << 7;
                const size_t b = size_t(c) * 4096 + size_t(shape) * 16 + size_t(std::min(15, ctx));
                if (seen[b]) p += bias[b] / seen[b];
                const bool apart = channels >= 3 && (c == 1 || c == 2);  // coded as a difference
                p = std::max(apart ? -255 * 8 : 0, std::min(255 * 8, p));
                const int guess = (p + 4) >> 3;

                Number& n = own.numbers;
                n.at[0] = uint32_t(ctx);
                n.at[1] = uint32_t(step(eN) * 16 + step(eW));
                n.at[2] = uint32_t(c ? step(e0) * 16 + (c >= 2 ? step(e1) : planes[0]->miss[0][i] > 8 ? 2 : planes[0]->miss[0][i] < -8 ? 1 : 0)
                                     : step(best / 3) * 16 + step((eNW + eNE) / 2));
                const int before = c ? planes[c == 2 ? 1 : 0]->miss[0][i] : x ? m0[i - 1] : 0;
                n.at[3] = uint32_t(slope(W - NW) * 81 + slope(N - NW) * 9 + slope(N - NE) + 729 * (ctx / 8));
                n.at[4] = uint32_t(slope(p - N) * 81 + slope(p - W) * 9 + slope(before) + 729 * (ctx / 8));
                n.at[5] = uint32_t(std::max(0, std::min(127, (p >> 5) + 64)) * 24 + ctx);
                n.at[6] = uint32_t(shape * 16 + std::min(15, ctx));
                // The guess itself, and the byte it stands for: many pictures use
                // some values far more than the ones beside them.
                n.at[7] = uint32_t(guess + 256);
                n.at[8] = uint32_t(std::max(0, std::min(767, guess + (apart ? pixel[0] : 0) + 256)));
                n.mix = uint32_t(ctx);

                const size_t where = y * stride + size_t(x) * channels + size_t(channels == 1 ? 0 : kByte[c]);
                int value = 0, d = 0;
                if (in) {
                    value = in[where];
                    if (apart) value -= pixel[0];
                    d = value - guess;
                }
                d = n.code(coder, d);
                if (!in) {
                    value = guess + d;
                    const int byte = apart ? value + pixel[0] : value;
                    if (byte < 0 || byte > 255) throw std::runtime_error("corrupt block");
                    out[where] = uint8_t(byte);
                }
                pixel[c] = value;

                const int32_t real = value * 8;
                own.near.learn(real - base - p1);
                own.after.learn(real - base - p1 - p2);
                bias[b] += real - p;
                if (++seen[b] >= 40) bias[b] /= 2, seen[b] /= 2;
                cur[i] = real;
                for (int k = 0; k < kGuesses; k++) own.off[0][size_t(i) * kGuesses + k] = std::min(kMissCap, std::abs(guesses[k] - real));
                own.miss[0][i] = real - (base + p1 + p2);
                own.size[0][i] = std::abs(real - p);
            }
        }
        for (size_t c = 0; c < channels; c++) {
            Plane* const p = planes[c].get();
            for (int i = 0; i < kPad; i++) {
                p->value[0][size_t(i)] = p->value[0][kPad];
                p->value[0][size_t(w + kPad + i)] = p->value[0][size_t(w + kPad - 1)];
            }
        }
        tick(width * channels);
    }
}

// A stretch of pixels in a block: how far it starts after the last one ended,
// and its shape. Each row is stride bytes, the last of them perhaps unused.
struct Run {
    size_t gap, width, rows, channels, stride;
};

const size_t kLeast = 16384;  // bytes: a smaller stretch is left as it is
const size_t kWidest = 65535;

inline uint32_t le16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
inline uint32_t le32(const uint8_t* p) { return le16(p) | le16(p + 2) << 16; }

// Finds the pixels of the BMP, PPM and PGM pictures in a stream, one block
// after another. One too tall for its block carries on into the next.
struct Finder {
    size_t left = 0;  // rows still to come
    size_t width = 0, channels = 0, stride = 0;
    size_t skip = 0;  // bytes of a row the last block cut in two

    std::vector<Run> find(const uint8_t* s, size_t n) {
        std::vector<Run> runs;
        size_t end = 0;  // of the last run
        size_t p = 0;
        if (left) {
            if (skip >= n) {
                skip -= n;
                return runs;
            }
            p = take(runs, end, s, skip, n);
        }
        while (!left && p + 16 < n) {
            size_t start = 0;
            if (s[p] == 'B' && s[p + 1] == 'M') start = bmp(s + p, n - p);
            else if (s[p] == 'P' && (s[p + 1] == '5' || s[p + 1] == '6')) start = pnm(s + p, n - p);
            if (start) p = take(runs, end, s, p + start, n);
            else p++;
        }
        return runs;
    }

   private:
    // The rows from `from` on that fit in this block. Returns where they end.
    size_t take(std::vector<Run>& runs, size_t& end, const uint8_t* s, size_t from, size_t n) {
        size_t rows = std::min(left, (n - from) / stride);
        // A picture cut short would take what follows it for its own rows, so one
        // that runs past the block ends where another begins.
        if (rows < left) {
            const size_t other = next_header(s, from, n);
            if (other < n) rows = left = std::min(rows, (other - from) / stride);
        }
        if (rows * width * channels >= kLeast) {
            runs.push_back({from - end, width, rows, channels, stride});
            end = from + rows * stride;
        }
        left -= rows;
        skip = 0;
        const size_t at = from + rows * stride;
        if (!left) return at;
        if (at < n) left--, skip = stride - (n - at);
        return n;
    }

    // Where the next picture that can be read starts, or n.
    size_t next_header(const uint8_t* s, size_t from, size_t n) {
        const Finder now = *this;  // reading a header changes these
        size_t p = from;
        for (; p + 16 < n; p++)
            if ((s[p] == 'B' && s[p + 1] == 'M' && bmp(s + p, n - p)) ||
                (s[p] == 'P' && (s[p + 1] == '5' || s[p + 1] == '6') && pnm(s + p, n - p)))
                break;
        *this = now;
        return p + 16 < n ? p : n;
    }

    // Where the pixels start in a BMP that starts here, or 0 if it is not one
    // that can be read.
    size_t bmp(const uint8_t* s, size_t n) {
        if (n < 54 || le32(s + 6) != 0) return 0;
        const size_t off = le32(s + 10), head = le32(s + 14);
        if (head != 40 && head != 52 && head != 56 && head != 108 && head != 124) return 0;
        const int64_t w = int32_t(le32(s + 18)), h = int32_t(le32(s + 22));
        const uint32_t bits = le16(s + 28);
        if (le16(s + 26) != 1 || (bits != 24 && bits != 32) || le32(s + 30) != 0) return 0;
        if (w < 1 || w > int64_t(kWidest) || h == 0 || h > int64_t(kWidest) || h < -int64_t(kWidest)) return 0;
        if (off < 14 + head || off > 65536 || off >= n) return 0;
        width = size_t(w), channels = bits / 8, stride = (width * bits + 31) / 32 * 4;
        left = size_t(h < 0 ? -h : h);
        return off;
    }

    // The same for a binary PPM or PGM.
    size_t pnm(const uint8_t* s, size_t n) {
        const size_t many = s[1] == '6' ? 3 : 1;
        size_t at = 2, value[3];
        auto space = [](uint8_t c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; };
        n = std::min<size_t>(n, 512);
        for (size_t& v : value) {
            if (at >= n || !space(s[at])) return 0;
            while (at < n && (space(s[at]) || s[at] == '#')) {
                if (s[at] == '#')
                    while (at < n && s[at] != '\n') at++;
                else at++;
            }
            v = 0;
            size_t digits = 0;
            for (; at < n && s[at] >= '0' && s[at] <= '9' && digits < 6; at++, digits++) v = v * 10 + size_t(s[at] - '0');
            if (!digits) return 0;
        }
        if (at >= n || !space(s[at]) || value[0] < 1 || value[0] > kWidest || value[1] < 1 || value[1] > kWidest || value[2] != 255) return 0;
        width = value[0], channels = many, stride = width * many;
        left = value[1];
        return at + 1;
    }
};

}  // namespace picture
}  // namespace pith
