# QWER

QWER lists the contents of a directory on Windows and Linux. It defaults to the current directory.
Directories appear first, sorted with ASCII case folded and the original spelling as a tiebreaker.
Other entries keep their directory order. Colors are enabled on supported terminals.

## Why the name?

Pronounced (/kwer/), rhymes with `were`, it was chosen as those keys are in a direct line on a keyboard (usually). It doesn't stand
for anything.

## Flags

| Flag | Action |
| --- | --- |
| `-a` | Include entries whose names start with a dot |
| `-l` | Show mode, hard links, owner, group, size, and local modification time |
| `-h` | Use human-readable sizes in a long listing |
| `-n` | Disable colors |

## Build and run

Install [Cloth and Shuttle](https://github.com/iso2t/Cloth) with C interop support,
the matching Clang, and a C linker driver. On Windows use the MinGW-w64 toolchain.
From the repository root, build QWER or run it with grouped flags and an optional path.

```sh
shuttle build
shuttle run -- -alh .
```

The listing and formatting code is in [src](src). File sizes are 64-bit on both platforms.
The Windows adapter uses wide-character filesystem, account, and console APIs, and writes UTF-8
when output is redirected. On Linux, QWER preserves filename bytes within a listing.
Cloth expects command-line arguments in UTF-8.

## Compare with the C version

[qwer.c](qwer.c) is the original reference implementation. After `shuttle build`,
pass the executable path printed by Shuttle to the Python comparison script.
These examples use the 64-bit Linux and MinGW-w64 target directories.

```sh
python3 tests/compare.py build/x86_64-unknown-linux-gnu/qwer
python tests/compare.py build/x86_64-w64-windows-gnu/qwer.exe
```

The script compiles the C reference on the host and compares output, diagnostics, and exit
status on temporary directories. It also checks Unicode Windows paths and Linux terminal colors.
