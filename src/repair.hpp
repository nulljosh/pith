// What can still be had from a damaged file: every block that can be proven
// right. Each block carries a checksum of all the input up to its end, so a
// block is proven by the checksum in the block before it and its own. That
// holds even if the block before it is broken, as long as its checksum is not.
#pragma once
#include <algorithm>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <vector>

#include "codec.hpp"

namespace pith {

struct Repaired {
    size_t whole = 0;  // blocks given back
    size_t lost = 0;   // places where something is broken, missing or cannot be proven
};

// Every byte handed to write has been proven, except that a broken block is
// written as zeros when its size is known, so what follows stays in its place.
//   size_t read_at(uint64_t at, uint8_t* to, size_t n)   fills all n unless the file ends
//   void write(const uint8_t* from, size_t n)            one block at a time
template <class ReadAt, class Write>
Repaired repair_stream(ReadAt read_at, uint64_t size, Write write, int threads = 0) {
    Repaired sum;
    Spare spare(thread_count(threads) - 1);
    std::vector<uint32_t> before = {0};  // what the checksum may be up to here

    // The last block, if it is not proven yet. When only its own checksum is
    // broken, the next block fits on to `through`, and that proves both.
    std::vector<uint8_t> held;
    bool readable = false;
    uint32_t through = 0;
    auto settle = [&](bool proven, bool fill) {
        if (held.empty()) return;
        if (!proven) std::fill(held.begin(), held.end(), uint8_t(0));
        if (proven || fill) write(held.data(), held.size());
        (proven ? sum.whole : sum.lost)++;
        held.clear();
        readable = false;
    };

    // Reads the head at `at`. False if it cannot be one.
    auto look = [&](uint64_t at, BlockHead& h, uint64_t& body) {
        body = at;
        try {
            h = BlockHead::from([&](uint8_t* to, size_t n) {
                const size_t got = read_at(body, to, n);
                body += got;
                return got;
            });
        } catch (const std::runtime_error&) {
            return false;
        }
        return h.type == 0 || h.len <= size - body;
    };
    // Is there a block at `at`, with `more` after it or else the end of the file?
    auto leads = [&](uint64_t at, size_t more) {
        BlockHead h;
        for (uint64_t body = 0; look(at, h, body); at = body + h.len, more--) {
            if (h.type == 0) return body == size;
            if (more == 0) return true;
        }
        return false;
    };
    auto open = [&](const BlockHead& h, uint64_t body, std::vector<uint8_t>& out) {
        std::vector<uint8_t> in(h.len);
        if (read_at(body, in.data(), in.size()) != in.size()) return false;
        try {
            if (h.type == 1) out = unpack_block(in.data(), in.size(), h.raw, spare, nullptr, true, true, true, true, true, true);
            else out.swap(in);
        } catch (const std::exception&) {
            return false;
        }
        return true;
    };
    enum Fit { kNone, kFits, kFitsHeld };
    auto fit = [&](const std::vector<uint8_t>& out, uint32_t check) {
        for (uint32_t c : before)
            if (crc32(out.data(), out.size(), c) == check) return kFits;
        return readable && crc32(out.data(), out.size(), through) == check ? kFitsHeld : kNone;
    };
    // The next block after a broken head. A packed file may hold another one,
    // whose blocks look just like ours, so a block has to fit a checksum we
    // know or lead all the way to the end of this file.
    auto find = [&](uint64_t from) {
        std::vector<uint8_t> b(1 << 16), out;
        for (uint64_t p = from; p < size; p += b.size()) {
            const size_t got = read_at(p, b.data(), b.size());
            for (size_t i = 0; i < got; i++) {
                if ((b[i] != 1 && b[i] != 2) || (i + 4 < got && b[i + 4] > 4)) continue;
                const uint64_t at = p + i;
                if (!leads(at, 1)) continue;
                if (leads(at, size_t(-1))) return at;
                BlockHead h;
                uint64_t body = 0;
                if (look(at, h, body) && open(h, body, out) && fit(out, h.check) != kNone) return at;
            }
        }
        return size;
    };

    for (uint64_t at = 5;;) {
        BlockHead h;
        uint64_t body = 0;
        std::vector<uint32_t> known;
        // A broken head may still have its checksum, in one of two places. 0 is
        // where every file starts, one inside this one too, so it proves nothing.
        auto note = [&](uint64_t head) {
            for (uint64_t skip : {5, 9}) {
                uint8_t c[4];
                if (read_at(head + skip, c, 4) != 4) continue;
                const uint32_t v = uint32_t(c[0]) | uint32_t(c[1]) << 8 | uint32_t(c[2]) << 16 | uint32_t(c[3]) << 24;
                if (v != 0) known.push_back(v);
            }
        };
        const bool head = look(at, h, body);
        if (head && h.type == 0) {
            const bool fits = std::find(before.begin(), before.end(), h.check) != before.end();
            const bool fits_held = readable && h.check == through;
            if (fits || fits_held || body == size) {
                if (held.empty() && !fits) sum.lost++;  // blocks missing at the end
                settle(fits_held, true);
                return sum;
            }
        } else if (head) {
            std::vector<uint8_t> out;
            const bool opened = open(h, body, out);
            const Fit how = opened ? fit(out, h.check) : kNone;
            const uint64_t next = body + h.len;
            if (how != kNone || leads(next, 0)) {
                settle(how == kFitsHeld, true);
                if (how != kNone) {
                    write(out.data(), out.size());
                    sum.whole++;
                } else {
                    readable = opened && !before.empty();
                    if (readable) through = crc32(out.data(), out.size(), before.back());
                    if (!opened) out.assign(h.raw, 0);
                    held = std::move(out);
                }
                before = {h.check};
                at = next;
                continue;
            }
            note(next);  // the damage may run on into the next head
        }
        // Nothing here says where the next block is.
        settle(false, true);
        sum.lost++;
        note(at);
        if (before.size() == 1 && before[0] != 0) known.push_back(before[0]);
        before = std::move(known);
        at = find(at + 1);
        if (at >= size) return sum;
    }
}

}  // namespace pith
