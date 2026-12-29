#!/usr/bin/env python3
"""The second reader (tools/unpith.py, written to docs/format.md) must give the
same bytes as pith, on the frozen files whose kinds of block it covers."""
import subprocess
import sys

COVERED = ["empty", "byte", "text", "rows", "wave", "lines", "noise", "columns", "x86", "arm", "binary", "sound",
           "mesh-stl", "mesh-ply"]


def output(*command):
    return subprocess.run(command, stdout=subprocess.PIPE, check=True).stdout


for name in COVERED:
    path = "tests/frozen/%s.pith" % name
    if output(sys.executable, "-I", "tools/unpith.py", path) != output("./pith", "d", path, "-"):
        sys.exit("FAIL the second reader and pith differ on " + path)
print("PASS a second reader agrees byte for byte (%d frozen files)" % len(COVERED))
