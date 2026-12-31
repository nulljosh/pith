// pith on Joshua Tree (the Pi): pith c IN OUT, pith d IN OUT.
// Several files as one: pith c IN IN ... OUT, and pith d IN puts each of them
// back under its own name. pith l IN lists what is in there with a number for
// each file, and pith d IN NUMBER OUT takes out just that one. A file named with
// its folder, SUB/A.TXT, keeps it, and goes back into that folder. pith does not
// make folders here, so a file whose folder is missing is named and left out.
//
// A file is read and written whole, so it can be up to 6 MB, the kernel's
// limit, and so can several together. There is no -s: the small mode needs
// 340 MB.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A JPEG is read here but not packed anew: a photo needs more memory than an
// app has, and one that cannot be taken apart would stop the program.
#define PITH_NO_JPEG_PACKING
#include "archive.hpp"
#include "codec.hpp"
extern "C" {
#include "jtsys.h"
}

const size_t kMostFile = 6 * 1024 * 1024;

static void stop(const char* why) {
    printf("pith: %s\n", why);
    exit(1);
}

// There is no unwinding here. Whatever the codec throws is the end.
extern "C" {
static unsigned char thrown[128] __attribute__((aligned(16)));
void* __cxa_allocate_exception(size_t) { return thrown; }
void __cxa_throw(void* e, void*, void (*)(void*)) { stop(static_cast<std::exception*>(e)->what()); __builtin_trap(); }
void* __cxa_begin_catch(void* e) { return e; }
void __cxa_end_catch() {}
void __cxa_rethrow() { __builtin_trap(); }
int __gxx_personality_v0(...) { return 0; }
void _Unwind_Resume(void*) { __builtin_trap(); }
// What the compiler names to describe a class that is thrown.
void* _ZTVN10__cxxabiv117__class_type_infoE[4];
void* _ZTVN10__cxxabiv120__si_class_type_infoE[4];
}
namespace std {
[[noreturn]] void terminate() noexcept { __builtin_trap(); }
}

void* operator new(size_t n) {
    void* p = malloc(n ? n : 1);
    if (!p) stop("out of memory");
    return p;
}
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }

static void need_free(const char* name) {
    const int there = jt_open(name, JT_O_RDONLY);
    if (there >= 0) jt_close(there);
    // open refuses a file too big for it, so only "no such file" means it is not there.
    if (there != -ENOENT) stop(there >= 0 || there == -EINVAL ? "that output file is already there" : "cannot use that output path");
}

// Reads a whole file into `in`, which has room for the biggest.
static int load(const char* name, uint8_t* in) {
    int n = jt_readfile(name, in, kMostFile);
    if (n < 0) n = 0;
    // readfile says "not found" for an empty file too, so ask open.
    if (n == 0) {
        const int fd = jt_open(name, JT_O_RDONLY);
        if (fd < 0) stop("cannot open the input file");
        uint8_t one;
        if (jt_read(fd, &one, 1) > 0) stop("cannot read the input file");
        jt_close(fd);
    }
    uint8_t more;
    // readfile stops at its limit, or at a card error, without saying so.
    if (jt_readat(name, unsigned(n), &more, 1) > 0) stop(size_t(n) == kMostFile ? "the input is over 6 MB" : "cannot read all of the input");
    return n;
}

static void save(const char* name, const uint8_t* p, size_t n) {
    const long wrote = jt_writefile(name, p, unsigned(n));
    if (wrote != long(n)) stop(n > kMostFile ? "the output is over 6 MB" : "cannot write the output file");
}

// Puts several files together in `all`, one at a time by way of `in`.
static void gather(int count, char** names, uint8_t* in, std::vector<uint8_t>& all) {
    all.reserve(kMostFile);
    archive::begin(all);
    for (int i = 0; i < count; i++) {
        if (!archive::nested(names[i]) || strlen(names[i]) > archive::kMostName) stop("several files as one: name each like A.TXT or SUB/A.TXT, in 94 letters or fewer");
        for (int k = 0; k < i; k++)
            if (archive::same(names[i], names[k])) stop("the same file is there twice");
        const size_t n = size_t(load(names[i], in));
        archive::folders(all, names, i);
        // Its header and padding, and the end, take up to five units.
        if (all.size() + n + 5 * archive::kUnit > kMostFile) stop("the files come to over 6 MB together");
        archive::put(all, names[i], in, n);
    }
    archive::end(all);
}

static void need_folder(const std::vector<uint8_t>& all) {
    if (!archive::Reader::starts(all.data(), all.size())) stop("that holds a single file: use pith d IN OUT");
}

// Shows every file, with its number.
static void list(const std::vector<uint8_t>& all) {
    need_folder(all);
    archive::Entry e;
    unsigned long at = 0;
    for (archive::Reader files(all.data(), all.size(), true); files.next(e);) printf("%lu  %s: %lu bytes\n", ++at, e.name, (unsigned long)e.size);
}

// Writes out one file, by its number in the list. A number is easy to type
// when a name has spaces in it.
static void pick(const std::vector<uint8_t>& all, const char* number, const char* to) {
    need_folder(all);
    unsigned long want = 0;
    const char* c = number;
    for (; *c >= '0' && *c <= '9' && want < 100000; c++) want = want * 10 + (unsigned long)(*c - '0');
    if (*c || want == 0) stop("which file? give its number from pith l IN");
    archive::Entry e;
    for (archive::Reader files(all.data(), all.size(), true); files.next(e);) {
        if (--want) continue;
        save(to, e.data, e.size);
        printf("%s: %lu bytes\n", e.name, (unsigned long)e.size);
        return;
    }
    stop("there is no file with that number");
}

// Writes out every file, once all the names are known to be good and free.
static void scatter(const std::vector<uint8_t>& all) {
    need_folder(all);
    archive::Entry e;
    for (archive::Reader look(all.data(), all.size(), true); look.next(e);) need_free(e.name);
    unsigned long at = 0;
    bool missed = false;
    for (archive::Reader files(all.data(), all.size(), true); files.next(e);) {
        at++;
        need_free(e.name);  // the same name may be in there twice
        if (archive::plain(e.name)) {
            save(e.name, e.data, e.size);
        } else if (jt_writefile(e.name, e.data, unsigned(e.size)) != long(e.size)) {
            // Most likely its folder is not there. The other files can still come out.
            printf("%lu  %s: not written\n", at, e.name);
            missed = true;
            continue;
        }
        printf("%s: %lu bytes\n", e.name, (unsigned long)e.size);
    }
    if (missed) stop("some files were not written. Is their folder there? Take each out with pith d IN NUMBER OUT");
}

static int run(int argc, char** argv) {
    const bool pack = argc >= 3 && strcmp(argv[0], "c") == 0;
    const bool show = argc == 2 && strcmp(argv[0], "l") == 0;
    if (!pack && !show && (argc < 2 || argc > 4 || strcmp(argv[0], "d") != 0)) stop("use: pith c IN OUT, or pith d IN OUT. Several files: pith c IN IN OUT, then pith d IN. One of them: pith l IN, then pith d IN NUMBER OUT");
    if (argc > 2) need_free(argv[argc - 1]);

    uint8_t* in = static_cast<uint8_t*>(operator new(kMostFile));
    std::vector<uint8_t> all;
    int n;
    if (pack && argc > 3) {
        gather(argc - 2, argv + 1, in, all);
        operator delete(in);
        in = all.data(), n = int(all.size());
    } else {
        n = load(argv[1], in);
    }

    std::vector<uint8_t> out;
    if (pack) {
        out = pith::compress(in, size_t(n), size_t(2) << 20, 1);  // small blocks: an app's memory is 128 MB
    } else {
        // -s blocks can be in any version from 12 on: look at each block.
        if (n > 5 && memcmp(in, "PITH", 4) == 0) {
            pith::FromMemory at{in + 5, size_t(n) - 5};
            auto next = [&](uint8_t* to, size_t k) { return at(to, k); };
            for (pith::BlockHead h = pith::BlockHead::from(next); h.type != 0; h = pith::BlockHead::from(next)) {
                if (h.type == 1 && at.left && (at.p[0] & 7) == pith::Shape::kDeep) stop("packed with -s, which needs more memory than an app has");
                const size_t skip = h.len < at.left ? h.len : at.left;
                at.p += skip, at.left -= skip;
            }
        }
        pith::FromMemory from{in, size_t(n)};
        const uint64_t size = pith::unpacked_size([&](uint8_t* to, size_t k) { return from(to, k); },
                                                  [&](size_t k) { from.p += k < from.left ? k : from.left, from.left -= k < from.left ? k : from.left; });
        if (size > kMostFile) stop("it unpacks to over 6 MB");
        out = pith::decompress(in, size_t(n), 1);
    }
    if (argc == 2 || (!pack && argc == 4)) {
        if (show) list(out);
        else if (argc == 4) pick(out, argv[2], argv[3]);
        else scatter(out);
        return 0;
    }
    save(argv[argc - 1], out.data(), out.size());
    printf("%d -> %lu bytes\n", n, (unsigned long)out.size());
    return 0;
}

static char line[256];
static char* words[128];  // as many as fit in the line

extern "C" __attribute__((section(".text.start"), used)) void _start() {
    int n = jt_args(line, sizeof line - 1), argc = 0;
    if (n < 0) n = 0;
    if (n >= int(sizeof line) - 1) stop("that line is too long");  // its last name may be cut short
    line[n] = 0;
    for (char* p = line; *p && argc < 128;) {
        while (*p == ' ') p++;
        if (!*p) break;
        words[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = 0;
    }
    exit(run(argc, words));
}
