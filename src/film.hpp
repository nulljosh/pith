// Raw film (YUV4MPEG2). Each pixel is guessed from the ones around it, as in a
// picture, and from the two frames before, moved to line up block by block. What
// is learnt is kept from frame to frame. Whole numbers only, both ways.
#pragma once
#include <cstring>
#include <memory>
#include <string>

#include "picture.hpp"

namespace pith {
namespace film {
using namespace pith::picture;

const int kTimed = 21;

struct Blend {
    uint64_t trust[6 * kMissCap + 5];
    Blend() {
        trust[0] = 0;
        for (uint64_t e = 1; e < 6 * kMissCap + 5; e++) trust[e] = (uint64_t(1) << 40) / e / e + 1;
    }
};

struct State {
    std::vector<int32_t> value[3], miss[3], size[3], off[3];
    std::vector<int32_t> old_miss;  // the misses of the frame before
    Number numbers;
    Learner<24, 700> near;
    Learner<16, 1800> after;
    std::vector<int32_t> bias = std::vector<int32_t>(8192, 0), seen = std::vector<int32_t>(8192, 0);
    void open(size_t width, size_t rows) {
        for (int r = 0; r < 3; r++) {
            value[r].assign(width + 2 * kPad, 0);
            miss[r].assign(width + 2 * kPad, 0);
            size[r].assign(width + 2 * kPad, 0);
            off[r].assign((width + 2 * kPad) * kTimed, 0);
        }
        if (old_miss.size() != width * rows) old_miss.assign(width * rows, 0);
    }
    void turn() {
        std::swap(value[2], value[1]), std::swap(value[1], value[0]);
        std::swap(miss[2], miss[1]), std::swap(miss[1], miss[0]);
        std::swap(size[2], size[1]), std::swap(size[1], size[0]);
        std::swap(off[2], off[1]), std::swap(off[1], off[0]);
    }
};

// The block size, how far the packer looks for where a block came from (whole
// pixels), and the longest move a file may hold (quarters of a pixel).
const int kBlock = 16, kReach = 7, kFarthest = 1023;

// One yes or no with its own chance.
template <class C>
int flip(C& coder, int b, Odds& o, const Steps& steps) {
    b = coder.code(b, uint32_t(std::min(65503, std::max(32, int(o.p)))));
    o.p = uint16_t(o.p + ((int64_t((b ? 65535 : 0) - o.p) * steps.of[o.n]) >> 16));
    if (o.n < kSettled) o.n++;
    return b;
}

// A whole number that is mostly small: is it zero, its sign, then how far, one
// step at a time up to 16, and past that how many binary digits and the digits.
struct Small {
    Odds zero, sign, more[16], longer[12], digit[12];
    template <class C>
    int code(C& coder, int v, const Steps& steps) {
        if (flip(coder, v == 0, zero, steps)) return 0;
        const int below = flip(coder, v < 0, sign, steps);
        int a = 1;
        while (a < 16 && flip(coder, std::abs(v) > a, more[a], steps)) a++;
        if (a == 16) {
            const int rest = std::max(1, std::abs(v) - 15);  // 1 for 16
            int digits = 0;
            while (digits < 11 && flip(coder, rest >> (digits + 1) != 0, longer[digits], steps)) digits++;
            int got = 1;
            for (int i = digits - 1; i >= 0; i--) got = got * 2 + flip(coder, rest >> i & 1, digit[i], steps);
            a = got + 15;
        }
        return below ? -a : a;
    }
};

// Where each block of a plane came from, in quarter pixels.
struct Moves {
    std::vector<int> x, y;
    size_t wide = 0, high = 0;
};

// The frame before, in eighths, as seen through the moves.
inline void line_up(const uint8_t* prev, int w, int h, const Moves& m, std::vector<int16_t>& out) {
    out.resize(size_t(w) * h);
    auto at = [&](int x, int y) {
        return int(prev[size_t(std::max(0, std::min(h - 1, y))) * w + std::max(0, std::min(w - 1, x))]);
    };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const size_t b = size_t(y / kBlock) * m.wide + size_t(x / kBlock);
            const int qx = x * 4 + m.x[b], qy = y * 4 + m.y[b];
            const int ix = qx >> 2, iy = qy >> 2, fx = qx & 3, fy = qy & 3;
            const int sum = at(ix, iy) * (4 - fx) * (4 - fy) + at(ix + 1, iy) * fx * (4 - fy) +
                            at(ix, iy + 1) * (4 - fx) * fy + at(ix + 1, iy + 1) * fx * fy;
            out[size_t(y) * w + x] = int16_t((sum + 1) >> 1);
        }
}

// The move for each block that leaves the least difference.
inline Moves find_moves(const uint8_t* cur, const uint8_t* prev, int w, int h) {
    Moves m;
    m.wide = size_t(w + kBlock - 1) / kBlock, m.high = size_t(h + kBlock - 1) / kBlock;
    m.x.assign(m.wide * m.high, 0), m.y.assign(m.wide * m.high, 0);
    auto at = [&](int x, int y) {
        return int(prev[size_t(std::max(0, std::min(h - 1, y))) * w + std::max(0, std::min(w - 1, x))]);
    };
    for (size_t by = 0; by < m.high; by++)
        for (size_t bx = 0; bx < m.wide; bx++) {
            const int x0 = int(bx) * kBlock, y0 = int(by) * kBlock, x1 = std::min(w, x0 + kBlock), y1 = std::min(h, y0 + kBlock);
            auto cost = [&](int qx, int qy, int64_t most) {
                int64_t sum = 24 * int64_t(std::abs(qx) + std::abs(qy));  // long is 32 bits in a browser
                const int fx = qx & 3, fy = qy & 3, dx = qx >> 2, dy = qy >> 2;
                if (!fx && !fy && x0 + dx >= 0 && x1 + dx <= w && y0 + dy >= 0 && y1 + dy <= h) {
                    for (int y = y0; y < y1 && sum < most; y++) {
                        const uint8_t* a = cur + size_t(y) * w + x0;
                        const uint8_t* b = prev + size_t(y + dy) * w + x0 + dx;
                        int row = 0;
                        for (int x = 0; x < x1 - x0; x++) row += std::abs(int(a[x]) - int(b[x]));
                        sum += 16 * int64_t(row);
                    }
                    return sum;
                }
                for (int y = y0; y < y1 && sum < most; y++)
                    for (int x = x0; x < x1; x++) {
                        const int v = at(x + dx, y + dy) * (4 - fx) * (4 - fy) + at(x + dx + 1, y + dy) * fx * (4 - fy) +
                                      at(x + dx, y + dy + 1) * (4 - fx) * fy + at(x + dx + 1, y + dy + 1) * fx * fy;
                        sum += std::abs(int(cur[size_t(y) * w + x]) * 16 - v);
                    }
                return sum;
            };
            int bestx = 0, besty = 0;
            int64_t best = cost(0, 0, int64_t(1) << 40);
            auto consider = [&](int qx, int qy) {
                const int64_t c = cost(qx, qy, best);
                if (c < best) best = c, bestx = qx, besty = qy;
            };
            // Where the blocks around went is a good first guess, and a good one
            // lets most of the other places be given up early.
            const size_t i = by * m.wide + bx;
            if (bx) consider(m.x[i - 1] / 4 * 4, m.y[i - 1] / 4 * 4);
            if (by) consider(m.x[i - m.wide] / 4 * 4, m.y[i - m.wide] / 4 * 4);
            if (by && bx + 1 < m.wide) consider(m.x[i - m.wide + 1] / 4 * 4, m.y[i - m.wide + 1] / 4 * 4);
            for (int dy = -kReach; dy <= kReach; dy++)
                for (int dx = -kReach; dx <= kReach; dx++) consider(dx * 4, dy * 4);
            for (int step : {2, 1}) {
                const int cx = bestx, cy = besty;
                for (int dy = -step; dy <= step; dy += step)
                    for (int dx = -step; dx <= step; dx += step) consider(cx + dx, cy + dy);
            }
            m.x[by * m.wide + bx] = bestx, m.y[by * m.wide + bx] = besty;
        }
    return m;
}

struct MoveCoder {
    Small dx[3], dy[3];  // by how much the block to the left moved away from its own guess
    Steps steps;
    template <class C>
    void code(C& coder, Moves& m) {
        int lastx = 0, lasty = 0;
        for (size_t by = 0; by < m.high; by++)
            for (size_t bx = 0; bx < m.wide; bx++) {
                const size_t i = by * m.wide + bx;
                auto mid = [](int a, int b, int c) { return std::max(std::min(a, b), std::min(std::max(a, b), c)); };
                auto guess = [&](const std::vector<int>& v) {
                    const int left = bx ? v[i - 1] : 0;
                    if (!by) return left;
                    const int up = v[i - m.wide], right = bx + 1 < m.wide ? v[i - m.wide + 1] : up;
                    return mid(left, up, right);
                };
                const int gx = guess(m.x), gy = guess(m.y);
                const int ex = dx[std::min(2, std::abs(lastx))].code(coder, m.x[i] - gx, steps);
                const int ey = dy[std::min(2, std::abs(lasty))].code(coder, m.y[i] - gy, steps);
                m.x[i] = gx + ex, m.y[i] = gy + ey;
                if (std::abs(m.x[i]) > kFarthest || std::abs(m.y[i]) > kFarthest) throw std::runtime_error("corrupt block");
                lastx = ex, lasty = ey;
            }
    }
};

// `past` is the frame before, in eighths and already lined up, or null.
template <class C>
void walk(C& coder, const uint8_t* in, uint8_t* out, const int16_t* past, const int16_t* older, size_t width, size_t rows,
          State& own) {
    static const int kAround[12][2] = {{0, -1}, {-1, 0}, {-1, -1}, {1, -1}, {0, -2}, {-2, 0},
                                       {1, -2}, {-1, -2}, {-2, -1}, {2, -1}, {2, -2}, {-3, 0}};
    static const Blend blend;
    own.open(width, rows);
    const int w = int(width), h = int(rows);
    auto then = [&](int x, int y) {
        x = std::max(0, std::min(w - 1, x)), y = std::max(0, std::min(h - 1, y));
        return int(past[size_t(y) * width + size_t(x)]);
    };
    auto was = [&](int x, int y) {
        x = std::max(0, std::min(w - 1, x)), y = std::max(0, std::min(h - 1, y));
        return own.old_miss[size_t(y) * width + size_t(x)];
    };

    for (size_t y = 0; y < rows; y++) {
        own.turn();
        const int32_t first = y ? own.value[1][kPad] : 0;
        for (int i = 0; i < kPad; i++) own.value[0][i] = first;
        if (y == 1) own.value[2] = own.value[1];
        for (int x = 0; x < w; x++) {
            const int i = x + kPad;
            int32_t* cur = own.value[0].data();
            int32_t* up = own.value[1].data();
            int32_t* up2 = own.value[2].data();
            if (!y)
                for (int k = i - 1; k <= i + 2; k++) up[k] = up2[k] = cur[i - 1];
            const int N = up[i], W = x || !y ? cur[i - 1] : N;
            const int NW = up[i - 1], NE = up[i + 1];
            const int WW = cur[i - 2], NN = up2[i], NNE = up2[i + 1], NNW = up2[i - 1];
            const int iy = int(y);
            const int flat = W + NE - N;
            const int P = past ? then(x, iy) : flat;
            const int PW = past ? then(x - 1, iy) : W, PN = past ? then(x, iy - 1) : N;
            const int PNE = past ? then(x + 1, iy - 1) : NE, PNW = past ? then(x - 1, iy - 1) : NW;
            const int PE = past ? then(x + 1, iy) : NE, PS = past ? then(x, iy + 1) : N;
            const int Q = older ? int(older[size_t(iy) * width + size_t(x)]) : P;

            const int guesses[kTimed] = {flat, N, W, W + N - NW, NE, N + NE - NNE, W + N - NW, (W + NE) / 2, NW,
                                         N + NW - NNW, 2 * N - NN, 2 * W - WW, NE + NE - NNE,
                                         P, P + W - PW, P + N - PN, P + NE - PNE, P + (W - PW + N - PN) / 2, P + NW - PNW,
                                         (P + Q) / 2, std::max(0, std::min(255 * 8, 2 * P - Q))};

            const int32_t* left = &own.off[0][size_t(i - 1) * kTimed];
            const int32_t* left2 = &own.off[0][size_t(i - 2) * kTimed];
            const int32_t* above = &own.off[1][size_t(i) * kTimed];
            const int32_t* aboveLeft = &own.off[1][size_t(i - 1) * kTimed];
            const int32_t* aboveRight = &own.off[1][size_t(i + 1) * kTimed];
            const int32_t* above2 = &own.off[2][size_t(i) * kTimed];
            uint64_t sum = 0, total = 0;
            int best = 1 << 30;
            for (int k = 0; k < kTimed; k++) {
                const uint64_t t = blend.trust[4 + left[k] + left2[k] + above[k] + aboveLeft[k] + aboveRight[k] + above2[k]];
                sum += t * uint64_t(int64_t(guesses[k]) + 32768);
                total += t;
                best = std::min(best, left[k] + above[k] + aboveRight[k]);
            }
            const int base = int32_t(sum / total) - 32768;

            own.near.start();
            for (int k = 0; k < 12; k++) own.near.add(own.value[-kAround[k][1]][size_t(i + kAround[k][0])] - base);
            if (past) {
                own.near.add(P - base), own.near.add(PE - base), own.near.add(PS - base);
                own.near.add(PW - base), own.near.add(PN - base);
                own.near.add(P + W - PW - base), own.near.add(P + N - PN - base);
                own.near.add(Q - base);
            }
            own.near.add(32);
            const int p1 = own.near.guess();

            const int32_t* m0 = own.miss[0].data();
            const int32_t* m1 = own.miss[1].data();
            own.after.start();
            own.after.add(m0[i - 1]);
            own.after.add(m1[i]);
            own.after.add(m1[i - 1]);
            own.after.add(m1[i + 1]);
            own.after.add(m0[i - 2]);
            own.after.add(own.miss[2][i]);
            own.after.add(was(x, iy)), own.after.add(was(x + 1, iy)), own.after.add(was(x, iy + 1));
            const int p2 = own.after.guess();
            int p = base + p1 + p2;

            const int eW = own.size[0][i - 1], eN = own.size[1][i];
            const int eNW = own.size[1][i - 1], eNE = own.size[1][i + 1];
            const int rough = 2 * eW + 2 * eN + eNW + eNE;
            const int moved = (std::abs(W - PW) + std::abs(N - PN) + std::abs(NE - PNE) + std::abs(NW - PNW)) / 4;
            int ctx;
            {
                const int v = rough / 6 + 2;
                int top = 1;
                while (v >> (top + 1)) top++;
                ctx = std::min(23, (top - 1) * 2 + (v >> (top - 1) & 1));
            }
            const int shape = (N > p) | (W > p) << 1 | (NW > p) << 2 | (NE > p) << 3 | (NN > p) << 4 | (WW > p) << 5 |
                              (P > p) << 6 | (2 * W - WW > p) << 7;
            const size_t b = size_t(shape) * 16 + size_t(std::min(15, ctx)) + (past ? 4096 : 0);
            if (own.seen[b]) p += own.bias[b] / own.seen[b];
            p = std::max(0, std::min(255 * 8, p));
            const int guess = (p + 4) >> 3;

            Number& n = own.numbers;
            n.at[0] = uint32_t(ctx);
            n.at[1] = uint32_t(step(eN) * 16 + step(eW));
            n.at[2] = uint32_t(step(best / 3) * 16 + step(older ? std::abs(P - Q) : moved));
            n.at[3] = uint32_t(slope(W - NW) * 81 + slope(N - NW) * 9 + slope(N - NE) + 729 * (ctx / 8));
            n.at[4] = uint32_t(slope(p - P) * 81 + slope(W - PW) * 9 + slope(N - PN) + 729 * (ctx / 8));
            n.at[5] = uint32_t(std::max(0, std::min(127, (p >> 5) + 64)) * 24 + ctx);
            n.at[6] = uint32_t(shape * 16 + std::min(15, ctx));
            n.at[7] = uint32_t(guess + 256);
            n.at[8] = uint32_t(std::max(-383, std::min(383, (P >> 3) - guess)) + 384);
            n.mix = uint32_t(ctx);

            const size_t where = y * width + size_t(x);
            int value = 0, d = 0;
            if (in) value = in[where], d = value - guess;
            d = n.code(coder, d);
            if (!in) {
                value = guess + d;
                if (value < 0 || value > 255) throw std::runtime_error("corrupt block");
                out[where] = uint8_t(value);
            }

            const int32_t real = value * 8;
            own.near.learn(real - base - p1);
            own.after.learn(real - base - p1 - p2);
            own.bias[b] += real - p;
            if (++own.seen[b] >= 40) own.bias[b] /= 2, own.seen[b] /= 2;
            cur[i] = real;
            for (int k = 0; k < kTimed; k++) own.off[0][size_t(i) * kTimed + k] = std::min(kMissCap, std::abs(guesses[k] - real));
            own.miss[0][i] = real - (base + p1 + p2);
            own.old_miss[where] = own.miss[0][i];
            own.size[0][i] = std::abs(real - p);
        }
        for (int i = 0; i < kPad; i++) {
            own.value[0][size_t(i)] = own.value[0][kPad];
            own.value[0][size_t(w + kPad + i)] = own.value[0][size_t(w + kPad - 1)];
        }
    }
}

// One stretch of film in a block: `frames` whole frames, `between` bytes apart,
// after `gap` bytes that are not film.
struct Run {
    size_t gap, width, height, chroma, frames, between;
};
const size_t kMono = 0, kColour420 = 1, kColour422 = 2, kColour444 = 3;
const size_t kLeast = 16384, kWidest = 65535, kBetween = 6;

inline size_t planes(const Run& r) { return r.chroma == kMono ? 1 : 3; }
inline size_t plane_width(const Run& r, size_t p) { return p && r.chroma != kColour444 ? (r.width + 1) / 2 : r.width; }
inline size_t plane_height(const Run& r, size_t p) { return p && r.chroma == kColour420 ? (r.height + 1) / 2 : r.height; }
inline size_t frame_size(const Run& r) {
    size_t all = 0;
    for (size_t p = 0; p < planes(r); p++) all += plane_width(r, p) * plane_height(r, p);
    return all;
}

// The planes from `first` to before `last`, of every frame in turn. Packing,
// `in` points at the first frame and `out` is null; unpacking the other way.
template <class C, class Tick>
void walk_run(C& coder, const uint8_t* in, uint8_t* out, const Run& r, size_t first, size_t last, Tick tick) {
    const size_t size = frame_size(r), period = size + r.between;
    std::unique_ptr<State> state[3];
    std::unique_ptr<MoveCoder> movers[3];
    for (size_t p = first; p < last; p++) state[p].reset(new State), movers[p].reset(new MoveCoder);
    std::vector<int16_t> before, older;
    for (size_t t = 0; t < r.frames; t++) {
        size_t at = 0;
        for (size_t p = 0; p < planes(r); p++) {
            const size_t w = plane_width(r, p), h = plane_height(r, p), here = t * period + at;
            at += w * h;
            if (p < first || p >= last) continue;
            const uint8_t* src = in ? in + here : nullptr;
            const uint8_t* done = in ? in : out;  // where the frames before can be read
            Moves m;
            m.wide = (w + kBlock - 1) / kBlock, m.high = (h + kBlock - 1) / kBlock;
            m.x.assign(m.wide * m.high, 0), m.y.assign(m.wide * m.high, 0);
            if (t) {
                const uint8_t* prev = done + here - period;
                if (in) m = find_moves(src, prev, int(w), int(h));
                movers[p]->code(coder, m);
                line_up(prev, int(w), int(h), m, before);
            }
            if (t > 1) {
                for (int& q : m.x) q *= 2;
                for (int& q : m.y) q *= 2;
                line_up(done + here - 2 * period, int(w), int(h), m, older);
            }
            walk(coder, src, out ? out + here : nullptr, t ? before.data() : nullptr, t > 1 ? older.data() : nullptr, w, h, *state[p]);
            tick(w * h);
        }
    }
}

// Finds YUV4MPEG2 film of 8 bits, fed the blocks of a file in order.
struct Finder {
    size_t width = 0, height = 0, chroma = 0;
    size_t size = 0;   // of a frame, or 0 when not in a film
    size_t phase = 0;  // how far into a FRAME line and its frame the next block starts

    std::vector<Run> find(const uint8_t* s, size_t n) {
        std::vector<Run> runs;
        size_t end = 0, p = 0;
        if (size) p = take(runs, end, s, n, phase ? size + kBetween - phase : 0);
        while (!size && p + 10 < n) {
            const void* y = std::memchr(s + p, 'Y', n - p - 10);
            if (!y) break;
            p = size_t(static_cast<const uint8_t*>(y) - s);
            const size_t head = std::memcmp(s + p, "YUV4MPEG2 ", 10) == 0 ? header(s + p, n - p) : 0;
            if (head) p = take(runs, end, s, n, p + head);
            else p++;
        }
        return runs;
    }

   private:
    // Frames from the FRAME line at `at`, as many as are whole in this block.
    size_t take(std::vector<Run>& runs, size_t& end, const uint8_t* s, size_t n, size_t at) {
        const size_t period = size + kBetween;
        if (at >= n) {  // the block ends inside the frame before the line
            phase = (period - (at - n)) % period;
            return n;
        }
        size_t frames = 0, p = at;
        while (p + period <= n && std::memcmp(s + p, "FRAME\n", kBetween) == 0) frames++, p += period;
        if (frames && frames * size >= kLeast) {
            runs.push_back({at + kBetween - end, width, height, chroma, frames, kBetween});
            end = p;
        }
        if (p + period <= n) {  // something else follows: the film is over
            size = 0, phase = 0;
            return p;
        }
        const size_t left = n - p;
        if (std::memcmp(s + p, "FRAME\n", std::min(left, kBetween)) != 0) {
            size = 0, phase = 0;
            return p;
        }
        phase = left;
        return n;
    }

    // The length of the header line if it is film that can be read, else 0.
    size_t header(const uint8_t* s, size_t n) {
        const void* stop = std::memchr(s, '\n', std::min<size_t>(n, 256));
        if (!stop) return 0;
        const size_t len = size_t(static_cast<const uint8_t*>(stop) - s);
        width = 0, height = 0, chroma = kColour420;
        for (size_t i = 9; i + 1 < len; i++) {
            if (s[i] != ' ') continue;
            size_t j = i + 2, v = 0;
            if (s[i + 1] == 'W' || s[i + 1] == 'H') {
                for (; j < len && s[j] >= '0' && s[j] <= '9' && v <= kWidest; j++) v = v * 10 + size_t(s[j] - '0');
                (s[i + 1] == 'W' ? width : height) = v;
            } else if (s[i + 1] == 'C') {
                while (j < len && s[j] != ' ') j++;
                const std::string c(reinterpret_cast<const char*>(s) + i + 2, j - i - 2);
                if (c == "mono") chroma = kMono;
                else if (c == "422") chroma = kColour422;
                else if (c == "444") chroma = kColour444;
                else if (c != "420" && c != "420jpeg" && c != "420mpeg2" && c != "420paldv") return 0;
            }
        }
        if (!width || !height || width > kWidest || height > kWidest) return 0;
        if (uint64_t(width) * height > (uint64_t(64) << 20)) return 0;
        size = frame_size({0, width, height, chroma, 1, kBetween});
        if (size > (size_t(64) << 20)) size = 0;
        return size ? len + 1 : 0;
    }
};

}  // namespace film
}  // namespace pith
