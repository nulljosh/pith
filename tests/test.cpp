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

static bool round_trip(const std::vector<uint8_t>& in, size_t block, pith::Order order) {
    std::vector<uint8_t> packed = pith::compress(in.data(), in.size(), block, order);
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

    bool list_ok = true;
    for (int iter = 0; iter < 2000 && list_ok; iter++) {
        uint32_t universe = 1 + rng() % 500;
        std::vector<uint32_t> v;
        for (uint32_t i = 0; i < universe; i++)
            if (rng() % 3 == 0) v.push_back(i);
        std::vector<uint8_t> buf;
        pith::BitWriter w(buf);
        pith::interp_encode(w, v.data(), v.size(), 0, int64_t(universe) - 1);
        w.flush();
        std::vector<uint32_t> got(v.size());
        pith::BitReader rd(buf.data(), buf.data() + buf.size());
        pith::interp_decode(rd, got.data(), got.size(), 0, int64_t(universe) - 1);
        list_ok = got == v;
    }
    check(list_ok, "position lists survive middle-out coding");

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
        for (size_t block : {size_t(64) << 20, size_t(1000), size_t(7)})
            for (pith::Order o : {pith::kFrequentFirst, pith::kRareFirst})
                ok = ok && round_trip(c.second, block, o);
        check(ok, "round trip: " + c.first);
    }

    std::vector<uint8_t> packed = pith::compress(text.data(), text.size());
    check(packed.size() * 4 < text.size(), "repeated text shrinks at least four times");

    // A damaged file must be refused or caught by the checksum, never crash.
    int silent = 0;
    for (int iter = 0; iter < 3000; iter++) {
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
