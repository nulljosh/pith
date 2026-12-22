// The pith container and block codec.
//
// File:  "PITH" version, then blocks, then an end mark and a CRC-32 of the input.
// Block: type (1 packed, 2 stored), raw length, and for packed blocks the
//        payload length and payload.
// Payload: what was done before the sort (0 for nothing), BWT primary index, the size of the first walk, then the two walks
//        over the sorted block, arithmetic coded: middle to end, and middle
//        back to start. Neither needs the other, so both can run at once.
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
#include "direct.hpp"
#include "model.hpp"
#include "records.hpp"

namespace pith {

const uint8_t kVersion = 10;
const size_t kMaxBlock = size_t(64) << 20;
const size_t kDefaultBlock = size_t(4) << 20;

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
    return threads > 0 ? size_t(threads) : std::max(1u, std::thread::hardware_concurrency());
}

// How many blocks to work on at once. Big blocks need a lot of memory each, so
// at most 64 MiB of input is in hand at a time.
inline size_t worker_count(int threads, size_t block, size_t jobs) {
    return std::max<size_t>(1, std::min({thread_count(threads), jobs, kMaxBlock / block}));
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

// The surest guess costs 1/1376 of a bit, so a packed byte cannot stand for
// more than about 11,000 bytes. A block that says so is damaged.
const size_t kMostBytes = 12000;

inline std::vector<uint8_t> pack_block(const uint8_t* s, size_t n, Spare& spare,
                                       Progress* progress = nullptr) {
    Shape shape = find_shape(s, n, [&](const uint8_t* part, size_t size, Shape as) {
        return pack_shaped(part, size, as, spare, nullptr).size();
    });
    std::vector<uint8_t> out = pack_shaped(s, n, shape, spare, progress);
    // A long line over and over can shrink past what a reader will believe.
    if (n / kMostBytes > out.size()) out = pack_shaped(s, n, Shape(), spare, nullptr);
    return out;
}

inline std::vector<uint8_t> unpack_block(const uint8_t* p, size_t len, size_t n, Spare& spare,
                                         Progress* progress = nullptr) {
    Cursor in{p, p + len};
    Shape shape;
    if (!Shape::parse(in.varint(), shape)) throw std::runtime_error("corrupt block");
    const size_t raw = n;
    if (shape.kind == Shape::kLines) n = in.varint();
    if (n == 0 || n > raw) throw std::runtime_error("corrupt block");
    const uint32_t primary = shape.sorts() ? in.varint() : 0;
    const size_t first = in.varint();
    if (first > size_t(in.end - in.p)) throw std::runtime_error("corrupt block");
    const uint8_t* cut = in.p + first;
    std::vector<uint8_t> out(n);
    if (shape.sorts()) {
        unpack_walks<Model>(out.data(), n, in.p, cut, in.end, spare, progress);
        out = bwt_inverse(out, primary);
    } else {
        unpack_walks<DirectModel>(out.data(), n, in.p, cut, in.end, spare, progress);
    }
    out = restore(std::move(out), shape, raw);
    if (progress) progress->add(raw + 3 * (raw - n));
    return out;
}

// The output is the same whatever the number of threads.
inline std::vector<uint8_t> compress(const uint8_t* s, size_t n, size_t block = kDefaultBlock,
                                     int threads = 0, Progress* progress = nullptr) {
    if (block == 0 || block > kMaxBlock) throw std::runtime_error("bad block size");
    size_t count = n / block + (n % block != 0);
    std::vector<std::vector<uint8_t>> packed(count);
    size_t workers = worker_count(threads, block, count);
    Spare spare(thread_count(threads) - workers);
    run_jobs(count, workers, spare, [&](size_t i) {
        packed[i] = pack_block(s + i * block, std::min(block, n - i * block), spare, progress);
    });
    std::vector<uint8_t> out = {'P', 'I', 'T', 'H', kVersion};
    for (size_t i = 0; i < count; i++) {
        const uint8_t* raw = s + i * block;
        size_t len = std::min(block, n - i * block);
        if (packed[i].size() + 4 < len) {
            out.push_back(1);
            put_u32(out, uint32_t(len));
            put_u32(out, uint32_t(packed[i].size()));
            out.insert(out.end(), packed[i].begin(), packed[i].end());
        } else {
            out.push_back(2);
            put_u32(out, uint32_t(len));
            out.insert(out.end(), raw, raw + len);
        }
        std::vector<uint8_t>().swap(packed[i]);
    }
    out.push_back(0);
    put_u32(out, crc32(s, n));
    return out;
}

inline std::vector<uint8_t> decompress(const uint8_t* p, size_t n, int threads = 0,
                                       Progress* progress = nullptr) {
    if (n < 5 || memcmp(p, "PITH", 4) != 0) throw std::runtime_error("not a pith file");
    Cursor in{p + 4, p + n};
    if (in.byte() != kVersion) throw std::runtime_error("packed by a different version of pith");

    // Read every block header first, so a damaged one is refused before any
    // work is done.
    struct Block {
        const uint8_t* p;
        size_t len, raw;
        bool packed;
    };
    std::vector<Block> blocks;
    size_t largest = 1;
    while (uint8_t type = in.byte()) {
        if (type > 2) throw std::runtime_error("corrupt block");
        size_t raw = in.u32(), len = type == 1 ? in.u32() : raw;
        if (raw == 0 || raw > kMaxBlock) throw std::runtime_error("corrupt block");
        if (raw / kMostBytes > len) throw std::runtime_error("corrupt block");
        if (size_t(in.end - in.p) < len) throw std::runtime_error("truncated input");
        blocks.push_back({in.p, len, raw, type == 1});
        in.p += len;
        largest = std::max(largest, raw);
    }
    uint32_t want = in.u32();
    if (in.p != in.end) throw std::runtime_error("extra bytes after the end");

    std::vector<uint8_t> out;
    size_t workers = worker_count(threads, largest, std::max<size_t>(1, blocks.size()));
    for (size_t from = 0; from < blocks.size(); from += workers) {
        size_t count = std::min(workers, blocks.size() - from);
        std::vector<std::vector<uint8_t>> part(count);
        Spare spare(thread_count(threads) - count);
        run_jobs(count, workers, spare, [&](size_t i) {
            const Block& b = blocks[from + i];
            if (b.packed) part[i] = unpack_block(b.p, b.len, b.raw, spare, progress);
            else {
                part[i].assign(b.p, b.p + b.raw);
                if (progress) progress->add(4 * b.raw);
            }
        });
        for (std::vector<uint8_t>& b : part) out.insert(out.end(), b.begin(), b.end());
    }
    if (want != crc32(out.data(), out.size())) throw std::runtime_error("checksum mismatch");
    return out;
}

// The size a pith file will unpack to, from its block headers alone. 0 if
// they do not add up.
inline uint64_t unpacked_size(const uint8_t* p, size_t n) {
    if (n < 5 || memcmp(p, "PITH", 4) != 0) return 0;
    Cursor in{p + 5, p + n};
    uint64_t total = 0;
    try {
        while (uint8_t type = in.byte()) {
            size_t raw = in.u32(), len = type == 1 ? in.u32() : raw;
            if (size_t(in.end - in.p) < len) return 0;
            in.p += len;
            total += raw;
        }
    } catch (const std::exception&) {
        return 0;
    }
    return total;
}

}  // namespace pith
