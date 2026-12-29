// The libFuzzer target, run with `make fuzz`. Each input is unpacked as a pith
// file, which may be refused but must not crash, is repaired as a damaged one,
// is listed as a folder, is opened and put back damaged if it is a file packed
// already, and is packed and unpacked again, which must give it back.
#include <cstdlib>

#include "../src/codec.hpp"
#include "../src/look.hpp"
#include "../src/repair.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    pith::FromMemory in{data, size};
    pith::unpacked_size([&](uint8_t* to, size_t n) { return in(to, n); },
                        [&](size_t n) {
                            n = std::min(n, in.left);
                            in.p += n;
                            in.left -= n;
                        });
    try {
        pith::decompress(data, size, 2);
    } catch (const std::runtime_error&) {
        // Damaged input, refused. Anything else thrown is a finding.
    }
    // `pith r` reads damaged files too, by its own path. It must not throw.
    pith::repair_stream(
        [&](uint64_t at, uint8_t* to, size_t n) {
            const size_t skip = size_t(std::min<uint64_t>(at, size));
            pith::FromMemory rest{data + skip, size - skip};
            return rest(to, n);
        },
        size, [](const uint8_t*, size_t) {}, 2);

    // The names in a packed folder, as `ls` and `cat` read them once a block is
    // open. Nothing is written to disk.
    try {
        pith::FromMemory rest{data, size};
        auto pass = [&](uint64_t n) {
            if (n > rest.left) tar::damaged();
            rest.p += n;
            rest.left -= size_t(n);
        };
        auto take = [&](size_t n) {
            if (n > rest.left) tar::damaged();
            const std::string s(reinterpret_cast<const char*>(rest.p), n);
            pass(n);
            return s;
        };
        Member m;
        while (next_member(take, pass, m)) {
            pass(m.size);
            pass(tar::padding(m.size));
        }
    } catch (const std::runtime_error&) {
    }
    // The records that hold long names, without a header that has to add up first.
    try {
        tar::Long().read(std::string(data, data + size));
    } catch (const std::runtime_error&) {
    }

    // How an opened PNG, ZIP, gzip or JPEG was written has a checksum of its own,
    // which turns nearly all damage away before it is read. So the input is opened
    // here, and put back with one bit wrong in each part in turn.
    std::vector<uint8_t> part[3];  // the recipe, the plain data and the JPEGs' codes
    if (pith::packed::open_file(data, size, part[0], part[1], part[2])) {
        const uint32_t pick = pith::crc32(data, size);
        for (std::vector<uint8_t>& p : part) {
            if (p.empty()) continue;
            uint8_t& hurt = p[(pick >> 3) % p.size()];
            const uint8_t was = hurt;
            hurt ^= uint8_t(1 << (pick & 7));
            try {
                if (pith::packed::close_file(part[0].data(), part[0].size(), part[1], size, part[2].data(), part[2].size()).size() > size) std::abort();
            } catch (const std::runtime_error&) {
            }
            hurt = was;
        }
    }

    // The length picks the mode, so the seed files stay whole pith files.
    const bool small = size & 1;
    const size_t block = size & 2 ? size / 3 + 1 : pith::kDefaultBlock;
    const std::vector<uint8_t> packed = pith::compress(data, size, block, 2, nullptr, small);
    if (pith::decompress(packed.data(), packed.size(), 2) != std::vector<uint8_t>(data, data + size)) std::abort();
    return 0;
}
