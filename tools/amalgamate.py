#!/usr/bin/env python3
"""Build the standalone single-file edition of VOIDCASTER.

The modular src/ tree remains canonical.  This script removes local and system
#includes, inlines the headers in dependency order, and appends the translation
units so the result is one self-contained C11 file.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
OUT = ROOT / "voidcaster.c"

SECTIONS = [
    "src/common.h",
    "src/textures.h",
    "src/world.h",
    "src/render.h",
    "src/terminal.h",
    "src/textures.c",
    "src/world.c",
    "src/render.c",
    "src/terminal.c",
    "src/main.c",
]

PREAMBLE = """/*
 * VOIDCASTER - single-file edition
 *
 * The complete engine and game in one C11 translation unit.
 * Generated from the modular sources in src/ by tools/amalgamate.py.
 * Edit the sources under src/, then run `make amalgamate`.
 *
 * Build:
 *   cc -std=c11 -O2 voidcaster.c -lm -o voidcaster-single
 *
 * Run:
 *   ./voidcaster-single
 *
 * Headless:
 *   ./voidcaster-single --snapshot chamber.ppm --width 960 --height 540
 *   ./voidcaster-single --bench 200 --width 640 --height 360
 */

#define _DEFAULT_SOURCE

#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <sys/ioctl.h>

"""


def strip_includes(text: str) -> str:
    lines = []
    for line in text.splitlines():
        stripped = line.lstrip()
        if stripped.startswith("#include "):
            continue
        if stripped == "#define _DEFAULT_SOURCE":
            continue
        lines.append(line)
    return "\n".join(lines).rstrip() + "\n"


def main() -> None:
    pieces = [PREAMBLE]
    for relative in SECTIONS:
        path = ROOT / relative
        text = strip_includes(path.read_text(encoding="utf-8"))
        pieces.append(
            "\n/* " + "=" * 74 + "\n"
            f" * {relative}\n"
            " * " + "=" * 74 + " */\n\n" + text
        )

    result = "".join(pieces)
    # Collapse accidental runs of more than two blank lines at section joins.
    lines = []
    blank = 0
    for line in result.splitlines():
        if line.strip() == "":
            blank += 1
            if blank > 2:
                continue
        else:
            blank = 0
        lines.append(line)
    OUT.write_text("\n".join(lines).rstrip() + "\n", encoding="utf-8")
    print(f"wrote {OUT} ({len(lines)} lines)")


if __name__ == "__main__":
    main()
