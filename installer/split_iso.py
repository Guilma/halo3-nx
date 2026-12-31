#!/usr/bin/env python3
"""Splits the Halo 3 image for a FAT32 SD card, which refuses files over 4 GB.

    split_iso.py IMAGE.iso FOLDER

Writes FOLDER/halo3.iso.00, .01...: the same game files, without the disc's padding, its video part or the console's
update. halo3-nx reads them as one image at its first start. The original image is never changed. The parts only take
their name once they are all complete; already made from the same image, they are kept.
"""
import argparse
import os
import re
import shutil
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from disc import MAGIC, SECTOR, Image, Unreadable, damaged  # noqa: E402
from lang import tr  # noqa: E402

NAME = "halo3.iso"
PART = (4 << 30) - (64 << 10)
NOTE = "parts.txt"              # beside FOLDER: which image they come from
PARTS = re.compile(re.escape(NAME) + r"\.\d\d(\.part)?$")


def sectors(n):
    return (n + SECTOR - 1) // SECTOR


class Plan:
    """The place of each thing: the directories first, then the files in the disc's order."""

    def __init__(self, image):
        self.image, self.next = image, 33               # sector 32 describes the disc
        self.tables, self.files, to_place = [], [], []
        self.volume = bytearray(image.exact(image.base + 32 * SECTOR, SECTOR))
        assert self.volume[:20] == MAGIC
        root = self._folder(*struct.unpack_from("<II", self.volume, 20), to_place, 0)
        struct.pack_into("<I", self.volume, 20, root)
        places = {}
        for table, at, old, size in sorted(to_place, key=lambda p: p[2]):
            if (old, size) not in places:
                places[old, size] = self.next
                self.files.append((self.next, old, size))
                self.next += sectors(size)
            struct.pack_into("<I", table, at, places[old, size])
        self.size = self.next * SECTOR

    def _folder(self, sector, size, to_place, level):
        if level > 32 or size > 64 << 20:
            raise damaged()
        if not size:
            return 0
        table = bytearray(self.image.exact(self.image.base + sector * SECTOR, size))
        here = self.next
        self.next += sectors(size)
        self.tables.append((here, table))
        seen, todo = set(), [0]
        while todo:
            o = todo.pop()
            if o in seen or o + 14 > size:
                continue
            seen.add(o)
            left, right, start, length, attr, n = struct.unpack_from("<HHIIBB", table, o)
            if left == 0xFFFF and right == 0xFFFF and start == 0xFFFFFFFF:
                continue
            if attr & 0x10:
                if level == 0 and bytes(table[o + 14:o + 14 + n]).lower() == b"$systemupdate":
                    struct.pack_into("<II", table, o + 4, 0, 0)         # the Xbox's update: an empty folder
                else:
                    struct.pack_into("<I", table, o + 4, self._folder(start, length, to_place, level + 1))
            elif length:
                to_place.append((table, o + 4, start, length))
            todo += [x * 4 for x in (left, right) if x not in (0, 0xFFFF)]
        return here


class Parts:
    """One long file, written as NAME.00.part, NAME.01.part..."""

    def __init__(self, folder, size):
        self.folder, self.size, self.made, self.f, self.at = folder, size, [], None, 0

    def write(self, data):
        view = memoryview(data)
        while view:
            if self.f is None or self.f.tell() == self.size:
                if self.f:
                    self.f.close()
                self.made.append(os.path.join(self.folder, "%s.%02d" % (NAME, len(self.made))))
                self.f = open(self.made[-1] + ".part", "wb")
            n = min(len(view), self.size - self.f.tell())
            self.f.write(view[:n])
            view = view[n:]
            self.at += n

    def up_to(self, sector):
        assert sector * SECTOR >= self.at
        self.write(bytes(sector * SECTOR - self.at))

    def finish(self):
        self.f.close()
        clean(self.folder, everything=False)
        for p in self.made:
            os.replace(p + ".part", p)


def clean(folder, everything=True):
    """The parts made before; with everything, also those that were not finished."""
    for n in os.listdir(folder):
        if PARTS.match(n) and (everything or not n.endswith(".part")):
            os.unlink(os.path.join(folder, n))


def note_of(image, parts):
    e = os.stat(image)
    return "\n".join(["%d %d" % (e.st_size, e.st_mtime_ns)] +
                     ["%s %d" % (os.path.basename(p), os.path.getsize(p)) for p in parts]) + "\n"


def there(folder):
    return sorted(os.path.join(folder, n) for n in os.listdir(folder) if PARTS.match(n) and not n.endswith(".part"))


def split(path, folder, size=PART):
    """Returns (the parts, true if they were already there)."""
    os.makedirs(folder, exist_ok=True)
    note = os.path.join(os.path.dirname(os.path.abspath(folder)), NOTE)
    have = there(folder)
    if have and os.path.isfile(note):
        with open(note) as f:
            if f.read() == note_of(path, have):
                return have, True
    image = Image(path)
    if image.end_of_data() > image.size:
        raise Unreadable(tr("the image is incomplete: the end of the file is missing", "l'image est incomplète : la fin du fichier manque"))
    plan = Plan(image)
    clean(folder)
    free = shutil.disk_usage(folder).free
    if free < plan.size + (100 << 20):
        raise OSError(tr("%.1f GB must be free on this computer, there are %.1f", "il faut %.1f Go libres sur cet ordinateur, il y en a %.1f")
                      % (plan.size / 1e9 + 0.1, free / 1e9))
    m, last = Parts(folder, size), -1
    try:
        m.up_to(32)
        m.write(plan.volume)
        for sector, table in plan.tables:
            m.up_to(sector)
            m.write(table)
        for sector, old, left in plan.files:
            m.up_to(sector)
            at = image.base + old * SECTOR
            while left:
                d = image.exact(at, min(left, 8 << 20))
                m.write(d)
                at += len(d)
                left -= len(d)
                pct = m.at * 100 // plan.size
                if pct != last:
                    last = pct
                    print(("@@percent %d\n" + tr("@@detail %.1f GB of %.1f", "@@detail %.1f Go sur %.1f")) % (pct, m.at / 1e9, plan.size / 1e9), flush=True)
        m.up_to(plan.next)
        m.finish()
        print("@@percent 100", flush=True)
    except BaseException:
        if m.f:
            m.f.close()
        for p in m.made:
            if os.path.exists(p + ".part"):
                os.unlink(p + ".part")
        raise
    with open(note, "w") as f:
        f.write(note_of(path, m.made))
    return m.made, False


def main():
    ap = argparse.ArgumentParser(description="Splits the Halo 3 image for a FAT32 card")
    ap.add_argument("image")
    ap.add_argument("folder")
    ap.add_argument("--size", type=int, default=PART, help=argparse.SUPPRESS)
    a = ap.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    try:
        made, already = split(a.image, a.folder, a.size)
    except (OSError, Unreadable, struct.error) as e:
        print(tr("@@error the split stopped: %s", "@@error la découpe s'est arrêtée : %s") % e)
        return 1
    print("%s%s" % (tr("Already split: ", "Déjà découpée : ") if already else tr("Split: ", "Découpée : "), ", ".join(os.path.basename(p) for p in made)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
