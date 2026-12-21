// pith: a middle-out block compressor.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include <zlib.h>

#include "codec.hpp"

using Bytes = std::vector<uint8_t>;

static Bytes read_all(const char* path) {
    FILE* f = strcmp(path, "-") == 0 ? stdin : fopen(path, "rb");
    if (!f) throw std::runtime_error(std::string("cannot open ") + path);
    Bytes data;
    uint8_t buf[1 << 16];
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) data.insert(data.end(), buf, buf + got);
    bool bad = ferror(f);
    if (f != stdin) fclose(f);
    if (bad) throw std::runtime_error(std::string("cannot read ") + path);
    return data;
}

static void write_to(FILE* f, const char* path, const Bytes& data) {
    bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    if (f != stdout) ok = fclose(f) == 0 && ok;
    if (!ok) throw std::runtime_error(std::string("cannot finish writing ") + path);
}

// Write next to the target first and move it into place at the end, so a
// write that fails leaves whatever was there before.
static void write_all(const char* path, const Bytes& data) {
    namespace fs = std::filesystem;
    if (strcmp(path, "-") == 0) return write_to(stdout, path, data);
    std::error_code ec;
    fs::path target = path;
    fs::file_status old = fs::status(target, ec);
    if (fs::exists(old)) target = fs::canonical(target, ec);  // follow links
    if (!ec && (!fs::exists(old) || fs::is_regular_file(old))) {
        fs::path part = target;
        part += ".part" + std::to_string(std::random_device{}());
        if (FILE* f = fopen(part.string().c_str(), "wbx")) {
            try {
                write_to(f, path, data);
                if (fs::exists(old)) fs::permissions(part, old.permissions());
                fs::rename(part, target);
            } catch (...) {
                fs::remove(part, ec);
                throw;
            }
            return;
        }
    }
    FILE* f = fopen(path, "wb");  // a device, or a folder we cannot add to
    if (!f) throw std::runtime_error(std::string("cannot write ") + path);
    write_to(f, path, data);
}

static double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static int bench(int argc, char** argv, size_t block, int threads) {
    printf("%-16s %10s %10s %7s %7s %8s %8s %8s\n", "file", "bytes", "pith", "ratio", "gzip",
           "pack s", "unpack s", "gzip s");
    for (int i = 0; i < argc; i++) {
        Bytes in = read_all(argv[i]);
        if (in.empty()) continue;
        double t0 = now();
        Bytes packed = pith::compress(in.data(), in.size(), block, threads);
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

static int usage() {
    fprintf(stderr,
            "usage: pith c [options] <in> <out>   compress\n"
            "       pith d [options] <in> <out>   decompress\n"
            "       pith bench [options] <files>  compare against gzip -6\n"
            "options: -b <MiB>  block size, 1 to 64 (default 4)\n"
            "         -t <n>    threads, 1 to 256 (default one per core)\n"
            "Use - for stdin or stdout.\n");
    return 2;
}

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::string cmd = argv[1];
    size_t block = pith::kDefaultBlock;
    int threads = 0;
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
        } else {
            return usage();
        }
    }
    try {
        if (cmd == "bench" && a < argc) return bench(argc - a, argv + a, block, threads);
        if (argc - a != 2) return usage();
        Bytes in = read_all(argv[a]);
        if (cmd == "c") write_all(argv[a + 1], pith::compress(in.data(), in.size(), block, threads));
        else if (cmd == "d") write_all(argv[a + 1], pith::decompress(in.data(), in.size(), threads));
        else return usage();
    } catch (const std::exception& e) {
        fprintf(stderr, "pith: %s\n", e.what());
        return 1;
    }
    return 0;
}
