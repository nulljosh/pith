// Pith for a web page: web/build.sh makes site/pith.wasm from this.
//
// The page asks for room, copies a file in, calls pack or unpack, and reads the
// result. There are no exceptions here. Anything the codec would throw, for a
// damaged file or too little memory, stops the module, and the page starts a
// new one.
#include "../src/codec.hpp"

static std::vector<uint8_t> in, out;

extern "C" {
void* __cxa_allocate_exception(size_t) { __builtin_trap(); }
void __cxa_throw(void*, void*, void (*)(void*)) { __builtin_trap(); }

__attribute__((export_name("room"))) uint8_t* room(size_t n) {
    in.resize(n);
    return in.data();
}
__attribute__((export_name("pack"))) size_t pack(int small) {
    out = pith::compress(in.data(), in.size(), pith::kDefaultBlock, 1, nullptr, small != 0);
    return out.size();
}
// For a file that stopped the module while being opened up (an odd PNG, ZIP or
// JPEG): it is packed as it is.
__attribute__((export_name("pack_as_is"))) size_t pack_as_is(int small) {
    out = pith::compress(in.data(), in.size(), pith::kDefaultBlock, 1, nullptr, small != 0, false);
    return out.size();
}
__attribute__((export_name("unpack"))) size_t unpack() {
    out = pith::decompress(in.data(), in.size(), 1);
    return out.size();
}
__attribute__((export_name("result"))) uint8_t* result() { return out.data(); }
}
