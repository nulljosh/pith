// Raw film: a Y4M file. One line of text says how big a frame is, and then each
// frame is a mark, "FRAME", and one byte for every dot, plane after plane.
//
// The walk starts at the middle frame and goes to the end, each frame guessed
// from the one before. Then it goes from the middle back to the start, each
// frame guessed from the one after, so only the middle frame has no help. A
// dot is guessed several ways, from its neighbours and from the same place in
// the other frame. The guesses are blended by how well each has done nearby,
// and what is written is how far off the blend was.
//
// Integer arithmetic only, like the rest. Where the frames lie only steers the
// guesses, so being wrong about it costs size and never a byte.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "deep.hpp"
#include "model.hpp"

namespace pith {
namespace film {

const size_t kMark = 6;            // "FRAME" and a new line
const size_t kWidest = 16384;      // and the tallest
const size_t kLeastFrame = 1024;   // smaller than this is not worth it
const size_t kLongestHead = 256;

enum Layout { kGrey, k420, k422, k444, k411, kAlpha, kLayouts };

// How the bytes of a frame are laid out.
struct Reel {
    struct Plane {
        size_t at, width, height;
    };
    static const int kPlanes = 5;  // the mark, brightness, two of colour, see-through
    size_t width = 0, height = 0;
    uint32_t layout = kGrey;
    size_t head = 0;    // the length of the first line
    size_t stride = 0;  // from one frame to the next. 0 is not a film
    Plane plane[kPlanes] = {};
    int planes = 0;

    void add(size_t w, size_t h) {
        plane[planes++] = Plane{stride, w, h};
        stride += w * h;
    }
    // False if there can be no such film.
    bool set(size_t w, size_t h, uint32_t how) {
        if (w == 0 || h == 0 || w > kWidest || h > kWidest || how >= kLayouts) return false;
        width = w, height = h, layout = how;
        planes = 0, stride = 0;
        add(kMark, 1);
        add(w, h);
        if (how == kGrey) return true;
        const size_t across = how == k444 || how == kAlpha ? w : how == k411 ? (w + 3) / 4 : (w + 1) / 2;
        const size_t down = how == k420 ? (h + 1) / 2 : h;
        add(across, down);
        add(across, down);
        if (how == kAlpha) add(w, h);
        return true;
    }
    // How many bytes come before the first frame to start at or after this
    // place in the file: the first line, or the rest of a frame that was cut.
    size_t lead(uint64_t place) const {
        if (place < head) return size_t(head - place);
        const size_t in = size_t((place - head) % stride);
        return in ? stride - in : 0;
    }
};

// The layout with this name. One byte a dot only: kLayouts for anything else.
inline uint32_t layout_named(const uint8_t* s, size_t n) {
    static const struct {
        const char* name;
        Layout is;
    } known[] = {{"mono", kGrey}, {"420", k420}, {"420jpeg", k420}, {"420mpeg2", k420}, {"420paldv", k420},
                 {"422", k422}, {"444", k444}, {"411", k411}, {"444alpha", kAlpha}};
    for (const auto& k : known)
        if (strlen(k.name) == n && memcmp(k.name, s, n) == 0) return k.is;
    return kLayouts;
}

// Reads the first line of a film. stride is 0 if this is not one.
inline Reel find_reel(const uint8_t* s, size_t n) {
    const char want[] = "YUV4MPEG2 ";
    const size_t start = sizeof want - 1, look = std::min(n, kLongestHead);
    if (n < start || memcmp(s, want, start) != 0) return Reel();
    size_t end = start;
    while (end < look && s[end] != '\n') end++;
    if (end == look || n - end - 1 < kMark || memcmp(s + end + 1, "FRAME\n", kMark) != 0) return Reel();
    size_t width = 0, height = 0;
    uint32_t layout = k420;  // what it is if the line does not say
    for (size_t at = start; at < end;) {
        size_t stop = at;
        while (stop < end && s[stop] != ' ') stop++;
        if (stop > at && s[at] == 'C') layout = layout_named(s + at + 1, stop - at - 1);
        if (stop > at && (s[at] == 'W' || s[at] == 'H')) {
            size_t v = 0;
            for (size_t k = at + 1; k < stop; k++) {
                if (s[k] < '0' || s[k] > '9' || v > kWidest) return Reel();
                v = v * 10 + (s[k] - '0');
            }
            (s[at] == 'W' ? width : height) = v;
        }
        at = stop + 1;
    }
    Reel r;
    if (!r.set(width, height, layout) || r.stride < kLeastFrame) return Reel();
    r.head = end + 1;
    return r;
}

inline int median(int a, int b, int c) { return std::max(std::min(a, b), std::min(std::max(a, b), c)); }

// How big, in 22 steps that get wider. v is not negative.
inline int level(int v) {
    int k = 0;
    for (v += 16; v >= 32; v >>= 1) k += 2;
    return k + (v >= 24);
}

// Which way and roughly how far, in 13 steps. v is in sixteenths.
inline uint32_t tilt(int v) {
    const int a = abs(v), k = a < 6 ? 0 : a < 16 ? 1 : a < 36 ? 2 : a < 80 ? 3 : a < 160 ? 4 : a < 320 ? 5 : 6;
    return uint32_t(v < 0 && k ? k + 7 : k);
}

struct FilmModel {
    static const int kContexts = 16;
    static const int kInputs = DeepModel::kInputs;  // two for each context
    static const int kSets = 4;
    static const int kNear = 13;     // dots looked at
    static const int kGuesses = 6;   // the last two learn how much each dot counts
    static constexpr int kMost = 255 * 16;

    const Reel reel;
    const size_t n, lead;  // bytes in the block, and before the first frame in it
    Table<Note> notes;     // for each context, plane kind and place in the byte
    Table<int32_t> weights[kSets];
    std::vector<int32_t> top;
    Corrector fix_near, fix_other;
    std::vector<int8_t> off;     // how far off the blend was, for every byte
    std::vector<int32_t> trail;  // how far off each guess was lately, for each column
    size_t row;                  // the length of one of those
    int32_t pull[2][2 * Reel::kPlanes][kNear] = {};
    int32_t drift[512] = {};     // how far off the blend tends to be
    int64_t asked = 0;
    int pace = 256;
    size_t done = 0;

    FilmModel(const Reel& r, size_t count, size_t before)
        : reel(r), n(count), lead(before), top(256 * kSets, 65536 / kSets), fix_near(24 * 256), fix_other(16 * 256),
          off(count), row(std::max(r.width, kMark) + 2) {
        notes.resize(size_t(kContexts) * 2 * 1024 * 256);
        trail.resize(size_t(Reel::kPlanes) * (kGuesses + 1) * row);
        for (Table<int32_t>& w : weights) {
            w.resize(512 * kInputs);
            for (size_t i = 0; i < size_t(512) * kInputs; i++) w[i] = 4500;
        }
    }

    // Write or read the block. When reading, b is filled in.
    template <class Coder>
    void walk(Coder& c, uint8_t* b, Progress* progress = nullptr, uint64_t unit = 4) {
        const size_t count = 1 + (n > lead ? (n - lead + reel.stride - 1) / reel.stride : 0), mid = count / 2;
        for (size_t k = mid; k < count; k++) frame(c, b, k, k > mid ? -ptrdiff_t(reel.stride) : 0, progress, unit);
        for (size_t k = mid; k-- > 0;) frame(c, b, k, ptrdiff_t(reel.stride), progress, unit);
    }

    // Frame 0 is what comes before the first whole one, and lies as the end of
    // a frame would. away is how far it is to the frame to guess from.
    template <class Coder>
    void frame(Coder& c, uint8_t* b, size_t k, ptrdiff_t away, Progress* progress, uint64_t unit) {
        const size_t from = k ? lead + (k - 1) * reel.stride : 0, to = std::min(n, k ? from + reel.stride : lead);
        size_t at = from, place = k ? 0 : reel.stride - lead;
        for (int p = 0; p < reel.planes; p++) {
            const Reel::Plane& q = reel.plane[p];
            for (; at < to && place < q.at + q.width * q.height; at++, place++) {
                dot(c, b, p, ptrdiff_t(at), ptrdiff_t(from), ptrdiff_t(at) - ptrdiff_t(place), (place - q.at) % q.width, (place - q.at) / q.width, away);
                done++;
                if (progress && (done % 8192 == 0 || done == n)) progress->add(unit * ((done - 1) % 8192 + 1));
            }
        }
    }

    // One byte: plane p, column x, row y. The part of its frame that is in the
    // block starts at from, and the whole frame would start at start.
    template <class Coder>
    void dot(Coder& c, uint8_t* b, int p, ptrdiff_t at, ptrdiff_t from, ptrdiff_t start, size_t x, size_t y, ptrdiff_t away) {
        const Reel::Plane& q = reel.plane[p];
        const ptrdiff_t w = ptrdiff_t(q.width), size = ptrdiff_t(n), there = at + away;
        const bool moving = away != 0 && there >= 0 && there < size;
        const bool left = x > 0, up = y > 0, right = x + 1 < q.width, down = y + 1 < q.height;

        // The dots around it, and around the same place in the other frame.
        auto now = [&](bool ok, ptrdiff_t j, int other) { return ok && j >= from ? int(b[j]) : other; };
        auto then = [&](bool ok, ptrdiff_t j, int other) { return ok && j >= 0 && j < size ? int(b[j]) : other; };
        const int W = now(left, at - 1, now(up, at - w, moving ? b[there] : 128));
        const int N = now(up, at - w, W), NW = now(left && up, at - w - 1, N), NE = now(right && up, at - w + 1, N);
        const int WW = now(x > 1, at - 2, W), NN = now(y > 1, at - 2 * w, N);
        const int flat = median(W, N, W + N - NW);
        int P = flat, PW = W, PN = N, PNW = NW, PNE = NE, PE = NE, PS = W;
        if (moving) {
            P = b[there];
            PW = then(left, there - 1, then(up, there - w, P));
            PN = then(up, there - w, PW);
            PNW = then(left && up, there - w - 1, PN);
            PNE = then(right && up, there - w + 1, PN);
            PE = then(right, there + 1, P);
            PS = then(down, there + w, P);
        }

        // The guesses, in sixteenths.
        const int a = W - PW, d = N - PN, e = NW - PNW;
        int guess[kGuesses] = {flat * 16, (P + median(a, d, a + d - e)) * 16, P * 16, P * 16 + (a + d) * 8, 0, 0};
        const int centre = (W + N + 2 * P + 2) >> 2;
        int near[kNear] = {W, N, NW, NE, WW, NN, P, PW, PE, PN, PS, PNW, PNE};
        int norm = 64;
        for (int& v : near) v -= centre, norm += v * v;
        int32_t* pulls[2];
        for (int j = 0; j < 2; j++) {
            pulls[j] = pull[j][p * 2 + (moving ? 1 : 0)];
            int64_t sum = 0;
            for (int k = 0; k < kNear; k++) sum += int64_t(pulls[j][k]) * near[k];
            guess[4 + j] = centre * 16 + int(sum >> 12);
        }
        int low = kMost, high = 0;
        for (int& g : guess) {
            g = std::max(0, std::min(kMost, g));
            low = std::min(low, g), high = std::max(high, g);
        }

        // Blend them. One that did badly just here counts for little.
        int32_t* tracks = &trail[size_t(p) * (kGuesses + 1) * row + x + 1];
        auto lately = [&](int j) {
            const int32_t* t = tracks + size_t(j) * row;
            return t[-1] + t[0] + t[1];
        };
        int64_t total = 0, sum = 0;
        for (int j = 0; j < kGuesses; j++) {
            const int bad = lately(j), trust = (1 << 28) / (bad * bad + 256) + 1;
            total += trust;
            sum += int64_t(trust) * guess[j];
        }
        const int blend = int((sum + total / 2) / total);
        const int rough = level(lately(kGuesses)), split = level(high - low);
        const int coarse = rough < 7 ? 0 : std::min(3, (rough - 4) / 3);
        int32_t& habit = drift[(W * 16 > blend) | (N * 16 > blend) << 1 | (NW * 16 > blend) << 2 | (NE * 16 > blend) << 3 |
                               (P * 16 > blend) << 4 | (PE * 16 > blend) << 5 | (PS * 16 > blend) << 6 | coarse << 7];
        const int best = std::max(0, std::min(kMost, blend + (habit >> 4)));
        const int base = (best + 8) >> 4, beyond = best - base * 16;
        // Turned over if need be, so that the likelier side always looks the same.
        const int side = beyond < 0 ? -1 : 1;
        const uint32_t edge = uint32_t(std::min(3, abs(beyond) / 2));

        // How far off it was nearby, in the other frame, and in the plane before.
        auto miss = [&](bool ok, ptrdiff_t j) { return ok && j >= 0 && j < size ? int(off[size_t(j)]) : 0; };
        const int missed = miss(moving, there);
        const int again = level((2 * abs(missed) + abs(miss(moving && right, there + 1)) + abs(miss(moving && down, there + w))) * 16);
        int cousin = missed;
        if (p == 3) {
            cousin = miss(true, at - w * ptrdiff_t(q.height));
        } else if (p > 1) {
            const Reel::Plane& light = reel.plane[1];
            const size_t across = (light.width + q.width - 1) / q.width, along = (light.height + q.height - 1) / q.height;
            cousin = miss(true, start + ptrdiff_t(light.at + y * along * light.width + x * across));
        }

        auto lean = [&](int v) { return tilt(side * (v - best)); };
        auto was = [&](int v) { return tilt(side * v * 16); };
        const uint32_t r = uint32_t(rough), s = uint32_t(split), g = uint32_t(again), few = uint32_t(coarse);
        const uint32_t tP = lean(P * 16), tW = lean(W * 16), tN = lean(N * 16);
        const uint32_t ids[kContexts] = {
            r | edge << 5,
            s | edge << 5 | few << 7,
            g | edge << 5 | few << 7,
            tP | tW << 4 | edge << 8,
            tN | tW << 4 | edge << 8,
            tP | tN << 4 | edge << 8,
            lean(NE * 16) | tW << 4 | few << 8,
            lean(PE * 16) | lean(PS * 16) << 4 | few << 8,
            lean(PW * 16) | lean(PN * 16) << 4 | few << 8,
            was(miss(left && at > from, at - 1)) | was(miss(up && at - w >= from, at - w)) << 4 | edge << 8,
            uint32_t(base) | (edge / 2) << 8 | uint32_t(side < 0) << 9,
            was(cousin) | r << 4,
            lean(guess[1]) | lean(guess[0]) << 4 | few << 8,
            lean(guess[4]) | lean(guess[3]) << 4 | edge << 8,
            s | r << 5,
            g | r << 5,
        };
        const uint32_t colour = p == 2 || p == 3;
        Note* page[kContexts];
        for (uint32_t k = 0; k < uint32_t(kContexts); k++) page[k] = &notes[(size_t(k * 2 + colour) * 1024 + ids[k]) * 256];

        // 0 is right, 1 is one off on the likelier side, 2 is one off on the other...
        const int want = uint8_t(side * (int(b[at]) - base));  // past 128 is the other side
        const int code = spell(c, want > 128 ? (256 - want) * 2 : want ? want * 2 - 1 : 0, page, colour, rough, split, int(edge) * 4 + coarse, tP);
        const int far = side * (code & 1 ? (code + 1) / 2 : -(code / 2));
        b[at] = uint8_t(base + far);

        // Learn from it.
        const int truth = b[at] * 16;
        off[size_t(at)] = int8_t(uint8_t(far));
        for (int j = 0; j <= kGuesses; j++) {
            int32_t& t = tracks[size_t(j) * row];
            t = t / 2 + abs(truth - (j < kGuesses ? guess[j] : best));
        }
        habit += ((truth - blend) * 16 - habit) >> 6;
        for (int j = 0; j < 2; j++) {
            const int step = (truth - guess[4 + j]) * (j ? 8 * 256 : 64 * 256) / norm;
            for (int k = 0; k < kNear; k++) {
                const int32_t to = pulls[j][k] + ((step * near[k] + 128) >> 8);
                pulls[j][k] = std::max(-(1 << 20), std::min(1 << 20, to));
            }
        }
    }

    // Write or read a byte, one bit at a time, top bit first. The blending is
    // the same as in the small mode.
    template <class Coder>
    int spell(Coder& c, int sym, Note* const* page, uint32_t colour, int rough, int split, int spot, uint32_t other) {
        asked += 8;
        if (asked > 32768) pace = int(std::max<int64_t>(32, (int64_t(256) << 15) / asked));
        int node = 1;
        for (int shift = 7; shift >= 0; shift--) {
            alignas(16) int16_t x[kInputs];
            for (int k = 0; k < kContexts; k++) {
                const Note& a = page[k][node];
                x[k * 2] = int16_t(stretch(a.p()));
                x[k * 2 + 1] = int16_t((a.p() - 32768) >> kNotes.shift[a.seen]);
            }
            int32_t* use[kSets] = {
                &weights[0][(size_t(colour) * 256 + size_t(node)) * kInputs],
                &weights[1][size_t(shift * 32 + rough) * kInputs],
                &weights[2][size_t(shift * 32 + split) * kInputs],
                &weights[3][size_t(shift * 16 + spot) * kInputs],
            };
            int p[kSets], s[kSets];
            int32_t* t = &top[size_t(node) * kSets];
            int64_t sum = 0;
            for (int j = 0; j < kSets; j++) {
                p[j] = DeepModel::blend(use[j], x);
                s[j] = stretch(p[j]);
                sum += int64_t(t[j]) * s[j];
            }
            const int all = squash(int(sum >> 16));
            const int q = (fix_near.refine(all, size_t(rough * 256 + node)) + fix_other.refine(all, size_t(other) * 256 + size_t(node))) / 2;
            const int bit = c.code(sym >> shift & 1, uint32_t(q));

            const int target = bit << 16, goal = bit ? 65503 : 32;
            for (int j = 0; j < kSets; j++) {
                if (abs(target - p[j]) >= 200) DeepModel::lean(use[j], x, int16_t(((target - p[j]) * pace) >> 10));
                t[j] += (s[j] * ((target - all) >> 2)) >> 15;
            }
            fix_near.learn(bit);
            fix_other.learn(bit);
            for (int k = 0; k < kContexts; k++) {
                Note& a = page[k][node];
                const int before = a.p();
                a.odds = uint16_t((before + (((goal - before) * kNotes.rate[a.seen]) >> 16)) ^ 0x8000);
                a.seen = kNotes.seen[a.seen];
            }
            node = node * 2 + bit;
        }
        return node - 256;
    }
};

}  // namespace film
}  // namespace pith
