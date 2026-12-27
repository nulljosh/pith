#!/usr/bin/env python3
"""The files in the demo at the top of the site, and the chart of every kind of file.

    make && python3 tools/gen-demos.py <folder with the files named below>

Packs each file with ./pith, checks that it comes back the same, measures gzip -9 and the smaller of xz -9 and -9e beside it, writes
site/demos/*.pith and site/demos/list.js, and puts the chart into site/index.html between its two marks. Where each file
came from is in site/demos/SOURCES.md."""
import filecmp, html, json, os, re, subprocess, sys, tempfile

# id, tab, file, how the page shows it, a line about it, words for a screen reader, and its name in the chart
SHOWN = [
    ("3d", "3D", "", "model", "", "", "3D models"),
    ("song", "Song", "march.wav", "song", "Jack Tar by Sousa, played by the US Marine Band. A WAV file.", "", "a song, as WAV"),
    ("picture", "Picture", "orange.bmp", "picture", "An orange, drawn and cut in half. A BMP file.", "A ridged orange beside the same fruit cut in half", "a picture, as BMP"),
    ("game", "Game", "hohohorde.wasm", "game", "Ho Ho Horde, a whole Christmas game we made.", "Ho Ho Horde, the game. Arrow keys to move, Enter to choose.", "a game"),
    ("film", "Film", "gertie.y4m", "film", "Gertie the Dinosaur, drawn by hand in 1914.", "Gertie, a dinosaur drawn in ink, moving", "a cartoon, as frames"),
    ("sheet", "Spreadsheet", "kennedy.xls", "sheet", "A spreadsheet from the Canterbury test set.", "", "a spreadsheet"),
    ("text", "Text", "alice.txt", "text", "Alice in Wonderland, the whole book.", "", "a book"),
]
# the 3D tab has a few: name, file, line, words for a screen reader, a colour if the file has none, and where to look from
MODELS = [
    dict(name="Orange", file="orange.stl", what="An orange, cut open. The colours are in the file.", alt="An orange cut in half, one half tipped open like a lid.", look=[.5, .42]),
    dict(name="Asteroid", file="toutatis.stl", what="The asteroid Toutatis, a 3D print file from NASA.", alt="The asteroid Toutatis, a lumpy rock, turning slowly."),
    dict(name="Wrench", file="wrench.stl", what="A wrench NASA emailed to the space station in 2014, to print there.", alt="A ratchet wrench.", ink=[.72, .74, .78], look=[.4, 1.0]),
    dict(name="Galileo", file="galileo.stl", what="Galileo, the spacecraft that orbited Jupiter.", alt="The Galileo spacecraft, with its dish and booms.", ink=[.86, .87, .9]),
]
PACKED = [("orange.jpg", "a JPEG photo"), ("march.mp3", "an MP3"), ("gertie.mp4", "an MP4")]     # chart only: these are packed already


def out(*cmd):
    return len(subprocess.run(cmd, check=True, stdout=subprocess.PIPE).stdout)


def measure(path, keep=None):
    with tempfile.TemporaryDirectory() as tmp:
        packed, back = keep or os.path.join(tmp, "p"), os.path.join(tmp, "b")
        subprocess.run(["./pith", "c", path, packed], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["./pith", "d", packed, back], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        assert filecmp.cmp(path, back, shallow=False), path + " came back different"
        return dict(raw=os.path.getsize(path), gzip=out("gzip", "-9", "-n", "-c", path), xz=min(out("xz", "-9", "-c", path), out("xz", "-9e", "-c", path)), pith=os.path.getsize(packed))


if __name__ == "__main__":
    os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    src = sys.argv[1]
    os.makedirs("site/demos", exist_ok=True)
    demos, chart = [], []
    for id, name, file, show, what, alt, label in SHOWN:
        if show == "model":
            for m in MODELS:
                keep = f"site/demos/{m['file']}.pith"
                if os.path.exists(keep):
                    os.remove(keep)
                m.update(measure(os.path.join(src, m["file"]), keep))
                print(m["file"], m["raw"], m["pith"])
            demos.append(dict(id=id, name=name, show=show, set=MODELS))
            chart.append((label, f"{len(MODELS)} STL files", {k: sum(m[k] for m in MODELS) for k in ("raw", "gzip", "xz", "pith")}))
            continue
        keep = f"site/demos/{file}.pith"
        if os.path.exists(keep):
            os.remove(keep)
        m = measure(os.path.join(src, file), keep)
        demos.append(dict(id=id, name=name, file=file, show=show, what=what, alt=alt, **m))
        chart.append((label, file, m))
    for file, label in PACKED:
        chart.append((label, file, measure(os.path.join(src, file))))
    with open("site/demos/list.js", "w") as f:
        f.write("// Made by tools/gen-demos.py. Every size is a real measurement.\nwindow.PITH_DEMOS = " + json.dumps(demos, indent=1) + ";\n")
    chart.sort(key=lambda c: c[2]["pith"] / c[2]["raw"])
    rows = []
    for label, file, m in chart:
        left = 100 * m["pith"] / m["raw"]
        less = 100 - left
        said = f"{less:.0f}% smaller" if less >= 10 else f"{less:.1f}% smaller"
        rows.append(f'      <div tabindex="0" style="--w:{left:.1f}" data-tip="{m["raw"]:,} bytes, {m["pith"]:,} with pith, {m["xz"]:,} with xz"><b>{html.escape(label)}<small>{file}</small></b><i></i><span>{said}</span></div>')
        print(f'{file:16} {m["raw"]:>9} gzip {m["gzip"]:>8} xz {m["xz"]:>8} pith {m["pith"]:>8}  {said}')
    page = open("site/index.html").read()
    page, n = re.subn(r"(<!-- kinds -->\n).*?(    <!-- /kinds -->)", lambda k: k[1] + "\n".join(rows) + "\n" + k[2], page, flags=re.S)
    assert n == 1, "the marks for the chart are missing from site/index.html"
    open("site/index.html", "w").write(page)
