# QWER
QWER is an OS agnostic local file display tool written purely in C. It allows displaying all files in a given directory (either implicitly or explicitly) to be displayed in the command line.

ANSI colors are supported on terminals that support colors.

## Why the name?
Pronounced (/kwer/), rhymes with `were`, it was chosen as those keys are in a direct line on a keyboard (usually). It doesn't stand
for anything.

## Flags
| Flag | Action |
| --- | --- |
| `a` | Show all files in directory |
| `l` | Long format for displaying file ownership and permissions |
| `h` | Human readable file sizes, explicitly for `-l` flag |
| `n` | Removes colors from displaying |

## Compiling
QWER was developed on Windows using Zed, compiled with gcc for x86_64 systems. It **should** support unix/gnu based systems without
modification.