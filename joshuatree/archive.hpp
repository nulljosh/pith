// Several files in one .pith file, on Joshua Tree.
//
// It is the same tar stream that src/folder.hpp makes, so `pith d` on any other
// machine opens it as a folder. That code needs more of the C++ library than
// Joshua Tree has. This does not. It packs the files it is given, with the
// folders they are in. A folder with folders in it can be read if the caller
// asks for that. One with links in it is refused.
#pragma once
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace archive {

const size_t kUnit = 512;       // a tar file is made of these
const size_t kMostName = 94;    // a header holds 100, with "files/" in front
const char kMark[] = "23 comment=pith folder\n";

inline size_t padding(uint64_t n) { return size_t((kUnit - n % kUnit) % kUnit); }

// Can this be the name of a file in the folder, and not a way out of it?
inline bool plain(const char* name) {
    const size_t n = strlen(name);
    if (n == 0 || n > kMostName || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    for (size_t i = 0; i < n; i++)
        if (name[i] == '/' || name[i] == '\\' || uint8_t(name[i]) < 32 || name[i] == 127) return false;
    return true;
}

// The same for a file that may be in folders inside the folder: A/B/C.TXT.
inline bool nested(const char* name) {
    char one[kMostName + 1];
    for (size_t n = 0;; name++) {
        if (*name && *name != '/') {
            if (n == kMostName) return false;
            one[n++] = *name;
            continue;
        }
        one[n] = 0;
        if (!plain(one)) return false;
        if (!*name) return true;
        n = 0;
    }
}

// Many disks see no difference between capitals and small letters. This looks at
// the first `most` letters.
inline bool same(const char* a, const char* b, size_t most = size_t(-1)) {
    auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    while (most && *a && low(*a) == low(*b)) a++, b++, most--;
    return most == 0 || low(*a) == low(*b);
}

// There is no clock to ask here, so every date is 0.
inline void header(std::vector<uint8_t>& out, const char* folder, const char* name, char type, uint64_t size, unsigned mode) {
    uint8_t h[kUnit] = {0};
    auto octal = [&](size_t at, int digits, uint64_t v) {
        for (int i = digits - 1; i >= 0; i--, v >>= 3) h[at + size_t(i)] = uint8_t('0' + (v & 7));
    };
    memcpy(h, folder, strlen(folder));
    memcpy(h + strlen(folder), name, strlen(name));
    octal(100, 7, mode);
    octal(108, 7, 0);
    octal(116, 7, 0);
    octal(124, 11, size);
    octal(136, 11, 0);
    h[156] = uint8_t(type);
    memcpy(h + 257, "ustar\0" "00", 8);
    unsigned sum = 8 * ' ';
    for (uint8_t c : h) sum += c;
    octal(148, 6, sum);
    h[155] = ' ';
    out.insert(out.end(), h, h + kUnit);
}

inline void body(std::vector<uint8_t>& out, const uint8_t* p, size_t n) {
    out.insert(out.end(), p, p + n);
    out.insert(out.end(), padding(n), uint8_t(0));
}

// The start, then each file, then the end. Names must be nested(), and no longer
// than kMostName. A file in folders needs folders() before it.
inline void begin(std::vector<uint8_t>& out) {
    header(out, "", "pax_header", 'g', sizeof kMark - 1, 0644);
    body(out, reinterpret_cast<const uint8_t*>(kMark), sizeof kMark - 1);
}
// The folders that file number `at` is in, the outer one first. Each is listed
// once, so one that an earlier file is in too is there already.
inline void folders(std::vector<uint8_t>& out, const char* const* names, int at) {
    char one[kMostName + 1];
    const char* name = names[at];
    for (size_t n = 0; name[n]; n++) {
        one[n] = name[n];
        if (name[n] != '/') continue;
        one[n + 1] = 0;
        bool there = false;
        for (int k = 0; k < at; k++) {
            if (strncmp(names[k], one, n + 1) == 0) there = true;
            else if (same(names[k], one, n + 1)) throw std::runtime_error("one folder is spelled in two ways: use the same capitals");
        }
        if (!there) header(out, "files/", one, '5', 0, 0755);
    }
}
inline void put(std::vector<uint8_t>& out, const char* name, const uint8_t* p, size_t n) {
    header(out, "files/", name, '0', n, 0644);
    body(out, p, n);
}
inline void end(std::vector<uint8_t>& out) {
    header(out, "files/", "", '5', 0, 0755);
    out.insert(out.end(), 2 * kUnit, uint8_t(0));
}

struct Entry {
    char name[101];
    const uint8_t* data;
    size_t size;
};

// Goes through the files of a folder in memory. The stream may have been made
// to do harm, so nothing in it is trusted.
class Reader {
    const uint8_t* p;
    size_t left;
    bool deep;

    static uint64_t octal(const uint8_t* h, size_t at, size_t n) {
        uint64_t v = 0;
        size_t i = at;
        for (; i < at + n && h[i] >= '0' && h[i] <= '7'; i++) v = v << 3 | uint64_t(h[i] - '0');
        if (i == at || (i < at + n && h[i] != 0 && h[i] != ' ')) throw std::runtime_error("this folder is damaged");
        return v;
    }

public:
    // Files in folders inside the folder are refused, unless `folders_too`.
    Reader(const uint8_t* from, size_t n, bool folders_too = false) : p(from), left(n), deep(folders_too) {}

    // Is this the start of a folder?
    static bool starts(const uint8_t* from, size_t n) {
        std::vector<uint8_t> mark;
        begin(mark);
        return n >= mark.size() && memcmp(from, mark.data(), mark.size()) == 0;
    }

    // The next file, or false at the end.
    bool next(Entry& e) {
        for (;;) {
            if (left < kUnit) throw std::runtime_error("this folder is damaged");
            const uint8_t* h = p;
            unsigned sum = 8 * ' ', any = 0;
            for (size_t i = 0; i < kUnit; i++) any |= h[i], sum += i >= 148 && i < 156 ? 0 : h[i];
            if (!any) return false;
            if (memcmp(h + 257, "ustar", 5) != 0 || octal(h, 148, 8) != sum) throw std::runtime_error("this folder is damaged");
            const uint64_t size = octal(h, 124, 12);
            p += kUnit, left -= kUnit;
            if (size > left || padding(size) > left - size) throw std::runtime_error("this folder is damaged");
            e.data = p, e.size = size_t(size);
            p += e.size + padding(size), left -= e.size + padding(size);

            const char type = char(h[156]);
            if (type == 'g') continue;
            if (type == 'x' || h[345]) throw std::runtime_error("a name in this folder is too long");
            if (type == '2') throw std::runtime_error("this folder has a link in it");
            if (type != '0' && type != 0 && type != '5') throw std::runtime_error("this folder is damaged");
            // The first part of the name is the folder's own.
            size_t at = 0, n = 0;
            while (at < 100 && h[at] && h[at] != '/') at++;
            if (at == 0 || at == 100 || h[at] != '/') throw std::runtime_error("this folder is damaged");
            for (at++; at < 100 && h[at]; at++) e.name[n++] = char(h[at]);
            e.name[n] = 0;
            if (type == '5' && n == 0) continue;
            if (type == '5' && e.name[n - 1] == '/') e.name[n - 1] = 0;
            if (!nested(e.name)) throw std::runtime_error("a name in this folder cannot be used here");
            if (!deep && (type == '5' || !plain(e.name))) throw std::runtime_error("this folder has folders in it: see pith l IN, then pith d IN NUMBER OUT");
            if (type == '5') continue;
            return true;
        }
    }
};

}  // namespace archive
