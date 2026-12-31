#!/usr/bin/env python3
"""Checks that a disc image of Halo 3 (Xbox 360) is the version halo3-nx is made for.

    python3 disc.py "Halo 3.iso"

It also takes a default.xex, or the folder of a disc already extracted. Read only: the image is never changed.
Exit code: 0 = the right version, 1 = another version or a missing file, 2 = unreadable image.

    python3 disc.py --code "Halo 3.iso" FOLDER      extract the files that the build needs
"""
import hashlib
import os
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lang import tr  # noqa: E402

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"
BASES = (0x0, 0x0FD90000, 0x02080000, 0x18300000)

# docs/building.md
TITLE = 0x4D5307E6
MEDIA = 0x699E0227
SIZE = 8929280
SHA_START = "9874333512964921"

# The disc's files that the build needs
CODE = ("default.xex", "WaveShell-Xbox.dll", "WavesLibDLL.dll", "waves/L360.dll", "waves/Q10.dll")


class Unreadable(Exception):
    pass


def damaged():
    return Unreadable(tr("the disc's directory is damaged", "le répertoire du disque est abîmé"))


class Image:
    """An Xbox disc image (XDVDFS)."""

    def __init__(self, path):
        self.f = open(path, "rb")
        self.size = os.fstat(self.f.fileno()).st_size
        for base in BASES:
            if self._read(base + 32 * SECTOR, 20) == MAGIC:
                self.base = base
                break
        else:
            raise Unreadable(tr("this is not a readable Xbox disc image (incomplete ISO, or a compressed format: GOD, CCI, ZAR?)",
                                "ce n'est pas une image de disque Xbox lisible (ISO incomplet, ou format compressé GOD / CCI / ZAR ?)"))
        sector, size = struct.unpack("<II", self.exact(self.base + 32 * SECTOR + 20, 8))
        self.files = {}         # name in lower case -> (sector, size)
        self.names = {}         # name in lower case -> name on the disc
        self._folder(sector, size, "", 0)

    def _read(self, at, n):
        self.f.seek(at)
        return self.f.read(n)

    def exact(self, at, n):
        d = self._read(at, n)
        if len(d) != n:
            raise Unreadable(tr("the image is cut short: data is missing", "l'image est coupée : il manque des données"))
        return d

    def _folder(self, sector, size, prefix, level):
        if not size:
            return
        if size > 64 << 20 or level > 32:
            raise damaged()
        t = self.exact(self.base + sector * SECTOR, size)
        todo, seen = [0], set()
        while todo:
            o = todo.pop()
            if o in seen or o + 14 > size:
                continue
            seen.add(o)
            left, right, s, n, attr, length = struct.unpack_from("<HHIIBB", t, o)
            if left == 0xFFFF and right == 0xFFFF and s == 0xFFFFFFFF:
                continue        # padding
            todo += [x * 4 for x in (left, right) if x not in (0, 0xFFFF)]
            name = t[o + 14:o + 14 + length].decode("latin-1")
            if not name:
                continue
            if attr & 0x10:
                self._folder(s, n, prefix + name + "/", level + 1)
            else:
                full = prefix + name
                # A name from the disc must not be able to write outside the chosen folder.
                if any(p in ("", ".", "..") or "\\" in p or "\0" in p for p in full.split("/")):
                    raise damaged()
                self.files[full.lower()] = (s, n)
                self.names[full.lower()] = full

    def end_of_data(self):
        return max((self.base + s * SECTOR + n for s, n in self.files.values()), default=0)

    def read(self, name):
        s, n = self.files[name.lower()]
        return self.exact(self.base + s * SECTOR, n)

    def pieces(self, name, size=1 << 20):
        """A file's content, in pieces."""
        s, n = self.files[name.lower()]
        at = self.base + s * SECTOR
        while n:
            d = self.exact(at, min(n, size))
            yield d
            at += len(d)
            n -= len(d)

    def game(self):
        """The game's files: [(name, size)], without the console's updates, default.xex last."""
        r = [(self.names[k], n) for k, (_, n) in self.files.items() if not k.startswith("$systemupdate/")]
        return sorted(r, key=lambda f: (f[0].lower() == "default.xex", f[0].lower()))


def execution_info(xex):
    """(title ID, media ID) of the XEX2 header, or None."""
    try:
        if xex[:4] != b"XEX2":
            return None
        for i in range(struct.unpack_from(">I", xex, 0x14)[0]):
            key, val = struct.unpack_from(">II", xex, 0x18 + i * 8)
            if key == 0x00040006:
                media, _, _, title = struct.unpack_from(">IIII", xex, val)
                return title, media
    except struct.error:
        pass
    return None


def line(ok, text):
    print(("  OK   " if ok else tr("  NO   ", "  NON  ")) + text)
    return ok


def judge(xex):
    ident = execution_info(xex)
    if ident is None:
        return line(False, tr("default.xex is not a valid Xbox 360 program", "default.xex n'est pas un programme Xbox 360 valide"))
    title, media = ident
    sha, expected = hashlib.sha256(xex).hexdigest(), tr("expected", "attendu")
    if not line(title == TITLE, "%s%s (%08X)" % (tr("game: ", "jeu : "), "Halo 3" if title == TITLE else
                                                    tr("this is not Halo 3", "ce n'est pas Halo 3"), title)):
        return False
    a = line(media == MEDIA, "%s%08X (%s %08X)" % (tr("disc edition: ", "édition du disque : "), media, expected, MEDIA))
    b = line(len(xex) == SIZE, "%s%d (%s %d)" % (tr("size of default.xex: ", "taille de default.xex : "), len(xex), expected, SIZE))
    c = line(sha.startswith(SHA_START), "SHA-256: %s… (%s %s…)" % (sha[:16], expected, SHA_START))
    if a and not (b and c):
        print("       " + tr("The right edition, but default.xex has been modified.", "Bonne édition, mais default.xex a été modifié."))
    return a and b and c


def extract(image, names, folder, progress=None):
    """Extracts files of the image. Those already there with the right size are kept."""
    for name in names:
        to = os.path.join(folder, *name.split("/"))
        size = image.files[name.lower()][1]
        if os.path.isfile(to) and os.path.getsize(to) == size:
            if progress:
                progress(size)
            continue
        os.makedirs(os.path.dirname(to), exist_ok=True)
        with open(to + ".part", "wb") as f:
            for d in image.pieces(name):
                f.write(d)
                if progress:
                    progress(len(d))
        os.replace(to + ".part", to)


def check(path):
    print(tr("Checking ", "Vérification de ") + os.path.basename(path.rstrip("/")))
    try:
        if os.path.isdir(path):
            files = {}
            for d, _, names in os.walk(path):
                for n in names:
                    p = os.path.join(d, n)
                    files[os.path.relpath(p, path).replace(os.sep, "/").lower()] = p

            def read(name):
                with open(files[name], "rb") as f:
                    return f.read()
        elif path.lower().endswith(".xex"):
            with open(path, "rb") as f:
                return 0 if judge(f.read()) else 1
        else:
            image = Image(path)
            files, read, end = image.files, image.read, image.end_of_data()
            if end > image.size:
                missing = (end - image.size + 999999) // 1000000
                raise Unreadable(tr("the image is cut short: at least %d MB are missing", "l'image est coupée : il manque au moins %d Mo") % missing)
            line(True, tr("complete image: %d files", "image complète : %d fichiers") % len(files))
        absent = [n for n in CODE if n.lower() not in files]
        good = judge(read("default.xex")) if "default.xex" in files else False
        line(not absent, tr("the files needed are missing: ", "fichiers nécessaires absents : ") + ", ".join(absent) if absent
             else tr("the files needed are all there", "fichiers nécessaires tous présents"))
    except (Unreadable, OSError) as e:
        print("%s%s" % (tr("  NO   ", "  NON  "), e))
        return 2
    if good and not absent:
        print("\n" + tr("This is the right version.", "C'est la bonne version."))
        return 0
    print("\n" + tr("This image will not do as it is.", "Cette image ne convient pas telle quelle."))
    return 1


def main(argv):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if len(argv) == 4 and argv[1] == "--code":
        try:
            extract(Image(argv[2]), CODE, argv[3])
            return 0
        except (Unreadable, OSError, KeyError) as e:
            print(e)
            return 2
    if len(argv) != 2 or argv[1] in ("-h", "--help"):
        print(__doc__)
        return 2
    return check(argv[1])


if __name__ == "__main__":
    sys.exit(main(sys.argv))
