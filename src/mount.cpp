// pithfs: a packed folder shown as a folder, read-only, on Linux through FUSE.
// `make pithfs` builds it (needs libfuse3), `fusermount3 -u <folder>` ends it.
#define FUSE_USE_VERSION 31
#include <fuse.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

#include "mounted.hpp"

static Mounted& mounted() { return *static_cast<Mounted*>(fuse_get_context()->private_data); }

static void describe(const Mounted::Entry& e, struct stat* s) {
    memset(s, 0, sizeof *s);
    s->st_mode = (e.type == '5' ? S_IFDIR : e.type == '2' ? S_IFLNK : S_IFREG) | (e.type == '2' ? 0777 : e.mode);
    s->st_nlink = e.type == '5' ? 2 : 1;
    s->st_uid = getuid();
    s->st_gid = getgid();
    s->st_size = off_t(e.type == '2' ? e.link.size() : e.size);
    s->st_blocks = blkcnt_t((e.size + 511) / 512);
    s->st_atime = s->st_mtime = s->st_ctime = time_t(e.when);
}

static int get_attr(const char* path, struct stat* s, fuse_file_info*) {
    const auto it = mounted().entries.find(path);
    if (it == mounted().entries.end()) return -ENOENT;
    describe(it->second, s);
    return 0;
}

static int read_link(const char* path, char* to, size_t n) {
    const auto it = mounted().entries.find(path);
    if (it == mounted().entries.end()) return -ENOENT;
    if (it->second.type != '2' || n == 0) return -EINVAL;
    snprintf(to, n, "%s", it->second.link.c_str());
    return 0;
}

static int read_dir(const char* path, void* buf, fuse_fill_dir_t fill, off_t, fuse_file_info*, fuse_readdir_flags) {
    const std::string inside = std::string(path) == "/" ? "/" : std::string(path) + "/";
    fill(buf, ".", nullptr, 0, fuse_fill_dir_flags(0));
    fill(buf, "..", nullptr, 0, fuse_fill_dir_flags(0));
    const auto& all = mounted().entries;
    for (auto it = all.lower_bound(inside); it != all.end() && it->first.compare(0, inside.size(), inside) == 0; ++it) {
        const std::string name = it->first.substr(inside.size());
        if (name.empty() || name.find('/') != std::string::npos) continue;
        struct stat s;
        describe(it->second, &s);
        fill(buf, name.c_str(), &s, 0, fuse_fill_dir_flags(0));
    }
    return 0;
}

// What `df` asks: how big it all is unpacked, with no room for more.
static int stat_fs(const char*, struct statvfs* s) {
    memset(s, 0, sizeof *s);
    s->f_bsize = s->f_frsize = 512;
    for (const auto& [path, e] : mounted().entries) s->f_blocks += fsblkcnt_t((e.size + 511) / 512);
    s->f_files = fsfilcnt_t(mounted().entries.size());
    s->f_namemax = 255;
    return 0;
}

static int read_file(const char* path,char* to, size_t n, off_t from, fuse_file_info*) {
    const auto it = mounted().entries.find(path);
    if (it == mounted().entries.end()) return -ENOENT;
    try {
        return int(mounted().read(it->second, uint64_t(from), reinterpret_cast<uint8_t*>(to), n));
    } catch (const std::exception&) {
        return -EIO;  // a damaged block gives an error, never wrong bytes
    }
}

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: pithfs <packed folder.pith> <empty folder>\n");
        return 2;
    }
    try {
        Mounted folder(argv[1], 0);
        fuse_operations ops = {};
        ops.getattr = get_attr;
        ops.readlink = read_link;
        ops.readdir = read_dir;
        ops.read = read_file;
        ops.statfs = stat_fs;
        // -s: one request at a time, since the blocks in hand are shared. ro: nothing can be changed.
        char one[] = "-s", option[] = "-o", how[] = "ro,default_permissions";
        char* args[] = {argv[0], one, option, how, argv[2], nullptr};
        return fuse_main(5, args, &ops, &folder);
    } catch (const std::exception& e) {
        fprintf(stderr, "pithfs: %s\n", printable(e.what()).c_str());
        return 1;
    }
}
