#!/usr/bin/env python3
"""Copies the port's sources to the work folder, and prints the fingerprint of what the translation depends on.

    sources.py REPOSITORY WORK/halo3-nx

Only files whose content changed are written, so that the next compilation only does what is new. The game's code, its
translation and the compilation, which live in the same folders, are not touched.
"""
import hashlib
import os
import re
import sys
from pathlib import Path

FOLDERS = ("halo3", "shaders", "tools")
NOT_SOURCES = {"out", "generated", "assets", "__pycache__", ".git", ".DS_Store"}
LIST = ".copied.txt"


def files(root):
    for folder in FOLDERS:
        for d, sub, names in os.walk(root / folder):
            sub[:] = sorted(s for s in sub if s not in NOT_SOURCES)
            for n in sorted(names):
                if n not in NOT_SOURCES and not n.startswith("._") and not n.endswith((".pyc", ".log")):
                    yield (Path(d) / n).relative_to(root).as_posix()


def copy(root, work):
    root, work = Path(root), Path(work)
    names = list(files(root))
    if "halo3/CMakeLists.txt" not in names:
        raise OSError("%s: halo3/CMakeLists.txt" % root)
    rules, hooks = hashlib.sha256(), set()
    for name in names:
        data, there = (root / name).read_bytes(), work / name
        if not name.endswith(".bat"):       # a clone made on Windows may have its line ends
            data = data.replace(b"\r\n", b"\n")
        if name.startswith("tools/") and name.endswith((".py", ".sh")) or name.startswith("halo3/") and name.endswith(".toml"):
            rules.update(name.encode() + b"\0" + data)
        if name.startswith("halo3/src/"):   # the game's functions replaced here: the translation calls these differently
            hooks.update(a.upper() for a in re.findall(rb"(?<![0-9A-Fa-f])82[0-9A-Fa-f]{6}(?![0-9A-Fa-f])", data))
        if not there.is_file() or there.read_bytes() != data:
            there.parent.mkdir(parents=True, exist_ok=True)
            there.write_bytes(data)
    note = work / LIST
    if note.is_file():
        for old in set(note.read_text(encoding="utf-8").splitlines()) - set(names):
            if old.split("/")[0] in FOLDERS and ".." not in old.split("/"):
                (work / old).unlink(missing_ok=True)
    note.write_text("\n".join(names) + "\n", encoding="utf-8")
    rules.update(b" ".join(sorted(hooks)))
    return rules.hexdigest()[:16]


if __name__ == "__main__":
    try:
        print(copy(sys.argv[1], sys.argv[2]))
    except OSError as e:
        sys.exit(str(e))
