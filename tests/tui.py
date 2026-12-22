"""Drives the terminal screen through a pseudo-terminal, the way a person would."""
import fcntl, os, pty, re, select, shutil, signal, struct, sys, tempfile, termios, time

ROWS, COLS = 24, 80
UP, DOWN, LEFT, ENTER, ESC = "\x1b[A", "\x1b[B", "\x1b[D", "\r", "\x1b"


class Screen:
    def __init__(self, folder):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.environ["TERM"] = "xterm-256color"
            os.execv("./pith", ["./pith", "tui", folder])
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))
        self.raw = ""
        self.status = None

    def read(self, wait):
        while select.select([self.fd], [], [], wait)[0]:
            try:
                got = os.read(self.fd, 65536)
            except OSError:
                return
            if not got:
                return
            self.raw += got.decode("utf-8", "replace")

    def frame(self):
        """The last whole frame, as plain lines."""
        last = self.raw.split("\x1b[H")[-1]
        return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", last).split("\r\n")

    def press(self, *keys):
        for k in keys:
            os.write(self.fd, k.encode())
            self.read(0.05)

    def until(self, text, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            self.read(0.05)
            if text in "\n".join(self.frame()):
                return True
        return False

    def wait_exit(self, seconds=5):
        end = time.time() + seconds
        while time.time() < end:
            self.read(0.02)
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                return status
        os.kill(self.pid, signal.SIGKILL)
        os.waitpid(self.pid, 0)
        return None


failures = 0


def check(ok, what, screen=None):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failures += 1
        if screen:
            print("\n".join("    |" + line for line in screen.frame()))


def main():
    root = os.path.realpath(tempfile.mkdtemp())
    try:
        os.mkdir(os.path.join(root, "afolder"))
        text = b"the middle first, then the quarters, then the eighths, and out. " * 3000
        with open(os.path.join(root, "book.txt"), "wb") as f:
            f.write(text)
        with open(os.path.join(root, "evil\x1b[2Jname"), "wb") as f:
            f.write(b"x")
        with open(os.path.join(root, "broken.pith"), "wb") as f:
            f.write(b"PITH\x0b\x01nonsense")
        with open(os.path.join(root, "zbig.bin"), "wb") as f:
            f.write(os.urandom(1 << 20) * 12)

        s = Screen(root)
        check(s.until("book.txt") and s.until("afolder/"), "screen lists files and folders", s)
        check("\x1b[2J" not in s.raw, "a file name cannot send commands to the terminal", s)
        check(len(s.frame()) <= ROWS and all(len(x) <= COLS for x in s.frame()), "the frame fits the window", s)

        s.press(DOWN, ENTER)  # afolder, then book.txt
        check(s.until("Saved book.txt.pith"), "Enter packs a file", s)
        s.press(DOWN, ENTER)
        check(s.until("Saved book 2.txt"), "Enter unpacks it beside the original", s)
        with open(os.path.join(root, "book 2.txt"), "rb") as f:
            check(f.read() == text, "the unpacked file is the same", s)

        def pick(name):
            s.press("g")
            for _ in range(20):
                if any(name in line for line in re.findall(r"\x1b\[7m([^\x1b]*)", s.raw.split("\x1b[H")[-1])):
                    return True
                s.press(DOWN)
            return False

        check(pick(" book.txt "), "the arrow keys reach every file", s)
        s.press(ENTER)
        check(s.until("Saved book 2.txt.pith"), "a second copy keeps its extension", s)

        check(pick(" book.txt "), "back to the first file", s)
        s.press("s")
        check(s.until("smallest: on"), "s turns on the small mode", s)
        s.press(ENTER)
        check(s.until("Saved book 3.txt.pith"), "and it packs a file", s)
        with open(os.path.join(root, "book 3.txt.pith"), "rb") as f:
            check(f.read(5) == b"PITH\x0c", "the small way", s)
        s.press("s")

        before = sorted(os.listdir(root))
        pick("broken.pith")
        s.press(ENTER)
        check(s.until("corrupt block") or "truncated" in "\n".join(s.frame()), "a damaged file is refused with a reason", s)
        pick("zbig.bin")
        s.press(ENTER)
        check(s.until("Packing zbig.bin"), "progress is shown", s)
        s.press(ESC)
        check(s.until("stopped, nothing was written"), "Esc stops a job", s)
        check(sorted(os.listdir(root)) == before, "nothing is left behind", s)

        with open(os.path.join(root, "afolder", "in.txt"), "wb") as f:
            f.write(text)
        pick("afolder")
        s.press("p")
        check(s.until("Saved afolder.pith"), "p packs a folder", s)
        pick("afolder.pith")
        s.press(ENTER)
        check(s.until("Saved afolder 2"), "Enter unpacks it to a new folder", s)
        with open(os.path.join(root, "afolder 2", "in.txt"), "rb") as f:
            check(f.read() == text, "with the same file in it", s)
        os.remove(os.path.join(root, "afolder", "in.txt"))

        pick("afolder/")
        s.press(ENTER)
        check(s.until("nothing in this folder"), "folders open", s)
        s.press(LEFT)
        check(s.until("book.txt"), "and close", s)
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 8, 24, 0, 0))
        time.sleep(0.4)
        s.read(0.1)
        check(max(len(x) for x in s.frame()) <= 24, "a small window still works", s)
        s.press("q")
        check(s.wait_exit() == 0 and "\x1b[?1049l" in s.raw, "q quits and restores the terminal", s)
    finally:
        shutil.rmtree(root)
    sys.exit(1 if failures else 0)


main()
