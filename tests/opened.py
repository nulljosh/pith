"""PNG, ZIP and Word files are opened, and come back byte for byte."""
import glob, io, os, struct, subprocess, sys, tempfile, zipfile, zlib

failures = 0


def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    failures += not ok


def pith(*args, data=None):
    return subprocess.run(["./pith", *args], input=data, capture_output=True)


def deflate(body, level, memory=8, strategy=zlib.Z_DEFAULT_STRATEGY, bits=15):
    z = zlib.compressobj(level, zlib.DEFLATED, bits, memory, strategy)
    return z.compress(body) + z.flush()


def chunk(name, body):
    return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name + body))


def png(width, height, packed, cut):
    head = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    data = b"".join(chunk(b"IDAT", packed[i:i + cut]) for i in range(0, len(packed), cut))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + data + chunk(b"IEND", b"")


def zipped(files, level=6):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED, compresslevel=level) as z:
        for name, body in files:
            z.writestr(zipfile.ZipInfo(name), body, zipfile.ZIP_DEFLATED, level)
    return b.getvalue()


text = b"".join(open(p, "rb").read() for p in sorted(glob.glob("src/*.hpp")))
width, height = 200, 150
rows = b"".join(b"\1" + bytes((x * y // 40 + c * 9 + (x * 7 + y * 3) % 5) & 255 for x in range(width) for c in range(3)) for y in range(height))

# Other builds of zlib, Apple's for one, choose differently. Those files still
# have to come back, but only the original can be promised to open.
original = sys.platform == "linux"


def try_file(what, body, *options):
    packed = pith("c", *options, "-", "-", data=body).stdout
    back = pith("d", "-", "-", data=packed)
    check(back.returncode == 0 and back.stdout == body, what + " comes back byte for byte")
    if original:
        # The kind of the first block, and code 30 for one that is opened.
        check(packed[4] == 14 and packed[5] == 1 and packed[18] == 30, f"{what} is opened ({len(body)} to {len(packed)} bytes)")


for level in range(1, 10):
    try_file(f"a ZIP, level {level}", zipped([("a.txt", text), ("b.txt", text[5000:40000])], level))
    try_file(f"a PNG, level {level}", png(width, height, deflate(rows, level, 8, zlib.Z_FILTERED), 8192))
try_file("a PNG in one chunk, with more memory", png(width, height, deflate(rows, 6, 9), 1 << 30))
word = [("[Content_Types].xml", b"<Types/>" * 200), ("word/document.xml", b"<w:p>" + text[:90000] + b"</w:p>"),
        ("word/media/image1.png", png(width, height, deflate(rows, 9), 8192))]
try_file("a Word file", zipped(word))
try_file("a Word file, the small way", zipped(word), "-s")

for what, body in {
    "cut short": zipped(word)[:20000],
    "a ZIP of noise": zipped([("noise", os.urandom(50000))]),
    "a ZIP of nothing": zipped([]),
    "a PNG with a damaged middle": (lambda b: b[:3000] + b"\0" * 40 + b[3040:])(png(width, height, deflate(rows, 6), 8192)),
    "a header and no more": b"PK\3\4",
    "a PNG that stops at once": b"\x89PNG\r\n\x1a\n",
}.items():
    packed = pith("c", "-", "-", data=body).stdout
    check(pith("d", "-", "-", data=packed).stdout == body, what + ": still comes back")

with tempfile.TemporaryDirectory() as top:
    os.mkdir(top + "/in")
    files = {"letter.docx": zipped(word), "picture.png": word[2][1], "notes.txt": text}
    for name, body in files.items():
        with open(f"{top}/in/{name}", "wb") as f:
            f.write(body)
    ok = pith("c", top + "/in", top + "/in.pith").returncode == 0 and pith("d", top + "/in.pith", top + "/out").returncode == 0
    check(ok and all(open(f"{top}/out/{name}", "rb").read() == body for name, body in files.items()), "a folder with them in it")

sys.exit(1 if failures else 0)
