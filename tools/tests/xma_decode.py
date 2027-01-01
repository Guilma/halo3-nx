"""The sound decoder against another version of itself, on real sounds from your own map files.

    python3 tools/tests/xma_decode.py frames game/maps/mainmenu.map sounds.xma [how many]
    decode_a sounds.xma a.pcm ; decode_b sounds.xma b.pcm
    python3 tools/tests/xma_decode.py compare sounds.xma a.pcm b.pcm

The decoders are xma_decode.c linked with each version of FFmpeg's libavcodec and libavutil. Nothing here comes from the game, and
what it writes does: do not share it.

A map keeps its sounds as packets of 2,048 bytes: a header (how many frames, where the first begins, how many packets to skip), then
frames that begin with their length in 15 bits. A chain of lengths that ends where it should is a packet of sound.
"""
import array
import struct
import sys

PACKET, BITS = 2048, 2044 * 8


def header(d, at):
    h, = struct.unpack_from(">I", d, at)
    return h >> 26, h >> 11 & 0x7FFF, h >> 8 & 7, h & 0xFF  # frames, first, metadata, skip


def length(d, bit):
    return int.from_bytes(d[bit >> 3:(bit >> 3) + 4], "big") >> 17 - (bit & 7) & 0x7FFF


def is_sound(d, at):
    frames, bit, metadata, _ = header(d, at)
    if metadata != 1 or not 3 <= frames <= 40 or bit >= BITS - 32:
        return False
    d, found = d[at + 4:at + PACKET], 0
    while bit + 15 <= BITS:
        size = length(d, bit)
        if size < 40 or size == 0x7FFF:
            return False
        found += 1
        bit += size
        if bit >= BITS or not d[bit - 1 >> 3] >> (7 - (bit - 1 & 7)) & 1:  # the last bit: another frame follows
            break
    return abs(found - frames) <= 1


def sounds(d, most):
    packets = {at for at in range(0, len(d) - PACKET, PACKET) if is_sound(d, at)}
    used, total = set(), 0
    for at in sorted(packets):
        run = []
        while at in packets and at not in used:
            run.append(at)
            used.add(at)
            at += PACKET * (1 + header(d, at)[3])
        data, frames = b"".join(d[p + 4:p + PACKET] for p in run), []
        for i, p in enumerate(run[:-1]):  # the last one's frames may end in a packet that is not here
            bit = i * BITS + header(d, p)[1]
            while bit < (i + 1) * BITS:
                size = length(data, bit)
                end = bit + size
                if size < 40 or end > len(data) * 8:
                    break
                value = int.from_bytes(data[bit >> 3:end + 7 >> 3], "big") >> -end % 8 & (1 << size) - 1
                spare = -size % 8
                # as rex::kernel::XMAContext gives it: a byte with the unused bits at each end, then the frame
                frames.append(bytes([spare << 2]) + (value << spare).to_bytes(size + spare >> 3, "big"))
                bit = end
                if not value & 1:
                    break
        if len(frames) > 8:
            yield frames
            total += len(frames)
            if total >= most:
                return


def extract(source, target, most):
    with open(source, "rb") as f:
        d = f.read()
    count = 0
    with open(target, "wb") as out:
        for frames in sounds(d, most):
            for k, frame in enumerate(frames):  # 44,100 Hz and two channels, as most are: a mono sound is refused by both
                out.write(struct.pack("<4I", 44100, 2, k == 0, len(frame)) + frame)
                count += 1
    print(count, "frames")


def compare(source, first, second):
    frames, a, b = (open(p, "rb").read() for p in (source, first, second))
    at = pcm = n = decoded = refused = 0
    different = []
    after_refusal = False
    while at < len(frames):
        _, channels, _, size = struct.unpack_from("<4I", frames, at)
        at += 16 + size
        code = a[pcm:pcm + 4]
        if code != b[pcm:pcm + 4]:
            sys.exit(f"frame {n}: one decoder takes it, the other does not")
        pcm += 4
        if struct.unpack("<i", code)[0] < 0:
            refused += 1
            after_refusal = True
        else:
            bytes_ = 1024 * channels
            if a[pcm:pcm + bytes_] != b[pcm:pcm + bytes_]:
                x, y = (array.array("h", s[pcm:pcm + bytes_]) for s in (a, b))
                different.append((n, max(abs(p - q) for p, q in zip(x, y)), "after a refused frame" if after_refusal else ""))
            pcm += bytes_
            decoded += 1
            after_refusal = False
        n += 1
    print(f"{decoded} frames decoded, {refused} refused by both, {len(different)} different")
    for frame, most, why in different[:10]:
        print(f"  frame {frame}: by up to {most} {why}")
    sys.exit(any(not why for _, _, why in different))


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "frames":
        extract(sys.argv[2], sys.argv[3], int(sys.argv[4]) if len(sys.argv) > 4 else 6000)
    elif len(sys.argv) == 5 and sys.argv[1] == "compare":
        compare(*sys.argv[2:])
    else:
        sys.exit(__doc__)
