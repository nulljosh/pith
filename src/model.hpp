// The middle-out model: the order bytes are written in, and how each one is
// predicted from the bytes already written on both sides of it.
//
// Everything here is integer arithmetic, so a file packed on one machine
// unpacks the same on any other.
#pragma once
#include <cstdint>
#include <vector>

namespace pith {

// ---- probabilities -------------------------------------------------------

// squash turns a score (log odds, 256 per unit) into a 16-bit probability.
// kSquash holds the curve every quarter unit from -12 to +12.
static const int kSquash[97] = {0, 1, 1, 1, 1, 1, 2, 2, 3, 4, 5, 6, 8, 10, 13, 17, 22, 28, 36, 47, 60, 77, 98, 126, 162, 208, 267, 342, 439, 562, 720, 922, 1179, 1506, 1921, 2446, 3108, 3938, 4971, 6249, 7812, 9702, 11955, 14595, 17625, 21025, 24743, 28693, 32768, 36843, 40793, 44511, 47911, 50941, 53581, 55834, 57724, 59287, 60565, 61598, 62428, 63090, 63615, 64030, 64357, 64614, 64816, 64974, 65097, 65194, 65269, 65328, 65374, 65410, 65438, 65459, 65476, 65489, 65500, 65508, 65514, 65519, 65523, 65526, 65528, 65530, 65531, 65532, 65533, 65534, 65534, 65535, 65535, 65535, 65535, 65535, 65535};

inline int squash(int x) {
    if (x > 3071) x = 3071;
    if (x < -3071) x = -3071;
    x += 3072;
    int i = x >> 6, w = x & 63;
    int p = (kSquash[i] * (64 - w) + kSquash[i + 1] * w + 32) >> 6;
    return p < 32 ? 32 : p > 65503 ? 65503 : p;
}

// stretch is the inverse of squash, looked up by the top 12 bits.
struct StretchTable {
    int16_t t[4096];
    int rate[32];
    StretchTable() {
        int next = 0;
        for (int x = -3071; x <= 3071; x++) {
            int v = squash(x) >> 4;
            for (int i = next; i <= v; i++) t[i] = int16_t(x);
            next = v + 1;
        }
        for (int i = next; i < 4096; i++) t[i] = 3071;
        for (int i = 0; i < 32; i++) rate[i] = 131072 / (2 * i + 3);
    }
};
static const StretchTable kTables;
inline int stretch(int p) { return kTables.t[p >> 4]; }

// One adaptive yes/no estimate. It moves fast while it is new and settles
// as it sees more.
struct Prob {
    uint16_t p = 32768;
    uint8_t n = 0;
    void update(int bit) {
        int target = bit ? 65535 : 0;
        int v = p + (((target - int(p)) * kTables.rate[n]) >> 16);
        p = uint16_t(v < 32 ? 32 : v > 65503 ? 65503 : v);
        if (n < 30) n++;
    }
};

// Blends several estimates into one, and learns which to trust.
struct Mixer {
    enum { kMax = 8 };
    int width;
    std::vector<int32_t> weights;
    Prob* src[kMax];
    int x[kMax];
    int count = 0, pr = 32768;
    int32_t* w = nullptr;
    Mixer(int width_, int sets) : width(width_), weights(size_t(width_) * sets, 20000) {}
    void add(Prob* p) {
        src[count] = p;
        x[count++] = stretch(p->p);
    }
    int mix(int set) {
        w = &weights[size_t(set) * width];
        int64_t dot = 0;
        for (int i = 0; i < count; i++) dot += int64_t(w[i]) * x[i];
        pr = squash(int(dot >> 16));
        return pr;
    }
    void learn(int bit) {
        int err = (bit << 16) - pr;
        for (int i = 0; i < count; i++) {
            w[i] += (x[i] * err) >> 17;
            src[i]->update(bit);
        }
        count = 0;
    }
};

// ---- the model -----------------------------------------------------------

// Neighbours of a byte at stride s, nearest first, in units of s. Everything
// to the left on this stride is already written; on the right only the
// coarser grid is, which is every other step.
const int kSlots = 24;
const int kNear = 5;      // slots that form the shape of the neighbourhood
const int kShapes = 720;  // 2 * 3 * 4 * 5 * 6
const int kLevels = 10;
static const int kSlot[kSlots] = {-1, +1, -2, +3, -3, -4, +5, -5, -6, +7, -7, -8,
                                  +9, -9, -10, +11, -11, -12, +13, -13, -14, +15, -15, -16};

struct Model {
    int hash_bits;
    uint32_t hash_mask;
    // guesses: is the byte the same as this neighbour?
    std::vector<Prob> g_shape, g_mask, g_value, g_pair, g_count;
    // literals: the byte itself, one bit at a time
    std::vector<Prob> l_plain, l_left, l_right, l_pair, l_left2, l_right2;
    Mixer guess_mix, literal_mix;

    explicit Model(size_t n) : guess_mix(5, 4), literal_mix(6, 8) {
        hash_bits = 16;
        while (hash_bits < 22 && (size_t(1) << hash_bits) < n * 2) hash_bits++;
        hash_mask = (uint32_t(1) << hash_bits) - 1;
        g_shape.resize(size_t(kLevels) * kShapes * 5);
        g_mask.resize(size_t(kLevels) * 256 * 4);
        g_value.resize(256 * 24 * 3);
        g_pair.resize(65536 * 4);
        g_count.resize(size_t(kLevels) * 32 * 8);
        l_plain.resize(256);
        l_left.resize(257 * 256);
        l_right.resize(257 * 256);
        l_pair.resize(size_t(1) << hash_bits);
        l_left2.resize(size_t(1) << hash_bits);
        l_right2.resize(size_t(1) << hash_bits);
    }

    Prob* hashed(std::vector<Prob>& t, uint32_t h, int node) {
        return &t[((h >> (40 - hash_bits)) << 8 | uint32_t(node)) & hash_mask];
    }

    // Write or read one byte. slot[i] is a neighbour's value, or -1 if it
    // falls outside the block. When reading, sym is ignored.
    template <class Coder>
    int symbol(Coder& c, int sym, const int* slot, int level) {
        int cand[kSlots], first[kSlots], seen[kSlots], ncand = 0;
        size_t shape5 = 0, shape3 = 0;
        for (int i = 0; i < kSlots; i++) {
            int v = slot[i], label = -1;
            if (v >= 0) {
                for (int j = 0; j < ncand; j++)
                    if (cand[j] == v) {
                        label = j;
                        break;
                    }
                if (label < 0) {
                    label = ncand;
                    first[ncand] = i;
                    seen[ncand] = 0;
                    cand[ncand++] = v;
                }
                seen[label]++;
            }
            if (i < kNear) shape5 = shape5 * (i + 2) + (v < 0 ? i + 1 : label);
            if (i < 3) shape3 = shape3 * (i + 2) + (v < 0 ? i + 1 : label);
        }
        int left = slot[0] < 0 ? 256 : slot[0], right = slot[1] < 0 ? 256 : slot[1];
        int left2 = slot[2] < 0 ? 256 : slot[2], right2 = slot[3] < 0 ? 256 : slot[3];

        // Step 1: guess. Offer each nearby value in turn, nearest first.
        for (int j = 0; j < ncand; j++) {
            int v = cand[j], mask = 0;
            for (int i = 0; i < 8; i++) mask |= (slot[i] == v) << i;
            guess_mix.add(&g_shape[(size_t(level) * kShapes + shape5) * 5 + (j < 4 ? j : 4)]);
            guess_mix.add(&g_mask[(size_t(level) * 256 + mask) * 4 + (j < 3 ? j : 3)]);
            guess_mix.add(&g_value[(size_t(v) * 24 + shape3) * 3 + (j < 2 ? j : 2)]);
            guess_mix.add(&g_pair[((size_t(left & 255) * 256 + (right & 255)) * 2 + (j < 1 ? j : 1)) * 2 +
                                  (left == 256 || right == 256)]);
            guess_mix.add(&g_count[(size_t(level) * 32 + (seen[j] < 31 ? seen[j] : 31)) * 8 + (j < 7 ? j : 7)]);
            int hit = c.code(sym == v, guess_mix.mix(j < 3 ? j : 3));
            guess_mix.learn(hit);
            if (hit) return v;
        }
        (void)first;

        // Step 2: no neighbour matched. Spell the byte out, top bit first,
        // with the neighbours' values as context.
        uint32_t h_pair = (uint32_t(left) * 257 + right) * 2654435761u;
        uint32_t h_left2 = (uint32_t(left) * 257 + left2) * 2246822519u + 12345;
        uint32_t h_right2 = (uint32_t(right) * 257 + right2) * 668265263u + 7;
        int node = 1;
        for (int i = 7; i >= 0; i--) {
            literal_mix.add(&l_plain[node]);
            literal_mix.add(&l_left[left * 256 + node]);
            literal_mix.add(&l_right[right * 256 + node]);
            literal_mix.add(hashed(l_pair, h_pair, node));
            literal_mix.add(hashed(l_left2, h_left2, node));
            literal_mix.add(hashed(l_right2, h_right2, node));
            int bit = c.code((sym >> i) & 1, literal_mix.mix(i));
            literal_mix.learn(bit);
            node = node * 2 + bit;
        }
        return node - 256;
    }

    // Walk a block middle-out. The block sits on a grid whose centre is the
    // middle byte. Stride s starts at half the grid and halves each pass:
    // the middle, then the quarter points, then the eighths, down to s = 1.
    template <class Coder>
    void block(Coder& c, uint8_t* b, size_t n) {
        if (n == 0) return;
        int64_t half = 1;
        while (half < int64_t(n / 2 + 1)) half <<= 1;
        int64_t off = half - int64_t(n / 2), end = off + int64_t(n);
        for (int64_t s = half; s >= 1; s >>= 1) {
            int level = 0;
            while ((int64_t(1) << level) < s && level < kLevels - 1) level++;
            int64_t q = s;
            if (off > s) q = s + ((off - s + 2 * s - 1) / (2 * s)) * 2 * s;
            for (; q < end; q += 2 * s) {
                int slot[kSlots];
                for (int i = 0; i < kSlots; i++) {
                    int64_t r = q + kSlot[i] * s;
                    slot[i] = (r >= off && r < end) ? b[r - off] : -1;
                }
                b[q - off] = uint8_t(symbol(c, b[q - off], slot, level));
            }
        }
    }
};

}  // namespace pith
