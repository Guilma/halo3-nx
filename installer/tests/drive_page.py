"""The page's actions, driven as its script does, by test_unix.sh and test_windows.py."""
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
import zipfile
from pathlib import Path


class Page:
    def __init__(self, process):
        url = next(m[0] for line in process.stdout for m in [re.search(r"http://\S+", line)] if m)
        self.url, (self.base, self.key) = url, url.split("/?k=")

    def call(self, path, body=None, key=None):
        q = urllib.request.Request(self.base + path, data=None if body is None else json.dumps(body).encode(), headers={"X-Key": key or self.key})
        return json.load(urllib.request.urlopen(q))

    def until(self, *phases):
        for _ in range(1200):
            s = self.call("/state")
            if s["phase"] in phases:
                return s
            time.sleep(0.1)
        raise SystemExit("too long: %s" % s)


def report(page, card, root):
    game, logs = Path(card) / "switch/halo3-nx", Path(card) / "switch/halo3-nx/logs/rex"
    logs.mkdir(parents=True, exist_ok=True)
    for i in (1, 2, 9, 10, 11, 12):
        (game / ("logs/halo3_%03d.log" % i)).write_text("log %d %s\n" % (i, Path.home()))
    (logs / "rex_crash.log").write_text("==== test ====\npc 0x1 = imagen+0x5a8b0\n")
    (logs / "ralentissements.log").write_text('#1 DROP\n   thread "GPU ring"\n       10.0%  pc imagen+0x10\n        5.0%  pc imagen+0x10\n')
    (logs / "microcode.bin").write_bytes(b"game")
    (game / "halo3-menu.toml").write_text('halo3.system_link = true\nhalo3.link_server = "my.home.example, 203.0.113.7:5000"\n')
    (game / "logs/halo3_011.log").write_text("[link] my.home.example is 203.0.113.7\n")
    crashes = Path(card) / "atmosphere/crash_reports"
    crashes.mkdir(parents=True, exist_ok=True)
    for i in range(5):
        (crashes / ("0%d_010000000000100d.log" % (1700 + i))).write_text("ams %d" % i)
    assert page.call("/report", {"to": "?"})["problem"]
    page.call("/report", {"to": str(card)})
    s = page.until("reported", "failed")
    assert s["phase"] == "reported" and s["report"], s
    z = zipfile.ZipFile(Path(root) / "out" / s["report"])
    n = z.namelist()
    assert "logs/halo3_012.log" in n and "logs/halo3_009.log" in n and "logs/halo3_002.log" not in n, n
    assert not [x for x in n if x.endswith((".bin", ".nro", ".xex", ".elf", ".iso"))], n
    assert "atmosphere/01704_010000000000100d.log" in n and "atmosphere/01701_010000000000100d.log" not in n, n
    text = z.read("ralentissements-readable.txt").decode()
    assert "15.0%" in text and "#1 DROP" in text, text
    summary = z.read("summary.txt").decode()
    assert "built here: yes" in summary and "default.xex: present" in summary and "(game/.extracting): no" in summary, summary
    assert str(Path.home()).encode() not in b"".join(z.read(x) for x in n), "the user's name is in the report"
    settings = z.read("halo3-menu.toml").decode()
    assert "system_link = true" in settings and '"(address), (address):5000"' in settings, settings
    assert not [x for x in n if b"my.home" in z.read(x) or b"203.0.113" in z.read(x)], "the server's address is in the report"
    (game / "halo3-nx.nro").write_bytes(b"other")
    page.call("/report", {"to": str(card)})
    page.until("reported", "failed")
    z = zipfile.ZipFile(max((Path(root) / "out").glob("report-*.zip")))
    assert "WARNING" in z.read("addresses.txt").decode()
    page.call("/report", {"to": ""})
    s = page.until("reported", "failed")
    assert s["phase"] == "reported", s


def split(page, card, root):
    out = Path(root) / "out/halo3-nx"
    page.call("/split", {})
    s = page.until("cut", "failed")
    assert s["phase"] == "cut" and s["parts"] == 1 and s["percent"] == 100, s
    before = (out / "halo3.iso.00").stat().st_mtime_ns
    page.call("/split", {})
    page.until("cut", "failed")
    assert (out / "halo3.iso.00").stat().st_mtime_ns == before, "split again for nothing"
    page.call("/copy", {"to": str(card)})
    s = page.until("copied", "failed")
    assert s["phase"] == "copied", s
    assert not list((Path(card) / "switch/halo3-nx").glob("halo3.iso*")), "the parts do not go with Copy"


def everything(page, disc, card, root, fail, steps):
    """fail: a file that makes the compilation fail while it is there."""
    try:
        page.call("/state", key="wrong")
        raise SystemExit("the key is not checked")
    except urllib.error.HTTPError:
        pass
    english = urllib.request.urlopen(page.url).read().decode()
    assert '<html lang="en">' in english and "@KEY@" not in english
    page.call("/language", {})
    assert '<html lang="fr">' in urllib.request.urlopen(page.url).read().decode()
    assert "image" in page.call("/build", {})["problem"] if not page.call("/state")["disc"] else True
    page.call("/language", {})
    assert page.call("/pick", {"path": str(Path(disc).with_name("other.iso"))})["problem"]
    s = page.call("/pick", {"path": str(disc)})
    assert s["disc"]["name"] == "Halo 3.iso", s
    assert page.call("/build", {"slowlog": True})["phase"] == "build"
    s = page.until("done", "failed")
    assert s["phase"] == "done", s
    assert [x["state"] for x in s["steps"]] == ["done"] * steps and s["cards"] == [str(card)], s
    page.call("/copy", {"to": str(card)})
    s = page.until("copied", "failed")
    assert s["phase"] == "copied" and s["percent"] == 100 and (Path(card) / "switch/halo3-nx/game/default.xex").is_file(), s
    report(page, card, root)
    split(page, card, root)
    page.call("/copy", {"to": "127.0.0.1:9"})
    s = page.until("copied", "failed")
    assert s["phase"] == "failed" and "does not answer" in s["error"], s
    page.call("/back", {"done": True})
    Path(fail).touch()
    page.call("/build", {})
    s = page.until("done", "failed")
    assert "compilation" in s["error"], s
    os.unlink(fail)
    page.call("/build", {})
    time.sleep(0.7)
    page.call("/stop", {})
    s = page.until("stopped", "done")
    assert s["phase"] == "stopped", s
    page.call("/quit", {})


if __name__ == "__main__":
    import subprocess
    launcher, root, tmp, shell, steps = sys.argv[1:]
    env = dict(os.environ, H3_VOLUMES=tmp + "/vol", LANG="fr_FR.UTF-8")
    p = subprocess.Popen([shell, launcher, "--no-open"], stdout=subprocess.PIPE, text=True, env=env)
    everything(Page(p), tmp + "/My games/Halo 3.iso", tmp + "/vol/SD", root, tmp + "/fail", int(steps))
    p.wait(5)
