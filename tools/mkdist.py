#!/usr/bin/env python3
"""Builds the Aminet archive dist/Solitude.lha from the built tree (make dist).

dist/Solitude/ holds the program with its rules, card sets, sounds and catalogs as
in bin/ (it runs from the archive), the AmigaGuide help Solitude.guide next to
the program, the Aminet readme, LICENSE, the
documentation (README*.md converted to ISO-8859-1) and the sources, which
build without git (amiga-devkit is copied along). The common parts come
from amiga-devkit/tools/distlib.py.

Icons: all files and drawers have the icons by Martin "Mason" Merz
(masonicons/: Solitude.info is the package drawer, below Solitude/ every
icon lies where its file lies in the archive). Icons/ holds two complete
sets, Mason (these) and Classic (our four-colour icons from amigaicons.py),
each with a script Use<Set>Icons that copies it over the package. The program icon is written fresh by tools/mkicon.py
(bin/Solitude.info may hold the settings of a test run: Save settings
writes into it), so it has all tool types disabled, with their defaults.
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "amiga-devkit", "tools"))
from amigaicons import WBDRAWER, WBPROJECT, write_icon  # noqa: E402
from mkicon import MASON, MASON_DRAWER  # noqa: E402
from distlib import copy, copytree, copy_devkit, latin1_copy, pack  # noqa: E402

NAME = "Solitude"
# file name on Aminet: mods/purg/Solitude.lha (a music module) is there
# already, and Aminet updates an upload by its file name
AMINET = "Solitude-AG"
DIST = os.path.join(ROOT, "dist")
PKG = os.path.join(DIST, NAME)
MULTIVIEW = "SYS:Utilities/MultiView"
DRAWER_ICON = NAME + "-Drawer"      # Icons/<Set>/: icon of the package drawer


def b(*p):
    """A path in the repository."""
    return os.path.join(ROOT, *p)


def main():
    shutil.rmtree(DIST, ignore_errors=True)
    os.makedirs(PKG)

    copy(b("package", NAME + ".readme"), os.path.join(PKG, NAME + ".readme"))
    copy(b("LICENSE"), os.path.join(PKG, "LICENSE"))
    copy(b("bin", NAME), os.path.join(PKG, NAME))
    copy(b("bin", NAME + ".guide"), os.path.join(PKG, NAME + ".guide"))
    for d in ("Rules", "Cards", "Sounds", "Backdrops", "Solvable", "Catalogs"):
        copytree(b("bin", d), os.path.join(PKG, d))
    docs = os.path.join(PKG, "Docs")
    for name in ("README.md", "README.de.md"):      # they link to each other
        latin1_copy(b(name), os.path.join(docs, name))

    # sources in the layout of the repository, so "make" works there
    src = os.path.join(PKG, "Source")
    for d in ("src", "test", "tools", "rules", "cards", "sounds", "catalogs", "guide", "package", "masonicons", "backdrops", "solvable"):
        copytree(b(d), os.path.join(src, d), ignore=("__pycache__", "hosttest", "*.png"))
    for f in ("Makefile", "README.md", "README.de.md", "TECHNICAL.md", "CLAUDE.md", "LICENSE"):
        copy(b(f), os.path.join(src, f))
    copy_devkit(os.path.join(src, "amiga-devkit"))

    # icons: the Mason set next to the files, both sets in Icons/<Set>/
    os.makedirs(os.path.join(PKG, "Icons"))
    sets = ("Mason", "Classic")
    for icon_set in sets:
        script = os.path.join(PKG, "Icons", "Use%sIcons" % icon_set)
        with open(script, "w", encoding="latin-1", newline="\n") as f:
            f.write("; gives the files of %s the %s icons\n"
                    "; (double click, IconX runs it in this drawer)\n"
                    "; The program icon is replaced as well: settings saved in it are lost.\n"
                    "Copy %s/~(%s.info) / ALL CLONE QUIET\n"
                    "Copy %s/%s.info //%s.info CLONE QUIET\n"
                    'Echo "%s icons copied. Close and reopen the drawers to see them."\n'
                    % (NAME, icon_set, icon_set, DRAWER_ICON, icon_set, DRAWER_ICON, NAME, icon_set))

    # Mason: finished files; the program icon gets our tool types (mkicon.py)
    mason = os.path.join(PKG, "Icons", "Mason")
    copytree(os.path.join(MASON, NAME), mason)
    copy(MASON_DRAWER, os.path.join(mason, DRAWER_ICON + ".info"))
    subprocess.run([sys.executable, b("tools", "mkicon.py"), os.path.join(mason, NAME)], check=True)

    # Classic: the same files, drawn by amigaicons.py
    classic = os.path.join(PKG, "Icons", "Classic")
    langs = ["Catalogs/" + l for l in sorted(os.listdir(os.path.join(PKG, "Catalogs")))]
    write_icon(os.path.join(classic, DRAWER_ICON), "Classic", "drawer", WBDRAWER)
    subprocess.run([sys.executable, b("tools", "mkicon.py"), os.path.join(classic, NAME), "--classic"],
                   check=True)
    for d in ["Rules", "Cards", "Sounds", "Backdrops", "Solvable", "Catalogs", "Docs", "Source", "Icons"] + langs:
        write_icon(os.path.join(classic, d), "Classic", "drawer", WBDRAWER)
    for path, role in ((NAME + ".readme", "readme"), (NAME + ".guide", "readme"), ("LICENSE", "license"),
                       ("Docs/README.md", "readme"), ("Docs/README.de.md", "readme")):
        write_icon(os.path.join(classic, path), "Classic", role, WBPROJECT, default_tool=MULTIVIEW)
    for icon_set in sets:
        write_icon(os.path.join(classic, "Icons", "Use%sIcons" % icon_set), "Classic", "tiles", WBPROJECT,
                   default_tool="C:IconX")

    # both sets must cover the same files, and each of them must exist
    def icons(root):
        return {os.path.relpath(os.path.join(top, f), root)
                for top, _, files in os.walk(root) for f in files}
    if icons(mason) != icons(classic):
        sys.exit("icon sets differ: " + " ".join(sorted(icons(mason) ^ icons(classic))))
    for rel in sorted(icons(mason)):
        if rel != DRAWER_ICON + ".info" and not os.path.exists(os.path.join(PKG, rel[:-len(".info")])):
            sys.exit("icon without a file in the archive: " + rel)

    # no icon has a fixed position: Workbench places them in the drawer
    for top, _, files in os.walk(os.path.join(PKG, "Icons")):
        for f in files:
            with open(os.path.join(top, f), "rb") as fh:
                if f.endswith(".info") and fh.read(66)[58:66] != b"\x80\0\0\0" * 2:
                    sys.exit("icon with a fixed position: " + os.path.relpath(os.path.join(top, f), PKG))

    # the Mason set is the default: the same files next to the package
    for rel in icons(mason):
        dst = os.path.join(DIST, NAME + ".info") if rel == DRAWER_ICON + ".info" else os.path.join(PKG, rel)
        copy(os.path.join(mason, rel), dst)

    pack(DIST, NAME)
    # the same archive and readme under the Aminet name
    for ext in (".lha", ".readme"):
        shutil.copy2(os.path.join(DIST, NAME + ext), os.path.join(DIST, AMINET + ext))
    print("Aminet:", AMINET + ".lha", AMINET + ".readme")


if __name__ == "__main__":
    main()
