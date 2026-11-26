#!/usr/bin/env python3
"""Writes the program icon bin/Solitaire.info (classic Workbench icon).

For now the icon uses the "tiles" motif of amiga-devkit; an own motif
(cards) in all three styles can follow with amigaicons.register(). The
tool types are written disabled, so the icon shows what can be set.

Usage: tools/mkicon.py [path without .info]   (default: bin/Solitaire)
"""
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "amiga-devkit", "tools"))
from amigaicons import WBTOOL, write_icon  # noqa: E402

TOOLTYPES = (
    "(GAME=Klondike)",
    "(CARDS=HiRes)",
    "(TABLECOLOR=006A2A)",
    "(PUBSCREEN=Workbench)",
    "(WIDTH=480)",
    "(HEIGHT=360)",
)


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "bin", "Solitaire")
    write_icon(path, "Classic", "tiles", WBTOOL, tooltypes=TOOLTYPES, stack=32768)


if __name__ == "__main__":
    main()
