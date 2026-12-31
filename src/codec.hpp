// The pith container and block codec.
//
// File:  "PITH" version, then blocks, then an end mark with a CRC-32 of
//        the whole input, so a block missing at the end shows.
// Block: type (1 packed, 2 stored), raw length, for packed blocks the payload
//        length, a CRC-32 of all the input up to the end of this block, and
//        the payload. So each block can be checked before it is let out, and
//        a block that is missing or out of place does not fit the next one.
// Payload: what was done to the block first (0 for nothing), the sort index if
//        it was sorted, the size of the first walk, then the two walks,
//        arithmetic coded: middle to end, and middle back to start. Neither
//        needs the other, so both can run at once.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

#include "bwt.hpp"
#include "coder.hpp"
#include "deep.hpp"
#include "direct.hpp"
#include "mesh.hpp"
#include "packed.hpp"
#include "film.hpp"
#include "picture.hpp"
#include "sound.hpp"
#include "model.hpp"
#include "records.hpp"

// A web page and Joshua Tree give a program one thread.
#if defined(__wasm__) && !defined(PITH_ONE_THREAD)
#define PITH_ONE_THREAD
#endif

namespace pith {

const uint8_t kVersion = 11;       // release 10, frozen: see tests/frozen
const uint8_t kSmallVersion = 12;  // the same, and blocks may be deep: release 11
const uint8_t kMeshVersion = 13;   // the same, and blocks may be meshes: release 12
const uint8_t kSoundVersion = 14;  // the same, and blocks may be sound: release 13
const uint8_t kPictureVersion = 15;  // the same, and blocks may be pictures: release 14
const uint8_t kFilmVersion = 16;     // the same, and blocks may be film: release 15
const uint8_t kPackedVersion = 17;   // the same, and a block may be a file packed already: release 17
const uint8_t kJpegVersion = 18;     // the same, and a JPEG may be one of them: release 18
inline bool known_version(uint8_t v) { return v >= kVersion && v <= kJpegVersion; }
const size_t kMaxBlock = size_t(64) << 20;
const size_t kDefaultBlock = size_t(16) << 20;
const size_t kInHand = size_t(32) << 20;  // input being worked on at once, unless one block is bigger
const size_t kManyThreads = 8;            // with this many, packing the usual way has twice as much in hand
const size_t kDeepWeight = size_t(16) << 20;  // a deep block counts as this much or more: its model takes 340 MB

struct CrcTable {
    uint32_t t[256];
    constexpr CrcTable() : t() {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
    }
};
static constexpr CrcTable kCrc;

// Pass the last result back in as `crc` to carry on over more data.
inline uint32_t crc32(const uint8_t* p, size_t n, uint32_t crc = 0) {
    uint32_t c = ~crc;
    for (size_t i = 0; i < n; i++) c = kCrc.t[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

inline void put_u32(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i)));
}

inline void put_varint(std::vector<uint8_t>& o, uint32_t v) {
    while (v >= 0x80) {
        o.push_back(uint8_t(v) | 0x80);
        v >>= 7;
    }
    o.push_back(uint8_t(v));
}

struct Cursor {
    const uint8_t* p;
    const uint8_t* end;
    uint8_t byte() {
        if (p >= end) throw std::runtime_error("truncated input");
        return *p++;
    }
    uint32_t u32() {
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) v |= uint32_t(byte()) << (8 * i);
        return v;
    }
    uint32_t varint() {
        uint32_t v = 0;
        for (int shift = 0; shift < 35; shift += 7) {
            uint8_t b = byte();
            v |= uint32_t(b & 0x7F) << shift;
            if (!(b & 0x80)) return v;
        }
        throw std::runtime_error("corrupt block");
    }
};

// How many threads to use. 0 asks for one per core.
inline size_t thread_count(int threads) {
#if defined(PITH_ONE_THREAD)
    return threads > 0 ? size_t(threads) : 1;
#else
    return threads > 0 ? size_t(threads) : std::max(1u, std::thread::hardware_concurrency());
#endif
}

// How many blocks to pack at once. Big blocks need a lot of memory each, so at
// most 32 MiB of input is in hand at a time, or one block if that is more. A
// block seldom keeps more than two threads busy, so with eight or more it is 64 MiB. Not
// in the small mode, whose blocks take far more memory and share more threads.
inline size_t worker_count(int threads, size_t block, bool small) {
    const size_t count = thread_count(threads), in_hand = count >= kManyThreads && !small ? 2 * kInHand : kInHand;
    if (small) block = std::max(block, kDeepWeight);
    return std::min(count, std::max<size_t>(1, in_hand / block));
}

// Threads that no block is using. A block takes one, if there is one, to run
// its two walks side by side.
struct Spare {
    std::atomic<int> free;
    explicit Spare(size_t n) : free(int(std::min<size_t>(n, 1024))) {}
    bool take() {
        int n = free;
        while (n > 0)
            if (free.compare_exchange_weak(n, n - 1)) return true;
        return false;
    }
    void give() { free++; }
};

// Run job(0) to job(count - 1) on several threads. If any of them throws, the
// first exception is thrown again here once every thread has stopped. A thread
// with nothing left to do goes to `spare`.
template <class Job>
void run_jobs(size_t count, size_t workers, Spare& spare, Job job) {
#if defined(PITH_ONE_THREAD)
    (void)workers;
    for (size_t i = 0; i < count; i++) job(i);
    spare.give();
#else
    std::atomic<size_t> next{0};
    std::vector<std::exception_ptr> errors(count);
    auto work = [&] {
        for (size_t i; (i = next++) < count;) {
            try {
                job(i);
            } catch (...) {
                errors[i] = std::current_exception();
                next = count;
            }
        }
        spare.give();
    };
    std::vector<std::thread> pool;
    for (size_t i = 1; i < std::min(workers, count); i++) {
        try {
            pool.emplace_back(work);
        } catch (const std::system_error&) {
            break;  // no more threads to be had: carry on with these
        }
    }
    work();
    for (std::thread& t : pool) t.join();
    for (std::exception_ptr& e : errors)
        if (e) std::rethrow_exception(e);
#endif
}

// Run job(0) and job(1), at the same time if a thread can be spared.
template <class Job>
void run_pair(Spare& spare, Job job) {
    const bool both = spare.take();
    Spare after(0);
    try {
        run_jobs(2, both ? 2 : 1, after, job);
    } catch (...) {
        if (both) spare.give();
        throw;
    }
    if (both) spare.give();
}

// Threads taken from `spare` for a while, and handed back however that ends.
struct Loan {
    Spare& from;
    size_t count = 0;
    Loan(Spare& spare, size_t most) : from(spare) {
        while (count < most && from.take()) count++;
    }
    ~Loan() {
        for (; count > 0; count--) from.give();
    }
    Loan(const Loan&) = delete;
    Loan& operator=(const Loan&) = delete;
};

// The two walks, out from the middle, each with its own model and output.
template <class M>
void pack_walks(uint8_t* b, size_t n, std::vector<uint8_t> (&walk)[2], Spare& spare, Progress* progress) {
    const size_t mid = n / 2;
    run_pair(spare, [&](size_t i) {
        Encoder enc(walk[i]);
        M model(n - mid);
        if (i == 0) model.walk(enc, b + mid, 1, n - mid, progress);
        else model.walk(enc, b + mid - 1, -1, mid, progress);
        enc.finish();
    });
}

template <class M>
void unpack_walks(uint8_t* b, size_t n, const uint8_t* p, const uint8_t* cut, const uint8_t* end, Spare& spare,
                  Progress* progress) {
    const size_t mid = n / 2;
    run_pair(spare, [&](size_t i) {
        Decoder dec(i == 0 ? p : cut, i == 0 ? cut : end);
        M model(n - mid);
        if (i == 0) model.walk(dec, b + mid, 1, n - mid, progress);
        else model.walk(dec, b + mid - 1, -1, mid, progress);
        if (!dec.done()) throw std::runtime_error("corrupt block");
    });
}

inline std::vector<uint8_t> pack_shaped(const uint8_t* s, size_t n, Shape shape, Spare& spare,
                                        Progress* progress) {
    const size_t raw = n;
    std::vector<uint8_t> block;
    if (shape.kind != Shape::kPlain) block = arrange(s, n, shape);
    if (block.size() > n) shape = Shape();  // lines with nothing in common
    if (shape.kind != Shape::kPlain) s = block.data(), n = block.size();
    uint32_t primary = 0;
    if (shape.sorts()) block = bwt_forward(s, n, primary);
    if (progress) progress->add(raw + 3 * (raw - n));
    std::vector<uint8_t> walk[2];
    if (shape.sorts()) pack_walks<Model>(block.data(), n, walk, spare, progress);
    else pack_walks<DirectModel>(block.data(), n, walk, spare, progress);
    std::vector<uint8_t> out;
    put_varint(out, shape.code());
    if (shape.kind == Shape::kLines) put_varint(out, uint32_t(n));
    if (shape.sorts()) put_varint(out, primary);
    put_varint(out, uint32_t(walk[0].size()));
    for (const std::vector<uint8_t>& w : walk) out.insert(out.end(), w.begin(), w.end());
    return out;
}

const size_t kLeastDeepWidth = 5;  // narrower records are followed well enough without

// The surest guess costs 1/1376 of a bit, so a packed byte cannot stand for
// more than about 11,000 bytes. A block that says so is damaged.
const size_t kMostBytes = 12000;

// How much progress a byte is worth when packing the small way: 4 for the usual
// way, which is done first, and the rest for the deep model.
const uint64_t kSmallWork = 40;

const size_t kHelpers = 3;  // threads a deep block borrows at most: the blending keeps one busy by itself

// What DeepModel::walk does, sharing the work with any threads to spare. While
// one stretch of the block is written, the contexts are asked about the next.
inline void walk_deep(DeepModel& model, Encoder& enc, uint8_t* b, size_t n, Spare& spare, Progress* progress, uint64_t unit) {
    DeepModel::Ahead part[2];
    DeepModel::Ahead *next = &part[0], *ready = &part[1];
    uint64_t past = 0;
    for (size_t at = 0; at < n || ready->count > 0;) {
        const Loan help(spare, kHelpers);
        const size_t some = std::min(size_t(DeepModel::kAhead), n - at);
        if (help.count == 0 && ready->count == 0) {
            model.walk_part(enc, b, at, at + some, past, progress, unit);
            at += some;
            continue;
        }
        // With no help left, only write what is ready.
        model.look_ahead(*next, b, at, help.count > 0 ? some : 0, past);
        at += next->count;
        Spare after(0);
        run_jobs(next->count > 0 ? 1 + size_t(DeepModel::kContexts) : 1, 1 + help.count, after, [&](size_t i) {
            if (i > 0) {
                model.ask_ahead(*next, b, int(i) - 1);
            } else if (ready->count > 0) {
                model.write_ahead(enc, *ready, b);
                if (progress) progress->add(unit * ready->count);
            }
        });
        std::swap(next, ready);
    }
}

// The small mode: one walk from the middle to the end and then from the start
// to the middle, with one model that learns from both. kind is what the block
// is: kPlain for text, a program, or kDirect for anything else. width is the
// size of its records, or 0.
inline std::vector<uint8_t> pack_deep(const uint8_t* s, size_t n, Shape::Kind kind, size_t width, Progress* progress,
                                      Spare* spare = nullptr) {
    const Shape shape{Shape::kDeep, size_t(kind)};
    std::vector<uint8_t> block = arrange(s, n, shape);
    std::rotate(block.begin(), block.begin() + ptrdiff_t(n / 2), block.end());
    std::vector<uint8_t> out;
    put_varint(out, shape.code());
    put_varint(out, uint32_t(width));
    Encoder enc(out);
    DeepModel model(n, kind != Shape::kPlain, width);
    Spare none(0);
    walk_deep(model, enc, block.data(), n, spare ? *spare : none, progress, kSmallWork - 4);
    enc.finish();
    return out;
}

// usual is the same block packed the usual way, which knows a program when it
// sees one. If it has bytes that text does not, a sample decides, and also
// picks the size of record the model's tables follow, or none.
inline std::vector<uint8_t> pack_small(const uint8_t* s, size_t n, const std::vector<uint8_t>& usual, Spare& spare,
                                       Progress* progress) {
    if (usual[0] == Shape::kX86 || usual[0] == Shape::kArm) return pack_deep(s, n, Shape::Kind(usual[0]), 0, progress, &spare);
    if (!looks_binary(s, n)) return pack_deep(s, n, Shape::kPlain, 0, progress, &spare);
    const size_t look = std::min<size_t>(n, 131072);
    const uint8_t* at = s + (n - look) / 2;
    auto sample = [&](Shape::Kind kind, size_t w) { return pack_deep(at, look, kind, w, nullptr, &spare).size(); };
    const Widths found = find_widths(s, n);
    size_t width = found.best < kLeastDeepWidth ? 0 : found.best;
    size_t least = sample(Shape::kDirect, width);
    // The width that stands out most is not always the one that packs best.
    for (size_t w : {size_t(0), found.shortest}) {
        if (w == width || (w != 0 && w < kLeastDeepWidth)) continue;
        const size_t size = sample(Shape::kDirect, w);
        if (size < least) least = size, width = w;
    }
    const bool text = sample(Shape::kPlain, 0) < least;
    return text ? pack_deep(s, n, Shape::kPlain, 0, progress, &spare) : pack_deep(s, n, Shape::kDirect, width, progress, &spare);
}

const uint32_t kStlCode = uint32_t(8 * kStl + Shape::kDirect);
const uint32_t kPlyCode = uint32_t(8 * kPly + Shape::kDirect);
const size_t kLeastTris = 256;

inline std::vector<uint8_t> pack_block(const uint8_t* s, size_t n, Spare& spare, Progress* progress = nullptr,
                                       bool small = false, bool meshes = false,
                                       const std::vector<sound::Run>* sounds = nullptr,
                                       const std::vector<picture::Run>* pictures = nullptr,
                                       const std::vector<film::Run>* films = nullptr, bool packs = false);

const uint32_t kSoundCode = uint32_t(8 * kSound + Shape::kDirect);
const size_t kTwoHalves = size_t(1) << 17;  // frames: longer sound is coded as two halves, side by side

inline size_t sound_halves(size_t frames) { return frames >= kTwoHalves ? 2 : 1; }

// Code or decode each half of a run of sound with job(half, first frame, frames).
template <class Job>
void each_half(size_t frames, Spare& spare, Job job) {
    if (sound_halves(frames) == 1) job(0, 0, frames);
    else run_pair(spare, [&](size_t i) { job(i, i ? frames / 2 : 0, i ? frames - frames / 2 : frames / 2); });
}

// A part of a block that is packed as usual, or kept as it is if that is no smaller.
inline void put_stream(std::vector<uint8_t>& out, const std::vector<uint8_t>& raw, Spare& spare, Progress* progress) {
    if (progress) progress->add(0);  // stops here if asked to
    std::vector<uint8_t> packed;
    if (!raw.empty()) packed = pack_block(raw.data(), raw.size(), spare, progress);
    const std::vector<uint8_t>& body = !raw.empty() && packed.size() < raw.size() ? packed : raw;
    put_varint(out, uint32_t(raw.size()));
    put_varint(out, uint32_t(body.size()));
    out.insert(out.end(), body.begin(), body.end());
}

const size_t kSoundSpots = 8;  // stretches of a song tried before all of it

// The sound in a block coded sample by sample, the rest packed as a block of its
// own. Empty if a sample of it does no better than packing it as usual, or if it
// does not look like beating `have` bytes, when that is not 0.
inline std::vector<uint8_t> pack_sound(const uint8_t* s, size_t n, const std::vector<sound::Run>& runs, Spare& spare,
                                       Progress* progress, size_t have) {
    size_t all = 0, at = 0, from = 0;
    sound::Run longest{0, 0, 1};
    for (const sound::Run& r : runs) {
        from += r.gap;
        const size_t size = r.frames * 2 * r.channels;
        if (size > longest.frames * 2 * longest.channels) longest = r, at = from;
        from += size, all += size;
    }
    if (all < n / 4) return {};
    // Ask a few stretches of the longest, spread out: a song has quiet parts and loud ones.
    // Sound that repeats exactly is better sorted.
    const size_t whole = 2 * longest.channels, look = std::min(longest.frames, 65536 / whole);
    const size_t spots = std::min<size_t>(kSoundSpots, longest.frames / look);
    size_t tried = 0, usual = 0;
    for (size_t i = 0; i < spots; i++) {
        const uint8_t* here = s + at + size_t(uint64_t(longest.frames - look) * (2 * i + 1) / (2 * spots)) * whole;
        std::vector<uint8_t> coded;
        Encoder trial(coded);
        sound::walk(trial, here, nullptr, look, longest.channels, [](size_t) {});
        trial.finish();
        tried += coded.size(), usual += pack_block(here, look * whole, spare).size();
    }
    if (uint64_t(tried) * 20 >= uint64_t(usual) * 19) return {};
    if (have && uint64_t(have) * look * whole * spots <= uint64_t(tried) * all) return {};  // beaten by the sound alone
    std::vector<uint8_t> out, rest;
    put_varint(out, kSoundCode);
    put_varint(out, uint32_t(runs.size()));
    from = 0;
    for (const sound::Run& r : runs) {
        put_varint(out, uint32_t(r.gap)), put_varint(out, uint32_t(r.frames)), put_varint(out, uint32_t(r.channels));
        rest.insert(rest.end(), s + from, s + from + r.gap);
        from += r.gap + r.frames * 2 * r.channels;
    }
    rest.insert(rest.end(), s + from, s + n);
    put_stream(out, rest, spare, progress);
    from = 0;
    for (const sound::Run& r : runs) {
        from += r.gap;
        std::vector<uint8_t> coded[2];
        each_half(r.frames, spare, [&](size_t i, size_t first, size_t frames) {
            Encoder enc(coded[i]);
            sound::walk(enc, s + from + first * 2 * r.channels, nullptr, frames, r.channels,
                        [&](size_t done) { if (progress) progress->add(4 * uint64_t(done)); });
            enc.finish();
        });
        for (size_t i = 0; i < sound_halves(r.frames); i++) {
            put_varint(out, uint32_t(coded[i].size()));
            out.insert(out.end(), coded[i].begin(), coded[i].end());
        }
        from += r.frames * 2 * r.channels;
    }
    if (n / kMostBytes > out.size()) return {};
    return out;
}

inline void put_mesh(std::vector<uint8_t>& out, uint32_t code, const std::vector<mesh::Run>& runs,
                     const std::vector<uint8_t>* streams, int count, Spare& spare, Progress* progress) {
    put_varint(out, code);
    put_varint(out, uint32_t(runs.size()));
    for (const mesh::Run& r : runs) put_varint(out, uint32_t(r.gap)), put_varint(out, uint32_t(r.tris));
    for (int i = 0; i < count; i++) {
        const std::vector<uint8_t>& raw = streams[i];
        if (progress) progress->add(0);  // stops here if asked to
        std::vector<uint8_t> packed;
        if (!raw.empty()) packed = pack_block(raw.data(), raw.size(), spare, progress);
        const std::vector<uint8_t>& body = !raw.empty() && packed.size() < raw.size() ? packed : raw;
        put_varint(out, uint32_t(raw.size()));
        put_varint(out, uint32_t(body.size()));
        out.insert(out.end(), body.begin(), body.end());
    }
}

// The triangles of a PLY, numbers only. The corners stay as they are, and are
// packed as the rest. It has to beat the block packed as it is.
inline std::vector<uint8_t> pack_faces(const uint8_t* s, size_t n, Spare& spare, Progress* progress) {
    const std::vector<mesh::Run> runs = mesh::find_faces(s, n);
    size_t faces = 0;
    for (const mesh::Run& r : runs) faces += r.tris;
    if (faces < kLeastTris || faces * mesh::kFace < n / 2) return {};
    std::vector<uint8_t> streams[mesh::kFaceStreams];
    if (!mesh::split_faces(s, n, runs, streams)) return {};
    std::vector<uint8_t> out;
    put_mesh(out, kPlyCode, runs, streams, mesh::kFaceStreams, spare, progress);
    if (n / kMostBytes > out.size() || uint64_t(out.size()) * 20 >= uint64_t(pack_block(s, n, spare, progress).size()) * 19) return {};
    return out;
}

// A block of triangles taken apart, each stream packed as a block of its own.
// Empty if this is not a mesh, or if it packs no better that way.
inline std::vector<uint8_t> pack_mesh(const uint8_t* s, size_t n, Spare& spare, Progress* progress) {
    const std::vector<mesh::Run> runs = mesh::find_runs(s, n);
    size_t tris = 0, longest = 0, at = 0, from = 0;
    for (const mesh::Run& r : runs) {
        from += r.gap;
        if (r.tris > longest) longest = r.tris, at = from;
        from += r.tris * mesh::kTri;
        tris += r.tris;
    }
    if (tris < kLeastTris || tris * mesh::kTri < n / 2) return pack_faces(s, n, spare, progress);
    std::vector<uint8_t> streams[mesh::kStreams];
    if (!mesh::split(s, n, runs, streams)) return {};
    std::vector<uint8_t> out;
    put_mesh(out, kStlCode, runs, streams, mesh::kStreams, spare, progress);
    // Ask a sample of the triangles as they are. It has to save a quarter.
    const size_t look = std::min<size_t>(longest * mesh::kTri, 65536);
    const size_t plain = pack_block(s + at, look, spare).size();
    if (n / kMostBytes > out.size() || uint64_t(out.size()) * look * 4 >= uint64_t(plain) * n * 3) return {};
    return out;
}

const uint32_t kPictureCode = uint32_t(8 * kPicture + Shape::kDirect);
const size_t kTwoBands = size_t(1) << 21;  // bytes: a bigger picture is coded as two bands, side by side. Each learns from the start, which costs a little

inline size_t picture_bands(const picture::Run& r) { return r.rows >= 2 && r.rows * r.width * r.channels >= kTwoBands ? 2 : 1; }

// Code or decode each band of a picture with job(band, first row, rows).
template <class Job>
void each_band(const picture::Run& r, Spare& spare, Job job) {
    if (picture_bands(r) == 1) job(0, 0, r.rows);
    else run_pair(spare, [&](size_t i) { job(i, i ? r.rows / 2 : 0, i ? r.rows - r.rows / 2 : r.rows / 2); });
}

// What a few rows of the biggest picture say about a block of them.
struct Sight {
    size_t all = 0;              // bytes of pictures in the block
    size_t tried = 0, bytes = 1;  // what some rows from its middle came to, and how long they were
    bool worth = false;           // worth coding pixel by pixel at all
    bool sure = false;            // so far ahead in three places that the usual way need not be tried
};

// A drawing with little in it is better sorted, so rows from the middle are
// packed both ways, then rows from either side of it if the first did well.
inline Sight look_at(const uint8_t* s, size_t n, const std::vector<picture::Run>& runs, Spare& spare) {
    Sight seen;
    size_t at = 0, from = 0;
    picture::Run longest{0, 1, 0, 1, 1};
    for (const picture::Run& r : runs) {
        from += r.gap;
        if (r.rows * r.stride > longest.rows * longest.stride) longest = r, at = from;
        from += r.rows * r.stride, seen.all += r.rows * r.stride;
    }
    if (seen.all < n / 4) return seen;
    const size_t look = std::min(longest.rows, std::max<size_t>(16, 98304 / longest.stride)), bytes = look * longest.stride;
    for (size_t quarter : {2, 1, 3}) {
        const uint8_t* spot = s + at + (longest.rows - look) * quarter / 4 * longest.stride;
        std::vector<uint8_t> tried;
        Encoder trial(tried);
        picture::walk(trial, spot, nullptr, longest.width, look, longest.channels, longest.stride, [](size_t) {});
        trial.finish();
        const uint64_t usual = pack_block(spot, bytes, spare).size();
        if (quarter == 2) {
            seen.tried = tried.size(), seen.bytes = bytes;
            seen.worth = uint64_t(tried.size()) * 10 < usual * 11;
            if (longest.rows < 3 * look) return seen;  // too small to be worth sampling twice more
        }
        if (uint64_t(tried.size()) * 100 >= usual * 85) return seen;
    }
    seen.sure = true;
    return seen;
}

// The pictures in a block coded pixel by pixel, the rest packed as a block of
// its own, the unused ends of their rows with it. Empty if `seen` says it is not
// worth it, or if it does not look like coming near `have` bytes, when that is
// not 0. A sample is too short to show this coder at its best, so it is given a
// tenth, and the smaller of the two is kept.
inline std::vector<uint8_t> pack_picture(const uint8_t* s, size_t n, const std::vector<picture::Run>& runs, const Sight& seen,
                                         Spare& spare, Progress* progress, size_t have) {
    if (!seen.worth) return {};
    if (have && uint64_t(have) * seen.bytes * 11 <= uint64_t(seen.tried) * seen.all * 10) return {};  // beaten by the pictures alone
    std::vector<uint8_t> out, rest;
    size_t from = 0;
    put_varint(out, kPictureCode);
    put_varint(out, uint32_t(runs.size()));
    from = 0;
    for (const picture::Run& r : runs) {
        for (size_t v : {r.gap, r.width, r.rows, r.channels, r.stride}) put_varint(out, uint32_t(v));
        rest.insert(rest.end(), s + from, s + from + r.gap);
        from += r.gap;
        const size_t used = r.width * r.channels;
        for (size_t y = 0; y < r.rows; y++, from += r.stride) rest.insert(rest.end(), s + from + used, s + from + r.stride);
    }
    rest.insert(rest.end(), s + from, s + n);
    put_stream(out, rest, spare, progress);
    from = 0;
    picture::Planes kept[2];  // one for each band
    for (const picture::Run& r : runs) {
        from += r.gap;
        std::vector<uint8_t> coded[2];
        each_band(r, spare, [&](size_t i, size_t first, size_t rows) {
            Encoder enc(coded[i]);
            picture::walk(enc, s + from + first * r.stride, nullptr, r.width, rows, r.channels, r.stride,
                          [&](size_t done) { if (progress) progress->add(4 * uint64_t(done)); }, &kept[i]);
            enc.finish();
        });
        for (size_t i = 0; i < picture_bands(r); i++) {
            put_varint(out, uint32_t(coded[i].size()));
            out.insert(out.end(), coded[i].begin(), coded[i].end());
        }
        from += r.rows * r.stride;
    }
    return out;
}

const uint32_t kFilmCode = uint32_t(8 * kFilm + Shape::kDirect);
const size_t kFramesInBlock = 24;  // what a block of film holds, if a block can be that big
const size_t kTwoParts = size_t(1) << 21;  // bytes of film: colour this long is two parts. The file does not say, so part of the format

// Code or decode a stretch of film with job(part, first plane, last plane). A
// long stretch in colour is two parts, side by side: the light and the colour.
inline size_t film_parts(const film::Run& r) {
    return film::planes(r) == 3 && r.frames * film::frame_size(r) >= kTwoParts ? 2 : 1;
}
template <class Job>
void each_part(const film::Run& r, Spare& spare, Job job) {
    if (film_parts(r) == 1) job(0, 0, film::planes(r));
    else run_pair(spare, [&](size_t i) { job(i, i ? 1 : 0, i ? 3 : 1); });
}

// The film in a block coded frame by frame, the rest packed as a block of its
// own, the lines between frames with it.
inline std::vector<uint8_t> pack_film(const uint8_t* s, size_t n, const std::vector<film::Run>& runs, Spare& spare,
                                      Progress* progress) {
    std::vector<uint8_t> out, rest;
    put_varint(out, kFilmCode);
    put_varint(out, uint32_t(runs.size()));
    size_t from = 0;
    for (const film::Run& r : runs) {
        for (size_t v : {r.gap, r.width, r.height, r.chroma, r.frames, r.between}) put_varint(out, uint32_t(v));
        rest.insert(rest.end(), s + from, s + from + r.gap);
        from += r.gap;
        const size_t size = film::frame_size(r);
        for (size_t t = 0; t + 1 < r.frames; t++)
            rest.insert(rest.end(), s + from + t * (size + r.between) + size, s + from + (t + 1) * (size + r.between));
        from += r.frames * size + (r.frames - 1) * r.between;
    }
    rest.insert(rest.end(), s + from, s + n);
    put_stream(out, rest, spare, progress);
    from = 0;
    for (const film::Run& r : runs) {
        from += r.gap;
        std::vector<uint8_t> coded[2];
        each_part(r, spare, [&](size_t i, size_t first, size_t last) {
            Encoder enc(coded[i]);
            film::walk_run(enc, s + from, nullptr, r, first, last,
                           [&](size_t done) { if (progress) progress->add(4 * uint64_t(done)); });
            enc.finish();
        });
        for (size_t i = 0; i < film_parts(r); i++) {
            put_varint(out, uint32_t(coded[i].size()));
            out.insert(out.end(), coded[i].begin(), coded[i].end());
        }
        from += r.frames * film::frame_size(r) + (r.frames - 1) * r.between;
    }
    return out;
}

const uint32_t kPackedCode = uint32_t(8 * kPacked + Shape::kDirect);
const uint32_t kPhotoCode = uint32_t(8 * kPhoto + Shape::kDirect);
inline std::vector<uint8_t> pack_packed(const uint8_t* s, size_t n, bool small, Spare& spare, Progress* progress,
                                        size_t& pictured);
inline std::vector<uint8_t> unpack_packed(Cursor& in, size_t n, bool photo, Spare& spare, Progress* progress);

// The bands of a big JPEG, side by side on whatever threads are spare.
inline jpeg::Run beside(Spare& spare) {
    return [&spare](size_t n, const std::function<void(size_t)>& job) {
        Loan loan(spare, n - 1);
        Spare after(0);
        run_jobs(n, 1 + loan.count, after, job);
    };
}

inline std::vector<uint8_t> pack_block(const uint8_t* s, size_t n, Spare& spare, Progress* progress, bool small,
                                       bool meshes, const std::vector<sound::Run>* sounds,
                                       const std::vector<picture::Run>* pictures, const std::vector<film::Run>* films,
                                       bool packs) {
    // PNG, JPEG, ZIP and gzip files are opened up, if that comes out smaller than leaving them alone.
    if (packs) {
        Progress work(progress, uint64_t(small ? kSmallWork : 4) * n);
        size_t pictured = 0;
        std::vector<uint8_t> out = pack_packed(s, n, small, spare, &work, pictured);
        const bool fits = !out.empty() && n / kMostBytes <= out.size();
        // Nothing else comes near for a block that is nearly all photos, so it is not tried.
        if (!(fits && pictured >= n - n / 16 && out.size() < n - n / 10)) {
            std::vector<uint8_t> usual = pack_block(s, n, spare, &work, small, meshes, sounds, pictures, films, false);
            if (!fits || usual.size() <= out.size()) out = std::move(usual);
        }
        work.finish();
        return out;
    }
    // A block is coded as film, sound or pictures, whichever there is more of.
    size_t heard = 0, shown = 0, played = 0;
    if (sounds)
        for (const sound::Run& r : *sounds) heard += r.frames * 2 * r.channels;
    if (pictures)
        for (const picture::Run& r : *pictures) shown += r.rows * r.stride;
    if (films)
        for (const film::Run& r : *films) played += r.frames * film::frame_size(r);
    // Film is coded frame by frame and tried as usual too, which is far quicker.
    if (played > n / 4 && played >= heard && played >= shown) {
        Progress work(progress, uint64_t(small ? kSmallWork : 4) * n);
        std::vector<uint8_t> usual = pack_block(s, n, spare, &work, small, meshes);
        std::vector<uint8_t> out = pack_film(s, n, *films, spare, &work);
        if (usual.size() < out.size()) out = std::move(usual);
        work.finish();
        return out;
    }
    if (heard || shown) {
        Progress work(progress, uint64_t(small ? kSmallWork : 4) * n);
        std::vector<uint8_t> usual;
        const bool pictured = shown > heard;
        Sight seen;
        if (pictured) seen = look_at(s, n, *pictures, spare);
        // What repeats is tried as usual first, and coded as sound only if that may be
        // smaller. So are pictures, unless a sample puts them well ahead.
        if (small || sound::repeats(s, n) || (pictured && !seen.sure)) usual = pack_block(s, n, spare, &work, small, meshes);
        std::vector<uint8_t> out = pictured ? pack_picture(s, n, *pictures, seen, spare, &work, small ? 0 : usual.size())
                                            : pack_sound(s, n, *sounds, spare, &work, small ? 0 : usual.size());
        if (out.empty() && usual.empty()) usual = pack_block(s, n, spare, &work, small, meshes);
        if (out.empty() || (!usual.empty() && usual.size() < out.size())) out = std::move(usual);
        work.finish();
        return out;
    }
    if (meshes) {
        Progress work(progress, uint64_t(small ? kSmallWork : 4) * n);
        std::vector<uint8_t> out = pack_mesh(s, n, spare, &work);
        // Asked for the smallest, look at both.
        if (out.empty() || small) {
            std::vector<uint8_t> usual = pack_block(s, n, spare, &work, small, false);
            if (out.empty() || usual.size() < out.size()) out = std::move(usual);
        }
        work.finish();
        return out;
    }
    if (small) {
        std::vector<uint8_t> usual = pack_block(s, n, spare, progress);
        std::vector<uint8_t> deep = pack_small(s, n, usual, spare, progress);
        return deep.size() < usual.size() && n / kMostBytes <= deep.size() ? deep : usual;
    }
    Shape shape = find_shape(s, n, [&](const uint8_t* part, size_t size, Shape as) {
        return pack_shaped(part, size, as, spare, nullptr).size();
    });
    std::vector<uint8_t> out = pack_shaped(s, n, shape, spare, progress);
    // A long line over and over can shrink past what a reader will believe.
    if (n / kMostBytes > out.size()) out = pack_shaped(s, n, Shape(), spare, nullptr);
    return out;
}

inline std::vector<uint8_t> unpack_block(const uint8_t* p, size_t len, size_t n, Spare& spare,
                                         Progress* progress = nullptr, bool deep = true, bool meshes = true,
                                         bool sounds = true, bool pictures = true, bool films = true, bool packs = false);

// What pack_sound wrote, after its code.
inline std::vector<uint8_t> unpack_sound(Cursor& in, size_t n, Spare& spare, Progress* progress) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    const size_t count = in.varint();
    if (count == 0 || count > n / sound::kLeast) damaged();
    std::vector<sound::Run> runs;
    size_t used = 0, all = 0;
    for (size_t i = 0; i < count; i++) {
        sound::Run r;
        r.gap = in.varint(), r.frames = in.varint(), r.channels = in.varint();
        if (r.channels < 1 || r.channels > size_t(sound::kChannels) || r.gap > n - used) damaged();
        used += r.gap;
        if (r.frames > (n - used) / (2 * r.channels) || r.frames * 2 * r.channels < sound::kLeast) damaged();
        used += r.frames * 2 * r.channels, all += r.frames * 2 * r.channels;
        runs.push_back(r);
    }
    const size_t raw = in.varint(), len = in.varint();
    if (raw != n - all || len > raw || raw / kMostBytes > len || len > size_t(in.end - in.p)) damaged();
    std::vector<uint8_t> rest;
    if (len == raw) rest.assign(in.p, in.p + len);
    else rest = unpack_block(in.p, len, raw, spare, progress, false, false, false, false, false);
    in.p += len;
    std::vector<uint8_t> out(n);
    size_t to = 0, from = 0;
    for (const sound::Run& r : runs) {
        std::copy(rest.begin() + ptrdiff_t(from), rest.begin() + ptrdiff_t(from + r.gap), out.begin() + ptrdiff_t(to));
        from += r.gap, to += r.gap;
        const uint8_t* part[2];
        size_t size[2];
        for (size_t i = 0; i < sound_halves(r.frames); i++) {
            size[i] = in.varint();
            if (size[i] > size_t(in.end - in.p)) damaged();
            part[i] = in.p, in.p += size[i];
        }
        each_half(r.frames, spare, [&](size_t i, size_t first, size_t frames) {
            Decoder dec(part[i], part[i] + size[i]);
            sound::walk(dec, nullptr, out.data() + to + first * 2 * r.channels, frames, r.channels,
                        [&](size_t done) { if (progress) progress->add(4 * uint64_t(done)); });
            if (!dec.done()) throw std::runtime_error("corrupt block");
        });
        to += r.frames * 2 * r.channels;
    }
    std::copy(rest.begin() + ptrdiff_t(from), rest.end(), out.begin() + ptrdiff_t(to));
    if (in.p != in.end) damaged();
    return out;
}

// What pack_picture wrote, after its code.
inline std::vector<uint8_t> unpack_picture(Cursor& in, size_t n, Spare& spare, Progress* progress) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    const size_t count = in.varint();
    if (count == 0 || count > n / picture::kLeast) damaged();
    std::vector<picture::Run> runs;
    size_t used = 0, all = 0;
    for (size_t i = 0; i < count; i++) {
        picture::Run r;
        r.gap = in.varint(), r.width = in.varint(), r.rows = in.varint(), r.channels = in.varint(), r.stride = in.varint();
        if (r.channels != 1 && r.channels != 3 && r.channels != 4) damaged();
        if (r.width < 1 || r.width > picture::kWidest) damaged();
        const size_t wide = r.width * r.channels;
        if (r.stride < wide || r.stride > wide + 3 || r.gap > n - used) damaged();
        used += r.gap;
        if (r.rows > (n - used) / r.stride || r.rows * wide < picture::kLeast) damaged();
        used += r.rows * r.stride, all += r.rows * wide;
        runs.push_back(r);
    }
    const size_t raw = in.varint(), len = in.varint();
    if (raw != n - all || len > raw || raw / kMostBytes > len || len > size_t(in.end - in.p)) damaged();
    std::vector<uint8_t> rest;
    if (len == raw) rest.assign(in.p, in.p + len);
    else rest = unpack_block(in.p, len, raw, spare, progress, false, false, false, false, false);
    in.p += len;
    std::vector<uint8_t> out(n);
    size_t to = 0, from = 0;
    auto copy = [&](size_t many) {
        std::copy(rest.begin() + ptrdiff_t(from), rest.begin() + ptrdiff_t(from + many), out.begin() + ptrdiff_t(to));
        from += many, to += many;
    };
    picture::Planes kept[2];  // one for each band
    for (const picture::Run& r : runs) {
        copy(r.gap);
        const size_t start = to, wide = r.width * r.channels;
        for (size_t y = 0; y < r.rows; y++) to += wide, copy(r.stride - wide);
        const uint8_t* part[2];
        size_t size[2];
        for (size_t i = 0; i < picture_bands(r); i++) {
            size[i] = in.varint();
            if (size[i] > size_t(in.end - in.p)) damaged();
            part[i] = in.p, in.p += size[i];
        }
        each_band(r, spare, [&](size_t i, size_t first, size_t rows) {
            Decoder dec(part[i], part[i] + size[i]);
            picture::walk(dec, nullptr, out.data() + start + first * r.stride, r.width, rows, r.channels, r.stride,
                          [&](size_t done) { if (progress) progress->add(4 * uint64_t(done)); }, &kept[i]);
            if (!dec.done()) throw std::runtime_error("corrupt block");
        });
    }
    copy(rest.size() - from);
    if (in.p != in.end) damaged();
    return out;
}

// What pack_film wrote, after its code.
inline std::vector<uint8_t> unpack_film(Cursor& in, size_t n, Spare& spare, Progress* progress) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    const size_t count = in.varint();
    if (count == 0 || count > n / film::kLeast) damaged();
    std::vector<film::Run> runs;
    size_t used = 0, all = 0;
    for (size_t i = 0; i < count; i++) {
        film::Run r;
        r.gap = in.varint(), r.width = in.varint(), r.height = in.varint();
        r.chroma = in.varint(), r.frames = in.varint(), r.between = in.varint();
        if (!r.width || !r.height || r.width > film::kWidest || r.height > film::kWidest || r.chroma > film::kColour444)
            damaged();
        if (uint64_t(r.width) * r.height > n || r.gap > n - used || r.between > 256) damaged();
        used += r.gap;
        const size_t size = film::frame_size(r);
        if (size > n - used || !r.frames || r.frames - 1 > (n - used - size) / (size + r.between)) damaged();
        if (r.frames * size < film::kLeast) damaged();
        used += r.frames * size + (r.frames - 1) * r.between, all += r.frames * size;
        runs.push_back(r);
    }
    // The stream of everything else holds the lines between frames too.
    const size_t raw = in.varint(), len = in.varint();
    if (raw != n - all || len > raw || raw / kMostBytes > len || len > size_t(in.end - in.p)) damaged();
    std::vector<uint8_t> rest;
    if (len == raw) rest.assign(in.p, in.p + len);
    else rest = unpack_block(in.p, len, raw, spare, progress, false, false, false, false, false);
    in.p += len;

    std::vector<uint8_t> out(n);
    size_t to = 0, from = 0;
    auto copy = [&](size_t many) {
        if (many > rest.size() - from) damaged();
        std::copy(rest.begin() + ptrdiff_t(from), rest.begin() + ptrdiff_t(from + many), out.begin() + ptrdiff_t(to));
        from += many, to += many;
    };
    for (const film::Run& r : runs) {
        copy(r.gap);
        const size_t start = to, size = film::frame_size(r);
        for (size_t t = 0; t + 1 < r.frames; t++) to += size, copy(r.between);
        to += size;
        const uint8_t* part[2];
        size_t length[2];
        for (size_t i = 0; i < film_parts(r); i++) {
            length[i] = in.varint();
            if (length[i] > size_t(in.end - in.p)) damaged();
            part[i] = in.p, in.p += length[i];
        }
        each_part(r, spare, [&](size_t i, size_t first, size_t last) {
            Decoder dec(part[i], part[i] + length[i]);
            film::walk_run(dec, nullptr, out.data() + start, r, first, last,
                           [&](size_t done) { if (progress) progress->add(4 * uint64_t(done)); });
            if (!dec.done()) throw std::runtime_error("corrupt block");
        });
    }
    copy(rest.size() - from);
    if (in.p != in.end) damaged();
    return out;
}

// What pack_mesh wrote, after its code. A stream cannot be a mesh or deep.
inline std::vector<uint8_t> unpack_mesh(Cursor& in, size_t n, size_t kind, Spare& spare, Progress* progress) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    const size_t each = kind == kPly ? mesh::kFace : mesh::kTri;
    const size_t count = in.varint();
    if (count == 0 || count > n / each) damaged();
    std::vector<mesh::Run> runs(count);
    size_t tris = 0;
    for (mesh::Run& r : runs) {
        r.gap = in.varint();
        r.tris = in.varint();
        if (r.tris > n / each - tris) damaged();
        tris += r.tris;
    }
    std::vector<uint8_t> streams[mesh::kStreams];
    for (int i = 0; i < (kind == kPly ? int(mesh::kFaceStreams) : int(mesh::kStreams)); i++) {
        const size_t raw = in.varint(), len = in.varint();
        if (raw > (kind == kPly ? mesh::most_faces(i, n, tris) : mesh::most(i, n, tris)) || len > raw || raw / kMostBytes > len || len > size_t(in.end - in.p)) damaged();
        if (len == raw) streams[i].assign(in.p, in.p + len);
        else streams[i] = unpack_block(in.p, len, raw, spare, progress, false, false, false, false, false);
        in.p += len;
    }
    if (in.p != in.end) damaged();
    if (kind != kPly) return mesh::join(runs, streams, n);
    const std::vector<uint8_t> four[mesh::kFaceStreams] = {streams[0], streams[1], streams[2], streams[3]};
    return mesh::join_faces(runs, four, n);
}

// Deep blocks belong in version 12 and up, where the reader has counted their
// memory, and meshes in version 13.
inline std::vector<uint8_t> unpack_block(const uint8_t* p, size_t len, size_t n, Spare& spare, Progress* progress,
                                         bool deep, bool meshes, bool sounds, bool pictures, bool films, bool packs) {
    Cursor in{p, p + len};
    Shape shape;
    if (!Shape::parse(in.varint(), shape)) throw std::runtime_error("corrupt block");
    if (shape.kind == Shape::kDeep && !deep) throw std::runtime_error("corrupt block");
    const size_t raw = n;
    if (shape.kind == Shape::kDirect && (shape.width == kPacked || shape.width == kPhoto)) {
        if (!packs) throw std::runtime_error("corrupt block");
        Progress work(progress, 4 * uint64_t(raw));
        std::vector<uint8_t> out = unpack_packed(in, n, shape.width == kPhoto, spare, &work);
        work.finish();
        return out;
    }
    if (shape.kind == Shape::kDirect && shape.width == kSound) {
        if (!sounds) throw std::runtime_error("corrupt block");
        Progress work(progress, 4 * uint64_t(raw));
        std::vector<uint8_t> out = unpack_sound(in, n, spare, &work);
        work.finish();
        return out;
    }
    if (shape.kind == Shape::kDirect && shape.width == kFilm) {
        if (!films) throw std::runtime_error("corrupt block");
        Progress work(progress, 4 * uint64_t(raw));
        std::vector<uint8_t> out = unpack_film(in, n, spare, &work);
        work.finish();
        return out;
    }
    if (shape.kind == Shape::kDirect && shape.width == kPicture) {
        if (!pictures) throw std::runtime_error("corrupt block");
        Progress work(progress, 4 * uint64_t(raw));
        std::vector<uint8_t> out = unpack_picture(in, n, spare, &work);
        work.finish();
        return out;
    }
    if (shape.kind == Shape::kDirect && shape.width) {
        if (!meshes) throw std::runtime_error("corrupt block");
        Progress work(progress, 4 * uint64_t(raw));
        std::vector<uint8_t> out = unpack_mesh(in, n, shape.width, spare, &work);
        work.finish();
        return out;
    }
    if (shape.kind == Shape::kDeep) {
        const size_t width = in.varint();
        if (width != 0 && (width < kLeastDeepWidth || width > kMaxWidth || shape.width != Shape::kDirect))
            throw std::runtime_error("corrupt block");
        std::vector<uint8_t> out(n);
        Decoder dec(in.p, in.end);
        DeepModel(n, shape.width != Shape::kPlain, width).walk(dec, out.data(), n, progress);
        if (!dec.done()) throw std::runtime_error("corrupt block");
        std::rotate(out.begin(), out.begin() + ptrdiff_t(n - n / 2), out.end());
        return restore(std::move(out), shape, n);
    }
    if (shape.kind == Shape::kLines) n = in.varint();
    if (n == 0 || n > raw) throw std::runtime_error("corrupt block");
    const uint32_t primary = shape.sorts() ? in.varint() : 0;
    const size_t first = in.varint();
    if (first > size_t(in.end - in.p)) throw std::runtime_error("corrupt block");
    const uint8_t* cut = in.p + first;
    std::vector<uint8_t> out(n);
    if (shape.sorts()) {
        unpack_walks<Model>(out.data(), n, in.p, cut, in.end, spare, progress);
        out = bwt_inverse(std::move(out), primary);
    } else {
        unpack_walks<DirectModel>(out.data(), n, in.p, cut, in.end, spare, progress);
    }
    out = restore(std::move(out), shape, raw);
    if (progress) progress->add(raw + 3 * (raw - n));
    return out;
}

// A PLY with numbers in it. One written out as text has no mesh to find.
inline bool binary_ply(const uint8_t* s, size_t n) {
    const char want[] = "format binary_little_endian";
    if (n < 4 || memcmp(s, "ply", 3) != 0 || (s[3] != '\n' && s[3] != '\r')) return false;
    for (size_t i = 4; i + sizeof want <= n && i < 1024; i++)
        if (memcmp(s + i, want, sizeof want - 1) == 0) return true;
    return false;
}

// Whether to try blocks as meshes, going by the first: a PLY or triangles.
// A folder says for itself. Never by how the threads fell.
inline bool may_hold_meshes(const uint8_t* s, size_t n) {
    if (binary_ply(s, n)) return true;
    size_t tris = 0;
    for (const mesh::Run& r : mesh::find_runs(s, n)) tris += r.tris;
    return tris >= kLeastTris && tris * mesh::kTri >= n / 2;
}

// Pack everything `read` has to give and hand the result to `write`, a few
// blocks at a time, so the input can be bigger than memory.
//   size_t read(uint8_t* to, size_t n)   fills all n, or less to end the block
//                                        here. 0 is the end of the input
//   void write(const uint8_t* from, size_t n)
// The output is the same whatever the number of threads. small asks for the
// smallest file, at about a tenth of the speed. meshes says there are some
// further in than the first block, as in a folder, and sounds_inside the same
// for WAV files.
template <class Read, class Write>
void pack_stream(Read read, Write write, size_t block = kDefaultBlock, int threads = 0, Progress* progress = nullptr,
                 bool small = false, bool meshes_inside = false, bool sounds_inside = false, bool pictures_inside = false,
                 bool films_inside = false, bool packs_inside = false, bool opens = true) {
    if (block == 0 || block > kMaxBlock) throw std::runtime_error("bad block size");
    size_t workers = worker_count(threads, block, small);
    // The first block says which version this is, so the head waits for it.
    bool meshes = true, sounds = false, pictures = false, films = false, packs = false, begun = false;
    auto begin = [&](bool mesh, bool sound, bool picture, bool film) {
        picture = picture || film;
        meshes = mesh, sounds = sound || picture, pictures = picture, films = film, begun = true;
        const uint8_t head[5] = {'P', 'I', 'T', 'H', packs ? kJpegVersion : film ? kFilmVersion : picture ? kPictureVersion : sound ? kSoundVersion : mesh ? kMeshVersion : small ? kSmallVersion : kVersion};
        write(head, sizeof head);
    };
    uint32_t crc = 0;
    sound::Finder finder;  // fed in order, so the threads have no say in what it finds
    picture::Finder viewer;
    film::Finder player;
    std::vector<uint8_t> carry;  // the start of a frame, left for the next block
    for (bool more = true; more;) {
        std::vector<std::vector<uint8_t>> raw, packed;
        std::vector<std::vector<sound::Run>> heard;
        std::vector<std::vector<picture::Run>> shown;
        std::vector<std::vector<film::Run>> played;
        std::vector<uint32_t> check;
        while (more && raw.size() < workers) {
            std::vector<uint8_t> b(std::max(block, carry.size()));
            std::copy(carry.begin(), carry.end(), b.begin());
            size_t got = carry.size();
            if (b.size() > got) got += read(b.data() + got, b.size() - got);
            carry.clear();
            more = got > 0;
            if (!more) break;
            b.resize(got);
            // A block that starts anew after every few frames loses what was
            // learnt, so film with big frames is given bigger blocks.
            const bool full = got == block;
            film::Finder probe = player;
            probe.find(b.data(), b.size());
            const size_t wanted = std::min<uint64_t>(kMaxBlock, uint64_t(probe.size + film::kBetween) * kFramesInBlock);
            if (probe.size && wanted > block && block >= kDefaultBlock) {
                block = wanted;
                workers = std::min(workers, worker_count(threads, block, small));
                if (full) {
                    b.resize(block);
                    got += read(b.data() + got, block - got);
                    b.resize(got);
                }
            }
            if (!begun && raw.empty()) packs = opens && (packs_inside || packed::begins(b.data(), b.size()));
            // A photo the end of the block would cut in two starts the next one.
            if (packs && got == block && !probe.size) {
                const size_t cut = packed::cut_before_jpeg(b.data(), got);
                if (cut) {
                    carry.assign(b.begin() + ptrdiff_t(cut), b.end());
                    b.resize(cut), got = cut;
                }
            }
            std::vector<film::Run> found = player.find(b.data(), b.size());
            // End the block with a whole frame.
            if (got == block && !found.empty() && player.size && player.phase && player.phase < got) {
                const size_t cut = got - player.phase;
                carry.assign(b.begin() + ptrdiff_t(cut), b.end());
                b.resize(cut), got = cut;
                player.phase = 0;
            }
            crc = crc32(b.data(), got, crc);
            check.push_back(crc);
            heard.push_back(finder.find(b.data(), b.size()));
            shown.push_back(viewer.find(b.data(), b.size()));
            played.push_back(std::move(found));
            raw.push_back(std::move(b));
        }
        if (raw.empty()) break;
        if (!begun)
            begin(meshes_inside || may_hold_meshes(raw[0].data(), raw[0].size()), sounds_inside || !heard[0].empty(),
                  pictures_inside || !shown[0].empty(), films_inside || !played[0].empty());
        packed.resize(raw.size());
        Spare spare(thread_count(threads) - raw.size());
        run_jobs(raw.size(), workers, spare,
                 [&](size_t i) {
                     packed[i] = pack_block(raw[i].data(), raw[i].size(), spare, progress, small, meshes, sounds ? &heard[i] : nullptr,
                                            pictures ? &shown[i] : nullptr, films ? &played[i] : nullptr, packs);
                 });
        for (size_t i = 0; i < raw.size(); i++) {
            const bool shrank = packed[i].size() + 4 < raw[i].size();
            const std::vector<uint8_t>& body = shrank ? packed[i] : raw[i];
            std::vector<uint8_t> lead = {uint8_t(shrank ? 1 : 2)};
            put_u32(lead, uint32_t(raw[i].size()));
            if (shrank) put_u32(lead, uint32_t(body.size()));
            put_u32(lead, check[i]);
            write(lead.data(), lead.size());
            write(body.data(), body.size());
        }
    }
    if (!begun) begin(false, false, false, false);
    std::vector<uint8_t> tail = {0};
    put_u32(tail, crc);
    write(tail.data(), tail.size());
}

// The start of a block: type, raw length, the length of what follows and the
// checksum so far.
struct BlockHead {
    uint8_t type = 0;  // 0 is the end mark
    size_t raw = 0, len = 0;
    uint32_t check = 0;
    template <class Read>
    static BlockHead from(Read read) {
        auto need = [&](uint8_t* to, size_t n) {
            if (read(to, n) != n) throw std::runtime_error("truncated input");
        };
        auto u32 = [&] {
            uint8_t b[4];
            need(b, 4);
            return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
        };
        BlockHead h;
        need(&h.type, 1);
        if (h.type == 0) {
            h.check = u32();
            return h;
        }
        if (h.type > 2) throw std::runtime_error("corrupt block");
        h.raw = u32();
        h.len = h.type == 1 ? u32() : h.raw;
        h.check = u32();
        // A packed block is always smaller than what it holds, though not
        // unbelievably so.
        if (h.raw == 0 || h.raw > kMaxBlock || h.len > h.raw || h.raw / kMostBytes > h.len)
            throw std::runtime_error("corrupt block");
        return h;
    }
};

// A block of a file of this version, which says what kinds it may be. What is
// packed already is never inside another.
inline std::vector<uint8_t> unpack_block_of(uint8_t version, bool nested, const uint8_t* p, size_t len, size_t n, Spare& spare,
                                            Progress* progress) {
    return unpack_block(p, len, n, spare, progress, version >= kSmallVersion, version >= kMeshVersion, version >= kSoundVersion,
                        version >= kPictureVersion, version >= kFilmVersion, version >= kPackedVersion && !nested);
}

// The way back. Every byte handed to write has been checked. If this throws,
// what was written is right but the rest is missing.
template <class Read, class Write>
void unpack_stream(Read read, Write write, int threads = 0, Progress* progress = nullptr, bool nested = false) {
    uint8_t head[5];
    if (read(head, 5) != 5 || memcmp(head, "PITH", 4) != 0) throw std::runtime_error("not a pith file");
    if (!known_version(head[4])) throw std::runtime_error("packed by a different version of pith");
    uint32_t crc = 0;
    BlockHead next = BlockHead::from(read);
    while (next.type != 0) {
        std::vector<BlockHead> heads;
        std::vector<std::vector<uint8_t>> body, out;
        const size_t least = head[4] >= kSmallVersion ? kDeepWeight : 0;
        size_t held = 0;
        // At least one block, and no more than 32 MiB of output at a time.
        while (next.type != 0 && heads.size() < thread_count(threads) && (heads.empty() || held + std::max(next.raw, least) <= kInHand)) {
            std::vector<uint8_t> b(next.len);
            if (read(b.data(), next.len) != next.len) throw std::runtime_error("truncated input");
            held += std::max(next.raw, least);
            heads.push_back(next);
            body.push_back(std::move(b));
            next = BlockHead::from(read);
        }
        out.resize(heads.size());
        Spare spare(thread_count(threads) - heads.size());
        run_jobs(heads.size(), heads.size(), spare, [&](size_t i) {
            if (heads[i].type == 1) {
                out[i] = unpack_block_of(head[4], nested, body[i].data(), body[i].size(), heads[i].raw, spare, progress);
            } else {
                out[i].swap(body[i]);
                if (progress) progress->add(4 * heads[i].raw);
            }
        });
        for (size_t i = 0; i < out.size(); i++) {
            crc = crc32(out[i].data(), out[i].size(), crc);
            if (crc != heads[i].check) throw std::runtime_error("checksum mismatch");
            write(out[i].data(), out[i].size());
        }
    }
    if (crc != next.check) throw std::runtime_error("blocks missing at the end");
    uint8_t extra;
    if (read(&extra, 1) != 0) throw std::runtime_error("extra bytes after the end");
}

// The same two for data already in memory.
struct FromMemory {
    const uint8_t* p;
    size_t left;
    size_t operator()(uint8_t* to, size_t n) {
        n = std::min(n, left);
        if (n) memcpy(to, p, n);
        p += n;
        left -= n;
        return n;
    }
};

inline std::vector<uint8_t> compress(const uint8_t* s, size_t n, size_t block = kDefaultBlock,
                                     int threads = 0, Progress* progress = nullptr, bool small = false, bool opens = true) {
    if (block > n) block = std::max<size_t>(1, std::min(n, kMaxBlock));  // no need for more
    std::vector<uint8_t> out;
    FromMemory in{s, n};
    pack_stream([&](uint8_t* to, size_t k) { return in(to, k); },
                [&](const uint8_t* p, size_t k) { out.insert(out.end(), p, p + k); }, block, threads, progress, small,
                false, false, false, false, false, opens);
    return out;
}

inline std::vector<uint8_t> decompress(const uint8_t* p, size_t n, int threads = 0,
                                       Progress* progress = nullptr) {
    std::vector<uint8_t> out;
    FromMemory in{p, n};
    unpack_stream([&](uint8_t* to, size_t k) { return in(to, k); },
                  [&](const uint8_t* b, size_t k) { out.insert(out.end(), b, b + k); }, threads, progress);
    return out;
}

// A file packed already: how it was written, then what it holds, each a pith
// file of its own. With JPEGs in it, their codes come last, as they are.
inline std::vector<uint8_t> pack_packed(const uint8_t* s, size_t n, bool small, Spare& spare, Progress* progress,
                                        size_t& pictured) {
    std::vector<uint8_t> recipe, data, photos, out;
    const jpeg::Run run = beside(spare);
    if (!packed::open_file(s, n, recipe, data, photos, &pictured, run, progress) ||
        !packed::whole(s, n, recipe, data, photos, run, progress)) {
        // Called off while checking is not the same as not working out.
        if (jpeg::stopped(progress)) throw std::runtime_error("stopped");
        return out;
    }
    if (recipe.size() > packed::recipe_most(n) || data.size() > packed::kMostData) return out;
    // Threads to spare help with the small mode, if this is one block: two at once would take twice the memory.
    const Loan help(spare, small && std::max(recipe.size(), data.size()) <= kDefaultBlock ? kHelpers : 0);
    const int threads = 1 + int(help.count);
    // Nothing is opened inside what was opened: a reader would refuse it.
    const std::vector<uint8_t> how = compress(recipe.data(), recipe.size(), kDefaultBlock, threads, nullptr, small, false);
    const std::vector<uint8_t> what = compress(data.data(), data.size(), kDefaultBlock, threads, nullptr, small, false);
    put_varint(out, photos.empty() ? kPackedCode : kPhotoCode);
    put_varint(out, uint32_t(how.size()));
    out.insert(out.end(), how.begin(), how.end());
    if (!photos.empty()) put_varint(out, uint32_t(what.size()));
    out.insert(out.end(), what.begin(), what.end());
    out.insert(out.end(), photos.begin(), photos.end());
    return out;
}

inline std::vector<uint8_t> unpack_packed(Cursor& in, size_t n, bool photo, Spare& spare, Progress* progress) {
    auto damaged = [] { throw std::runtime_error("corrupt block"); };
    auto unfold = [&](const uint8_t* p, size_t len, size_t most) {
        std::vector<uint8_t> out;
        FromMemory from{p, len};
        unpack_stream([&](uint8_t* to, size_t k) { return from(to, k); },
                      [&](const uint8_t* b, size_t k) {
                          if (k > most - out.size()) damaged();
                          out.insert(out.end(), b, b + k);
                      }, 1, nullptr, true);
        return out;
    };
    const size_t first = in.varint();
    if (first > size_t(in.end - in.p)) damaged();
    const std::vector<uint8_t> recipe = unfold(in.p, first, packed::recipe_most(n));
    in.p += first;
    const size_t second = photo ? in.varint() : size_t(in.end - in.p);
    if (second > size_t(in.end - in.p)) damaged();
    const std::vector<uint8_t> data = unfold(in.p, second, packed::kMostData);
    in.p += second;
    std::vector<uint8_t> out = packed::close_file(recipe.data(), recipe.size(), data, n, in.p, size_t(in.end - in.p),
                                                  beside(spare), progress);
    if (out.size() != n) damaged();
    return out;
}

// The size a pith file will unpack to, from its block headers alone. 0 if
// they do not add up. skip(n) passes over n bytes.
template <class Read, class Skip>
uint64_t unpacked_size(Read read, Skip skip) {
    uint8_t head[5];
    uint64_t total = 0;
    try {
        if (read(head, 5) != 5 || memcmp(head, "PITH", 4) != 0 || !known_version(head[4])) return 0;
        for (BlockHead h = BlockHead::from(read); h.type != 0; h = BlockHead::from(read)) {
            skip(h.len);
            total += h.raw;
        }
    } catch (const std::exception&) {
        return 0;
    }
    return total;
}

}  // namespace pith
