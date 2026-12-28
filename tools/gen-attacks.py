"""Files made to do harm, for mac/attack.sh: gen-attacks.py <pith> <work folder> <outside folder>."""
import io, os, random, subprocess, sys, tarfile

pith, work, outside = sys.argv[1], sys.argv[2], sys.argv[3]
F, D, L = tarfile.REGTYPE, tarfile.DIRTYPE, tarfile.SYMTYPE


def pack(data):
    return subprocess.run([pith, "c", "-", "-"], input=data, capture_output=True, check=True).stdout


def folder(entries):
    """A folder archive the way pith writes one, holding whatever we like."""
    b = io.BytesIO()
    long = any(len(e[0]) > 99 for e in entries)
    t = tarfile.open(fileobj=b, mode="w", format=tarfile.PAX_FORMAT if long else tarfile.USTAR_FORMAT)
    for name, kind, body in entries:
        i = tarfile.TarInfo(name)
        i.type, i.mode = kind, 0o755
        if kind == F:
            i.size = len(body)
            t.addfile(i, io.BytesIO(body))
        else:
            i.linkname = body or ""
            t.addfile(i)
    note = b"23 comment=pith folder\n"
    h = bytearray(512)
    h[:10] = b"pax_header"
    h[100:108], h[108:116], h[116:124] = b"0000644\0", b"0000000\0", b"0000000\0"
    h[124:136], h[136:148] = b"%011o\0" % len(note), b"%011o\0" % 0
    h[156:157], h[257:265] = b"g", b"ustar\x0000"
    h[148:156] = b"%06o\0 " % (sum(h) + 8 * 32)
    return pack(bytes(h) + note.ljust(512, b"\0") + b.getvalue() + bytes(1024))


def save(name, data):
    open(os.path.join(work, name), "wb").write(data)


u32 = lambda n: n.to_bytes(4, "little")
bomb = b"PITH\x0b" + (b"\x01" + u32(64 << 20) + u32(6) + u32(0) + b"\0" * 6) * 500 + b"\0" + u32(0)
save("bomb.pith", bomb)
save("climbs out.pith", folder([("a", D, None), ("a/../../evil", F, b"x")]))
save("full path.pith", folder([("a", D, None), (outside + "/evil", F, b"x")]))
save("through a link.pith", folder([("a", D, None), ("a/l", L, outside), ("a/l/evil", F, b"x")]))
save("link for a root.pith", folder([("a", L, outside)]))
save("20,000 deep.pith", folder([("a", D, None), ("a" + "/b" * 20000, D, None)]))
save("1,500 deep.pith", folder([("a", D, None), ("a" + "/b" * 1500, D, None)]))
save("not ours.pith", b"MZ\x90\0" + os.urandom(4000))
save("future.pith", b"PITH\xff" + os.urandom(400))
save("cut short.pith", pack(b"start in the middle\n" * 4000)[:-9])
save("thirty megabytes.pith", pack(b"\0" * (30 << 20)))
save("planted.pith", pack(os.urandom(48 << 20)))
os.mkfifo(os.path.join(work, "pipe.pith"))
os.mkfifo(os.path.join(work, "pipe"))
save("locked.txt", b"secret")
os.chmod(os.path.join(work, "locked.txt"), 0)
save("x" * 250 + ".txt", b"a long name\n" * 50)
save("line\nbreak \u202egnp.exe \x1b[2J.txt", b"an odd name\n" * 50)
os.mkdir(os.path.join(work, "loop"))
os.symlink("..", os.path.join(work, "loop", "up"))
os.symlink("loop", os.path.join(work, "loop", "self"))
save("loop/inside.txt", b"hello\n")
good = pack(open(__file__, "rb").read() * 20)
# A JPEG has its own reader, so it is damaged too.
photo = pack(open(os.path.join(os.path.dirname(__file__), "..", "tests", "jpeg", "progressive.jpg"), "rb").read())
rng = random.Random(7)
for i in range(150):
    b = bytearray(photo if i % 3 == 0 else good)
    for _ in range(rng.randint(1, 4)):
        b[rng.randrange(len(b))] ^= 1 << rng.randrange(8)
    if i % 5 == 0:
        del b[rng.randrange(len(b)):]
    save("fuzz %03d.pith" % i, bytes(b))
