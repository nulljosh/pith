// The model for the fast mode. The block is sorted and walked from the middle
// as usual, but each answer comes from two estimates, averaged, where the usual
// model blends up to seven and corrects the result.
//
// Integer arithmetic only, like the rest.
#pragma once
#include <cstddef>
#include <cstdint>

#include "model.hpp"

namespace pith {

struct FastModel {
    // Is this byte the same as the last one? By how the last eight guesses went,
    // and by the last byte and how many times in a row it has come, up to 3.
    Table<Prob> by_past, by_last;
    // If not, it is spelled out, top bit first, by the last byte and by the one
    // that came before it and was different.
    Table<Prob> after_last, after_other;

    explicit FastModel(size_t) {
        by_past.resize(256);
        by_last.resize(256 * 4);
        after_last.resize(65536);
        after_other.resize(65536);
    }

    // Write or read one answer. When reading, want is ignored.
    template <class Coder>
    static int answer(Coder& c, int want, Prob& a, Prob& b) {
        const int bit = c.code(want, uint32_t(squash((stretch(a.p()) + stretch(b.p())) / 2)));
        a.update(bit);
        b.update(bit);
        return bit;
    }

    // Write or read count bytes, the first at b and each next one step (1 or
    // -1) further on, as if there were zeros before the first.
    template <class Coder>
    void walk(Coder& c, uint8_t* b, ptrdiff_t step, size_t count, Progress* progress = nullptr) {
        size_t last = 0, other = 0, run = 0, past = 0;
        for (size_t i = 0; i < count; i++) {
            uint8_t& byte = b[ptrdiff_t(i) * step];
            const int hit = answer(c, byte == last, by_past[past], by_last[last * 4 + run]);
            past = (past << 1 | size_t(hit)) & 255;
            if (hit) {
                if (run < 3) run++;
            } else {
                size_t node = 1;  // a 1, then the bits so far
                for (int shift = 7; shift >= 0; shift--)
                    node = node * 2 + size_t(answer(c, byte >> shift & 1, after_last[last * 256 + node], after_other[other * 256 + node]));
                other = last, last = node - 256, run = 0;
            }
            byte = uint8_t(last);
            if (progress && (i % 8192 == 8191 || i + 1 == count)) progress->add(3 * (i % 8192 + 1));
        }
    }
};

}  // namespace pith
