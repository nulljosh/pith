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

#include <cerrno>
#include <sys/types.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/xattr.h>
#endif

using Bytes = std::vector<uint8_t>;

// A name to print: control characters become ?, so it cannot send commands to
// the terminal.
inline std::string printable(std::string s) {
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7F) s[i] = '?';
        else if (c == 0xC2 && i + 1 < s.size() && (unsigned char)s[i + 1] < 0xA0) s.replace(i, 2, "?");
    }
    return s;
}

// A Mac marks what comes from the internet, and checks an app with that mark
// before it first runs. What is unpacked from a marked file gets the same mark.
class Download {
    std::string mark;

public:
    explicit Download(const std::string& from) {
#ifdef __APPLE__
        char b[1024];
        const ssize_t n = from == "-" ? 0 : getxattr(from.c_str(), "com.apple.quarantine", b, sizeof b, 0, 0);
        if (n > 0) mark.assign(b, size_t(n));
#else
        (void)from;
#endif
    }
    void put(const std::string& path) const {
#ifdef __APPLE__
        if (mark.empty() || setxattr(path.c_str(), "com.apple.quarantine", mark.data(), mark.size(), 0, XATTR_NOFOLLOW) == 0) return;
        // An app in a sandbox may not set the mark, but the system has already put one on all it writes.
        if (getxattr(path.c_str(), "com.apple.quarantine", nullptr, 0, 0, XATTR_NOFOLLOW) <= 0)
            throw std::runtime_error("cannot mark " + path + " as a download");
#else
        (void)path;
#endif
    }
};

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
    size_t read_at(uint64_t at, uint8_t* to, size_t n) {
        if (fseeko(f, off_t(at), SEEK_SET) != 0) throw std::runtime_error("cannot read " + path);
        return read(to, n);
    }
    void rewind() {
        if (fseeko(f, 0, SEEK_SET) != 0) throw std::runtime_error("cannot read " + path);
        count = 0;
    }
};

// Gives a finished file its name, but never one that something else took while
// we worked. A second name for it is the one step that fails if there is a file.
inline void land(const std::filesystem::path& part, const std::filesystem::path& target) {
    if (link(part.c_str(), target.c_str()) == 0) {
        unlink(part.c_str());
        return;
    }
    std::error_code ec;  // some disks have no second names
    if (errno == EEXIST || std::filesystem::exists(std::filesystem::symlink_status(target, ec)))
        throw std::runtime_error(target.string() + " is already there");
    std::filesystem::rename(part, target);
}

// Is there room for n bytes where `target` goes? A small file can hold a very big one.
inline void need_room(const std::filesystem::path& target, uint64_t n) {
    std::error_code ec;
    const std::filesystem::path in = target.has_parent_path() ? target.parent_path() : std::filesystem::path(".");
    const std::filesystem::space_info disk = std::filesystem::space(in, ec);
    if (!ec && n > disk.available) throw std::runtime_error("it needs " + std::to_string(n / 1000000) + " MB and the disk has " + std::to_string(disk.available / 1000000) + " MB free");
}

// Writes next to the target first. finish() moves it into place, so a run that
// fails leaves whatever was there before. "-" is stdout.
class Output {
    FILE* f = nullptr;
    std::string path;
    std::filesystem::path target, part;  // part is empty if we write straight to the target
    std::filesystem::file_status old;
    bool fresh;  // the name was free when it was picked, and nothing may be written over

    void check(bool ok) const {
        if (!ok) throw std::runtime_error("cannot finish writing " + path);
    }

public:
    uint64_t count = 0;
    // `from` is the file being read, which must not be cut short under us.
    Output(const std::string& p, const std::string& from, bool must_be_new = false) : path(p), target(p), fresh(must_be_new) {
        namespace fs = std::filesystem;
        if (path == "-") {
            f = stdout;
            return;
        }
        std::error_code ec;
        if (fresh && fs::exists(fs::symlink_status(target, ec))) throw std::runtime_error(path + " is already there");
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
        if (fresh) throw std::runtime_error("cannot write " + path);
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
    // `download` is where it was unpacked from, if it was.
    void finish(const Download* download = nullptr) {
        FILE* done = f;
        check(fflush(f) == 0);
        if (f != stdout) {
            f = nullptr;
            check(fclose(done) == 0);
        }
        if (part.empty()) return;
        if (download) download->put(part.string());
        if (!fresh && std::filesystem::exists(old)) {
            std::filesystem::permissions(part, old.permissions());
            std::filesystem::rename(part, target);
        } else {
            land(part, target);
        }
        part.clear();
    }
};
