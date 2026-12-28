"""Folders go in and come back the same, and an archive made to do harm does none."""
import io, math, os, shutil, stat, struct, subprocess, sys, tarfile, tempfile, wave, zlib

PITH = os.path.abspath("./pith")
failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    failures += not ok


def pith(*args, data=None):
    return subprocess.run([PITH, *args], input=data, capture_output=True)


def tree(root):
    """Everything about a folder that should survive: names, kinds, modes, times, links, bytes."""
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


def tar_of(entries, mark=True, end=True):
    """A folder stream with these entries: (name, type, body or link)."""
    b = io.BytesIO()
    long = any(len(e[0]) > 99 for e in entries)  # those need a record of their own
    t = tarfile.open(fileobj=b, mode="w", format=tarfile.PAX_FORMAT if long else tarfile.USTAR_FORMAT)
    for name, kind, body in entries:
        i = tarfile.TarInfo(name)
        i.type = kind
        i.mode = 0o755
        if kind == tarfile.REGTYPE:
            i.size = len(body)
            t.addfile(i, io.BytesIO(body))
        else:
            i.linkname = body or ""
            t.addfile(i)
    raw = b.getvalue()
    if mark:
        note = b"23 comment=pith folder\n"
        h = bytearray(512)
        h[:10] = b"pax_header"
        h[100:108], h[108:116], h[116:124] = b"0000644\0", b"0000000\0", b"0000000\0"
        h[124:136], h[136:148] = b"%011o\0" % len(note), b"%011o\0" % 0
        h[156:157], h[257:265] = b"g", b"ustar\x0000"
        h[148:156] = b"%06o\0 " % (sum(h) + 8 * 32)
        raw = bytes(h) + note.ljust(512, b"\0") + raw
    return raw + bytes(1024) if end else raw


def main():
    top = os.path.realpath(tempfile.mkdtemp())
    os.chdir(top)
    try:
        os.makedirs("photos/deep/er")
        os.makedirs("photos/empty")
        os.makedirs("photos/locked")
        put = lambda name, body: open(os.path.join("photos", name), "wb").write(body)
        put("notes.txt", b"start in the middle and walk out both ways\n" * 90)
        put("deep/er/more.txt", b"start in the middle and walk back in again\n" * 90)
        put("nothing", b"")
        put("exact", b"x" * 512)
        put(".hidden", b"dot\n")
        put("caf\u00e9 \u6a59.txt", b"names are bytes\n")
        put("noise.bin", os.urandom(300_000))
        put("small.bin", bytes(range(256)) * 40)
        put("big.txt", b"".join(b"%d oranges\n" % i for i in range(40_000)))
        put("n" * 200 + ".txt", b"a long name\n")
        os.makedirs("photos/" + "/".join(["d" * 60] * 4))
        put("/".join(["d" * 60] * 4) + "/end", b"a long path\n")
        put("run.sh", b"#!/bin/sh\necho hi\n")
        put("locked/in", b"read only\n")
        os.chmod("photos/run.sh", 0o755)
        os.symlink("notes.txt", "photos/link")
        os.symlink("../nowhere/at all", "photos/dangling")
        os.symlink("t" * 180, "photos/longlink")
        os.symlink("deep", "photos/to folder")
        os.utime("photos/notes.txt", (1e9, 1e9))
        os.utime("photos/deep", (9e8, 9e8))
        os.chmod("photos/locked", 0o555)
        os.mkfifo("photos/pipe")
        r = pith("c", "photos", "photos.pith")
        check(r.returncode == 0 and b"left out" in r.stderr and b"photos/pipe" in r.stderr, "a folder packs, and says what it left out")
        os.remove("photos/pipe")
        os.utime("photos", (8e8, 8e8))
        r = pith("c", "photos/", "photos.pith")
        want = tree("photos")
        check(r.returncode == 0 and not r.stderr, "a slash after the name is fine")
        r = pith("d", "photos.pith", "back")
        check(r.returncode == 0 and not r.stderr and tree("back") == want, "names, modes, times, links and bytes come back")
        check(pith("d", "photos.pith", "back").returncode == 1 and tree("back") == want, "a folder already there is left alone")
        r = pith("c", "-s", "-t", "3", "photos", "small.pith")
        check(pith("d", "small.pith", "back2/").returncode == 0 and tree("back2") == want, "the small mode too")
        one, many = pith("c", "-t", "1", "photos", "-").stdout, pith("c", "-t", "8", "photos", "-").stdout
        check(one == many == open("photos.pith", "rb").read(), "the same bytes on any number of threads")
        check(pith("c", "-b", "1", "photos", "b1.pith").returncode == 0 and pith("d", "b1.pith", "back3").returncode == 0 and tree("back3") == want, "small blocks")

        pith("d", "photos.pith", "photos.tar")
        os.mkdir("viatar")
        r = subprocess.run([os.environ.get("TAR", "tar"), "xpf", "photos.tar", "-C", "viatar"], capture_output=True)
        got = tree("viatar/photos")
        check(r.returncode == 0 and got == want, "tar can open what is inside, modes and times too")
        if r.returncode != 0 or got != want:
            print(r.returncode, r.stderr.decode(errors="replace"), {k for k in want if got.get(k) != want[k]})
        check(pith("d", "photos.pith", "-").stdout == open("photos.tar", "rb").read(), "and - gives the same tar")
        pith("c", "photos.tar", "photos.tar.pith")
        pith("d", "photos.tar.pith", "again.tar")
        check(open("again.tar", "rb").read() == open("photos.tar", "rb").read(), "a tar file packed as a file comes back as one")
        info = subprocess.run(["tar", "tvf", "photos.tar"], capture_output=True, text=True).stdout
        me = __import__("pwd").getpwuid(os.getuid()).pw_name
        check(me not in info, "who made it is not in there")
        with tarfile.open("photos.tar") as t:
            members = t.getmembers()
            files = {m.name: t.extractfile(m).read() for m in members if m.isfile()}
        for packed in "photos.pith", "small.pith", "b1.pith":
            r = pith("ls", packed)
            names = sorted(n.rstrip("/") for n in r.stdout.decode().splitlines())
            check(r.returncode == 0 and names == sorted(m.name for m in members), f"ls names everything: {packed}")
            wrong = [n for n, body in files.items() if pith("cat", packed, n).stdout != body]
            check(not wrong, f"cat gives each file: {packed} {wrong}")
        for folder in "photos", "photos/deep/", "photos/empty":
            r = pith("ls", "photos.pith", folder)
            names = sorted(n.rstrip("/") for n in r.stdout.decode().splitlines())
            check(r.returncode == 0 and names == sorted(m.name for m in members if os.path.dirname(m.name) == folder.rstrip("/")), f"ls lists one folder: {folder}")
        r = pith("ls", "photos.pith", "photos/not here")
        check(r.returncode == 1 and not r.stdout and b"is not in there" in r.stderr, "ls says when a folder is not there")
        r = pith("ls", "photos.pith", "photos/notes.txt")
        check(r.returncode == 1 and not r.stdout and b"is not a folder" in r.stderr, "ls does not list a file")
        r = pith("cat", "photos.pith", "photos/not here")
        check(r.returncode == 1 and not r.stdout and b"is not in there" in r.stderr, "cat says when a file is not there")
        r = pith("cat", "photos.pith", "photos/deep")
        check(r.returncode == 1 and not r.stdout and b"is not a file" in r.stderr, "cat does not print a folder")
        os.mkdir("much")
        much = os.urandom(3 << 20)
        open("much/huge.bin", "wb").write(much)
        os.mkdir("much/last")
        pith("c", "-b", "1", "much", "much.pith")
        check(pith("cat", "much.pith", "much/huge.bin").stdout == much, "cat reads a file over several blocks")
        check(b"much/last/\n" in pith("ls", "much.pith").stdout, "ls passes over blocks to what follows them")
        pith("c", "much/huge.bin", "one.pith")
        r = pith("ls", "one.pith")
        check(r.returncode == 1 and b"is not a packed folder" in r.stderr, "ls refuses a packed file that is not a folder")
        half = open("much.pith", "rb").read()
        open("half.pith", "wb").write(half[: len(half) // 2])
        check(pith("ls", "half.pith").returncode == 1, "ls refuses a file cut short")
        # A picture, a song and a PNG each get their own kind of block, which ls and cat have to know too.
        rows = bytes((x * y // 97 + x) & 255 for y in range(300) for x in range(400))
        chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
        lined = b"".join(b"\0" + rows[y * 400:(y + 1) * 400] for y in range(300))
        png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 400, 300, 8, 0, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(lined, 9)) + chunk(b"IEND", b"")
        song = io.BytesIO()
        with wave.open(song, "wb") as w:
            w.setnchannels(1), w.setsampwidth(2), w.setframerate(8000)
            w.writeframes(b"".join(struct.pack("<h", int(9000 * math.sin(i / 9))) for i in range(40000)))
        for name, body in ("a.png", png), ("b.pgm", b"P5\n400 300\n255\n" + rows), ("c.wav", song.getvalue()):
            os.mkdir("own-" + name)
            open(f"own-{name}/{name}", "wb").write(body)
            pith("c", "own-" + name, name + ".pith")
            r = pith("ls", name + ".pith")
            check(r.returncode == 0 and f"own-{name}/{name}".encode() in r.stdout, f"ls reads past {name}")
            check(pith("cat", name + ".pith", f"own-{name}/{name}").stdout == body, f"cat gives back {name}")
        os.mkdir("void")
        check(pith("c", "void", "void.pith").returncode == 0 and pith("d", "void.pith", "void2").returncode == 0 and os.listdir("void2") == [], "an empty folder")
        os.mkdir("own")
        open("own/a", "w").write("a")
        check(pith("c", "own", "own/own.pith").returncode == 0 and pith("d", "own/own.pith", "own2").returncode == 0 and os.listdir("own2") == ["a"], "a folder packed into itself does not hold itself")
        # Look inside, not at the size: packing touched the folder, and its new time is in the archive.
        pith("c", "own", "own/own.pith")
        check(pith("d", "own/own.pith", "own3").returncode == 0 and os.listdir("own3") == ["a"], "nor the one from last time")
        os.makedirs("odd.pith")
        open("odd.pith/a", "w").write("a")
        check(pith("c", "odd.pith", "odd").returncode == 0 and pith("d", "odd", "odd2").returncode == 0 and os.listdir("odd2") == ["a"], "a folder called .pith is still a folder")
        if sys.platform == "darwin":
            flag = "0081;00000000;Safari;"
            for name, made in ("photos.pith", ["q1", "q1/run.sh", "q1/locked/in", "q1/deep"]), ("void.pith", ["q2"]), ("file.pith", ["q3"]):
                if name == "file.pith":
                    pith("c", "own/a", name)
                subprocess.run(["xattr", "-w", "com.apple.quarantine", flag, name], check=True)
                pith("d", name, made[0])
                got = [subprocess.run(["xattr", "-p", "com.apple.quarantine", m], capture_output=True, text=True).stdout.strip() for m in made]
                check(got == [flag] * len(made), f"what comes out of a download is marked as one: {name}")
        deep = "/".join(["far" * 20] * 12)  # about 700 bytes, which every system takes
        os.makedirs("far/" + deep)
        open("far/" + deep + "/x", "w").write("x")
        check(pith("c", "far", "far.pith").returncode == 0 and pith("d", "far.pith", "far2").returncode == 0 and os.path.isfile("far2/" + deep + "/x"), "a deep folder that the system takes still unpacks")
        if os.getuid():
            os.chmod("own/a", 0)
            check(pith("c", "own", "bad.pith").returncode == 1 and not os.path.exists("bad.pith"), "a file that cannot be read stops it")

        F, D, L, H = tarfile.REGTYPE, tarfile.DIRTYPE, tarfile.SYMTYPE, tarfile.LNKTYPE
        good = [("a", D, None), ("a/x", F, b"hi")]
        packed = pith("c", "-", "-", data=tar_of(good)).stdout
        check(pith("d", "-", "good", data=packed).returncode == 0 and tree("good")["x"][2] == b"hi", "the test's own archives open")
        os.mkdir("outside")
        before = sorted(os.listdir("."))
        harm = {
            "climbs out": [("a", D, None), ("a/../../evil", F, b"x")],
            "climbs out at once": [("..", D, None), ("../evil", F, b"x")],
            "a full path": [("a", D, None), (top + "/evil", F, b"x")],
            "two roots": [("a", D, None), ("b", D, None)],
            "no root": [("a/x", F, b"x")],
            "a file for a root": [("a", F, b"x")],
            "a link for a root": [("a", L, top + "/outside")],
            "writes through a link": [("a", D, None), ("a/l", L, top + "/outside"), ("a/l/evil", F, b"x")],
            "a folder in place of a link": [("a", D, None), ("a/l", L, top + "/outside"), ("a/l", D, None), ("a/l/evil", F, b"x")],
            "a link under a link": [("a", D, None), ("a/l", L, top + "/outside"), ("a/l/evil", L, "/tmp")],
            "a link under a link, the other way round": [("a", D, None), ("a/l/evil", L, "/tmp"), ("a/l", L, top + "/outside")],
            "a link under a file": [("a", D, None), ("a/x", F, b"1"), ("a/x/evil", L, "/tmp")],
            "the same folder twice": [("a", D, None), ("a/b", D, None), ("a/b", D, None)],
            "the same name twice": [("a", D, None), ("a/x", F, b"1"), ("a/x", F, b"2")],
            "a hard link": [("a", D, None), ("a/h", H, "/etc/passwd")],
            "a device": [("a", D, None), ("a/d", tarfile.CHRTYPE, None)],
            "an empty name": [("a", D, None), ("a//x", F, b"x")],
            "a dot": [("a", D, None), ("a/./x", F, b"x")],
            "no folder for it": [("a", D, None), ("a/b/x", F, b"x")],
            "nothing inside": [],
            "a path 20,000 folders deep": [("a", D, None), ("a" + "/b" * 20000, D, None)],
            "a path longer than any disk takes": [("a", D, None), ("a" + "/b" * 1500, D, None)],
        }
        for what, entries in harm.items():
            r = pith("d", "-", "out", data=pith("c", "-", "-", data=tar_of(entries)).stdout)
            left = sorted(os.listdir("."))
            why = b"this folder is damaged" in r.stderr or b"cannot write" in r.stderr
            if r.returncode != 1 or not why or left != before or os.listdir("outside"):
                check(False, f"refused: {what} ({r.returncode}, {set(left) - set(before)}, {r.stderr})")
        check(True, f"{len(harm)} harmful archives tried")
        loud = [("a", D, None), ("a/\x1b[2J\u009b1mx", F, b"1"), ("a/\x1b[2J\u009b1mx", F, b"2")]
        said = pith("d", "-", "out", data=pith("c", "-", "-", data=tar_of(loud)).stdout).stderr
        check(said and b"\x1b" not in said and b"\xc2\x9b" not in said, "a name in an error cannot send commands to the terminal")
        whole = tar_of(good)
        cuts = bad = 0
        for n in list(range(1024, len(whole) - 1024, 97)) + [len(whole) - 1024 - 512 * 20]:
            if 1024 <= n and whole[:n].rstrip(b"\0") != whole.rstrip(b"\0"):
                cuts += 1
                bad += pith("d", "-", "out", data=pith("c", "-", "-", data=whole[:n]).stdout).returncode != 1
        flips = 0
        for at in range(1024, 1024 + 1536, 9):
            b = bytearray(whole)
            b[at] ^= 0x15
            r = pith("d", "-", "out", data=pith("c", "-", "-", data=bytes(b)).stdout)
            flips += 1
            bad += r.returncode not in (0, 1)
            shutil.rmtree("out", ignore_errors=True)
        check(bad == 0 and sorted(os.listdir(".")) == before, f"cut short {cuts} ways and changed {flips} ways, nothing is left behind")
        check(not os.path.exists(os.path.join(os.path.dirname(top), "evil")), "nothing was written outside")
    finally:
        os.chdir("/")
        for at, folders, _ in os.walk(top):
            os.chmod(at, 0o700)
        shutil.rmtree(top)
    sys.exit(1 if failures else 0)


main()
