// The middle-out model: the order bytes are written in, and how each one is
// predicted from the bytes written just before it.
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

// One adaptive yes/no estimate, held at two speeds. The slow one settles as it
// sees more, the fast one keeps up with change, and their average is used.
// All zero bytes mean even odds and never seen, so a table of these needs no
// setting up.
struct Prob {
    uint16_t slow;  // the probability of a 1, with the top bit flipped
    uint16_t fast;  // the same in the top 11 bits, times seen (up to 31) below
    int p() const { return ((slow ^ 0x8000) + ((fast ^ 0x8000) & 0xFFE0) + 16) >> 1; }
    void update(int bit) {
        int n = fast & 31, target = bit ? 65535 : 0;
        int a = slow ^ 0x8000, b = ((fast ^ 0x8000) & 0xFFE0) | 16;
        a += ((target - a) * kTables.rate[n < 28 ? n : 28]) >> 16;
        b += ((target - b) * kTables.rate[n < 4 ? n : 4]) >> 16;
        a = a < 32 ? 32 : a > 65503 ? 65503 : a;
        b = b < 32 ? 32 : b > 65503 ? 65503 : b;
        slow = uint16_t(a ^ 0x8000);
        fast = uint16_t(((b ^ 0x8000) & 0xFFE0) | (n < 31 ? n + 1 : 31));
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
    explicit Mixer(int sets) : weights(size_t(N) * sets, 13000) {}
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

// The last word on a probability: how often answers given with this much
// confidence, in this context, turned out right.
struct Corrector {
    std::vector<uint16_t> t;
    size_t at = 0;
    explicit Corrector(size_t contexts) : t(contexts * 33) {
        for (size_t i = 0; i < t.size(); i++) t[i] = uint16_t(squash((int(i % 33) - 16) * 192));
    }
    int refine(int p, size_t context) {
        int s = stretch(p) + 3072, i = s / 192, w = s % 192;
        uint16_t* row = &t[context * 33 + size_t(i)];
        at = context * 33 + size_t(i) + (w >= 96);
        int q = (row[0] * (192 - w) + row[1] * w) / 192;
        q = (p + q) >> 1;
        return q < 32 ? 32 : q > 65503 ? 65503 : q;
    }
    void learn(int bit) { t[at] = uint16_t(t[at] + (((bit ? 65535 : 0) - t[at]) >> 6)); }
};

// ---- the model -----------------------------------------------------------

const int kClose = 8;    // how many of the bytes just written are compared one by one
const int kFar = 16;     // and how many behind those are counted
const int kWindow = 64;  // how many are counted when a byte is spelled out
const int kShapes = 120;  // 1 * 2 * 3 * 4 * 5

// Counts up to 64 on a scale of 0 to 14, finer at the small end.
constexpr uint8_t count_step(int n) {
    return uint8_t(n < 7 ? n : n < 8 ? 6 : n < 10 ? 7 : n < 13 ? 8 : n < 17 ? 9 : n < 23 ? 10 : n < 31 ? 11 : n < 47 ? 12 : n < 63 ? 13 : 14);
}
struct CountSteps {
    uint8_t t[kWindow + 1];
    constexpr CountSteps() : t() {
        for (int i = 0; i <= kWindow; i++) t[i] = count_step(i);
    }
};
static constexpr CountSteps kSteps;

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
    // the guess: is this byte the same as the last one?
    Table<Prob> g_shape, g_mask, g_value, g_pair, g_count, g_same;
    // spelling it out, one bit at a time
    Table<Bucket> l_plain, l_first, l_second, l_pair, l_skip, l_hop;
    Table<Prob> l_ruled, l_window;
    Mixer<6, 17> guess_mix;
    Mixer<8, 16> literal_mix;
    Corrector guess_fix, literal_fix;

    explicit Model(size_t n) : guess_mix(1), literal_mix(16), guess_fix(9 * 17), literal_fix(256) {
        hash_bits = 12;  // buckets per hashed table, as a power of two
        while (hash_bits < 18 && (size_t(16) << hash_bits) < n * 2) hash_bits++;
        g_shape.resize(kShapes);
        g_mask.resize(256);
        g_value.resize(256 * 6);
        g_pair.resize(65536);
        g_count.resize(9 * 17);
        g_same.resize(65536);
        l_plain.resize(17);
        l_first.resize(256 * 17);
        l_second.resize(256 * 17);
        l_pair.resize(size_t(1) << hash_bits);
        l_skip.resize(size_t(1) << hash_bits);
        l_hop.resize(size_t(1) << hash_bits);
        l_ruled.resize(8 * 3);
        l_window.resize(8 * 256);
    }

    // The bucket for a context and, for the low half of a byte, the high half.
    Prob* hashed(Table<Bucket>& t, uint32_t h, int half) {
        h = (h + uint32_t(half) * 0x9E3779B1u) * 0x85EBCA6Bu;
        return t[h >> (32 - hash_bits)].p;
    }

    // Write or read the byte at t, knowing the kWindow bytes before it. When
    // reading, sym is ignored.
    template <class Coder>
    int symbol(Coder& c, int sym, const uint8_t* t) {
        const int last = t[-1], second = t[-2], third = t[-3], fourth = t[-4];

        // Step 1: is it the same as the last byte?
        size_t shape = 0, shape3 = 0;  // which of the last 5, and 3, are equal to each other
        for (int i = 0; i < 5; i++) {
            int f = i;
            for (int j = i - 1; j >= 0; j--) f = t[-1 - j] == t[-1 - i] ? j : f;
            shape = shape * size_t(i + 1) + size_t(f);
            if (i == 2) shape3 = shape;
        }
        int mask = 0, near = 0, far = 0;
        for (int i = 0; i < kClose; i++) {
            mask |= (t[-1 - i] == last) << i;
            near += t[-1 - i] == last;
        }
        for (int i = 0; i < kFar; i++) far += t[i - kClose - kFar] == last;
        size_t count = size_t(near) * 17 + size_t(far);
        guess_mix.set(0, &g_shape[shape]);
        guess_mix.set(1, &g_mask[size_t(mask)]);
        guess_mix.set(2, &g_value[size_t(last) * 6 + shape3]);
        guess_mix.set(3, &g_pair[size_t(last) * 256 + size_t(second)]);
        guess_mix.set(4, &g_count[count]);
        guess_mix.set(5, &g_same[size_t(last) * 256 + size_t(mask)]);
        int hit = c.code(sym == last, guess_fix.refine(guess_mix.mix(0), count));
        guess_mix.learn(hit);
        guess_fix.learn(hit);
        if (hit) return last;

        // Step 2: spell it out, top bit first.
        uint32_t h_pair = (uint32_t(last) << 8 | uint32_t(second)) * 2654435761u;
        uint32_t h_skip = (uint32_t(last) << 8 | uint32_t(third)) * 2246822519u + 12345;
        uint32_t h_hop = (uint32_t(second) << 8 | uint32_t(fourth)) * 668265263u + 7;
        int node = 1;  // a 1, then the bits so far
        for (int half = 0; half < 2; half++) {
            int which = half ? node - 15 : 0;  // 0 for the high four bits, then one tree per high half
            Prob* tree[6] = {l_plain[size_t(which)].p,
                             l_first[size_t(last * 17 + which)].p,
                             l_second[size_t(second * 17 + which)].p,
                             hashed(l_pair, h_pair, which),
                             hashed(l_skip, h_skip, which),
                             hashed(l_hop, h_hop, which)};
            int leaf = 1;
            for (int i = 3; i >= 0; i--) {
                const int shift = half ? i : i + 4;
                // The last byte is ruled out. Which way does it lie from here?
                int ruled = ((last | 256) >> (shift + 1)) == node ? 1 + ((last >> shift) & 1) : 0;
                int bit;
                if (shift == 0 && ruled) {
                    bit = ruled == 1;  // only two values were left, and one is ruled out
                } else {
                    // How many recent bytes begin with these bits and then a 1, or a 0?
                    const uint8_t keep = uint8_t(0xFF << shift);
                    const uint8_t with1 = uint8_t((node * 2 + 1) << shift), with0 = uint8_t((node * 2) << shift);
                    uint8_t ones = 0, zeros = 0;
                    for (int k = 0; k < kWindow; k++) {
                        uint8_t x = t[k - kWindow] & keep;
                        ones = uint8_t(ones + (x == with1));
                        zeros = uint8_t(zeros + (x == with0));
                    }
                    for (int k = 0; k < 6; k++) literal_mix.set(k, &tree[k][leaf]);
                    literal_mix.set(6, &l_ruled[size_t(shift * 3 + ruled)]);
                    literal_mix.set(7, &l_window[size_t(shift * 256 + kSteps.t[ones] * 16 + kSteps.t[zeros])]);
                    int p = literal_mix.mix((ruled ? 8 : 0) + shift);
                    bit = c.code((sym >> shift) & 1, literal_fix.refine(p, size_t(node)));
                    literal_mix.learn(bit);
                    literal_fix.learn(bit);
                }
                leaf = leaf * 2 + bit;
                node = node * 2 + bit;
            }
        }
        return node - 256;
    }

    // Walk a block middle-out: from the middle byte to the end, then from the
    // middle back to the start. Each walk runs along a strip that opens with
    // the kWindow bytes behind its first one: zeros for the first walk, and
    // the start of the finished half for the second.
    template <class Coder>
    void block(Coder& c, uint8_t* b, size_t n, Progress* progress = nullptr) {
        const size_t mid = n / 2;
        std::vector<uint8_t> strip(size_t(kWindow) + n - mid);
        uint8_t* t = strip.data() + kWindow;
        auto walk = [&](size_t count, auto place) {
            for (size_t i = 0; i < count; i++) {
                uint8_t& byte = b[place(i)];
                byte = t[i] = uint8_t(symbol(c, byte, t + i));
                if (progress && (i % 8192 == 8191 || i + 1 == count)) progress->add(3 * (i % 8192 + 1));
            }
        };
        walk(n - mid, [&](size_t i) { return mid + i; });
        for (size_t i = 0; i < size_t(kWindow); i++) strip[size_t(kWindow) - 1 - i] = mid + i < n ? b[mid + i] : 0;
        walk(mid, [&](size_t i) { return mid - 1 - i; });
    }
};

}  // namespace pith
