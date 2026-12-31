#!/usr/bin/env python3
"""Halo 3 for Switch, on a Mac, Linux or a Windows PC: the installer's page.

A page in the browser, served by this program to this computer alone (127.0.0.1, with a new key at each start). It starts
build.sh (Mac, Linux) or build.py (Windows), which does the work, and shows where it is from the @@ lines it writes. The
page sends nothing to the Internet.

Python's standard library only (3.9 or newer, Apple's).
"""
import argparse
import getpass
import hmac
import http.server
import json
import os
import re
import secrets
import shutil
import signal
import subprocess
import sys
import threading
import time
import webbrowser
from pathlib import Path
from urllib.parse import parse_qs, urlparse

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
from disc import MEDIA, TITLE, Image, Unreadable, execution_info  # noqa: E402
from lang import language, tr  # noqa: E402

ROOT = HERE.parent
OUT = ROOT / "out" / "halo3-nx"
LAST = ROOT / "out" / "last-disc.txt"
LOG = ROOT / "out" / "build.log"
WIN = os.name == "nt" or bool(os.environ.get("H3_AS_WINDOWS"))      # the second: for the tests
MAC = sys.platform == "darwin"
SCRIPT = HERE / ("build.py" if WIN else "build.sh")
NRO = "halo3-nx.nro"
ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b[()][A-Z0-9]")
ADDRESS = re.compile(r"^[A-Za-z0-9.-]{1,100}(:\d{1,5})?$")


def all_steps():
    steps = [("image", tr("Checking your image", "Vérification de votre image")), ("tools", tr("Build tools", "Outils de compilation")),
             ("sources", tr("Sources of halo3-nx", "Sources de halo3-nx")), ("translator", tr("Translation tool", "Outil de traduction")),
             ("translation", tr("Translating the game's code", "Traduction du code du jeu")),
             ("build", tr("Compiling for the Switch", "Compilation pour la Switch")), ("game", tr("The game's files", "Fichiers du jeu"))]
    return [s for s in steps if not WIN or s[0] != "translator"]    # Windows gets it ready-made


def wrong_image(path):
    """What is wrong with this image, seen at once (the build checks it thoroughly), or None."""
    name = os.path.basename(path)
    try:
        image = Image(path)
        if "default.xex" not in image.files:
            return tr("“%s” is not an Xbox 360 game disc.", "« %s » n'est pas un disque de jeu Xbox 360.") % name
        ident = execution_info(next(image.pieces("default.xex")))
        if not ident or ident[0] != TITLE:
            return tr("“%s” is not Halo 3.", "« %s » n'est pas Halo 3.") % name
        if ident[1] != MEDIA:
            return tr("“%s” is another edition of Halo 3, which halo3-nx cannot translate.",
                      "« %s » est une autre édition de Halo 3, que halo3-nx ne sait pas traduire.") % name
        if image.end_of_data() > image.size:
            return tr("“%s” is incomplete: the end of the file is missing.", "« %s » est incomplète : la fin du fichier manque.") % name
    except Unreadable:
        return tr("“%s” is not a readable Xbox disc image.", "« %s » n'est pas une image de disque Xbox lisible.") % name
    except (OSError, StopIteration):
        return tr("“%s” cannot be read.", "« %s » ne peut pas être lue.") % name
    return None


CHOOSE = r"""
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -AssemblyName System.Windows.Forms
$front = New-Object Windows.Forms.Form -Property @{TopMost = $true}
$f = New-Object Windows.Forms.OpenFileDialog -Property @{Title = '%s'; Filter = 'ISO (*.iso)|*.iso|*.*|*.*'}
if ($f.ShowDialog($front) -eq 'OK') { [Console]::Write($f.FileName) }
"""


def has_window():
    """Whether this computer can show a window to choose a file."""
    return WIN or bool(shutil.which("osascript") or shutil.which("zenity") or shutil.which("kdialog"))


def ask_image():
    """The file chosen in a window of the system, or None."""
    text = tr("Your disc image of Halo 3 (Xbox 360)", "Votre image disque de Halo 3 (Xbox 360)")
    if WIN:
        r = subprocess.run(["powershell", "-NoProfile", "-STA", "-Command", CHOOSE % text], capture_output=True, stdin=subprocess.DEVNULL,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        return r.stdout.decode("utf-8", "replace").strip("\ufeff\r\n") or None
    if shutil.which("osascript"):
        cmd = ["osascript", "-e", "activate", "-e", 'POSIX path of (choose file with prompt "%s")' % text]
    elif shutil.which("zenity"):
        cmd = ["zenity", "--file-selection", "--title=" + text, "--file-filter=ISO | *.iso *.ISO", "--file-filter=* | *"]
    else:
        cmd = ["kdialog", "--title", text, "--getopenfilename", str(Path.home()), "*.iso *.ISO"]
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    return r.stdout.rstrip("\n") or None if r.returncode == 0 else None


def reveal(path, select=False):
    try:
        if WIN:
            subprocess.Popen(["explorer", "/select," + str(path)] if select else ["explorer", str(path)])
        elif MAC or shutil.which("osascript"):
            subprocess.run(["open"] + (["-R"] if select else []) + [str(path)])
        else:
            subprocess.Popen(["xdg-open", str(path.parent if select else path)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except OSError:
        pass


class Worker:
    """The program at work, and what it said."""

    def __init__(self):
        self.lock = threading.Lock()
        self.pid = None
        self.reset("idle", [])

    def reset(self, phase, steps):
        self.phase = phase              # idle, build, split, copy, report; done, cut, copied, reported; stopping, stopped, failed
        self.steps = steps
        self.step = None
        self.percent = None
        self.detail = self.error = ""
        self.log = []
        self.began, self.ended = time.time(), None

    def line(self, text):
        text = ANSI.sub("", text).rstrip()
        if not text:
            return
        with self.lock:
            if text.startswith("@@"):
                word, _, rest = text[2:].partition(" ")
                if word == "step":
                    if rest == "copy" or any(rest == s for s, _ in self.steps):
                        self.step, self.percent, self.detail = rest, None, ""
                elif word == "percent" and rest.isdigit():
                    self.percent = min(100, int(rest))
                elif word == "detail":
                    self.detail = rest
                elif word == "error":
                    self.error = rest[:1].upper() + rest[1:]
                return
            self.log.append(text)
            del self.log[:-400]

    def start(self, phase, args, steps, program=None):
        """program: one of the tools in Python, instead of the build."""
        with self.lock:
            if self.pid:
                return False
            self.reset(phase, steps)
            env = dict(os.environ, H3_GUI="1", H3_LANG=language(), TERM="dumb", LANG=os.environ.get("LANG", "en_US.UTF-8"),
                       HOMEBREW_NO_ENV_HINTS="1", HOMEBREW_NO_COLOR="1")
            if shutil.which("osascript"):
                env["SUDO_ASKPASS"] = str(HERE / "askpass.sh")
            if WIN or program:
                p = subprocess.Popen([sys.executable, "-I", "-X", "utf8", str(program or SCRIPT)] + args, cwd=ROOT, env=env,
                                     stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                     **({"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt"
                                        else {"start_new_session": True}))
                self.pid, fd, wait = p.pid, p.stdout.fileno(), p.wait
            else:
                # a terminal of its own: sudo remembers the password there for a few minutes, instead of asking again
                import pty
                self.pid, fd = pty.fork()
                if self.pid == 0:
                    os.chdir(ROOT)
                    os.execve("/bin/bash", ["/bin/bash", str(SCRIPT)] + args, env)
                pid = self.pid

                def wait():
                    os.close(fd)
                    return os.waitpid(pid, 0)[1]
        threading.Thread(target=self._follow, args=(fd, wait), daemon=True).start()
        return True

    def _follow(self, fd, wait):
        LOG.parent.mkdir(exist_ok=True)
        rest = b""
        with open(LOG, "ab") as log:
            log.write(("\n---- %s\n" % time.strftime("%Y-%m-%d %H:%M:%S")).encode())
            while True:
                try:
                    data = os.read(fd, 65536)
                except OSError:             # Linux: the end of a terminal is an error
                    data = b""
                if not data:
                    break
                log.write(data)
                log.flush()
                *lines, rest = re.split(rb"\r\n|\n|\r", rest + data)
                for one in lines:
                    self.line(one.decode("utf-8", "replace"))
        self.line(rest.decode("utf-8", "replace"))
        status = wait()
        with self.lock:
            self.pid, self.ended = None, time.time()
            if self.phase == "stopping":
                self.phase = "stopped"
            elif status:
                self.phase = "failed"
                self.error = self.error or tr("The program stopped without saying why: see the log.",
                                              "Le programme s'est arrêté sans dire pourquoi : voyez le journal.")
            else:
                self.phase = {"copy": "copied", "report": "reported", "split": "cut"}.get(self.phase, "done")

    def stop(self):
        with self.lock:
            if self.pid:
                self.phase = "stopping"
                if os.name == "nt":
                    subprocess.run(["taskkill", "/T", "/F", "/PID", str(self.pid)], capture_output=True)
                else:
                    os.killpg(self.pid, signal.SIGTERM)     # it leads its own group

    def state(self):
        with self.lock:
            at = [s for s, _ in self.steps].index(self.step) if self.step in dict(self.steps) else -1
            return {
                "phase": self.phase, "step": self.step, "percent": self.percent, "detail": self.detail,
                "error": self.error, "log": self.log[-120:],
                "seconds": int((self.ended or time.time()) - self.began),
                "steps": [{"label": label, "state": "done" if i < at or self.phase in ("done", "cut", "copied", "reported")
                           else "now" if i == at else "todo"} for i, (_, label) in enumerate(self.steps)],
            }


class App:
    def __init__(self, disc=""):
        self.worker = Worker()
        self.key = secrets.token_urlsafe(24)
        self.seen = time.time()
        self.disc = disc
        if not self.disc and LAST.is_file():
            last = LAST.read_text(encoding="utf-8").strip()
            self.disc = last if os.path.isfile(last) else ""
        if (OUT / NRO).is_file():        # built already: the copy's page first
            self.worker.reset("done", [])

    def cards(self):
        """The SD cards that have been in a Switch."""
        found = []
        if os.name == "nt":
            system = os.environ.get("SystemDrive", "C:")[:1].upper()
            found = [Path(c + ":\\") for c in "CDEFGHIJKLMNOPQRSTUVWXYZ" if c != system and os.path.isdir(c + ":\\")]
        else:
            places = [os.environ["H3_VOLUMES"]] if "H3_VOLUMES" in os.environ else ["/Volumes"] if MAC else \
                ["/media/" + getpass.getuser(), "/run/media/" + getpass.getuser(), "/media", "/mnt"]
            for place in places:
                try:
                    found += sorted(Path(place).iterdir())
                except OSError:
                    pass
        cards = []
        for v in found:
            try:
                if any((v / d).is_dir() for d in ("Nintendo", "atmosphere", "switch")) and os.access(v, os.W_OK):
                    cards.append(str(v))
            except OSError:
                pass
        return cards

    def state(self):
        s = self.worker.state()
        s["disc"] = {"path": self.disc, "name": os.path.basename(self.disc),
                     "gb": round(os.path.getsize(self.disc) / 1e9, 1)} if os.path.isfile(self.disc) else None
        s["window"] = has_window()
        s["nro"] = round((OUT / NRO).stat().st_size / 1e6) if (OUT / NRO).is_file() else 0
        s["game"] = (OUT / "game" / "default.xex").is_file() and not (OUT / "game" / ".extracting").is_file()
        s["cards"] = self.cards()
        s["parts"] = len(list(OUT.glob("halo3.iso.[0-9][0-9]")))
        s["report"] = max((p.name for p in (ROOT / "out").glob("report-*.zip")), default="")
        return s

    def do(self, what, form):
        """An action of the page: None, or what is wrong."""
        busy = self.worker.pid is not None
        no_image = tr("Choose your Halo 3 image first.", "Choisissez d'abord votre image de Halo 3.")
        no_address = tr("Give the address that the Switch shows, like 192.168.0.12:5000.",
                        "Donnez l'adresse que la Switch affiche, comme 192.168.0.12:5000.")
        if what == "language" and not busy:
            os.environ["H3_LANG"] = "en" if language() == "fr" else "fr"
        elif what == "pick" and not busy:
            typed = str(form.get("path", "")).strip().strip("'\"")
            path = os.path.expanduser(typed) if typed else ask_image() if has_window() else None
            wrong = wrong_image(path) if path else None
            if wrong:
                return wrong
            self.disc = path or self.disc
        elif what == "build" and not busy:
            if not os.path.isfile(self.disc):
                return no_image
            args, steps = ["--iso", self.disc], all_steps()
            if form.get("game"):
                args.append("--game-folder")
            else:
                steps.pop()
            args += ["--cpu", "1785" if form.get("fast") else "0"]
            args += [option for name, option in (("lto", "--lto"), ("safe", "--safe"), ("light", "--light")) if form.get(name)]
            if not form.get("slowlog"):
                args.append("--no-log")
            self.worker.start("build", args, steps)
        elif what == "copy" and not busy:
            to = str(form.get("to", "")).strip()
            if to not in self.cards() and not ADDRESS.match(to):
                return no_address
            self.worker.start("copy", ["--copy", "--to", to] + (["--iso", self.disc] if self.disc else []), [])
        elif what == "split" and not busy:
            if not os.path.isfile(self.disc):
                return no_image
            self.worker.start("split", [self.disc, str(OUT)], [], HERE / "split_iso.py")
        elif what == "report" and not busy:
            to = str(form.get("to", "")).strip()
            if to and to not in self.cards() and not ADDRESS.match(to):
                return no_address
            self.worker.start("report", ["--from", to] if to else [], [], HERE / "report.py")
        elif what == "showreport":
            reports = sorted((ROOT / "out").glob("report-*.zip"))
            if reports:
                reveal(reports[-1], True)
        elif what == "stop":
            self.worker.stop()
        elif what == "back" and not busy:
            self.worker.reset("done" if form.get("done") and (OUT / NRO).is_file() else "idle", [])
        elif what == "show":
            reveal(OUT, True)
        elif what == "log":
            reveal(LOG)
        elif what == "quit" and not busy:
            threading.Timer(0.3, lambda: os._exit(0)).start()
        return None


def handler(app, port):
    hosts = {"127.0.0.1:%d" % port, "localhost:%d" % port}

    class Handler(http.server.BaseHTTPRequestHandler):
        def answer(self, code, body, kind="application/json; charset=utf-8"):
            data = body if isinstance(body, bytes) else json.dumps(body).encode()
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Frame-Options", "DENY")
            self.send_header("Referrer-Policy", "no-referrer")
            self.send_header("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; "
                             "script-src 'unsafe-inline'; connect-src 'self'; form-action 'none'; base-uri 'none'")
            self.end_headers()
            self.wfile.write(data)

        def allowed(self, key):
            """From another web page, neither the host nor the key is right."""
            return self.headers.get("Host") in hosts and hmac.compare_digest(key or "", app.key)

        def do_GET(self):
            url = urlparse(self.path)
            if url.path == "/" and self.allowed(parse_qs(url.query).get("k", [""])[0]):
                page = (HERE / "index.html").read_text(encoding="utf-8").replace("@KEY@", app.key).replace("@LANG@", language())
                self.answer(200, page.encode(), "text/html; charset=utf-8")
            elif url.path == "/state" and self.allowed(self.headers.get("X-Key")):
                app.seen = time.time()
                self.answer(200, app.state())
            elif url.path == "/favicon.ico":
                self.answer(200, b"", "image/x-icon")
            else:
                self.answer(404, {"error": "no"})

        def do_POST(self):
            try:
                n = int(self.headers.get("Content-Length") or 0)
            except ValueError:
                n = -1
            if not self.allowed(self.headers.get("X-Key")) or not 0 <= n <= 10000:
                self.answer(404, {"error": "no"})
                return
            try:
                form = json.loads(self.rfile.read(n) or b"{}")
            except ValueError:
                form = None
            if not isinstance(form, dict):
                self.answer(400, {"error": "no"})
                return
            error = app.do(self.path.lstrip("/"), form)
            self.answer(200, dict(app.state(), problem=error))

        def log_message(self, *args):
            pass

    return Handler


def main():
    ap = argparse.ArgumentParser(description="Halo 3 for Switch: the installer's page")
    ap.add_argument("iso", nargs="?", default="", help="the disc image, dragged onto the window")
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--no-open", action="store_true", help="give the address without opening the browser")
    a = ap.parse_args()
    if WIN:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    disc = os.path.abspath(a.iso) if a.iso else ""
    wrong = wrong_image(disc) if disc else None
    if wrong:
        print(wrong + "\n")
        disc = ""
    app = App(disc)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", a.port), http.server.BaseHTTPRequestHandler)
    port = server.server_address[1]
    server.RequestHandlerClass = handler(app, port)
    server.daemon_threads = True
    url = "http://127.0.0.1:%d/?k=%s" % (port, app.key)
    print(tr("The installer is open in your browser. If not, open this address:\n\n  %s\n\nKeep this window open during the work.",
             "L'installateur est ouvert dans votre navigateur. Sinon, ouvrez cette adresse :\n\n  %s\n\n"
             "Laissez cette fenêtre ouverte pendant le travail.") % url, flush=True)
    if not a.no_open:
        if MAC:
            subprocess.run(["open", url])
        elif WIN or os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY"):     # else it could be a text browser
            webbrowser.open(url)

    def idle():         # the page closed for an hour, and nothing at work
        while True:
            time.sleep(60)
            if app.worker.pid is None and time.time() - app.seen > 3600:
                os._exit(0)

    threading.Thread(target=idle, daemon=True).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        app.worker.stop()


if __name__ == "__main__":
    sys.exit(main())
