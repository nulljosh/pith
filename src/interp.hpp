// Binary interpolative coding: the middle-out part.
//
// A sorted list is written middle element first. Everything already written
// on both sides narrows the range the next middle can fall in, so each value
// costs only as many bits as that range needs. A range of one costs nothing.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace pith {

struct BitWriter {
    std::vector<uint8_t>& out;
    uint64_t acc = 0;
    int nbits = 0;
    explicit BitWriter(std::vector<uint8_t>& o) : out(o) {}
    void put(uint32_t v, int k) {
        if (k == 0) return;
        acc = (acc << k) | v;
        nbits += k;
        while (nbits >= 8) {
            nbits -= 8;
            out.push_back(uint8_t(acc >> nbits));
        }
    }
    void flush() {
        if (nbits) out.push_back(uint8_t(acc << (8 - nbits)));
        nbits = 0;
    }
};

struct BitReader {
    const uint8_t* p;
    const uint8_t* end;
    uint64_t acc = 0;
    int nbits = 0;
    BitReader(const uint8_t* b, const uint8_t* e) : p(b), end(e) {}
    uint32_t get(int k) {
        if (k == 0) return 0;
        while (nbits < k) {
            acc = (acc << 8) | (p < end ? *p++ : 0);
            nbits += 8;
        }
        nbits -= k;
        return uint32_t((acc >> nbits) & ((uint64_t(1) << k) - 1));
    }
};

// Minimal binary code for x in [0, r), with the short codewords given to the
// middle of the range, where a midpoint is most likely to land.
inline void put_centered(BitWriter& w, uint32_t x, uint32_t r) {
    if (r <= 1) return;
    int k = 31 - __builtin_clz(r);
    uint32_t u = (uint32_t(2) << k) - r;  // number of k-bit codewords
    uint32_t shift = (r - u) / 2;
    uint32_t y = x >= shift ? x - shift : x + r - shift;
    if (y < u) w.put(y, k);
    else w.put(y + u, k + 1);
}

inline uint32_t get_centered(BitReader& rd, uint32_t r) {
    if (r <= 1) return 0;
    int k = 31 - __builtin_clz(r);
    uint32_t u = (uint32_t(2) << k) - r;
    uint32_t shift = (r - u) / 2;
    uint32_t y = rd.get(k);
    if (y >= u) y = ((y << 1) | rd.get(1)) - u;
    uint32_t x = y + shift;
    return x >= r ? x - r : x;
}

// v[0..m) strictly increasing, every value in [lo, hi].
inline void interp_encode(BitWriter& w, const uint32_t* v, size_t m, int64_t lo, int64_t hi) {
    if (m == 0) return;
    size_t mid = m / 2;
    int64_t low = lo + int64_t(mid);
    int64_t high = hi - int64_t(m - 1 - mid);
    put_centered(w, uint32_t(v[mid] - low), uint32_t(high - low + 1));
    interp_encode(w, v, mid, lo, int64_t(v[mid]) - 1);
    interp_encode(w, v + mid + 1, m - 1 - mid, int64_t(v[mid]) + 1, hi);
}

inline void interp_decode(BitReader& rd, uint32_t* v, size_t m, int64_t lo, int64_t hi) {
    if (m == 0) return;
    size_t mid = m / 2;
    int64_t low = lo + int64_t(mid);
    int64_t high = hi - int64_t(m - 1 - mid);
    if (high < low) throw std::runtime_error("corrupt block");
    v[mid] = uint32_t(low + get_centered(rd, uint32_t(high - low + 1)));
    interp_decode(rd, v, mid, lo, int64_t(v[mid]) - 1);
    interp_decode(rd, v + mid + 1, m - 1 - mid, int64_t(v[mid]) + 1, hi);
}

}  // namespace pith
