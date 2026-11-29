#!/usr/bin/env python3
"""Builds the Aminet archive dist/Solitude.lha from the built tree (make dist).

dist/Solitude/ holds the program with its rules, card sets, sounds and catalogs as
in bin/ (it runs from the archive), the AmigaGuide help Solitude.guide next to
the program, the Aminet readme, LICENSE, the
documentation (README*.md converted to ISO-8859-1) and the sources, which
build without git (amiga-devkit is copied along). Every file and drawer
gets a classic icon; the program icon is written fresh by tools/mkicon.py
(bin/Solitude.info may hold the settings of a test run: Save settings
writes into it), so it has all tool types disabled, with their defaults. The common parts come from amiga-devkit/tools/distlib.py.
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "amiga-devkit", "tools"))
from amigaicons import WBDRAWER, WBPROJECT, write_icon  # noqa: E402
from distlib import copy, copytree, copy_devkit, latin1_copy, pack  # noqa: E402

NAME = "Solitude"
# file name on Aminet: mods/purg/Solitude.lha (a music module) is there
# already, and Aminet updates an upload by its file name
AMINET = "Solitude-AG"
DIST = os.path.join(ROOT, "dist")
PKG = os.path.join(DIST, NAME)
MULTIVIEW = "SYS:Utilities/MultiView"


def b(*p):
    """A path in the repository."""
    return os.path.join(ROOT, *p)


def main():
    shutil.rmtree(DIST, ignore_errors=True)
    os.makedirs(PKG)

    copy(b("package", NAME + ".readme"), os.path.join(PKG, NAME + ".readme"))
    copy(b("LICENSE"), os.path.join(PKG, "LICENSE"))
    copy(b("bin", NAME), os.path.join(PKG, NAME))
    subprocess.run([sys.executable, b("tools", "mkicon.py"), os.path.join(PKG, NAME)], check=True)
    copy(b("bin", NAME + ".guide"), os.path.join(PKG, NAME + ".guide"))
    for d in ("Rules", "Cards", "Sounds", "Catalogs"):
        copytree(b("bin", d), os.path.join(PKG, d))
    docs = os.path.join(PKG, "Docs")
    for name in ("README.md", "README.de.md"):      # they link to each other
        latin1_copy(b(name), os.path.join(docs, name))

    # sources in the layout of the repository, so "make" works there
    src = os.path.join(PKG, "Source")
    for d in ("src", "test", "tools", "rules", "cards", "sounds", "catalogs", "guide", "package"):
        copytree(b(d), os.path.join(src, d), ignore=("__pycache__", "hosttest", "*.png"))
    for f in ("Makefile", "README.md", "README.de.md", "TECHNICAL.md", "CLAUDE.md", "LICENSE"):
        copy(b(f), os.path.join(src, f))
    copy_devkit(os.path.join(src, "amiga-devkit"))

    # classic icons: the package drawer, the drawers in it, the texts
    write_icon(PKG, "Classic", "drawer", WBDRAWER)
    langs = ["Catalogs/" + l for l in sorted(os.listdir(os.path.join(PKG, "Catalogs")))]
    for d in ["Rules", "Cards", "Sounds", "Catalogs", "Docs", "Source"] + langs:
        write_icon(os.path.join(PKG, d), "Classic", "drawer", WBDRAWER)
    for path, role in ((NAME + ".readme", "readme"), (NAME + ".guide", "readme"), ("LICENSE", "license"),
                       ("Docs/README.md", "readme"), ("Docs/README.de.md", "readme")):
        write_icon(os.path.join(PKG, path), "Classic", role, WBPROJECT, default_tool=MULTIVIEW)

    pack(DIST, NAME)
    # the same archive and readme under the Aminet name
    for ext in (".lha", ".readme"):
        shutil.copy2(os.path.join(DIST, NAME + ext), os.path.join(DIST, AMINET + ext))
    print("Aminet:", AMINET + ".lha", AMINET + ".readme")


if __name__ == "__main__":
    main()
