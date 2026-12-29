// Files that are packed already. A PNG, ZIP (so Word too) or gzip file is taken apart into a short recipe (how
// it was written) and the plain data inside, which Pith's own coders pack far
// smaller. A JPEG is coded anew by jpeg.hpp, and its code is kept as it is
// beside the recipe. Either way the same file comes back, byte for byte.
#pragma once
#include "deflate.hpp"
#include "jpeg.hpp"
#include <cstring>
#include <string>

namespace pith {
namespace packed {

const size_t kMostPlain = size_t(64) << 20;  // the most a block may unfold to
const size_t kMostParts = size_t(1) << 15;    // opened streams in one block, part of the format
const size_t kMostBlocks = size_t(1) << 18;   // deflate blocks in all of them, the same
const size_t kMostData = kMostPlain + (size_t(1) << 22);  // the plain data, with the pictures' headers
inline size_t recipe_most(size_t n) { return 2 * n + 65536; }  // for a block of n bytes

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

// The token zlib would start at each place, asked in order.
struct Walk {
    const std::vector<deflate::Token>& g;
    size_t next = 0, at = 0;
    const deflate::Token* operator()(size_t p) {
        while (next < g.size() && at < p) at += g[next].len ? g[next].len : 1, next++;
        return next < g.size() && at == p ? &g[next] : nullptr;
    }
};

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
// False, with nothing written, if it was plainly made some other way: the
// differences would cost more than opening it saves.
inline bool write_stream(const deflate::Stream& s, Out& o) {
    const std::vector<size_t> where = starts(s);
    // A long stream is first tried on its start, to find the level.
    const size_t look = s.plain.size() > (size_t(1) << 19) ? size_t(1) << 18 : s.plain.size();
    size_t seen = 0;
    while (seen < s.tokens.size() && where[seen] < look) seen++;
    auto misses_of = [&](const std::vector<deflate::Token>& g, size_t tokens) {
        Walk at{g};
        size_t miss = 0;
        for (size_t i = 0; i < tokens; i++) miss += !same(s.tokens[i], at(where[i]));
        return miss;
    };
    size_t best = ~size_t(0);
    int how = 0;
    std::vector<deflate::Token> guessed;
    for (int kind = 0; kind < 4 && best; kind++)  // bit 0 filtered, bit 1 far
        for (int level : {6, 1, 9, 5, 4, 7, 8, 2, 3}) {
            if (kind && level < 4) continue;  // the quick levels have no such choices
            auto g = deflate::guess(s.plain.data(), look, level, kind & 1, kind >> 1);
            const size_t miss = misses_of(g, seen);
            if (miss < best) best = miss, how = level + 16 * kind, guessed = std::move(g);
            if (!best) break;
        }
    if (best > seen / 3 + 8) return false;
    if (look < s.plain.size()) guessed = deflate::guess(s.plain.data(), s.plain.size(), how & 15, how >> 4 & 1, how >> 5 & 1);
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
    Walk at{guessed};
    Out misses;
    size_t count = 0, gap = 0;
    for (size_t i = 0; i < s.tokens.size(); i++) {
        const auto& t = s.tokens[i];
        if (same(t, at(where[i]))) gap++;
        else {
            misses.num(gap), misses.num(t.len), misses.num(t.dist), misses.byte(t.odd);
            count++, gap = 0;
        }
    }
    o.num(count);
    o.b.insert(o.b.end(), misses.b.begin(), misses.b.end());
    return true;
}

// Do len bytes at p repeat the ones dist before them?
inline bool repeats(const std::vector<uint8_t>& d, size_t p, size_t dist, size_t len) {
    for (size_t k = 0; k < len; k++)
        if (d[p + k] != d[p + k - dist]) return false;
    return true;
}

// Read a recipe's stream back. plain is what the stream holds.
inline deflate::Stream read_stream(In& in, std::vector<uint8_t> plain, size_t& used) {
    deflate::Stream s;
    s.plain = std::move(plain);
    const size_t n = s.plain.size();
    const uint8_t how = in.byte();
    if (how >= 64) deflate::bad();
    const auto guessed = deflate::guess(s.plain.data(), n, how & 15, how >> 4 & 1, how >> 5 & 1);
    Walk at{guessed};
    const size_t blocks = in.num(n + 1024);
    if (blocks > kMostBlocks - used) deflate::bad();
    used += blocks;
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
                const deflate::Token* g = p < n ? at(p) : nullptr;
                if (!g) deflate::bad();
                t = *g;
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
inline bool open_png(const uint8_t* file, size_t size, std::vector<uint8_t>& recipe, std::vector<uint8_t>& data, size_t& used) {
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
    if (s.blocks.size() > kMostBlocks - used) return false;
    used += s.blocks.size();
    Out o;
    o.byte(1);  // a PNG
    o.bytes(file, first);
    o.bytes(file + after, size - after);
    o.num(pieces.size());
    for (size_t p : pieces) o.num(p);
    o.byte(joined[0]), o.byte(joined[1]);
    data = lay(shape, s.plain);
    o.byte(data != s.plain);
    if (!write_stream(s, o)) return false;
    recipe = std::move(o.b);
    return true;
}



// And back. Throws if the recipe and the data do not make a file.
inline std::vector<uint8_t> close_png(const uint8_t* recipe, size_t size, std::vector<uint8_t> data, size_t most, size_t& used) {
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
    if (before > most || behind > most - before || total > most - before - behind || count > (most - before - behind - total) / 12) deflate::bad();
    const uint8_t z0 = in.byte(), z1 = in.byte();
    const bool laid = in.byte() != 0;
    const Shape shape = shape_of(head, before);
    if (laid) {
        if (!shape.rows) deflate::bad();
        data = unlay(shape, data);
    }
    const deflate::Stream s = read_stream(in, std::move(data), used);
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

// Where a ZIP entry's or a gzip file's deflate stream would start, if a header
// begins at `at`; 0 if none does.
inline size_t stream_at(const uint8_t* f, size_t size, size_t at) {
    auto le16 = [&](size_t i) { return size_t(f[i]) | size_t(f[i + 1]) << 8; };
    if (size - at >= 30 && f[at] == 'P' && f[at + 1] == 'K' && f[at + 2] == 3 && f[at + 3] == 4 && le16(at + 8) == 8) {
        const size_t from = at + 30 + le16(at + 26) + le16(at + 28);
        return from < size ? from : 0;
    }
    if (size - at >= 18 && f[at] == 0x1f && f[at + 1] == 0x8b && f[at + 2] == 8 && !(f[at + 3] & 0xe0)) {
        const uint8_t flags = f[at + 3];
        size_t from = at + 10;
        if (flags & 4) from += 2 + le16(at + 10);
        for (const int flag : {8, 16})  // a name, then a note, each ending in 0
            if (flags & flag)
                while (from < size && f[from++]) {}
        if (flags & 2) from += 2;
        return from < size ? from : 0;
    }
    return 0;
}

inline bool jpeg_starts(const uint8_t* f, size_t size) { return size > 3 && f[0] == 0xFF && f[1] == 0xD8 && f[2] == 0xFF; }

// A binary glTF (.glb) 3D model with PNG or JPEG pictures wrapped round it. Its
// JSON comes first and names the kind of each picture it holds.
inline bool textured(const uint8_t* f, size_t size) {
    if (size <= 20 || memcmp(f, "glTF\2\0\0\0", 8) != 0 || memcmp(f + 16, "JSON", 4) != 0) return false;
    const size_t len = size_t(f[12]) | size_t(f[13]) << 8 | size_t(f[14]) << 16 | size_t(f[15]) << 24;
    const std::string json(reinterpret_cast<const char*>(f) + 20, len < size - 20 ? len : size - 20);
    return json.find("\"image/png\"") != std::string::npos || json.find("\"image/jpeg\"") != std::string::npos;
}

// Is this the start of something that can be opened?
inline bool begins(const uint8_t* f, size_t size) {
    return textured(f, size) || jpeg_starts(f, size) || shape_of(f, size).channels || (size >= 30 && !memcmp(f, "PK\3\4", 4)) || (size >= 18 && stream_at(f, size, 0));
}

// How long the PNG at the start of f is, up to the end of its last chunk. 0 if there is none.
inline size_t png_length(const uint8_t* f, size_t size) {
    if (!shape_of(f, size).channels) return 0;
    for (size_t at = 8; size - at >= 12;) {
        const size_t len = be32(f + at);
        if (len > size - at - 12) return 0;
        const bool last = !memcmp(f + at + 4, "IEND", 4);
        at += 12 + len;
        if (last) return at;
    }
    return 0;
}

// Where to end a full block so that no JPEG is cut in two: the start of the
// one that runs past the end. 0 to leave the block as it is.
inline size_t cut_before_jpeg(const uint8_t* f, size_t n) {
    for (size_t at = 0; at + 3 < n;) {
        const uint8_t* next = static_cast<const uint8_t*>(memchr(f + at, 0xFF, n - 3 - at));
        if (!next) break;
        at = size_t(next - f);
        if (!jpeg_starts(f + at, n - at)) {
            at++;
            continue;
        }
        size_t reach = 0;
        const size_t len = jpeg::extent(f + at, n - at, reach);
        if (len > n - at) return at >= n / 4 ? at : 0;
        at += std::max<size_t>(1, len ? len : reach);
    }
    return 0;
}

// The most JPEG squares a block of n bytes may hold, so that the work it asks
// for goes by its size: part of the format. A photo has a square for each ten
// bytes or so, and a very poor one for each byte.
inline size_t squares_most(size_t n) { return n + 4096; }

// Take apart every PNG, JPEG and ZIP or gzip stream in a block. The bytes
// around them stay as they are. False if nothing opened. The JPEGs' codes go
// to `photos`, and `pictured` counts the bytes of the block they stood for.
inline bool open_file(const uint8_t* file, size_t size, std::vector<uint8_t>& recipe, std::vector<uint8_t>& data,
                      std::vector<uint8_t>& photos, size_t* pictured = nullptr, const jpeg::Run& run = jpeg::in_turn,
                      Progress* progress = nullptr) {
    Out o, parts;
    size_t kept = 0, count = 0, used = 0;  // file bytes accounted for, and deflate blocks
    data.clear();
    photos.clear();
    size_t squares = squares_most(size);  // of JPEG, still to spare
    for (size_t at = 0; at < size && count < kMostParts;) {
        if (const size_t len = file[at] == 137 ? png_length(file + at, size - at) : 0) {
            std::vector<uint8_t> how, plain;
            if (open_png(file + at, len, how, plain, used) && plain.size() <= kMostPlain - data.size()) {
                parts.bytes(file + kept, at - kept);
                parts.byte(1);
                parts.num(plain.size());
                parts.bytes(how.data(), how.size());
                data.insert(data.end(), plain.begin(), plain.end());
                kept = at += len;
                count++;
                continue;
            }
        }
        if (jpeg_starts(file + at, size - at)) {
            std::vector<uint8_t> frame, coded;
            int pad = 1;
            size_t len = 0, reach = 0;
            const size_t whole = jpeg::extent(file + at, size - at, reach);
            if (whole && whole <= size - at && jpeg::take(file + at, whole, frame, coded, pad, len, squares, run, progress)) {
                parts.bytes(file + kept, at - kept);
                parts.byte(2);
                parts.num(0);
                parts.byte(uint32_t(pad));
                parts.bytes(frame.data(), frame.size());
                parts.num(coded.size());
                photos.insert(photos.end(), coded.begin(), coded.end());
                if (pictured) *pictured += len;
                kept = at += len;
                count++;
                continue;
            }
            // Not one that can be opened: on to where reading it gave up.
            at += std::max<size_t>(1, reach);
            continue;
        }
        const size_t from = stream_at(file, size, at);
        if (!from) {
            at++;
            continue;
        }
        deflate::Stream s;
        try {
            s = deflate::open(file + from, size - from, kMostPlain - data.size());
        } catch (const std::exception&) {
            at++;
            continue;
        }
        // Deflate gained nothing here (a JPEG, say), so there is nothing to gain.
        if (s.used * 100 >= s.plain.size() * 97 || s.blocks.size() > kMostBlocks - used) {
            at = from + s.used;
            continue;
        }
        Out how;
        if (!write_stream(s, how)) {
            at = from + s.used;
            continue;
        }
        parts.bytes(file + kept, from - kept);
        parts.byte(0);
        parts.num(s.plain.size());
        parts.b.insert(parts.b.end(), how.b.begin(), how.b.end());
        data.insert(data.end(), s.plain.begin(), s.plain.end());
        kept = at = from + s.used;
        used += s.blocks.size();
        count++;
    }
    if (!count) return false;
    o.byte(2);
    o.num(count);
    o.b.insert(o.b.end(), parts.b.begin(), parts.b.end());
    o.bytes(file + kept, size - kept);
    recipe = std::move(o.b);
    return true;
}

// And back: at most `most` bytes, or it throws.
inline std::vector<uint8_t> close_file(const uint8_t* recipe, size_t size, const std::vector<uint8_t>& data, size_t most,
                                       const uint8_t* photos = nullptr, size_t photo_bytes = 0,
                                       const jpeg::Run& run = jpeg::in_turn, Progress* progress = nullptr) {
    In in{recipe, recipe + size};
    if (in.byte() != 2) deflate::bad();
    const size_t count = in.num(kMostParts);
    std::vector<uint8_t> out;
    size_t at = 0, used = 0, taken = 0, squares = squares_most(most);
    auto room = [&](size_t n) {
        if (n > most - out.size()) deflate::bad();
    };
    for (size_t i = 0; i < count; i++) {
        size_t before;
        const uint8_t* kept = in.bytes(before, most);
        room(before);
        out.insert(out.end(), kept, kept + before);
        const uint8_t kind = in.byte();
        const size_t len = in.num(data.size() - at);
        std::vector<uint8_t> plain(data.begin() + ptrdiff_t(at), data.begin() + ptrdiff_t(at + len));
        at += len;
        if (kind == 1) {
            size_t n;
            const uint8_t* how = in.bytes(n, size);
            const std::vector<uint8_t> png = close_png(how, n, std::move(plain), most - out.size(), used);
            out.insert(out.end(), png.begin(), png.end());
        } else if (kind == 0) {
            deflate::close(read_stream(in, std::move(plain), used), out);
            if (out.size() > most) deflate::bad();
        } else if (kind == 2 && !len) {
            const int pad = in.byte();
            size_t n;
            const uint8_t* frame = in.bytes(n, most);
            const size_t m = in.num(photo_bytes - taken);
            if (pad > 1) deflate::bad();
            jpeg::give(frame, n, photos + taken, m, pad, out, most - out.size(), squares, run, progress);
            taken += m;
        } else {
            deflate::bad();
        }
    }
    size_t behind;
    const uint8_t* rest = in.bytes(behind, most);
    room(behind);
    out.insert(out.end(), rest, rest + behind);
    if (in.at != in.end || at != data.size() || taken != photo_bytes) deflate::bad();
    return out;
}

// Only a file that comes back exactly is ever packed this way.
inline bool whole(const uint8_t* file, size_t size, const std::vector<uint8_t>& recipe, const std::vector<uint8_t>& data,
                  const std::vector<uint8_t>& photos, const jpeg::Run& run = jpeg::in_turn, Progress* progress = nullptr) {
    try {
        const auto back = close_file(recipe.data(), recipe.size(), data, size, photos.data(), photos.size(), run, progress);
        return back.size() == size && !memcmp(back.data(), file, size);
    } catch (const std::exception&) { return false; }
}

}  // namespace packed
}  // namespace pith
