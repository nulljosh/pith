// JPEG. The picture in a JPEG is kept as whole numbers (how much of each wave
// is in each 8x8 square), written with a code that is quick but wasteful. The
// numbers are read back, predicted from the squares around them and coded far
// tighter, then written the JPEG way again: the same file, byte for byte.
// Baseline and progressive. Whole-number math only, so every machine agrees.
#pragma once
#include "coder.hpp"
#include "model.hpp"
#include <algorithm>
#include <cstring>
#include <functional>
#include <vector>

namespace pith {
namespace jpeg {

const size_t kMostBlocks = size_t(5) << 18;  // 8x8 squares in one JPEG: part of the format
const size_t kPart = size_t(1) << 16;        // squares that are worth a model of their own,
const size_t kParts = 8;                      // and the most of them: also the format
const size_t kMostScans = 64;
const size_t kVisits = 24;  // the scans together go over the squares at most this many times
// What keeps a few crafted bytes from asking for hours of work: a JPEG has a
// square or so for each of its bytes, never this many, and each one costs a
// block's room for squares something to start with. Both are the format.
const size_t kPerByte = 16;
const size_t kToll = 1024;
const size_t kSmallest = 512;  // a JPEG shorter than this is not worth trying: the packer's choice only

inline bool fits(size_t squares, size_t bytes, size_t room) {
    return squares <= uint64_t(kPerByte) * bytes + 64 && squares + kToll <= room;
}

inline void bad() { throw std::runtime_error("corrupt block"); }

// Does job(0) to job(n - 1), side by side when there are threads to spare.
using Run = std::function<void(size_t, const std::function<void(size_t)>&)>;
inline void in_turn(size_t n, const std::function<void(size_t)>& job) {
    for (size_t i = 0; i < n; i++) job(i);
}

// The order the 64 waves are written in: entry k is row*8 + column.
const uint8_t kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,
                             12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
                             35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
                             58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// ---- the file ------------------------------------------------------------

struct Huff {
    bool have = false;
    uint8_t count[17] = {};  // codes of each length
    uint8_t value[256] = {};
};

struct Comp {
    int id = 0, h = 0, v = 0, table = 0;
    size_t bw = 0, bh = 0;  // squares, filled out to whole groups
    size_t rw = 0, rh = 0;  // squares the picture reaches
    bool quantised = false;
    uint16_t q[64] = {};          // by row*8 + column
    std::vector<int16_t> coef;    // 64 a square, in the order they are written
};

struct Scan {
    int comps = 0, comp[4] = {};
    Huff dc[4], ac[4];  // for each of the scan's components
    int ss = 0, se = 63, ah = 0, al = 0;
    size_t restart = 0;
    size_t at = 0, len = 0;  // the coded data in the file
};

struct Picture {
    size_t width = 0, height = 0, mcux = 0, mcuy = 0;
    bool progressive = false;
    std::vector<Comp> comp;
    std::vector<Scan> scan;
    size_t length = 0;  // of the whole file, to the end marker
    size_t squares() const {
        size_t n = 0;
        for (const Comp& c : comp) n += c.bw * c.bh;
        return n;
    }
};

// How long the JPEG at the start of p is, by its markers alone: 0 if it is not
// one, n + 1 if it runs past the end. `reach` is how far was looked.
inline size_t extent(const uint8_t* p, size_t n, size_t& reach) {
    size_t at = 2;
    for (;;) {
        reach = at;
        if (at >= n) return n + 1;
        if (p[at] != 0xFF) return 0;
        while (at < n && p[at] == 0xFF) at++;
        if (at >= n) return n + 1;
        const uint8_t marker = p[at++];
        if (marker == 0xD9) return reach = at;
        if (marker < 0xC0 || (marker >= 0xD0 && marker <= 0xD8)) return 0;
        if (n - at < 2) return n + 1;
        const size_t len = size_t(p[at]) << 8 | p[at + 1];
        if (len < 2) return 0;
        if (len > n - at) return n + 1;
        at += len;
        if (marker == 0xDA) {
            while (at + 1 < n && !(p[at] == 0xFF && p[at + 1] != 0 && !(p[at + 1] >= 0xD0 && p[at + 1] <= 0xD7))) at++;
            if (at + 1 >= n) {
                reach = n;
                return n + 1;
            }
        }
    }
}

// Read the headers. False for anything this does not handle.
inline bool read_headers(const uint8_t* p, size_t n, Picture& out, size_t most_squares) {
    if (n < 4 || p[0] != 0xFF || p[1] != 0xD8 || p[2] != 0xFF) return false;
    Huff dc[4], ac[4];
    uint16_t quant[4][64] = {};
    bool quant_have[4] = {};
    size_t restart = 0, at = 2, visits = 0;
    for (;;) {
        if (at >= n || p[at] != 0xFF) return false;
        while (at < n && p[at] == 0xFF) at++;
        if (at >= n) return false;
        const uint8_t marker = p[at++];
        if (marker == 0xD9) break;
        if (marker < 0xC0 || (marker >= 0xD0 && marker <= 0xD8)) return false;
        if (n - at < 2) return false;
        const size_t len = size_t(p[at]) << 8 | p[at + 1];
        if (len < 2 || len > n - at) return false;
        const uint8_t* s = p + at + 2;
        const uint8_t* end = p + at + len;
        at += len;
        if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2) {
            if (!out.comp.empty() || end - s < 6 || s[0] != 8) return false;
            out.progressive = marker == 0xC2;
            out.height = size_t(s[1]) << 8 | s[2];
            out.width = size_t(s[3]) << 8 | s[4];
            const int count = s[5];
            if (!out.width || !out.height || count < 1 || count > 4 || end - s != 6 + 3 * count) return false;
            int hmax = 1, vmax = 1;
            out.comp.resize(size_t(count));
            for (int i = 0; i < count; i++) {
                Comp& c = out.comp[size_t(i)];
                c.id = s[6 + 3 * i];
                c.h = s[7 + 3 * i] >> 4;
                c.v = s[7 + 3 * i] & 15;
                c.table = s[8 + 3 * i];
                if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4 || c.table > 3) return false;
                hmax = std::max(hmax, c.h), vmax = std::max(vmax, c.v);
            }
            out.mcux = (out.width + 8 * size_t(hmax) - 1) / (8 * size_t(hmax));
            out.mcuy = (out.height + 8 * size_t(vmax) - 1) / (8 * size_t(vmax));
            size_t total = 0;
            for (Comp& c : out.comp) {
                c.bw = out.mcux * size_t(c.h);
                c.bh = out.mcuy * size_t(c.v);
                c.rw = ((out.width * size_t(c.h) + size_t(hmax) - 1) / size_t(hmax) + 7) / 8;
                c.rh = ((out.height * size_t(c.v) + size_t(vmax) - 1) / size_t(vmax) + 7) / 8;
                total += c.bw * c.bh;
                if (total > most_squares) return false;
            }
        } else if (marker == 0xC4) {
            while (s < end) {
                const int kind = s[0] >> 4, slot = s[0] & 15;
                if (kind > 1 || slot > 3 || end - s < 17) return false;
                Huff& h = kind ? ac[slot] : dc[slot];
                size_t total = 0, code = 0;
                for (int l = 1; l <= 16; l++) {
                    h.count[l] = s[l];
                    total += s[l];
                    code = (code + s[l]);
                    if (code > (size_t(1) << l)) return false;  // more codes than fit
                    code <<= 1;
                }
                s += 17;
                if (total > 256 || total > size_t(end - s)) return false;
                memcpy(h.value, s, total);
                h.have = true;
                s += total;
            }
        } else if (marker == 0xDB) {
            while (s < end) {
                const int wide = s[0] >> 4, slot = s[0] & 15;
                s++;
                if (wide > 1 || slot > 3 || end - s < 64 * (wide + 1)) return false;
                for (int k = 0; k < 64; k++) {
                    quant[slot][kZigzag[k]] = wide ? uint16_t(s[0] << 8 | s[1]) : s[0];
                    s += wide + 1;
                }
                quant_have[slot] = true;
            }
        } else if (marker == 0xDD) {
            if (end - s != 2) return false;
            restart = size_t(s[0]) << 8 | s[1];
        } else if (marker == 0xDA) {
            if (out.comp.empty() || end - s < 1 || out.scan.size() >= kMostScans) return false;
            Scan sc;
            sc.comps = s[0];
            if (sc.comps < 1 || sc.comps > int(out.comp.size()) || end - s != 4 + 2 * sc.comps) return false;
            size_t in_group = 0, seen = 0;
            for (int i = 0; i < sc.comps; i++) {
                const int id = s[1 + 2 * i], td = s[2 + 2 * i] >> 4, ta = s[2 + 2 * i] & 15;
                int c = -1;
                for (size_t k = 0; k < out.comp.size(); k++)
                    if (out.comp[k].id == id) c = int(k);
                if (c < 0 || td > 3 || ta > 3 || (seen >> c & 1)) return false;
                seen |= size_t(1) << c;
                sc.comp[i] = c;
                sc.dc[i] = dc[td];
                sc.ac[i] = ac[ta];
                Comp& cp = out.comp[size_t(c)];
                if (!cp.quantised) {
                    if (!quant_have[cp.table]) return false;
                    memcpy(cp.q, quant[cp.table], sizeof cp.q);
                    cp.quantised = true;
                }
                in_group += size_t(cp.h * cp.v);
                visits += sc.comps == 1 ? cp.rw * cp.rh : out.mcux * out.mcuy * size_t(cp.h * cp.v);
            }
            const uint8_t* t = s + 1 + 2 * sc.comps;
            sc.ss = t[0], sc.se = t[1], sc.ah = t[2] >> 4, sc.al = t[2] & 15;
            if (sc.comps > 1 && in_group > 10) return false;
            if (out.progressive) {
                if (sc.se > 63 || sc.ss > sc.se || (sc.ss == 0 && sc.se != 0) || (sc.ss && sc.comps != 1)) return false;
                if (sc.al > 13 || (sc.ah && sc.ah != sc.al + 1)) return false;
            } else if (sc.ss != 0 || sc.se != 63 || sc.ah || sc.al) {
                return false;
            }
            if (visits > kVisits * out.squares()) return false;
            sc.restart = restart;
            sc.at = at;
            // The data runs to the first marker that is not a restart.
            size_t i = at;
            while (i + 1 < n && !(p[i] == 0xFF && p[i + 1] != 0 && !(p[i + 1] >= 0xD0 && p[i + 1] <= 0xD7))) i++;
            if (i + 1 >= n) return false;
            sc.len = i - at;
            at = i;
            out.scan.push_back(sc);
        } else if ((marker >= 0xC3 && marker <= 0xCF) || marker == 0xDC) {
            return false;  // other kinds of JPEG
        }
    }
    out.length = at;
    return !out.scan.empty();
}

// ---- its own code --------------------------------------------------------

struct Reader {
    const uint8_t* p;
    size_t n, at = 0;
    uint32_t held = 0;
    int bits = 0;
    Reader(const uint8_t* d, size_t size) : p(d), n(size) {}
    int bit() {
        if (!bits) {
            if (at >= n) bad();
            held = p[at++];
            if (held == 0xFF) {
                if (at >= n || p[at] != 0) bad();
                at++;
            }
            bits = 8;
        }
        return int(held >> --bits & 1);
    }
    int take(int count) {
        int v = 0;
        while (count--) v = v * 2 + bit();
        return v;
    }
    int symbol(const Huff& h) {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l <= 16; l++) {
            code |= bit();
            const int count = h.count[l];
            if (code - first < count) return h.value[index + code - first];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        bad();
        return 0;
    }
    void restart(int which) {
        bits = 0;
        if (n - at < 2 || p[at] != 0xFF || p[at + 1] != 0xD0 + which) bad();
        at += 2;
    }
};

struct Writer {
    std::vector<uint8_t>& out;
    uint32_t held = 0;
    int bits = 0, pad;
    size_t most;
    Writer(std::vector<uint8_t>& o, int padding, size_t limit) : out(o), pad(padding), most(limit) {}
    void put(uint32_t v, int count) {
        for (int i = count - 1; i >= 0; i--) {
            held = held << 1 | (v >> i & 1);
            if (++bits == 8) {
                out.push_back(uint8_t(held));
                if (uint8_t(held) == 0xFF) out.push_back(0);
                held = 0, bits = 0;
                if (out.size() > most) bad();
            }
        }
    }
    void flush() {
        if (bits) put(pad ? 0xFF : 0, 8 - bits);
    }
    void restart(int which) {
        flush();
        out.push_back(0xFF);
        out.push_back(uint8_t(0xD0 + which));
        if (out.size() > most) bad();
    }
};

struct Codes {
    uint16_t code[256] = {};
    uint8_t len[256] = {};
    Codes() {}
    explicit Codes(const Huff& h) {
        uint32_t c = 0;
        int k = 0;
        for (int l = 1; l <= 16; l++) {
            for (int i = 0; i < h.count[l]; i++, k++, c++)
                if (!len[h.value[k]]) code[h.value[k]] = uint16_t(c), len[h.value[k]] = uint8_t(l);
            c <<= 1;
        }
    }
    void put(Writer& w, int symbol) const {
        if (!len[symbol]) bad();
        w.put(code[symbol], len[symbol]);
    }
};

inline int length_of(uint32_t v) {
    int n = 0;
    while (v) n++, v >>= 1;
    return n;
}

inline int extend(int v, int size) { return size && v < (1 << (size - 1)) ? v - (1 << size) + 1 : v; }

inline int16_t narrow(int v) {
    if (v < -32767 || v > 32767) bad();
    return int16_t(v);
}

// Go over a scan's squares in file order. each(component in scan, square) and
// restart(which) are called as the file would have them.
template <class Each, class Restart>
void walk_scan(Picture& pic, const Scan& sc, Each each, Restart restart) {
    size_t done = 0;
    int which = 0;
    auto group = [&]() {
        if (sc.restart && done && done % sc.restart == 0) restart(which), which = (which + 1) & 7;
        done++;
    };
    if (sc.comps == 1) {
        Comp& c = pic.comp[size_t(sc.comp[0])];
        for (size_t y = 0; y < c.rh; y++)
            for (size_t x = 0; x < c.rw; x++) {
                group();
                each(0, &c.coef[(y * c.bw + x) * 64]);
            }
        return;
    }
    for (size_t my = 0; my < pic.mcuy; my++)
        for (size_t mx = 0; mx < pic.mcux; mx++) {
            group();
            for (int i = 0; i < sc.comps; i++) {
                Comp& c = pic.comp[size_t(sc.comp[i])];
                for (int v = 0; v < c.v; v++)
                    for (int h = 0; h < c.h; h++)
                        each(i, &c.coef[((my * size_t(c.v) + size_t(v)) * c.bw + mx * size_t(c.h) + size_t(h)) * 64]);
            }
        }
}

// The numbers out of one scan's data.
inline void read_scan(Picture& pic, const Scan& sc, const uint8_t* data) {
    Reader r(data, sc.len);
    int last[4] = {};
    uint32_t run = 0;  // squares still to end at once
    for (int i = 0; i < sc.comps; i++)
        if ((sc.ss == 0 && !sc.ah && !sc.dc[i].have) || (sc.se && !sc.ac[i].have)) bad();
    walk_scan(
        pic, sc,
        [&](int i, int16_t* b) {
            if (sc.ss == 0) {
                if (sc.ah) {
                    if (r.bit()) b[0] = int16_t(b[0] | 1 << sc.al);
                    return;
                }
                const int size = r.symbol(sc.dc[i]);
                if (size > 15) bad();
                last[i] = narrow(last[i] + extend(r.take(size), size));
                b[0] = narrow(last[i] * (1 << sc.al));
                if (pic.progressive) return;
            }
            const Huff& h = sc.ac[i];
            int k = std::max(1, sc.ss);
            if (!sc.ah) {
                if (run) {
                    run--;
                    return;
                }
                for (; k <= sc.se; k++) {
                    const int s = r.symbol(h), zeros = s >> 4, size = s & 15;
                    if (size) {
                        k += zeros;
                        if (k > sc.se) bad();
                        b[k] = narrow(extend(r.take(size), size) * (1 << sc.al));
                    } else if (zeros == 15) {
                        k += 15;
                    } else {
                        if (pic.progressive) run = (uint32_t(1) << zeros) + uint32_t(r.take(zeros)) - 1;
                        else if (zeros) bad();
                        break;
                    }
                }
                return;
            }
            const int bit = 1 << sc.al;
            auto correct = [&](int16_t& v) {
                if (r.bit() && !(v & bit)) v = narrow(v + (v >= 0 ? bit : -bit));
            };
            if (!run) {
                for (; k <= sc.se; k++) {
                    const int s = r.symbol(h);
                    int zeros = s >> 4, fresh = 0;
                    if (s & 15) {
                        if ((s & 15) != 1) bad();
                        fresh = r.bit() ? bit : -bit;
                    } else if (zeros != 15) {
                        run = (uint32_t(1) << zeros) + uint32_t(r.take(zeros));
                        break;
                    }
                    for (; k <= sc.se; k++) {
                        if (b[k]) correct(b[k]);
                        else if (--zeros < 0) break;
                    }
                    if (fresh) {
                        if (k > sc.se) bad();
                        b[k] = int16_t(fresh);
                    }
                }
            }
            if (run) {
                for (; k <= sc.se; k++)
                    if (b[k]) correct(b[k]);
                run--;
            }
        },
        [&](int which) {
            r.restart(which);
            memset(last, 0, sizeof last);
            run = 0;
        });
}

// And back into one scan's data, as libjpeg writes it.
inline void write_scan(Picture& pic, const Scan& sc, int pad, std::vector<uint8_t>& out, size_t most) {
    Writer w(out, pad, most);
    Codes dc[4], ac[4];
    for (int i = 0; i < sc.comps; i++) dc[i] = Codes(sc.dc[i]), ac[i] = Codes(sc.ac[i]);
    int last[4] = {};
    uint32_t run = 0;                // squares that ended early, not yet written
    std::vector<uint8_t> late;       // bits that go after the next run
    const Codes* runs = &ac[0];      // the table the run is written with
    auto flush_run = [&]() {
        if (run) {
            const int size = length_of(run) - 1;
            runs->put(w, size << 4);
            w.put(run, size);
            run = 0;
        }
        for (uint8_t b : late) w.put(b, 1);
        late.clear();
    };
    auto value = [&](const Codes& t, int zeros, int v) {
        const int size = length_of(uint32_t(std::abs(v)));
        if (size > 15) bad();
        t.put(w, zeros << 4 | size);
        w.put(uint32_t(v < 0 ? v - 1 : v), size);
    };
    walk_scan(
        pic, sc,
        [&](int i, int16_t* b) {
            if (sc.ss == 0) {
                if (sc.ah) {
                    w.put(uint32_t(b[0] >> sc.al) & 1, 1);
                    return;
                }
                const int now = b[0] >> sc.al, diff = now - last[i];
                last[i] = now;
                const int size = length_of(uint32_t(std::abs(diff)));
                if (size > 15) bad();
                dc[i].put(w, size);
                w.put(uint32_t(diff < 0 ? diff - 1 : diff), size);
                if (pic.progressive) return;
            }
            const Codes& t = ac[i];
            runs = &t;
            const int from = std::max(1, sc.ss);
            if (!sc.ah) {
                int zeros = 0;
                for (int k = from; k <= sc.se; k++) {
                    const int size = std::abs(int(b[k])) >> sc.al;
                    if (!size) {
                        zeros++;
                        continue;
                    }
                    if (run) flush_run();
                    for (; zeros > 15; zeros -= 16) t.put(w, 0xF0);
                    value(t, zeros, b[k] < 0 ? -size : size);
                    zeros = 0;
                }
                if (zeros) {
                    if (!pic.progressive) t.put(w, 0);
                    else if (++run == 0x7FFF) flush_run();
                }
                return;
            }
            int mag[64], end = 0;  // end: the last wave that turns up in this scan
            for (int k = from; k <= sc.se; k++) {
                mag[k] = std::abs(int(b[k])) >> sc.al;
                if (mag[k] == 1) end = k;
            }
            std::vector<uint8_t> mine;
            int zeros = 0;
            for (int k = from; k <= sc.se; k++) {
                if (!mag[k]) {
                    zeros++;
                    continue;
                }
                while (zeros > 15 && k <= end) {
                    flush_run();
                    t.put(w, 0xF0);
                    zeros -= 16;
                    for (uint8_t bit : mine) w.put(bit, 1);
                    mine.clear();
                }
                if (mag[k] > 1) {
                    mine.push_back(uint8_t(mag[k] & 1));
                    continue;
                }
                flush_run();
                t.put(w, zeros << 4 | 1);
                w.put(b[k] < 0 ? 0 : 1, 1);
                for (uint8_t bit : mine) w.put(bit, 1);
                mine.clear();
                zeros = 0;
            }
            if (zeros || !mine.empty()) {
                run++;
                late.insert(late.end(), mine.begin(), mine.end());
                if (run == 0x7FFF || late.size() > 937) flush_run();
            }
        },
        [&](int which) {
            flush_run();
            w.restart(which);
            memset(last, 0, sizeof last);
        });
    flush_run();
    w.flush();
}

// ---- the model -----------------------------------------------------------

// round(c(u) * cos((2x+1) u pi / 16) * 4096), c(0) = 1/sqrt(2), c = 1 else.
const int kWave[8][8] = {
    {2896, 4017, 3784, 3406, 2896, 2276, 1567, 799},      {2896, 3406, 1567, -799, -2896, -4017, -3784, -2276},
    {2896, 2276, -1567, -4017, -2896, 799, 3784, 3406},   {2896, 799, -3784, -2276, 2896, 3406, -1567, -4017},
    {2896, -799, -3784, 2276, 2896, -3406, -1567, 4017},  {2896, -2276, -1567, 4017, -2896, -799, 3784, -3406},
    {2896, -3406, 1567, 799, -2896, 4017, -3784, 2276},   {2896, -4017, 3784, -3406, 2896, -2276, 1567, -799}};

enum { kCount, kEdges, kZero, kSize, kRest, kSign, kDc, kKinds };

struct Model {
    static const int kInputs = 8;
    const int bits;  // a small picture gets small tables
    std::vector<Prob> table[kInputs];
    Mixer<kInputs, 17, 8500> mix;
    Corrector last;
    explicit Model(size_t squares)
        : bits(std::max(10, std::min(18, length_of(uint32_t(squares)) + 5))), mix(kKinds * 2 * 64), last(kKinds * 2 * 64 * 16) {
        for (auto& t : table) t.resize(size_t(1) << bits);
    }

    static uint32_t hash(uint32_t a, uint32_t b) {
        uint32_t h = (a + 0x9E3779B9u) * 2654435761u;
        h ^= (b + 0x7F4A7C15u + (h >> 15)) * 2246822519u;
        return h ^ (h >> 13);
    }

    // One yes or no, told apart by the eight things in `c`.
    template <class C>
    int bit(C& coder, int b, int set, int sharp, const uint32_t (&c)[kInputs]) {
        for (int i = 0; i < kInputs; i++)
            mix.set(i, &table[i][hash(uint32_t(set), c[i]) >> (32 - bits)]);
        const int p = mix.mix(set);
        b = coder.code(b, uint32_t(last.refine(p, size_t(set) * 16 + size_t(sharp))));
        mix.learn(b);
        last.learn(b);
        return b;
    }

    // A size from 1 up: how many bits it has, one yes at a time, then the bits.
    // `expect` is eight times what it was thought to be.
    template <class C>
    int size(C& coder, int v, int chroma, int kind, const uint32_t (&c)[kInputs], int sharp, int expect) {
        const int want = v ? length_of(uint32_t(v)) : 0;
        int n = 1;
        while (n < 16) {
            uint32_t with[kInputs];
            for (int i = 0; i < kInputs; i++) with[i] = hash(c[i], uint32_t(n));
            const int against = expect >> n;
            with[kInputs - 1] = hash(uint32_t(against > 40 ? 40 : against), uint32_t(n * 2 + chroma + 100 * kind));
            if (!bit(coder, want > n, (kind * 2 + chroma) * 64 + std::min(n, 15), sharp, with)) break;
            n++;
        }
        int got = 1;
        const int against = expect >> (n - 1);
        const uint32_t like = uint32_t(against > 48 ? 48 : against);
        for (int i = n - 2; i >= 0; i--) {
            const uint32_t place = uint32_t(n * 32 + i);
            const bool top = i == n - 2;
            const uint32_t so = uint32_t(got < 8 ? got : 8);
            const uint32_t with[kInputs] = {hash(place, top ? c[0] : so),    hash(place, c[1]),
                                            hash(place, c[2]),               hash(place, like * 16 + so),
                                            hash(place, so + 60000),         hash(place, top ? c[3] : like + 70000),
                                            hash(place, top ? c[6] : c[0]),  hash(like * 16 + so, place + uint32_t(chroma) * 4096)};
            got = got * 2 + bit(coder, v >> i & 1, (kRest * 2 + chroma) * 64 + (kind == kDc ? 32 : 0) + std::min(i, 15), 0, with);
        }
        return got;
    }
};

// A size in half steps: how many bits, and whether it is in the upper half.
inline int fine(int v, int most) {
    const int n = length_of(uint32_t(v));
    const int s = n * 2 + (n > 1 ? v >> (n - 2) & 1 : 0);
    return s > most ? most : s;
}

inline int clip(int v, int most) { return v > most ? most : v; }
inline uint32_t signed_step(int v, int most) {
    const int s = clip(length_of(uint32_t(std::abs(v))), most);
    return uint32_t(v < 0 ? most - s : most + s);
}

// The edge lines of a square as pixels, which its neighbours guess their
// brightness from.
struct Edge {
    int64_t near[8], next[8];  // the outermost line and the one inside it
};

struct Square {
    int16_t* c;            // by the order written
    int32_t dq[64] = {};   // times its step, by row*8 + column
    void scale(const uint16_t* q) {
        for (int k = 0; k < 64; k++) {
            const int i = kZigzag[k];
            dq[i] = int32_t(std::max<int64_t>(-(1 << 20), std::min<int64_t>(1 << 20, int64_t(c[k]) * q[i])));
        }
    }
    // The pixels of columns (across = false) or rows a and b. Most waves are
    // not there, and the second half of a line mirrors the first.
    void lines(int a, int b, bool across, int64_t* one, int64_t* two) const {
        int64_t g[8] = {}, h[8] = {};
        for (int i = 0; i < 64; i++) {
            if (!dq[i]) continue;
            const int u = across ? i >> 3 : i & 7, v = across ? i & 7 : i >> 3;
            g[v] += int64_t(kWave[a][u]) * dq[i];
            h[v] += int64_t(kWave[b][u]) * dq[i];
        }
        for (int y = 0; y < 4; y++) {
            int64_t ge = 0, go = 0, he = 0, ho = 0;
            for (int v = 0; v < 8; v += 2) {
                ge += int64_t(kWave[y][v]) * g[v], go += int64_t(kWave[y][v + 1]) * g[v + 1];
                he += int64_t(kWave[y][v]) * h[v], ho += int64_t(kWave[y][v + 1]) * h[v + 1];
            }
            one[y] = ge + go, one[7 - y] = ge - go;
            two[y] = he + ho, two[7 - y] = he - ho;
        }
    }
};

// Code, or decode, the squares of one component from row `top` up to `bottom`.
// Nothing above `top` is looked at, so bands can be done side by side.
template <class C>
void model_comp(C& coder, Model& m, Comp& comp, int chroma, size_t top, size_t bottom, Progress* progress, uint64_t units,
                uint64_t& spent, uint64_t most_spent) {
    uint8_t zig_of[64];
    for (int k = 0; k < 64; k++) zig_of[kZigzag[k]] = uint8_t(k);
    const size_t w = comp.bw;
    const size_t all = w * (bottom - top);
    std::vector<uint8_t> count(all, 0), rows(all, 0), cols(all, 0), miss(all, 0);
    std::vector<Edge> below(w), beside(1);
    const int q0 = comp.q[0] ? comp.q[0] : 1;

    for (size_t y = top; y < bottom; y++) {
        if (progress) progress->add(units);
        for (size_t x = 0; x < w; x++) {
            const size_t at = (y - top) * w + x;
            const bool up = y > top;
            Square s;
            s.c = &comp.coef[(y * w + x) * 64];
            const int16_t* A = up ? s.c - w * 64 : nullptr;                      // above
            const int16_t* L = x ? s.c - 64 : nullptr;                           // left
            const int16_t* AL = x && up ? s.c - (w + 1) * 64 : nullptr;          // above left
            const int16_t* AR = up && x + 1 < w ? s.c - (w - 1) * 64 : nullptr;  // above right

            // How many of the 49 inner waves are there.
            int inner = 0;
            for (int i = 0; i < 64; i++)
                if (i / 8 && i % 8 && s.c[zig_of[i]]) inner++;
            const int na = A ? count[at - w] : -1, nl = L ? count[at - 1] : -1;
            const int guess = na >= 0 && nl >= 0 ? (na + nl + 1) / 2 : na >= 0 ? na : nl >= 0 ? nl : 24;
            const int nar = AR ? count[at - w + 1] : guess, nal = AL ? count[at - w - 1] : guess;
            {
                int node = 1;
                for (int i = 5; i >= 0; i--) {
                    const uint32_t n32 = uint32_t(node);
                    const uint32_t c[8] = {Model::hash(n32, uint32_t(guess)),
                                           Model::hash(n32, uint32_t((na + 1) * 64 + nl + 1)),
                                           Model::hash(n32, 999),
                                           Model::hash(n32, uint32_t(guess * 64 + nar)),
                                           Model::hash(n32, uint32_t(guess * 64 + nal)),
                                           Model::hash(n32, uint32_t((na + 1) / 4 * 64 + (nl + 1) / 4 + 4096)),
                                           Model::hash(n32, uint32_t(nar * 64 + nal + 8192)),
                                           Model::hash(n32, uint32_t(na * 64 + guess + 16384))};
                    node = node * 2 + m.bit(coder, inner >> i & 1, (kCount * 2 + chroma) * 64 + 5 - i, 0, c);
                }
                inner = node - 64;
                if (inner > 49) bad();
            }
            count[at] = uint8_t(inner);

            // The inner waves themselves.
            int left = inner, positions = 49;
            int mags[64] = {};  // of this square, by row*8 + column
            for (int k = 1; k < 64 && left; k++) {
                const int i = kZigzag[k], u = i % 8, v = i / 8;
                if (!u || !v) continue;
                const int a = A ? std::abs(int(A[k])) : -1, l = L ? std::abs(int(L[k])) : -1;
                const int al = AL ? std::abs(int(AL[k])) : -1, ar = AR ? std::abs(int(AR[k])) : -1;
                int sum = a >= 0 && l >= 0 ? 3 * a + 3 * l + (al >= 0 ? al : a) + (ar >= 0 ? ar : a)
                          : a >= 0 ? 8 * a : l >= 0 ? 8 * l : 4;
                const uint32_t pred = uint32_t(fine(sum, 30));
                // The waves written just before and after this one, in the squares above and to the left.
                int wide = 0;
                for (int j = k - 1; j <= k + 2 && j < 64; j++)
                    if (j != k && j) wide += (A ? std::abs(int(A[j])) : 0) + (L ? std::abs(int(L[j])) : 0);
                const int beside_here = (u > 1 ? mags[i - 1] : 0) + (v > 1 ? mags[i - 8] : 0) +
                                        (u > 1 && v > 1 ? mags[i - 9] : 0);
                const uint32_t near = uint32_t(clip(length_of(uint32_t(beside_here)), 7) * 4 + (u > 1) * 2 + (v > 1));
                const uint32_t rem = uint32_t(clip(length_of(uint32_t(left)), 6));
                const uint32_t pos = uint32_t(k);
                const uint32_t ab = uint32_t(clip(a + 1, 4) * 8 + clip(l + 1, 4));
                const uint32_t c[8] = {pos * 64 + pred,
                                       pos * 64 + near,
                                       rem * 64 + pred + 8192,
                                       pos * 8 + rem + 16384,
                                       near * 64 + pred + 32768,
                                       pos * 64 + ab + 65536,
                                       pos * 64 + uint32_t(fine(wide, 30)) + 131072,
                                       uint32_t(clip(left * 16 / positions, 15)) * 64 + pred + 262144};
                int nonzero = s.c[k] != 0;
                if (left < positions) nonzero = m.bit(coder, nonzero, (kZero * 2 + chroma) * 64, clip(int(pred) / 2, 15), c);
                else nonzero = 1;
                positions--;
                if (!nonzero) continue;
                const int sa = A ? (A[k] > 0) - (A[k] < 0) : 0, sl = L ? (L[k] > 0) - (L[k] < 0) : 0;
                const int sn = (mags[i - 1] && u > 1 ? (s.c[zig_of[i - 1]] > 0) - (s.c[zig_of[i - 1]] < 0) : 0) * 3 +
                               (mags[i - 8] && v > 1 ? (s.c[zig_of[i - 8]] > 0) - (s.c[zig_of[i - 8]] < 0) : 0) + 4;
                const uint32_t sc[8] = {pos * 16 + uint32_t((sa + 1) * 3 + sl + 1),
                                        pos + 2000,
                                        uint32_t((sa + 1) * 3 + sl + 1) + 3000,
                                        uint32_t(u * 2 + (v & 1)) + 4000 + 16 * uint32_t((sa + 1) * 3 + sl + 1),
                                        near + 5000,
                                        pred * 64 + pos + 6000,
                                        pos * 16 + uint32_t(sn) + 12000,
                                        uint32_t(sn) * 16 + uint32_t((sa + 1) * 3 + sl + 1) + 13000};
                const int negative = m.bit(coder, s.c[k] < 0, (kSign * 2 + chroma) * 64, 0, sc);
                const int mag = m.size(coder, std::abs(int(s.c[k])), chroma, kSize, c, clip(int(pred) / 2, 15), sum);
                if ((spent += uint64_t(length_of(uint32_t(mag))) + 1) > most_spent) bad();
                s.c[k] = narrow(negative ? -mag : mag);
                mags[i] = mag;
                left--;
            }
            if (left) bad();

            s.scale(comp.q);

            // The top row, carrying on from the square above, then the left
            // column, from the square to the left.
            for (int side = 0; side < 2; side++) {
                const int16_t* from = side ? L : A;
                std::vector<uint8_t>& kept = side ? cols : rows;
                const int step = side ? 8 : 1;  // from one of the seven to the next
                const int cross = side ? 1 : 8;  // into the square
                int n = 0;
                for (int j = 1; j < 8; j++)
                    if (s.c[zig_of[j * step]]) n++;
                const int other = from ? kept[side ? at - 1 : at - w] : -1;
                {
                    int node = 1;
                    for (int i = 2; i >= 0; i--) {
                        const uint32_t n32 = uint32_t(node + 8 * side);
                        const uint32_t in = uint32_t(clip(inner, 20));
                        const uint32_t c[8] = {Model::hash(n32, uint32_t(other + 1)),
                                               Model::hash(n32, in),
                                               Model::hash(n32, uint32_t(other + 1) * 64 + in),
                                               Model::hash(n32, side ? uint32_t(rows[at]) + 100 : 100),
                                               Model::hash(n32, uint32_t((guess + 3) / 4) * 64 + in),
                                               Model::hash(n32, 555),
                                               Model::hash(n32, uint32_t((na + 1) * 64 + nl + 1) + 8192),
                                               Model::hash(n32, uint32_t(inner) * 64 + uint32_t(other + 1) + 16384)};
                        node = node * 2 + m.bit(coder, n >> i & 1, (kEdges * 2 + chroma) * 64 + side * 8 + 2 - i, 0, c);
                    }
                    n = node - 8;
                }
                kept[at] = uint8_t(n);
                Square other_square;
                if (from) {
                    other_square.c = const_cast<int16_t*>(from);
                    other_square.scale(comp.q);
                }
                for (int j = 1; j < 8 && n; j++) {
                    const int i = j * step, k = zig_of[i];
                    int guess_here = 0;
                    if (from) {
                        // The same pixels on both sides of the line between them.
                        int64_t sum = other_square.dq[i];
                        for (int t = 1; t < 8; t++) {
                            const int far = other_square.dq[i + t * cross];
                            sum += (181 * int64_t(t & 1 ? -far : far) - 181 * int64_t(s.dq[i + t * cross])) / 128;
                        }
                        const int q = comp.q[i] ? comp.q[i] : 1;
                        const int64_t near = (sum * 2 + (sum < 0 ? -q : q)) / (2 * q);
                        guess_here = int(std::max<int64_t>(-32767, std::min<int64_t>(32767, near)));
                    }
                    const uint32_t pred = from ? signed_step(guess_here, 12) : 31;
                    const uint32_t raw = from ? signed_step(from[k], 8) : 31;
                    const uint32_t pos = uint32_t(j + 8 * side);
                    const uint32_t rem = uint32_t(n);
                    const uint32_t size_like = uint32_t(fine(std::abs(guess_here), 30));
                    const uint32_t c[8] = {pos * 64 + pred,
                                           pos * 64 + raw + 4096,
                                           rem * 64 + pred + 8192,
                                           pos * 64 + uint32_t(clip(inner, 30)) + 16384,
                                           pred * 64 + raw + 32768,
                                           pos * 8 + rem + 65536,
                                           pos * 64 + size_like + 131072,
                                           size_like * 64 + rem + 262144};
                    int nonzero = s.c[k] != 0;
                    const int sharp = clip(length_of(uint32_t(std::abs(guess_here))), 15);
                    if (n < 8 - j) nonzero = m.bit(coder, nonzero, (kZero * 2 + chroma) * 64 + 1 + side, sharp, c);
                    else nonzero = 1;
                    if (!nonzero) continue;
                    const uint32_t sc[8] = {pos * 64 + pred + 7000,
                                            pred + 7500,
                                            pred * 64 + raw + 8000,
                                            pos * 64 + raw + 9000,
                                            pred * 16 + rem + 10000,
                                            uint32_t(side) + 11000,
                                            pos * 64 + size_like + 14000,
                                            size_like * 2 + uint32_t(guess_here < 0) + 15000};
                    const int negative = m.bit(coder, s.c[k] < 0, (kSign * 2 + chroma) * 64 + 1 + side, sharp, sc);
                    const int mag = m.size(coder, std::abs(int(s.c[k])), chroma, kSize, c, sharp,
                                           int(std::min(1 << 20, 8 * std::abs(guess_here))));
                    if ((spent += uint64_t(length_of(uint32_t(mag))) + 1) > most_spent) bad();
                    s.c[k] = narrow(negative ? -mag : mag);
                    s.dq[i] = int32_t(std::max<int64_t>(-(1 << 20), std::min<int64_t>(1 << 20, int64_t(s.c[k]) * comp.q[i])));
                    n--;
                }
                if (n) bad();
            }

            // Brightness, last: each neighbour's edge says what it should be.
            const int actual = s.c[0];
            s.c[0] = 0;
            s.dq[0] = 0;
            int64_t estimate[16];
            int have = 0;
            for (int side = 0; side < 2; side++) {
                if (side ? !x : !up) continue;
                int64_t first[8], second[8];
                s.lines(0, 1, !side, first, second);
                const Edge& e = side ? beside[0] : below[x];
                for (int k = 0; k < 8; k++)
                    estimate[have++] = 3 * e.near[k] - e.next[k] - 3 * first[k] + second[k];
            }
            int predicted = L ? L[0] : A ? A[0] : 0;
            int spread = 4000;
            if (have) {
                int64_t total = 0, low = estimate[0], high = estimate[0];
                for (int k = 0; k < have; k++) {
                    total += estimate[k];
                    low = std::min(low, estimate[k]), high = std::max(high, estimate[k]);
                }
                const int64_t unit = int64_t(q0) << 24;
                const int64_t mean = total / have;
                predicted = int(std::max<int64_t>(-32767, std::min<int64_t>(32767, (mean + (mean < 0 ? -unit / 2 : unit / 2)) / unit)));
                spread = int(std::min<int64_t>(1 << 20, (high - low) / unit));
            }
            {
                const uint32_t sp = uint32_t(clip(length_of(uint32_t(spread)), 13));
                const uint32_t ml = x ? miss[at - 1] : 17, ma = up ? miss[at - w] : 17;
                const uint32_t in = uint32_t(clip(length_of(uint32_t(inner + rows[at] + cols[at])), 7));
                const uint32_t fs = uint32_t(fine(spread, 30));
                const uint32_t c[8] = {sp + 100,           sp * 32 + in + 200,      ml * 32 + ma + 1000,
                                       sp * 32 + ml + 2000, sp * 32 + ma + 3000, uint32_t(have) * 32 + sp + 4000,
                                       fs * 32 + 5000,      fs * 1024 + ml * 32 + ma + 6000};
                const int diff = actual - predicted;
                int out = 0;
                if (m.bit(coder, diff != 0, (kDc * 2 + chroma) * 64, int(sp), c)) {
                    const int negative = m.bit(coder, diff < 0, (kDc * 2 + chroma) * 64 + 20, 0, c);
                    const int mag = m.size(coder, std::abs(diff), chroma, kDc, c, int(sp), int(std::min(1 << 20, spread * 2)));
                    out = negative ? -mag : mag;
                }
                s.c[0] = narrow(predicted + out);
                miss[at] = uint8_t(clip(length_of(uint32_t(std::abs(out))), 15));
            }

            // Leave this square's right and bottom edges for the ones after.
            s.dq[0] = int32_t(std::max<int64_t>(-(1 << 20), std::min<int64_t>(1 << 20, int64_t(s.c[0]) * comp.q[0])));
            s.lines(7, 6, false, beside[0].near, beside[0].next);
            s.lines(7, 6, true, below[x].near, below[x].next);
        }
    }
}

// A big picture is coded in bands, each on its own, so they can run at once.
// How many goes by the picture alone, never by the machine.
inline size_t parts_of(const Picture& pic) {
    return std::max<size_t>(1, std::min(std::min(kParts, pic.squares() / kPart), pic.mcuy));
}

// Band i of n. `units` is what the whole picture counts for in `progress`. A
// number other than the brightness takes its length and one more bits in the
// file, at least, so a band that names more than `most_spent` of those is
// refused before it has asked for hours of work.
template <class C>
void model_part(C& coder, Picture& pic, size_t i, size_t n, Progress* progress, uint64_t units, uint64_t most_spent) {
    Model m(pic.squares() / n);
    uint64_t spent = 0;
    const size_t from = pic.mcuy * i / n, to = pic.mcuy * (i + 1) / n;
    uint64_t steps = 0;
    for (const Comp& c : pic.comp) steps += pic.mcuy * size_t(c.v);
    for (size_t k = 0; k < pic.comp.size(); k++) {
        const size_t v = size_t(pic.comp[k].v);
        model_comp(coder, m, pic.comp[k], k ? 1 : 0, from * v, to * v, progress, units / steps, spent, most_spent);
    }
}

inline void put_num(std::vector<uint8_t>& out, size_t v) {
    for (; v >= 128; v >>= 7) out.push_back(uint8_t(v | 128));
    out.push_back(uint8_t(v));
}

// Every band's code, its length first.
inline void pack_model(Picture& pic, std::vector<uint8_t>& out, const Run& run, Progress* progress, uint64_t units) {
    const size_t n = parts_of(pic);
    std::vector<std::vector<uint8_t>> part(n);
    run(n, [&](size_t i) {
        Encoder enc(part[i]);
        model_part(enc, pic, i, n, progress, units, ~uint64_t(0));
        enc.finish();
    });
    out.clear();
    for (const std::vector<uint8_t>& p : part) {
        put_num(out, p.size());
        out.insert(out.end(), p.begin(), p.end());
    }
}

inline void unpack_model(Picture& pic, const uint8_t* at, size_t size, const Run& run, Progress* progress, uint64_t units,
                         uint64_t most_spent) {
    const size_t n = parts_of(pic);
    const uint8_t* const end = at + size;
    std::vector<const uint8_t*> from(n), to(n);
    for (size_t i = 0; i < n; i++) {
        uint64_t len = 0;
        for (int shift = 0;; shift += 7) {
            if (at == end || shift > 28) bad();
            const uint8_t c = *at++;
            len |= uint64_t(c & 127) << shift;
            if (!(c & 128)) break;
        }
        if (len > uint64_t(end - at)) bad();
        from[i] = at, to[i] = at += len;
    }
    if (at != end) bad();
    run(n, [&](size_t i) {
        Decoder dec(from[i], to[i]);
        model_part(dec, pic, i, n, progress, units, most_spent);
        if (!dec.done()) bad();
    });
}

// The file again, from its headers (the file with the coded data taken out)
// and the numbers. At most `most` bytes, or it throws.
inline void write_file(const uint8_t* frame, size_t size, Picture& pic, int pad, std::vector<uint8_t>& out, size_t most) {
    const size_t start = out.size(), limit = start + most;
    size_t from = 0;
    for (const Scan& sc : pic.scan) {
        if (sc.at < from || sc.at - from > limit - out.size()) bad();
        out.insert(out.end(), frame + from, frame + sc.at);
        write_scan(pic, sc, pad, out, limit);
        from = sc.at;
    }
    if (size < from || size - from > limit - out.size()) bad();
    out.insert(out.end(), frame + from, frame + size);
}

inline bool stopped(const Progress* p) {
    for (; p; p = p->of)
        if (p->stop) return true;
    return false;
}

// Take the JPEG at the start of `p` apart. False if it is one this cannot put
// back exactly, or there is nothing to gain. `room` is how many squares this
// pith block may still hold: a try is charged whether or not it works out.
inline bool take(const uint8_t* p, size_t n, std::vector<uint8_t>& frame, std::vector<uint8_t>& coded, int& pad,
                 size_t& length, size_t& room, const Run& run = in_turn, Progress* progress = nullptr) {
    Picture pic;
    if (n < kSmallest || !read_headers(p, n, pic, std::min(room, kMostBlocks))) return false;
    length = pic.length;
#ifdef PITH_NO_JPEG_PACKING  // turning one down takes an exception, which stops a program there
    return false;
#endif
    const size_t squares = pic.squares();
    if (!fits(squares, length, room)) return false;
    room -= squares + kToll;
    try {
        for (Comp& c : pic.comp) {
            if (!c.quantised) return false;
            c.coef.assign(c.bw * c.bh * 64, 0);
        }
        for (const Scan& sc : pic.scan) read_scan(pic, sc, p + sc.at);
        frame.clear();
        size_t from = 0;
        for (const Scan& sc : pic.scan) {
            frame.insert(frame.end(), p + from, p + sc.at);
            from = sc.at + sc.len;
        }
        frame.insert(frame.end(), p + from, p + length);
        // Written again from the numbers, is it the same file?
        Picture bare;
        if (!read_headers(frame.data(), frame.size(), bare, squares) || bare.scan.size() != pic.scan.size()) return false;
        // The numbers are lent, not copied: a big photo has many.
        for (size_t i = 0; i < bare.comp.size(); i++) bare.comp[i].coef.swap(pic.comp[i].coef);
        bool same = false;
        for (pad = 1; pad >= 0 && !same;) {
            std::vector<uint8_t> back;
            try {
                write_file(frame.data(), frame.size(), bare, pad, back, length);
                same = back.size() == length && !memcmp(back.data(), p, length);
            } catch (const std::exception&) {}
            if (!same) pad--;
        }
        if (!same) return false;
        for (size_t i = 0; i < bare.comp.size(); i++) pic.comp[i].coef.swap(bare.comp[i].coef);
        pack_model(pic, coded, run, progress, 2 * uint64_t(length));
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::exception&) {
        if (stopped(progress)) throw;
        return false;
    }
    return frame.size() + coded.size() + 16 < length / 100 * 97;
}

// And back, appended to `out`: at most `most` more bytes, or it throws.
inline void give(const uint8_t* frame, size_t frame_size, const uint8_t* coded, size_t coded_size, int pad,
                 std::vector<uint8_t>& out, size_t most, size_t& room, const Run& run = in_turn,
                 Progress* progress = nullptr) {
    Picture pic;
    if (!read_headers(frame, frame_size, pic, std::min(room, kMostBlocks)) || pic.length != frame_size || frame_size > most) bad();
    if (!fits(pic.squares(), most, room)) bad();
    room -= pic.squares() + kToll;
    for (Comp& c : pic.comp) {
        if (!c.quantised) bad();
        c.coef.assign(c.bw * c.bh * 64, 0);
    }
    // Twice the bits the file could have: some files leave the last bits of their numbers out.
    unpack_model(pic, coded, coded_size, run, progress, 6 * uint64_t(coded_size), 16 * uint64_t(most) + 1024);
    write_file(frame, frame_size, pic, pad, out, most);
}

}  // namespace jpeg
}  // namespace pith
