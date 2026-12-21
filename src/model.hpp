// The middle-out model: the order bytes are written in, and how each one is
// predicted from the bytes already written on both sides of it.
//
// Everything here is integer arithmetic, so a file packed on one machine
// unpacks the same on any other.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <stdexcept>
#include <vector>

namespace pith {

// ---- probabilities -------------------------------------------------------

// squash turns a score (log odds, 256 per unit) into a 16-bit probability.
// kSquash holds the curve every quarter unit from -12 to +12.
static constexpr int kSquash[97] = {0, 1, 1, 1, 1, 1, 2, 2, 3, 4, 5, 6, 8, 10, 13, 17, 22, 28, 36, 47, 60, 77, 98, 126, 162, 208, 267, 342, 439, 562, 720, 922, 1179, 1506, 1921, 2446, 3108, 3938, 4971, 6249, 7812, 9702, 11955, 14595, 17625, 21025, 24743, 28693, 32768, 36843, 40793, 44511, 47911, 50941, 53581, 55834, 57724, 59287, 60565, 61598, 62428, 63090, 63615, 64030, 64357, 64614, 64816, 64974, 65097, 65194, 65269, 65328, 65374, 65410, 65438, 65459, 65476, 65489, 65500, 65508, 65514, 65519, 65523, 65526, 65528, 65530, 65531, 65532, 65533, 65534, 65534, 65535, 65535, 65535, 65535, 65535, 65535};

constexpr int squash(int x) {
    if (x > 3071) x = 3071;
    if (x < -3071) x = -3071;
    x += 3072;
    int i = x >> 6, w = x & 63;
    int p = (kSquash[i] * (64 - w) + kSquash[i + 1] * w + 32) >> 6;
    return p < 32 ? 32 : p > 65503 ? 65503 : p;
}

// stretch is the inverse of squash, looked up by the top 12 bits. The table is
// built by the compiler, so it is ready before any code runs.
struct StretchTable {
    int16_t t[4096];
    int rate[32];
    constexpr StretchTable() : t(), rate() {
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
static constexpr StretchTable kTables;
inline int stretch(int p) { return kTables.t[p >> 4]; }

// One adaptive yes/no estimate. It moves fast while it is new and settles
// as it sees more. All zero bytes mean even odds and never seen, so a table
// of these needs no setting up.
struct Prob {
    uint16_t q;  // the probability of a 1, with the top bit flipped
    uint16_t n;  // how many times it has been updated, up to 22
    int p() const { return q ^ 0x8000; }
    void update(int bit) {
        int old = p(), target = bit ? 65535 : 0;
        int v = old + (((target - old) * kTables.rate[n]) >> 16);
        q = uint16_t((v < 32 ? 32 : v > 65503 ? 65503 : v) ^ 0x8000);
        if (n < 22) n++;
    }
};

// A zeroed array straight from the system. Pages that are never touched
// cost nothing, which matters for the big hashed tables on small files.
template <class T>
struct Table {
    void* raw = nullptr;
    T* at = nullptr;
    Table() {}
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;
    ~Table() { free(raw); }
    void resize(size_t count) {
        free(raw);
        raw = calloc(count * sizeof(T) + 64, 1);
        if (!raw) throw std::bad_alloc();
        at = reinterpret_cast<T*>((reinterpret_cast<uintptr_t>(raw) + 63) & ~uintptr_t(63));
    }
    T& operator[](size_t i) { return at[i]; }
};

// Sixteen estimates that share one cache line: the 15 nodes of a 4-bit tree.
struct Bucket {
    Prob p[16];
};

// Blends N estimates into one, and learns which to trust. A smaller kRate
// learns faster.
template <int N, int kRate>
struct Mixer {
    std::vector<int32_t> weights;
    Prob* src[N];
    int x[N];
    int pr = 32768;
    int32_t* w = nullptr;
    explicit Mixer(int sets) : weights(size_t(N) * sets, 16000) {}
    void set(int i, Prob* p) {
        src[i] = p;
        x[i] = stretch(p->p());
    }
    int mix(int which) {
        w = &weights[size_t(which) * N];
        int64_t dot = 0;
        for (int i = 0; i < N; i++) dot += int64_t(w[i]) * x[i];
        pr = squash(int(dot >> 16));
        return pr;
    }
    void learn(int bit) {
        int err = (bit << 16) - pr;
        for (int i = 0; i < N; i++) {
            w[i] += (x[i] * err) >> kRate;
            src[i]->update(bit);
        }
    }
};

// ---- the model -----------------------------------------------------------

// Neighbours of a byte at stride s, nearest first, in units of s. Everything
// to the left on this stride is already written; on the right only the
// coarser grid is, which is every other step.
const int kSlots = 24;
const int kClose = 8;     // slots looked at first
const int kFar = kSlots - kClose;
const int kGuesses = 5;   // values offered before the byte is spelled out
const int kNear = 5;      // slots that form the shape of the neighbourhood
const int kShapes = 720;  // 2 * 3 * 4 * 5 * 6
const int kLevels = 10;
static const int kSlot[kSlots] = {-1, +1, -2, +3, -3, -4, +5, -5, -6, +7, -7, -8,
                                  +9, -9, -10, +11, -11, -12, +13, -13, -14, +15, -15, -16};

// Lets another thread watch the work and call it off. The unit is a quarter
// of an input byte: one for the sort, three for the model.
struct Progress {
    std::atomic<uint64_t> done{0};
    std::atomic<bool> stop{false};
    void add(uint64_t n) {
        done += n;
        if (stop) throw std::runtime_error("stopped");
    }
};

struct Model {
    int hash_bits;
    // guesses: is the byte the same as this neighbour?
    Table<Prob> g_shape, g_mask, g_value, g_pair, g_count, g_side;
    // literals: the byte itself, one bit at a time
    Table<Bucket> l_plain, l_left, l_right, l_pair, l_left2, l_right2;
    Table<Prob> l_ruled;
    Mixer<6, 17> guess_mix;
    Mixer<7, 16> literal_mix;
    int ruled[kGuesses], nruled = 0;  // values already guessed wrong for this byte

    explicit Model(size_t n) : guess_mix(kGuesses), literal_mix(16) {
        hash_bits = 12;  // buckets per hashed table, as a power of two
        while (hash_bits < 18 && (size_t(16) << hash_bits) < n * 2) hash_bits++;
        g_shape.resize(size_t(kLevels) * kShapes * kGuesses);
        g_mask.resize(size_t(kLevels) * 256 * kGuesses);
        g_value.resize(256 * 24 * kGuesses);
        g_pair.resize(65536 * 4);
        g_count.resize(size_t(kLevels) * 9 * 17 * kGuesses);
        g_side.resize(65536 * 4);
        l_ruled.resize(8 * 128);
        l_plain.resize(17);
        l_left.resize(257 * 17);
        l_right.resize(257 * 17);
        l_pair.resize(size_t(1) << hash_bits);
        l_left2.resize(size_t(1) << hash_bits);
        l_right2.resize(size_t(1) << hash_bits);
    }

    // The bucket for a context and, for the low half of a byte, the high half.
    Prob* hashed(Table<Bucket>& t, uint32_t h, int half) {
        h = (h + uint32_t(half) * 0x9E3779B1u) * 0x85EBCA6Bu;
        return t[h >> (32 - hash_bits)].p;
    }

    // Hashes of the neighbours' values. 256 stands for outside the block.
    static uint32_t hash_pair(int left, int right) { return (uint32_t(left) * 257 + right) * 2654435761u; }
    static uint32_t hash_left2(int left, int left2) { return (uint32_t(left) * 257 + left2) * 2246822519u + 12345; }
    static uint32_t hash_right2(int right, int right2) { return (uint32_t(right) * 257 + right2) * 668265263u + 7; }

    // What is known about a byte before it is written.
    struct Around {
        int level;
        size_t shape5, shape3;  // which of the 5 and 3 nearest are equal
        size_t pair;            // the values left and right
        int left, right;        // the same two values, 0 if outside the block
    };

    // Guess number j: is the byte `value`? mask says which of the 8 nearest
    // hold it, near and far how many of the 8 nearest and 16 further ones do.
    template <class Coder>
    bool guess(Coder& c, int sym, int value, int j, const Around& a, int mask, int near, int far) {
        guess_mix.set(0, &g_shape[(size_t(a.level) * kShapes + a.shape5) * kGuesses + j]);
        guess_mix.set(1, &g_mask[(size_t(a.level) * 256 + mask) * kGuesses + j]);
        guess_mix.set(2, &g_value[(size_t(value) * 24 + a.shape3) * kGuesses + j]);
        guess_mix.set(3, &g_pair[a.pair + (j > 0)]);
        guess_mix.set(4, &g_count[((size_t(a.level) * 9 + near) * 17 + far) * kGuesses + j]);
        guess_mix.set(5, &g_side[(size_t(value) * 256 + (j == 0 ? a.right : a.left)) * 4 + (j < 3 ? j : 3)]);
        int hit = c.code(sym == value, guess_mix.mix(j));
        guess_mix.learn(hit);
        ruled[nruled++] = value;
        return hit;
    }

    // Write or read one byte. slot(i) gives a neighbour's value, or -1 if it
    // falls outside the block. When reading, sym is ignored.
    template <class Coder, class Slot>
    int symbol(Coder& c, int sym, Slot slot, int level) {
        // Step 1: guess. Offer nearby values in turn, nearest first, at most
        // kGuesses of them.
        int v[kClose], first[kClose];
        Around a = {level, 0, 0, 0, 0, 0};
        bool same = true;  // all 8 nearest are equal
        for (int i = 0; i < kClose; i++) {
            v[i] = slot(i);
            int f = i;  // the earliest slot holding the same value
            for (int j = i - 1; j >= 0; j--) f = v[j] == v[i] ? j : f;
            first[i] = v[i] < 0 ? -1 : f;
            same = same && first[i] == 0;
            if (i < kNear) a.shape5 = a.shape5 * (i + 2) + (v[i] < 0 ? i + 1 : f);
            if (i < 3) a.shape3 = a.shape3 * (i + 2) + (v[i] < 0 ? i + 1 : f);
        }
        a.left = v[0] < 0 ? 0 : v[0];
        a.right = v[1] < 0 ? 0 : v[1];
        a.pair = ((size_t(a.left) * 256 + a.right) * 2 + (v[0] < 0 || v[1] < 0)) * 2;
        nruled = 0;

        // In a run the 8 nearest settle it. Otherwise count the other 16 too.
        int16_t far[kFar];
        auto look_far = [&] { for (int i = 0; i < kFar; i++) far[i] = int16_t(slot(kClose + i)); };
        auto count_far = [&](int value) {
            int16_t want = int16_t(value), seen = 0;
            for (int i = 0; i < kFar; i++) seen = int16_t(seen + (far[i] == want));
            return int(seen);
        };
        if (!same) look_far();
        for (int i = 0; i < kClose && nruled < kGuesses; i++) {
            if (first[i] != i) continue;
            int mask = 0, near = 0;
            for (int j = i; j < kClose; j++) {
                mask |= (first[j] == i) << j;
                near += first[j] == i;
            }
            if (guess(c, sym, v[i], nruled, a, mask, near, same ? 0 : count_far(v[i]))) return v[i];
        }
        if (same) look_far();
        for (int i = 0; i < kFar && nruled < kGuesses; i++) {
            int w = far[i];
            bool fresh = w >= 0;
            for (int j = 0; j < nruled; j++) fresh = fresh && ruled[j] != w;
            if (fresh && guess(c, sym, w, nruled, a, 0, 0, count_far(w))) return w;
        }

        // Step 2: every guess was wrong. Spell the byte out, top bit first,
        // with the neighbours' values as context. 256 stands for a neighbour
        // outside the block.
        int left = v[0] < 0 ? 256 : v[0], right = v[1] < 0 ? 256 : v[1];
        int left2 = v[2] < 0 ? 256 : v[2], right2 = v[3] < 0 ? 256 : v[3];
        uint32_t h_pair = (uint32_t(left) * 257 + right) * 2654435761u;
        uint32_t h_left2 = (uint32_t(left) * 257 + left2) * 2246822519u + 12345;
        uint32_t h_right2 = (uint32_t(right) * 257 + right2) * 668265263u + 7;
        int node = 1;  // a 1, then the bits so far
        for (int half = 0; half < 2; half++) {
            int which = half ? node - 15 : 0;  // 0 for the high four bits, then one tree per high half
            Prob* t[6] = {l_plain[which].p,
                          l_left[left * 17 + which].p,
                          l_right[right * 17 + which].p,
                          hashed(l_pair, h_pair, which),
                          hashed(l_left2, h_left2, which),
                          hashed(l_right2, h_right2, which)};
            int leaf = 1;
            for (int i = 3; i >= 0; i--) {
                int shift = half ? i : i + 4;
                // Which way do the values already ruled out lie from here?
                int path = 0;
                bool out[2] = {false, false};
                for (int k = 0; k < nruled; k++) {
                    int o = ruled[k] | 256;
                    if ((o >> (shift + 1)) != node) continue;
                    int b = (o >> shift) & 1;
                    out[b] = true;
                    if (path < 27) path = path * 3 + 1 + b;
                }
                int bit;
                if (shift == 0 && (out[0] || out[1])) {
                    bit = out[0];  // one of the last two is ruled out, so it is the other
                } else {
                    for (int k = 0; k < 6; k++) literal_mix.set(k, &t[k][leaf]);
                    literal_mix.set(6, &l_ruled[size_t(shift) * 128 + path]);
                    bit = c.code((sym >> shift) & 1, literal_mix.mix((path ? 8 : 0) + shift));
                    literal_mix.learn(bit);
                }
                leaf = leaf * 2 + bit;
                node = node * 2 + bit;
            }
        }
        return node - 256;
    }

    // Walk a block middle-out. The block sits on a grid whose centre is the
    // middle byte. Stride s starts at half the grid and halves each pass:
    // the middle, then the quarter points, then the eighths, down to s = 1.
    template <class Coder>
    void block(Coder& c, uint8_t* b, size_t n, Progress* progress = nullptr) {
        if (n == 0) return;
        size_t unreported = 0;
        int64_t half = 1;
        while (half < int64_t(n / 2 + 1)) half <<= 1;
        int64_t off = half - int64_t(n / 2), end = off + int64_t(n);
        for (int64_t s = half; s >= 1; s >>= 1) {
            int level = 0;
            while ((int64_t(1) << level) < s && level < kLevels - 1) level++;
            int64_t q = s;
            if (off > s) q = s + ((off - s + 2 * s - 1) / (2 * s)) * 2 * s;
            for (; q < end; q += 2 * s) {
                bool inside = q - 16 * s >= off && q + 15 * s < end;
                auto slot = [&](int i) -> int {
                    int64_t r = q + kSlot[i] * s;
                    return (inside || (r >= off && r < end)) ? b[r - off] : -1;
                };
                b[q - off] = uint8_t(symbol(c, b[q - off], slot, level));
                if (++unreported == 8192) {
                    if (progress) progress->add(3 * unreported);
                    unreported = 0;
                }
            }
        }
        if (progress) progress->add(3 * unreported);
    }
};

}  // namespace pith
