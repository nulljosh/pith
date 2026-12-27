"""The same cases through every binding: C, Python, Rust and Swift. They must agree with the command, byte for byte.

Each has a small program in tests/bindings that does the same job, so the cases are written once, here.
A language with no compiler on this machine is skipped, and says so."""
import os, shutil, subprocess, sys

BUILD = os.path.abspath("build")
RPATH = "-Wl,-rpath," + BUILD
CC = os.environ.get("CC", "cc")
PROGRAMS = {
    "C": ([CC, "-std=c99", "-Wall", "-Wextra", "-o", "build/bind_c", "tests/bindings/main.c", "-L", BUILD, "-lpith", RPATH], ["build/bind_c"]),
    "Python": (None, [sys.executable, "tests/bindings/main.py"]),
    "Rust": (["rustc", "--edition", "2021", "-o", "build/bind_rust", "tests/bindings/main.rs", "-L", BUILD, "-C", "link-arg=" + RPATH], ["build/bind_rust"]),
    "Swift": (["swiftc", "-swift-version", "5", "-I", "bindings", "-o", "build/bind_swift", "bindings/Pith.swift", "tests/bindings/main.swift",
               "-L", BUILD, "-lpith", "-Xlinker", "-rpath", "-Xlinker", BUILD], ["build/bind_swift"]),
}
failures = 0


def check(bad, what):
    global failures
    print(("FAIL " if bad else "PASS ") + what + (": " + ", ".join(bad) if bad else ""))
    failures += bool(bad)


def run(command, data=b""):
    return subprocess.run(command, input=data, capture_output=True)


def pith(*args, data=b""):
    r = run(["./pith", *args], data)
    if r.returncode:
        sys.exit(f"FAIL ./pith {' '.join(args)}: {r.stderr.decode(errors='replace')}")
    return r.stdout


def main():
    frozen = {}
    for name in [line.split()[0] for line in open("tests/frozen/sums")]:
        packed = open(f"tests/frozen/{name}.pith", "rb").read()
        frozen[name] = (packed, pith("d", "-", "-", data=packed))
    packs = []
    for name in ("empty", "byte", "text", "rows", "noise", "x86", "mesh-stl", "mesh-ply"):
        raw = frozen[name][1]
        packs.append((name, raw, pith("c", "-", "-", data=raw), pith("c", "-s", "-", "-", data=raw)))
    good = next(usual for name, _, usual, _ in packs if name == "text")
    refused = {
        "nothing at all": (b"", "not a pith file"),
        "some other file": (b"oranges, not pith", "not a pith file"),
        "a later version": (good[:4] + b"\xff" + good[5:], "packed by a different version of pith"),
        "cut short": (good[:-3], "truncated input"),
        "a wrong checksum": (good[:-1] + bytes([good[-1] ^ 1]), "blocks missing at the end"),
        "something added": (good + b"x", "extra bytes after the end"),
    }

    for language, (build, program) in PROGRAMS.items():
        if build:
            if not shutil.which(build[0]):
                print(f"SKIP {language}: no {build[0]} here")
                continue
            r = run(build)
            if r.returncode:
                check([(r.stdout + r.stderr).decode(errors="replace")], f"{language} builds")
                continue

        def gives(how, data, want):
            r = run(program + [how], data)
            return r.returncode == 0 and r.stdout == want

        bad = []
        for name, raw, usual, small in packs:
            bad += [f"{name} {how}" for how, data, want in (("c", raw, usual), ("s", raw, small), ("d", usual, raw), ("d", small, raw)) if not gives(how, data, want)]
        check(bad, f"{language} packs to the same bytes as the command, and back")
        check([name for name, (packed, raw) in frozen.items() if not gives("d", packed, raw)], f"{language} opens every frozen file")
        bad = []
        for name, (data, why) in refused.items():
            r = run(program + ["d"], data)
            if r.returncode != 1 or r.stdout or r.stderr.decode(errors="replace").strip() != why:
                bad.append(f"{name} ({r.returncode}, {r.stderr})")
        check(bad, f"{language} refuses damaged input and says why")
    sys.exit(1 if failures else 0)


main()
