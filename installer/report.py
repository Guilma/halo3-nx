#!/usr/bin/env python3
r"""Gathers what is needed to understand a bug, in out/report-DATE.zip.

    report.py [--from SOURCE]

--from  the SD card (/Volumes/NAME, /media/you/NAME, E:\) or the Switch's FTP address (192.168.0.12:5000). Without it: the
        card's "logs" folder, if it was copied beside the launcher, and the build log.

Only texts go in it: logs, settings, crash reports. Never the game, the .nro or the image. Nothing is deleted on the card,
nothing is sent. The addresses of a crash get their name here, with the program in out/.
"""
import argparse
import ftplib
import hashlib
import json
import os
import platform
import re
import struct
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lang import tr  # noqa: E402
from to_switch import DEST, NOTE, Card, Ftp, sha1  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "out"
TEXTS = re.compile(r"\.(log|txt|toml)$", re.I)
START, END = 300_000, 3_000_000         # of a very long log: its start and its end
NRO = "halo3-nx.nro"
SLOW = "ralentissements"                # the slowdown log's name on the card

LISTED = {}             # folder -> how it was read, or why it was not
KNOWN = ["rex_crash.log", "rex_stderr.log", "rex_assert.log", "rex_perfil.log", SLOW + ".log", SLOW + "-avant.log"]


def list_files(source, folder):
    """The names of this folder's files. The Switch's FTP servers differ: each way to ask is tried."""
    if isinstance(source, Card):
        try:
            names = sorted(os.listdir(source.path(folder)))
            LISTED[folder] = "%d files" % len(names)
            return names
        except OSError as e:
            LISTED[folder] = "absent" if isinstance(e, FileNotFoundError) else "UNREADABLE: %s" % e
            return []
    path, lines, tried = "/" + folder, [], []

    def mlsd():
        source.ftp.retrlines("MLSD " + path, lines.append)
        return [x.partition(" ")[2] for x in lines if "type=cdir" not in x.lower() and "type=pdir" not in x.lower()]

    def nlst():
        source.ftp.retrlines("NLST " + path, lines.append)
        return lines

    def inside():
        source.ftp.cwd(path)
        try:
            source.ftp.retrlines("NLST", lines.append)
        finally:
            source.ftp.cwd("/")
        return lines

    def long_list():
        source.ftp.retrlines("LIST " + path, lines.append)
        return [x.split(None, 8)[8] for x in lines if len(x.split(None, 8)) == 9]
    for name, ask in (("MLSD", mlsd), ("NLST", nlst), ("CWD+NLST", inside), ("LIST", long_list)):
        lines.clear()
        try:
            names = sorted({n.strip().rstrip("/").rsplit("/", 1)[-1] for n in ask()} - {"", ".", ".."})
            if names:
                LISTED[folder] = "%d files (%s)" % (len(names), name)
                return names
            tried.append(name + ": nothing")
        except Ftp.ABSENT as e:
            tried.append("%s: %s" % (name, e))
        except (ftplib.Error, EOFError, OSError) as e:      # the conversation with the server went wrong: start it again
            tried.append("%s: %s %s" % (name, type(e).__name__, e))
            source.ftp.close()
            source.connect()
        finally:
            source.ftp.voidcmd("TYPE I")        # a listing switches to text mode, where sizes are refused
    LISTED[folder] = "nothing (%s)" % " | ".join(tried)
    return []


def guess(source, folder, names):
    """Without a listing: the files that the game always writes under the same name."""
    return [n for n in names if source.size(folder + "/" + n) is not None]


def shorten(raw):
    if len(raw) <= START + END:
        return raw
    return raw[:START] + b"\n\n[... %d bytes left out ...]\n\n" % (len(raw) - START - END) + raw[-END:]


def newest(names, n):
    """Their number (halo3_012.log) or their date (0172..._0100....log) is in their name."""
    return sorted(names, key=lambda x: [int(d) for d in re.findall(r"\d+", x)] or [0])[-n:]


def gather(source, base):
    """{name in the report: content}"""
    got = {}

    def take(folder, names, to):
        for n in names:
            raw = source.read(folder + "/" + n)
            if raw is not None:
                got[to + n] = shorten(raw)
    names = [n for n in list_files(source, base + "/logs") if TEXTS.search(n) and not n.startswith("._")]
    names = names or guess(source, base + "/logs", ["halo3_%03d.log" % i for i in range(1, 60)])
    take(base + "/logs", newest(names, 4), "logs/")
    names = [n for n in list_files(source, base + "/logs/rex") if TEXTS.search(n) and not n.startswith("._")]
    take(base + "/logs/rex", names or guess(source, base + "/logs/rex", KNOWN), "logs/rex/")
    take(base, ["halo3.toml", "halo3-menu.toml"], "")
    reports = "atmosphere/crash_reports"
    take(reports, newest([n for n in list_files(source, reports) if n.endswith(".log")], 3), "atmosphere/")
    # The most useful when the whole console falls: dated, and with the name of the component.
    fatals = "atmosphere/fatal_reports"
    take(fatals, newest([n for n in list_files(source, fatals) if n.endswith(".log")], 4), "atmosphere/fatal_reports/")
    # The uLaunch menu, if it replaces the console's own, keeps its own log.
    raw = source.read("ulaunch/log_uSystem.log")
    if raw:
        got["ulaunch/log_uSystem.log"] = raw[-300000:]
    errors = "atmosphere/fatal_errors"
    names = [n for n in list_files(source, errors) if n.endswith(".bin")]
    for n in sorted(names)[-6:]:        # their name is a counter in hexadecimal, which starts again at each boot
        raw = source.read(errors + "/" + n)
        if raw:
            got["atmosphere/fatal_errors/" + n[:-4] + ".txt"] = fatal_error(raw).encode()
    return got


def servers(got):
    """The multiplayer servers' addresses, often somebody's home: reports are made to be published."""
    found = set()
    for name in ("halo3.toml", "halo3-menu.toml"):
        for line in re.findall(rb'^\s*(?:halo3\.)?link_server\s*=\s*"([^"\r\n]*)"', got.get(name, b""), re.M):
            found.update(re.sub(rb":\d+$", b"", a) for a in re.split(rb"[\s,;]+", line))
    return sorted((a for a in found if len(a) > 3), key=len, reverse=True)


SYSTEM = {0x00: "fs (SD card)", 0x01: "ldr", 0x03: "pm", 0x04: "sm", 0x10: "ptm (temperatures, battery)", 0x13: "hid (controllers)",
          0x14: "audio", 0x19: "nvservices (GPU)", 0x1A: "pcv (clocks)", 0x1B: "ppc (power)",
          0x1C: "nvnflinger (screen)", 0x1F: "ns", 0x23: "am (applications)", 0x34: "fatal (error screen)"}


def fatal_error(raw):
    """Atmosphere's report_*.bin (ams_fatal_error_context.hpp) as text: which component fell, and how."""
    if len(raw) < 0x450 or raw[:4] != b"AFE2":
        return "unknown format, %d bytes: %s\n" % (len(raw), raw[:64].hex())
    desc, program = struct.unpack_from("<IQ", raw, 4)
    regs = struct.unpack_from("<32Q", raw, 0x10)
    pc, base, pstate, afsr0, afsr1, esr, far, ident, nstack, _ = struct.unpack_from("<QQIIIIQQQQ", raw, 0x110)
    stack = struct.unpack_from("<32Q", raw, 0x150)[:min(nstack, 32)]
    what = "home menu (qlaunch, or uLaunch if it is installed)" if program == 0x0100000000001000 else \
        SYSTEM.get(program & 0xFF, "") if program >> 8 == 0x01000000000000 else ""
    kinds = {0xFFE: " (stopped on purpose)", 0xF00: " (KERNEL)", 0xFFD: " (stack overflow)", 0x101: " (memory access)"}

    def where(a):
        return "0x%x%s" % (a, " (module+0x%x)" % (a - base) if base and 0 <= a - base < 1 << 28 else "")
    return "\n".join(["program %016X %s" % (program, what), "error 0x%X%s" % (desc, kinds.get(desc, "")), "pc " + where(pc),
                      "lr " + where(regs[30]), "result x0 0x%x = %04d-%04d" % (regs[0], 2000 + (regs[0] & 0x1FF), regs[0] >> 9 & 0x1FFF),
                      "far 0x%x esr 0x%x pstate 0x%x afsr 0x%x 0x%x id %d" % (far, esr, pstate, afsr0, afsr1, ident)] +
                     ["x%d 0x%x" % (i, v) for i, v in enumerate(regs)] + ["stack " + where(a) for a in stack]) + "\n"


def naming_tool():
    exe = "aarch64-none-elf-addr2line" + (".exe" if os.name == "nt" else "")
    for d in (os.environ.get("DEVKITPRO", ""), "/opt/devkitpro", "C:/devkitPro", "D:/devkitPro"):
        if d and (Path(d) / "devkitA64/bin" / exe).is_file():
            return Path(d) / "devkitA64/bin" / exe
    return None


def name_addresses(got, elf):
    """{address: name} for the logs' "imagen+0x...", or why there are none."""
    seen = {}
    for name in sorted(got):
        if name.startswith("logs/rex/"):
            for a in re.findall(rb"imagen\+0x([0-9a-f]+)", got[name]):
                seen.setdefault(int(a, 16), None)
    if not seen:
        return {}, "No address in the logs.\n"
    tool = naming_tool()
    if not tool or not elf.is_file():
        return {}, "Addresses without a name: %s is missing.\n" % ("addr2line (devkitPro)" if not tool else elf.name)
    addresses = sorted(seen)[:20000]
    # A return address is just after the call: ask for the instruction before.
    r = subprocess.run([str(tool), "-f", "-C", "-e", str(elf)], capture_output=True,
                       input="".join("0x%x\n" % max(0, a - 4) for a in addresses).encode())
    lines = r.stdout.decode("utf-8", "replace").splitlines()[::2]
    if r.returncode or len(lines) != len(addresses):
        return {}, "Addresses without a name: addr2line could not read them.\n"
    return dict(zip(addresses, lines)), "".join("imagen+0x%x  %s\n" % x for x in zip(addresses, lines))


def readable(log, names):
    """The slowdown log with the names of the functions: the places of one function add up."""
    out, group = [], {}

    def flush():
        for name, part in sorted(group.items(), key=lambda x: -x[1])[:12]:
            out.append("      %5.1f%%  %s" % (part, name))
        group.clear()

    def name_of(m):
        return names.get(int(m[1], 16), m[0])
    for line in log.decode("utf-8", "replace").splitlines():
        m = re.match(r"\s+([\d.]+)%  pc (?:imagen\+0x([0-9a-f]+)|(0x[0-9a-f]+))$", line)
        if m:
            name = names.get(int(m[2], 16), "imagen+0x" + m[2]) if m[2] else "(outside the game)"
            group[name] = group.get(name, 0) + float(m[1])
            continue
        flush()
        out.append(re.sub(r"imagen\+0x([0-9a-f]+)", name_of, line))
    flush()
    return "\n".join(out) + "\n"


def state(source, base):
    """What shows on the card without copying: (lines, whether the .nro is the one in out/: true, false or None)."""
    lines, same = [], None
    local = OUT / "halo3-nx" / NRO
    size = source.size(base + "/" + NRO)
    lines.append("%s on the card: %s" % (NRO, "ABSENT" if size is None else "%d bytes" % size))
    if size is not None and local.is_file():
        if size != local.stat().st_size:
            same = False
        elif isinstance(source, Card):
            same = sha1(source.path(base + "/" + NRO)) == sha1(str(local))
        else:           # over the network, it is not read again whole: the note left by the copy
            try:
                note = json.loads(source.read(NOTE) or b"{}")
                same = note.get(NRO) == sha1(str(local)) if NRO in note else None
            except ValueError:
                pass
        lines.append("  the same as the one built here: %s" % {True: "yes", False: "NO", None: "same size, content not checked"}[same])
    lines.append("game/default.xex: %s" % ("ABSENT" if source.size(base + "/game/default.xex") is None else "present"))
    lines.append("unfinished copy of the game (game/.extracting): %s" % ("YES" if source.size(base + "/game/.extracting") is not None else "no"))
    for d in (base, base + "/game", base + "/game/maps"):
        names = list_files(source, d)
        lines.append("%s: %s" % (d, ", ".join("%s (%s)" % (n, t) if (t := source.size(d + "/" + n)) is not None else n
                                              for n in names[:80]) or LISTED[d]))
    return lines, same


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--from", dest="source", default="")
    a = ap.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    where, got, same, source = a.source.strip(), {}, None, None
    lines = ["Report of %s" % time.strftime("%Y-%m-%d %H:%M"), "Computer: %s %s" % (platform.system(), platform.release())]
    h = hashlib.sha256()
    for p in [ROOT / "patches/rexglue-sdk-nx.patch"] + sorted((ROOT / "halo3/src").glob("*")):
        h.update(p.read_bytes().replace(b"\r\n", b"\n"))
    lines.append("Sources: " + h.hexdigest()[:12])
    try:
        if where:
            print(tr("@@detail Reading the logs", "@@detail Lecture des journaux"), flush=True)
            source = Card(where) if os.path.isdir(where) else Ftp(re.sub(r"^ftp://", "", where).strip("/"))
            base = DEST
        elif (ROOT / "logs").is_dir():
            source, base = Card(str(ROOT)), "."
        if source:
            got = gather(source, base)
            if where:
                more, same = state(source, base)
                lines += [""] + more
    except (OSError, EOFError, ValueError) + ftplib.all_errors as e:
        if isinstance(e, TimeoutError):
            e = tr("too long", "trop long")
        print(tr("@@error the Switch does not answer at %s (%s)", "@@error la Switch ne répond pas à %s (%s)") % (where or "logs", e))
        return 1
    finally:
        if source:
            source.close()
    if where and not any(n.startswith("logs/") for n in got):
        lines += ["", "NO LOG on the card: the game did not start at all, or not from %s." % DEST]
    log = OUT / "build.log"
    if log.is_file():
        got["build.log"] = shorten(log.read_bytes())
    if not got:
        print(tr("@@error nothing to gather: connect the SD card, give the FTP address, or copy the card's logs folder to %s",
                 "@@error rien à rassembler : branchez la carte SD, donnez l'adresse FTP, ou copiez le dossier logs de la carte dans %s") % ROOT)
        return 1
    table, names = name_addresses(got, OUT / "for-analysis" / "halo3.elf")
    if same is False:
        table = {}
        names = "WARNING: the card's .nro is not the one in out/. These names are therefore probably WRONG.\n\n" + names
    got["addresses.txt"] = names.encode()
    for n in [n for n in got if n.startswith("logs/rex/" + SLOW)]:
        got[os.path.basename(n)[:-4] + "-readable.txt"] = readable(got[n], table).encode()
    if LISTED:
        lines += ["", "Folders read:"] + ["  %s: %s" % x for x in LISTED.items()]
    got["summary.txt"] = ("\n".join(lines + ["", "Contents:"] + ["  %s (%d bytes)" % (n, len(got[n])) for n in sorted(got)]) + "\n").encode()
    # The user's name is in the computer's paths
    home = str(Path.home())
    hide = [(m.encode(), b"~") for m in {home, home.replace("\\", "/")} if len(home) > 3]
    hide += [(a, b"(address)") for a in servers(got)]
    OUT.mkdir(exist_ok=True)
    zip_ = OUT / ("report-%s.zip" % time.strftime("%Y%m%d-%H%M%S"))
    with zipfile.ZipFile(zip_, "w", zipfile.ZIP_DEFLATED) as z:
        for n in sorted(got):
            raw = got[n]
            for m, other in hide:
                raw = raw.replace(m, other)
            z.writestr(n, raw)
    print(tr("Report: %s (%d KB, %d files)", "Rapport : %s (%d Ko, %d fichiers)") % (zip_, zip_.stat().st_size // 1000 + 1, len(got)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
