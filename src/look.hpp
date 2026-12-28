// Reading a packed folder where it is, without unpacking it.
//
// The blocks say how long they are, so one that holds only the middle of a file
// nobody asked for is passed over. A block's checksum carries on from the one
// before it, so each block that is opened is still checked.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "codec.hpp"
#include "files.hpp"
#include "folder.hpp"

// The tar stream inside, read forwards, opening only the blocks that are read.
class Packed {
    Input in;
    pith::BlockHead head;
    std::vector<uint8_t> block;  // empty until something in it is read
    size_t used = 0;             // of this block, read or passed over
    uint32_t before = 0;         // the checksum up to this block
    uint8_t version = 0;
    int threads;

    void next_head() {
        head = pith::BlockHead::from([&](uint8_t* to, size_t n) { return in.read(to, n); });
        used = 0;
        block.clear();
    }
    void next_block() {
        if (block.empty()) in.skip(head.len);
        before = head.check;
        next_head();
    }
    void open() {
        std::vector<uint8_t> body(head.len);
        if (in.read(body.data(), head.len) != head.len) throw std::runtime_error("truncated input");
        if (head.type == 1) {
            pith::Spare spare(pith::thread_count(threads) - 1);
            block = pith::unpack_block_of(version, false, body.data(), body.size(), head.raw, spare, nullptr);
        } else {
            block.swap(body);
        }
        if (pith::crc32(block.data(), block.size(), before) != head.check) throw std::runtime_error("checksum mismatch");
    }

public:
    Packed(const std::string& path, int t) : in(path), threads(t) {
        uint8_t h[5];
        if (in.read(h, 5) != 5 || memcmp(h, "PITH", 4) != 0) throw std::runtime_error("not a pith file");
        if (!pith::known_version(h[4])) throw std::runtime_error("packed by a different version of pith");
        version = h[4];
        next_head();
    }

    // Is it a folder? Only for the very start.
    bool folder() {
        if (head.type == 0) return false;
        open();
        return FolderOutput::starts(block.data(), block.size());
    }

    // The next n bytes go to `write`.
    template <class Write>
    void read(uint64_t n, Write write) {
        while (n > 0) {
            if (head.type == 0) tar::damaged();
            if (used == head.raw) {
                next_block();
                continue;
            }
            if (block.empty()) open();
            const size_t k = size_t(std::min<uint64_t>(n, block.size() - used));
            write(block.data() + used, k);
            used += k, n -= k;
        }
    }
    std::string take(size_t n) {
        std::string s;
        read(n, [&](const uint8_t* p, size_t k) { s.append(reinterpret_cast<const char*>(p), k); });
        return s;
    }
    void pass(uint64_t n) {
        while (n > 0) {
            if (head.type == 0) tar::damaged();
            if (used == head.raw) {
                next_block();
                continue;
            }
            const size_t k = size_t(std::min<uint64_t>(n, head.raw - used));
            used += k, n -= k;
        }
    }
};

// The next file, folder or link in the stream: its header and what the records
// before it say. take(n) gives the next n bytes and pass(n) goes over them.
// False at the end.
struct Member {
    std::string header, name, link;
    char type = '0';
    uint64_t size = 0;
};
template <class Take, class Pass>
bool next_member(Take take, Pass pass, Member& m) {
    tar::Long longer;
    for (;;) {
        const std::string h = take(tar::kUnit);
        if (h.find_first_not_of('\0') == std::string::npos) return false;
        tar::check_header(h);
        const char type = h[156];
        uint64_t size = tar::octal(h, 124, 12);
        if (type == 'x' || type == 'g') {
            if (size > (1 << 20)) tar::damaged();
            const std::string records = take(size_t(size));
            if (type == 'x') longer.read(records);
            pass(tar::padding(size));
            continue;
        }
        std::string name = tar::words(h, 0, 100), link = tar::words(h, 157, 100);
        const std::string before = tar::words(h, 345, 155);
        if (!before.empty()) name = before + "/" + name;
        if (!longer.name.empty()) name = longer.name;
        if (!longer.link.empty()) link = longer.link;
        if (longer.has_size) size = longer.size;
        m = Member{h, name, link, type, size};
        return true;
    }
}

// Goes through what a packed folder holds. see(name, type, size) returns true
// for the one file whose bytes go to `write`, and nothing after it is read.
// False if it never did.
template <class See, class Write>
bool look(const std::string& path, int threads, See see, Write write) {
    Packed in(path, threads);
    if (!in.folder()) throw std::runtime_error(path + " is not a packed folder");
    in.pass(tar::with_records('g', tar::kMark).size());
    Member m;
    while (next_member([&](size_t n) { return in.take(n); }, [&](uint64_t n) { in.pass(n); }, m)) {
        if (see(m.name, m.type, m.size)) {
            in.read(m.size, write);
            return true;
        }
        in.pass(m.size);
        in.pass(tar::padding(m.size));
    }
    return false;
}
