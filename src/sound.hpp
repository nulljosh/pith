// 16-bit sound. Each sample is guessed from the ones before it, and only how far
// the guess was off is written, with pith's coder. Unpacking is all whole-number
// math, so a file packed on one machine opens on any other.
//
// The guess is made in steps, each working on what the one before it missed: a
// fixed set of weights sent with every 4096 frames, then short sets that keep
// learning as they go. A second channel also learns from the first.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "coder.hpp"

namespace pith {
namespace sound {

const int kOrder = 8;
const size_t kSpan = 4096;  // frames that share one set of weights
const int32_t kHeaviest = 1 << 18;  // a fixed weight, to 12 binary places
const int kChannels = 8;    // the most there can be
const int kFine = 4;  // guesses and misses carry this many binary places
const int32_t kReach = 65535 << kFine;

inline int32_t clip(int64_t v, int32_t limit) {
    return int32_t(std::max<int64_t>(-limit, std::min<int64_t>(limit, v)));
}

// Sample i of little-endian 16-bit bytes.
inline int32_t sample(const uint8_t* s, size_t i) { return int16_t(uint16_t(s[2 * i] | s[2 * i + 1] << 8)); }

// A number near zero, one yes or no at a time. How big the last few were picks
// which odds to use.
struct Number {
    static const int kContexts = 80, kBits = 20;  // nothing coded here is longer
    uint16_t zero[kContexts], sign[kContexts], size[kContexts][32], low[kContexts][kBits + 1][3];
    int32_t mean = 16 << 8;

    Number() {
        for (int c = 0; c < kContexts; c++) {
            zero[c] = sign[c] = 32768;
            for (auto& p : size[c]) p = 32768;
            for (auto& three : low[c])
                for (auto& p : three) p = 32768;
        }
    }

    template <class C>
    static int bit(C& coder, uint16_t& p, int b, int rate) {
        b = coder.code(b, uint32_t(std::min(65503, std::max(32, int(p)))));
        if (b) p = uint16_t(p + ((65535 - p) >> rate));
        else p = uint16_t(p - (p >> rate));
        return b;
    }

    // Writes v, or reads a number when coder is a decoder and v means nothing.
    template <class C>
    int32_t code(C& coder, int32_t v) {
        const uint32_t level = uint32_t(mean >> 4) + 16;
        int top = 4;
        while (level >> (top + 1)) top++;
        const int c = std::min(kContexts - 1, (top - 4) * 4 + int((level >> (top - 2)) & 3));
        uint32_t a = uint32_t(std::abs(v));
        int32_t out = 0;
        if (!bit(coder, zero[c], a == 0, 6)) {
            const int below = bit(coder, sign[c], v < 0, 6);
            const uint32_t m = a - 1;
            int length = 0;
            while (length < kBits && m >> length) length++;
            int node = 1;
            for (int i = 4; i >= 0; i--) node = node * 2 + bit(coder, size[c][node], length >> i & 1, 6);
            length = node - 32;
            if (length > kBits) throw std::runtime_error("corrupt block");
            uint32_t got = length ? 1 : 0;
            for (int i = length - 2, k = 0; i >= 0; i--, k++) {
                const int b = m >> i & 1;
                if (k == 0) got = got * 2 + uint32_t(bit(coder, low[c][length][0], b, 6));
                else if (k == 1) got = got * 2 + uint32_t(bit(coder, low[c][length][1 + (got & 1)], b, 6));
                else got = got * 2 + uint32_t(coder.code(b, 32768));
            }
            out = int32_t(got) + 1;
            a = uint32_t(out);
            if (below) out = -out;
        } else {
            a = 0;
        }
        mean += (int32_t(std::min<uint32_t>(a, 65535) << 8) - mean) >> 4;
        return out;
    }
};

// Least mean squares: after each guess the weights move toward what would have
// been right.
template <int N, int Rate>
struct Learner {
    int32_t w[N] = {}, h[2 * N] = {};
    int64_t energy = 0;
    int pos = 0;

    int32_t guess() const {
        int64_t sum = 0;
        for (int i = 0; i < N; i++) sum += int64_t(w[i]) * h[pos + i];
        return clip((sum + 32768) >> 16, kReach);
    }
    void learn(int32_t miss) {
        const int64_t g = int64_t(miss) * Rate * 65536 / ((16 << 2 * kFine) + energy);
        for (int i = 0; i < N; i++) w[i] = clip(w[i] + ((g * h[pos + i] + 32768) >> 16), 1 << 22);
    }
    void push(int32_t v) {
        pos = pos ? pos - 1 : N - 1;
        energy += int64_t(v) * v - int64_t(h[pos]) * h[pos];
        h[pos] = h[pos + N] = v;
    }
};

struct Channel {
    int32_t coef[kOrder] = {}, past[2 * kOrder] = {};
    int pos = 0;
    Learner<16, 130> beside;  // what the channel before this one just missed
    Learner<32, 1600> far;
    Learner<16, 2500> near;
    int32_t p1 = 0, p0 = 0, p2 = 0, p3 = 0, missed = 0;

    // other is the channel before, already done for this frame, or null.
    int32_t guess(const Channel* other) {
        int64_t sum = 0;
        for (int i = 0; i < kOrder; i++) sum += int64_t(coef[i]) * past[pos + i];
        p1 = clip(sum >> (12 - kFine), 32767 << kFine);
        p0 = 0;
        if (other) {
            beside.push(other->missed);
            p0 = beside.guess();
        }
        p2 = far.guess(), p3 = near.guess();
        return clip((int64_t(p1) + p0 + p2 + p3 + (1 << (kFine - 1))) >> kFine, 32767);
    }

    void learn(int32_t x, bool paired) {
        missed = x * (1 << kFine) - p1;
        if (paired) beside.learn(clip(int64_t(missed) - p0, kReach));
        const int32_t r2 = clip(int64_t(missed) - p0, kReach);
        far.learn(clip(int64_t(r2) - p2, kReach)), far.push(r2);
        const int32_t r3 = clip(int64_t(r2) - p2, kReach);
        near.learn(clip(int64_t(r3) - p3, kReach)), near.push(r3);
        pos = pos ? pos - 1 : kOrder - 1;
        past[pos] = past[pos + kOrder] = x;
    }
};

// The fixed weights for n frames of one channel, to 12 binary places. Only the
// packer does this, so it may use fractions, but no fused ones: every machine
// should write the same bytes.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("fp-contract=off")))
#endif
inline void fit(const uint8_t* s, size_t n, size_t channels, size_t channel, int32_t* coef) {
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif
    std::vector<int64_t> x(n);
    for (size_t i = 0; i < n; i++) {
        const int64_t t = int64_t(2 * i + 1) - int64_t(n);
        const int64_t window = 32768 - t * t * 32768 / int64_t(n * n);  // a parabola
        x[i] = sample(s, i * channels + channel) * window / 32768;
    }
    double r[kOrder + 1], a[kOrder + 1] = {}, was[kOrder + 1];
    for (size_t k = 0; k <= kOrder; k++) {
        int64_t sum = 0;
        for (size_t i = k; i < n; i++) sum += x[i] * x[i - k];
        r[k] = double(sum);
    }
    std::fill(coef, coef + kOrder, 0);
    if (r[0] <= 0) return;
    double err = r[0] * 1.0000001;
    for (int i = 1; i <= kOrder; i++) {
        double acc = r[i];
        for (int j = 1; j < i; j++) acc -= a[j] * r[i - j];
        const double k = acc / err;
        std::copy(a, a + kOrder + 1, was);
        a[i] = k;
        for (int j = 1; j < i; j++) a[j] = was[j] - k * was[i - j];
        err *= 1 - k * k;
        if (!(err > 0)) break;
    }
    for (int i = 0; i < kOrder; i++) {
        const double v = a[i + 1] * 4096;
        coef[i] = v >= kHeaviest ? kHeaviest : v <= -kHeaviest ? -kHeaviest : int32_t(v < 0 ? v - 0.5 : v + 0.5);
    }
}

// True if much of this has been heard before byte for byte, a loop say: sorting
// finds that, and guessing sample by sample does not. Spots are picked by what
// is in them, so a repeat is picked in the same places. Silence does not count.
inline bool repeats(const uint8_t* s, size_t n) {
    std::vector<uint64_t> spots;
    uint32_t roll = 0;  // of the last 32 bytes
    for (size_t i = 0; i < n; i++) {
        roll = (roll << 1) + (uint32_t(s[i]) + 1) * 0x9E3779B1u;
        if (i < 63 || roll >> 22) continue;
        uint64_t h = 0xCBF29CE484222325u;
        bool still = true;
        for (size_t k = i - 63; k <= i; k++) {
            h = (h ^ s[k]) * 0x100000001B3u;
            still = still && s[k] == s[i - (i - k) % 2];
        }
        if (!still) spots.push_back(h);
    }
    std::sort(spots.begin(), spots.end());
    const size_t fresh = size_t(std::unique(spots.begin(), spots.end()) - spots.begin());
    return spots.size() >= 16 && (spots.size() - fresh) * 4 >= spots.size();
}

// A stretch of 16-bit sound in a block, and how far it starts after the last.
struct Run {
    size_t gap, frames, channels;
};

const size_t kLeast = 4096;  // bytes: a shorter stretch is left as it is
const int kParts = 64;       // of a WAV, looked through for its sound

inline uint32_t le16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
inline uint32_t le32(const uint8_t* p) { return le16(p) | le16(p + 2) << 16; }

// Finds the sound in the WAV files of a stream, one block after another. One too
// long for its block carries on into the next.
struct Finder {
    size_t left = 0;      // bytes of sound still to come
    size_t channels = 0;  // of that sound
    size_t skip = 0;      // bytes of a frame the last block cut in two

    std::vector<Run> find(const uint8_t* s, size_t n) {
        std::vector<Run> runs;
        size_t end = 0;  // of the last run
        auto take = [&](size_t start, size_t bytes) {
            const size_t frames = bytes / (2 * channels), size = frames * 2 * channels;
            if (size >= kLeast) {
                runs.push_back({start - end, frames, channels});
                end = start + size;
            }
        };
        size_t p = 0;
        if (left) {
            const size_t here = std::min(left, n), whole = 2 * channels;
            if (here > skip) {
                take(skip, here - skip);
                skip = (whole - (here - skip) % whole) % whole;
            } else {
                skip -= here;
            }
            left -= here;
            if (!left) skip = 0;
            p = here;
        }
        while (p + 44 <= n) {
            const void* r = std::memchr(s + p, 'R', n - p - 43);
            if (!r) break;
            p = size_t(static_cast<const uint8_t*>(r) - s);
            if (std::memcmp(s + p, "RIFF", 4) != 0 || std::memcmp(s + p + 8, "WAVE", 4) != 0) {
                p++;
                continue;
            }
            size_t at = p + 12, wide = 0;
            p = at;
            // Few files have more than a handful of parts before the sound, and a
            // limit keeps one made to have millions from taking all day.
            for (int parts = 0; parts < kParts && n - at >= 8; parts++) {
                const size_t size = le32(s + at + 4);
                if (std::memcmp(s + at, "data", 4) == 0) {
                    if (!wide) break;
                    at += 8;
                    const size_t here = std::min(size, n - at);
                    channels = wide;
                    take(at, here);
                    left = size - here;
                    skip = left ? (2 * wide - here % (2 * wide)) % (2 * wide) : 0;
                    p = at + here;
                    break;
                }
                if (std::memcmp(s + at, "fmt ", 4) == 0 && size >= 16 && n - at >= 24) {
                    const uint32_t kind = le16(s + at + 8), many = le16(s + at + 10), bits = le16(s + at + 22);
                    wide = (kind == 1 || kind == 0xFFFE) && bits == 16 && many >= 1 && many <= uint32_t(kChannels) ? many : 0;
                }
                if (size >= n - at - 8 || n - at - 8 - size < (size & 1)) break;
                at += 8 + size + (size & 1);
            }
        }
        return runs;
    }
};

// One walk over `frames` frames of 16-bit sound. Packing, `in` holds them and
// `out` is null; unpacking, `out` takes them and `in` is null.
// tick is told the bytes done, now and then.
template <class C, class Tick>
void walk(C& coder, const uint8_t* in, uint8_t* out, size_t frames, size_t channels, Tick tick) {
    std::vector<Channel> state(channels);
    std::vector<Number> numbers(channels), weights(1);
    for (size_t f = 0; f < frames; f++) {
        if (f % kSpan == 0)
            for (size_t c = 0; c < channels; c++) {
                int32_t next[kOrder] = {};
                if (in) fit(in + 2 * channels * f, std::min(kSpan, frames - f), channels, c, next);
                for (int i = 0; i < kOrder; i++) {
                    const int32_t v = state[c].coef[i] + weights[0].code(coder, next[i] - state[c].coef[i]);
                    const int32_t kept = in ? next[i] : v;
                    if (kept < -kHeaviest || kept > kHeaviest) throw std::runtime_error("corrupt block");
                    state[c].coef[i] = kept;
                }
            }
        for (size_t c = 0; c < channels; c++) {
            const Channel* other = c ? &state[c - 1] : nullptr;
            const int32_t g = state[c].guess(other);
            const size_t at = f * channels + c;
            int32_t x = in ? sample(in, at) : 0;
            const int32_t d = numbers[c].code(coder, in ? x - g : 0);
            if (!in) {
                x = g + d;
                if (x < -32768 || x > 32767) throw std::runtime_error("corrupt block");
                out[2 * at] = uint8_t(x), out[2 * at + 1] = uint8_t(uint32_t(x) >> 8);
            }
            state[c].learn(x, other != nullptr);
        }
        if ((f + 1) % kSpan == 0 || f + 1 == frames) tick((f % kSpan + 1) * channels * 2);
    }
}

}  // namespace sound
}  // namespace pith
