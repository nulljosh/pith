"""A packed folder mounted with pithfs reads like the folder it was. Linux with libfuse3 only."""
import errno, os, shutil, stat, subprocess, sys, tempfile

PITH = os.path.abspath("./pith")
PITHFS = os.path.abspath("./pithfs")
failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    failures += not ok


def missing():
    """What this machine lacks to mount anything, or nothing."""
    if not sys.platform.startswith("linux"):
        return "not Linux"
    if not os.path.exists("/dev/fuse"):
        return "no /dev/fuse"
    if not shutil.which("fusermount3"):
        return "no fusermount3"
    if not shutil.which("pkg-config") or subprocess.run(["pkg-config", "--exists", "fuse3"]).returncode != 0:
        return "no libfuse3 to build with"


def tree(root):
    """Names, kinds, modes, times, links and bytes, as in folder.py."""
    out = {}
    for at, folders, files in os.walk(root):
        for p in [at] + [os.path.join(at, n) for n in folders + files]:
            s = os.lstat(p)
            name = os.path.relpath(p, root)
            if stat.S_ISLNK(s.st_mode):
                out[name] = os.readlink(p)
            else:
                body = open(p, "rb").read() if stat.S_ISREG(s.st_mode) else None
                out[name] = (stat.S_IMODE(s.st_mode), int(s.st_mtime), body)
    return out


def main():
    why = missing()
    if why:
        print("SKIP mounting a packed folder: " + why)
        return
    built = subprocess.run(["make", "-s", "pithfs"])
    check(built.returncode == 0, "pithfs builds")
    if built.returncode != 0:
        return
    top = os.path.realpath(tempfile.mkdtemp())
    back = os.getcwd()
    os.chdir(top)
    try:
        os.makedirs("photos/deep/er")
        os.makedirs("photos/empty")
        put = lambda name, body: open(os.path.join("photos", name), "wb").write(body)
        put("notes.txt", b"start in the middle and walk out both ways\n" * 90)
        put("deep/er/more.txt", b"start in the middle and walk back in again\n" * 90)
        put("nothing", b"")
        put("caf\u00e9 \u6a59.txt", b"names are bytes\n")
        put("n" * 200 + ".txt", b"a long name\n")
        put("run.sh", b"#!/bin/sh\necho hi\n")
        os.chmod("photos/run.sh", 0o755)
        much = os.urandom(3 << 20)  # several blocks
        put("huge.bin", much)
        os.symlink("notes.txt", "photos/link")
        os.symlink("../nowhere/at all", "photos/dangling")
        os.utime("photos/notes.txt", (1e9, 1e9))
        os.utime("photos/deep", (9e8, 9e8))
        packed = subprocess.run([PITH, "c", "-b", "1", "photos", "photos.pith"], capture_output=True)
        check(packed.returncode == 0, "the folder packs")
        want = tree("photos")
        os.mkdir("shown")
        # A relative name, to show it still reads after pithfs goes to the background.
        r = subprocess.run([PITHFS, "photos.pith", "shown"], capture_output=True, timeout=60)
        check(r.returncode == 0, "it mounts " + r.stderr.decode(errors="replace"))
        if r.returncode != 0:
            return
        try:
            check(tree("shown") == want,"names, modes, times, links and bytes read the same")
            room = os.statvfs("shown")
            used = sum((len(v[2]) + 511) // 512 * 512 for v in want.values() if isinstance(v, tuple) and v[2] is not None)
            check((room.f_blocks * room.f_frsize, room.f_bfree, room.f_files) == (used, 0, len(want)), "it says how big it is, with no room free")
            fd = os.open("shown/huge.bin", os.O_RDONLY)
            spots = [(len(much) - 5, 100), (0, 10), ((1 << 20) - 3, 7), (2 << 20, 70_000), (len(much), 1)]
            check(all(os.pread(fd, n, at) == much[at:at + n] for at, n in spots), "reads from the middle, in any order")
            os.close(fd)
            try:
                open("shown/new", "wb").close()
                check(False, "nothing can be written")
            except OSError as e:
                check(e.errno == errno.EROFS, "nothing can be written")
        finally:
            r = subprocess.run(["fusermount3", "-u", "shown"], capture_output=True, timeout=60)
            check(r.returncode == 0, "it unmounts")
    finally:
        os.chdir(back)
        if not os.path.ismount(os.path.join(top, "shown")):  # never delete through a mount
            shutil.rmtree(top)


main()
sys.exit(1 if failures else 0)
