// One file being packed or unpacked on its own thread. The terminal screen and
// the Mac app both run their work through this.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

#include "codec.hpp"
#include "files.hpp"
#include "folder.hpp"

inline double clock_now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

inline bool packed_name(const std::string& name) {
    return name.size() > 5 && name.compare(name.size() - 5, 5, ".pith") == 0;
}

// Whether to unpack it: by its name, but a folder is never a packed file.
inline bool packed(const std::filesystem::path& path) {
    std::error_code ec;
    return packed_name(path.filename().string()) && !std::filesystem::is_directory(path, ec);
}

// Where the result goes: never on top of a file that is already there. A
// second copy is "book 2.txt.pith", so it unpacks to "book 2.txt". It lands
// beside the original, or in the folder `into` if one is given.
inline std::filesystem::path free_name(const std::filesystem::path& in, bool unpack, const std::filesystem::path& into = {}) {
    namespace fs = std::filesystem;
    fs::path plain = in;
    if (unpack) plain.replace_extension();
    fs::path want;
    std::error_code ec;
    for (int i = 1; i == 1 || fs::exists(fs::symlink_status(want, ec)); i++) {
        fs::path name = plain.stem();
        if (i > 1) name += " " + std::to_string(i);
        name += plain.extension();
        if (!unpack) name += ".pith";
        want = (into.empty() ? plain.parent_path() : into) / name;
    }
    return want;
}

struct Job {
    std::thread thread;
    pith::Progress progress;
    std::atomic<uint64_t> total{0};
    std::atomic<bool> finished{false};
    bool unpack = false, small = false;
    std::string note;  // something to know about a job that worked
    std::string name, saved_as, error;
    std::filesystem::path saved_path;
    uint64_t in_size = 0, out_size = 0;
    double started = 0, seconds = 0;

    // How far along, 0 to 1.
    double part() const {
        uint64_t all = total;
        return all ? std::min(1.0, double(progress.done) / double(all)) : 0;
    }

    // Progress a byte is worth: see Progress and kSmallWork.
    uint64_t work() const { return small ? pith::kSmallWork : 4; }

    template <class Out>
    void finish(uint64_t read, Out& out) {
        if (progress.stop) throw std::runtime_error("stopped");
        in_size = read;
        out_size = out.count;
        out.finish();
    }

    // smallest asks for the small mode. It means nothing when unpacking.
    // into is a folder for the result, for an app that may not write beside the original.
    void start(const std::filesystem::path& path, bool smallest = false, const std::filesystem::path& into = {}) {
        name = path.filename().string();
        unpack = packed(path);
        small = smallest && !unpack;
        started = clock_now();
        thread = std::thread([this, path, into] {
            try {
                const std::filesystem::file_status what = std::filesystem::status(path);
                if (std::filesystem::exists(what) && !std::filesystem::is_regular_file(what) && !std::filesystem::is_directory(what))
                    throw std::runtime_error("this is not a file or a folder");  // a pipe would never end
                const std::filesystem::path to = free_name(path, unpack, into);
                if (unpack) {
                    Input in(path.string());
                    auto read = [&](uint8_t* to, size_t n) { return in.read(to, n); };
                    total = 4 * pith::unpacked_size(read, [&](size_t n) { in.skip(n); });
                    in.rewind();
                    need_room(to, total / 4);
                    Sink out(to.string(), path.string(), true);
                    pith::unpack_stream(read, [&](const uint8_t* from, size_t n) { out.write(from, n); }, 0, &progress);
                    finish(in.count, out);
                    if (out.unkept()) note = "this disk did not keep every mode and time";
                } else {
                    Source in(path.string(), to.string(), &progress.stop);
                    total = work() * in.total(path.string());
                    Output out(to.string(), path.string(), true);
                    pith::pack_stream([&](uint8_t* to, size_t n) { return in.read(to, n); },
                                      [&](const uint8_t* from, size_t n) { out.write(from, n); }, pith::kDefaultBlock, 0, &progress, small, in.meshes_inside(), in.sounds_inside(), in.pictures_inside(), in.films_inside(), in.packs_inside());
                    if (const size_t n = in.left_out().size()) note = std::to_string(n) + " left out, not files or folders";
                    finish(in.count(), out);
                }
                saved_path = to;
                saved_as = to.filename().string();
            } catch (const std::exception& e) {
                error = progress.stop ? "stopped, nothing was written" : e.what();
            }
            seconds = clock_now() - started;
            finished = true;
        });
    }
    ~Job() {
        progress.stop = true;
        if (thread.joinable()) thread.join();
    }
};
