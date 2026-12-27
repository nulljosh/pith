"""Pith from Python. `make lib` builds the library it calls; PITH_LIB says where that is, if it has moved."""
import ctypes, os, sys

_built = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "libpith.dylib" if sys.platform == "darwin" else "libpith.so")
_lib = ctypes.CDLL(os.environ.get("PITH_LIB") or _built)
_bytes, _size = ctypes.POINTER(ctypes.c_char), ctypes.c_size_t
_lib.pith_pack.argtypes = [ctypes.c_char_p, _size, ctypes.c_int, ctypes.POINTER(_bytes), ctypes.POINTER(_size)]
_lib.pith_pack.restype = ctypes.c_char_p
_lib.pith_unpack.argtypes = [ctypes.c_char_p, _size, ctypes.POINTER(_bytes), ctypes.POINTER(_size)]
_lib.pith_unpack.restype = ctypes.c_char_p
_lib.pith_free_bytes.argtypes = [_bytes]
_lib.pith_free_bytes.restype = None


class PithError(Exception):
    """Why it could not be done, such as a damaged file."""


def _take(call, data, *options):
    data = bytes(memoryview(data))
    out, size = _bytes(), _size()
    why = call(data, len(data), *options, ctypes.byref(out), ctypes.byref(size))
    if why is not None:
        raise PithError(why.decode(errors="replace"))
    try:
        return out[:size.value]
    finally:
        _lib.pith_free_bytes(out)


def pack(data, smallest=False):
    """Pack bytes. smallest is what -s does: a smaller result, about ten times slower."""
    return _take(_lib.pith_pack, data, int(bool(smallest)))


def unpack(data):
    """The bytes that were packed. Raises PithError if they cannot all be had."""
    return _take(_lib.pith_unpack, data)
