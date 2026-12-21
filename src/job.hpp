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

// Where the result goes: never on top of a file that is already there.
inline std::filesystem::path free_name(const std::filesystem::path& in, bool unpack) {
    std::filesystem::path want = in;
    if (unpack) want.replace_extension();
    else want += ".pith";
    std::error_code ec;
    std::filesystem::path stem = want.stem(), ext = want.extension(), dir = want.parent_path();
    if (!unpack) stem = in.filename(), ext = ".pith";
    for (int i = 2; std::filesystem::exists(std::filesystem::symlink_status(want, ec)); i++) {
        std::filesystem::path name = stem;
        name += " " + std::to_string(i);
        name += ext;
        want = dir / name;
    }
    return want;
}

struct Job {
    std::thread thread;
    pith::Progress progress;
    std::atomic<uint64_t> total{0};
    std::atomic<bool> finished{false};
    bool unpack = false;
    std::string name, saved_as, error;
    std::filesystem::path saved_path;
    uint64_t in_size = 0, out_size = 0;
    double started = 0, seconds = 0;

    // How far along, 0 to 1.
    double part() const {
        uint64_t all = total;
        return all ? std::min(1.0, double(progress.done) / double(all)) : 0;
    }

    void start(const std::filesystem::path& path) {
        name = path.filename().string();
        unpack = packed_name(name);
        started = clock_now();
        thread = std::thread([this, path] {
            try {
                Bytes in = read_all(path.string().c_str());
                in_size = in.size();
                total = 4 * (unpack ? pith::unpacked_size(in.data(), in.size()) : in.size());
                Bytes out = unpack ? pith::decompress(in.data(), in.size(), 0, &progress)
                                   : pith::compress(in.data(), in.size(), pith::kDefaultBlock, 0, &progress);
                if (progress.stop) throw std::runtime_error("stopped");
                out_size = out.size();
                std::filesystem::path to = free_name(path, unpack);
                write_all(to.string().c_str(), out);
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
