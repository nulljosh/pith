// Reading and writing whole files, shared by the command line and the
// terminal screen. Every failure is an exception, never a short file.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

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

inline void write_to(FILE* f, const char* path, const Bytes& data) {
    bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    if (f != stdout) ok = fclose(f) == 0 && ok;
    if (!ok) throw std::runtime_error(std::string("cannot finish writing ") + path);
}

// Write next to the target first and move it into place at the end, so a
// write that fails leaves whatever was there before.
inline void write_all(const char* path, const Bytes& data) {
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
