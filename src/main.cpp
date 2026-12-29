// pith: a middle-out block compressor.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <zlib.h>

#include "codec.hpp"
#include "files.hpp"
#include "folder.hpp"
#include "repair.hpp"
#include "look.hpp"
#include "tui.hpp"

static double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static int bench(int argc, char** argv, size_t block, int threads, bool small) {
    printf("%-16s %10s %10s %7s %7s %8s %8s %8s\n", "file", "bytes", "pith", "ratio", "gzip",
           "pack s", "unpack s", "gzip s");
    for (int i = 0; i < argc; i++) {
        Bytes in = read_all(argv[i]);
        if (in.empty()) continue;
        double t0 = now();
        Bytes packed = pith::compress(in.data(), in.size(), block, threads, nullptr, small);
        double t1 = now();
        Bytes back = pith::decompress(packed.data(), packed.size(), threads);
        double t2 = now();
        if (back != in) {
            fprintf(stderr, "pith: round trip failed on %s\n", argv[i]);
            return 1;
        }
        uLongf zlen = compressBound(in.size());
        Bytes z(zlen);
        double t3 = now();
        compress2(z.data(), &zlen, in.data(), in.size(), 6);
        double t4 = now();
        double r = double(in.size()) / packed.size(), rz = double(in.size()) / zlen;
        const char* name = strrchr(argv[i], '/');
        printf("%-16s %10zu %10zu %7.3f %7.3f %8.3f %8.3f %8.3f\n", name ? name + 1 : argv[i],
               in.size(), packed.size(), r, rz, t1 - t0, t2 - t1, t4 - t3);
    }
    return 0;
}

static const char kRelease[] = "20.1.0";  // the same as in mac/Info.plist and docs/pith.1
// Never over a file that is there: it may be the damaged one, or a better copy.
static int repair(const std::string& from, const std::string& to, int threads) {
    if (from == "-") throw std::runtime_error("repair needs a file, not a pipe");
    Input in(from);
    Output out(to, from, true);
    const pith::Repaired got = pith::repair_stream([&](uint64_t at, uint8_t* p, size_t n) { return in.read_at(at, p, n); },
                                                   std::filesystem::file_size(from),
                                                   [&](const uint8_t* p, size_t n) { out.write(p, n); }, threads);
    if (got.whole == 0 && got.lost > 0) throw std::runtime_error("no block in this file is still whole");
    const Download download(from);
    out.finish(&download);
    fprintf(stderr, "pith: blocks given back: %zu, damaged places: %zu\n", got.whole, got.lost);
    return got.lost > 0 ? 1 : 0;
}

// The names in a packed folder: all of them, or what is right inside `folder`.
static int ls(const char* path, const char* folder, int threads) {
    std::string want = folder ? folder : "";
    if (!want.empty() && want.back() == '/') want.pop_back();
    const std::string inside = want + "/";
    bool found = !folder, file = false;
    std::vector<std::string> names;
    look(path, threads,
         [&](const std::string& name, char type, uint64_t) {
             if (!folder) names.push_back(name);
             else if (name == inside) found = true;
             else if (name == want) file = type != '5';
             else if (name.compare(0, inside.size(), inside) == 0 && name.find('/', inside.size()) >= name.size() - 1) names.push_back(name);
             return false;
         },
         [](const uint8_t*, size_t) {});
    if (file) throw std::runtime_error(want + " is not a folder");
    if (!found) throw std::runtime_error(want + " is not in there");
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) printf("%s\n", printable(name).c_str());
    if (fflush(stdout) != 0) throw std::runtime_error("cannot finish writing -");
    return 0;
}

// One file from a packed folder, to stdout.
static int cat(const char* path, const std::string& want, int threads) {
    Output out("-", path);
    const bool found = look(path, threads,
                            [&](const std::string& name, char type, uint64_t) {
                                if (name != want && name != want + "/") return false;
                                if (type != '0' && type != '\0') throw std::runtime_error(want + " is not a file");
                                return true;
                            },
                            [&](const uint8_t* p, size_t n) { out.write(p, n); });
    if (!found) throw std::runtime_error(want + " is not in there");
    out.finish();
    return 0;
}


static int usage(FILE* to = stderr) {
    fprintf(to,
            "usage: pith                          browse, pack and unpack on screen\n"
            "       pith tui [folder]             the same, starting in a folder\n"
            "       pith c [options] <in> <out>   compress a file or a folder\n"
            "       pith d [options] <in> <out>   decompress\n"
            "       pith r [options] <in> <out>   save what is whole in a damaged file\n"
            "       pith ls [options] <in> [folder]  list a packed folder, or one folder in it\n"
            "       pith cat [options] <in> <name>  print one file from a packed folder\n"
            "       pith bench [options] <files>  compare against gzip -6\n"
            "options: -b <MiB>  block size, 1 to 64 (default 16)\n"
            "         -s        smallest file, about ten times slower\n"
            "         -t <n>    threads, 1 to 256 (default one per core)\n"
            "Use - for stdin or stdout. pith --version says which release this is.\n");
    return to == stderr ? 2 : 0;
}

int main(int argc, char** argv) {
    if (argc < 2 && tui::possible()) return tui::run(".");
    if (argc < 2) return usage();
    std::string cmd = argv[1];
    if (cmd == "--help" || cmd == "-h") return usage(stdout);
    if (cmd == "--version") {
        printf("pith %s\n", kRelease);
        return 0;
    }
    if (cmd == "tui" && argc <= 3) {
        if (tui::possible()) return tui::run(argc == 3 ? argv[2] : ".");
        fprintf(stderr, "pith: the screen needs a terminal\n");
        return 1;
    }
    size_t block = pith::kDefaultBlock;
    int threads = 0;
    bool small = false;
    int a = 2;
    for (; a < argc && argv[a][0] == '-' && argv[a][1]; a++) {
        if (strcmp(argv[a], "-b") == 0 && a + 1 < argc) {
            long mib = atol(argv[++a]);
            if (mib < 1 || mib > 64) return usage();
            block = size_t(mib) << 20;
        } else if (strcmp(argv[a], "-t") == 0 && a + 1 < argc) {
            long t = atol(argv[++a]);
            if (t < 1 || t > 256) return usage();
            threads = int(t);
        } else if (strcmp(argv[a], "-s") == 0) {
            small = true;
        } else {
            return usage();
        }
    }
    try {
        if (cmd == "bench" && a < argc) return bench(argc - a, argv + a, block, threads, small);
        if (cmd == "ls" && (argc - a == 1 || argc - a == 2)) return ls(argv[a], argc - a == 2 ? argv[a + 1] : nullptr, threads);
        if (cmd == "cat" && argc - a == 2) return cat(argv[a], argv[a + 1], threads);
        if (argc - a != 2) return usage();
        if (cmd == "r") return repair(argv[a], argv[a + 1], threads);
        if (cmd != "c" && cmd != "d") return usage();
        if (cmd == "c") {
            Source in(argv[a], argv[a + 1]);
            Output out(argv[a + 1], argv[a]);
            pith::pack_stream([&](uint8_t* to, size_t n) { return in.read(to, n); },
                              [&](const uint8_t* from, size_t n) { out.write(from, n); }, block, threads, nullptr, small, in.meshes_inside(), in.sounds_inside(), in.pictures_inside(), in.films_inside(), in.packs_inside());
            out.finish();
            for (const std::string& name : in.left_out()) fprintf(stderr, "pith: left out %s, which is not a file, a folder or a link\n", printable(name).c_str());
        } else {
            Input in(argv[a]);
            Sink out(argv[a + 1], argv[a]);
            pith::unpack_stream([&](uint8_t* to, size_t n) { return in.read(to, n); },
                                [&](const uint8_t* from, size_t n) { out.write(from, n); }, threads);
            out.finish();
            if (out.unkept()) fprintf(stderr, "pith: this disk did not keep every mode and time\n");
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "pith: %s\n", printable(e.what()).c_str());
        return 1;
    }
    return 0;
}
