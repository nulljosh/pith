// Use pith as a library: the codec is header only.
//   c++ -O2 -std=c++17 -pthread -o roundtrip examples/roundtrip.cpp && ./roundtrip
#include <cstdio>
#include <string>

#include "../src/codec.hpp"

int main() {
    std::string text;
    for (int i = 0; i < 2000; i++) text += "from the middle to the end, then back to the start. ";

    std::vector<uint8_t> packed =
        pith::compress(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    std::vector<uint8_t> back = pith::decompress(packed.data(), packed.size());

    printf("%zu bytes in, %zu bytes packed, %zu bytes back\n", text.size(), packed.size(),
           back.size());
    return std::string(back.begin(), back.end()) == text ? 0 : 1;
}
