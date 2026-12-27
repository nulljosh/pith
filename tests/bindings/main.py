"""stdin to stdout through the Python binding: c packs, s packs smallest, d unpacks."""
import os, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "bindings"))
import pith

data = sys.stdin.buffer.read()
try:
    out = pith.unpack(data) if sys.argv[1] == "d" else pith.pack(data, smallest=sys.argv[1] == "s")
except pith.PithError as e:
    sys.exit(str(e))
sys.stdout.buffer.write(out)
