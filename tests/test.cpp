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
        sa_ok = pith::sa_is(s.data(), n, sigma - 1) == want;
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

    bool shapes_ok = true;
    for (size_t n : {0, 1, 5, 12, 13, 14, 1000, 20000})
        for (size_t w : {1, 2, 3, 13, 216, 1024})
            for (bool steps : {false, true}) {
                pith::Shape s, back;
                s.kind = steps ? pith::Shape::kSteps : pith::Shape::kColumns;
                s.width = w;
                std::vector<uint8_t> in(noise.begin(), noise.begin() + ptrdiff_t(n));
                shapes_ok = shapes_ok && pith::Shape::parse(s.code(), back) && back.kind == s.kind && back.width == w;
                shapes_ok = shapes_ok && pith::restore(pith::arrange(in.data(), n, s), s, n) == in;
            }
    check(shapes_ok, "records of every width go back as they were");

    // Bytes full of call instructions, near and far, some cut short by the end.
    bool calls_ok = true;
    for (int iter = 0; iter < 300; iter++) {
        std::vector<uint8_t> code(rng() % 3000);
        for (auto& c : code) c = uint8_t(rng() % 3 ? rng() : rng() % 2 ? 0xE8 : rng() % 2 ? 0xFF : 0);
        for (size_t i = 3; i < code.size(); i += 4)
            if (rng() % 2) code[i] = uint8_t(0x94 + rng() % 4);
        for (auto kind : {pith::Shape::kX86, pith::Shape::kArm}) {
            pith::Shape s;
            s.kind = kind;
            calls_ok = calls_ok && pith::restore(pith::arrange(code.data(), code.size(), s), s, code.size()) == code;
        }
    }
    check(calls_ok, "program calls go back as they were");

    // Lists with empty lines, repeated lines, long lines and no last newline.
    pith::Shape lines;
    lines.kind = pith::Shape::kLines;
    bool lines_ok = true, lines_safe = true;
    for (int iter = 0; iter < 2000; iter++) {
        std::vector<uint8_t> list;
        std::vector<uint8_t> line;
        for (size_t want = rng() % 1500; list.size() < want;) {
            line.resize(rng() % 4 ? line.size() - line.size() % 7 : rng() % 700);
            for (size_t k = rng() % 6; k > 0; k--) line.push_back(uint8_t(rng() % 3 ? 'a' + rng() % 3 : rng()));
            list.insert(list.end(), line.begin(), line.end());
            list.push_back('\n');
        }
        if (list.size() > 1 && rng() % 2) list.resize(1 + rng() % list.size());
        std::vector<uint8_t> out = pith::arrange(list.data(), list.size(), lines);
        lines_ok = lines_ok && pith::restore(out, lines, list.size()) == list;
        // Damaged, it must either give the right length or refuse.
        if (out.empty()) continue;
        out[rng() % out.size()] = uint8_t(rng());
        try {
            lines_safe = lines_safe && pith::restore(out, lines, list.size()).size() == list.size();
        } catch (const std::runtime_error&) {
        }
    }
    check(lines_ok, "sorted lines go back as they were");
    check(lines_safe, "damaged lines are refused");

    std::vector<uint8_t> sorted_list;
    for (int i = 0; i < 30000; i++)
        for (char c : std::to_string(1000000 + i * 7) + "\n") sorted_list.push_back(uint8_t(c));
    check(pith::compress(sorted_list.data(), sorted_list.size()).size() < 1000 && round_trip(sorted_list, 50021), "a sorted list packs to almost nothing");

    // One long line over and over, more than a reader would believe if it all shrank.
    std::vector<uint8_t> echo;
    for (int i = 0; i < 40000; i++) {
        for (int k = 0; k < 200; k++) echo.push_back(uint8_t('a' + k % 26));
        echo.push_back('\n');
    }
    check(round_trip(echo, size_t(64) << 20), "one line 40,000 times over");

    // A counter, a flag and some padding, like a row of a spreadsheet file.
    std::vector<uint8_t> rows;
    for (int i = 0; i < 6000; i++)
        for (int b : {i & 255, i >> 8, 0, 9, int(rng() % 3), 66, 0, 126, 3, 3, 1}) rows.push_back(uint8_t(b));
    check(pith::find_widths(rows.data(), rows.size()).shortest == 11, "finds the width of a record");
    check(pith::find_widths(noise.data(), noise.size()).best == 0, "finds none in noise");
    pith::Spare none(0);
    size_t flat_size = pith::pack_shaped(rows.data(), rows.size(), pith::Shape(), none, nullptr).size();
    std::vector<uint8_t> rows_packed = pith::compress(rows.data(), rows.size());
    check(rows_packed.size() * 2 < flat_size && round_trip(rows, 10007), "records pack to less than half");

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
    const size_t kPayload = 5 + 1 + 4 + 4 + 4;  // where the first block's payload starts
    std::vector<uint8_t> longer = packed;
    longer.push_back(0);
    check(refused(longer), "extra bytes after the end are refused");

    // 500 blocks that each claim to be 64 MiB but hold 6 bytes.
    std::vector<uint8_t> bomb = {'P', 'I', 'T', 'H', pith::kVersion};
    for (int i = 0; i < 500; i++) {
        bomb.push_back(1);
        pith::put_u32(bomb, uint32_t(pith::kMaxBlock));
        pith::put_u32(bomb, 6);
        pith::put_u32(bomb, 0);
        bomb.insert(bomb.end(), 6, 0);
    }
    bomb.push_back(0);
    pith::put_u32(bomb, 0);
    check(refused(bomb), "a tiny file claiming gigabytes is refused");

    // One padding byte inside a block, with its length changed to match.
    std::vector<uint8_t> padded = packed;
    padded.insert(padded.end() - 5, 0);
    uint32_t len = uint32_t(packed.size() - 5 - kPayload + 1);
    for (int i = 0; i < 4; i++) padded[10 + i] = uint8_t(len >> (8 * i));
    check(refused(padded), "padding inside a block is refused");

    std::vector<uint8_t> wide = packed;
    wide[kPayload] = 0x7A;  // records 15 wide, in a block that has none
    check(packed[kPayload] == 0 && refused(wide), "the wrong record width is refused");

    // Three stored blocks of noise. Swap two, or drop one, and it shows.
    const size_t each = 1000, whole = 1 + 4 + 4 + each;
    std::vector<uint8_t> three = pith::compress(noise.data(), 3 * each, each), swapped = three, dropped = three, shorter = three;
    std::swap_ranges(swapped.begin() + 5, swapped.begin() + 5 + ptrdiff_t(whole), swapped.begin() + 5 + ptrdiff_t(whole));
    dropped.erase(dropped.begin() + 5, dropped.begin() + 5 + ptrdiff_t(whole));
    shorter.erase(shorter.end() - 5 - ptrdiff_t(whole), shorter.end() - 5);
    check(three.size() == 5 + 3 * whole + 5 && refused(swapped) && refused(dropped) && refused(shorter), "blocks out of order or missing are refused");

    // Whatever comes out before an error is right.
    bool clean = true;
    std::vector<uint8_t> many = pith::compress(text.data(), text.size(), 3000);
    for (int iter = 0; iter < 200; iter++) {
        std::vector<uint8_t> bad = many, got;
        bad[5 + rng() % (bad.size() - 5)] ^= uint8_t(1 << (rng() % 8));
        pith::FromMemory in{bad.data(), bad.size()};
        try {
            pith::unpack_stream([&](uint8_t* to, size_t n) { return in(to, n); },
                                [&](const uint8_t* from, size_t n) { got.insert(got.end(), from, from + n); }, 1 + iter % 3);
        } catch (const std::exception&) {
        }
        clean = clean && got.size() <= text.size() && std::equal(got.begin(), got.end(), text.begin());
    }
    check(clean, "a damaged file never gives out a wrong byte");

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

    // Something like a program: a few dozen instructions with changing operands,
    // and calls to a few functions from everywhere.
    std::vector<uint8_t> program;
    std::vector<std::vector<uint8_t>> ops(40);
    for (auto& op : ops)
        for (size_t k = 1 + rng() % 5; k > 0; k--) op.push_back(uint8_t(rng()));
    size_t op_at = 0;
    while (program.size() < 140000) {
        op_at = (op_at * 5 + rng() % 3) % ops.size();
        program.insert(program.end(), ops[op_at].begin(), ops[op_at].end());
        if (rng() % 2) program.push_back(uint8_t(rng() % 16));
        if (rng() % 8 == 0) {
            const uint32_t to = uint32_t(rng() % 30 * 4096) - uint32_t(program.size() + 5);
            program.push_back(0xE8);
            for (int k = 0; k < 4; k++) program.push_back(uint8_t(to >> (8 * k)));
        }
    }
    std::vector<uint8_t> program_packed = pith::compress(program.data(), program.size());
    pith::Shape chosen;
    check(pith::Shape::parse(program_packed[kPayload], chosen) && !chosen.sorts(), "a program is not sorted");
    bool program_ok = true;
    for (int threads : {1, 2, 8}) {
        program_ok = program_ok && pith::compress(program.data(), program.size(), pith::kDefaultBlock, threads) == program_packed;
        program_ok = program_ok && pith::decompress(program_packed.data(), program_packed.size(), threads) == program;
    }
    check(program_ok, "a program goes back as it was, on any number of threads");
    bool direct_ok = true;
    for (auto kind : {pith::Shape::kDirect, pith::Shape::kX86, pith::Shape::kArm})
        for (size_t n : {1, 2, 3, 5, 6, 11, 100, 5000}) {
            pith::Shape as;
            as.kind = kind;
            std::vector<uint8_t> block = pith::pack_shaped(program.data(), n, as, none, nullptr);
            std::vector<uint8_t> back = pith::unpack_block(block.data(), block.size(), n, none);
            direct_ok = direct_ok && back.size() == n && std::equal(back.begin(), back.end(), program.begin());
        }
    check(direct_ok, "unsorted blocks of every size");
    silent = 0;
    for (int iter = 0; iter < 20; iter++) {
        std::vector<uint8_t> bad = program_packed;
        bad[rng() % bad.size()] ^= uint8_t(1 << (rng() % 8));
        try {
            if (pith::decompress(bad.data(), bad.size()) != program) silent++;
        } catch (const std::exception&) {
        }
    }
    check(silent == 0, "damaged programs are always refused");

    // The small mode. Lines from a made-up log, so words, columns and long
    // repeats all come up, and a word list, since text is what it is for.
    std::vector<uint8_t> prose;
    const char* words[] = {"the ", "orange ", "peel ", "Rind ", "of ", "a ", "half, ", "sorted.\n", "caf\xc3\xa9 ", "in ", "12:30 ", "middle "};
    while (prose.size() < 24000)
        for (const char* w = words[rng() % 12]; *w; w++) prose.push_back(uint8_t(*w));
    auto small = [&](const std::vector<uint8_t>& in, size_t block, int threads) {
        return pith::compress(in.data(), in.size(), block, threads, nullptr, true);
    };
    const std::vector<uint8_t> prose_small = small(prose, prose.size(), 1);
    check(prose_small[4] == pith::kSmallVersion && (prose_small[kPayload] & 7) == pith::Shape::kDeep &&
              prose_small.size() < pith::compress(prose.data(), prose.size()).size(), "the small mode is smaller");
    std::vector<uint8_t> mislabelled = prose_small;
    mislabelled[4] = pith::kVersion;
    bool turned_away = false;
    try { pith::decompress(mislabelled.data(), mislabelled.size()); } catch (const std::runtime_error&) { turned_away = true; }
    check(turned_away, "a small mode block in a version 11 file is refused");
    bool small_ok = true;
    for (int threads : {1, 2, 8}) {
        const std::vector<uint8_t> cut = small(prose, 9000, threads);
        small_ok = small_ok && cut == small(prose, 9000, 1) && pith::decompress(cut.data(), cut.size(), threads) == prose;
    }
    for (const std::vector<uint8_t>& in : {std::vector<uint8_t>(), std::vector<uint8_t>{7}, noise, rows, program}) {
        const std::vector<uint8_t> packed_small = small(in, pith::kDefaultBlock, 0);
        small_ok = small_ok && pith::decompress(packed_small.data(), packed_small.size()) == in &&
                   packed_small.size() <= pith::compress(in.data(), in.size()).size();
    }
    check(small_ok, "the small mode goes back as it was, and is never bigger");
    bool deep_ok = true;
    for (auto kind : {pith::Shape::kPlain, pith::Shape::kX86, pith::Shape::kArm, pith::Shape::kDirect})
        for (size_t n : {1, 2, 3, 5, 6, 7, 100, 5000}) {
            const std::vector<uint8_t> block = pith::pack_deep(program.data(), n, kind, kind == pith::Shape::kDirect ? 7 : 0, nullptr);
            const std::vector<uint8_t> back = pith::unpack_block(block.data(), block.size(), n, none);
            deep_ok = deep_ok && back.size() == n && std::equal(back.begin(), back.end(), program.begin());
        }
    check(deep_ok, "deep blocks of every size");
    silent = 0;
    for (int iter = 0; iter < 60; iter++) {
        std::vector<uint8_t> bad = prose_small;
        if (iter % 3 == 0) bad.resize(rng() % bad.size());
        else bad[rng() % bad.size()] ^= uint8_t(1 << (rng() % 8));
        try {
            if (pith::decompress(bad.data(), bad.size()) != prose) silent++;
        } catch (const std::exception&) {
        }
    }
    check(silent == 0, "damaged small files are always refused");

    // Our float32 has to agree with the hardware's, one operation at a time.
    bool soft_ok = true;
    auto bits = [](float f) { uint32_t u; memcpy(&u, &f, 4); return u; };
    auto number = [](uint32_t u) { float f; memcpy(&f, &u, 4); return f; };
    for (int i = 0; i < 300000 && soft_ok; i++) {
        uint32_t a = uint32_t(rng()), b = i % 2 ? uint32_t(rng()) : (a & 0xFF800000u) ^ uint32_t(rng() % 0x1000000);
        if ((a >> 23 & 255) == 255 || (b >> 23 & 255) == 255) continue;
        const float x = number(a), y = number(b);
        soft_ok = pith::soft::add(a, b) == bits(x + y) && pith::soft::sub(a, b) == bits(x - y) &&
                  pith::soft::mul(a, b) == bits(x * y) && (y == 0 || pith::soft::div(a, b) == bits(x / y)) &&
                  pith::soft::root(a & 0x7FFFFFFFu) == bits(__builtin_sqrtf(number(a & 0x7FFFFFFFu)));
    }
    check(soft_ok, "our float32 agrees with the hardware");

    // A bumpy sheet, as a binary STL and as a binary PLY.
    const int side = 40;
    std::vector<float> at;
    for (int y = 0; y <= side; y++)
        for (int x = 0; x <= side; x++)
            at.insert(at.end(), {float(x) * 0.37f, float(y) * 0.41f, float((x * x + 3 * y) % 17) * 0.05f});
    std::vector<uint32_t> tri;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            const uint32_t a = uint32_t(y * (side + 1) + x), b = a + 1, c = a + side + 1, d = c + 1;
            tri.insert(tri.end(), {a, b, d, a, d, c});
        }
    std::vector<uint8_t> stl(84, 0), ply;
    pith::mesh::set32(stl.data() + 80, uint32_t(tri.size() / 3));
    for (size_t t = 0; t < tri.size(); t += 3) {
        uint32_t words[12];
        for (int k = 0; k < 9; k++) words[3 + k] = bits(at[3 * tri[t + size_t(k / 3)] + size_t(k % 3)]);
        pith::mesh::face_normal(words + 3, words);
        uint8_t rec[50] = {0};
        for (int k = 0; k < 12; k++) pith::mesh::set32(rec + 4 * k, words[k]);
        stl.insert(stl.end(), rec, rec + 50);
    }
    const std::string head = "ply\nformat binary_little_endian 1.0\nend_header\n";
    ply.assign(head.begin(), head.end());
    for (size_t t = 0; t < tri.size(); t += 3) {
        uint8_t rec[13] = {3};
        for (int k = 0; k < 3; k++) pith::mesh::set32(rec + 1 + 4 * k, tri[t + size_t(k)]);
        ply.insert(ply.end(), rec, rec + 13);
    }
    // Two of them one after the other, at an odd offset, and one cut into blocks.
    std::vector<uint8_t> pair = {1, 2, 3};
    pair.insert(pair.end(), stl.begin(), stl.end());
    pair.insert(pair.end(), stl.begin(), stl.end());
    for (const std::vector<uint8_t>* in : {&stl, &ply, &pair}) {
        const std::string name = in == &stl ? "STL" : in == &ply ? "PLY" : "two STLs";
        const std::vector<uint8_t> packed_mesh = pith::compress(in->data(), in->size());
        check(packed_mesh[4] == pith::kMeshVersion && packed_mesh.size() < in->size() / 5, name + " is packed as a mesh");
        bool same = pith::decompress(packed_mesh.data(), packed_mesh.size()) == *in;
        for (size_t blocks : {size_t(30000), size_t(70001)}) same = same && round_trip(*in, blocks);
        // The first block settles the version, so the threads cannot.
        same = same && pith::compress(in->data(), in->size(), 30000, 1) == pith::compress(in->data(), in->size(), 30000, 8);
        const std::vector<uint8_t> tiny = pith::compress(in->data(), in->size(), pith::kDefaultBlock, 0, nullptr, true);
        same = same && pith::decompress(tiny.data(), tiny.size()) == *in;
        check(same, name + " goes back as it was");
        pith::Spare few(0);
        check(tiny.size() <= pith::pack_block(in->data(), in->size(), few, nullptr, true).size() + 32, name + ": the small mode keeps the smaller way");
        pith::Progress in_all, out_all;
        pith::compress(in->data(), in->size(), pith::kDefaultBlock, 1, &in_all);
        pith::decompress(packed_mesh.data(), packed_mesh.size(), 1, &out_all);
        check(in_all.done == 4 * in->size() && out_all.done == 4 * in->size(), name + ": progress ends at the end");
        // Straight at the block, past the checksum: refused or wrong, never a crash.
        pith::Spare spare(0);
        const std::vector<uint8_t> block = pith::pack_block(in->data(), in->size(), spare, nullptr, false, true);
        for (int iter = 0; iter < 250; iter++) {
            std::vector<uint8_t> bad = block;
            if (iter % 5 == 0) bad.resize(1 + rng() % bad.size());
            for (int k = 0; k <= iter % 3; k++) {
                const size_t where = iter % 2 ? rng() % bad.size() : rng() % std::min<size_t>(bad.size(), 40);
                bad[where] ^= uint8_t(1 + rng() % 255);
            }
            try {
                pith::unpack_block(bad.data(), bad.size(), in->size(), spare);
            } catch (const std::exception&) {
            }
        }
        check(true, name + ": damaged mesh blocks do no harm");
    }
    std::vector<uint8_t> older = pith::compress(stl.data(), stl.size());
    older[4] = pith::kVersion;
    bool turned = false;
    try { pith::decompress(older.data(), older.size()); } catch (const std::runtime_error&) { turned = true; }
    check(turned, "a mesh block in a version 11 file is refused");
    // More corners than any real mesh has: refused before the memory is taken.
    const size_t crowd = 4000;
    std::vector<uint8_t> claimed[pith::mesh::kFaceStreams];
    claimed[pith::mesh::kFaceCodes].assign(3 * crowd, 0);
    claimed[pith::mesh::kFaceNew].assign(4 * 3 * crowd, 0);
    turned = false;
    try {
        pith::mesh::join_faces({{0, crowd}}, claimed, 13 * crowd);
    } catch (const std::runtime_error&) {
        turned = true;
    }
    check(turned, "a mesh with too many corners is refused");
    std::string spelled = "ply\nformat ascii 1.0\nend_header\n";
    for (int i = 0; i < 4000; i++) spelled += "3 " + std::to_string(i) + " " + std::to_string(i + 1) + " " + std::to_string(i + 41) + "\n";
    check(pith::compress(reinterpret_cast<const uint8_t*>(spelled.data()), spelled.size())[4] == pith::kVersion, "a PLY written out as text needs no new version");
    const std::string plain_words(20000, 'x');
    check(pith::compress(reinterpret_cast<const uint8_t*>(plain_words.data()), plain_words.size())[4] == pith::kVersion, "no mesh, no new version");

    // Packed files, made by our own copy of zlib's method: a ZIP, and a PNG by
    // a packer that now and then does something else. tests/opened.py has real ones.
    const std::vector<uint8_t> inside(text.begin(), text.begin() + 30000);
    auto deflated = [&](int odd) {
        std::vector<uint8_t> recipe, misses;
        pith::opened::Guesser g(inside.data(), inside.size(), 6);
        uint32_t count = 0, right = 0;
        for (; g.at < g.n; count++) {
            pith::opened::Token t = g.guess();
            const bool other = odd && t.len > 1 && count % uint32_t(odd) == 0;
            if (other) {
                t.len = 1, t.dist = 0;
                pith::put_varint(misses, right);
                pith::put_varint(misses, 1);
                right = 0;
            } else {
                right++;
            }
            g.take(t, !other);
        }
        pith::put_varint(misses, right);
        for (uint32_t v : {uint32_t(6), uint32_t(2 | 4 | 8), count}) pith::put_varint(recipe, v);
        pith::opened::Counts from(recipe), wrong(misses);
        pith::opened::BitOut out;
        check(pith::opened::write_stream(from, wrong, inside.data(), inside.size(), inside.size(), out), "a deflate stream is made");
        std::vector<uint8_t> plain;
        pith::opened::Parsed parsed;
        check(pith::opened::read_stream(out.b.data(), out.b.size(), inside.size(), plain, parsed) && plain == inside && parsed.used == out.b.size(), "and undone");
        return out.b;
    };
    const std::vector<uint8_t> zip_body = deflated(0), png_body = deflated(20);
    std::vector<uint8_t> zip = {'P', 'K', 3, 4, 20, 0, 0, 0, 8, 0}, png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    zip.resize(30);
    zip.insert(zip.end(), zip_body.begin(), zip_body.end());
    zip.insert(zip.end(), 40, 7);
    std::vector<uint8_t> whole_png = {0x78, 0x9C};
    whole_png.insert(whole_png.end(), png_body.begin(), png_body.end());
    whole_png.insert(whole_png.end(), 4, 9);
    for (size_t i = 0; i < whole_png.size(); i += 1000) {
        const size_t k = std::min<size_t>(1000, whole_png.size() - i);
        for (int b : {0, 0, int(k >> 8), int(k & 255), int('I'), int('D'), int('A'), int('T')}) png.push_back(uint8_t(b));
        png.insert(png.end(), whole_png.begin() + ptrdiff_t(i), whole_png.begin() + ptrdiff_t(i + k));
        png.insert(png.end(), 4, uint8_t(i / 1000));
    }
    for (const std::vector<uint8_t>* in : {&zip, &png}) {
        const std::string name = in == &zip ? "a ZIP" : "a PNG";
        const std::vector<uint8_t> packed_open = pith::compress(in->data(), in->size());
        check(packed_open[4] == pith::kOpenVersion && packed_open[kPayload] == pith::kOpenedCode, name + " is opened");
        const std::vector<uint8_t> tiny = pith::compress(in->data(), in->size(), pith::kDefaultBlock, 0, nullptr, true);
        check(pith::decompress(packed_open.data(), packed_open.size()) == *in && pith::decompress(tiny.data(), tiny.size()) == *in && round_trip(*in, 2000), name + " goes back as it was");
        std::vector<uint8_t> early = packed_open;
        early[4] = pith::kMeshVersion;
        check(refused(early), name + ": an opened block in a version 13 file is refused");
        // Straight at the streams, past the checksum and the model: refused or wrong, never a crash.
        std::vector<uint8_t> streams[pith::opened::kStreams], back;
        check(pith::opened::take_out(in->data(), in->size(), streams) && pith::opened::put_back(streams, in->size(), back) && back == *in, name + " comes apart and goes together");
        for (int iter = 0; iter < 1000; iter++) {
            std::vector<uint8_t> bad[pith::opened::kStreams];
            for (int k = 0; k < pith::opened::kStreams; k++) bad[k] = streams[k];
            std::vector<uint8_t>& hurt = bad[iter % 4 ? int(pith::opened::kRecipe) + iter % 2 : int(rng() % 4)];
            if (iter % 5 == 0) hurt.resize(rng() % (hurt.size() + 1));
            else hurt[rng() % hurt.size()] ^= uint8_t(1 + rng() % 255);
            pith::opened::put_back(bad, in->size(), back);
        }
        check(true, name + ": damaged streams do no harm");
    }

    // Every machine must write the same bytes, or a file packed on one would not
    // open on another. These were made on an Intel Mac. They change only when
    // the format does.
    std::vector<uint8_t> list_packed = pith::compress(sorted_list.data(), sorted_list.size());
    const uint32_t made[5] = {pith::crc32(packed.data(), packed.size()), pith::crc32(rows_packed.data(), rows_packed.size()),
                              pith::crc32(list_packed.data(), list_packed.size()), pith::crc32(program_packed.data(), program_packed.size()),
                              pith::crc32(prose_small.data(), prose_small.size())};
    const uint32_t known[5] = {0xb911724f, 0xb88c52ca, 0x92f00382, 0x2c50a7f7, 0x15164e0e};
    check(std::equal(made, made + 5, known), "the same bytes as on every other machine");
    if (!std::equal(made, made + 5, known)) printf("made %08x %08x %08x %08x %08x\n", made[0], made[1], made[2], made[3], made[4]);

    printf("%s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
