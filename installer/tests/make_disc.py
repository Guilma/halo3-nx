"""Disc images with nothing of the game: an empty program with Halo 3's identity, and small files with the right names."""
import hashlib
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True


def xex(disc, title=None, media=None):
    b = bytearray(disc.SIZE)
    b[:4] = b"XEX2"
    struct.pack_into(">I", b, 0x14, 2)
    struct.pack_into(">IIII", b, 0x18, 0x10100, 0x82000000, 0x40006, 0x400)
    struct.pack_into(">IIII", b, 0x400, media or disc.MEDIA, 0, 0, title or disc.TITLE)
    return bytes(b)


def directory(entries):
    """A degenerate tree: each entry points to the next one on its right."""
    out = b""
    for i, (name, sector, size, attr) in enumerate(entries):
        length = (14 + len(name) + 3) & ~3
        out += struct.pack("<HHIIBB", 0, (len(out) + length) // 4 if i < len(entries) - 1 else 0, sector, size, attr, len(name)) + name.encode()
        out += b"\xff" * (-len(out) % 4)
    return out


def image(disc, path, program, base=0):
    s = disc.SECTOR
    with open(path, "wb") as f:
        def put(sector, data):
            f.seek(base + sector * s)
            f.write(data)
        put(40, program)
        free = [40 + len(program) // s + 1]

        def small(name):
            put(free[0], b"dll" * 100)
            free[0] += 1
            return name, free[0] - 1, 300, 0x20
        waves = directory([small(n) for n in ("L360.dll", "Q10.dll")])
        put(34, waves)
        root = directory([("default.xex", 40, len(program), 0x20), ("waves", 34, len(waves), 0x10)] +
                         [small(n) for n in ("WaveShell-Xbox.dll", "WavesLibDLL.dll")])
        put(33, root)
        d = bytearray(s)
        d[:20] = d[0x7EC:0x800] = disc.MAGIC
        struct.pack_into("<II", d, 20, 33, len(root))
        put(32, bytes(d))


def prepare(installer, folder):
    """Halo 3.iso, other.iso (another edition) and nothing.iso in folder; the copy of the installer accepts the first."""
    sys.path.insert(0, str(installer))
    import disc
    folder = Path(folder)
    good = xex(disc)
    image(disc, folder / "Halo 3.iso", good, 0xFD90000)
    image(disc, folder / "other.iso", xex(disc, media=1))
    (folder / "nothing.iso").write_bytes(b"x" * 99999)
    p = Path(installer) / "disc.py"
    p.write_text(p.read_text(encoding="utf-8").replace('"%s"' % disc.SHA_START, '"%s"' % hashlib.sha256(good).hexdigest()[:16]), encoding="utf-8")
    return good


if __name__ == "__main__":
    prepare(sys.argv[1], sys.argv[2])
