// The model for songs: 16-bit samples, one channel or two, as in a WAV file.
//
// A sound is a wave, so each sample is nearly known from the ones before it.
// These blocks are not sorted. The two walks start in the middle and move
// outward, a sample at a time. Four guessers take turns, each guessing what
// the one before it got wrong, and only what is left over is written. Nothing
// about the guessers is stored: both sides learn them from the samples.
//
// Integer arithmetic only, like the rest. Inside, a sample is held in
// sixteenths, and nothing is let past kLoudest, so no sum can overflow
// whatever a damaged file says.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "deep.hpp"
#include "model.hpp"

namespace pith {
namespace sound {

const int64_t kLoudest = int64_t(1) << 22;
inline int64_t clamp(int64_t v, int64_t most) { return v > most ? most : v < -most ? -most : v; }
inline int64_t limit(int64_t v) { return clamp(v, kLoudest); }

// The first guesser. Each step takes away what one more sample back can tell,
// so it settles quickly however tangled the samples are.
struct Lattice {
    static const int kSteps = 32;
    static const int kMemory = 11;  // it forgets over about 2 to the 11 samples
    int64_t behind[kSteps] = {}, both[kSteps] = {}, power[kSteps] = {};
    int64_t share[kSteps] = {};  // 65536 is 1
    int turn = 0;

    int64_t guess() const {
        int64_t sum = 0;
        for (int i = 0; i < kSteps; i++) sum += share[i] * behind[i];
        return limit(sum >> 16);
    }
    void learn(int64_t x) {
        int64_t ahead = x, carry = x;
        for (int i = 0; i < kSteps; i++) {
            const int64_t old = behind[i];
            both[i] += 2 * ahead * old - (both[i] >> kMemory);
            power[i] += ahead * ahead + old * old - (power[i] >> kMemory);
            const int64_t next = limit(ahead - ((share[i] * old) >> 16));
            behind[i] = carry;
            carry = limit(old - ((share[i] * ahead) >> 16));
            ahead = next;
            if (((i + turn) & 3) != 0) continue;  // a division is slow, so a quarter of them each time
            const int64_t all = power[i] + (1 << 14);
            share[i] = clamp(all < (int64_t(1) << 46) ? both[i] * 65536 / all : both[i] / (all >> 16), 65536);
        }
        turn++;
        turn &= 3;
    }
};

// The other guessers: a weighted sum of the last values, with weights that
// move a little toward what would have been right. A smaller slowness learns
// faster.
struct Filter {
    size_t count, at = 0;
    int gain;
    int64_t power;
    std::vector<int32_t> weight;  // 1 << 24 is 1
    std::vector<int32_t> past;    // held twice over, so the last `count` are always in a row, the newest at `at`

    Filter(size_t n, int slowness) : count(n), gain(40 - slowness), power(int64_t(n) * 256), weight(n), past(2 * n) {}

    int64_t guess() const {
        const int32_t *w = weight.data(), *x = past.data() + at;
        int64_t sum = 0;
        for (size_t k = 0; k < count; k++) sum += int64_t(w[k]) * x[k];
        return limit(sum >> 24);
    }
    // miss is how far the last guess was out.
    void learn(int64_t miss) {
        const int64_t push = clamp(miss * (int64_t(1) << gain) / power, int64_t(1) << 30);
        if (push == 0) return;
        int32_t* w = weight.data();
        const int32_t* x = past.data() + at;
        for (size_t k = 0; k < count; k++) w[k] = int32_t(uint32_t(w[k]) + uint32_t((push * x[k] + 32768) >> 16));
    }
    void add(int64_t v) {
        at = (at ? at : count) - 1;
        power += v * v - int64_t(past[at]) * past[at];
        past[at] = past[at + count] = int32_t(v);
    }
};

// One yes/no estimate that settles, since a song keeps its habits for long.
// All zeros is even odds and never seen.
struct Odds {
    uint16_t chance;  // with the top bit flipped
    uint16_t seen;
    int p() const { return chance ^ 0x8000; }
    void update(int bit) {
        const int was = p(), goal = bit ? 65503 : 32;
        chance = uint16_t((was + (((goal - was) * kNotes.rate[seen] + 32768) >> 16)) ^ 0x8000);
        if (seen < 255) seen++;
    }
};

// What is known about one channel.
struct Voice {
    Lattice near;
    Filter across{16, 6};  // from the other channel
    Filter wide{256, 7};
    Filter close{16, 7};
    int mean[3] = {0, 0, 0};    // how far out the guesses were, over a short, a middling and a long time
    size_t last = 0, older = 0;  // how many bits the last two misses took
};

}  // namespace sound

struct SoundModel {
    static const int kInputs = 6;
    static const int kNodes = 160;     // 32 for how many bits a miss takes, then 8 for each number of bits
    static const size_t kLevels = 80;

    size_t channels;
    std::vector<sound::Voice> voice;
    Table<sound::Odds> table[kInputs];
    Table<sound::Odds> low, side;  // the low bits of a miss, and which way it went
    std::vector<int32_t> weights;
    sound::Odds* row[kInputs] = {};

    explicit SoundModel(size_t n) : channels(n), voice(n), weights(size_t(kNodes) * kInputs, 14000) {
        const size_t rows[kInputs] = {kLevels, kLevels, kLevels, kLevels / 2 * (kLevels / 2), 17 * 17, 17 * kLevels};
        for (int k = 0; k < kInputs; k++) table[k].resize(rows[k] * kNodes);
        low.resize(17 * 16);
        side.resize(17 * 16);
    }

    // Four steps for each doubling. v is under 2 to the 21.
    static size_t level(int v) {
        if (v < 4) return size_t(v);
        int top = 2;
        while (v >> (top + 1)) top++;
        return size_t((top - 1) * 4 + ((v >> (top - 2)) & 3));
    }

    template <class Coder>
    int ask(Coder& c, int bit, int node) {
        int x[kInputs];
        int32_t* w = &weights[size_t(node) * kInputs];
        int64_t sum = 0;
        for (int k = 0; k < kInputs; k++) {
            x[k] = stretch(row[k][node].p());
            sum += int64_t(w[k]) * x[k];
        }
        const int p = squash(int(sum >> 16));
        bit = c.code(bit, uint32_t(p));
        const int err = (bit << 16) - p;
        for (int k = 0; k < kInputs; k++) {
            w[k] += (x[k] * err) >> 17;
            row[k][node].update(bit);
        }
        return bit;
    }
    template <class Coder>
    static int ask(Coder& c, int bit, sound::Odds& o) {
        bit = c.code(bit, uint32_t(o.p()));
        o.update(bit);
        return bit;
    }

    // Write or read a sample. guess is in sixteenths. When reading, sym is
    // ignored. other is the other channel, or the same one if there is no other.
    template <class Coder>
    int symbol(Coder& c, int sym, int guess, sound::Voice& v, const sound::Voice& other) {
        const int whole = (guess + 8) >> 4, part = guess + 8 - whole * 16;
        const int off = sym - whole, miss = abs(off);
        const size_t quick = level(v.mean[0] >> 8), middling = level(v.mean[1] >> 8), slow = level(v.mean[2] >> 8);
        const size_t which[kInputs] = {quick, middling, slow, quick / 2 * (kLevels / 2) + slow / 2, v.last * 17 + v.older,
                                       other.last * kLevels + middling};
        for (int k = 0; k < kInputs; k++) row[k] = &table[k][which[k] * size_t(kNodes)];

        // How many bits the miss takes, then those bits after the first, which is a 1.
        int bits = 0;
        while (miss >> bits) bits++;
        int node = 1;
        for (int i = 4; i >= 0; i--) node = node * 2 + ask(c, bits >> i & 1, node);
        bits = node - 32;
        if (bits > 16) throw std::runtime_error("corrupt block");
        int got = bits ? 1 : 0, lead = 1;
        for (int i = bits - 2; i >= 0; i--) {
            int bit = miss >> i & 1;
            if (bits - 2 - i < 3) {
                bit = ask(c, bit, 32 + (bits - 1) * 8 + lead);
                lead = lead * 2 + bit;
            } else {
                bit = ask(c, bit, low[size_t(bits * 16 + i)]);
            }
            got = got * 2 + bit;
        }
        const bool under = bits && ask(c, off < 0, side[size_t(bits * 16 + part)]);

        static const int kPace[3] = {3, 5, 8};
        for (int k = 0; k < 3; k++) v.mean[k] += ((got << 12) - v.mean[k]) >> kPace[k];
        v.older = v.last;
        v.last = size_t(bits);
        return int16_t(uint16_t(under ? whole - got : whole + got));
    }

    // Write or read count samples, the first at b and each next one step (1 or
    // -1) further on. With two channels they take turns.
    template <class Coder>
    void walk(Coder& c, uint8_t* b, ptrdiff_t step, size_t count, Progress* progress = nullptr, uint64_t unit = 3) {
        for (size_t i = 0; i < count; i++) {
            uint8_t* at = b + ptrdiff_t(i) * step * 2;
            sound::Voice &v = voice[i % channels], &other = voice[(i + 1) % channels];
            const int64_t near = v.near.guess(), across = channels == 2 ? v.across.guess() : 0;
            const int64_t wide = v.wide.guess(), close = v.close.guess();
            int64_t guess = near + across + wide + close;
            guess = guess > 32767 * 16 ? 32767 * 16 : guess < -32768 * 16 ? -32768 * 16 : guess;
            const int now = symbol(c, int16_t(uint16_t(at[0] | at[1] << 8)), int(guess), v, other);
            at[0] = uint8_t(now);
            at[1] = uint8_t(now >> 8);

            const int64_t x = now * 16, first = sound::limit(x - near), second = sound::limit(first - across);
            const int64_t third = sound::limit(second - wide), fourth = sound::limit(third - close);
            v.near.learn(x);
            if (channels == 2) v.across.learn(second), other.across.add(first);
            v.wide.learn(third), v.wide.add(second);
            v.close.learn(fourth), v.close.add(third);
            if (progress && (i % 4096 == 4095 || i + 1 == count)) progress->add(2 * unit * (i % 4096 + 1));
        }
    }
};

// A WAV file of 16-bit samples, one channel or two, going by how it starts.
inline bool starts_wav(const uint8_t* s, size_t n) {
    if (n < 12 || memcmp(s, "RIFF", 4) != 0 || memcmp(s + 8, "WAVE", 4) != 0) return false;
    for (size_t at = 12; at + 24 <= n && at < 4096;) {
        const uint8_t* p = s + at;
        if (memcmp(p, "fmt ", 4) == 0) {
            const int format = p[8] | p[9] << 8, channels = p[10] | p[11] << 8, bits = p[22] | p[23] << 8;
            return (format == 1 || format == 0xFFFE) && (channels == 1 || channels == 2) && bits == 16;
        }
        const uint64_t size = uint64_t(p[4]) | uint64_t(p[5]) << 8 | uint64_t(p[6]) << 16 | uint64_t(p[7]) << 24;
        if (size > 4096) return false;
        at += 8 + size_t(size + (size & 1));
    }
    return false;
}

}  // namespace pith
