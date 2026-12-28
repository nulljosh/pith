// The libFuzzer target, run with `make fuzz`. Each input is unpacked as a pith
// file, which may be refused but must not crash, is repaired as a damaged one,
// and is packed and unpacked again, which must give it back.
#include <cstdlib>

#include "../src/codec.hpp"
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

    // The length picks the mode, so the seed files stay whole pith files.
    const bool small = size & 1;
    const size_t block = size & 2 ? size / 3 + 1 : pith::kDefaultBlock;
    const std::vector<uint8_t> packed = pith::compress(data, size, block, 2, nullptr, small);
    if (pith::decompress(packed.data(), packed.size(), 2) != std::vector<uint8_t>(data, data + size)) std::abort();
    return 0;
}
