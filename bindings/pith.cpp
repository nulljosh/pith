#include "pith.h"

#include <cstdio>
#include <cstdlib>
#include <new>

#include "../src/codec.hpp"

// Nothing may be thrown into C, so every error becomes words.
template <class Make>
static const char* hand_over(uint8_t** out, size_t* out_size, Make make) {
    static thread_local char why[160];
    *out = nullptr;
    *out_size = 0;
    try {
        const std::vector<uint8_t> made = make();
        uint8_t* p = static_cast<uint8_t*>(malloc(std::max<size_t>(1, made.size())));
        if (!p) throw std::bad_alloc();
        if (!made.empty()) memcpy(p, made.data(), made.size());
        *out = p;
        *out_size = made.size();
        return nullptr;
    } catch (const std::bad_alloc&) {
        return "not enough memory";
    } catch (const std::exception& e) {
        snprintf(why, sizeof why, "%s", e.what());
        return why;
    } catch (...) {
        return "something went wrong";
    }
}

const char* pith_pack(const void* data, size_t size, int smallest, uint8_t** out, size_t* out_size) {
    return hand_over(out, out_size, [&] {
        return pith::compress(static_cast<const uint8_t*>(data), size, pith::kDefaultBlock, 0, nullptr, smallest != 0);
    });
}

const char* pith_unpack(const void* data, size_t size, uint8_t** out, size_t* out_size) {
    return hand_over(out, out_size, [&] { return pith::decompress(static_cast<const uint8_t*>(data), size); });
}

void pith_free_bytes(uint8_t* out) { free(out); }
