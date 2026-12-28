// Deflate, taken apart and put back bit for bit. A PNG, ZIP or Word file holds
// its data as deflate, and two programs rarely write it the same way, so the
// only way to get the same file back is to keep every choice the writer made:
// each block's kind and code lengths, each literal or match, and the spare bits.
// Rebuilding uses no one else's compression library.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdexcept>
#include <vector>

namespace pith {
namespace deflate {

struct Token {
    uint16_t len;   // 0 for a literal
    uint16_t dist;  // the literal's byte when len is 0
    uint8_t odd;    // 258 written the long way, as code 284 with all its extra bits
};

struct Block {
    uint8_t type = 0;  // 0 stored, 1 fixed codes, 2 its own codes
    uint8_t last = 0;
    uint8_t pad = 0;  // stored: the bits skipped to reach a byte
    uint32_t tokens = 0, stored = 0;  // how many tokens, or how many stored bytes
    // type 2: the header as it was written
    uint16_t lits = 0;
    uint8_t dists = 0, lengths = 0;
    uint8_t length_lengths[19] = {};
    std::vector<uint8_t> runs, extra;  // the code length symbols and their extra bits
};

struct Stream {
    std::vector<Block> blocks;
    std::vector<Token> tokens;
    std::vector<uint8_t> plain;
    uint8_t tail = 0;  // the spare bits of the last byte
    size_t used = 0;   // bytes the stream took
};

const uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
const uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

inline void bad() { throw std::runtime_error("corrupt block"); }

// A canonical Huffman code, read a bit at a time, and written from the same lengths.
struct Code {
    uint16_t count[16] = {}, symbol[288] = {}, bits[288] = {};
    uint8_t len[288] = {};
    void make(const uint8_t* lengths, size_t n) {
        for (auto& c : count) c = 0;
        for (size_t i = 0; i < 288; i++) len[i] = i < n ? lengths[i] : 0;
        for (size_t i = 0; i < n; i++) count[len[i]]++;
        count[0] = 0;
        int left = 1;
        for (int b = 1; b < 16; b++)
            if ((left = 2 * left - count[b]) < 0) bad();  // more codes than there is room for
        uint16_t at[16] = {}, next[16] = {};
        for (int b = 1; b < 15; b++) at[b + 1] = uint16_t(at[b] + count[b]);
        for (int b = 1, code = 0; b < 16; b++) code = (code + count[b - 1]) << 1, next[b] = uint16_t(code);
        for (size_t i = 0; i < n; i++)
            if (len[i]) {
                symbol[at[len[i]]++] = uint16_t(i);
                uint16_t c = next[len[i]]++, r = 0;
                for (int b = 0; b < len[i]; b++) r = uint16_t(r << 1 | (c >> b & 1));  // deflate sends codes backwards
                bits[i] = r;
            }
    }
};

struct BitsIn {
    const uint8_t* at;
    size_t n, used = 0;
    uint32_t held = 0;
    int have = 0;
    uint32_t get(int k) {  // k <= 16
        while (have < k) {
            if (used == n) bad();
            held |= uint32_t(at[used++]) << have;
            have += 8;
        }
        const uint32_t v = held & ((1u << k) - 1);
        held >>= k;
        have -= k;
        return v;
    }
    int symbol(const Code& c) {
        int code = 0, first = 0, index = 0;
        for (int b = 1; b < 16; b++) {
            code |= int(get(1));
            const int count = c.count[b];
            if (code - first < count) return c.symbol[index + code - first];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        bad();
        return 0;
    }
};

struct BitsOut {
    std::vector<uint8_t>& out;
    uint32_t held = 0;
    int have = 0;
    void put(uint32_t v, int k) {  // k <= 16
        held |= v << have;
        have += k;
        while (have >= 8) out.push_back(uint8_t(held)), held >>= 8, have -= 8;
    }
    void symbol(const Code& c, size_t s) {
        if (s >= 288 || !c.len[s]) bad();
        put(c.bits[s], c.len[s]);
    }
};

inline void fixed_codes(Code& lit, Code& dist) {
    uint8_t l[288], d[30];
    for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    for (auto& x : d) x = 5;
    lit.make(l, 288);
    dist.make(d, 30);
}

// The two codes a block's header describes.
inline void own_codes(const Block& b, Code& lit, Code& dist) {
    uint8_t all[288 + 32] = {};
    const size_t want = size_t(b.lits) + b.dists;
    size_t have = 0;
    for (size_t i = 0; i < b.runs.size(); i++) {
        const uint8_t s = b.runs[i];
        size_t times = 1;
        uint8_t v = s;
        if (s == 16) {
            if (!have) bad();
            v = all[have - 1], times = 3 + b.extra[i];
        } else if (s == 17) v = 0, times = 3 + b.extra[i];
        else if (s == 18) v = 0, times = 11 + b.extra[i];
        if (times > want - have) bad();
        while (times--) all[have++] = v;
    }
    if (have != want || !all[256]) bad();
    lit.make(all, b.lits);
    dist.make(all + b.lits, b.dists);
}

// Take apart one stream at the start of data. Stops at `most` bytes of plain data.
inline Stream open(const uint8_t* data, size_t size, size_t most) {
    Stream s;
    BitsIn in{data, size};
    Code lit, dist, lengths;
    do {
        Block b;
        b.last = uint8_t(in.get(1));
        b.type = uint8_t(in.get(2));
        if (b.type == 0) {
            b.pad = uint8_t(in.get(in.have & 7));
            const uint32_t len = in.get(16), not_len = in.get(16);
            if ((len ^ 0xffff) != not_len || len > most - s.plain.size()) bad();
            for (uint32_t i = 0; i < len; i++) s.plain.push_back(uint8_t(in.get(8)));
            b.stored = len;
        } else {
            if (b.type == 1) fixed_codes(lit, dist);
            else if (b.type == 2) {
                b.lits = uint16_t(257 + in.get(5));
                b.dists = uint8_t(1 + in.get(5));
                b.lengths = uint8_t(4 + in.get(4));
                if (b.lits > 286 || b.dists > 30) bad();
                for (int i = 0; i < b.lengths; i++) b.length_lengths[kOrder[i]] = uint8_t(in.get(3));
                lengths.make(b.length_lengths, 19);
                for (size_t have = 0; have < size_t(b.lits) + b.dists;) {
                    const int sym = in.symbol(lengths);
                    const uint32_t more = sym == 16 ? in.get(2) : sym == 17 ? in.get(3) : sym == 18 ? in.get(7) : 0;
                    b.runs.push_back(uint8_t(sym));
                    b.extra.push_back(uint8_t(more));
                    have += sym < 16 ? 1 : sym == 18 ? 11 + more : 3 + more;
                }
                own_codes(b, lit, dist);
            } else bad();
            for (;;) {
                const int sym = in.symbol(lit);
                if (sym == 256) break;
                Token t{0, uint16_t(sym), 0};
                if (sym < 256) {
                    if (s.plain.size() >= most) bad();
                    s.plain.push_back(uint8_t(sym));
                } else {
                    const int c = sym - 257;
                    if (c >= 29) bad();
                    const uint32_t more = in.get(kLenExtra[c]);
                    t.len = uint16_t(kLenBase[c] + more);
                    t.odd = c == 27 && more == 31;
                    const int d = in.symbol(dist);
                    if (d >= 30) bad();
                    t.dist = uint16_t(kDistBase[d] + in.get(kDistExtra[d]));
                    if (t.dist > s.plain.size() || t.len > most - s.plain.size()) bad();
                    for (size_t i = 0, from = s.plain.size() - t.dist; i < t.len; i++) s.plain.push_back(s.plain[from + i]);
                }
                s.tokens.push_back(t);
                b.tokens++;
            }
        }
        s.blocks.push_back(std::move(b));
        if (s.blocks.size() > size) bad();
    } while (!s.blocks.back().last);
    s.tail = uint8_t(in.get(in.have & 7));
    s.used = in.used;
    return s;
}

// Put it back together. plain is the data; tokens say how it was written.
inline void close(const Stream& s, std::vector<uint8_t>& out) {
    BitsOut to{out};
    Code lit, dist, lengths;
    size_t at = 0, next = 0;  // in plain, and in tokens
    for (const Block& b : s.blocks) {
        to.put(b.last, 1);
        to.put(b.type, 2);
        if (b.type == 0) {
            to.put(b.pad, (8 - to.have) & 7);
            if (b.stored > s.plain.size() - at || b.stored > 0xffff) bad();
            to.put(b.stored, 16);
            to.put(b.stored ^ 0xffff, 16);
            for (uint32_t i = 0; i < b.stored; i++) to.put(s.plain[at++], 8);
            continue;
        }
        if (b.type == 1) fixed_codes(lit, dist);
        else {
            to.put(uint32_t(b.lits - 257), 5);
            to.put(uint32_t(b.dists - 1), 5);
            to.put(uint32_t(b.lengths - 4), 4);
            for (int i = 0; i < b.lengths; i++) to.put(b.length_lengths[kOrder[i]], 3);
            lengths.make(b.length_lengths, 19);
            for (size_t i = 0; i < b.runs.size(); i++) {
                const uint8_t sym = b.runs[i];
                to.symbol(lengths, sym);
                if (sym >= 16) to.put(b.extra[i], sym == 16 ? 2 : sym == 17 ? 3 : 7);
            }
            own_codes(b, lit, dist);
        }
        if (b.tokens > s.tokens.size() - next) bad();
        for (uint32_t i = 0; i < b.tokens; i++) {
            const Token& t = s.tokens[next++];
            if (!t.len) {
                to.symbol(lit, t.dist & 255);
                at++;
                continue;
            }
            int c = 28, d = 29;
            while (c && kLenBase[c] > t.len) c--;
            if (t.odd) c = 27;
            while (d && kDistBase[d] > t.dist) d--;
            to.symbol(lit, size_t(257 + c));
            to.put(uint32_t(t.len - kLenBase[c]), kLenExtra[c]);
            to.symbol(dist, size_t(d));
            to.put(uint32_t(t.dist - kDistBase[d]), kDistExtra[d]);
            at += t.len;
        }
        to.symbol(lit, 256);
    }
    if (to.have) out.push_back(uint8_t(to.held | uint32_t(s.tail) << to.have));
}

// The choices zlib would make for this data at a level from 1 to 9: Pith's own
// copy of its matcher. A stream is kept as where it differs from these, so this
// is part of the format and may never change.
inline std::vector<Token> guess(const uint8_t* p, size_t n, int level, bool filtered, bool far = false) {
    static const uint16_t kHow[9][4] = {{4, 4, 8, 4}, {4, 5, 16, 8}, {4, 6, 32, 32}, {4, 4, 16, 16}, {8, 16, 32, 32},
                                        {8, 16, 128, 128}, {8, 32, 128, 256}, {32, 128, 258, 1024}, {32, 258, 258, 4096}};  // good, lazy, nice, chain
    if (level < 1 || level > 9) bad();
    const uint16_t* how = kHow[level - 1];
    const size_t kWindow = 32768, kAhead = 262, kFar = kWindow - kAhead;
    // A match of three from further back than this is not worth it to zlib. Some
    // builds of it, pngcrush's for one, take them anyway.
    const size_t too_far = far ? 32767 : 4096;
    std::vector<uint32_t> head(kWindow, 0), prev(kWindow, 0);
    std::vector<Token> out;
    size_t pos = 0, base = 0;  // base: where zlib's window starts. A place at or before it counts as none.
    size_t length = 2, start = 0;
    // Put pos in its chain and give back the place that was at the head of it.
    auto insert = [&](size_t at) -> size_t {
        const uint32_t h = (uint32_t(p[at]) << 10 ^ uint32_t(p[at + 1]) << 5 ^ p[at + 2]) & 32767;
        const uint32_t was = head[h];
        prev[at & 32767] = was;
        head[h] = uint32_t(at);
        return was;
    };
    auto longest = [&](size_t from, size_t best) {
        const size_t ahead = n - pos, most = ahead < 258 ? ahead : 258;
        const size_t nice = how[2] < ahead ? how[2] : ahead;
        const size_t limit = pos - base > kFar ? pos - kFar : base;
        unsigned chain = how[3];
        if (best >= how[0]) chain >>= 2;
        do {
            if (best < most && p[from + best] == p[pos + best] && p[from] == p[pos]) {
                size_t len = 0;
                while (len < most && p[from + len] == p[pos + len]) len++;
                if (len > best) {
                    start = from;
                    best = len;
                    if (len >= nice) break;
                }
            }
            from = prev[from & 32767];
        } while (from > limit && --chain != 0);
        return best < ahead ? best : ahead;
    };
    auto slide = [&] {
        if (pos - base >= kWindow + kFar && (n < base + 2 * kWindow ? n : base + 2 * kWindow) - pos < kAhead) base += kWindow;
    };
    auto near = [&](size_t at) { return at > base && pos - at <= kFar; };
    if (level <= 3) {
        while (pos < n) {
            slide();
            size_t at = 0;
            if (n - pos >= 3) at = insert(pos);
            size_t len = 2;
            if (near(at)) len = longest(at, 2);
            if (len >= 3) {
                out.push_back({uint16_t(len), uint16_t(pos - start), 0});
                if (len <= how[1] && n - pos - len >= 3)
                    for (size_t i = 1; i < len; i++) insert(pos + i);
                pos += len;
            } else {
                out.push_back({0, p[pos], 0});
                pos++;
            }
        }
        return out;
    }
    bool waiting = false;
    while (pos < n) {
        slide();
        size_t at = 0;
        if (n - pos >= 3) at = insert(pos);
        const size_t before = length, from = start;
        length = 2;
        if (near(at) && before < how[1]) {
            length = longest(at, before);
            if (length <= 5 && (filtered || (length == 3 && pos - start > too_far))) length = 2;
        }
        if (before >= 3 && length <= before) {
            out.push_back({uint16_t(before), uint16_t(pos - 1 - from), 0});
            const size_t end = pos - 1 + before;
            while (++pos < end)
                if (n - pos >= 3) insert(pos);
            waiting = false;
            length = 2;
        } else {
            if (waiting) out.push_back({0, p[pos - 1], 0});
            waiting = true;
            pos++;
        }
    }
    if (waiting) out.push_back({0, p[n - 1], 0});
    return out;
}

}  // namespace deflate
}  // namespace pith
