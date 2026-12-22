// Reading and writing files, shared by the command line, the terminal screen
// and the Mac app. Every failure is an exception, never a short file.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <sys/types.h>

using Bytes = std::vector<uint8_t>;

inline Bytes read_all(const char* path) {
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

// Reads a file, or stdin for "-", a piece at a time.
class Input {
    FILE* f;
    std::string path;

public:
    uint64_t count = 0;  // bytes read so far
    explicit Input(const std::string& p) : f(p == "-" ? stdin : fopen(p.c_str(), "rb")), path(p) {
        if (!f) throw std::runtime_error("cannot open " + path);
    }
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    ~Input() {
        if (f != stdin) fclose(f);
    }
    // Fills all n unless the file ends first.
    size_t read(uint8_t* to, size_t n) {
        size_t got = fread(to, 1, n, f);
        if (got < n && ferror(f)) throw std::runtime_error("cannot read " + path);
        count += got;
        return got;
    }
    void skip(size_t n) {
        if (fseeko(f, off_t(n), SEEK_CUR) != 0) throw std::runtime_error("cannot read " + path);
    }
    void rewind() {
        if (fseeko(f, 0, SEEK_SET) != 0) throw std::runtime_error("cannot read " + path);
        count = 0;
    }
};

// Writes next to the target first. finish() moves it into place, so a run that
// fails leaves whatever was there before. "-" is stdout.
class Output {
    FILE* f = nullptr;
    std::string path;
    std::filesystem::path target, part;  // part is empty if we write straight to the target
    std::filesystem::file_status old;

    void check(bool ok) const {
        if (!ok) throw std::runtime_error("cannot finish writing " + path);
    }

public:
    uint64_t count = 0;
    // `from` is the file being read, which must not be cut short under us.
    Output(const std::string& p, const std::string& from) : path(p), target(p) {
        namespace fs = std::filesystem;
        if (path == "-") {
            f = stdout;
            return;
        }
        std::error_code ec;
        old = fs::status(target, ec);
        ec.clear();  // a target that is not there yet is no error
        if (fs::exists(old)) target = fs::canonical(target, ec);  // follow links
        if (!ec && (!fs::exists(old) || fs::is_regular_file(old))) {
            part = target;
            part += ".part" + std::to_string(std::random_device{}());
            f = fopen(part.string().c_str(), "wbx");
            if (f) return;
            part.clear();
        }
        // A device, or a folder we cannot add to.
        if (from != "-" && fs::equivalent(from, target, ec) && fs::is_regular_file(old))
            throw std::runtime_error("cannot write over " + path + " while reading it");
        f = fopen(path.c_str(), "wb");
        if (!f) throw std::runtime_error("cannot write " + path);
    }
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;
    ~Output() {
        if (f && f != stdout) fclose(f);
        std::error_code ec;
        if (!part.empty()) std::filesystem::remove(part, ec);
    }
    void write(const uint8_t* p, size_t n) {
        check(n == 0 || fwrite(p, 1, n, f) == n);
        count += n;
    }
    void finish() {
        FILE* done = f;
        check(fflush(f) == 0);
        if (f != stdout) {
            f = nullptr;
            check(fclose(done) == 0);
        }
        if (part.empty()) return;
        if (std::filesystem::exists(old)) std::filesystem::permissions(part, old.permissions());
        std::filesystem::rename(part, target);
        part.clear();
    }
};
