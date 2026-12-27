// JPEG photos. The last step a JPEG takes, Huffman codes, leaves room. This
// reads the numbers back out of them and writes the numbers with a better model.
// The way back writes the same Huffman codes, so the file is the same byte for
// byte. Only the common kind: 8 bit, one Huffman scan with every colour in it.
// Anything else is left to the other models. No floating point, and no throwing
// on the way in: a web page cannot catch it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "coder.hpp"
#include "model.hpp"

namespace pith {
namespace jpeg {

const size_t kMostBlocks = size_t(1) << 21;  // of 8 by 8, so the numbers take 256 MB at most

struct Huff {
    bool set = false;
    int count[17] = {};
    uint8_t sym[256] = {};
    uint16_t code[256] = {};
    uint8_t len[256] = {};  // 0 for a symbol the table does not have
};

struct Comp {
    int id = 0, h = 1, v = 1, dc = 0, ac = 0;
    size_t wide = 0, high = 0;  // in blocks
    std::vector<int16_t> coef;  // 64 to a block, in the order the file has them
};

struct Frame {
    Huff huff[2][4];  // DC and AC
    Comp comp[4];
    int comps = 0;
    size_t mcu_wide = 0, mcu_high = 0, interval = 0;
    size_t start = 0;  // where the scan begins
};

inline bool starts(const uint8_t* s, size_t n) { return n > 3 && s[0] == 0xFF && s[1] == 0xD8 && s[2] == 0xFF; }

inline bool read_tables(const uint8_t* p, size_t n, Frame& f) {
    while (n > 0) {
        if (n < 17 || (p[0] >> 4) > 1 || (p[0] & 15) > 3) return false;
        Huff& h = f.huff[p[0] >> 4][p[0] & 15];
        h = Huff();
        size_t total = 0;
        for (int i = 1; i <= 16; i++) total += size_t(h.count[i] = p[i]);
        if (total > 256 || n < 17 + total) return false;
        uint32_t code = 0;
        size_t k = 0;
        for (int bits = 1; bits <= 16; bits++, code <<= 1) {
            for (int i = 0; i < h.count[bits]; i++, k++, code++) {
                if (code >= (uint32_t(1) << bits)) return false;
                h.sym[k] = p[17 + k];
                h.code[h.sym[k]] = uint16_t(code);
                h.len[h.sym[k]] = uint8_t(bits);
            }
        }
        h.set = true;
        p += 17 + total, n -= 17 + total;
    }
    return true;
}

// Everything up to the scan. No more than `most` blocks are made room for.
inline bool parse(const uint8_t* s, size_t n, size_t most, Frame& f) {
    if (!starts(s, n)) return false;
    size_t width = 0, height = 0;
    for (size_t at = 2; at + 4 <= n;) {
        if (s[at] != 0xFF) return false;
        const int mark = s[at + 1];
        const size_t len = size_t(s[at + 2]) << 8 | s[at + 3];
        if (len < 2 || len > n - at - 2) return false;
        const uint8_t* p = s + at + 4;
        const size_t size = len - 2;
        at += 2 + len;
        if (mark == 0xC4) {
            if (!read_tables(p, size, f)) return false;
        } else if (mark == 0xC0 || mark == 0xC1) {
            if (f.comps || size < 6 || p[0] != 8) return false;
            height = size_t(p[1]) << 8 | p[2];
            width = size_t(p[3]) << 8 | p[4];
            f.comps = p[5];
            if (!width || !height || f.comps < 1 || f.comps > 4 || size != 6 + 3 * size_t(f.comps)) return false;
            for (int i = 0; i < f.comps; i++) {
                Comp& c = f.comp[i];
                c.id = p[6 + 3 * i];
                c.h = p[7 + 3 * i] >> 4;
                c.v = p[7 + 3 * i] & 15;
                if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4) return false;
            }
        } else if (mark == 0xDD) {
            if (size != 2) return false;
            f.interval = size_t(p[0]) << 8 | p[1];
        } else if (mark == 0xDA) {
            if (!f.comps || size != 4 + 2 * size_t(f.comps) || p[0] != f.comps) return false;
            for (int i = 0; i < f.comps; i++) {
                Comp& c = f.comp[i];
                c.dc = p[2 + 2 * i] >> 4;
                c.ac = p[2 + 2 * i] & 15;
                if (p[1 + 2 * i] != c.id || c.dc > 3 || c.ac > 3 || !f.huff[0][c.dc].set || !f.huff[1][c.ac].set) return false;
            }
            const uint8_t* last = p + 1 + 2 * f.comps;
            if (last[0] != 0 || last[1] != 63 || last[2] != 0) return false;
            // A scan of one colour goes block by block, whatever it says.
            if (f.comps == 1) f.comp[0].h = f.comp[0].v = 1;
            int hmax = 1, vmax = 1;
            for (int i = 0; i < f.comps; i++) hmax = std::max(hmax, f.comp[i].h), vmax = std::max(vmax, f.comp[i].v);
            f.mcu_wide = (width + size_t(8 * hmax) - 1) / size_t(8 * hmax);
            f.mcu_high = (height + size_t(8 * vmax) - 1) / size_t(8 * vmax);
            size_t blocks = 0;
            for (int i = 0; i < f.comps; i++) {
                Comp& c = f.comp[i];
                c.wide = f.mcu_wide * size_t(c.h);
                c.high = f.mcu_high * size_t(c.v);
                blocks += c.wide * c.high;
            }
            if (blocks > std::min(most, kMostBlocks)) return false;
            for (int i = 0; i < f.comps; i++) f.comp[i].coef.assign(f.comp[i].wide * f.comp[i].high * 64, 0);
            f.start = at;
            return true;
        } else if (!((mark >= 0xE0 && mark <= 0xFE) || mark == 0xDB)) {
            return false;  // progressive, arithmetic, or not expected here
        }
    }
    return false;
}

// Every block in the order the scan has them, and each restart in its place.
// Stops as soon as either says no.
template <class Block, class Restart>
bool each_block(Frame& f, Block block, Restart restart) {
    size_t done = 0;
    for (size_t my = 0; my < f.mcu_high; my++) {
        for (size_t mx = 0; mx < f.mcu_wide; mx++, done++) {
            if (f.interval && done && done % f.interval == 0 && !restart(done / f.interval - 1)) return false;
            for (int i = 0; i < f.comps; i++) {
                Comp& c = f.comp[i];
                for (int y = 0; y < c.v; y++)
                    for (int x = 0; x < c.h; x++)
                        if (!block(i, &c.coef[((my * size_t(c.v) + size_t(y)) * c.wide + mx * size_t(c.h) + size_t(x)) * 64])) return false;
            }
        }
    }
    return true;
}

struct BitsIn {
    const uint8_t* s;
    size_t n, at;
    uint32_t held = 0;
    int left = 0;
    bool ok = true;
    int bit() {
        if (!left) {
            // A marker, or the end of the input, means the scan is over.
            if (at >= n || (s[at] == 0xFF && (at + 1 >= n || s[at + 1] != 0))) return ok = false, 0;
            held = s[at];
            at += held == 0xFF ? 2 : 1;
            left = 8;
        }
        return int(held >> --left & 1);
    }
    int bits(int k) {
        int v = 0;
        while (k-- > 0) v = v * 2 + bit();
        return v;
    }
    int symbol(const Huff& h) {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 16; len++) {
            code |= bit();
            if (code - first < h.count[len]) return h.sym[index + code - first];
            index += h.count[len];
            first = (first + h.count[len]) << 1;
            code <<= 1;
        }
        return ok = false, 0;
    }
    // The rest of a last byte is all ones.
    bool align() {
        const uint32_t mask = (uint32_t(1) << left) - 1;
        left = 0;
        return (held & mask) == mask;
    }
};

struct BitsOut {
    std::vector<uint8_t>& out;
    uint32_t held = 0;
    int have = 0;
    void put(uint32_t v, int k) {
        for (int i = k - 1; i >= 0; i--) {
            held = held << 1 | (v >> i & 1);
            if (++have == 8) {
                out.push_back(uint8_t(held));
                if (held == 0xFF) out.push_back(0);
                held = 0, have = 0;
            }
        }
    }
    void align() {
        if (have) put((uint32_t(1) << (8 - have)) - 1, 8 - have);
    }
};

// How many bits v takes.
inline int size_of(int v) {
    int k = 0;
    for (; v; v >>= 1) k++;
    return k;
}

inline int extend(int v, int k) { return k && v < (1 << (k - 1)) ? v - (1 << k) + 1 : v; }

// The numbers out of the scan. end is where it stopped.
inline bool read_scan(const uint8_t* s, size_t n, Frame& f, size_t& end) {
    BitsIn in{s, n, f.start};
    int last[4] = {};
    const bool read = each_block(
        f,
        [&](int i, int16_t* b) {
            const int k0 = in.symbol(f.huff[0][f.comp[i].dc]);
            if (k0 > 11) return false;
            last[i] += extend(in.bits(k0), k0);
            if (std::abs(last[i]) > 2047) return false;
            b[0] = int16_t(last[i]);
            for (int k = 1; k < 64 && in.ok;) {
                const int rs = in.symbol(f.huff[1][f.comp[i].ac]), size = rs & 15;
                if (!size) {
                    if (rs == 0xF0) {
                        k += 16;
                        continue;
                    }
                    if (rs) return false;
                    break;
                }
                k += rs >> 4;
                if (k > 63 || size > 10) return false;
                b[k++] = int16_t(extend(in.bits(size), size));
            }
            return in.ok;
        },
        [&](size_t turn) {
            if (!in.align() || in.at + 2 > n || s[in.at] != 0xFF || s[in.at + 1] != 0xD0 + (turn & 7)) return false;
            in.at += 2;
            return true;
        });
    if (!read || !in.align()) return false;
    end = in.at;
    return true;
}

// The scan again, added to out. False if the tables cannot say these numbers,
// or out would pass `most` bytes.
inline bool write_scan(Frame& f, std::vector<uint8_t>& out, size_t most) {
    BitsOut to{out};
    int last[4] = {};
    const bool wrote = each_block(
        f,
        [&](int i, int16_t* b) {
            const Huff &dc = f.huff[0][f.comp[i].dc], &ac = f.huff[1][f.comp[i].ac];
            auto symbol = [&](const Huff& h, int sym) {
                if (!h.len[sym]) return false;
                to.put(h.code[sym], h.len[sym]);
                return true;
            };
            auto number = [&](int v, int size) { to.put(uint32_t(v < 0 ? v - 1 : v), size); };
            const int diff = b[0] - last[i], k0 = size_of(std::abs(diff));
            last[i] = b[0];
            if (!symbol(dc, k0)) return false;
            number(diff, k0);
            int run = 0;
            for (int k = 1; k < 64; k++) {
                if (!b[k]) {
                    run++;
                    continue;
                }
                for (; run > 15; run -= 16)
                    if (!symbol(ac, 0xF0)) return false;
                const int size = size_of(std::abs(int(b[k])));
                if (size > 10 || !symbol(ac, run * 16 + size)) return false;
                number(b[k], size);
                run = 0;
            }
            if (run && !symbol(ac, 0)) return false;
            return out.size() <= most;
        },
        [&](size_t turn) {
            to.align();
            out.push_back(0xFF);
            out.push_back(uint8_t(0xD0 + (turn & 7)));
            return true;
        });
    to.align();
    return wrote && out.size() <= most;
}

// ---- the model -----------------------------------------------------------

struct Models {
    Prob count[4][12][64];     // how many of the 63 are not zero
    Prob zero[4][64][12][12];  // is this one not zero?
    Prob sign[4][64];
    Prob size[4][64][12][12];
    Prob rest[4][64][12];
};

template <class C>
int answer(C& c, Prob& p, int bit) {
    bit = c.code(bit, uint32_t(p.p()));
    p.update(bit);
    return bit;
}

// A number that is not zero, of no more than top + 1 bits. near says how big
// its neighbours are. When reading, v is ignored.
template <class C>
int number(C& c, Models& m, int i, int k, int near, int v, int top) {
    const int minus = answer(c, m.sign[i][k], v < 0), size = std::abs(v);
    int e = 0;
    while (e < top && answer(c, m.size[i][k][near][e], size >> (e + 1) != 0)) e++;
    int out = 1;
    for (int b = e - 1; b >= 0; b--) out = out * 2 + answer(c, m.rest[i][k][b], size >> b & 1);
    return minus ? -out : out;
}

// Write or read every number, each colour a row of blocks at a time, guessed
// from the block to the left and the block above.
template <class C>
bool code_numbers(C& c, Frame& f, Progress* progress) {
    std::vector<Models> models(1);
    Models& m = models[0];
    for (int i = 0; i < f.comps; i++) {
        Comp& comp = f.comp[i];
        for (size_t y = 0; y < comp.high; y++) {
            if (progress) progress->add(0);  // stops here if asked to
            for (size_t x = 0; x < comp.wide; x++) {
                int16_t* b = &comp.coef[(y * comp.wide + x) * 64];
                const int16_t* left = x ? b - 64 : nullptr;
                const int16_t* up = y ? b - comp.wide * 64 : nullptr;
                const int16_t* one = left ? left : up;
                const int16_t* two = up ? up : left;
                int count = 0, around = 0;
                for (int k = 1; k < 64; k++) {
                    count += b[k] != 0;
                    if (one) around += (one[k] != 0) + (two[k] != 0);
                }
                Prob* tree = m.count[i][size_of((around + 1) / 2)];
                int node = 1;
                for (int bit = 5; bit >= 0; bit--) node = node * 2 + answer(c, tree[node], count >> bit & 1);
                int left_over = node - 64;
                for (int k = 1; k < 64 && left_over > 0; k++) {
                    const int near = one ? std::min(11, size_of(std::abs(int(one[k])) + std::abs(int(two[k])))) : 0;
                    // If every place left must be filled, there is nothing to ask.
                    if (64 - k > left_over && !answer(c, m.zero[i][k][size_of(left_over)][near], b[k] != 0)) continue;
                    b[k] = int16_t(number(c, m, i, k, near, b[k], 9));
                    left_over--;
                }
                // The first number is the brightness of the whole block.
                const int guess = !one ? 0 : (one[0] + two[0]) / 2;
                const int near = left && up ? std::min(10, size_of(std::abs(left[0] - up[0]))) : 11;
                int diff = b[0] - guess;
                diff = answer(c, m.zero[i][0][0][near], diff != 0) ? number(c, m, i, 0, near, diff, 11) : 0;
                if (std::abs(guess + diff) > 2047) return false;
                b[0] = int16_t(guess + diff);
            }
        }
    }
    return true;
}

}  // namespace jpeg
}  // namespace pith
