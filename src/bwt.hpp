// Burrows-Wheeler transform over suffixes, with an implied end marker.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "sais.hpp"

namespace pith {

// Rows are the sorted suffixes of s + '$'. Row 0 is "$" itself.
// Returns the last column without the '$' entry; `primary` is the row it sat in.
inline std::vector<uint8_t> bwt_forward(const uint8_t* s, size_t n, uint32_t& primary) {
    std::vector<uint8_t> out(n);
    primary = 0;
    if (n == 0) return out;
    std::vector<int> sa = sa_is(s, int(n), 255);
    size_t k = 0;
    out[k++] = s[n - 1];
    for (size_t j = 0; j < n; j++) {
        if (sa[j] == 0) primary = uint32_t(j + 1);
        else out[k++] = s[sa[j] - 1];
    }
    return out;
}

// The way back, two bytes at a time. Nearly all the time goes on waiting for
// memory, since each row says where to look next and that is anywhere. So the
// rows are chained two characters apart, and what those two are is worked out
// from the row's own place in the sorted order, in small tables. b is let go
// as soon as the chain is made. b is refused unless the chain passes through
// every row, which is so for a true sort and for nothing else.
inline std::vector<uint8_t> bwt_inverse(std::vector<uint8_t> b, uint32_t primary) {
    const size_t n = b.size();
    if (n == 0) return {};
    if (primary == 0 || primary > n) throw std::runtime_error("bad primary index");
    const int closing = b[0];  // row 0 is "$" alone, so this is the end of the text
    // Where the rows that begin with each character start, and so where the
    // row one character earlier is.
    std::vector<uint32_t> first(257, 0);
    for (size_t i = 0; i < n; i++) first[size_t(b[i]) + 1]++;
    first[0] = 1;
    for (int c = 0; c < 256; c++) first[size_t(c) + 1] += first[size_t(c)];
    // Every row that begins with two characters, counted by which two.
    std::vector<uint32_t> pairs(65536, 0), at(first);
    auto each = [&](auto&& found) {
        for (size_t row = 0; row <= n; row++) {
            if (row == primary) continue;
            const int c = b[row - (row > primary)];
            const uint32_t before = at[size_t(c)]++;
            if (before == primary) continue;  // that one is the whole text
            found(uint32_t(row), size_t(b[before - (before > primary)]) << 8 | size_t(c));
        }
    };
    each([&](uint32_t, size_t two) { pairs[two]++; });
    // Rows of one pair are next to each other. ends has where each group
    // stops, with no gaps for pairs that never happen.
    std::vector<uint32_t> ends;
    std::vector<uint16_t> names;
    uint32_t sum = 0;
    for (size_t two = 0; two < 65536; two++) {
        if ((two & 255) == 0) sum = first[two >> 8] + (int(two >> 8) == closing);  // the last character alone sorts before its pairs
        const uint32_t count = pairs[two];
        pairs[two] = sum;
        if (count == 0) continue;
        sum += count;
        ends.push_back(sum);
        names.push_back(uint16_t(two));
    }
    ends.push_back(uint32_t(n) + 1);
    names.push_back(0);
    std::vector<uint32_t> chain(n + 1, 0);
    at = first;
    each([&](uint32_t row, size_t two) { chain[pairs[two]++] = row; });
    // Two rows have nothing two characters on: row 0 and the last character
    // alone. A chain that is whole ends on one of them at its last step, row 0
    // for an even count and the other for an odd one. A broken chain gets
    // there early, so send it from there to the wrong one, where it stays.
    if (n % 2 == 0) chain[0] = chain[first[size_t(closing)]] = first[size_t(closing)];
    std::vector<uint8_t>().swap(b);
    // Where in ends to start looking for a row, by its high bits.
    int shift = 0;
    while ((n >> shift) >= (size_t(1) << 17)) shift++;
    std::vector<uint32_t> near((n >> shift) + 1);
    for (size_t i = 0, k = 0; i < near.size(); i++) {
        while (ends[k] <= i << shift) k++;
        near[i] = uint32_t(k);
    }
    std::vector<uint8_t> out(n);
    uint32_t row = primary;
    for (size_t i = 0; i + 1 < n; i += 2) {
        size_t k = near[row >> shift];
        while (ends[k] <= row) k++;
        out[i] = uint8_t(names[k] >> 8);
        out[i + 1] = uint8_t(names[k]);
        row = chain[row];
    }
    if (n & 1) out[n - 1] = uint8_t(closing);
    if (row != (n & 1 ? first[size_t(closing)] : 0)) throw std::runtime_error("corrupt block");
    return out;
}

}  // namespace pith
