// A packed folder read in any order, for showing it as a folder (mount.cpp).
//
// Where each block is gets noted once, then the names. After that a read opens
// only the blocks it falls in, and the last few stay open. As with `ls`, each
// block that is opened is checked, and the whole archive is not.
#pragma once
#include <algorithm>
#include <list>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "look.hpp"

class Mounted {
public:
    struct Entry {
        char type = '0';        // '0' a file, '2' a link, '5' a folder
        uint64_t size = 0;      // of a file
        uint64_t at = 0;        // where its bytes start in the tar stream
        uint64_t when = 0;
        unsigned mode = 0;
        std::string link;
    };
    // "/" is the packed folder itself, and "/a/b" is b in a in it.
    std::map<std::string, Entry> entries;

    Mounted(const std::string& path, int t) : in(path), threads(t) {
        uint8_t h[5];
        if (in.read(h, 5) != 5 || memcmp(h, "PITH", 4) != 0) throw std::runtime_error("not a pith file");
        if (!pith::known_version(h[4])) throw std::runtime_error("packed by a different version of pith");
        version = h[4];
        find_blocks();
        const std::string mark = tar::with_records('g', tar::kMark);
        if (blocks.empty() || total < mark.size() || take(0, mark.size()) != mark) throw std::runtime_error(path + " is not a packed folder");
        list(mark.size());
    }

    // Up to n bytes of a file, from `from` bytes in. Fewer only at its end.
    size_t read(const Entry& e, uint64_t from, uint8_t* to, size_t n) {
        if (from >= e.size) return 0;
        n = size_t(std::min<uint64_t>(n, e.size - from));
        read_stream(e.at + from, to, n);
        return n;
    }

private:
    struct Block {
        uint64_t in_file, start;  // where its body is, and where what it holds goes in the stream
        pith::BlockHead head;
        uint32_t before;          // the checksum up to this block
    };
    static const size_t kOpen = 4;  // blocks kept, so reading two files by turns does not unpack each time

    Input in;
    int threads;
    uint8_t version = 0;
    uint64_t total = 0;  // bytes in the tar stream
    std::vector<Block> blocks;
    std::list<std::pair<size_t, std::vector<uint8_t>>> open;  // the last used first

    void find_blocks() {
        uint64_t at = 5;
        uint32_t before = 0;
        for (;;) {
            const pith::BlockHead head = pith::BlockHead::from([&](uint8_t* to, size_t n) {
                const size_t got = in.read(to, n);
                at += got;
                return got;
            });
            if (head.type == 0) return;
            blocks.push_back({at, total, head, before});
            total += head.raw;
            before = head.check;
            in.skip(head.len);
            at += head.len;
        }
    }

    const std::vector<uint8_t>& block(size_t i) {
        for (auto it = open.begin(); it != open.end(); ++it)
            if (it->first == i) {
                open.splice(open.begin(), open, it);
                return open.front().second;
            }
        const Block& b = blocks[i];
        std::vector<uint8_t> body(b.head.len), out;
        if (in.read_at(b.in_file, body.data(), body.size()) != body.size()) throw std::runtime_error("truncated input");
        if (b.head.type == 1) {
            pith::Spare spare(pith::thread_count(threads) - 1);
            out = pith::unpack_block_of(version, false, body.data(), body.size(), b.head.raw, spare, nullptr);
        } else {
            out.swap(body);
        }
        if (out.size() != b.head.raw || pith::crc32(out.data(), out.size(), b.before) != b.head.check) throw std::runtime_error("checksum mismatch");
        if (open.size() == kOpen) open.pop_back();
        open.emplace_front(i, std::move(out));
        return open.front().second;
    }

    void read_stream(uint64_t at, uint8_t* to, size_t n) {
        if (at > total || n > total - at) tar::damaged();
        while (n > 0) {
            const size_t i = size_t(std::upper_bound(blocks.begin(), blocks.end(), at, [](uint64_t v, const Block& b) { return v < b.start; }) - blocks.begin()) - 1;
            const std::vector<uint8_t>& data = block(i);
            const size_t skip = size_t(at - blocks[i].start), k = std::min(n, data.size() - skip);
            memcpy(to, data.data() + skip, k);
            to += k, at += k, n -= k;
        }
    }
    std::string take(uint64_t at, size_t n) {
        std::string s(n, '\0');
        read_stream(at, reinterpret_cast<uint8_t*>(&s[0]), n);
        return s;
    }

    // The names, held to the same rules as unpacking: one folder holds it all,
    // no name points anywhere else or is there twice, and each is in a folder.
    void list(uint64_t at) {
        auto pass = [&](uint64_t n) {
            if (n > total - at) tar::damaged();
            at += n;
        };
        auto next = [&](size_t n) {
            const std::string s = take(at, n);
            at += n;
            return s;
        };
        std::string root;
        Member m;
        while (next_member(next, pass, m)) {
            if (!m.name.empty() && m.name.back() == '/') m.name.pop_back();
            std::string path;
            for (size_t from = 0, n = 0;; n++) {
                const size_t end = std::min(m.name.find('/', from), m.name.size());
                const std::string one = m.name.substr(from, end - from);
                if (one.empty() || one == "." || one == ".." || one.find('\0') != std::string::npos) tar::damaged();
                if (n > 0) path += "/" + one;
                else if (root.empty()) root = one;
                else if (root != one) tar::damaged();
                if (end == m.name.size()) break;
                from = end + 1;
            }
            if (path.empty()) path = "/";
            Entry e;
            e.type = m.type == '\0' ? '0' : m.type;
            e.mode = unsigned(tar::octal(m.header, 100, 8) & 0777);
            e.when = tar::octal(m.header, 136, 12);
            e.at = at;
            if (e.type == '0') e.size = m.size;
            else if ((e.type != '2' && e.type != '5') || m.size != 0 || (e.type == '2' && m.link.empty())) tar::damaged();
            if (e.type == '2') e.link = m.link;
            if (!entries.emplace(path, e).second) tar::damaged();
            pass(m.size);
            pass(tar::padding(m.size));
        }
        const auto top = entries.find("/");
        if (top == entries.end() || top->second.type != '5') tar::damaged();
        for (const auto& [path, e] : entries) {
            if (path == "/") continue;
            const size_t cut = path.rfind('/');
            const auto in_it = entries.find(cut == 0 ? "/" : path.substr(0, cut));
            if (in_it == entries.end() || in_it->second.type != '5') tar::damaged();
        }
    }
};
