// The model for pictures that are not packed yet: BMP files.
//
// A picture is a grid, so a dot looks like the ones beside it and in the row
// before, and its three colours rise and fall together. These blocks are not
// sorted. The two walks start in the middle and move outward, and for each byte
// ten simple guesses are made from the bytes round it that are already written.
// The guesses that were close nearby count for most. What is spelled out is how
// far off the blend of them was.
//
// Integer arithmetic only, like the rest.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "deep.hpp"
#include "model.hpp"

namespace pith {

const size_t kMaxRow = size_t(1) << 18;  // bytes in a row. The model keeps two rows of notes

// How the dots lie in a block.
struct Grid {
    size_t row = 0;    // bytes from one row to the next
    size_t dot = 0;    // bytes in a dot
    size_t start = 0;  // where the first whole row begins, less than a row in
    // False if n bytes cannot be laid out like this.
    bool real(size_t n) const {
        return (dot == 1 || dot == 3 || dot == 4) && row >= 4 * dot && row <= kMaxRow && row <= n / 2 && start < row;
    }
};

// Is this the start of a BMP with a whole number of bytes to a dot?
inline bool find_picture(const uint8_t* s, size_t n, Grid& grid) {
    if (n < 54 || s[0] != 'B' || s[1] != 'M') return false;
    auto four = [&](size_t i) { return uint32_t(s[i]) | uint32_t(s[i + 1]) << 8 | uint32_t(s[i + 2]) << 16 | uint32_t(s[i + 3]) << 24; };
    const uint32_t from = four(10), head = four(14), wide = four(18), bits = four(28) & 0xFFFF, how = four(30);
    if (head < 40 || from < 54 || from >= n || wide == 0 || wide > kMaxRow) return false;
    if (bits != 8 && bits != 24 && bits != 32) return false;
    if (how != 0 && !(how == 3 && bits == 32)) return false;  // packed already
    grid.dot = bits / 8;
    grid.row = (size_t(wide) * grid.dot + 3) / 4 * 4;
    grid.start = from % grid.row;
    return grid.real(n);
}

struct PictureModel {
    static const int kGuesses = 10;
    static const int kContexts = 9;
    static const int kInputs = 2 * kContexts;
    static const int32_t kMostWeight = (1 << 18) - 1;  // 65536 is 1

    const Grid grid;
    const size_t middle;           // which byte of its row the middle of the block is
    const size_t ring;             // two rows, for what is remembered about each byte
    size_t here = 0;               // the place in the ring of the byte being worked on
    std::vector<uint16_t> misses;  // how far off each guess was, in quarters
    std::vector<int8_t> left;      // and how far off the blend was
    Table<Note> notes[kContexts];
    std::vector<int32_t> by_noise, by_node;
    Corrector fix;
    int64_t asked = 0;
    int pace = 256;  // how fast the weights move: slower as more is known

    // What look() finds out about the next byte. Guesses are in quarters.
    int guess[kGuesses] = {};
    int center = 0;
    size_t noise = 0;
    size_t spot[kContexts] = {};

    PictureModel(size_t, const Grid& g, size_t mid)
        : grid(g), middle((mid + g.row - g.start) % g.row), ring(2 * g.row), misses(ring * size_t(kGuesses)), left(ring),
          by_noise(size_t(16 * 8 * kInputs), 6000), by_node(size_t(4 * 256 * kInputs), 6000), fix(4 * 256) {
        for (Table<Note>& t : notes) t.resize(1024 * 256);
    }

    // The place in the ring of the byte k back. k is no more than two rows.
    size_t slot(size_t k) const { return here >= k ? here - k : here + ring - k; }

    // A difference on a scale of 0 to 14, finest near none.
    static size_t level(int d) {
        const int a = abs(d), g = a < 3 ? a : a < 5 ? 3 : a < 9 ? 4 : a < 17 ? 5 : a < 41 ? 6 : 7;
        return size_t(d < 0 ? 7 + g : g);
    }
    // How rough it is round here, 0 to 15.
    static size_t loud(int sum) {
        static const int steps[15] = {0, 2, 4, 6, 9, 13, 18, 25, 35, 49, 70, 100, 150, 230, 400};
        size_t i = 0;
        while (i < 15 && sum > steps[i]) i++;
        return i;
    }

    static int blend(const int32_t* w, const int* x) {
        int32_t sum = 0;
        for (int k = 0; k < kInputs; k++) sum += (w[k] >> 4) * x[k];
        return squash(sum >> 12);
    }
    // Move the weights toward the inputs that were right. They stay under 4 so
    // that blend fits in 32 bits.
    static void lean(int32_t* w, const int* x, int err) {
        for (int k = 0; k < kInputs; k++) {
            const int32_t to = w[k] + ((x[k] * err + (1 << 11)) >> 12);
            w[k] = to < -kMostWeight ? -kMostWeight : to > kMostWeight ? kMostWeight : to;
        }
    }

    // Write or read count bytes, the first at b and each next one step (1 or
    // -1) further on. Going back, the picture is only upside down.
    template <class Coder>
    void walk(Coder& c, uint8_t* b, ptrdiff_t step, size_t count, Progress* progress = nullptr) {
        size_t column = step > 0 ? middle : (middle + grid.row - 1) % grid.row;
        for (size_t i = 0; i < count; i++) {
            const size_t seat = column % grid.dot, nth = step > 0 ? seat : grid.dot - 1 - seat;
            uint8_t& byte = b[ptrdiff_t(i) * step];
            look(b, step, i, nth);
            const int now = symbol(c, byte, nth);
            byte = uint8_t(now);
            for (int k = 0; k < kGuesses; k++) misses[here * size_t(kGuesses) + size_t(k)] = uint16_t(abs(guess[k] - 4 * now));
            left[here] = int8_t(uint8_t(now - center));
            here = here + 1 == ring ? 0 : here + 1;
            if (step > 0) column = column + 1 == grid.row ? 0 : column + 1;
            else column = column ? column - 1 : grid.row - 1;
            if (progress && (i % 8192 == 8191 || i + 1 == count)) progress->add(3 * (i % 8192 + 1));
        }
    }

    // Guess byte i of the walk from the ones before it. nth is how many bytes of
    // its dot are written already.
    void look(const uint8_t* b, ptrdiff_t step, size_t i, size_t nth) {
        auto back = [&](size_t k) { return i >= k ? int(b[ptrdiff_t(i - k) * step]) : 0; };
        const size_t d = grid.dot, r = grid.row;
        // Beside it, and in the row before: above, and one dot to each side.
        const int w = back(d), n = back(r), nw = back(r + d), ne = back(r - d);
        guess[0] = 4 * (w + n - nw);
        guess[1] = 4 * w;
        guess[2] = 4 * n;
        guess[3] = 4 * (w + ne - n);
        guess[4] = 2 * (w + n) + ne - nw;
        if (nth) {  // the same again, as the difference from the colour before
            const int q = back(1), dw = w - back(d + 1), dn = n - back(r + 1), dnw = nw - back(r + d + 1);
            guess[5] = 4 * (q + dw);
            guess[6] = 4 * (q + dn);
            guess[7] = 4 * (q + dw + dn - dnw);
            guess[8] = 4 * q + 2 * (dw + dn);
            guess[9] = (guess[0] + guess[7]) / 2;
        } else {
            guess[5] = 4 * (2 * w - back(2 * d));
            guess[6] = 4 * (2 * n - back(2 * r));
            guess[7] = 4 * ne;
            guess[8] = 2 * (w + ne);
            guess[9] = 2 * (w + n);
        }

        const size_t at_w = slot(d), at_n = slot(r), at_nw = slot(r + d), at_ne = slot(r - d);
        const uint16_t* m = misses.data();
        const size_t each = size_t(kGuesses);
        uint64_t sum = 0, total = 0;
        for (size_t k = 0; k < each; k++) {
            guess[k] = guess[k] < 0 ? 0 : guess[k] > 1020 ? 1020 : guess[k];
            const uint32_t miss = 4 + 2 * (uint32_t(m[at_w * each + k]) + m[at_n * each + k]) + m[at_nw * each + k] + m[at_ne * each + k];
            const uint32_t weight = (uint32_t(1) << 28) / (miss * miss);  // miss is under 6,200, so never 0
            sum += uint64_t(weight) * uint32_t(guess[k]);
            total += weight;
        }
        const int fine = int(sum / total);
        center = (fine + 2) >> 2;

        const int lw = left[at_w], ln = left[at_n];
        const int first = nth ? left[slot(1)] : lw, second = nth > 1 ? left[slot(2)] : ln;
        noise = loud(2 * (abs(lw) + abs(ln)) + abs(left[at_nw]) + abs(left[at_ne]));
        const size_t texture = loud(2 * (abs(w - nw) + abs(n - nw) + abs(ne - n)));
        spot[0] = nth + 4 * noise + 64 * size_t(fine & 3);
        spot[1] = nth + 4 * level(first) + 64 * noise;
        spot[2] = nth + 4 * level(first) + 64 * level(second);
        spot[3] = nth + 4 * level(lw) + 64 * level(ln);
        spot[4] = nth + 4 * level(w - center) + 64 * level(n - center);
        spot[5] = nth + 4 * level(ne - center) + 64 * level(nw - center);
        spot[6] = nth + 4 * level(guess[5] / 4 - center) + 64 * level(guess[0] / 4 - center);
        spot[7] = nth + 4 * size_t(center);
        spot[8] = nth + 4 * level(first) + 64 * texture;
    }

    // When reading, sym is ignored.
    template <class Coder>
    int symbol(Coder& c, int sym, size_t nth) {
        const int off = (sym - center + 128) & 255;  // 128 is right on
        asked += 8;
        if (asked > 32768) {
            const int64_t slower = (int64_t(256) << 15) / asked;
            pace = slower < 32 ? 32 : int(slower);
        }
        int node = 1;  // a 1, then the bits so far
        for (int shift = 7; shift >= 0; shift--) {
            Note* from[kContexts];
            int x[kInputs];
            for (int k = 0; k < kContexts; k++) {
                from[k] = &notes[k][spot[k] * 256 + size_t(node)];
                const int v = from[k]->p();
                x[k * 2] = stretch(v);
                x[k * 2 + 1] = (v - 32768) >> kNotes.shift[from[k]->seen];
            }
            const size_t leaf = nth * 256 + size_t(node);
            int32_t* w1 = &by_noise[(noise * 8 + size_t(shift)) * size_t(kInputs)];
            int32_t* w2 = &by_node[leaf * size_t(kInputs)];
            const int p1 = blend(w1, x), p2 = blend(w2, x);
            const int p = squash((stretch(p1) + stretch(p2)) / 2);
            const int bit = c.code(off >> shift & 1, uint32_t(fix.refine(p, leaf)));
            lean(w1, x, (((bit << 16) - p1) * pace) >> 10);
            lean(w2, x, (((bit << 16) - p2) * pace) >> 10);
            fix.learn(bit);
            const int goal = bit ? 65503 : 32;
            for (int k = 0; k < kContexts; k++) {
                Note& a = *from[k];
                const int was = a.p();
                a.odds = uint16_t((was + (((goal - was) * kNotes.rate[a.seen]) >> 16)) ^ 0x8000);
                a.seen = kNotes.seen[a.seen];
            }
            node = node * 2 + bit;
        }
        return (node - 256 - 128 + center) & 255;
    }
};

}  // namespace pith
