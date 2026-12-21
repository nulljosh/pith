// Self-checks: suffix array against brute force, round trips, damaged input.
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
#include <string>

#include "../src/codec.hpp"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) failures++;
}

static bool round_trip(const std::vector<uint8_t>& in, size_t block) {
    std::vector<uint8_t> packed = pith::compress(in.data(), in.size(), block);
    return pith::decompress(packed.data(), packed.size()) == in;
}

int main() {
    std::mt19937 rng(1234);

    bool sa_ok = true;
    for (int iter = 0; iter < 2000 && sa_ok; iter++) {
        int n = 1 + rng() % 40, sigma = 1 + rng() % 4;
        std::vector<int> s(n);
        for (int& c : s) c = rng() % sigma;
        std::vector<int> want(n);
        std::iota(want.begin(), want.end(), 0);
        std::sort(want.begin(), want.end(), [&](int a, int b) {
            return std::lexicographical_compare(s.begin() + a, s.end(), s.begin() + b, s.end());
        });
        sa_ok = pith::sa_is(s, sigma - 1) == want;
    }
    check(sa_ok, "suffix array matches brute force");

    bool coder_ok = true;
    for (int iter = 0; iter < 200 && coder_ok; iter++) {
        size_t count = rng() % 5000;
        std::vector<int> bits(count);
        std::vector<uint32_t> ps(count);
        for (size_t i = 0; i < count; i++) {
            ps[i] = iter % 3 == 0 ? 32 + rng() % 65472 : iter % 3 == 1 ? 65503 : 32;
            bits[i] = (rng() % 65536) < ps[i];
        }
        std::vector<uint8_t> buf;
        pith::Encoder enc(buf);
        for (size_t i = 0; i < count; i++) enc.code(bits[i], ps[i]);
        enc.finish();
        pith::Decoder dec(buf.data(), buf.data() + buf.size());
        for (size_t i = 0; i < count && coder_ok; i++) coder_ok = dec.code(0, ps[i]) == bits[i];
    }
    check(coder_ok, "arithmetic coder gives back every bit");

    std::vector<std::pair<std::string, std::vector<uint8_t>>> cases;
    cases.push_back({"empty", {}});
    cases.push_back({"one byte", {42}});
    cases.push_back({"two bytes", {7, 7}});
    cases.push_back({"all the same", std::vector<uint8_t>(5000, 'a')});
    std::vector<uint8_t> noise(20000), text, runs, every(256);
    for (auto& c : noise) c = uint8_t(rng());
    cases.push_back({"random noise", noise});
    for (int i = 0; i < 3000; i++)
        for (char c : std::string("the quick brown fox jumps over the lazy dog "))
            if (rng() % 50) text.push_back(uint8_t(c));
    cases.push_back({"repeated text", text});
    for (int i = 0; i < 400; i++) runs.insert(runs.end(), 1 + rng() % 200, uint8_t(rng() % 5));
    cases.push_back({"long runs", runs});
    std::iota(every.begin(), every.end(), 0);
    cases.push_back({"every byte once", every});

    for (auto& c : cases) {
        bool ok = true;
        for (size_t block : {size_t(64) << 20, size_t(1000), c.second.size() > 600 ? size_t(4000) : size_t(7)})
            ok = ok && round_trip(c.second, block);
        check(ok, "round trip: " + c.first);
    }

    std::vector<uint8_t> one = pith::compress(text.data(), text.size(), 9000, 1);
    bool same = one.size() > 0;
    for (int threads : {2, 3, 8}) {
        same = same && pith::compress(text.data(), text.size(), 9000, threads) == one;
        same = same && pith::decompress(one.data(), one.size(), threads) == text;
    }
    check(same, "any number of threads gives the same bytes");

    std::vector<uint8_t> flat(size_t(4) << 20, 'x'), tiny = pith::compress(flat.data(), flat.size());
    check(tiny.size() < 600 && pith::decompress(tiny.data(), tiny.size()) == flat, "four megabytes of one letter");

    std::vector<uint8_t> packed = pith::compress(text.data(), text.size());
    check(packed.size() * 4 < text.size(), "repeated text shrinks at least four times");

    auto refused = [](const std::vector<uint8_t>& f) {
        try {
            pith::decompress(f.data(), f.size());
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    std::vector<uint8_t> longer = packed;
    longer.push_back(0);
    check(refused(longer), "extra bytes after the end are refused");

    // 500 blocks that each claim to be 64 MiB but hold 6 bytes.
    std::vector<uint8_t> bomb = {'P', 'I', 'T', 'H', pith::kVersion};
    for (int i = 0; i < 500; i++) {
        bomb.push_back(1);
        pith::put_u32(bomb, uint32_t(pith::kMaxBlock));
        pith::put_u32(bomb, 6);
        bomb.insert(bomb.end(), 6, 0);
    }
    bomb.push_back(0);
    pith::put_u32(bomb, 0);
    check(refused(bomb), "a tiny file claiming gigabytes is refused");

    // One padding byte inside a block, with its length changed to match.
    std::vector<uint8_t> padded = packed;
    padded.insert(padded.end() - 5, 0);
    uint32_t len = uint32_t(packed.size() - 5 - 9 - 5 + 1);
    for (int i = 0; i < 4; i++) padded[10 + i] = uint8_t(len >> (8 * i));
    check(refused(padded), "padding inside a block is refused");

    // A damaged file must be refused or caught by the checksum, never crash.
    int silent = 0;
    for (int iter = 0; iter < 400; iter++) {
        std::vector<uint8_t> bad = packed;
        if (iter % 3 == 0) bad.resize(rng() % bad.size());
        else bad[rng() % bad.size()] ^= uint8_t(1 << (rng() % 8));
        try {
            if (pith::decompress(bad.data(), bad.size()) != text) silent++;
        } catch (const std::exception&) {
        }
    }
    check(silent == 0, "damaged files are always refused");

    printf("%s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
