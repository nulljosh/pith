#!/usr/bin/env python3
"""Measures the results in docs/whitepaper.md again and compares them with what the paper says.

    make paper

Reads the tables out of the paper itself, so the two cannot drift apart. Fetches the Canterbury, Calgary and Silesia
files (examples/bench.sh) and the pictures, film, songs and sets that the other scripts in examples/ measure, and unpacks
the demo files in site/demos. Every pith size must match to the byte. The other programs change a little from release to
release, so theirs may be 1 percent out. Speed and memory depend on the machine: they are printed, not judged. The 30 GB
file comes last, in PITH_WORK or else TMPDIR. SKIP means a program is not installed, a file is not here or the disk has no
room. Exits with 1 on any FAIL."""
import filecmp, importlib.util, os, re, shutil, subprocess, sys, tempfile, time

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
PAPER = open("docs/whitepaper.md", encoding="utf-8").read().splitlines()
OTHERS = ("gzip", "bzip2", "xz")
# the rows of "Every kind of file" that can be made again: the files, and how gen-demos.py knows them
KINDS = {
    "A spreadsheet": (["kennedy.xls"], ""),
    "Four 3D models, STL": (["orange.stl", "toutatis.stl", "wrench.stl", "galileo.stl"], ""),
    "A game, WebAssembly": (["hohohorde.wasm"], ""),
    "A book": (["alice.txt"], ""),
    "A film, raw frames": (["gertie.y4m"], "film"),
    "A picture, BMP": (["orange.bmp"], "picture"),
    "A song, WAV": (["march.wav"], "song"),
    "A JPEG photo": (["orange.jpg"], "picture"),
}
NEEDED = ["gzip", "zstd", "brotli", "xz", "flac", "cwebp", "cjxl", "ffmpeg"]
# the sections with a script of their own: the script, what it needs, and what it calls each row
SCRIPTS = {
    "Pictures": ("pictures", ["curl", "ffmpeg", "cjxl", "cwebp"],
                 {"pith": "pith", "JPEG XL -e 9": "jxl", "WebP -lossless -z 9": "webp", "PNG": "png", "gzip -9": "gzip"}),
    "Film": ("film", ["curl", "ffmpeg"],
             {"pith": "pith", "H.265, lossless": "h265", "H.264, lossless": "h264", "FFV1": "ffv1", "gzip -9": "gzip"}),
    "Songs": ("songs", ["curl", "ffmpeg", "flac", "xz"], {"pith": "pith", "FLAC -8": "flac", "xz -9": "xz", "gzip -9": "gzip"}),
}
# the rows of "On sets other people publish", as examples/sets.sh calls them, and what each needs
SETS = {
    "Programs": ("programs", ["curl", "unzip", "xz"]),
    "Tables": ("tables", ["curl", "unzip", "xz"]),
    "3D, printed": ("models", ["curl", "xz"]),
    "3D, scanned": ("scans", ["curl", "tar", "xz"]),
    "Songs": ("songs", ["ffmpeg", "flac"]),
}
failures = 0


def check(ok, what):
    global failures
    failures += not ok
    print("PASS" if ok else "FAIL", what, flush=True)


def table(header, section=None):
    """The rows under the line of the paper that starts with this, as lists of cells without their bold."""
    first = PAPER.index("### " + section) if section else 0
    at = next(i for i, line in enumerate(PAPER) if i >= first and line.startswith(header)) + 2
    rows = []
    while PAPER[at].startswith("|"):
        rows.append([cell.strip().replace("**", "") for cell in PAPER[at].strip("|").split("|")])
        at += 1
    return rows


def number(cell):
    return int(cell.replace(",", "")) if cell else None


def size(what, said, got, exact=False):
    if not got:
        print("SKIP", what, "is not installed")
    elif said is None:
        print(f"     {what}: {got:,}, which the paper leaves out")
    else:
        check(got == said if exact else abs(got - said) * 100 <= said, f"{what}: paper {said:,}, here {got:,}")


def bench(corpus):
    """Every file of a corpus and the total, by name, from the usual way and from -s."""
    found = {}
    for column, options in (("pith", ""), ("pith -s", "-s")):
        print(f"\n{corpus or 'canterbury'}, {column}", flush=True)
        run = subprocess.Popen(["sh", "examples/bench.sh"] + ([corpus] if corpus else []), stdout=subprocess.PIPE,
                               universal_newlines=True, env=dict(os.environ, PITH_OPTIONS=options))
        for line in run.stdout:
            print(line, end="", flush=True)
            cells = line.split()
            if len(cells) == 8 and cells[1].isdigit():    # the file, its size, five other packers, pith
                row = found.setdefault(cells[0], {})
                row.update(zip(("bytes",) + OTHERS + ("bzip3", "bsc", column), map(int, cells[1:])))
        if run.wait():
            sys.exit("FAIL examples/bench.sh did not finish")
    return found


def compare(name, cells, got):
    """A row of the paper: size, pith, pith -s, gzip, bzip2, xz."""
    for column, cell in zip(("bytes", "pith", "pith -s") + OTHERS, cells):
        size(f"{name}, {column}", number(cell), got[column], column not in OTHERS)


def xz_wins(found, column):
    return sorted(name for name, row in found.items() if name != "total" and 0 < row["xz"] <= row[column])


def corpora():
    found = bench("")
    for name, *cells in table("| File | Size | pith | pith -s |"):
        compare(name, cells, found["total" if name == "Total" else name])
    total = found["total"]
    for name, said in table("| Program | Left of every 100 |"):
        column = name.split(",")[0]
        if total[column]:
            check(round(100 * total[column] / total["bytes"]) == int(said), f"{column} leaves {said} of every 100 bytes")
    check(all(row["pith"] < row[k] for row in found.values() for k in ("gzip", "bzip2") if row[k]), "smaller than gzip and bzip2 on every file")
    if total["xz"]:
        check(xz_wins(found, "pith") == ["sum"], "xz wins one file, sum")

    calgary, silesia = table("| Set | Size | pith | pith -s |")
    compare("Calgary", calgary[1:], bench("calgary")["total"])
    found = bench("silesia")
    compare("Silesia", silesia[1:], found["total"])
    if found["total"]["xz"]:
        check(len(xz_wins(found, "pith")) == 2, "xz wins two of the Silesia files")
        check(not xz_wins(found, "pith -s"), "with -s it wins none")


def kinds():
    print("\nevery kind of file", flush=True)
    spec = importlib.util.spec_from_file_location("demos", "tools/gen-demos.py")
    demos = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demos)
    missing = [tool for tool in NEEDED if not shutil.which(tool)]
    if missing:
        print("SKIP the best of the rest, which needs", ", ".join(missing))
    for name, raw, pith, less, rest in table("| File | Size | pith | Smaller by |"):
        if name not in KINDS:
            print("SKIP", name + ": the file is not in the repository")
            continue
        files, show = KINDS[name]
        sizes, packed, rivals = 0, 0, {}
        with tempfile.TemporaryDirectory() as tmp:
            for file in files:
                path, again = os.path.join(tmp, file), os.path.join(tmp, "again")
                subprocess.run(["./pith", "d", f"site/demos/{file}.pith", path], check=True)
                if missing:
                    subprocess.run(["./pith", "c", path, again], check=True)
                    sizes, packed = sizes + os.path.getsize(path), packed + os.path.getsize(again)
                    continue
                m = demos.measure(path, None, show)
                sizes, packed = sizes + m["raw"], packed + m["pith"]
                for rival, n in m["rivals"]:
                    rivals[rival] = rivals.get(rival, 0) + n
        size(name + ", bytes", number(raw), sizes, True)
        size(name + ", pith", number(pith), packed, True)
        saved = 100 - 100 * packed / sizes
        check(less == (f"{saved:.0f}%" if saved >= 10 else f"{saved:.1f}%"), f"{name}: smaller by {less}")
        if rivals:
            best = min(rivals, key=rivals.get)
            said, n = rest.split(", ", 1)
            check(best == said, f"{name}: the best of the rest is {said}")
            size(f"{name}, {said}", number(n), rivals[said])
            check(all(packed < rivals[k] for k in ("gzip", "zstd", "Brotli", "xz")), f"{name}: smaller than every general compressor")


def said(pattern):
    """The numbers in a sentence of the paper."""
    return [number(n) for n in re.search(pattern, "\n".join(PAPER)).groups()]


def script(name, needs, *args):
    """The lines a script in examples/ prints, or None if it could not be run to the end."""
    print("\n" + " ".join((name,) + args), flush=True)
    missing = [tool for tool in needs if not shutil.which(tool)]
    if missing:
        print("SKIP", " ".join((name,) + args) + ", which needs", ", ".join(missing))
        return None
    lines = []
    run = subprocess.Popen(["sh", f"examples/{name}.sh", *args], stdout=subprocess.PIPE, universal_newlines=True)
    for line in run.stdout:
        print(line, end="", flush=True)
        lines.append(line)
    if run.wait():
        check(False, f"examples/{name}.sh did not finish")
        return None
    return lines


def sizes(lines):
    """What pictures.sh, film.sh, songs.sh and jpegs.sh print: the bytes they started from, then one line a program."""
    return int(lines[0].split()[0]), {line.split()[0]: int(line.split()[1]) for line in lines[1:]}


def media():
    for section, (name, needs, rows) in SCRIPTS.items():
        lines = script(name, needs)
        if not lines:
            continue
        raw, got = sizes(lines)
        text = "\n".join(PAPER[PAPER.index("### " + section):]).split("\n### ")[0]
        check(f"{raw:,} bytes" in text, f"{section}: {raw:,} bytes to start with")
        for row, n, less in table("| | Bytes | Smaller by |", section):
            size(f"{section}, {row}", number(n), got[rows[row]], row == "pith")
            check(f"{100 - 100 * got[rows[row]] / raw:.0f}%" == less, f"{section}, {row}: smaller by {less}")
        if name == "pictures":
            kodak_png()

    lines = script("jpegs", ["curl", "ffmpeg", "cjpeg", "cjxl", "djxl"])
    if lines:
        raw, got = sizes(lines)
        before, pith, jxl = said(r"24 Kodak photos as JPEG go from ([\d,]+) bytes to ([\d,]+).*?the same files gets ([\d,]+)")
        if raw != before:
            print(f"SKIP the Kodak JPEGs: this cjpeg makes {raw:,} bytes of them, and the paper's made {before:,}")
        else:
            size("Kodak as JPEG, pith", pith, got["pith"], True)
            size("Kodak as JPEG, JPEG XL", jxl, got["jxl"])


def kodak_png():
    """The same photos as the PNGs pictures.sh fetched."""
    before, pith = said(r"24 Kodak photos as PNG from ([\d,]+) to ([\d,]+)")
    raw = packed = 0
    with tempfile.TemporaryDirectory() as tmp:
        small, back = os.path.join(tmp, "small"), os.path.join(tmp, "back")
        for i in range(1, 25):
            path = f"build/pictures/{i:02d}.png"
            subprocess.run(["./pith", "c", path, small], check=True, stdout=subprocess.DEVNULL)
            subprocess.run(["./pith", "d", small, back], check=True, stdout=subprocess.DEVNULL)
            if not filecmp.cmp(path, back, shallow=False):
                check(False, path + " came back different")
            raw, packed = raw + os.path.getsize(path), packed + os.path.getsize(small)
    size("Kodak as PNG, bytes", before, raw, True)
    size("Kodak as PNG, pith", pith, packed, True)


def sets():
    """The table of sets, and what the paper says under it about single files."""
    line_of = re.compile(r" *(\d+)  pith +(\d+) +\S+% smaller  \S+ +(\d+) +\S+%  (.*)")
    for kind, _, raw, pith, less, beside in table("| Kind | What is in the set |"):
        name, needs = SETS[kind]
        lines = script("sets", needs, name)
        if not lines:
            continue
        rows = [(m[4], int(m[1]), int(m[2]), int(m[3])) for m in map(line_of.match, lines) if m]
        files, (_, n, ours, theirs) = rows[:-1], rows[-1]    # the total comes last
        size(f"{kind}, bytes", number(raw), n, True)
        size(f"{kind}, pith", number(pith), ours, True)
        check(f"{100 - 100 * ours / n:.0f}%" == less, f"{kind}: smaller by {less}")
        rival, percent = beside.rstrip("%").split(", ")
        check(abs(100 - 100 * theirs / n - int(percent)) <= 1, f"{kind}: {rival} is {percent}% smaller, or within a point")

        one = {file: (100 - 100 * p / b, 100 - 100 * x / b) for file, b, p, x in files}    # percent smaller: pith, the other
        if name in ("models", "songs"):
            check(len(files) == (95 if name == "models" else 37), f"{kind}: every file was measured")
            check(all(p >= 50 for p, _ in one.values()), f"{kind}: every file is half or better")
        if name == "models":
            ahead = [x - p for p, x in one.values() if x > p]
            check(len(ahead) == 5 and all(.5 <= by < 4.5 for by in ahead), "xz is ahead on five models, by one to four points")
        if name == "songs":
            check(all(p > x for p, x in one.values()), "smaller than FLAC on all 37 songs")
        if name == "scans":
            check(all((x > p) == (file != "armadillo.ply") for file, (p, x) in one.items()), "xz is ahead on the three scans written as text, pith on the armadillo")
        for file, p, x in (("sao", 36, 39), ("sum", 74, 75), ("armadillo.ply", 61, 58)):
            if file in one:
                check(round(one[file][0]) == p and abs(one[file][1] - x) <= 1, f"{file}: pith {p}% smaller, xz {x}%")


def timed(*cmd):
    """Seconds, and the most memory it held, in MB."""
    start = time.time()
    run = subprocess.Popen(cmd)
    _, status, used = os.wait4(run.pid, 0)
    run.returncode = status
    if status:
        sys.exit("FAIL " + " ".join(cmd))
    return time.time() - start, used.ru_maxrss / (1e6 if sys.platform == "darwin" else 1e3)


def machine():
    print("\nspeed and memory on this machine, to read beside section 5", flush=True)
    folder = os.path.join(os.environ.get("TMPDIR") or "/tmp", "pith-silesia")  # where bench.sh puts it
    with tempfile.TemporaryDirectory() as tmp:
        packed, back = os.path.join(tmp, "packed"), os.path.join(tmp, "back")
        for what, file, options in (("text", "dickens", []), ("a program", "ooffice", []), ("text with -s", "dickens", ["-s"])):
            path = os.path.join(folder, file)
            mb = os.path.getsize(path) / 1e6
            pack, _ = timed("./pith", "c", "-t", "1", *options, path, packed)
            unpack, _ = timed("./pith", "d", "-t", "1", packed, back)
            print(f"     {what}, one core: packs {mb / pack:.2f} MB a second, unpacks {mb / unpack:.2f}", flush=True)
        for what, options in (("the usual blocks", []), ("-b 4", ["-b", "4"])):
            _, pack = timed("./pith", "c", *options, os.path.join(folder, "webster"), packed)
            _, unpack = timed("./pith", "d", packed, back)
            print(f"     {what}, every core: {pack:.0f} MB to pack, {unpack:.0f} MB to unpack, webster becomes {os.path.getsize(packed):,} bytes", flush=True)


def scan():
    """The 30 GB file of section 5: made again from two Silesia files, then packed and unpacked by scan.sh."""
    tmp = os.environ.get("TMPDIR") or "/tmp"
    raw, packed = (number(row[1]) for row in table("| | Bytes | Time |")[:2])
    times, less = said(r"joined and repeated ([\d,]+) times")[0], said(r"It came out (\d+)% smaller")[0]
    work = os.environ.get("PITH_WORK") or tmp    # where scan.sh puts the packed file
    room = (raw + packed) * 21 // 20
    if shutil.disk_usage(work).free < room:
        print(f"\nSKIP the 30 GB file, which needs {room / 1e9:.0f} GB free in {work}: set PITH_WORK to a folder that has it")
        return
    both = b""
    for file in ("mr", "x-ray"):
        with open(os.path.join(tmp, "pith-silesia", file), "rb") as f:    # where bench.sh puts it
            both += f.read()
    with tempfile.TemporaryDirectory(dir=work) as folder:
        path = os.path.join(folder, "scan")
        with open(path, "wb") as f:
            for _ in range(times):
                f.write(both)
        lines = script("scan", ["/usr/bin/time"], path)
    if lines:
        got = {line.split(":")[0]: int(re.search(r"(\d+) bytes", line)[1]) for line in lines[:2]}
        size("The 30 GB file, bytes", raw, got["file"], True)
        size("The 30 GB file, pith", packed, got["packed"], True)
        check(round(100 - 100 * got["packed"] / got["file"]) == less, f"The 30 GB file: smaller by {less}%")


if __name__ == "__main__":
    print("the results in docs/whitepaper.md, measured again")
    kinds()
    corpora()
    media()
    sets()
    machine()
    scan()
    print(f"\n{failures} FAILED" if failures else "\nALL PASS")
    sys.exit(1 if failures else 0)
