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

inline double clock_now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

inline bool packed_name(const std::string& name) {
    return name.size() > 5 && name.compare(name.size() - 5, 5, ".pith") == 0;
}

// Where the result goes: never on top of a file that is already there. A
// second copy is "book 2.txt.pith", so it unpacks to "book 2.txt".
inline std::filesystem::path free_name(const std::filesystem::path& in, bool unpack) {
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
        want = plain.parent_path() / name;
    }
    return want;
}

struct Job {
    std::thread thread;
    pith::Progress progress;
    std::atomic<uint64_t> total{0};
    std::atomic<bool> finished{false};
    bool unpack = false, small = false;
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

    // smallest asks for the small mode. It means nothing when unpacking.
    void start(const std::filesystem::path& path, bool smallest = false) {
        name = path.filename().string();
        unpack = packed_name(name);
        small = smallest && !unpack;
        started = clock_now();
        thread = std::thread([this, path] {
            try {
                Input in(path.string());
                auto read = [&](uint8_t* to, size_t n) { return in.read(to, n); };
                if (unpack) {
                    total = 4 * pith::unpacked_size(read, [&](size_t n) { in.skip(n); });
                    in.rewind();
                } else {
                    total = work() * uint64_t(std::filesystem::file_size(path));
                }
                const std::filesystem::path to = free_name(path, unpack);
                Output out(to.string(), path.string());
                auto write = [&](const uint8_t* from, size_t n) { out.write(from, n); };
                if (unpack) pith::unpack_stream(read, write, 0, &progress);
                else pith::pack_stream(read, write, pith::kDefaultBlock, 0, &progress, small);
                if (progress.stop) throw std::runtime_error("stopped");
                in_size = in.count;
                out_size = out.count;
                out.finish();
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
