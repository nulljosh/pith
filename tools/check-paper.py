#!/usr/bin/env python3
"""Measures the results in docs/whitepaper.md again and compares them with what the paper says.

    make paper

Reads the tables out of the paper itself, so the two cannot drift apart. Fetches the Canterbury, Calgary and Silesia
files (examples/bench.sh) and unpacks the demo files in site/demos. Every pith size must match to the byte. The other
programs change a little from release to release, so theirs may be 1 percent out. Speed and memory depend on the machine:
they are printed, not judged. SKIP means a program is not installed or a file is not here. Exits with 1 on any FAIL."""
import importlib.util, os, re, shutil, subprocess, sys, tempfile, time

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
}
NEEDED = ["gzip", "zstd", "brotli", "xz", "flac", "cwebp", "cjxl", "ffmpeg"]
failures = 0


def check(ok, what):
    global failures
    failures += not ok
    print("PASS" if ok else "FAIL", what, flush=True)


def table(header):
    """The rows under the line of the paper that starts with this, as lists of cells without their bold."""
    at = next(i for i, line in enumerate(PAPER) if line.startswith(header)) + 2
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


if __name__ == "__main__":
    print("the results in docs/whitepaper.md, measured again")
    kinds()
    corpora()
    machine()
    print(f"\n{failures} FAILED" if failures else "\nALL PASS")
    sys.exit(1 if failures else 0)
