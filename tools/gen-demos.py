#!/usr/bin/env python3
"""The files in the demo at the top of the site, and the chart of every kind of file.

    make && python3 tools/gen-demos.py <folder with the files named below>

Packs each file with ./pith, checks that it comes back the same, and measures the others beside it, each at its
strongest: gzip -9, zstd --ultra -22, brotli -q 11 -w 24 and the smaller of xz -9 and -9e. A song, a picture and a film
also meet the lossless formats made for them: FLAC, WebP and JPEG XL, FFV1 and H.265. Those keep every sample or pixel,
not the file's own bytes, and they win where they win: the page shows it. Needs zstd, brotli, flac, cwebp, cjxl and
ffmpeg. Writes site/demos/*.pith and site/demos/list.js, and puts the chart into site/index.html between its two marks.
Where each file came from is in site/demos/SOURCES.md."""
import filecmp, html, json, os, re, subprocess, sys, tempfile

# id, tab, file, how the page shows it, a line about it, words for a screen reader, and its name in the chart
SHOWN = [
    ("3d", "3D", "", "model", "", "", "3D models"),
    ("song", "Song", "march.wav", "song", "Sousa's Jack Tar, US Marine Band, as WAV. FLAC keeps every sample too.", "", "a song, as WAV"),
    ("picture", "Picture", "orange.bmp", "picture", "An orange cut in half, as BMP. WebP and JPEG XL keep every pixel here.", "A ridged orange beside the same fruit cut in half", "a picture, as BMP"),
    ("jpg", "JPEG", "orange.jpg", "picture", "The same orange as a JPEG, the way a camera saves a photo. Pith writes its numbers again, tighter.", "A ridged orange beside the same fruit cut in half", "a JPEG photo"),
    ("png", "PNG", "orange.png", "picture", "The same orange as a PNG, which is packed already. Pith opens it first.", "A ridged orange beside the same fruit cut in half", "a PNG"),
    ("game", "Game", "hohohorde.wasm", "game", "Ho Ho Horde, our Christmas game, with our other games inside.", "Ho Ho Horde, the game. Arrow keys to move, Enter to choose.", "a game"),
    ("film", "Film", "gertie.y4m", "film", "Gertie the Dinosaur, 1914. FFV1 and H.265 keep every pixel here.", "Gertie, a dinosaur drawn in ink, moving", "a cartoon, as frames"),
    ("sheet", "Spreadsheet", "kennedy.xls", "sheet", "An old Excel sheet that compressors are tested on.", "", "a spreadsheet"),
    ("text", "Text", "alice.txt", "text", "Alice in Wonderland, the whole book.", "", "a book"),
]
# the 3D tab has a few: name, file, line, words for a screen reader, a colour if the file has none, and where to look from
MODELS = [
    dict(name="Orange", file="orange.stl", what="An orange, cut open. The colours are in the file.", alt="An orange cut in half, one half tipped open like a lid.", look=[.5, .42], gloss=.22),
    dict(name="Asteroid", file="toutatis.stl", what="The asteroid Toutatis, a 3D print file from NASA.", alt="The asteroid Toutatis, a lumpy rock, tumbling slowly.", ink=[.56, .53, .5], rock=True, zoom=.98, stuff="rock", spin=[.35, 1.3, .6]),
    dict(name="Wrench", file="wrench.stl", what="A wrench NASA emailed to the space station in 2014, to print there.", alt="A ratchet wrench.", ink=[.72, .74, .78], look=[.4, 1.0], spin=[1, 0, .7], zoom=.98, stuff="spark", gloss=.5),
    dict(name="Galileo", file="galileo.stl", what="Galileo, the spacecraft that orbited Jupiter.", alt="The Galileo spacecraft, with its dish and booms.", ink=[.86, .87, .9], spin=[0, 0, 1.6], mid=[0, 0, .34], stuff="star", gloss=.35),
    dict(name="Wing", file="wing.stl", what="A chicken wing, sauced. Not an asteroid. Throw it.", alt="A chicken drumette covered in orange sauce, the bone sticking out, rolling over.", look=[.5, .35], spin=[1.5, 0, 0], stuff="sauce", gloss=.6, soft=True, gag=True),
    # the junk drawer, all from tools/gen-junk.py
    dict(name="Battery", file="battery.stl", what="A battery. It was in the drawer. It is probably flat.", alt="A fat black battery with an orange top and Pith lettered down the side, rolling.", look=[.45, .3], spin=[1.6, 0, 0], stuff="spark", gloss=.7, gag=True, drawer=True),
    dict(name="Duck", file="duck.stl", what="A rubber duck. Every drawer has one.", alt="A yellow rubber duck with an orange bill, turning.", look=[-.6, .25], stuff="bubble", gloss=.6, gag=True, drawer=True),
    dict(name="Cap", file="cap.stl", what="A bottle cap. No bottle.", alt="A red bottle cap with a white star, tumbling.", look=[.2, .9], spin=[1.1, 0, .5], zoom=1, stuff="bubble", gloss=.6, gag=True, drawer=True),
    dict(name="Bulb", file="bulb.stl", what="A light bulb. It may still work.", alt="A light bulb with a screw base, turning.", look=[.3, .15], spin=[.5, .3, 1.2], stuff="star", gloss=.9, gag=True, drawer=True),
    dict(name="Pin", file="pin.stl", what="A push pin. Mind your thumb.", alt="A blue push pin with a steel point, tumbling.", look=[.3, .5], spin=[.8, .5, .6], stuff="spark", gloss=.6, gag=True, drawer=True),
    dict(name="Die", file="die.stl", what="One die. The other one is under the couch.", alt="A white die with a red spot for the one, tumbling.", look=[.6, .5], spin=[.7, .9, .4], zoom=1, stuff="scrap", gloss=.5, gag=True, drawer=True),
    dict(name="Plunger", file="plunger.stl", what="A plunger. We do not talk about it.", alt="A plunger with a red rubber cup and a wooden handle, turning.", look=[.4, .3], spin=[.5, .4, 1], stuff="drop", gloss=.4, soft=True, gag=True, drawer=True),
    dict(name="Key", file="key.stl", what="A house key. Not to this house.", alt="A brass door key with a round head, turning over.", look=[.4, .5], spin=[.5, .2, 1.1], stuff="star", gloss=.9, gag=True, drawer=True),
    dict(name="Teeth", file="teeth.stl", what="False teeth. Nobody has asked for them.", alt="A set of false teeth, pink gums and white teeth, a little open.", look=[.35, .2], stuff="drop", gloss=.8, gag=True, drawer=True),
    dict(name="Roll", file="roll.stl", what="Toilet paper, one sheet loose. Over, not under.", alt="A roll of toilet paper with a loose sheet hanging off the front.", look=[.7, .3], stuff="scrap", gloss=.08, gag=True, drawer=True),
]
PACKED = [("paper.docx", "a Word file"), ("march.mp3", "an MP3"), ("gertie.mp4", "an MP4")]     # chart only: packed before Pith sees them


def out(*cmd):
    return len(subprocess.run(cmd, check=True, stdout=subprocess.PIPE).stdout)


def made(to, *cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return os.path.getsize(to)


def own(path, show, tmp):
    """The lossless formats made for this kind of file, as [name, bytes]."""
    t = lambda name: os.path.join(tmp, name)
    if show == "song":
        return [["FLAC", made(t("a.flac"), "flac", "-8", "-e", "-p", "-s", "-f", "-o", t("a.flac"), path)]]
    if path.endswith(".jpg"):   # JPEG XL can repack a JPEG and give the same file back
        return [["JPEG XL", made(t("p.jxl"), "cjxl", path, t("p.jxl"), "--lossless_jpeg=1", "-e", "9", "--quiet")]]
    if show == "picture":
        made(t("p.png"), "ffmpeg", "-v", "error", "-y", "-i", path, t("p.png"))
        return [["WebP", made(t("p.webp"), "cwebp", "-quiet", "-lossless", "-z", "9", t("p.png"), "-o", t("p.webp"))],
                ["JPEG XL", made(t("p.jxl"), "cjxl", t("p.png"), t("p.jxl"), "-d", "0", "-e", "9", "--quiet")]]
    if show == "film":
        return [["FFV1", made(t("f.mkv"), "ffmpeg", "-v", "error", "-y", "-i", path, "-c:v", "ffv1", "-level", "3", "-coder", "1", "-context", "1", "-g", "600", t("f.mkv"))],
                ["H.265", made(t("h.mkv"), "ffmpeg", "-v", "error", "-y", "-i", path, "-c:v", "libx265", "-x265-params", "lossless=1:log-level=none", "-preset", "veryslow", t("h.mkv"))]]
    return []


def measure(path, keep=None, show=""):
    with tempfile.TemporaryDirectory() as tmp:
        packed, back = keep or os.path.join(tmp, "p"), os.path.join(tmp, "b")
        subprocess.run(["./pith", "c", path, packed], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["./pith", "d", packed, back], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        assert filecmp.cmp(path, back, shallow=False), path + " came back different"
        m = dict(raw=os.path.getsize(path), gzip=out("gzip", "-9", "-n", "-c", path), xz=min(out("xz", "-9", "-c", path), out("xz", "-9e", "-c", path)), pith=os.path.getsize(packed))
        m["rivals"] = [["gzip", m["gzip"]], ["zstd", out("zstd", "--ultra", "-22", "-q", "-c", path)], ["Brotli", out("brotli", "-q", "11", "-w", "24", "-c", path)], ["xz", m["xz"]]] + own(path, show, tmp)
        return m


def best(m):
    return min(m["rivals"], key=lambda r: r[1])


def size(n):
    """As size() in demos.js writes it: halves go up."""
    return f"{int(n / 1e3 + .5)} KB" if n < 999500 else f"{n / 1e6 + 1e-9:.2f} MB"


def card(page, demos):
    """The demo as it first opens, in the HTML itself: what a slow line or a reader without scripts gets."""
    d = demos[0]["set"][0]
    less = 100 * (1 - d["pith"] / d["raw"])
    said = f"{less:.1f}" if less > 99 or less < 10 else f"{int(less + .5)}"
    tabs = "".join(f'<button type="button" id="kind-{t["id"]}" data-id="{t["id"]}" role="tab" aria-controls="stage" aria-selected="{"true" if i == 0 else "false"}">{t["name"]}</button>' for i, t in enumerate(demos))
    field = sorted(d["rivals"] + [["pith", d["pith"], "us"]], key=lambda r: -r[1])
    bars = "".join(f'<div class="{r[2] if len(r) > 2 else ""}" style="--w:{max(.5, 100 * r[1] / field[0][1]):.1f}"><b>{r[0]}</b><i></i><span>{size(r[1])}</span></div>' for r in field)
    for pattern, inside in [(r'(<span id="big">)[^<]*(</span>)', size(d["raw"])), (r'(<span id="small">)[^<]*(</span>)', size(d["pith"])),
                            (r'(<div class="tabs" id="kinds"[^>]*>).*?(</div>)', tabs), (r'(<p class="was" id="was">).*?(</p>)', size(d["raw"])),
                            (r'(<b id="now">).*?(</b>)', size(d["pith"])), (r'(<span id="pct">).*?(</span>)', said + "% smaller"),
                            (r'(<p class="what" id="what">).*?(</p>)', html.escape(d["what"])), (r'(<div class="bars" id="sizes">).*?(</div>)(?=<p class="how")', None)]:
        if inside is None:
            page, n = re.subn(r'(<div class="bars" id="sizes">).*?(</div>)(?=<p class="how")', lambda k: k[1] + bars + k[2], page)
        else:
            page, n = re.subn(pattern, lambda k: k[1] + inside + k[2], page)
        assert n == 1, "missing from site/index.html: " + pattern
    return page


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
            real = [m for m in MODELS if not m.get("gag")]                  # the chart leaves the wing and the junk out
            both = {k: sum(m[k] for m in real) for k in ("raw", "gzip", "xz", "pith")}
            both["rivals"] = [[r[0], sum(m["rivals"][i][1] for m in real)] for i, r in enumerate(real[0]["rivals"])]
            chart.append((label, f"{len(real)} STL files", both))
            continue
        keep = f"site/demos/{file}.pith"
        if os.path.exists(keep):
            os.remove(keep)
        m = measure(os.path.join(src, file), keep, show)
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
        rows.append(f'      <div tabindex="0" style="--w:{left:.1f}" data-tip="{m["raw"]:,} bytes, {m["pith"]:,} with pith, {best(m)[1]:,} with {best(m)[0]}"><b>{html.escape(label)}<small>{file}</small></b><i></i><span>{said}</span></div>')
        print(f'{file:16} {m["raw"]:>9} pith {m["pith"]:>8}  {said}   ' + "  ".join(f"{n} {b}" for n, b in m["rivals"]))
    page = open("site/index.html").read()
    page, n = re.subn(r"(<!-- kinds -->\n).*?(    <!-- /kinds -->)", lambda k: k[1] + "\n".join(rows) + "\n" + k[2], page, flags=re.S)
    assert n == 1, "the marks for the chart are missing from site/index.html"
    page = card(page, demos)
    open("site/index.html", "w").write(page)
