"""halo3/tools/halo3_shader_containers.py on a made-up map, with nothing of the game's.

    python3 tools/tests/halo3_shader_containers_test.py
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "halo3/tools/halo3_shader_containers.py"
ADDRESS, START, SIZE, CODE, DELTA = 0xBED40000, 0x1000, 0x8000, 0x6000, 0xFFFFF000


def game_map(shaders):
    """A map whose tag data has each (kind, second part), the second parts far from the first, as the game's has."""
    m = bytearray(START + SIZE + 0x100)
    m[0:8] = b"head" + struct.pack(">I", 11)
    struct.pack_into(">I", m, 0x2E8, ADDRESS)
    struct.pack_into(">I", m, 0x474, DELTA)
    struct.pack_into(">II", m, 0x48C, START - DELTA & 0xFFFFFFFF, SIZE)
    at, code = START + 0x400, START + CODE
    for kind, second in shaders:
        m[at:at + 36] = struct.pack(">9I", 0x102A1100 | kind, 48, len(second), 36, 0, 0, 40, 0, 0)
        struct.pack_into(">I", m, at - (0x358 if kind & 1 else 24), code - START + ADDRESS)
        m[code:code + len(second)] = second
        at, code = at + 0x500, code + 0x100
    # a signature by chance, whose address is outside the tag data
    m[at:at + 36] = struct.pack(">9I", 0x102A1100, 48, 16, 36, 0, 0, 40, 0, 0)
    struct.pack_into(">I", m, at - 24, 0x12345678)
    return bytes(m)


pixel, vertex, particles = b"P" * 64, b"V" * 96, b"E" * 128
with tempfile.TemporaryDirectory() as t:
    maps = Path(t, "game/maps")
    maps.mkdir(parents=True)
    (maps / "a.map").write_bytes(game_map([(0x00, pixel), (0x01, vertex), (0x11, particles)]))
    (maps / "b.map").write_bytes(game_map([(0x01, vertex), (0x10, pixel)]))  # the vertex shader again
    (maps / "c.map").write_bytes(b"not a map" * 1000)
    run = subprocess.run([sys.executable, str(SCRIPT), str(Path(t, "game")), str(Path(t, "out"))], capture_output=True, text=True)
    assert run.returncode == 0, run.stderr
    found = {f.name: f.read_bytes()[48:] for f in Path(t, "out").glob("*.bin")}
    assert found == {"p_000000.bin": pixel, "v_000001.bin": vertex, "v_000002.bin": particles, "p_000003.bin": pixel}, found
    assert "a.map: 3 containers, 3 new, 1 without a second part" in run.stdout, run.stdout
print("all passed")
