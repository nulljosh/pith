// Self-checks: suffix array against brute force, round trips, damaged input.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <numeric>
#include <random>
#include <string>

#include "../src/codec.hpp"
#include "../src/folder.hpp"
#include "../joshuatree/archive.hpp"
#include "../src/repair.hpp"
#include "../src/mounted.hpp"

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

    // Longer ones, where the sort has to sort its own names, and the way back.
    // These have dice of their own: the inputs further down are made from rng,
    // and the bytes they pack to are pinned.
    std::mt19937 dice(4321);
    bool sort_ok = true, back_ok = true, bad_ok = true;
    // Undoing a sort the plain way, one character back at a time. False when
    // the rows are not one whole chain, which is every damaged sort there is.
    auto plain_back = [](const std::vector<uint8_t>& b, uint32_t primary, std::vector<uint8_t>& out) {
        const size_t n = b.size();
        if (primary == 0 || primary > n) return false;
        std::vector<uint32_t> first(257, 0), back(n + 1, 0);
        for (uint8_t c : b) first[size_t(c) + 1]++;
        first[0] = 1;
        for (int c = 0; c < 256; c++) first[size_t(c) + 1] += first[size_t(c)];
        for (size_t row = 0; row <= n; row++)
            if (row != primary) back[row] = first[b[row - (row > primary)]]++;
        out.assign(n, 0);
        uint32_t row = 0;
        for (size_t i = n; i-- > 0;) {
            if (row == primary) return false;
            out[i] = b[row - (row > primary)];
            row = back[row];
        }
        return row == primary;
    };
    // Whatever it is handed, it gives the text back or refuses, as the plain way does.
    auto same_as_plain = [&](const std::vector<uint8_t>& b, uint32_t primary) {
        std::vector<uint8_t> want, got;
        const bool whole = plain_back(b, primary, want);
        bool refused = false;
        try {
            got = pith::bwt_inverse(b, primary);
        } catch (const std::runtime_error&) {
            refused = true;
        }
        return whole ? !refused && got == want : refused;
    };
    for (int iter = 0; iter < 600; iter++) {
        const size_t n = 1 + dice() % (iter % 20 ? 90 : 6000);
        const int sigma = iter % 3 ? 1 + int(dice() % 4) : 256;
        std::vector<uint8_t> s(n);
        for (uint8_t& c : s) c = uint8_t(255 - int(dice() % unsigned(sigma)));
        if (iter % 5 == 0) for (size_t i = n / 3; i < n; i++) s[i] = s[i - n / 3];  // the same again and again
        std::vector<int> want(n);
        std::iota(want.begin(), want.end(), 0);
        std::sort(want.begin(), want.end(), [&](int a, int b) {
            return std::lexicographical_compare(s.begin() + a, s.end(), s.begin() + b, s.end());
        });
        sort_ok = sort_ok && pith::sa_is(s.data(), int(n), 255) == want;
        uint32_t primary = 0;
        std::vector<uint8_t> last = pith::bwt_forward(s.data(), n, primary);
        back_ok = back_ok && pith::bwt_inverse(last, primary) == s;
        if (iter % 3) last[dice() % n] = uint8_t(dice());
        if (iter % 2) primary = uint32_t(dice() % (n + 3));
        bad_ok = bad_ok && same_as_plain(last, primary);
    }
    // Every last column there is, with every index, for short ones: an even
    // count and an odd one end in different places.
    for (int sigma = 1; sigma <= 3; sigma++) {
        for (size_t n = 1; n <= (sigma == 3 ? 7u : 10u); n++) {
            size_t count = 1;
            for (size_t i = 0; i < n; i++) count *= size_t(sigma);
            std::vector<uint8_t> b(n);
            for (size_t code = 0; code < count; code++) {
                size_t rest = code;
                for (uint8_t& c : b) { c = uint8_t('a' + rest % size_t(sigma)); rest /= size_t(sigma); }
                for (uint32_t primary = 0; primary <= n + 1; primary += sigma == 1 || n < 8 ? 1 : 3)
                    bad_ok = bad_ok && same_as_plain(b, primary);
            }
        }
    }
    // And long ones, where rows are looked up by their high bits.
    for (size_t n : {size_t(140000), size_t(140001), size_t(300000)}) {
        std::vector<uint8_t> s(n);
        for (size_t i = 0; i < n; i++) s[i] = uint8_t("the cat sat on a mat. "[i % 22] ^ (dice() % 61 == 0));
        uint32_t primary = 0;
        std::vector<uint8_t> last = pith::bwt_forward(s.data(), n, primary);
        back_ok = back_ok && pith::bwt_inverse(last, primary) == s;
        bad_ok = bad_ok && same_as_plain(last, primary % uint32_t(n) + 1) && same_as_plain(last, uint32_t(n) / 2);
        last[n / 2] ^= 1;
        bad_ok = bad_ok && same_as_plain(last, primary);
    }
    check(sort_ok, "suffix array matches a plain sort on longer strings");
    check(back_ok, "the sort is undone");
    check(bad_ok, "a damaged sort is refused, every time, and a whole one never is");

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

    // The first piece of a proof: one step of the coder, for every chance a
    // model can give and every range. Both parts of the range grow, or stay,
    // when the range does, so if neither is empty at the least range, 1 << 24,
    // neither ever is. The reader compares its value with one bound, so if both
    // ends of a part give the right answer, all of it does. The ends must land
    // on the ends of the new range, which leaves the next step where this began.
    bool step_ok = true;
    const std::vector<uint8_t> zeros(8, 0), ones(8, 255);
    for (uint32_t p = 32; p <= 65503; p++) {
        const uint32_t least = uint32_t(1) << 24, bound = uint32_t((uint64_t(least) * p) >> 16);
        step_ok = step_ok && bound > 0 && bound < least;
        for (int bit : {0, 1}) {
            std::vector<uint8_t> buf;
            pith::Encoder enc(buf);
            pith::Decoder first(zeros.data(), zeros.data() + zeros.size()), last(ones.data(), ones.data() + ones.size());
            enc.range = first.range = last.range = least;
            first.value = bit ? 0 : bound;
            last.value = (bit ? bound : least) - 1;
            enc.code(bit, p);
            step_ok = step_ok && first.code(0, p) == bit && first.range == enc.range && first.value == 0;
            step_ok = step_ok && last.code(0, p) == bit && last.range == enc.range && last.value == last.range - 1;
        }
    }
    check(step_ok, "one step of the coder is undone, for every chance");

    // And no model can give any other chance: refine has the last word in all of
    // them. A bigger number in its table never gives a smaller answer, so a
    // table of the least and a table of the most stand for every table.
    bool chance_ok = true;
    for (int fill : {0, 65535}) {
        pith::Corrector fix(1);
        std::fill(fix.t.begin(), fix.t.end(), uint16_t(fill));
        for (int p = 32; p <= 65503; p++) {
            const int q = fix.refine(p, 0);
            chance_ok = chance_ok && q >= 32 && q <= 65503;
        }
    }
    check(chance_ok, "every chance a model gives is one the coder can take");

    // The next piece: two of the shapes. Steps takes from each byte the one a
    // width earlier, which by then is back as it was, so if every pair of bytes
    // comes back, every block of every width does.
    bool pair_ok = true;
    pith::Shape step;
    step.kind = pith::Shape::kSteps;
    step.width = 1;
    for (int two = 0; two < 65536; two++) {
        const std::vector<uint8_t> in = {uint8_t(two >> 8), uint8_t(two)};
        pair_ok = pair_ok && pith::restore(pith::arrange(in.data(), 2, step), step, 2) == in;
    }
    check(pair_ok, "steps are undone, for every pair of bytes");

    // Columns only move bytes, and where to depends on the length and the width
    // alone. So fill a block with the low half of each place, then the high half:
    // if both come back, every byte went home, whatever the block holds. That is
    // every width, with up to three whole records and some part records, not yet
    // every length.
    bool columns_ok = true;
    pith::Shape columns;
    columns.kind = pith::Shape::kColumns;
    for (size_t w = 1; w <= pith::kMaxWidth; w++) {
        columns.width = w;
        for (size_t rows = 0; rows <= 3; rows++) {
            for (size_t part : {size_t(0), size_t(1), w - 1}) {
                if (part >= w) continue;
                const size_t n = rows * w + part;
                std::vector<uint8_t> in(n);
                for (int shift : {0, 8}) {
                    for (size_t i = 0; i < n; i++) in[i] = uint8_t(i >> shift);
                    columns_ok = columns_ok && pith::restore(pith::arrange(in.data(), n, columns), columns, n) == in;
                }
            }
        }
    }
    check(columns_ok, "columns are undone, for every width, up to three records");

    // Sorted lines. Only a line's end and whether two letters match make any
    // difference, so three kinds of byte make every short list. Then two long
    // lines, for every count of letters shared and dropped, past the most a
    // count can say. Not yet every length.
    auto lines_undone = [](const std::vector<uint8_t>& in) {
        const std::vector<uint8_t> out = pith::lines_out(in.data(), in.size());
        return pith::lines_back(out, in.size()) == in;
    };
    bool sorted_ok = true;
    for (size_t n = 0, count = 1; n <= 10; n++, count *= 3) {
        std::vector<uint8_t> in(n);
        for (size_t code = 0; code < count; code++) {
            size_t rest = code;
            for (uint8_t& c : in) { c = uint8_t("\nab"[rest % 3]); rest /= 3; }
            sorted_ok = sorted_ok && lines_undone(in);
        }
    }
    for (size_t above = 0; above <= 260; above++) {
        for (size_t shared = 0; shared <= above; shared++) {
            for (const std::string tail : {"", "\n", "b", "b\n"}) {
                std::vector<uint8_t> in(above, 'a');
                in.push_back('\n');
                in.insert(in.end(), shared, 'a');
                in.insert(in.end(), tail.begin(), tail.end());
                sorted_ok = sorted_ok && lines_undone(in);
            }
        }
    }
    check(sorted_ok, "sorted lines are undone, for every short list and every count dropped");

    // Program calls. A change stays inside its own call and leaves what marks it
    // as one, and calls never overlap, so the way back finds the same ones. That
    // leaves one call, with every distance it can hold. Its place is added going
    // and taken off coming back, round the same circle, so one place stands for
    // all: whichever it is, the sums are every number there is to write down.
    bool x86_ok = true;
    for (uint32_t d = 0; d < (uint32_t(1) << 25) && x86_ok; d++) {
        const uint8_t was[5] = {0xE8, uint8_t(d), uint8_t(d >> 8), uint8_t(d >> 16), uint8_t(d >> 24 ? 0xFF : 0)};
        uint8_t now[5];
        std::copy(was, was + 5, now);
        pith::x86_calls(now, 5, false);
        x86_ok = now[0] == was[0] && (now[4] == 0 || now[4] == 0xFF);
        pith::x86_calls(now, 5, true);
        x86_ok = x86_ok && std::equal(was, was + 5, now);
    }
    check(x86_ok, "an x86 call is undone, for every distance");

    bool arm_ok = true;
    for (uint32_t d = 0; d < (uint32_t(1) << 26) && arm_ok; d++) {
        const uint8_t was[8] = {0, 0, 0, 0, uint8_t(d), uint8_t(d >> 8), uint8_t(d >> 16), uint8_t(0x94 | d >> 24)};
        uint8_t now[8];
        std::copy(was, was + 8, now);
        pith::arm_calls(now, 8, false);
        arm_ok = pith::arm_call(pith::arm_word(now + 4));
        pith::arm_calls(now, 8, true);
        arm_ok = arm_ok && std::equal(was, was + 8, now);
    }
    check(arm_ok, "an ARM call is undone, for every distance");

    // Sound and pictures write each miss as a few yes or no answers. Which
    // answers depends on the number alone, and the model only picks the chance
    // of each. So a tape in place of the coder, and every number that can be
    // asked for, stand for every file. The reader has to ask with the same
    // chances too, which keeps its model the same as the writer's.
    struct Tape {
        std::vector<std::pair<int, uint32_t>> said;
        size_t at = 0;
        bool writing = true, same = true;
        int code(int b, uint32_t p) {
            same = same && p >= 32 && p <= 65503;
            if (writing) {
                said.push_back({b, p});
                return b;
            }
            if (at >= said.size() || said[at].second != p) return same = false, 0;
            return said[at++].first;
        }
    };
    auto read_back = [](auto& writer, auto& reader, int32_t most) {
        Tape tape;
        for (int32_t v = -most; v <= most; v++) {
            tape.said.clear();
            tape.at = 0, tape.writing = true;
            writer.code(tape, v);
            tape.writing = false;
            if (reader.code(tape, 0) != v || !tape.same || tape.at != tape.said.size()) return false;
        }
        return true;
    };
    // A sound miss is within 65535, and the change in a weight within twice the heaviest.
    pith::sound::Number sound_out, sound_in;
    check(read_back(sound_out, sound_in, 2 * pith::sound::kHeaviest), "every number sound can write is read back");
    // A picture value and its guess are both within 255 of nothing.
    pith::picture::Number picture_out, picture_in;
    check(read_back(picture_out, picture_in, 510), "every number a picture can write is read back");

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
    check(pith::worker_count(1, pith::kDefaultBlock, false) == 1 && pith::worker_count(4, pith::kDefaultBlock, false) == 2 &&
              pith::worker_count(8, pith::kDefaultBlock, false) == 4 && pith::worker_count(8, pith::kDefaultBlock, true) == 2 &&
              pith::worker_count(8, pith::kMaxBlock, false) == 1,
          "eight threads pack four blocks at once, and two in the small mode");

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

    // Four sums at a time have to come out as one at a time does, right up to
    // the biggest weights and inputs there can be.
    bool four_ok = true;
    const int inputs = pith::DirectModel::kInputs, heaviest = pith::DirectModel::kMostWeight;
    for (int iter = 0; iter < 20000; iter++) {
        int32_t w[inputs], want[inputs];
        int16_t x[inputs];
        const int err = int(dice() % 2 << 16) - (32 + int(dice() % 65472));
        int64_t sum = 0;
        for (int k = 0; k < inputs; k++) {
            w[k] = iter % 4 ? int(dice() % uint32_t(2 * heaviest + 1)) - heaviest : dice() % 2 ? heaviest : -heaviest;
            x[k] = int16_t(iter % 3 ? int(dice() % 6143) - 3071 : dice() % 2 ? 3071 : -3071);
            sum += int64_t(w[k] >> 4) * x[k];
            want[k] = std::max(-heaviest, std::min(heaviest, w[k] + ((x[k] * err) >> 14)));
        }
        four_ok = four_ok && pith::DirectModel::blend(w, x) == pith::squash(int(sum >> 12));
        pith::DirectModel::lean(w, x, err);
        four_ok = four_ok && std::equal(w, w + inputs, want);
    }
    check(four_ok, "the program model adds up the same four at a time");
    // The same for the small mode, whose misses are never more than 16384.
    bool deep_four_ok = true;
    const int deep_inputs = pith::DeepModel::kInputs, deep_heaviest = pith::DeepModel::kMostWeight;
    for (int iter = 0; iter < 20000; iter++) {
        alignas(16) int32_t w[deep_inputs];
        alignas(16) int16_t x[deep_inputs];
        int32_t want[deep_inputs];
        const int err = iter % 5 ? int(dice() % 32769) - 16384 : dice() % 2 ? 16384 : -16384;
        int64_t sum = 0;
        for (int k = 0; k < deep_inputs; k++) {
            w[k] = iter % 4 ? int(dice() % uint32_t(2 * deep_heaviest + 1)) - deep_heaviest : dice() % 2 ? deep_heaviest : -deep_heaviest;
            x[k] = int16_t(iter % 3 ? int(dice() % 6143) - 3071 : dice() % 2 ? 3071 : -3071);
            sum += int64_t(w[k] >> 4) * x[k];
            want[k] = std::max(-deep_heaviest, std::min(deep_heaviest, w[k] + ((x[k] * err + (1 << 11)) >> 12)));
        }
        deep_four_ok = deep_four_ok && pith::DeepModel::blend(w, x) == pith::squash(int(sum >> 12));
        pith::DeepModel::lean(w, x, int16_t(err));
        deep_four_ok = deep_four_ok && std::equal(w, w + deep_inputs, want);
    }
    check(deep_four_ok, "the small mode adds up the same four at a time");
    // And for pictures and film, whose sums need more than 32 bits.
    bool picture_four_ok = true;
    const int picture_inputs = pith::picture::Number::kInputs, picture_heaviest = pith::picture::Number::kHeaviest;
    for (int iter = 0; iter < 20000; iter++) {
        int32_t w[picture_inputs], want[picture_inputs];
        int16_t x[picture_inputs];
        const int miss = iter % 5 ? int(dice() % 131071) - 65535 : dice() % 2 ? 65535 : -65535;
        int64_t sum = 0;
        for (int k = 0; k < picture_inputs; k++) {
            w[k] = iter % 4 ? int(dice() % uint32_t(2 * picture_heaviest + 1)) - picture_heaviest : dice() % 2 ? picture_heaviest : -picture_heaviest;
            x[k] = int16_t(iter % 3 ? int(dice() % 4095) - 2047 : dice() % 2 ? 2047 : -2047);
            sum += int64_t(w[k]) * x[k];
            const int64_t to = w[k] + ((int64_t(miss) * x[k] * 5 + (1 << 17)) >> 18);
            want[k] = int32_t(std::max<int64_t>(-picture_heaviest, std::min<int64_t>(picture_heaviest, to)));
        }
        picture_four_ok = picture_four_ok && pith::picture::Number::blend(w, x) == sum;
        pith::picture::Number::lean(w, x, miss);
        picture_four_ok = picture_four_ok && std::equal(w, w + picture_inputs, want);
    }
    check(picture_four_ok, "pictures add up the same four at a time");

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
    // Text, text with odd bytes in it, records and a program, each longer than
    // the stretch threads share.
    bool shared_ok = true;
    std::vector<uint8_t> marked;
    for (uint8_t c : prose) {
        if (c == ' ') marked.push_back(2);
        marked.push_back(c);
    }
    shared_ok = shared_ok && pith::looks_binary(marked.data(), marked.size());
    for (const std::vector<uint8_t>* in : {&prose, &marked, &rows, &program}) {
        const std::vector<uint8_t> alone = small(*in, pith::kDefaultBlock, 1);
        for (int threads : {2, 3, 8}) shared_ok = shared_ok && small(*in, pith::kDefaultBlock, threads) == alone;
    }
    // Straight at the block, since the small mode may keep the usual way.
    for (auto kind : {pith::Shape::kPlain, pith::Shape::kX86, pith::Shape::kDirect})
        for (size_t n : {size_t(1), size_t(8192), size_t(8193), program.size()})
            for (int helpers : {1, 3}) {
                pith::Spare spare{size_t(helpers)};
                const size_t across = kind == pith::Shape::kDirect ? 7 : 0;
                pith::Progress seen;
                shared_ok = shared_ok && pith::pack_deep(program.data(), n, kind, across, &seen, &spare) == pith::pack_deep(program.data(), n, kind, across, nullptr);
                shared_ok = shared_ok && seen.done == (pith::kSmallWork - 4) * n && spare.free == helpers;
            }
    check(shared_ok, "threads that share a small mode block write the same bytes");
    // rows is smaller than the sample, so the choice is made on all of it.
    const size_t picked = pith::pack_small(rows.data(), rows.size(), pith::pack_block(rows.data(), rows.size(), none), none, nullptr).size();
    bool picked_ok = true;
    for (size_t w : {size_t(0), size_t(11)})
        picked_ok = picked_ok && picked <= pith::pack_deep(rows.data(), rows.size(), pith::Shape::kDirect, w, nullptr).size();
    check(picked_ok, "the small mode picks the record width that packs best");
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

    // A WAV: two channels of wandering noise, the second close behind the first.
    auto wav = [&](size_t frames, size_t channels) {
        std::vector<uint8_t> w(44 + frames * channels * 2);
        const uint32_t size = uint32_t(w.size() - 44);
        const uint8_t head[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0,
                                  uint8_t(channels), 0, 0x44, 0xAC, 0, 0, 0, 0, 0, 0, uint8_t(2 * channels), 0, 16, 0, 'd', 'a', 't', 'a'};
        std::copy(head, head + 44, w.begin());
        pith::mesh::set32(w.data() + 4, size + 36), pith::mesh::set32(w.data() + 40, size);
        uint32_t seed = 9;
        int32_t a = 0, v = 0;
        for (size_t i = 0; i < frames * channels; i++) {
            seed = seed * 69069 + 1;
            if (i % channels == 0) v = v * 15 / 16 + int32_t(seed >> 27) - 16, a = std::max(-30000, std::min(30000, a * 63 / 64 + v));
            const int32_t x = i % channels == 0 ? a : a * 3 / 4 + int32_t(seed >> 28);
            w[44 + 2 * i] = uint8_t(x), w[45 + 2 * i] = uint8_t(uint32_t(x) >> 8);
        }
        return w;
    };
    const std::vector<uint8_t> mono = wav(40000, 1), stereo = wav(200000, 2);
    std::vector<uint8_t> among = {1, 2, 3};
    among.insert(among.end(), mono.begin(), mono.end());
    among.insert(among.end(), sorted_list.begin(), sorted_list.end());
    among.insert(among.end(), stereo.begin(), stereo.begin() + 90001);  // cut off
    const std::vector<uint8_t>& mixed = among;
    for (const std::vector<uint8_t>* in : {&mono, &stereo, &mixed}) {
        const std::string name = in == &mono ? "a mono WAV" : in == &stereo ? "a stereo WAV" : "WAVs among other things";
        const std::vector<uint8_t> packed_sound = pith::compress(in->data(), in->size());
        check(packed_sound[4] == pith::kSoundVersion && packed_sound.size() < in->size() / 2, name + " is packed as sound");
        bool same = pith::decompress(packed_sound.data(), packed_sound.size()) == *in;
        // Cut into blocks, in the middle of a frame too.
        for (size_t blocks : {size_t(30000), size_t(70001)}) same = same && round_trip(*in, blocks);
        same = same && pith::compress(in->data(), in->size(), 70001, 1) == pith::compress(in->data(), in->size(), 70001, 8);
        const std::vector<uint8_t> tiny = pith::compress(in->data(), in->size(), pith::kDefaultBlock, 0, nullptr, true);
        same = same && pith::decompress(tiny.data(), tiny.size()) == *in;
        check(same, name + " goes back as it was");
        pith::Progress in_all, out_all;
        pith::compress(in->data(), in->size(), pith::kDefaultBlock, 1, &in_all);
        pith::decompress(packed_sound.data(), packed_sound.size(), 1, &out_all);
        check(in_all.done == 4 * in->size() && out_all.done == 4 * in->size(), name + ": progress ends at the end");
        // Straight at the block, past the checksum: refused or wrong, never a crash.
        pith::Spare spare(0);
        pith::sound::Finder finder;
        const std::vector<pith::sound::Run> runs = finder.find(in->data(), in->size());
        const std::vector<uint8_t> block = pith::pack_block(in->data(), in->size(), spare, nullptr, false, false, &runs);
        for (int iter = 0; iter < 200; iter++) {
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
        check(true, name + ": damaged sound blocks do no harm");
    }
    // A quiet song with a loud moment in the middle: the middle alone would say it is no use as sound.
    std::vector<uint8_t> hushed = wav(400000, 1);
    uint32_t bow = 5;
    int64_t push = 0, string = 0;
    for (size_t i = 0; i < 400000; i++) {
        bow = bow * 69069 + 1;
        push = push * 31 / 32 + (int64_t(bow >> 24) - 128) * (i > 160000 && i < 240000 ? 40 : 1), string = string * 255 / 256 + push;
        const int32_t x = int32_t(std::max<int64_t>(-32000, std::min<int64_t>(32000, string / 64)));
        hushed[44 + 2 * i] = uint8_t(x), hushed[45 + 2 * i] = uint8_t(uint32_t(x) >> 8);
    }
    pith::Spare quiet_spare(0);
    const std::vector<pith::sound::Run> hushed_runs = pith::sound::Finder().find(hushed.data(), hushed.size());
    const size_t as_usual = pith::pack_block(hushed.data(), hushed.size(), quiet_spare).size();
    const size_t as_sound = pith::pack_sound(hushed.data(), hushed.size(), hushed_runs, quiet_spare, nullptr, as_usual).size();
    check(as_sound && as_sound < as_usual && round_trip(hushed, pith::kDefaultBlock), "a quiet song with a loud middle is still packed as sound");
    // Headers that lie about what follows them.
    bool honest = true;
    for (int iter = 0; iter < 400; iter++) {
        std::vector<uint8_t> odd = wav(3000 + iter, 1 + size_t(iter % 2));
        for (int k = 0; k <= iter % 4; k++) odd[rng() % 44] = uint8_t(rng());
        if (iter % 7 == 0) pith::mesh::set32(odd.data() + 40, 0xFFFFFFFFu);
        if (iter % 3 == 0) odd.resize(20 + rng() % (odd.size() - 20));
        honest = honest && round_trip(odd, iter % 2 ? 4097 : pith::kDefaultBlock);
    }
    check(honest, "a WAV with a damaged header still goes back as it was");
    std::vector<uint8_t> sound_packed = pith::compress(stereo.data(), stereo.size());
    std::vector<uint8_t> old_sound = sound_packed;
    old_sound[4] = pith::kMeshVersion;
    turned = false;
    try { pith::decompress(old_sound.data(), old_sound.size()); } catch (const std::runtime_error&) { turned = true; }
    check(turned, "a sound block in a version 13 file is refused");
    // A run shorter than any the packer writes, so a file cannot be made of millions of them.
    const std::vector<uint8_t> hush(200, 0);
    std::vector<uint8_t> short_run, coded;
    pith::Encoder quiet(coded);
    pith::sound::walk(quiet, hush.data(), nullptr, 100, 1, [](size_t) {});
    quiet.finish();
    for (uint32_t v : {pith::kSoundCode, 1u, 0u, 100u, 1u, 0u, 0u, uint32_t(coded.size())}) pith::put_varint(short_run, v);
    short_run.insert(short_run.end(), coded.begin(), coded.end());
    turned = false;
    pith::Spare idle(0);
    try { pith::unpack_block(short_run.data(), short_run.size(), hush.size(), idle); } catch (const std::runtime_error&) { turned = true; }
    check(turned, "a run of sound too short to be real is refused");
    // Headers over and over with no sound in them: this has to finish.
    std::vector<uint8_t> hollow;
    for (int i = 0; i < 40000; i++) hollow.insert(hollow.end(), {'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'A', 'V', 'E'});
    check(round_trip(hollow, pith::kDefaultBlock), "a pile of empty WAV headers goes back as it was");
    // The same sheet in the other 3D files, which have no kind of block of their
    // own yet: OBJ, binary glTF and a point cloud.
    std::string obj;
    for (size_t i = 0; i < at.size(); i += 3)
        obj += "v " + std::to_string(at[i]) + " " + std::to_string(at[i + 1]) + " " + std::to_string(at[i + 2]) + "\n";
    for (size_t t = 0; t < tri.size(); t += 3)
        obj += "f " + std::to_string(tri[t] + 1) + " " + std::to_string(tri[t + 1] + 1) + " " + std::to_string(tri[t + 2] + 1) + "\n";
    std::vector<uint8_t> points(4 * at.size());
    for (size_t i = 0; i < at.size(); i++) pith::mesh::set32(points.data() + 4 * i, bits(at[i]));
    std::vector<uint8_t> corners(4 * tri.size());
    for (size_t i = 0; i < tri.size(); i++) pith::mesh::set32(corners.data() + 4 * i, tri[i]);
    const std::string ply_head = "ply\nformat binary_little_endian 1.0\nelement vertex " + std::to_string(at.size() / 3) +
                                 "\nproperty float x\nproperty float y\nproperty float z\nend_header\n";
    std::vector<uint8_t> cloud(ply_head.begin(), ply_head.end());
    cloud.insert(cloud.end(), points.begin(), points.end());
    std::string json = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":" + std::to_string(points.size() + corners.size()) + "}]}";
    while (json.size() % 4) json += ' ';
    std::vector<uint8_t> glb(20, 0);
    memcpy(glb.data(), "glTF", 4);
    pith::mesh::set32(glb.data() + 4, 2);
    pith::mesh::set32(glb.data() + 8, uint32_t(28 + json.size() + points.size() + corners.size()));
    pith::mesh::set32(glb.data() + 12, uint32_t(json.size()));
    memcpy(glb.data() + 16, "JSON", 4);
    glb.insert(glb.end(), json.begin(), json.end());
    uint8_t chunk[8] = {0, 0, 0, 0, 'B', 'I', 'N', 0};
    pith::mesh::set32(chunk, uint32_t(points.size() + corners.size()));
    glb.insert(glb.end(), chunk, chunk + 8);
    glb.insert(glb.end(), points.begin(), points.end());
    glb.insert(glb.end(), corners.begin(), corners.end());
    const std::vector<uint8_t> obj_bytes(obj.begin(), obj.end());
    for (const std::vector<uint8_t>* in : std::initializer_list<const std::vector<uint8_t>*>{&obj_bytes, &glb, &cloud}) {
        const std::string name = in == &obj_bytes ? "OBJ" : in == &glb ? "binary glTF" : "point cloud";
        const std::vector<uint8_t> packed_3d = pith::compress(in->data(), in->size());
        check(packed_3d.size() < in->size() && pith::decompress(packed_3d.data(), packed_3d.size()) == *in && round_trip(*in, 7001),
              name + " shrinks and goes back as it was");
    }

    // Pictures: a smooth slope with a little grain, rows padded as each format pads them.
    auto shade = [](size_t x, size_t y, size_t c, uint32_t grain, size_t gentle = 211) {
        return uint8_t((x * x + 3 * x * y + 2 * y * y) / gentle + c * 40 + grain % 3);
    };
    auto bmp = [&](size_t width, size_t height, size_t channels) {
        const size_t stride = (width * channels + 3) / 4 * 4;
        std::vector<uint8_t> b(54 + stride * height, 0);
        b[0] = 'B', b[1] = 'M';
        pith::mesh::set32(b.data() + 2, uint32_t(b.size())), pith::mesh::set32(b.data() + 10, 54), pith::mesh::set32(b.data() + 14, 40);
        pith::mesh::set32(b.data() + 18, uint32_t(width)), pith::mesh::set32(b.data() + 22, uint32_t(height));
        b[26] = 1, b[28] = uint8_t(8 * channels);
        uint32_t seed = 5;
        for (size_t y = 0; y < height; y++)
            for (size_t x = 0; x < width; x++)
                for (size_t c = 0; c < channels; c++) seed = seed * 69069 + 1, b[54 + y * stride + x * channels + c] = shade(x, y, c, seed >> 24, width > 800 ? 1055 : 211);
        return b;
    };
    auto pnm = [&](size_t width, size_t height, size_t channels) {
        const std::string head = std::string(channels == 1 ? "P5" : "P6") + "\n# made here\n" + std::to_string(width) + " " + std::to_string(height) + "\n255\n";
        std::vector<uint8_t> b(head.begin(), head.end());
        uint32_t seed = 7;
        for (size_t y = 0; y < height; y++)
            for (size_t x = 0; x < width; x++)
                for (size_t c = 0; c < channels; c++) seed = seed * 69069 + 1, b.push_back(shade(x, y, c, seed >> 24));
        return b;
    };
    const std::vector<uint8_t> colour = bmp(301, 200, 3), clear = bmp(150, 130, 4), grey = pnm(400, 300, 1);
    const std::vector<uint8_t> broad = bmp(903, 780, 3);  // big enough for two bands
    std::vector<uint8_t> album = {9, 8, 7};
    album.insert(album.end(), colour.begin(), colour.end());
    album.insert(album.end(), sorted_list.begin(), sorted_list.end());
    album.insert(album.end(), grey.begin(), grey.end());
    album.insert(album.end(), clear.begin(), clear.begin() + 50001);  // cut off
    const std::vector<uint8_t>& pages = album;
    for (const std::vector<uint8_t>* in : {&colour, &clear, &grey, &broad, &pages}) {
        const std::string name = in == &colour ? "a BMP" : in == &clear ? "a BMP with alpha" : in == &grey ? "a PGM" : in == &broad ? "a big BMP" : "pictures among other things";
        const std::vector<uint8_t> seen = pith::compress(in->data(), in->size());
        // The first block starts 18 bytes in, with the code of what is in it.
        check(seen[4] == pith::kPictureVersion && seen[18] == pith::kPictureCode && seen.size() < in->size() / 2, name + " is packed as pictures");
        bool same = pith::decompress(seen.data(), seen.size()) == *in;
        // Cut into blocks, in the middle of a row too.
        for (size_t blocks : {size_t(30000), size_t(70001)}) same = same && round_trip(*in, blocks);
        same = same && pith::compress(in->data(), in->size(), 70001, 1) == pith::compress(in->data(), in->size(), 70001, 8);
        check(same, name + " goes back as it was");
        pith::Progress in_all, out_all;
        pith::compress(in->data(), in->size(), pith::kDefaultBlock, 1, &in_all);
        pith::decompress(seen.data(), seen.size(), 1, &out_all);
        check(in_all.done == 4 * in->size() && out_all.done == 4 * in->size(), name + ": progress ends at the end");
    }
    const std::vector<uint8_t> stamp = bmp(101, 80, 3);
    const std::vector<uint8_t> tiny_picture = pith::compress(stamp.data(), stamp.size(), pith::kDefaultBlock, 0, nullptr, true);
    check(pith::decompress(tiny_picture.data(), tiny_picture.size()) == stamp, "a picture goes back from the small way");
    {
        // Straight at the block, past the checksum: refused or wrong, never a crash.
        pith::Spare spare(0);
        pith::picture::Finder finder;
        const std::vector<pith::picture::Run> runs = finder.find(stamp.data(), stamp.size());
        const std::vector<uint8_t> block = pith::pack_block(stamp.data(), stamp.size(), spare, nullptr, false, false, nullptr, &runs);
        check(runs.size() == 1 && block[0] == pith::kPictureCode && block.size() < stamp.size() / 2, "the block holds a picture");
        for (int iter = 0; iter < 200; iter++) {
            std::vector<uint8_t> bad = block;
            if (iter % 5 == 0) bad.resize(1 + rng() % bad.size());
            for (int k = 0; k <= iter % 3; k++) {
                const size_t where = iter % 2 ? rng() % bad.size() : rng() % std::min<size_t>(bad.size(), 40);
                bad[where] ^= uint8_t(1 + rng() % 255);
            }
            try {
                pith::unpack_block(bad.data(), bad.size(), stamp.size(), spare);
            } catch (const std::exception&) {
            }
        }
        check(true, "damaged picture blocks do no harm");
    }
    // Headers that lie about what follows them.
    bool truthful = true;
    for (int iter = 0; iter < 200; iter++) {
        std::vector<uint8_t> odd = iter % 2 ? bmp(90 + iter % 40, 70, 3) : pnm(150, 120 + iter % 30, 1);
        for (int k = 0; k <= iter % 4; k++) odd[rng() % (iter % 2 ? 54 : 24)] = uint8_t(rng());
        if (iter % 2 && iter % 7 == 0) pith::mesh::set32(odd.data() + 22, 0xFFFFFF00u);
        if (iter % 3 == 0) odd.resize(30 + rng() % (odd.size() - 30));
        truthful = truthful && round_trip(odd, iter % 2 ? 4097 : pith::kDefaultBlock);
    }
    check(truthful, "a picture with a damaged header still goes back as it was");
    std::vector<uint8_t> picture_packed = pith::compress(colour.data(), colour.size());
    std::vector<uint8_t> old_picture = picture_packed;
    old_picture[4] = pith::kSoundVersion;
    turned = false;
    try { pith::decompress(old_picture.data(), old_picture.size()); } catch (const std::runtime_error&) { turned = true; }
    check(turned, "a picture block in a version 14 file is refused");
    {
        // A picture smaller than any the packer codes, so a file cannot be made of millions of them.
        const std::vector<uint8_t> patch(400, 0);
        std::vector<uint8_t> small_run, dots;
        pith::Encoder hushed(dots);
        pith::picture::walk(hushed, patch.data(), nullptr, 20, 20, 1, 20, [](size_t) {});
        hushed.finish();
        for (uint32_t v : {pith::kPictureCode, 1u, 0u, 20u, 20u, 1u, 20u, 0u, 0u, uint32_t(dots.size())}) pith::put_varint(small_run, v);
        small_run.insert(small_run.end(), dots.begin(), dots.end());
        turned = false;
        pith::Spare none_spare(0);
        try { pith::unpack_block(small_run.data(), small_run.size(), patch.size(), none_spare); } catch (const std::runtime_error&) { turned = true; }
        check(turned, "a picture too small to be real is refused");
    }
    {
        // A picture cut short must not take the next one for its rows.
        const std::string claim = "P6\n2000 60000\n255\n";
        std::vector<uint8_t> cut(claim.begin(), claim.end());
        cut.insert(cut.end(), 100, 7);
        const std::vector<uint8_t> whole = pnm(400, 300, 3);
        cut.insert(cut.end(), whole.begin(), whole.end());
        pith::picture::Finder finder;
        const std::vector<pith::picture::Run> runs = finder.find(cut.data(), cut.size());
        check(runs.size() == 1 && runs[0].width == 400 && runs[0].rows == 300 && round_trip(cut, pith::kDefaultBlock),
              "a picture cut short leaves the next one be");
    }
    // Headers over and over with no picture in them: this has to finish.
    std::vector<uint8_t> empty_frames;
    for (int i = 0; i < 20000; i++)
        for (char ch : std::string("P6\n1 1\n255\nabcBM")) empty_frames.push_back(uint8_t(ch));
    check(round_trip(empty_frames, pith::kDefaultBlock), "a pile of tiny picture headers goes back as it was");

    // Film: the same slope, moving, in each way of holding colour. `across` and
    // `down` are the size of a colour plane, or 0 when there is none.
    auto y4m = [&](size_t width, size_t height, const std::string& tag, size_t across, size_t down, size_t frames) {
        const std::string head = "YUV4MPEG2 W" + std::to_string(width) + " H" + std::to_string(height) + " F30:1 Ip" + tag + "\n";
        std::vector<uint8_t> f(head.begin(), head.end());
        uint32_t seed = 11;
        for (size_t t = 0; t < frames; t++) {
            for (char ch : std::string("FRAME\n")) f.push_back(uint8_t(ch));
            for (size_t p = 0; p < (across ? 3u : 1u); p++)
                for (size_t y = 0; y < (p ? down : height); y++)
                    for (size_t x = 0; x < (p ? across : width); x++) seed = seed * 69069 + 1, f.push_back(shade(x + 2 * t, y + t, p, seed >> 24));
        }
        return f;
    };
    const std::vector<uint8_t> reel = y4m(160, 120, " C420jpeg", 80, 60, 7), silver = y4m(200, 100, " Cmono", 0, 0, 6);
    const std::vector<uint8_t> broadcast = y4m(151, 77, " C422", 76, 77, 5), full = y4m(90, 70, " C444", 90, 70, 5);
    std::vector<uint8_t> shelf = {9, 8, 7};
    shelf.insert(shelf.end(), reel.begin(), reel.end());
    shelf.insert(shelf.end(), sorted_list.begin(), sorted_list.end());
    shelf.insert(shelf.end(), silver.begin(), silver.end());
    shelf.insert(shelf.end(), full.begin(), full.begin() + 50001);  // cut off
    const std::vector<uint8_t>& reels = shelf;
    for (const std::vector<uint8_t>* in : {&reel, &silver, &broadcast, &full, &reels}) {
        const std::string name = in == &reel ? "a film" : in == &silver ? "a film with no colour" : in == &broadcast ? "a 4:2:2 film of odd size" : in == &full ? "a 4:4:4 film" : "films among other things";
        const std::vector<uint8_t> seen = pith::compress(in->data(), in->size());
        check(seen[4] == pith::kFilmVersion && seen[18] == pith::kFilmCode && seen.size() < in->size() / 2, name + " is packed as film");
        bool same = pith::decompress(seen.data(), seen.size()) == *in;
        // Blocks end on whole frames where they can; the smallest cut through them.
        for (size_t blocks : {size_t(4097), size_t(70001)}) same = same && round_trip(*in, blocks);
        same = same && pith::compress(in->data(), in->size(), 70001, 1) == pith::compress(in->data(), in->size(), 70001, 8);
        check(same, name + " goes back as it was");
        pith::Progress in_all, out_all;
        pith::compress(in->data(), in->size(), pith::kDefaultBlock, 1, &in_all);
        pith::decompress(seen.data(), seen.size(), 1, &out_all);
        check(in_all.done == 4 * in->size() && out_all.done == 4 * in->size(), name + ": progress ends at the end");
    }
    const std::vector<uint8_t> short_film = y4m(160, 120, "", 80, 60, 3);
    const std::vector<uint8_t> tiny_film = pith::compress(short_film.data(), short_film.size(), pith::kDefaultBlock, 0, nullptr, true);
    check(pith::decompress(tiny_film.data(), tiny_film.size()) == short_film, "a film goes back from the small way");
    {
        // Straight at the block, past the checksum: refused or wrong, never a crash.
        pith::Spare spare(0);
        pith::film::Finder finder;
        const std::vector<pith::film::Run> runs = finder.find(short_film.data(), short_film.size());
        const std::vector<uint8_t> block =
            pith::pack_block(short_film.data(), short_film.size(), spare, nullptr, false, false, nullptr, nullptr, &runs);
        check(runs.size() == 1 && block[0] == pith::kFilmCode && block.size() < short_film.size() / 2, "the block holds a film");
        for (int iter = 0; iter < 200; iter++) {
            std::vector<uint8_t> bad = block;
            if (iter % 5 == 0) bad.resize(1 + rng() % bad.size());
            for (int k = 0; k <= iter % 3; k++) {
                const size_t where = iter % 2 ? rng() % bad.size() : rng() % std::min<size_t>(bad.size(), 40);
                bad[where] ^= uint8_t(1 + rng() % 255);
            }
            try {
                pith::unpack_block(bad.data(), bad.size(), short_film.size(), spare);
            } catch (const std::exception&) {
            }
        }
        check(true, "damaged film blocks do no harm");
    }
    bool sincere = true;
    for (int iter = 0; iter < 100; iter++) {
        std::vector<uint8_t> odd = y4m(150, 116, iter % 2 ? " Cmono" : "", iter % 2 ? 0 : 75, iter % 2 ? 0 : 58, 2);
        for (int k = 0; k <= iter % 4; k++) odd[rng() % 48] = uint8_t(rng());
        if (iter % 7 == 0) std::copy_n("999999999", 9, odd.begin() + 11);  // far wider and taller than the file
        if (iter % 3 == 0) odd.resize(60 + rng() % (odd.size() - 60));
        sincere = sincere && round_trip(odd, iter % 2 ? 20000 : pith::kDefaultBlock);
    }
    check(sincere, "a film with a damaged header still goes back as it was");
    std::vector<uint8_t> film_packed = pith::compress(reel.data(), reel.size());
    std::vector<uint8_t> old_film = film_packed;
    old_film[4] = pith::kPictureVersion;
    turned = false;
    try { pith::decompress(old_film.data(), old_film.size()); } catch (const std::runtime_error&) { turned = true; }
    check(turned, "a film block in a version 15 file is refused");
    {
        // Less film than the packer ever codes.
        const std::vector<uint8_t> patch(400, 0);
        std::vector<uint8_t> small_run, dots;
        pith::Encoder hushed(dots);
        pith::film::walk_run(hushed, patch.data(), nullptr, {0, 20, 20, pith::film::kMono, 1, 6}, 0, 1, [](size_t) {});
        hushed.finish();
        for (uint32_t v : {pith::kFilmCode, 1u, 0u, 20u, 20u, 0u, 1u, 6u, 0u, 0u, uint32_t(dots.size())}) pith::put_varint(small_run, v);
        small_run.insert(small_run.end(), dots.begin(), dots.end());
        turned = false;
        pith::Spare none_spare(0);
        try { pith::unpack_block(small_run.data(), small_run.size(), patch.size(), none_spare); } catch (const std::runtime_error&) { turned = true; }
        check(turned, "a film too small to be real is refused");
    }
    {
        // A file may hold longer moves than this packer looks for.
        pith::film::Moves far;
        far.wide = 9, far.high = 7;
        for (size_t i = 0; i < 63; i++)
            for (std::vector<int>* v : {&far.x, &far.y})
                v->push_back(i < 2 ? (i ? -pith::film::kFarthest : pith::film::kFarthest) : int(rng() % (i % 3 ? 41 : 2047)) - (i % 3 ? 20 : 1023));
        pith::film::Moves sent = far, got = far;
        std::fill(got.x.begin(), got.x.end(), 0), std::fill(got.y.begin(), got.y.end(), 0);
        std::vector<uint8_t> coded;
        pith::Encoder enc(coded);
        pith::film::MoveCoder to, back;
        to.code(enc, sent);
        enc.finish();
        pith::Decoder dec(coded.data(), coded.data() + coded.size());
        back.code(dec, got);
        check(got.x == far.x && got.y == far.y && dec.done(), "long moves are read back");
    }
    std::vector<uint8_t> empty_reels;
    for (int i = 0; i < 5000; i++)
        for (char ch : std::string("YUV4MPEG2 W2 H2\nFRAME\nabcdefYUV4MPEG2 \n")) empty_reels.push_back(uint8_t(ch));
    check(round_trip(empty_reels, pith::kDefaultBlock), "a pile of tiny film headers goes back as it was");
    {
        // A blank film shrinks as far as anything can, and must still be read.
        const std::string head = "YUV4MPEG2 W640 H480 Cmono\n";
        std::vector<uint8_t> dark(head.begin(), head.end());
        for (int t = 0; t < 4; t++) {
            for (char ch : std::string("FRAME\n")) dark.push_back(uint8_t(ch));
            dark.insert(dark.end(), 640 * 480, 0);
        }
        check(round_trip(dark, pith::kDefaultBlock), "a blank film goes back as it was");
    }

    // A long film in colour is two parts side by side, the light and the colour.
    const std::vector<uint8_t> big_film = y4m(640, 480, " C420jpeg", 320, 240, 5);
    const std::vector<uint8_t> big_packed = pith::compress(big_film.data(), big_film.size(), pith::kDefaultBlock, 1);
    check(big_packed[18] == pith::kFilmCode && big_packed == pith::compress(big_film.data(), big_film.size(), pith::kDefaultBlock, 8) &&
          pith::decompress(big_packed.data(), big_packed.size(), 1) == big_film && pith::decompress(big_packed.data(), big_packed.size(), 8) == big_film,
          "a film in two parts is the same on one thread and on many");

    // Files that are packed already. The deflate inside them is written by
    // Pith's own copy of zlib's choices, so no library has a say.
    auto deflate_as = [](const std::vector<uint8_t>& plain, int level) {
        pith::deflate::Stream st;
        st.plain = plain;
        st.tokens = pith::deflate::guess(plain.data(), plain.size(), level, false);
        pith::deflate::Block empty, whole;
        whole.type = 1, whole.last = 1, whole.tokens = uint32_t(st.tokens.size());
        st.blocks = {empty, whole};  // an empty stored block, as a flush leaves
        std::vector<uint8_t> out;
        pith::deflate::close(st, out);
        return out;
    };
    auto make_png = [&](size_t w, size_t h, size_t channels, uint8_t png_three) {
        std::vector<uint8_t> raw, up, row(w * channels), filtered(w * channels);
        uint32_t grain = 1;
        for (size_t y = 0; y < h; y++) {
            for (size_t x = 0; x < w * channels; x++) {
                const size_t i = x / channels, c = x % channels;  // a gentle hill with grain, which deflate does badly
                grain = grain * 1103515245u + 12345u;
                row[x] = uint8_t(40 + (i * i + 3 * y * y) / 1200 + 30 * c + (grain >> 16) % 5);
            }
            raw.push_back(uint8_t(y % 5));
            pith::packed::filter_row(uint8_t(y % 5), row.data(), y ? up.data() : nullptr, filtered.data(), row.size(), channels, false);
            raw.insert(raw.end(), filtered.begin(), filtered.end());
            up = row;
        }
        std::vector<uint8_t> z = {0x78, 0x9c}, d = deflate_as(raw, 6);
        z.insert(z.end(), d.begin(), d.end());
        pith::packed::put_be32(z, pith::packed::adler(raw));
        std::vector<uint8_t> f = {137, 80, 78, 71, 13, 10, 26, 10};
        auto chunk = [&](const char* kind, const uint8_t* p, size_t n) {
            pith::packed::put_be32(f, uint32_t(n));
            const size_t from = f.size();
            f.insert(f.end(), kind, kind + 4);
            f.insert(f.end(), p, p + n);
            pith::packed::put_be32(f, pith::packed::crc(&f[from], n + 4));
        };
        std::vector<uint8_t> head;
        pith::packed::put_be32(head, uint32_t(w)), pith::packed::put_be32(head, uint32_t(h));
        head.insert(head.end(), {8, png_three, 0, 0, 0});
        chunk("IHDR", head.data(), head.size());
        chunk("IDAT", z.data(), z.size() / 2);  // the data may be cut anywhere
        chunk("IDAT", z.data() + z.size() / 2, z.size() - z.size() / 2);
        chunk("IEND", nullptr, 0);
        return f;
    };
    std::vector<uint8_t> page_text;
    for (int i = 0; i < 900; i++)
        for (char ch : std::string("line ") + std::to_string(i * i % 997) + " of a small page\n") page_text.push_back(uint8_t(ch));
    std::vector<uint8_t> zip_file, gzip_file = {0x1f, 0x8b, 8, 8, 0, 0, 0, 0, 0, 3, 'a', 0};
    for (int level : {1, 9}) {
        const std::vector<uint8_t> d = deflate_as(page_text, level);
        const uint8_t head[30] = {'P', 'K', 3, 4, 20, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0};
        zip_file.insert(zip_file.end(), head, head + 30);
        zip_file.push_back('a');
        zip_file.insert(zip_file.end(), d.begin(), d.end());
        if (level == 1) gzip_file.insert(gzip_file.end(), d.begin(), d.end());
    }
    zip_file.insert(zip_file.end(), 40, uint8_t('z'));
    gzip_file.insert(gzip_file.end(), 8, uint8_t(1));
    const std::vector<uint8_t> png_one = make_png(200, 150, 1, 0), png_three = make_png(200, 140, 3, 2), png_four = make_png(128, 96, 4, 6);
    for (const std::vector<uint8_t>* in : std::initializer_list<const std::vector<uint8_t>*>{&png_one, &png_three, &png_four, &zip_file, &gzip_file}) {
        const std::string name = in == &png_one ? "a grey PNG" : in == &png_three ? "a colour PNG" : in == &png_four ? "a PNG with alpha" : in == &zip_file ? "a ZIP" : "a gzip file";
        const std::vector<uint8_t> seen = pith::compress(in->data(), in->size());
        check(seen[4] == pith::kJpegVersion && seen[18] == pith::kPackedCode && seen.size() < in->size(), name + " is opened up and comes out smaller");
        check(pith::decompress(seen.data(), seen.size()) == *in && seen == pith::compress(in->data(), in->size(), pith::kDefaultBlock, 8), name + " goes back byte for byte");
        const std::vector<uint8_t> least = small(*in, pith::kDefaultBlock, 1);
        bool least_ok = pith::decompress(least.data(), least.size()) == *in;
        for (int threads : {2, 8}) least_ok = least_ok && small(*in, pith::kDefaultBlock, threads) == least;
        check(least_ok, name + " in the small mode is the same on any number of threads");
        std::vector<uint8_t> old = seen;
        old[4] = pith::kFilmVersion;
        int refused = 0, wrong = 0;
        try { pith::decompress(old.data(), old.size()); } catch (const std::exception&) { refused++; }
        check(refused == 1, name + " is refused by a reader of the old version");
        for (size_t at = 5; at < seen.size(); at += 1 + seen.size() / 150) {
            std::vector<uint8_t> hurt = seen;
            hurt[at] ^= 0x10;
            try { wrong += pith::decompress(hurt.data(), hurt.size()) != *in; } catch (const std::exception&) {}
        }
        check(wrong == 0, name + ", damaged, never comes out wrong");
    }
    const std::vector<uint8_t> png_packed = pith::compress(png_three.data(), png_three.size()), zip_packed = pith::compress(zip_file.data(), zip_file.size());

    // A binary glTF with that PNG wrapped round it: the picture is opened too.
    std::string skin = "{\"asset\":{\"version\":\"2.0\"},\"images\":[{\"bufferView\":0,\"mimeType\":\"image/png\"}]}";
    while (skin.size() % 4) skin += ' ';
    std::vector<uint8_t> wrapped = {'g', 'l', 'T', 'F', 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 'J', 'S', 'O', 'N'};
    wrapped.insert(wrapped.end(), skin.begin(), skin.end());
    const size_t png_room = (png_three.size() + 3) / 4 * 4, bin = wrapped.size();
    wrapped.insert(wrapped.end(), {0, 0, 0, 0, 'B', 'I', 'N', 0});
    wrapped.insert(wrapped.end(), png_three.begin(), png_three.end());
    wrapped.resize(bin + 8 + png_room, 0);
    pith::mesh::set32(wrapped.data() + 8, uint32_t(wrapped.size()));
    pith::mesh::set32(wrapped.data() + 12, uint32_t(skin.size()));
    pith::mesh::set32(wrapped.data() + bin, uint32_t(png_room));
    const std::vector<uint8_t> wrapped_packed = pith::compress(wrapped.data(), wrapped.size());
    check(wrapped_packed[4] == pith::kJpegVersion && wrapped_packed[18] == pith::kPackedCode && wrapped_packed.size() < wrapped.size() &&
              pith::decompress(wrapped_packed.data(), wrapped_packed.size()) == wrapped,
          "the picture in a binary glTF is opened up and goes back byte for byte");

    // Every machine must write the same bytes, or a file packed on one would not
    // open on another. These were made on an Intel Mac. They change only when
    // the format does.
    std::vector<uint8_t> list_packed = pith::compress(sorted_list.data(), sorted_list.size());
    std::vector<uint8_t> photos;
    for (const char* name : {"plain.jpg", "progressive.jpg", "grey.jpg"}) {
        std::ifstream f(std::string("tests/jpeg/") + name, std::ios::binary);
        photos.insert(photos.end(), std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    const std::vector<uint8_t> photos_packed = pith::compress(photos.data(), photos.size());
    const uint32_t made[12] = {pith::crc32(packed.data(), packed.size()), pith::crc32(rows_packed.data(), rows_packed.size()),
                              pith::crc32(list_packed.data(), list_packed.size()), pith::crc32(program_packed.data(), program_packed.size()),
                              pith::crc32(prose_small.data(), prose_small.size()), pith::crc32(sound_packed.data(), sound_packed.size()),
                              pith::crc32(picture_packed.data(), picture_packed.size()), pith::crc32(film_packed.data(), film_packed.size()),
                              pith::crc32(big_packed.data(), big_packed.size()),
                              pith::crc32(png_packed.data(), png_packed.size()), pith::crc32(zip_packed.data(), zip_packed.size()),
                              pith::crc32(photos_packed.data(), photos_packed.size())};
    const uint32_t known[12] = {0xb911724f, 0xb88c52ca, 0x92f00382, 0x2c50a7f7, 0x15164e0e, 0xb65911a8, 0xd6c86d11, 0xb4b01b2e, 0x0ec2f45b,
                               0x1d0f7484, 0x422fa877, 0x58a8773b};
    check(std::equal(made, made + 12, known), "the same bytes as on every other machine");
    if (!std::equal(made, made + 12, known))
        printf("made %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n", made[0], made[1], made[2], made[3], made[4], made[5], made[6], made[7], made[8], made[9], made[10], made[11]);

    // Several files packed as one on Joshua Tree. They have to open as a folder
    // everywhere else, and a folder from elsewhere has to open there.
    std::vector<uint8_t> all;
    archive::begin(all);
    archive::put(all, "NOTES.TXT", text.data(), text.size());
    archive::put(all, "EMPTY", nullptr, 0);
    archive::end(all);
    const std::filesystem::path to = std::filesystem::temp_directory_path() / ("pith-test-" + std::to_string(std::random_device{}()));
    bool folder_ok = FolderOutput::starts(all.data(), all.size());
    std::vector<uint8_t> again(all.size() + 4096);
    try {
        FolderOutput folder(to.string(), "-");
        folder.write(all.data(), all.size());
        folder.finish();
        folder_ok = folder_ok && read_all((to / "NOTES.TXT").string().c_str()) == text && read_all((to / "EMPTY").string().c_str()).empty();
        FolderInput back(to.string(), "-", nullptr);
        size_t got = 0;
        for (size_t k; (k = back.read(again.data() + got, again.size() - got)) > 0;) got += k;
        again.resize(got);
    } catch (const std::exception& e) {
        printf("%s\n", e.what());
        folder_ok = false;
    }
    std::error_code gone;
    std::filesystem::remove_all(to, gone);
    check(folder_ok, "files from Joshua Tree open as a folder");
    auto holds_both = [&](const std::vector<uint8_t>& in) {
        bool notes = false, empty = false;
        size_t count = 0;
        try {
            archive::Entry e;
            for (archive::Reader files(in.data(), in.size()); files.next(e); count++) {
                notes = notes || (std::string(e.name) == "NOTES.TXT" && std::vector<uint8_t>(e.data, e.data + e.size) == text);
                empty = empty || (std::string(e.name) == "EMPTY" && e.size == 0);
            }
        } catch (const std::runtime_error&) {
            return false;
        }
        return notes && empty && count == 2;
    };
    check(archive::Reader::starts(again.data(), again.size()) && holds_both(all) && holds_both(again), "a folder opens on Joshua Tree");
    bool names_ok = archive::plain("A.TXT") && archive::same("a.txt", "A.TXT") && !archive::same("A", "AB");
    for (const char* name : {"", ".", "..", "../A", "/A", "A/B", "A\\B", "A\nB"}) {
        names_ok = names_ok && !archive::plain(name);
        if (!*name) continue;  // that is the folder itself
        std::vector<uint8_t> bad;
        archive::begin(bad);
        archive::put(bad, name, text.data(), 10);
        archive::end(bad);
        names_ok = names_ok && !holds_both(bad);
        bool said_no = false;
        try {
            archive::Entry e;
            archive::Reader(bad.data(), bad.size()).next(e);
        } catch (const std::runtime_error&) {
            said_no = true;
        }
        names_ok = names_ok && said_no;
    }
    check(names_ok, "a name that leads out of the folder is refused on Joshua Tree");
    // Folders inside the folder: read when asked for, and refused when not.
    std::vector<uint8_t> tree;
    archive::begin(tree);
    archive::put(tree, "TOP.TXT", text.data(), 10);
    archive::put(tree, "SUB/IN IT/NOTES.TXT", text.data(), text.size());
    archive::header(tree, "files/", "SUB/IN IT/", '5', 0, 0755);
    archive::header(tree, "files/", "SUB/", '5', 0, 0755);
    archive::end(tree);
    std::vector<uint8_t> tree_again(tree.size() + 4096);
    bool tree_ok = true;
    try {
        FolderOutput folder(to.string(), "-");
        folder.write(tree.data(), tree.size());
        folder.finish();
        FolderInput back(to.string(), "-", nullptr);
        size_t got = 0;
        for (size_t k; (k = back.read(tree_again.data() + got, tree_again.size() - got)) > 0;) got += k;
        tree_again.resize(got);
        for (const std::vector<uint8_t>* in : {&tree, &tree_again}) {
            bool top = false, notes = false, refused = false;
            size_t count = 0;
            archive::Entry e;
            for (archive::Reader files(in->data(), in->size(), true); files.next(e); count++) {
                top = top || (std::string(e.name) == "TOP.TXT" && e.size == 10);
                notes = notes || (std::string(e.name) == "SUB/IN IT/NOTES.TXT" && std::vector<uint8_t>(e.data, e.data + e.size) == text);
            }
            try {
                for (archive::Reader files(in->data(), in->size()); files.next(e);) {}
            } catch (const std::runtime_error&) {
                refused = true;
            }
            tree_ok = tree_ok && top && notes && count == 2 && refused;
        }
    } catch (const std::exception& e) {
        printf("%s\n", e.what());
        tree_ok = false;
    }
    std::filesystem::remove_all(to, gone);
    check(tree_ok, "a folder with folders in it can be read on Joshua Tree");
    // Files packed there by names with folders in them. Each folder is listed once.
    const char* const inside[] = {"SUB/IN/A.TXT", "TOP.TXT", "SUB/B.TXT", "SUBS/C.TXT"};
    std::vector<uint8_t> kept;
    archive::begin(kept);
    for (int i = 0; i < 4; i++) {
        archive::folders(kept, inside, i);
        archive::put(kept, inside[i], text.data(), size_t(10 + i));
    }
    archive::end(kept);
    bool kept_ok = true;
    try {
        FolderOutput folder(to.string(), "-");
        folder.write(kept.data(), kept.size());
        folder.finish();
        int count = 0;
        archive::Entry e;
        for (archive::Reader files(kept.data(), kept.size(), true); files.next(e); count++)
            kept_ok = kept_ok && count < 4 && std::string(e.name) == inside[count] && read_all((to / e.name).string().c_str()) == std::vector<uint8_t>(e.data, e.data + e.size) && e.size == size_t(10 + count);
        kept_ok = kept_ok && count == 4;
    } catch (const std::exception& e) {
        printf("%s\n", e.what());
        kept_ok = false;
    }
    std::filesystem::remove_all(to, gone);
    check(kept_ok, "files packed with their folders on Joshua Tree open as a folder");
    const char* const two_ways[] = {"SUB/A.TXT", "sub/B.TXT"};
    bool one_spelling = false;
    try {
        archive::folders(kept, two_ways, 1);
    } catch (const std::runtime_error&) {
        one_spelling = true;
    }
    check(one_spelling, "a folder spelled in two ways is refused on Joshua Tree");
    bool ways_out = false;
    for (const char* name : {"/A", "../A", "A/../B", "A/./B", "A//B", "A/", "A/B\\C"}) ways_out = ways_out || archive::nested(name);
    check(!ways_out && archive::nested("A") && archive::nested("A/B/C.TXT"), "a name in folders that leads out of them is refused on Joshua Tree");
    // A header with one wrong byte, or a stream cut short: refused, never read past its end.
    bool cut_ok = true;
    for (int iter = 0; iter < 400; iter++) {
        std::vector<uint8_t> bad = all;
        if (iter % 2) bad.resize(dice() % (all.size() - 2 * archive::kUnit));
        else bad[2 * archive::kUnit + dice() % 148] ^= uint8_t(1 + dice() % 255);
        cut_ok = cut_ok && !holds_both(bad);
    }
    check(cut_ok, "a damaged folder is refused on Joshua Tree");

    // Repair, on the file of 3000-byte blocks from above.
    std::vector<uint8_t> saved;
    bool proven = true;  // every write is zeros, or a block of the text further on than the last
    auto repair = [&](const std::vector<uint8_t>& f) {
        saved.clear();
        size_t from = 0;
        return pith::repair_stream(
            [&](uint64_t at, uint8_t* to, size_t n) {
                pith::FromMemory in{f.data() + std::min<uint64_t>(at, f.size()), size_t(f.size() - std::min<uint64_t>(at, f.size()))};
                return in(to, n);
            },
            f.size(),
            [&](const uint8_t* p, size_t n) {
                saved.insert(saved.end(), p, p + n);
                if (std::all_of(p, p + n, [](uint8_t c) { return c == 0; })) return;
                while (from < text.size() && !(n <= text.size() - from && std::equal(p, p + n, text.begin() + ptrdiff_t(from)))) from += 3000;
                proven = proven && from < text.size();
                from += 3000;
            },
            1);
    };
    std::vector<size_t> heads;
    for (size_t p = 5; many[p] != 0; p += 13 + pith::mesh::get32(many.data() + p + 5)) heads.push_back(p);
    const size_t blocks = heads.size();
    pith::Repaired got = repair(many);
    check(got.whole == blocks && got.lost == 0 && saved == text, "repair gives back all of a whole file");
    bool payload_ok = true, check_ok = true, head_ok = true;
    for (size_t k : {size_t(0), size_t(7), blocks - 1}) {
        const auto start = ptrdiff_t(3000 * k), stop = ptrdiff_t(std::min<size_t>(3000 * (k + 1), text.size()));
        std::vector<uint8_t> bad = many, want = text;
        for (size_t i = 20; i < 24; i++) bad[heads[k] + i] ^= 0xFF;
        std::fill(want.begin() + start, want.begin() + stop, uint8_t(0));
        got = repair(bad);
        payload_ok = payload_ok && got.whole == blocks - 1 && got.lost == 1 && saved == want;
        bad = many;
        bad[heads[k] + 9] ^= 1;
        got = repair(bad);
        check_ok = check_ok && got.whole == blocks && got.lost == 0 && saved == text;
        want = text;
        want.erase(want.begin() + start, want.begin() + stop);
        for (size_t field : {0, 4, 8}) {  // the type, and the top of each length
            bad = many;
            bad[heads[k] + field] ^= 0x40;
            got = repair(bad);
            head_ok = head_ok && got.whole == blocks - 1 && got.lost == 1 && saved == want;
        }
    }
    check(payload_ok, "repair puts zeros for a broken block and gives back the rest");
    check(check_ok, "repair gives back a block when only its checksum is broken");
    check(head_ok, "repair finds the next block after a broken head");
    std::vector<uint8_t> hurt = many;
    std::fill(hurt.begin() + ptrdiff_t(heads[7]), hurt.begin() + ptrdiff_t(heads[7] + 13), uint8_t(0));
    check(repair(hurt).whole == blocks - 2, "repair leaves out a block that nothing can prove");
    hurt.assign(many.begin(), many.begin() + ptrdiff_t(heads[9] + 20));
    got = repair(hurt);
    check(got.whole == 9 && got.lost == 1 && saved == std::vector<uint8_t>(text.begin(), text.begin() + 27000), "repair gives back the start of a file cut short");
    for (int iter = 0; iter < 50; iter++) {
        hurt = many;
        hurt[rng() % hurt.size()] ^= uint8_t(1 << (rng() % 8));
        proven = proven && repair(hurt).whole + 1 >= blocks;
        for (int k = 0; k < 6; k++) hurt[rng() % hurt.size()] = uint8_t(rng());
        repair(hurt);
    }
    check(proven, "repair never gives out a wrong byte");
    // A packed file inside a packed file, with the outer head broken.
    std::vector<uint8_t> outer = pith::compress(three.data(), three.size());
    outer[5] ^= 0x40;
    check(repair(outer).whole == 0, "repair does not take a file inside for the file itself");

    // A packed file inside a packed file: only the outer one is opened.
    {
        auto gzip_of = [&](const std::vector<uint8_t>& plain) {
            std::vector<uint8_t> f = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3}, d = deflate_as(plain, 9);
            f.insert(f.end(), d.begin(), d.end());
            f.insert(f.end(), 8, uint8_t(1));
            return f;
        };
        for (const std::vector<uint8_t>& in : {gzip_of(gzip_file), gzip_of(zip_file), gzip_of(png_one)}) {
            const std::vector<uint8_t> seen = pith::compress(in.data(), in.size());
            check(pith::decompress(seen.data(), seen.size()) == in, "a packed file inside a packed file comes back");
        }
        pith::packed::Out blocks;
        blocks.byte(2), blocks.num(1), blocks.num(0), blocks.byte(0), blocks.num(0), blocks.byte(6), blocks.num(1000);
        blocks.b.resize(blocks.b.size() + 4000, 1);
        bool turned = false;
        try { pith::packed::close_file(blocks.b.data(), blocks.b.size(), std::vector<uint8_t>(), 1000); } catch (const std::exception&) { turned = true; }
        check(turned && pith::packed::kMostBlocks < (size_t(1) << 20), "a recipe's deflate blocks are counted");
    }

    // Opened files further in, as in a folder, and repair of them.
    {
        std::vector<uint8_t> mixed = page_text;
        for (const std::vector<uint8_t>* part : std::initializer_list<const std::vector<uint8_t>*>{&png_three, &zip_file, &png_four, &page_text})
            mixed.insert(mixed.end(), part->begin(), part->end());
        pith::FromMemory in{mixed.data(), mixed.size()};
        std::vector<uint8_t> seen;
        pith::pack_stream([&](uint8_t* to, size_t n) { return in(to, n); }, [&](const uint8_t* p, size_t n) { seen.insert(seen.end(), p, p + n); },
                          pith::kDefaultBlock, 0, nullptr, false, false, false, false, false, true);
        const std::vector<uint8_t> usual = pith::compress(mixed.data(), mixed.size());
        check(seen[4] == pith::kJpegVersion && seen[18] == pith::kPackedCode && seen.size() < usual.size(), "files inside a block are found and opened");
        check(pith::decompress(seen.data(), seen.size()) == mixed, "and put back byte for byte");
        std::vector<uint8_t> back;
        const pith::Repaired whole = pith::repair_stream(
            [&](uint64_t at, uint8_t* to, size_t n) {
                pith::FromMemory f{seen.data() + std::min<uint64_t>(at, seen.size()), size_t(seen.size() - std::min<uint64_t>(at, seen.size()))};
                return f(to, n);
            },
            seen.size(), [&](const uint8_t* p, size_t n) { back.insert(back.end(), p, p + n); }, 1);
        check(whole.lost == 0 && back == mixed, "repair opens an opened block too");
        // A recipe that asks for far more than the block holds is turned down.
        auto refused = [](const std::vector<uint8_t>& recipe, const std::vector<uint8_t>& data) {
            try { pith::packed::close_file(recipe.data(), recipe.size(), data, 1000); } catch (const std::exception&) { return true; }
            return false;
        };
        pith::packed::Out many_parts, big_part, many_pieces, inside;
        many_parts.byte(2), many_parts.num(1 << 20);
        for (int i = 0; i < 4000; i++) many_parts.byte(0);
        check(refused(many_parts.b, {}), "a recipe with too many parts is refused");
        big_part.byte(2), big_part.num(1), big_part.num(100000);
        big_part.b.resize(big_part.b.size() + 100000, 7);
        check(refused(big_part.b, {}), "a recipe that would unfold past its block is refused");
        inside.byte(1), inside.num(0), inside.num(0), inside.num(5000);
        for (int i = 0; i < 5000; i++) inside.byte(0);
        inside.byte(0x78), inside.byte(0x9c), inside.byte(0);
        many_pieces.byte(2), many_pieces.num(1), many_pieces.num(0), many_pieces.byte(1), many_pieces.num(0);
        many_pieces.bytes(inside.b.data(), inside.b.size()), many_pieces.num(0);
        check(refused(many_pieces.b, {}), "a PNG cut into too many chunks is refused");
    }

    // JPEG: coded anew, and the very same file comes back.
    {
        auto file_of = [](const char* name) {
            std::ifstream f(std::string("tests/jpeg/") + name, std::ios::binary);
            return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        };
        const std::vector<uint8_t> plain = file_of("plain.jpg"), progressive = file_of("progressive.jpg"), grey = file_of("grey.jpg");
        std::vector<uint8_t> album = page_text;
        for (const std::vector<uint8_t>* part : std::initializer_list<const std::vector<uint8_t>*>{&plain, &page_text, &progressive, &grey, &plain})
            album.insert(album.end(), part->begin(), part->end());
        for (const std::vector<uint8_t>* in : std::initializer_list<const std::vector<uint8_t>*>{&plain, &progressive, &grey}) {
            const std::string name = in == &plain ? "a JPEG" : in == &progressive ? "a progressive JPEG" : "a grey JPEG";
            const std::vector<uint8_t> seen = pith::compress(in->data(), in->size());
            check(in->size() > 1000 && seen[4] == pith::kJpegVersion && seen[18] == pith::kPhotoCode && seen.size() * 100 < in->size() * 90,
                  name + " comes out at least a tenth smaller");
            check(pith::decompress(seen.data(), seen.size()) == *in && seen == pith::compress(in->data(), in->size(), pith::kDefaultBlock, 8), name + " goes back byte for byte");
            // A damaged picture is still a file, and comes back as it was.
            bool back = true;
            for (size_t at = 2; at < in->size(); at += 1 + in->size() / 40) {
                std::vector<uint8_t> hurt = *in;
                hurt[at] ^= uint8_t(1 << (at % 8));
                if (at % 3 == 0) hurt.resize(at);
                const std::vector<uint8_t> kept = pith::compress(hurt.data(), hurt.size());
                back = back && pith::decompress(kept.data(), kept.size()) == hurt;
            }
            check(back, name + ", damaged before packing, comes back as it was");
            // A damaged recipe is refused, or gives no more than the block holds.
            std::vector<uint8_t> recipe, data, photo;
            const bool opened = pith::packed::open_file(in->data(), in->size(), recipe, data, photo);
            bool held = opened && data.empty() && !photo.empty();
            for (size_t at = 1; held && at < recipe.size(); at += 1 + recipe.size() / 300) {
                std::vector<uint8_t> hurt = recipe;
                hurt[at] ^= uint8_t(1 << (at % 8));
                try {
                    held = pith::packed::close_file(hurt.data(), hurt.size(), data, in->size(), photo.data(), photo.size()).size() <= in->size();
                } catch (const std::exception&) {}
            }
            check(held, name + ", with a damaged recipe, is turned down safely");
            for (size_t at = 0; held && at < photo.size(); at += 1 + photo.size() / 60) {
                std::vector<uint8_t> hurt = photo;
                hurt[at] ^= uint8_t(1 << (at % 8));
                try {
                    held = pith::packed::close_file(recipe.data(), recipe.size(), data, in->size(), hurt.data(), hurt.size()).size() <= in->size();
                } catch (const std::exception&) {}
            }
            check(held, name + ", with a damaged code, is turned down safely");
        }
        const std::vector<uint8_t> seen = pith::compress(album.data(), album.size());
        check(seen.size() < album.size() && pith::decompress(seen.data(), seen.size()) == album, "JPEGs among other bytes are found and put back");
        // A block never cuts a JPEG in two: it ends before it instead.
        {
            auto in_blocks = [&](int threads) {
                pith::FromMemory in{album.data(), album.size()};
                std::vector<uint8_t> out;
                pith::pack_stream([&](uint8_t* to, size_t n) { return in(to, n); }, [&](const uint8_t* p, size_t n) { out.insert(out.end(), p, p + n); },
                                  12000, threads, nullptr, false, false, false, false, false, true);
                return out;
            };
            const std::vector<uint8_t> cut = in_blocks(1);
            std::vector<std::pair<size_t, size_t>> where;  // of each JPEG in the album
            size_t from = page_text.size();
            for (const std::vector<uint8_t>* part : std::initializer_list<const std::vector<uint8_t>*>{&plain, &page_text, &progressive, &grey, &plain}) {
                if (part != &page_text) where.push_back({from, from + part->size()});
                from += part->size();
            }
            size_t done = 0, split = 0, photo_blocks = 0;
            auto number = [&](size_t at) { return size_t(cut[at]) | size_t(cut[at + 1]) << 8 | size_t(cut[at + 2]) << 16 | size_t(cut[at + 3]) << 24; };
            for (size_t at = 5; at + 9 <= cut.size() && cut[at];) {
                done += number(at + 1);
                for (const auto& jpg : where) split += done > jpg.first && done < jpg.second;
                if (cut[at] == 1) photo_blocks += cut[at + 13] == pith::kPhotoCode, at += 13 + number(at + 5);
                else at += 9 + number(at + 1);
            }
            check(cut == in_blocks(8) && pith::decompress(cut.data(), cut.size()) == album, "blocks that end before a JPEG come back");
            check(done == album.size() && split == 0 && photo_blocks >= 2, "no JPEG is cut in two by a block");
        }
        // A header that claims a huge picture is not believed.
        std::vector<uint8_t> huge = plain;
        for (size_t at = 2; at + 9 < huge.size(); at++)
            if (huge[at] == 0xFF && huge[at + 1] == 0xC0) {
                huge[at + 5] = huge[at + 6] = huge[at + 7] = huge[at + 8] = 0xFF;
                break;
            }
        pith::jpeg::Picture pic;
        check(huge != plain && !pith::jpeg::read_headers(huge.data(), huge.size(), pic, pith::jpeg::kMostBlocks), "a JPEG claiming to be enormous is left alone");
    }

    // A packed folder read in any order, as the mounted one is.
    {
        const std::filesystem::path at = std::filesystem::temp_directory_path() / ("pith-test-" + std::to_string(std::random_device{}()));
        const std::string file = at.string() + ".pith";
        bool names = false, bytes = false, refused = false;
        try {
            std::filesystem::create_directories(at / "in");
            std::vector<uint8_t> big(300000);
            for (uint8_t& b : big) b = uint8_t(rng());
            const std::string small = "start in the middle\n";
            std::ofstream(at / "in" / "small.txt", std::ios::binary) << small;
            std::ofstream(at / "big.bin", std::ios::binary).write(reinterpret_cast<const char*>(big.data()), std::streamsize(big.size()));
            {
                FolderInput in(at.string(), file, nullptr);
                Output out(file, "-");
                pith::pack_stream([&](uint8_t* to, size_t n) { return in.read(to, n); },
                                  [&](const uint8_t* p, size_t n) { out.write(p, n); }, 65536);
                out.finish();
            }
            Mounted folder(file, 1);
            names = folder.entries.size() == 4 && folder.entries.at("/").type == '5' && folder.entries.at("/in").type == '5' &&
                    folder.entries.at("/in/small.txt").size == small.size() && folder.entries.at("/big.bin").size == big.size();
            // Backwards, across blocks, so that more are needed than are kept open.
            bytes = true;
            std::vector<uint8_t> got(100000);
            for (size_t from : {250000, 130000, 0, 299999, 65000}) {
                const size_t n = folder.read(folder.entries.at("/big.bin"), from, got.data(), got.size());
                bytes = bytes && n == std::min(got.size(), big.size() - from) && std::equal(got.begin(), got.begin() + ptrdiff_t(n), big.begin() + ptrdiff_t(from));
            }
            const size_t n = folder.read(folder.entries.at("/in/small.txt"), 0, got.data(), got.size());
            bytes = bytes && std::string(got.begin(), got.begin() + ptrdiff_t(n)) == small &&
                    folder.read(folder.entries.at("/big.bin"), big.size(), got.data(), got.size()) == 0;
            std::filesystem::resize_file(file, std::filesystem::file_size(file) / 2);
            try {
                Mounted cut(file, 1);
            } catch (const std::runtime_error&) {
                refused = true;
            }
        } catch (const std::exception& e) {
            printf("%s\n", e.what());
        }
        std::error_code ec;
        std::filesystem::remove_all(at, ec);
        std::filesystem::remove(file, ec);
        check(names, "a packed folder lists its names where it is");
        check(bytes, "and any part of any file in it can be read, in any order");
        check(refused, "one cut short is refused");
    }

    printf("%s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
