// Binary STL, the file a 3D scanner or CAD program writes. Each triangle is 50
// bytes: a normal, three corners and two spare bytes. A corner is written out
// again for every triangle that touches it, and the normal follows from the
// corners. So: number the corners as they first appear, say which one a later
// corner is, guess where a new one lies, and work the normal out again. What is
// left goes into seven streams, each packed like a block of its own.
//
// Integer only, like the rest: the normals use our own float32, so every
// machine makes the same guess.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace pith {

// IEEE float32 on bit patterns, rounding to nearest even.
namespace soft {

struct Parts {
    uint64_t m;  // the value is m times 2 to the e
    int e;
    uint32_t sign;
};

inline Parts split(uint32_t a) {
    const int field = int(a >> 23 & 255);
    Parts p{a & 0x7FFFFFu, -149, a >> 31};
    if (field) p.m |= 1u << 23, p.e = field - 150;
    return p;
}

// The same with bit 23 set, unless it is zero.
inline Parts full(uint32_t a) {
    Parts p = split(a);
    if (p.m)
        while (!(p.m >> 23)) p.m <<= 1, p.e--;
    return p;
}

inline uint32_t join(uint32_t sign, int e, uint64_t m) {
    if (m == 0) return sign << 31;
    int top = 63;
    while (!(m >> top)) top--;
    const int shift = std::max(top - 23, -149 - e);
    uint64_t q = 0;
    if (shift <= 0) {
        q = m << -shift;
    } else if (shift < 64) {
        q = m >> shift;
        const uint64_t rest = m & ((uint64_t(1) << shift) - 1), half = uint64_t(1) << (shift - 1);
        if (rest > half || (rest == half && (q & 1))) q++;
    }
    e += shift;
    if (q >> 24) q >>= 1, e++;
    if (!(q >> 23)) return sign << 31 | uint32_t(q);
    if (e + 150 >= 255) return sign << 31 | 0x7F800000u;
    return sign << 31 | uint32_t(e + 150) << 23 | uint32_t(q & 0x7FFFFF);
}

inline uint32_t add(uint32_t a, uint32_t b) {
    Parts x = split(a), y = split(b);
    if (x.e < y.e) {
        const Parts t = x;
        x = y, y = t;
    }
    const int far = x.e - y.e, e = x.e - 32;
    const uint64_t big = x.m << 32;
    uint64_t little = y.m << 32;
    if (far >= 63) little = y.m != 0;
    else if (far) little = little >> far | uint64_t((little & ((uint64_t(1) << far) - 1)) != 0);
    if (x.sign == y.sign) return join(x.sign, e, big + little);
    if (big == little) return 0;
    return big > little ? join(x.sign, e, big - little) : join(y.sign, e, little - big);
}

inline uint32_t sub(uint32_t a, uint32_t b) { return add(a, b ^ 0x80000000u); }

inline uint32_t mul(uint32_t a, uint32_t b) {
    const Parts x = split(a), y = split(b);
    return join(x.sign ^ y.sign, x.e + y.e, x.m * y.m);
}

// b is not zero.
inline uint32_t div(uint32_t a, uint32_t b) {
    const Parts x = full(a), y = full(b);
    if (!x.m) return (x.sign ^ y.sign) << 31;
    const uint64_t top = x.m << 39, q = top / y.m;
    return join(x.sign ^ y.sign, x.e - y.e - 40, q << 1 | uint64_t(top % y.m != 0));
}

// a is not negative.
inline uint32_t root(uint32_t a) {
    Parts x = full(a);
    if (!x.m) return a;
    if (x.e & 1) x.m <<= 1, x.e--;
    uint64_t rest = x.m << 38, r = 0;
    for (uint64_t bit = uint64_t(1) << 62; bit; bit >>= 2) {
        if (rest >= r + bit) rest -= r + bit, r = (r >> 1) + bit;
        else r >>= 1;
    }
    return join(0, (x.e - 38) / 2 - 1, r << 1 | uint64_t(rest != 0));
}

}  // namespace soft

namespace mesh {

const size_t kTri = 50;
const size_t kRing = 8;       // neighbours kept for a corner, the newest
const size_t kLikely = 48;    // corners offered by position in a list
const uint8_t kFarBack = 255;  // or else counted back from the newest

// The most corners one block may number. Real meshes have about half as many as
// they have triangles. A block that wants more is packed the ordinary way, and a
// file that claims more is damaged: without this a few kilobytes could ask the
// reader for gigabytes.
inline size_t most_corners(size_t tris) { return 2 * tris + 1024; }
inline size_t most_numbers(size_t faces) { return faces + 1024; }

enum Stream { kRaw, kCodes, kFar, kPlaces, kPicks, kNormals, kSpares, kStreams };

struct Run {
    size_t gap, tris;  // bytes that are not triangles, then triangles
};

inline uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline void set32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}

// Float bits as a number that goes up with the float. Its own inverse.
inline uint32_t ordered(uint32_t u) { return u >> 31 ? u ^ 0x7FFFFFFFu : u; }
inline uint32_t zig(uint32_t d) { return d << 1 ^ (0u - (d >> 31)); }
inline uint32_t unzig(uint32_t z) { return z >> 1 ^ (0u - (z & 1)); }

// The normal of corners a, b, c (nine floats), the way most programs work it out.
inline void face_normal(const uint32_t* c, uint32_t* out) {
    using namespace soft;
    uint32_t u[3], w[3], n[3];
    for (int i = 0; i < 3; i++) u[i] = sub(c[3 + i], c[i]), w[i] = sub(c[6 + i], c[i]);
    for (int i = 0; i < 3; i++) n[i] = sub(mul(u[(i + 1) % 3], w[(i + 2) % 3]), mul(u[(i + 2) % 3], w[(i + 1) % 3]));
    const uint32_t length = root(add(add(mul(n[0], n[0]), mul(n[1], n[1])), mul(n[2], n[2])));
    const bool usable = length != 0 && (length & 0x7F800000u) != 0x7F800000u;
    for (int i = 0; i < 3; i++) out[i] = usable ? div(n[i], length) : 0;
}

struct Vertex {
    uint32_t at[3];
    // Corners that followed this one in a triangle, and that came before it,
    // with the third corner of that triangle.
    uint32_t to[kRing], from[kRing], across[kRing];
    uint32_t tos, froms;
};

// What both sides know after each triangle, so they make the same guesses.
struct State {
    std::vector<Vertex> v;
    uint32_t last[3] = {0, 0, 0};
    uint32_t last_normal[3] = {0, 0, 0};
    bool begun = false;

    template <class F>
    static void newest_first(const uint32_t* ring, uint32_t count, F f) {
        for (uint32_t j = 0; j < count && j < kRing; j++) f(ring[(count - 1 - j) % kRing]);
    }

    // The corners that corner k is likely to be, the likeliest first.
    size_t likely(const uint32_t* got, int k, uint32_t* out) const {
        size_t n = 0;
        auto put = [&](uint32_t i) {
            if (n == kLikely) return;
            for (int j = 0; j < k; j++)
                if (got[j] == i) return;
            for (size_t j = 0; j < n; j++)
                if (out[j] == i) return;
            out[n++] = i;
        };
        auto to = [&](uint32_t i, auto f) { newest_first(v[i].to, v[i].tos, f); };
        auto from = [&](uint32_t i, auto f) { newest_first(v[i].from, v[i].froms, f); };
        if (k == 0) {
            if (!begun) return 0;
            for (int c = 0; c < 3; c++) put(last[c]);
            for (int c = 0; c < 3; c++) from(last[c], put), to(last[c], put);
        } else if (k == 1) {
            from(got[0], put), to(got[0], put);
        } else {
            // First the corners that would close both edges with neighbours.
            from(got[1], [&](uint32_t i) {
                to(got[0], [&](uint32_t j) {
                    if (i == j) put(i);
                });
            });
            from(got[1], put), to(got[0], put), to(got[1], put), from(got[0], put);
        }
        return n;
    }

    // Where a new corner k is likely to be, as ordered numbers.
    void guess(const uint32_t* got, int k, uint32_t* p) const {
        if (k == 2) {
            // Across a shared edge the two triangles make a parallelogram, near enough.
            const Vertex& a = v[got[0]];
            for (uint32_t j = 0; j < a.froms && j < kRing; j++) {
                const uint32_t slot = (a.froms - 1 - j) % kRing;
                if (a.from[slot] != got[1]) continue;
                for (int i = 0; i < 3; i++)
                    p[i] = ordered(a.at[i]) + ordered(v[got[1]].at[i]) - ordered(v[a.across[slot]].at[i]);
                return;
            }
        }
        for (int i = 0; i < 3; i++)
            p[i] = k ? ordered(v[got[k - 1]].at[i]) : v.empty() ? 0 : ordered(v.back().at[i]);
    }

    uint32_t add(const uint32_t* at) {
        Vertex x{};
        for (int i = 0; i < 3; i++) x.at[i] = at[i];
        v.push_back(x);
        return uint32_t(v.size() - 1);
    }

    void close(const uint32_t* t) {
        for (int k = 0; k < 3; k++) {
            const uint32_t a = t[k], b = t[(k + 1) % 3], across = t[(k + 2) % 3];
            v[a].to[v[a].tos++ % kRing] = b;
            v[b].from[v[b].froms % kRing] = a;
            v[b].across[v[b].froms++ % kRing] = across;
        }
        for (int k = 0; k < 3; k++) last[k] = t[k];
        begun = true;
    }

    // The three normals a triangle may have been given: worked out, left at
    // zero, or the same as the one before.
    void normals(const uint32_t* corners, uint32_t (&want)[3][3]) const {
        face_normal(corners, want[0]);
        for (int i = 0; i < 3; i++) want[1][i] = 0, want[2][i] = last_normal[i];
    }
};

// Whether twelve words read as sensible numbers: not huge, not denormal.
inline bool sane(const uint8_t* r) {
    for (int k = 0; k < 12; k++) {
        const uint32_t w = get32(r + 4 * k), field = w >> 23 & 255;
        if (field > 167 || (field == 0 && (w & 0x7FFFFFFFu))) return false;
    }
    return true;
}

// A normal is one long, or left at zero. Text and padding are neither.
inline bool normal_like(const uint8_t* r) {
    const uint32_t x = get32(r), y = get32(r + 4), z = get32(r + 8);
    if (!((x | y | z) & 0x7FFFFFFFu)) return true;
    const uint32_t fx = x >> 23 & 255, fy = y >> 23 & 255, fz = z >> 23 & 255, top = std::max(fx, std::max(fy, fz));
    if (top < 126 || top > 127) return false;  // quick: no part over 1, one over a half
    const uint32_t length = soft::add(soft::add(soft::mul(x, x), soft::mul(y, y)), soft::mul(z, z));
    return length >= 0x3F7AE148u && length <= 0x3F828F5Cu;  // 0.98 to 1.02
}

inline bool starts(const uint8_t* r) {
    if (!normal_like(r)) return false;  // nearly every other byte ends here
    uint32_t any = 0;
    for (int k = 0; k < 48; k++) any |= r[k];
    if (!any) return false;
    for (size_t j = 0; j < 8; j++)
        if (!normal_like(r + j * kTri) || !sane(r + j * kTri) || memcmp(r + j * kTri + 48, r + 48, 2) != 0) return false;
    return true;
}

// Where the triangles are. A run starts with eight that read as numbers, with
// normals and the same spare bytes, and goes on while they read and match. A wrong answer only
// costs size: what is not a triangle is kept as it is.
inline std::vector<Run> find_runs(const uint8_t* s, size_t n) {
    std::vector<Run> runs;
    size_t end = 0;  // of the last run
    for (size_t at = 0; at + 8 * kTri <= n;) {
        const uint8_t* r = s + at;
        if (!starts(r)) {
            at++;
            continue;
        }
        size_t tris = 8;
        while (at + (tris + 1) * kTri <= n && sane(r + tris * kTri) && memcmp(r + tris * kTri + 48, r + 48, 2) == 0) tris++;
        runs.push_back({at - end, tris});
        at += tris * kTri;
        end = at;
    }
    return runs;
}

// The slot of each corner seen so far, holding its number plus 1.
struct Seen {
    std::vector<uint32_t> slot;
    explicit Seen(size_t most) {
        size_t size = 16;
        while (size < 2 * most) size *= 2;
        slot.assign(size, 0);
    }
    uint32_t& find(const State& st, const uint32_t* at) {
        uint64_t h = at[0] * 0x9E3779B97F4A7C15u;
        h = (h ^ h >> 29 ^ at[1]) * 0xBF58476D1CE4E5B9u;
        h = (h ^ h >> 31 ^ at[2]) * 0x94D049BB133111EBu;
        size_t i = size_t(h >> 32) & (slot.size() - 1);
        while (slot[i] && memcmp(st.v[slot[i] - 1].at, at, 12) != 0) i = (i + 1) & (slot.size() - 1);
        return slot[i];
    }
};

inline void put_count(std::vector<uint8_t>& o, uint32_t v) {
    for (; v >= 0x80; v >>= 7) o.push_back(uint8_t(v) | 0x80);
    o.push_back(uint8_t(v));
}

// The first byte of every first number, then the second of every first number,
// and so on through the three columns.
inline void put_planes(std::vector<uint8_t>& o, const std::vector<uint32_t> (&column)[3]) {
    for (const std::vector<uint32_t>& c : column)
        for (int shift = 24; shift >= 0; shift -= 8)
            for (uint32_t v : c) o.push_back(uint8_t(v >> shift));
}
inline uint32_t from_planes(const std::vector<uint8_t>& b, size_t rows, int column, size_t i) {
    const uint8_t* p = b.data() + size_t(column) * 4 * rows + i;
    return uint32_t(p[0]) << 24 | uint32_t(p[rows]) << 16 | uint32_t(p[2 * rows]) << 8 | uint32_t(p[3 * rows]);
}

// Take the block apart. runs is from find_runs.
inline bool split(const uint8_t* s, size_t n, const std::vector<Run>& runs, std::vector<uint8_t> (&out)[kStreams]) {
    size_t total = 0;
    for (const Run& r : runs) total += r.tris;
    State st;
    Seen seen(3 * total);
    std::vector<uint32_t> places[3], normals[3];
    std::vector<uint8_t> high;  // the second spare byte of each triangle
    size_t pos = 0;
    for (const Run& r : runs) {
        out[kRaw].insert(out[kRaw].end(), s + pos, s + pos + r.gap);
        pos += r.gap;
        for (size_t t = 0; t < r.tris; t++, pos += kTri) {
            const uint8_t* rec = s + pos;
            uint32_t words[12], got[3] = {0, 0, 0}, list[kLikely], want[3][3];
            for (int k = 0; k < 12; k++) words[k] = get32(rec + 4 * k);
            for (int k = 0; k < 3; k++) {
                const uint32_t* corner = words + 3 + 3 * k;
                uint32_t& slot = seen.find(st, corner);
                if (slot) {
                    got[k] = slot - 1;
                    const size_t count = st.likely(got, k, list);
                    size_t j = 0;
                    while (j < count && list[j] != got[k]) j++;
                    out[kCodes].push_back(j < count ? uint8_t(j + 1) : kFarBack);
                    if (j == count) put_count(out[kFar], uint32_t(st.v.size() - 1 - got[k]));
                } else {
                    if (st.v.size() >= most_corners(total)) return false;
                    uint32_t p[3];
                    st.guess(got, k, p);
                    out[kCodes].push_back(0);
                    for (int i = 0; i < 3; i++) places[i].push_back(zig(ordered(corner[i]) - p[i]));
                    got[k] = st.add(corner);
                    slot = got[k] + 1;
                }
            }
            st.close(got);
            st.normals(words + 3, want);
            int best = 0, least = 1000;
            for (int w = 0; w < 3; w++) {
                int bits = 0;
                for (int i = 0; i < 3; i++)
                    for (uint32_t z = zig(ordered(words[i]) - ordered(want[w][i])); z; z >>= 1) bits++;
                if (bits < least) least = bits, best = w;
            }
            out[kPicks].push_back(uint8_t(best));
            for (int i = 0; i < 3; i++) {
                normals[i].push_back(zig(ordered(words[i]) - ordered(want[best][i])));
                st.last_normal[i] = words[i];
            }
            out[kSpares].push_back(rec[48]);
            high.push_back(rec[49]);
        }
    }
    out[kRaw].insert(out[kRaw].end(), s + pos, s + n);
    out[kSpares].insert(out[kSpares].end(), high.begin(), high.end());
    put_planes(out[kPlaces], places);
    put_planes(out[kNormals], normals);
    return true;
}

// The most each stream can be, for a block of n bytes with tris triangles.
inline size_t most(int stream, size_t n, size_t tris) {
    const size_t size[kStreams] = {n - kTri * tris, 3 * tris, 15 * tris, 36 * tris, tris, 12 * tris, 2 * tris};
    return size[stream];
}

// Put it back together. The streams may say anything: check all of it.
inline std::vector<uint8_t> join(const std::vector<Run>& runs, const std::vector<uint8_t> (&in)[kStreams], size_t n) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    size_t total = 0, used = 0;
    for (const Run& r : runs) {
        if (r.gap > n - used) damaged();
        used += r.gap;
        if (r.tris > (n - used) / kTri) damaged();
        used += r.tris * kTri;
        total += r.tris;
    }
    const size_t fresh_rows = in[kPlaces].size() / 12;
    if (in[kCodes].size() != 3 * total || in[kPicks].size() != total || in[kNormals].size() != 12 * total ||
        in[kSpares].size() != 2 * total || in[kRaw].size() != n - kTri * total || in[kPlaces].size() % 12 != 0 ||
        fresh_rows > most_corners(total))
        damaged();
    std::vector<uint8_t> out(n);
    State st;
    st.v.reserve(fresh_rows);  // no doubling on the way up
    size_t pos = 0, raw = 0, t = 0, fresh = 0, far = 0;
    auto keep = [&](size_t bytes) {
        if (bytes) memcpy(out.data() + pos, in[kRaw].data() + raw, bytes);
        pos += bytes, raw += bytes;
    };
    for (const Run& r : runs) {
        keep(r.gap);
        for (size_t i = 0; i < r.tris; i++, t++, pos += kTri) {
            uint32_t words[12], got[3] = {0, 0, 0}, list[kLikely], want[3][3];
            for (int k = 0; k < 3; k++) {
                uint32_t* corner = words + 3 + 3 * k;
                const uint8_t code = in[kCodes][3 * t + size_t(k)];
                if (code == 0) {
                    if (fresh >= fresh_rows) damaged();
                    uint32_t p[3];
                    st.guess(got, k, p);
                    for (int c = 0; c < 3; c++) corner[c] = ordered(p[c] + unzig(from_planes(in[kPlaces], fresh_rows, c, fresh)));
                    got[k] = st.add(corner);
                    fresh++;
                    continue;
                }
                if (code == kFarBack) {
                    uint32_t back = 0;
                    for (int shift = 0;; shift += 7) {
                        if (far >= in[kFar].size() || shift > 28) damaged();
                        const uint8_t b = in[kFar][far++];
                        back |= uint32_t(b & 0x7F) << shift;
                        if (!(b & 0x80)) break;
                    }
                    if (back >= st.v.size()) damaged();
                    got[k] = uint32_t(st.v.size() - 1 - back);
                } else {
                    if (code > st.likely(got, k, list)) damaged();
                    got[k] = list[code - 1];
                }
                for (int c = 0; c < 3; c++) corner[c] = st.v[got[k]].at[c];
            }
            st.close(got);
            st.normals(words + 3, want);
            const uint8_t pick = in[kPicks][t];
            if (pick > 2) damaged();
            for (int c = 0; c < 3; c++) {
                words[c] = ordered(ordered(want[pick][c]) + unzig(from_planes(in[kNormals], total, c, t)));
                st.last_normal[c] = words[c];
            }
            for (int k = 0; k < 12; k++) set32(out.data() + pos + 4 * k, words[k]);
            out[pos + 48] = in[kSpares][t];
            out[pos + 49] = in[kSpares][total + t];
        }
    }
    keep(n - pos);
    if (fresh != fresh_rows || far != in[kFar].size()) damaged();
    return out;
}

// A binary PLY keeps each corner once and then says which three make each
// triangle: a 3 and three numbers, 13 bytes. The same numbering and guessing
// works on the numbers alone. A new one is guessed to be the next not yet used.
const size_t kFace = 13;
enum FaceStream { kFaceRaw, kFaceCodes, kFaceFar, kFaceNew, kFaceStreams };

inline bool face(const uint8_t* r) {
    return r[0] == 3 && !((r[4] | r[8] | r[12]) & 0xF0);  // no number past 2 to the 28
}

inline std::vector<Run> find_faces(const uint8_t* s, size_t n) {
    std::vector<Run> runs;
    size_t end = 0;
    for (size_t at = 0; at + 8 * kFace <= n;) {
        size_t faces = 0;
        while (at + (faces + 1) * kFace <= n && face(s + at + faces * kFace)) faces++;
        if (faces < 8) {
            at++;
            continue;
        }
        runs.push_back({at - end, faces});
        at += faces * kFace;
        end = at;
    }
    return runs;
}

inline bool split_faces(const uint8_t* s, size_t n, const std::vector<Run>& runs, std::vector<uint8_t> (&out)[kFaceStreams]) {
    size_t total = 0;
    for (const Run& r : runs) total += r.tris;
    State st;
    Seen seen(3 * total);
    std::vector<uint32_t> fresh;
    uint32_t next = 0;  // one past the highest number so far
    size_t pos = 0;
    for (const Run& r : runs) {
        out[kFaceRaw].insert(out[kFaceRaw].end(), s + pos, s + pos + r.gap);
        pos += r.gap;
        for (size_t t = 0; t < r.tris; t++, pos += kFace) {
            uint32_t got[3] = {0, 0, 0}, list[kLikely];
            for (int k = 0; k < 3; k++) {
                const uint32_t number[3] = {get32(s + pos + 1 + 4 * k), 0, 0};
                uint32_t& slot = seen.find(st, number);
                if (slot) {
                    got[k] = slot - 1;
                    const size_t count = st.likely(got, k, list);
                    size_t j = 0;
                    while (j < count && list[j] != got[k]) j++;
                    out[kFaceCodes].push_back(j < count ? uint8_t(j + 1) : kFarBack);
                    if (j == count) put_count(out[kFaceFar], uint32_t(st.v.size() - 1 - got[k]));
                } else {
                    if (st.v.size() >= most_numbers(total)) return false;
                    out[kFaceCodes].push_back(0);
                    fresh.push_back(zig(number[0] - next));
                    next = std::max(next, number[0] + 1);
                    got[k] = st.add(number);
                    slot = got[k] + 1;
                }
            }
            st.close(got);
        }
    }
    out[kFaceRaw].insert(out[kFaceRaw].end(), s + pos, s + n);
    for (int shift = 24; shift >= 0; shift -= 8)
        for (uint32_t v : fresh) out[kFaceNew].push_back(uint8_t(v >> shift));
    return true;
}

inline size_t most_faces(int stream, size_t n, size_t faces) {
    const size_t size[kFaceStreams] = {n - kFace * faces, 3 * faces, 15 * faces, 12 * faces};
    return size[stream];
}

inline std::vector<uint8_t> join_faces(const std::vector<Run>& runs, const std::vector<uint8_t> (&in)[kFaceStreams], size_t n) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    size_t total = 0, used = 0;
    for (const Run& r : runs) {
        if (r.gap > n - used) damaged();
        used += r.gap;
        if (r.tris > (n - used) / kFace) damaged();
        used += r.tris * kFace;
        total += r.tris;
    }
    const size_t rows = in[kFaceNew].size() / 4;
    if (in[kFaceCodes].size() != 3 * total || in[kFaceRaw].size() != n - kFace * total || in[kFaceNew].size() % 4 != 0 ||
        rows > most_numbers(total))
        damaged();
    std::vector<uint8_t> out(n);
    State st;
    st.v.reserve(rows);
    uint32_t next = 0;
    size_t pos = 0, raw = 0, code_at = 0, fresh = 0, far = 0;
    auto keep = [&](size_t bytes) {
        if (bytes) memcpy(out.data() + pos, in[kFaceRaw].data() + raw, bytes);
        pos += bytes, raw += bytes;
    };
    for (const Run& r : runs) {
        keep(r.gap);
        for (size_t i = 0; i < r.tris; i++, pos += kFace) {
            uint32_t got[3] = {0, 0, 0}, list[kLikely];
            out[pos] = 3;
            for (int k = 0; k < 3; k++) {
                const uint8_t code = in[kFaceCodes][code_at++];
                if (code == 0) {
                    if (fresh >= rows) damaged();
                    const uint8_t* p = in[kFaceNew].data() + fresh;
                    const uint32_t z = uint32_t(p[0]) << 24 | uint32_t(p[rows]) << 16 | uint32_t(p[2 * rows]) << 8 | p[3 * rows];
                    const uint32_t number[3] = {next + unzig(z), 0, 0};
                    next = std::max(next, number[0] + 1);
                    got[k] = st.add(number);
                    fresh++;
                } else if (code == kFarBack) {
                    uint32_t back = 0;
                    for (int shift = 0;; shift += 7) {
                        if (far >= in[kFaceFar].size() || shift > 28) damaged();
                        const uint8_t b = in[kFaceFar][far++];
                        back |= uint32_t(b & 0x7F) << shift;
                        if (!(b & 0x80)) break;
                    }
                    if (back >= st.v.size()) damaged();
                    got[k] = uint32_t(st.v.size() - 1 - back);
                } else {
                    if (code > st.likely(got, k, list)) damaged();
                    got[k] = list[code - 1];
                }
                set32(out.data() + pos + 1 + 4 * k, st.v[got[k]].at[0]);
            }
            st.close(got);
        }
    }
    keep(n - pos);
    if (fresh != rows || far != in[kFaceFar].size()) damaged();
    return out;
}

}  // namespace mesh
}  // namespace pith
