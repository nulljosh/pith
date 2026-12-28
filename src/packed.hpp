// Files that are packed already. A PNG is taken apart into a short recipe (how
// it was written) and the plain data inside, which Pith's own coders pack far
// smaller. Recipe and data give the same file back, byte for byte.
#pragma once
#include "deflate.hpp"
#include <cstring>
#include <string>

namespace pith {
namespace packed {

const size_t kMostPlain = size_t(64) << 20;  // the most a file may unfold to

struct Out {
    std::vector<uint8_t> b;
    void byte(uint32_t v) { b.push_back(uint8_t(v)); }
    void num(size_t v) {
        while (v >= 128) byte(v | 128), v >>= 7;
        byte(uint32_t(v));
    }
    void bytes(const uint8_t* p, size_t n) { num(n), b.insert(b.end(), p, p + n); }
};

struct In {
    const uint8_t* at;
    const uint8_t* end;
    uint8_t byte() {
        if (at == end) deflate::bad();
        return *at++;
    }
    size_t num(size_t most) {
        uint64_t v = 0;
        for (int shift = 0; shift < 35; shift += 7) {
            const uint8_t c = byte();
            v |= uint64_t(c & 127) << shift;
            if (!(c & 128)) {
                if (v > most) break;
                return size_t(v);
            }
        }
        deflate::bad();
        return 0;
    }
    const uint8_t* bytes(size_t& n, size_t most) {
        n = num(most);
        if (n > size_t(end - at)) deflate::bad();
        const uint8_t* p = at;
        at += n;
        return p;
    }
};

inline uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline void put_be32(std::vector<uint8_t>& out, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
}

inline uint32_t crc(const uint8_t* p, size_t n, uint32_t c = 0) {
    static const struct Table {
        uint32_t t[256];
        Table() {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t v = i;
                for (int k = 0; k < 8; k++) v = v >> 1 ^ (v & 1 ? 0xedb88320u : 0);
                t[i] = v;
            }
        }
    } table;
    c = ~c;
    for (size_t i = 0; i < n; i++) c = c >> 8 ^ table.t[(c ^ p[i]) & 255];
    return ~c;
}

inline uint32_t adler(const std::vector<uint8_t>& d) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < d.size();) {
        for (const size_t stop = d.size() - i > 5000 ? i + 5000 : d.size(); i < stop; i++) a += d[i], b += a;
        a %= 65521, b %= 65521;
    }
    return b << 16 | a;
}

// How a PNG's plain data is laid out, read from its own header.
struct Shape {
    size_t width = 0, height = 0, channels = 0;
    bool rows = false;  // 8 bits a channel and in order: the row filters can be undone
    size_t row() const { return width * channels; }
};

inline Shape shape_of(const uint8_t* head, size_t n) {
    static const uint8_t kSign[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    Shape s;
    if (n < 33 || memcmp(head, kSign, 8) || be32(head + 8) != 13 || memcmp(head + 12, "IHDR", 4)) return s;
    static const uint8_t kChannels[7] = {1, 0, 3, 1, 2, 0, 4};
    const size_t w = be32(head + 16), h = be32(head + 20);
    const uint8_t depth = head[24], colour = head[25], lace = head[28];
    if (colour > 6 || !kChannels[colour] || !w || !h || w > (1u << 24) || h > (1u << 24)) return s;
    s.width = w, s.height = h, s.channels = kChannels[colour];
    s.rows = depth == 8 && !lace && uint64_t(w * uint64_t(s.channels) + 1) * h <= kMostPlain;
    return s;
}

inline int paeth(int a, int b, int c) {
    const int pa = b > c ? b - c : c - b, pb = a > c ? a - c : c - a, q = a + b - 2 * c, pc = q < 0 ? -q : q;
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

// Undo (sign -1 is how a PNG was made, +1 gives the pixels back) one row's filter.
inline void filter_row(uint8_t kind, const uint8_t* in, const uint8_t* up, uint8_t* out, size_t n, size_t step, bool undo) {
    for (size_t i = 0; i < n; i++) {
        const uint8_t* px = undo ? out : in;  // the row of true pixels
        const int a = i >= step ? px[i - step] : 0, b = up ? up[i] : 0, c = i >= step && up ? up[i - step] : 0;
        const int guess = kind == 1 ? a : kind == 2 ? b : kind == 3 ? (a + b) / 2 : kind == 4 ? paeth(a, b, c) : 0;
        out[i] = uint8_t(undo ? in[i] + guess : in[i] - guess);
    }
}

inline std::string picture_head(size_t w, size_t h, bool colour) {
    return std::string(colour ? "P6 " : "P5 ") + std::to_string(w) + " " + std::to_string(h) + " 255\n";
}

// The data as Pith packs it: colour as one picture, what is left (alpha) as
// another, then each row's filter. Data that cannot be laid out stays as it is.
inline std::vector<uint8_t> lay(const Shape& s, const std::vector<uint8_t>& raw) {
    const size_t row = s.row();
    if (!s.rows || raw.size() != (row + 1) * s.height) return raw;
    std::vector<uint8_t> px(row * s.height), kinds(s.height);
    for (size_t y = 0; y < s.height; y++) {
        kinds[y] = raw[y * (row + 1)];
        if (kinds[y] > 4) return raw;
        filter_row(kinds[y], &raw[y * (row + 1) + 1], y ? &px[(y - 1) * row] : nullptr, &px[y * row], row, s.channels, true);
    }
    const size_t colour = s.channels >= 3 ? 3 : 1, rest = s.channels - colour, dots = s.width * s.height;
    std::vector<uint8_t> out;
    for (size_t part = 0; part < 2; part++) {
        const size_t from = part ? colour : 0, take = part ? rest : colour;
        if (!take) continue;
        const std::string head = picture_head(s.width, s.height, take == 3);
        out.insert(out.end(), head.begin(), head.end());
        for (size_t i = 0; i < dots; i++) out.insert(out.end(), &px[i * s.channels + from], &px[i * s.channels + from] + take);
    }
    out.insert(out.end(), kinds.begin(), kinds.end());
    return out;
}

inline std::vector<uint8_t> unlay(const Shape& s, const std::vector<uint8_t>& data) {
    const size_t row = s.row(), dots = s.width * s.height;
    const size_t colour = s.channels >= 3 ? 3 : 1, rest = s.channels - colour;
    const std::string first = picture_head(s.width, s.height, colour == 3), second = picture_head(s.width, s.height, false);
    if (data.size() != first.size() + (rest ? second.size() : 0) + dots * s.channels + s.height) deflate::bad();
    std::vector<uint8_t> px(row * s.height), raw((row + 1) * s.height);
    size_t at = 0;
    for (size_t part = 0; part < 2; part++) {
        const size_t from = part ? colour : 0, take = part ? rest : colour;
        if (!take) continue;
        at += part ? second.size() : first.size();
        for (size_t i = 0; i < dots; i++, at += take) memcpy(&px[i * s.channels + from], &data[at], take);
    }
    for (size_t y = 0; y < s.height; y++) {
        const uint8_t kind = data[at + y];
        if (kind > 4) deflate::bad();
        raw[y * (row + 1)] = kind;
        filter_row(kind, &px[y * row], y ? &px[(y - 1) * row] : nullptr, &raw[y * (row + 1) + 1], row, s.channels, false);
    }
    return raw;
}

// The token that starts at each place, or none.
inline std::vector<const deflate::Token*> places(const std::vector<deflate::Token>& g, size_t n) {
    std::vector<const deflate::Token*> at(n + 1, nullptr);
    size_t p = 0;
    for (const auto& t : g) at[p] = &t, p += t.len ? t.len : 1;
    return at;
}

inline bool same(const deflate::Token& a, const deflate::Token* b) { return b && a.len == b->len && a.dist == b->dist && !a.odd; }

// Where each token starts in the data: stored blocks take room without tokens.
inline std::vector<size_t> starts(const deflate::Stream& s) {
    std::vector<size_t> at;
    at.reserve(s.tokens.size());
    size_t p = 0, next = 0;
    for (const auto& b : s.blocks) {
        p += b.stored;
        for (uint32_t i = 0; i < b.tokens; i++) {
            at.push_back(p);
            const auto& t = s.tokens[next++];
            p += t.len ? t.len : 1;
        }
    }
    return at;
}

// The stream's choices as their differences from zlib's at the closest level.
inline void write_stream(const deflate::Stream& s, Out& o) {
    size_t best = ~size_t(0);
    int how = 0;
    std::vector<deflate::Token> guessed;
    const std::vector<size_t> where = starts(s);
    for (int filtered = 0; filtered < 2 && best; filtered++)
        for (int level : {6, 9, 1, 5, 4, 7, 8, 2, 3}) {
            auto g = deflate::guess(s.plain.data(), s.plain.size(), level, filtered);
            const auto at = places(g, s.plain.size());
            size_t miss = 0;
            for (size_t i = 0; i < s.tokens.size(); i++) miss += !same(s.tokens[i], at[where[i]]);
            if (miss < best) best = miss, how = level + 16 * filtered, guessed = std::move(g);
            if (!best) break;
        }
    o.byte(uint32_t(how));
    o.num(s.blocks.size());
    for (const auto& b : s.blocks) {
        o.byte(uint32_t(b.type | b.last << 2));
        if (b.type == 0) {
            o.byte(b.pad);
            o.num(b.stored);
            continue;
        }
        o.num(b.tokens);
        if (b.type != 2) continue;
        o.num(b.lits);
        o.byte(b.dists);
        o.byte(b.lengths);
        for (int i = 0; i < b.lengths; i++) o.byte(b.length_lengths[deflate::kOrder[i]]);
        o.bytes(b.runs.data(), b.runs.size());
        o.b.insert(o.b.end(), b.extra.begin(), b.extra.end());
    }
    o.byte(s.tail);
    const auto at = places(guessed, s.plain.size());
    Out misses;
    size_t count = 0, gap = 0;
    for (size_t i = 0; i < s.tokens.size(); i++) {
        const auto& t = s.tokens[i];
        if (same(t, at[where[i]])) gap++;
        else {
            misses.num(gap), misses.num(t.len), misses.num(t.dist), misses.byte(t.odd);
            count++, gap = 0;
        }
    }
    o.num(count);
    o.b.insert(o.b.end(), misses.b.begin(), misses.b.end());
}

// Do len bytes at p repeat the ones dist before them?
inline bool repeats(const std::vector<uint8_t>& d, size_t p, size_t dist, size_t len) {
    for (size_t k = 0; k < len; k++)
        if (d[p + k] != d[p + k - dist]) return false;
    return true;
}

// Read a recipe's stream back. plain is what the stream holds.
inline deflate::Stream read_stream(In& in, std::vector<uint8_t> plain) {
    deflate::Stream s;
    s.plain = std::move(plain);
    const size_t n = s.plain.size();
    const uint8_t how = in.byte();
    const auto guessed = deflate::guess(s.plain.data(), n, how & 15, how >> 4 & 1);
    const auto at = places(guessed, n);
    const size_t blocks = in.num(n + 1024);
    size_t total = 0;
    for (size_t i = 0; i < blocks; i++) {
        deflate::Block b;
        const uint8_t kind = in.byte();
        b.type = kind & 3, b.last = kind >> 2 & 1;
        if (b.type == 3) deflate::bad();
        if (b.type == 0) {
            b.pad = in.byte();
            b.stored = uint32_t(in.num(0xffff));
        } else {
            b.tokens = uint32_t(in.num(n));
            total += b.tokens;
            if (total > n) deflate::bad();
        }
        if (b.type == 2) {
            b.lits = uint16_t(in.num(286));
            b.dists = in.byte();
            b.lengths = in.byte();
            if (b.lits < 257 || !b.dists || b.dists > 30 || b.lengths < 4 || b.lengths > 19) deflate::bad();
            for (int k = 0; k < b.lengths; k++) b.length_lengths[deflate::kOrder[k]] = in.byte() & 7;
            size_t runs;
            const uint8_t* r = in.bytes(runs, 320);
            b.runs.assign(r, r + runs);
            for (size_t k = 0; k < runs; k++) b.extra.push_back(in.byte());
        }
        s.blocks.push_back(std::move(b));
    }
    s.tail = in.byte();
    size_t misses = in.num(total), gap = 0, p = 0;
    bool due = misses > 0;
    auto read_miss = [&] {
        deflate::Token t;
        t.len = uint16_t(in.num(258));
        t.dist = uint16_t(in.num(32768));
        t.odd = in.byte() & 1;
        if (t.len ? t.len < 3 || !t.dist || (t.odd && t.len != 258) : t.dist > 255 || t.odd) deflate::bad();
        return t;
    };
    if (due) gap = in.num(total);
    for (const auto& b : s.blocks) {
        if (b.stored > n - p) deflate::bad();
        p += b.stored;
        for (uint32_t i = 0; i < b.tokens; i++) {
            deflate::Token t;
            if (due && !gap) {
                t = read_miss();
                due = --misses > 0;
                if (due) gap = in.num(total);
            } else {
                if (due) gap--;
                if (p >= n || !at[p]) deflate::bad();
                t = *at[p];
            }
            const size_t len = t.len ? t.len : 1;
            if (len > n - p) deflate::bad();
            // the token has to say what the data says
            if (t.len ? t.dist > p || !repeats(s.plain, p, t.dist, t.len) : s.plain[p] != t.dist) deflate::bad();
            p += len;
            s.tokens.push_back(t);
        }
    }
    if (due || p != n) deflate::bad();
    return s;
}

// Take a PNG apart. False if it is not one Pith can put back exactly.
inline bool open_png(const uint8_t* file, size_t size, std::vector<uint8_t>& recipe, std::vector<uint8_t>& data) {
    const Shape shape = shape_of(file, size);
    if (!shape.channels) return false;
    size_t at = 8, first = 0, after = 0;
    std::vector<uint8_t> joined;
    std::vector<size_t> pieces;
    while (size - at >= 12) {
        const size_t len = be32(file + at);
        if (len > size - at - 12) break;
        if (!memcmp(file + at + 4, "IDAT", 4)) {
            if (after && at != after) return false;  // not side by side
            if (crc(file + at + 4, len + 4) != be32(file + at + 8 + len)) return false;
            if (!after) first = at;
            joined.insert(joined.end(), file + at + 8, file + at + 8 + len);
            pieces.push_back(len);
            after = at + 12 + len;
        }
        at += 12 + len;
    }
    if (pieces.empty() || joined.size() < 6 || joined.size() > kMostPlain) return false;
    deflate::Stream s;
    try {
        s = deflate::open(joined.data() + 2, joined.size() - 6, kMostPlain);
    } catch (const std::exception&) { return false; }
    if (s.used != joined.size() - 6 || adler(s.plain) != be32(&joined[joined.size() - 4])) return false;
    Out o;
    o.byte(1);  // a PNG
    o.bytes(file, first);
    o.bytes(file + after, size - after);
    o.num(pieces.size());
    for (size_t p : pieces) o.num(p);
    o.byte(joined[0]), o.byte(joined[1]);
    data = lay(shape, s.plain);
    o.byte(data != s.plain);
    write_stream(s, o);
    recipe = std::move(o.b);
    return true;
}



// And back. Throws if the recipe and the data do not make a file.
inline std::vector<uint8_t> close_png(const uint8_t* recipe, size_t size, std::vector<uint8_t> data) {
    In in{recipe, recipe + size};
    if (in.byte() != 1 || data.size() > kMostPlain + (size_t(1) << 25)) deflate::bad();
    size_t before, behind;
    const uint8_t* head = in.bytes(before, kMostPlain);
    const uint8_t* rest = in.bytes(behind, kMostPlain);
    const size_t count = in.num(size);
    std::vector<size_t> pieces;
    size_t total = 0;
    for (size_t i = 0; i < count; i++) {
        pieces.push_back(in.num(kMostPlain));
        total += pieces.back();
        if (total > kMostPlain) deflate::bad();
    }
    const uint8_t z0 = in.byte(), z1 = in.byte();
    const bool laid = in.byte() != 0;
    const Shape shape = shape_of(head, before);
    if (laid) {
        if (!shape.rows) deflate::bad();
        data = unlay(shape, data);
    }
    const deflate::Stream s = read_stream(in, std::move(data));
    if (in.at != in.end) deflate::bad();
    std::vector<uint8_t> joined = {z0, z1};
    deflate::close(s, joined);
    put_be32(joined, adler(s.plain));
    if (joined.size() != total) deflate::bad();
    std::vector<uint8_t> out(head, head + before);
    size_t at = 0;
    for (size_t len : pieces) {
        put_be32(out, uint32_t(len));
        const size_t from = out.size();
        out.insert(out.end(), {'I', 'D', 'A', 'T'});
        out.insert(out.end(), joined.begin() + at, joined.begin() + at + len);
        put_be32(out, crc(&out[from], len + 4));
        at += len;
    }
    out.insert(out.end(), rest, rest + behind);
    return out;
}

// Only a file that comes back exactly is ever packed this way.
inline bool whole(const uint8_t* file, size_t size, const std::vector<uint8_t>& recipe, const std::vector<uint8_t>& data) {
    try {
        const auto back = close_png(recipe.data(), recipe.size(), data);
        return back.size() == size && !memcmp(back.data(), file, size);
    } catch (const std::exception&) { return false; }
}

}  // namespace packed
}  // namespace pith
