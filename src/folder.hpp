// A whole folder in one .pith file.
//
// What gets packed is a plain tar file, so `pith d photos.pith - | tar xf -`
// works in every version from 10 on. It opens with a comment that says "pith
// folder", and that is how unpacking knows to make a folder again.
//
// Files are put in an order that helps the codec: small text files first, then
// small files of each kind, then the big ones, and a new block starts wherever
// the kind changes. Similar files share what was learned, and different ones
// do not spoil each other. Folders come last, from the inside out, because GNU
// tar locks a read-only folder as soon as it has moved on to something else.
#pragma once
#include <algorithm>
#include <atomic>
#include <climits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "files.hpp"

namespace tar {

const size_t kUnit = 512;  // a tar file is made of these
const char kMark[] = "23 comment=pith folder\n";

inline size_t padding(uint64_t n) { return size_t((kUnit - n % kUnit) % kUnit); }

// One header. Names too long for it go in a record before it: see lead().
inline std::string header(const std::string& name, char type, uint64_t size, unsigned mode, uint64_t when, const std::string& link = "") {
    std::string h(kUnit, '\0');
    auto octal = [&](size_t at, int digits, uint64_t v) {
        for (int i = digits - 1; i >= 0; i--, v >>= 3) h[at + size_t(i)] = char('0' + (v & 7));
    };
    h.replace(0, std::min<size_t>(100, name.size()), name, 0, 100);
    octal(100, 7, mode);
    octal(108, 7, 0);  // who owns it stays private
    octal(116, 7, 0);
    octal(124, 11, size);
    octal(136, 11, when);
    h[156] = type;
    h.replace(157, std::min<size_t>(100, link.size()), link, 0, 100);
    h.replace(257, 8, std::string("ustar\0" "00", 8));
    unsigned sum = 8 * ' ';
    for (char c : h) sum += (unsigned char)c;
    octal(148, 6, sum);
    h[155] = ' ';
    return h;
}

// "length key=value\n", where the length counts itself.
inline std::string record(const std::string& key, const std::string& value) {
    const size_t rest = key.size() + value.size() + 3;
    size_t all = rest + 1;
    while (std::to_string(all).size() + rest != all) all = std::to_string(all).size() + rest;
    return std::to_string(all) + " " + key + "=" + value + "\n";
}

inline std::string with_records(char type, const std::string& body) {
    return header("pax_header", type, body.size(), 0644, 0) + body + std::string(padding(body.size()), '\0');
}

// Reading it back. Whatever does not add up is refused.
[[noreturn]] inline void damaged() { throw std::runtime_error("this folder is damaged"); }

inline uint64_t octal(const std::string& h, size_t at, size_t n) {
    uint64_t v = 0;
    size_t i = at;
    for (; i < at + n && h[i] >= '0' && h[i] <= '7'; i++) v = v << 3 | uint64_t(h[i] - '0');
    if (i == at || (i < at + n && h[i] != '\0' && h[i] != ' ')) damaged();
    return v;
}
inline std::string words(const std::string& h, size_t at, size_t n) { return h.substr(at, std::min(n, h.find('\0', at) - at)); }

inline void check_header(const std::string& h) {
    unsigned sum = 8 * ' ';
    for (size_t i = 0; i < h.size(); i++) sum += i >= 148 && i < 156 ? 0 : (unsigned char)h[i];
    if (h.compare(257, 5, "ustar") != 0 || octal(h, 148, 8) != sum) damaged();
}

// What a record says about the entry after it.
struct Long {
    std::string name, link;
    uint64_t size = 0;
    bool has_size = false;

    void read(const std::string& records) {
        for (size_t at = 0; at < records.size();) {
            size_t n = 0, i = at;
            for (; i < records.size() && records[i] >= '0' && records[i] <= '9' && n < records.size(); i++) n = n * 10 + size_t(records[i] - '0');
            const size_t eq = records.find('=', i);
            if (n == 0 || n > records.size() - at || records[at + n - 1] != '\n' || records[i] != ' ' || eq >= at + n) damaged();
            const std::string key = records.substr(i + 1, eq - i - 1), value = records.substr(eq + 1, at + n - eq - 2);
            if (key == "path") name = value;
            else if (key == "linkpath") link = value;
            else if (key == "size") {
                if (value.empty() || value.size() > 18 || value.find_first_not_of("0123456789") != std::string::npos) damaged();
                size = std::stoull(value), has_size = true;
            }
            at += n;
        }
    }
};

}  // namespace tar

// Reads a folder as one stream. The list is made once, at the start.
class FolderInput {
    struct Item {
        std::string name, group, order, link;
        std::filesystem::path from;
        char type = '0';
        uint64_t size = 0, when = 0;
        unsigned mode = 0;
    };
    static const uint64_t kBig = 256 << 10;  // from here on a file has blocks to itself

    std::vector<Item> items;
    size_t next = 0, used = 0;
    std::string lead, group;  // bytes to give before the file's own, and the kind of this block
    uint64_t left = 0;
    FILE* f = nullptr;
    bool ended = false;
    const std::atomic<bool>* stop;
    struct stat output = {};  // the file being written, if it is there from last time
    bool has_output = false;

    static size_t start_of(const std::filesystem::path& p, uint8_t (&b)[4096]) {
        FILE* in = fopen(p.c_str(), "rb");
        if (!in) throw std::runtime_error("cannot open " + p.string());
        const size_t n = fread(b, 1, sizeof b, in);
        fclose(in);
        return n;
    }

    // An STL or a PLY with numbers in it, not one written out as text.
    static bool holds_mesh(const std::filesystem::path& p, const std::string& kind) {
        uint8_t b[4096];
        const size_t n = start_of(p, b);
        return kind == ".ply" ? pith::binary_ply(b, n) : !looks_like_text(p);
    }

    // A WAV with 16-bit sound, going by how it starts.
    static bool holds_sound(const std::filesystem::path& p) {
        uint8_t b[4096] = {0};
        const size_t n = start_of(p, b);
        pith::sound::Finder finder;
        return !finder.find(b, n).empty() || finder.left > 0;
    }

    // Raw film that can be read, going by how it starts.
    static bool holds_film(const std::filesystem::path& p) {
        uint8_t b[4096] = {0};
        const size_t n = start_of(p, b);
        pith::film::Finder finder;
        return !finder.find(b, n).empty() || finder.size > 0;
    }

    // A BMP, PPM or PGM that can be read pixel by pixel, going by how it starts.
    static bool holds_picture(const std::filesystem::path& p) {
        uint8_t b[4096] = {0};
        const size_t n = start_of(p, b);
        pith::picture::Finder finder;
        return !finder.find(b, n).empty() || finder.left > 0;
    }

    // A PNG, ZIP or gzip file, or a 3D model with pictures in it, going by how it
    // starts. A model names its pictures further in than the others need.
    static bool holds_packed(const std::filesystem::path& p) {
        FILE* in = fopen(p.c_str(), "rb");
        if (!in) throw std::runtime_error("cannot open " + p.string());
        std::vector<uint8_t> b(size_t(1) << 20);
        const size_t n = fread(b.data(), 1, b.size(), in);
        fclose(in);
        return pith::packed::begins(b.data(), n);
    }

    static bool looks_like_text(const std::filesystem::path& p) {
        uint8_t b[4096];
        const size_t n = start_of(p, b);
        size_t odd = 0;
        for (size_t i = 0; i < n; i++) odd += b[i] < 9 || (b[i] > 13 && b[i] < 32) || b[i] == 127;
        return odd * 100 <= n;
    }

    void list(const std::filesystem::path& at, const std::string& name) {
        if (stop && *stop) throw std::runtime_error("stopped");
        struct stat s;
        if (lstat(at.c_str(), &s) != 0) throw std::runtime_error("cannot read " + at.string());
        if (has_output && s.st_dev == output.st_dev && s.st_ino == output.st_ino) return;
        Item it;
        it.name = name;
        it.from = at;
        it.mode = s.st_mode & 0777;
        it.when = s.st_mtime > 0 ? uint64_t(s.st_mtime) : 0;
        if (S_ISDIR(s.st_mode)) {
            it.type = '5';
            it.name += "/";
            it.group = "4";
            it.order = "5" + name;
            items.push_back(it);
            for (const auto& e : std::filesystem::directory_iterator(at)) list(e.path(), name + "/" + e.path().filename().string());
        } else if (S_ISLNK(s.st_mode)) {
            it.type = '2';
            it.link = std::filesystem::read_symlink(at).string();
            it.order = "1" + name;
            items.push_back(it);
        } else if (S_ISREG(s.st_mode)) {
            it.size = uint64_t(s.st_size);
            std::string kind = at.extension().string();
            for (char& c : kind) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
            if (!meshes && (kind == ".stl" || kind == ".ply")) meshes = holds_mesh(at, kind);
            if (!sounds && kind == ".wav") sounds = holds_sound(at);
            if (!pictures && (kind == ".bmp" || kind == ".ppm" || kind == ".pgm")) pictures = holds_picture(at);
            if (!films && kind == ".y4m") films = holds_film(at);
            if (!packs && (kind == ".png" || kind == ".zip" || kind == ".docx" || kind == ".xlsx" || kind == ".pptx" || kind == ".gz" || kind == ".jpg" || kind == ".jpeg" || kind == ".glb")) packs = holds_packed(at);
            const std::string sorted = kind + std::string(1, '\0') + at.filename().string() + std::string(1, '\0') + name;
            if (it.size >= kBig) it.group = "3" + name, it.order = "4" + sorted;
            else if (looks_like_text(at)) it.order = "2" + sorted;  // with the links
            else it.group = "2" + kind, it.order = "3" + sorted;
            items.push_back(it);
        } else {
            left_out.push_back(at.string());
        }
    }

    static std::string lead_of(const Item& it) {
        std::string more;
        if (it.name.size() > 100) more += tar::record("path", it.name);
        if (it.link.size() > 100) more += tar::record("linkpath", it.link);
        const bool huge = it.size >> 33 != 0;  // eleven octal digits hold 8 GiB
        if (huge) more += tar::record("size", std::to_string(it.size));
        const std::string h = tar::header(it.name, it.type, huge ? 0 : it.size, it.mode, it.when, it.link);
        return more.empty() ? h : tar::with_records('x', more) + h;
    }

public:
    uint64_t bytes = 0, total = 0;      // in the files, and in the whole stream
    std::vector<std::string> left_out;  // sockets and devices, which hold no bytes to keep
    bool meshes = false;                // there is an STL or a PLY somewhere in it
    bool sounds = false;                // and the same for a WAV
    bool pictures = false;              // or a BMP, PPM or PGM
    bool films = false;                 // or raw film
    bool packs = false;                 // or a PNG, ZIP or gzip file, to be opened up

    // `out` is where the result goes, which is not packed even if it is in there.
    FolderInput(const std::string& path, const std::string& out, const std::atomic<bool>* stopped) : stop(stopped) {
        has_output = out != "-" && stat(out.c_str(), &output) == 0;
        const std::filesystem::path root = std::filesystem::canonical(path);
        list(root, root.has_filename() ? root.filename().string() : "files");
        std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.type == '5' && b.type == '5' ? b.order < a.order : a.order < b.order; });
        lead = tar::with_records('g', tar::kMark);
        total = lead.size() + 2 * tar::kUnit;
        for (const Item& it : items) {
            bytes += it.size;
            total += lead_of(it).size() + it.size + tar::padding(it.size);
        }
    }
    FolderInput(const FolderInput&) = delete;
    FolderInput& operator=(const FolderInput&) = delete;
    ~FolderInput() {
        if (f) fclose(f);
    }

    // Fills all n, unless a new block should start here or this is the end.
    size_t read(uint8_t* to, size_t n) {
        size_t got = 0;
        while (got < n) {
            if (used < lead.size()) {
                const size_t k = std::min(n - got, lead.size() - used);
                memcpy(to + got, lead.data() + used, k);
                used += k, got += k;
            } else if (left > 0) {
                const size_t k = fread(to + got, 1, size_t(std::min<uint64_t>(n - got, left)), f);
                if (k == 0) throw std::runtime_error("cannot read all of " + items[next - 1].from.string());
                left -= k, got += k;
                if (left == 0) done_with_file();
            } else if (next < items.size()) {
                const Item& it = items[next];
                if (it.group != group && got > 0) {
                    group = it.group;
                    break;
                }
                group = it.group;
                next++;
                lead = lead_of(it), used = 0;
                if (it.size > 0) {
                    f = fopen(it.from.c_str(), "rb");
                    if (!f) throw std::runtime_error("cannot open " + it.from.string());
                    left = it.size;
                }
            } else if (!ended) {
                lead.assign(2 * tar::kUnit, '\0'), used = 0;
                ended = true;
            } else {
                break;
            }
        }
        return got;
    }

private:
    void done_with_file() {
        fclose(f);
        f = nullptr;
        lead.assign(tar::padding(items[next - 1].size), '\0'), used = 0;
    }
};

// Makes a folder from that stream. Everything goes into a new folder beside the
// target, which takes its name only once it is complete. The stream may have
// been made to do harm, so a name that points anywhere else is refused, nothing
// is ever written over, and everything has to be in a folder made here, never in
// a link to one.
class FolderOutput {
    struct Later {
        std::filesystem::path path;
        unsigned mode;
        uint64_t when;
    };
    Download download;
    std::filesystem::path target, part;
    std::string unit, root, records;
    tar::Long longer;
    std::vector<Later> folders;
    std::set<std::filesystem::path> made, listed;  // every folder so far, and the ones the stream has named
    std::vector<std::pair<std::filesystem::path, std::string>> links;
    uint64_t left = 0;
    size_t skip = 0;
    FILE* f = nullptr;
    Later file;
    bool in_records = false, keep_records = false, ended = false, done = false;

    static void need(bool ok, const std::filesystem::path& p) {
        if (!ok) throw std::runtime_error("cannot write " + p.string());
    }

    // Where a name in the stream belongs. The first part is the folder's own name.
    std::filesystem::path place(std::string name) {
        // Longer than the system takes: say so before walking through it a part at a time.
        if (part.native().size() + name.size() >= PATH_MAX) throw std::runtime_error("cannot write a path that long");
        if (!name.empty() && name.back() == '/') name.pop_back();
        std::filesystem::path p = part;
        for (size_t at = 0, n = 0;; n++) {
            const size_t end = std::min(name.find('/', at), name.size());
            const std::string one = name.substr(at, end - at);
            if (one.empty() || one == "." || one == ".." || one.find('\0') != std::string::npos) tar::damaged();
            if (n > 0) p /= one;
            else if (root.empty()) root = one;
            else if (root != one) tar::damaged();
            if (end == name.size()) return p;
            at = end + 1;
        }
    }

    // Make the folder that something goes in, and the ones above it. A name that
    // is taken by anything but a folder made here is an error.
    void make(const std::filesystem::path& p) {
        std::vector<std::filesystem::path> missing;
        for (std::filesystem::path at = p; !made.count(at); at = at.parent_path()) missing.push_back(at);
        for (; !missing.empty(); missing.pop_back()) {
            need(mkdir(missing.back().c_str(), 0700) == 0, p);
            made.insert(missing.back());
        }
    }

    void entry() {
        const std::string h = std::move(unit);
        unit.clear();
        if (h.find_first_not_of('\0') == std::string::npos) {
            ended = true;
            return;
        }
        if (ended) tar::damaged();
        tar::check_header(h);
        const char type = h[156];
        uint64_t size = tar::octal(h, 124, 12);
        if (type == 'x' || type == 'g') {
            if (size > (1 << 20)) tar::damaged();
            in_records = true, keep_records = type == 'x';
            records.clear();
            left = size, skip = tar::padding(size);
            return;
        }
        std::string name = tar::words(h, 0, 100), link = tar::words(h, 157, 100);
        const std::string before = tar::words(h, 345, 155);
        if (!before.empty()) name = before + "/" + name;
        if (!longer.name.empty()) name = longer.name;
        if (!longer.link.empty()) link = longer.link;
        if (longer.has_size) size = longer.size;
        longer = tar::Long();
        const Later it{place(name), unsigned(tar::octal(h, 100, 8) & 0777), tar::octal(h, 136, 12)};
        if (it.path == part && type != '5') tar::damaged();
        if (it.path != part) make(it.path.parent_path());
        if (type == '5') {
            if (size != 0) tar::damaged();
            make(it.path);
            if (!listed.insert(it.path).second) tar::damaged();
            folders.push_back(it);
        } else if (type == '2') {
            if (size != 0 || link.empty()) tar::damaged();
            links.emplace_back(it.path, link);
        } else if (type == '0' || type == '\0') {
            const int fd = open(it.path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
            need(fd >= 0, it.path);
            f = fdopen(fd, "wb");
            if (!f) close(fd);
            need(f != nullptr, it.path);
            file = it;
            left = size, skip = tar::padding(size);
            bytes += size;
            if (left == 0) close_file();
        } else {
            tar::damaged();
        }
    }

    // Some disks, USB sticks above all, have no modes. The files still matter.
    void stamp(const Later& it) {
        download.put(it.path.string());
        const timespec t[2] = {{time_t(it.when), 0}, {time_t(it.when), 0}};
        const bool worked = utimensat(AT_FDCWD, it.path.c_str(), t, 0) == 0 && chmod(it.path.c_str(), mode_t(it.mode)) == 0;
        struct stat s;  // a disk may say yes and do nothing, so look
        if (!worked || lstat(it.path.c_str(), &s) != 0 || (s.st_mode & 0777) != it.mode || s.st_mtime != time_t(it.when)) unkept = true;
    }
    void close_file() {
        FILE* was = f;
        f = nullptr;
        need(fclose(was) == 0, file.path);
        stamp(file);
    }

public:
    uint64_t bytes = 0;   // in the files so far
    bool unkept = false;  // the disk would not take a mode or a time
    FolderOutput(const std::string& path, const std::string& from) : download(from), target(path) {
        if (!target.has_filename()) target = target.parent_path();  // photos/
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::symlink_status(target, ec))) throw std::runtime_error(target.string() + " is already there");
        part = target;
        part += ".part" + std::to_string(std::random_device{}());
        done = mkdir(part.c_str(), 0700) != 0;  // if so, it is not ours to remove
        need(!done, target);
        made.insert(part);
    }
    FolderOutput(const FolderOutput&) = delete;
    FolderOutput& operator=(const FolderOutput&) = delete;
    ~FolderOutput() {
        if (f) fclose(f);
        if (done) return;
        for (const std::filesystem::path& d : made) chmod(d.c_str(), 0700);
        std::error_code ec;
        std::filesystem::remove_all(part, ec);
    }

    // Is this the start of a folder?
    static bool starts(const uint8_t* p, size_t n) {
        const std::string mark = tar::with_records('g', tar::kMark);
        return n >= mark.size() && memcmp(p, mark.data(), mark.size()) == 0;
    }

    void write(const uint8_t* p, size_t n) {
        while (n > 0) {
            size_t k;
            if (left > 0) {
                k = size_t(std::min<uint64_t>(n, left));
                if (in_records) records.append(reinterpret_cast<const char*>(p), k);
                else need(fwrite(p, 1, k, f) == k, file.path);
                left -= k;
                if (left == 0 && in_records) {
                    in_records = false;
                    if (keep_records) longer.read(records);
                } else if (left == 0) {
                    close_file();
                }
            } else if (skip > 0) {
                k = std::min(n, skip);
                skip -= k;
            } else {
                in_records = false;
                k = std::min(n, tar::kUnit - unit.size());
                unit.append(reinterpret_cast<const char*>(p), k);
                if (unit.size() == tar::kUnit) entry();
            }
            p += k, n -= k;
        }
    }

    void finish() {
        if (!ended || !unit.empty() || folders.size() != made.size()) tar::damaged();
        for (const auto& [at, to] : links) need(symlink(to.c_str(), at.c_str()) == 0, at);
        std::sort(folders.begin(), folders.end(), [](const Later& a, const Later& b) { return b.path < a.path; });  // from the inside out
        for (const Later& d : folders) stamp(d);
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::symlink_status(target, ec))) throw std::runtime_error(target.string() + " is already there");
        need(rename(part.c_str(), target.c_str()) == 0, target);
        done = true;
    }
};

// What to pack: a file, a folder, or "-" for stdin.
class Source {
    std::unique_ptr<Input> file;
    std::unique_ptr<FolderInput> folder;

public:
    // `out` is where the result goes. Setting `stop` ends a long look through a folder.
    Source(const std::string& path, const std::string& out, const std::atomic<bool>* stop = nullptr) {
        std::error_code ec;
        if (path != "-" && std::filesystem::is_directory(path, ec)) folder = std::make_unique<FolderInput>(path, out, stop);
        else file = std::make_unique<Input>(path);
    }
    size_t read(uint8_t* to, size_t n) { return folder ? folder->read(to, n) : file->read(to, n); }
    // Bytes in the file, or in all the files of a folder.
    uint64_t count() const { return folder ? folder->bytes : file->count; }
    // How much there is to read, for showing progress.
    uint64_t total(const std::string& path) const { return folder ? folder->total : uint64_t(std::filesystem::file_size(path)); }
    std::vector<std::string> left_out() const { return folder ? folder->left_out : std::vector<std::string>(); }
    bool meshes_inside() const { return folder && folder->meshes; }
    bool sounds_inside() const { return folder && folder->sounds; }
    bool pictures_inside() const { return folder && folder->pictures; }
    bool films_inside() const { return folder && folder->films; }
    bool packs_inside() const { return folder && folder->packs; }
};

// Where to unpack: a folder if that is what was packed, or else a file. A name
// ending in .tar, or "-", asks for the tar file itself.
class Sink {
    std::string path, from;
    bool fresh;
    std::unique_ptr<Output> file;
    std::unique_ptr<FolderOutput> folder;

    void open(const uint8_t* p, size_t n) {
        const bool plain = path == "-" || std::filesystem::path(path).extension() == ".tar";
        if (!plain && FolderOutput::starts(p, n)) folder = std::make_unique<FolderOutput>(path, from);
        else file = std::make_unique<Output>(path, from, fresh);
    }

public:
    uint64_t count = 0;  // the same for what was unpacked
    // `source` is the file being read, which must not be cut short under us.
    // `must_be_new` is for a name picked because it was free: nothing is written over.
    Sink(const std::string& p, const std::string& source, bool must_be_new = false) : path(p), from(source), fresh(must_be_new) {}
    void write(const uint8_t* p, size_t n) {
        if (n == 0) return;
        if (!file && !folder) open(p, n);
        if (folder) folder->write(p, n);
        else file->write(p, n);
        count = folder ? folder->bytes : count + n;
    }
    void finish() {
        if (!file && !folder) open(nullptr, 0);  // an empty file
        if (folder) folder->finish();
        else {
            const Download download(from);
            file->finish(&download);
        }
    }
    bool unkept() const { return folder && folder->unkept; }
};
