// The pith container and block codec.
//
// File:  "PITH" version, then blocks, then an end mark and a CRC-32 of the input.
// Block: type (1 packed, 2 stored), raw length, and for packed blocks the
//        payload length and payload.
// Payload: BWT primary index, then the arithmetic coded bytes of the sorted
//        block, written middle-out.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "bwt.hpp"
#include "coder.hpp"
#include "model.hpp"

namespace pith {

const uint8_t kVersion = 3;
const size_t kMaxBlock = size_t(64) << 20;
const size_t kDefaultBlock = size_t(4) << 20;

inline uint32_t crc32(const uint8_t* p, size_t n) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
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

inline std::vector<uint8_t> pack_block(const uint8_t* s, size_t n) {
    uint32_t primary;
    std::vector<uint8_t> sorted = bwt_forward(s, n, primary);
    std::vector<uint8_t> out;
    put_varint(out, primary);
    Encoder enc(out);
    Model model(n);
    model.block(enc, sorted.data(), n);
    enc.finish();
    return out;
}

inline std::vector<uint8_t> unpack_block(const uint8_t* p, size_t len, size_t n) {
    Cursor in{p, p + len};
    uint32_t primary = in.varint();
    std::vector<uint8_t> sorted(n);
    Decoder dec(in.p, in.end);
    Model model(n);
    model.block(dec, sorted.data(), n);
    return bwt_inverse(sorted, primary);
}

inline std::vector<uint8_t> compress(const uint8_t* s, size_t n,
                                     size_t block = kDefaultBlock) {
    if (block == 0 || block > kMaxBlock) throw std::runtime_error("bad block size");
    std::vector<uint8_t> out = {'P', 'I', 'T', 'H', kVersion};
    for (size_t off = 0; off < n; off += block) {
        size_t len = std::min(block, n - off);
        std::vector<uint8_t> packed = pack_block(s + off, len);
        if (packed.size() + 4 < len) {
            out.push_back(1);
            put_u32(out, uint32_t(len));
            put_u32(out, uint32_t(packed.size()));
            out.insert(out.end(), packed.begin(), packed.end());
        } else {
            out.push_back(2);
            put_u32(out, uint32_t(len));
            out.insert(out.end(), s + off, s + off + len);
        }
    }
    out.push_back(0);
    put_u32(out, crc32(s, n));
    return out;
}

inline std::vector<uint8_t> decompress(const uint8_t* p, size_t n) {
    Cursor in{p, p + n};
    if (n < 5 || memcmp(p, "PITH", 4) != 0) throw std::runtime_error("not a pith file");
    in.p += 4;
    if (in.byte() != kVersion) throw std::runtime_error("unknown pith version");
    std::vector<uint8_t> out;
    for (;;) {
        uint8_t type = in.byte();
        if (type == 0) break;
        size_t raw = in.u32();
        if (raw == 0 || raw > kMaxBlock) throw std::runtime_error("corrupt block");
        if (type == 2) {
            if (size_t(in.end - in.p) < raw) throw std::runtime_error("truncated input");
            out.insert(out.end(), in.p, in.p + raw);
            in.p += raw;
        } else if (type == 1) {
            size_t len = in.u32();
            if (size_t(in.end - in.p) < len) throw std::runtime_error("truncated input");
            std::vector<uint8_t> blk = unpack_block(in.p, len, raw);
            out.insert(out.end(), blk.begin(), blk.end());
            in.p += len;
        } else {
            throw std::runtime_error("corrupt block");
        }
    }
    if (in.u32() != crc32(out.data(), out.size())) throw std::runtime_error("checksum mismatch");
    return out;
}

}  // namespace pith
