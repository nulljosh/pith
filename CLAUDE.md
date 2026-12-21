# pith

Middle-out block compressor in C++17, inspired by Silicon Valley. Public repo `nulljosh/pith`, Apache 2.0.

## Layout
- `src/sais.hpp`: suffix array (SA-IS).
- `src/bwt.hpp`: Burrows-Wheeler transform and its inverse.
- `src/interp.hpp`: bit I/O and binary interpolative coding, the middle-out part.
- `src/codec.hpp`: block codec, container format, CRC-32.
- `src/main.cpp`: the `pith` command (`c`, `d`, `bench`). Only `bench` uses zlib.
- `tests/test.cpp`, `tests/cli.sh`: run with `make test`, print PASS or FAIL.
- `docs/whitepaper.md`: the design and the measured results.

## Rules
- The format is version 1. Any change to the bit stream bumps `kVersion`.
- Numbers in the README and whitepaper are measured on the Canterbury corpus (11 files, 2,810,784 bytes). Re-run `./pith bench` on it and update both when the codec changes.
- The decoder must refuse damaged input, never crash. Keep the damage test passing.
- Never use the show's names or logo. The name is pith.
