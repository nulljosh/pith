// The terminal screen: browse folders, press Enter to pack a file or unpack
// a .pith file, p to pack a whole folder, and watch it fill in from the middle.
//
// Plain ANSI escapes, no library. Each frame is drawn whole from the top left.
#pragma once
#include <string>

#ifdef _WIN32
namespace tui {
inline bool possible() { return false; }
inline int run(const std::string&) { return 1; }
}  // namespace tui
#else

#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <vector>

#include "job.hpp"

namespace tui {
namespace fs = std::filesystem;

const char kEnter[] = "\x1b[?1049h\x1b[?25l", kLeave[] = "\x1b[0m\x1b[?25h\x1b[?1049l";
const char kOrange[] = "\x1b[38;5;208m", kDim[] = "\x1b[2m", kBold[] = "\x1b[1m", kPick[] = "\x1b[7m", kOff[] = "\x1b[0m";

inline termios& saved() {
    static termios t;
    return t;
}
inline void put(const char* s, size_t n) {
    while (n > 0) {
        ssize_t did = write(STDOUT_FILENO, s, n);
        if (did < 0 && errno == EINTR) continue;
        if (did <= 0) return;
        s += did;
        n -= size_t(did);
    }
}
extern "C" inline void pith_tui_killed(int sig) {
    put(kLeave, sizeof kLeave - 1);
    tcsetattr(STDIN_FILENO, TCSANOW, &saved());
    signal(sig, SIG_DFL);
    raise(sig);
}

// Puts the terminal in raw mode, and back however the screen ends.
struct Screen {
    Screen() {
        tcgetattr(STDIN_FILENO, &saved());
        termios t = saved();
        t.c_lflag &= ~tcflag_t(ICANON | ECHO | ISIG | IEXTEN);
        t.c_iflag &= ~tcflag_t(IXON | ICRNL);
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        for (int sig : {SIGTERM, SIGHUP, SIGINT}) signal(sig, pith_tui_killed);
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &t);
        put(kEnter, sizeof kEnter - 1);
    }
    ~Screen() {
        put(kLeave, sizeof kLeave - 1);
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved());
        for (int sig : {SIGTERM, SIGHUP, SIGINT}) signal(sig, SIG_DFL);
    }
};

inline bool possible() {
    const char* term = getenv("TERM");
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) && term && std::string(term) != "dumb";
}

// 1234567 as 1,234,567
inline std::string commas(uint64_t n) {
    std::string s = std::to_string(n);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return s;
}
inline std::string fixed(double x, int places) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", places, x);
    return b;
}

// Cut or pad to exactly `width` characters. Control characters in a file name
// become ?, so a name cannot send commands to the terminal.
inline std::string fit(const std::string& s, int width) {
    std::string out;
    int used = 0;
    size_t i = 0;
    while (i < s.size() && used < width) {
        unsigned char c = (unsigned char)s[i];
        size_t len = c < 0x80 ? 1 : c < 0xC0 ? 0 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : c < 0xF8 ? 4 : 0;
        bool good = len > 0 && i + len <= s.size() && c >= 0x20 && c != 0x7F;
        for (size_t k = 1; good && k < len; k++) good = ((unsigned char)s[i + k] & 0xC0) == 0x80;
        if (good && c == 0xC2 && (unsigned char)s[i + 1] < 0xA0) good = false;  // 8-bit control characters
        out += good ? s.substr(i, len) : "?";
        i += good ? len : 1;
        used++;
    }
    if (i < s.size() && width > 1) {  // cut short: end with an ellipsis
        size_t at = out.size();
        do at--;
        while (at > 0 && ((unsigned char)out[at] & 0xC0) == 0x80);
        out.replace(at, std::string::npos, "\u2026");
    }
    return out + std::string(size_t(std::max(0, width - used)), ' ');
}

// A bar that fills from the middle outwards.
inline std::string middle_bar(double part, int width) {
    int full = int(part * width + 0.5), from = (width - full) / 2;
    std::string s = kOrange;
    for (int i = 0; i < width; i++) {
        bool on = i >= from && i < from + full;
        s += on ? "\u2588" : "\u2591";
    }
    return s + kOff;
}

struct Entry {
    std::string name;
    bool folder;
    uint64_t size;
};

struct App {
    fs::path dir;
    std::vector<Entry> entries;
    int at = 0, top = 0;
    std::string note;
    std::unique_ptr<Job> job;
    bool running = false, small = false;

    void load(const std::string& select = "") {
        entries.clear();
        note.clear();
        std::error_code ec;
        fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
        if (ec) note = "cannot open this folder: " + ec.message();
        for (; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            std::string name = it->path().filename().string();
            if (name[0] == '.') continue;
            fs::file_status st = it->status(e2);
            if (fs::is_directory(st)) entries.push_back({name, true, 0});
            else if (fs::is_regular_file(st)) entries.push_back({name, false, uint64_t(it->file_size(e2))});
        }
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
            return a.folder != b.folder ? a.folder : a.name < b.name;
        });
        at = 0;
        for (size_t i = 0; i < entries.size(); i++)
            if (entries[i].name == select) at = int(i);
    }

    void go(const fs::path& to, const std::string& select = "") {
        std::error_code ec;
        fs::path real = fs::canonical(to, ec);
        if (ec) {
            note = "cannot open that folder: " + ec.message();
            return;
        }
        dir = real;
        top = 0;
        load(select);
    }

    bool on_folder() const { return !entries.empty() && entries[size_t(at)].folder; }

    // Enter opens a folder. p packs it.
    void enter(bool pack_folder = false) {
        if (entries.empty()) return;
        const Entry e = entries[size_t(at)];
        if (e.folder && !pack_folder) return go(dir / e.name);
        if (running) return;
        job.reset(new Job);
        running = true;
        job->start(dir / e.name, small);
    }

    void move(int by) { at = std::max(0, std::min(int(entries.size()) - 1, at + by)); }

    std::string frame(int rows, int cols) {
        const int kPanel = 6;
        int list = std::max(1, rows - 3 - kPanel), wide = std::max(20, cols - 2);
        if (at < top) top = at;
        if (at >= top + list) top = at - list + 1;
        std::string s = "\x1b[H", eol = "\x1b[K\r\n";
        s += std::string(" ") + kOrange + "\u25c9 " + kOff + kBold + "pith" + kOff + "  " + kDim + fit(dir.string(), wide - 8) + kOff + eol + eol;
        for (int i = 0; i < list; i++) {
            if (top + i < int(entries.size())) {
                const Entry& e = entries[size_t(top + i)];
                std::string right = e.folder ? "folder" : commas(e.size);
                bool here = top + i == at, ours = !e.folder && packed_name(e.name);
                s += " ";
                if (here) s += kPick;
                else if (ours) s += kOrange;
                s += " " + fit(e.name + (e.folder ? "/" : ""), wide - 18) + std::string(size_t(std::max(0, 15 - int(right.size()))), ' ') + right + " " + kOff;
            } else if (i == 0) {
                s += std::string("  ") + kDim + (note.empty() ? "nothing in this folder" : fit(note, wide - 2)) + kOff;
            }
            s += eol;
        }
        s += eol;
        // the panel: what is running, or how the last one went
        std::string l1, l2, l3;
        if (job && running) {
            uint64_t done = job->progress.done;
            double part = job->part(), secs = std::max(0.001, clock_now() - job->started);
            l1 = std::string(job->unpack ? "Unpacking " : "Packing ") + fit(job->name, std::min(wide - 12, int(job->name.size())));
            l2 = middle_bar(part, wide - 2);
            l3 = kDim + fixed(part * 100, 0) + "%   " + fixed(double(done) / 1e6 / double(job->work()) / secs, 1) + " MB a second   Esc stops it" + kOff;
        } else if (job && !job->error.empty()) {
            l1 = kBold + fit(job->name, wide - 2) + kOff;
            l2 = fit(job->error, wide - 2);
        } else if (job) {
            double ratio = double(job->unpack ? job->out_size : job->in_size) / double(std::max<uint64_t>(1, job->unpack ? job->in_size : job->out_size));
            l1 = kBold + fit("Saved " + job->saved_as, wide - 2) + kOff;
            l2 = middle_bar(std::min(1.0, 1 / std::max(0.001, ratio)), wide - 2);
            l3 = fit(commas(job->in_size) + " to " + commas(job->out_size) + " bytes, " + fixed(ratio, 2) + "x, in " + fixed(job->seconds, 2) + " s" + (job->unpack ? ", checksum matches" : "") + (job->note.empty() ? "" : ", " + job->note), wide - 2);
        } else {
            l1 = on_folder() ? "Press p to pack this folder, or Enter to open it." : "Pick a file to pack it, or a .pith file to unpack it.";
            l2 = std::string(kDim) + "The original is always kept." + kOff;
        }
        s += "  " + l1 + eol + "  " + l2 + eol + "  " + l3 + eol + eol;
        s += std::string("  ") + kDim + fit(std::string("\u2191\u2193 move   Enter ") + (on_folder() ? "open   p pack folder" : "pack or unpack") + "   \u2190 back   s smallest: " + (small ? "on" : "off") + "   q quit", wide - 2) + kOff + "\x1b[K\x1b[J";
        return s;
    }

    // Returns false to quit.
    bool key(const std::string& k, int page) {
        if (k == "\x1b") {
            if (running) job->progress.stop = true;
        } else if (k == "q" || k == "\x03") {
            return false;
        } else if (k == "s") {
            small = !small;
        } else if (k == "p") {
            enter(true);
        } else if (k == "\x1b[A" || k == "\x1bOA" || k == "k") move(-1);
        else if (k == "\x1b[B" || k == "\x1bOB" || k == "j") move(1);
        else if (k == "\x1b[5~") move(-page);
        else if (k == "\x1b[6~") move(page);
        else if (k == "g" || k == "\x1b[H") move(-(1 << 20));
        else if (k == "G" || k == "\x1b[F") move(1 << 20);
        else if (k == "\r" || k == "\n" || k == "\x1b[C" || k == "\x1bOC" || k == "l") {
            bool open_only = k != "\r" && k != "\n";
            if (!open_only || (!entries.empty() && entries[size_t(at)].folder)) enter();
        } else if (k == "\x1b[D" || k == "\x1bOD" || k == "h" || k == "\x7f") {
            if (dir.has_relative_path()) go(dir.parent_path(), dir.filename().string());
        }
        return true;
    }
};

// Split what was typed into keys: one character, or one escape sequence.
inline std::vector<std::string> keys(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        size_t n = 1;
        if (s[i] == '\x1b' && i + 1 < s.size() && (s[i + 1] == '[' || s[i + 1] == 'O')) {
            n = 2;
            while (i + n < s.size() && (s[i + n] < 0x40 || s[i + n] > 0x7E)) n++;
            n = std::min(n + 1, s.size() - i);
        }
        out.push_back(s.substr(i, n));
        i += n;
    }
    return out;
}

inline int run(const std::string& start) {
    App app;
    app.go(start);
    if (app.dir.empty()) {
        fprintf(stderr, "pith: %s\n", app.note.c_str());
        return 1;
    }
    Screen screen;
    std::string last;
    for (;;) {
        winsize w = {};
        ioctl(STDOUT_FILENO, TIOCGWINSZ, &w);
        int rows = w.ws_row ? w.ws_row : 24, cols = w.ws_col ? w.ws_col : 80;
        if (app.running && app.job->finished) {
            app.job->thread.join();
            app.running = false;
            app.load(app.entries.empty() ? "" : std::string(app.entries[size_t(app.at)].name));
        }
        std::string f = app.frame(rows, cols);
        if (f != last) put(f.data(), f.size());
        last = f;
        pollfd p = {STDIN_FILENO, POLLIN, 0};
        int ready = poll(&p, 1, app.running ? 60 : 250);
        if (ready <= 0) continue;
        char buf[256];
        ssize_t got = read(STDIN_FILENO, buf, sizeof buf);
        if (got <= 0) return 0;  // the terminal has gone
        for (const std::string& k : keys(std::string(buf, size_t(got))))
            if (!app.key(k, std::max(1, rows - 10))) return 0;
    }
}

}  // namespace tui
#endif
