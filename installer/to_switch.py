#!/usr/bin/env python3
r"""Puts the game on the Switch, or in a folder.

    to_switch.py --ready FOLDER [--iso HALO3.iso] --to TARGET
    to_switch.py --iso HALO3.iso --folder FOLDER

--ready    the folder that was built (halo3-nx.nro, halo3.toml, maybe game/)
--iso      take the game's files from the image, without writing them to the computer first
--to       the SD card (/Volumes/NAME, /media/you/NAME, E:\) or the Switch's FTP address (192.168.0.12:5000)
--folder   only extract the game's files to FOLDER/game

Everything goes to switch/halo3-nx, and nothing else is touched. A copy that was stopped carries on from where it was; the
game does not start from an incomplete copy (game/.extracting, which halo3-nx knows). @@ lines for the page.
"""
import argparse
import ftplib
import hashlib
import io
import json
import os
import re
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from disc import Image, Unreadable  # noqa: E402
from lang import tr  # noqa: E402

DEST = "switch/halo3-nx"
NOTE = DEST + "/.copied.json"
MARK = "game/.extracting"
IGNORED = re.compile(r"(^|/)(\.DS_Store|\._[^/]*|Thumbs\.db|desktop\.ini|halo3\.iso\.\d\d(\.part)?)$")
FAT32 = (1 << 32) - 1


class Card:
    """An SD card, or any folder."""

    def __init__(self, root):
        self.root = root
        if not os.access(root, os.W_OK):
            raise OSError(tr("%s cannot be written to", "impossible d'écrire sur %s") % root)

    def path(self, name):
        return os.path.join(self.root, *name.split("/"))

    def size(self, name):
        p = self.path(name)
        return os.path.getsize(p) if os.path.isfile(p) else None

    def read(self, name):
        try:
            with open(self.path(name), "rb") as f:
                return f.read()
        except OSError:
            return None

    def write(self, name, pieces):
        p = self.path(name)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p + ".part", "wb") as f:
            for d in pieces:
                f.write(d)
            f.flush()
            os.fsync(f.fileno())
        os.replace(p + ".part", p)

    def delete(self, name):
        try:
            os.unlink(self.path(name))
        except FileNotFoundError:
            pass

    def close(self):
        pass


class Stream(io.RawIOBase):
    """Pieces, read as a file (ftplib asks for one)."""

    def __init__(self, pieces):
        self.it, self.rest = iter(pieces), b""

    def read(self, n=-1):
        while not self.rest:
            try:
                self.rest = next(self.it)
            except StopIteration:
                return b""
        d, self.rest = (self.rest, b"") if n < 0 else (self.rest[:n], self.rest[n:])
        return d


class Ftp:
    """An FTP server on the Switch (Sphaira, ftpd)."""

    ABSENT = (ftplib.error_perm, ftplib.error_temp)     # 550 for one, 450 for the other

    def __init__(self, address):
        self.address = address
        self.folders = set()
        self.connect()

    def connect(self):
        host, _, port = self.address.partition(":")
        self.ftp = ftplib.FTP()
        self.ftp.connect(host, int(port or 5000), timeout=30)
        self.ftp.login()
        self.ftp.voidcmd("TYPE I")

    def size(self, name):
        try:
            return self.ftp.size("/" + name)
        except self.ABSENT:
            return None

    def read(self, name):
        b = io.BytesIO()
        try:
            self.ftp.retrbinary("RETR /" + name, b.write)
        except self.ABSENT:
            return None
        return b.getvalue()

    def write(self, name, pieces):
        path = ""
        for p in name.split("/")[:-1]:
            path += "/" + p
            if path not in self.folders:
                self.folders.add(path)
                try:
                    self.ftp.mkd(path)
                except self.ABSENT:
                    pass        # already there
        self.ftp.storbinary("STOR /" + name + ".part", Stream(pieces), blocksize=1 << 16)
        try:
            self.ftp.rename("/" + name + ".part", "/" + name)
        except self.ABSENT:     # some servers do not replace a file
            self.delete(name)
            self.ftp.rename("/" + name + ".part", "/" + name)

    def delete(self, name):
        try:
            self.ftp.delete("/" + name)
        except self.ABSENT:
            pass

    def close(self):
        try:
            self.ftp.quit()
        except ftplib.all_errors:
            self.ftp.close()


def from_disk(path):
    def pieces():
        with open(path, "rb") as f:
            yield from iter(lambda: f.read(1 << 20), b"")
    return pieces


def sha1(path):
    h = hashlib.sha1()
    for d in from_disk(path)():
        h.update(d)
    return h.hexdigest()


class Progress:
    def __init__(self, total):
        self.total, self.done, self.last = total, 0, -1

    def add(self, n):
        self.done += n
        pct = 100 * self.done // self.total if self.total else 100
        if pct != self.last:
            self.last = pct
            print("@@percent %d" % pct)
            if self.total >= 1e9:
                print(tr("@@detail %.1f GB of %.1f", "@@detail %.1f Go sur %.1f") % (self.done / 1e9, self.total / 1e9), flush=True)
            else:
                print(tr("@@detail %d MB of %d", "@@detail %d Mo sur %d") % (self.done // 10**6, max(1, round(self.total / 1e6))), flush=True)

    def follow(self, pieces):
        for d in pieces:
            yield d
            self.add(len(d))


def sources(ready, iso):
    """(the game's files, the others): {name: (size, pieces, SHA-1 or None)}."""
    game, others = {}, {}
    if ready:
        for d, sub, names in os.walk(ready):
            sub.sort()
            for n in sorted(names):
                p = os.path.join(d, n)
                rel = os.path.relpath(p, ready).replace(os.sep, "/")
                if IGNORED.search(rel) or rel == MARK:
                    continue
                # The game's files never change: their size is enough. The others, by their content.
                if rel.startswith("game/"):
                    game[rel] = (os.path.getsize(p), from_disk(p), None)
                else:
                    others[rel] = (os.path.getsize(p), from_disk(p), sha1(p))
    if iso and "game/default.xex" not in game:
        image = Image(iso)
        game = {"game/" + n: (t, (lambda n=n: image.pieces(n)), None) for n, t in image.game()}
    order = sorted(game, key=lambda n: (n.lower() == "game/default.xex", n.lower()))
    return {n: game[n] for n in order}, dict(sorted(others.items(), key=lambda f: (f[0].endswith(".nro"), f[0])))


def copy(target, game, others):
    """Returns how many files were copied."""
    try:
        note = json.loads(target.read(NOTE) or b"{}")
        note = note if isinstance(note, dict) else {}
    except ValueError:
        note = {}
    todo = [n for n, (t, _, _) in game.items() if target.size(DEST + "/" + n) != t]
    rest = [n for n, (t, _, h) in others.items() if target.size(DEST + "/" + n) != t or note.get(n) != h]
    p = Progress(sum(game[n][0] for n in todo) + sum(others[n][0] for n in rest))
    if todo:
        target.write(DEST + "/" + MARK, [b"copying\n"])
    for n in todo:
        target.write(DEST + "/" + n, p.follow(game[n][1]()))
    if game:        # complete: also when a copy was stopped just before the mark went
        target.delete(DEST + "/" + MARK)
    for n in rest:
        target.write(DEST + "/" + n, p.follow(others[n][1]()))
        note[n] = others[n][2]
        target.write(NOTE, [json.dumps(note, indent=1).encode()])
    gone = [n for n in note if n not in others]
    for n in gone:          # copied by this program, and no longer wanted
        target.delete(DEST + "/" + n)
        del note[n]
    if gone:
        target.write(NOTE, [json.dumps(note, indent=1).encode()])
    if not todo and not rest:
        p.add(0)
    return len(todo) + len(rest)


def extract_folder(iso, folder):
    from disc import extract
    image = Image(iso)
    names = image.game()
    p = Progress(sum(t for _, t in names))
    game = os.path.join(folder, "game")
    os.makedirs(game, exist_ok=True)
    mark = os.path.join(folder, *MARK.split("/"))
    open(mark, "w").close()
    extract(image, [n for n, _ in names], game, p.add)
    os.unlink(mark)
    big = [n for n, t in names if t > FAT32]
    if big:
        print(tr("Note: %s is over 4 GB, a FAT32 card will refuse it.", "Attention : %s dépasse 4 Go, une carte FAT32 le refusera.") % ", ".join(big))


def main():
    ap = argparse.ArgumentParser()
    for option in ("--ready", "--iso", "--to", "--folder"):
        ap.add_argument(option, default="")
    a = ap.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    try:
        if a.folder:
            extract_folder(a.iso, a.folder)
            return 0
        to = a.to.strip()
        target = Card(to) if os.path.isdir(to) else Ftp(re.sub(r"^ftp://", "", to).strip("/"))
    except (OSError, EOFError, ValueError, Unreadable) + ftplib.all_errors as e:
        print("@@error %s" % (e if isinstance(e, Unreadable) or a.folder else
                              tr("the Switch does not answer at %s (%s)", "la Switch ne répond pas à %s (%s)") % (a.to, e)))
        return 1
    try:
        n = copy(target, *sources(a.ready, a.iso))
        print(tr("%d file(s) copied to %s", "%d fichier(s) copié(s) dans %s") % (n, DEST))
        return 0
    except (OSError, EOFError, Unreadable) + ftplib.all_errors as e:
        print(tr("@@error the copy stopped (%s). Start again: what is copied is kept.",
                 "@@error la copie s'est arrêtée (%s). Recommencez : ce qui est copié est gardé.") % (str(e) or type(e).__name__))
        return 1
    finally:
        target.close()


if __name__ == "__main__":
    sys.exit(main())
