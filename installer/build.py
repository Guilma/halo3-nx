#!/usr/bin/env python3
r"""From your disc image of Halo 3 (Xbox 360) to halo3-nx.nro, on Windows.

The page (installer\app.py) runs this program; it can also be used alone:

    "Halo 3 for Windows.bat" --terminal [options]

Run it again after a stop: what is done is not done twice. The tools, the sources and the compilation go to C:\halo3-nx
(delete it to start afresh, or set H3_WORK=...), devkitPro to C:\devkitPro.
"""
import argparse
import hashlib
import os
import re
import runpy
import shutil
import stat
import subprocess
import sys
import time
import webbrowser
import zipfile
from pathlib import Path

WIN = os.name == "nt"
EXE = ".exe" if WIN else ""
TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
READY = ROOT / "out" / "halo3-nx"
LAST = ROOT / "out" / "last-disc.txt"
GUI = bool(os.environ.get("H3_GUI"))
sys.dont_write_bytecode = True
sys.path.insert(0, str(TOOLS))
import disc  # noqa: E402
import sources  # noqa: E402
from lang import tr  # noqa: E402

# The exact version of the engine that patches/ applies to
SDK_URL = "https://github.com/nx-mod/rexglue-sdk-nx.git"
SDK_COMMIT = "37c7ce9dd75d389427a2700925db990cccf2b327"
PATCH = ROOT / "patches" / "rexglue-sdk-nx.patch"
DEVKITPRO_PAGE = "https://devkitpro.org/wiki/Getting_Started"
PYPI = "https://files.pythonhosted.org/packages/"
# (folder, program, address, SHA-256): any other file than that one is refused
PORTABLES = [
    ("git", "cmd/git.exe", "https://github.com/git-for-windows/git/releases/download/v2.55.0.windows.2/"
     "MinGit-2.55.0.2-64-bit.zip", "e3ea2944cea4b3fabcd69c7c1669ef69b1b66c05ac7806d81224d0abad2dec31"),
    ("cmake", "cmake/data/bin/cmake.exe", PYPI + "18/58/909d6d99acb4e0886d0f660cf4e0fb26f586590e370b2e4ce7a10d06b145/"
     "cmake-3.31.6-py3-none-win_amd64.whl", "bbaed969cef3c427f4f17591feb28db4ae595e3a4bbd45cb35522cee14df6a32"),
    ("ninja", "ninja-1.13.2.data/scripts/ninja.exe", PYPI + "3f/dd/3766b5f4d32e8a9b97d195496b0b01fbbe2e1a41669dab0cd6492a6ce199/"
     "ninja-1.13.2-py3-none-win_amd64.whl", "1293f4078278b70d0ee4b6cc8f3a9e030656c9b2f59909970343c4fe76070118"),
]


class Stop(Exception):
    pass


def say(text=""):
    print(text, flush=True)


def title(text):
    say("\n== " + text)


def step(name):
    if GUI:
        say("@@step " + name)


def detail(text):
    if GUI:
        say("@@detail " + text)


def choose_work():
    """A folder with a short path, without spaces or accents: the compiler and Windows need it."""
    if os.environ.get("H3_WORK"):
        return Path(os.environ["H3_WORK"])
    return Path(os.environ.get("SystemDrive", "C:") + "\\halo3-nx")


def choose_devkitpro():
    # devkitPro's installer writes /opt/devkitpro in DEVKITPRO: a path of its own tools, not of Windows.
    wanted = os.environ.get("DEVKITPRO", "")
    if wanted and Path(wanted).is_dir() and (not WIN or re.match(r"^[A-Za-z]:", wanted)):
        return Path(wanted)
    for letter in "CDEFG":
        if WIN and Path(letter + ":/devkitPro").is_dir():
            return Path(letter + ":/devkitPro")
    return Path("C:/devkitPro")


WORK = choose_work()
SRC = WORK / "src"
SDK = SRC / "sdk"


def run(cmd, cwd=None, env=None, follow=False, log=None):
    """Runs a program, shows what it says, and returns its exit code."""
    whole = dict(os.environ, PYTHONUTF8="1", **(env or {}))
    p = subprocess.Popen([str(c) for c in cmd], cwd=cwd, env=whole, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    for raw in p.stdout:
        line = raw.decode("utf-8", "replace").rstrip()
        if log is not None:
            log.append(line)
            continue
        say(line)
        m = re.match(r"\[(\d+)/(\d+)\]", line) if follow else None
        if m and GUI and int(m[2]):
            say("@@percent %d" % (100 * int(m[1]) // int(m[2])))
            say("@@detail %s / %s" % (m[1], m[2]))
    return p.wait()


def free_gb(folder):
    d = Path(folder)
    while not d.exists():
        d = d.parent
    return shutil.disk_usage(d).free // (1 << 30)


def memory_gb():
    if WIN:
        import ctypes

        class Status(ctypes.Structure):
            _fields_ = [("size", ctypes.c_ulong), ("load", ctypes.c_ulong)] + \
                [(n, ctypes.c_ulonglong) for n in ("total", "free", "page", "pagefree", "virt", "virtfree", "ext")]
        e = Status(ctypes.sizeof(Status))
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(e))
        size = e.total
    else:
        size = os.sysconf("SC_PAGE_SIZE") * os.sysconf("SC_PHYS_PAGES")
    return round(size / (1 << 30))


def stay_awake():
    if WIN:
        import ctypes
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000001)      # ES_CONTINUOUS | ES_SYSTEM_REQUIRED


def delete(folder):
    """A folder of WORK only. Git makes its objects read-only, which Windows refuses to delete."""
    folder = Path(folder)
    if WORK not in folder.parents:
        raise Stop("unexpected folder: %s" % folder)

    def allow(action, path, _):
        os.chmod(path, stat.S_IWRITE)
        action(path)
    if folder.exists():
        shutil.rmtree(folder, onerror=allow)


def sha256(*files):
    h = hashlib.sha256()
    for f in sorted(files):
        h.update(Path(f).read_bytes())
    return h.hexdigest()


# ---- the tools --------------------------------------------------------------
def program(name):
    """WORK's own; elsewhere than on Windows (for the tests), the system's."""
    if not WIN:
        return Path(shutil.which(name) or name)
    return WORK / "tools" / name / next(p for n, p, _, _ in PORTABLES if n == name)


def install_portables():
    for name, prog, url, expected in PORTABLES:
        folder = WORK / "tools" / name
        if (folder / prog).is_file():
            continue
        detail(tr("Downloading ", "Téléchargement de ") + name)
        say("  " + url)
        archive = WORK / "tools" / (name + ".zip")
        archive.parent.mkdir(parents=True, exist_ok=True)
        curl = shutil.which("curl")
        if not curl or run([curl, "-fsSL", "--retry", "3", "-o", archive, url]):
            raise Stop(tr("%s could not be downloaded: check the connection", "%s n'a pas pu être téléchargé : vérifiez la connexion à Internet") % name)
        if sha256(archive) != expected:
            archive.unlink()
            raise Stop(tr("the %s that was downloaded is not the expected file: it was not used. Start again.",
                          "%s téléchargé n'est pas le fichier attendu : il n'a pas été utilisé. Relancez.") % name)
        delete(folder)
        with zipfile.ZipFile(archive) as z:
            z.extractall(folder)
        archive.unlink()


def has_dkp(dkp):
    return (dkp / "devkitA64/bin" / ("aarch64-none-elf-g++" + EXE)).is_file() and \
        (dkp / "tools/bin" / ("elf2nro" + EXE)).is_file() and \
        all((dkp / f).is_file() for f in ("libnx/switch.specs", "libnx/include/deko3d.h", "portlibs/switch/lib/libjpeg.a"))


def running_programs():
    try:
        return subprocess.run(["tasklist", "/FO", "CSV", "/NH"], capture_output=True).stdout.decode("ascii", "ignore").lower()
    except OSError:
        return ""


def install_dkp():
    """Returns devkitPro's folder, with what compiles for the Switch."""
    dkp = choose_devkitpro()
    if has_dkp(dkp):
        return dkp
    title(tr("devkitPro, the Switch's compiler", "devkitPro, le compilateur pour la Switch"))
    pacman = "msys2/usr/bin/pacman.exe"
    if not (dkp / pacman).is_file():
        # devkitPro asks to go through its page rather than link straight to its installer
        say(tr("  devkitPro's page is opening: download the Windows installer, run it and keep the choices it offers,\n"
               "  “Switch Development” at least, in C:\\devkitPro. The rest carries on here by itself.\n  ",
               "  La page de devkitPro s'ouvre : téléchargez l'installeur Windows, lancez-le et gardez les choix proposés,\n"
               "  au moins « Switch Development », dans C:\\devkitPro. La suite reprend ici toute seule.\n  ") + DEVKITPRO_PAGE)
        detail(tr("Install devkitPro from the page that just opened (keep “Switch Development” ticked). Waiting for it.",
                  "Installez devkitPro depuis la page qui vient de s'ouvrir (gardez « Switch Development » coché). J'attends la fin."))
        webbrowser.open(DEVKITPRO_PAGE)
        quiet = 0
        while quiet < 4:
            time.sleep(5)
            dkp = choose_devkitpro()
            now = running_programs()
            quiet = quiet + 1 if (dkp / pacman).is_file() and "devkitpro" not in now and "pacman.exe" not in now else 0
    detail(tr("devkitPro's Switch tools", "Outils Switch de devkitPro"))
    run([dkp / "msys2/usr/bin/bash.exe", "-lc", "pacman -Sy --needed --noconfirm switch-dev switch-libjpeg-turbo"])
    if not has_dkp(dkp):
        raise Stop(tr("devkitPro's Switch tools are incomplete in %s (see the log; starting again is often enough)",
                      "les outils Switch de devkitPro sont incomplets dans %s (voir le journal ; relancer suffit souvent)") % dkp)
    return dkp


# ---- the sources ------------------------------------------------------------
def git_env():
    """Line ends and long names that do not depend on the computer's settings, submodules included."""
    settings = {"core.autocrlf": "false", "core.eol": "lf", "core.longpaths": "true", "core.symlinks": "false",
                "advice.detachedHead": "false"}
    env = {"GIT_CONFIG_COUNT": str(len(settings)), "GIT_TERMINAL_PROMPT": "0"}
    for i, (key, value) in enumerate(settings.items()):
        env["GIT_CONFIG_KEY_%d" % i], env["GIT_CONFIG_VALUE_%d" % i] = key, value
    env["PATH"] = str(program("git").parent) + os.pathsep + os.environ.get("PATH", "")
    return env


def take(url, version, folder):
    """That exact version, without the history."""
    git, env = program("git"), git_env()
    folder.mkdir(parents=True, exist_ok=True)
    if not (folder / ".git").is_dir() and run([git, "init", "-q", folder], env=env):
        return False
    if run([git, "-C", folder, "cat-file", "-e", version + "^{commit}"], env=env, log=[]) and \
            run([git, "-C", folder, "fetch", "-q", "--depth", "1", url, version], env=env):
        return False
    # The files added by an earlier patch; what git ignores (compilation) stays.
    return not run([git, "-C", folder, "checkout", "-q", "-f", "--detach", version], env=env) and \
        not run([git, "-C", folder, "clean", "-fdq", "-e", "/thirdparty"], env=env)


def replace_links(folder):
    """Without special rights, Windows makes no links: Git writes a text instead, the path it points to. A copy goes there."""
    links = []
    run([program("git"), "-C", folder, "ls-files", "-s"], env=git_env(), log=links)
    for line in links:
        if not line.startswith("120000 "):
            continue
        link = folder / line.split("\t")[1]
        if link.is_symlink() or not link.is_file() or link.stat().st_size > 1000:
            continue
        target = (link.parent / link.read_bytes().decode("utf-8", "replace")).resolve()
        if folder.resolve() in target.parents and target.is_file():
            shutil.copyfile(target, link)


def prepare_libraries():
    """What tools/switch_setup.py does, without "git submodule": that is a shell script, fragile on Windows."""
    git, env = program("git"), git_env()
    failed = Stop(tr("the engine's libraries could not be downloaded. Start again: what is there is kept.",
                     "les bibliothèques du moteur n'ont pas pu être téléchargées. Relancez : ce qui est déjà là est gardé."))
    label = tr("The engine's libraries: ", "Les bibliothèques du moteur : ")
    planned = runpy.run_path(str(SDK / "tools" / "switch_setup.py"))
    urls, versions = [], []
    run([git, "-C", SDK, "config", "-f", ".gitmodules", "--get-regexp", r"^submodule\..*\.(path|url)$"], env=env, log=urls)
    run([git, "-C", SDK, "ls-files", "-s", "thirdparty"], env=env, log=versions)
    values = dict(line.split(" ", 1) for line in urls if " " in line)
    url_of = {values[c]: values.get(c[:-len("path")] + "url", "") for c in values if c.endswith(".path")}
    version_of = {line.split("\t")[1]: line.split()[1] for line in versions if line.startswith("160000 ")}
    for name in planned["SUBMODULES"]:
        path = "thirdparty/" + name
        detail(label + name)
        if not url_of.get(path) or not version_of.get(path) or not take(url_of[path], version_of[path], SDK / path):
            raise failed
        replace_links(SDK / path)
    before = dict(os.environ)
    os.environ.update(env)              # its own calls to git: by name, and with the same settings
    try:
        for repository in planned["DEKO3D"]:
            detail(label + repository[3])
            planned["fetch"](*repository)
        planned["overlay"]()
    except (subprocess.CalledProcessError, OSError):
        raise failed
    finally:
        os.environ.clear()
        os.environ.update(before)


def change_version():
    """Another version of the engine: its libraries, the translation and the compilations are to be done again."""
    here = []
    if not (SDK / ".git").is_dir():
        return
    run([program("git"), "-C", SDK, "rev-parse", "HEAD"], env=git_env(), log=here)
    if here and here[0].strip() == SDK_COMMIT:
        return
    for folder in (SDK / "thirdparty", SDK / "out", SRC / "halo3" / "out", SRC / "halo3" / "generated"):
        delete(folder)
    (WORK / "translation.ok").unlink(missing_ok=True)


def prepare_sources():
    """Returns the fingerprint of the engine and of what the translation depends on."""
    engine = "%s %s" % (SDK_COMMIT, hashlib.sha256(PATCH.read_bytes()).hexdigest()[:16])
    note = WORK / "sdk.ok"
    if not note.is_file() or note.read_text() != engine:
        note.unlink(missing_ok=True)
        change_version()
        detail(tr("The ReXGlue engine", "Le moteur ReXGlue"))
        if not take(SDK_URL, SDK_COMMIT, SDK):
            raise Stop(tr("halo3-nx's engine could not be downloaded (github.com/nx-mod/rexglue-sdk-nx): check the connection",
                          "le moteur de halo3-nx n'a pas pu être téléchargé (github.com/nx-mod/rexglue-sdk-nx) : vérifiez la connexion à Internet"))
        # A clone made on Windows may have given the patch its line ends
        patch = WORK / "engine.patch"
        data = PATCH.read_bytes()
        patch.write_bytes(data.replace(b"\r\n", b"\n") if data[:200].count(b"\r\n") else data)
        if run([program("git"), "-C", SDK, "apply", "--whitespace=nowarn", patch], env=git_env()):
            raise Stop(tr("the engine's patch does not apply: delete %s and start again",
                          "le correctif du moteur ne s'applique pas : supprimez %s et relancez") % WORK)
        replace_links(SDK)
        prepare_libraries()
        note.write_text(engine)
    return engine + " " + sources.copy(ROOT, SRC)


# ---- the translation ---------------------------------------------------------
def signature(folder):
    """The translated code, whatever its line ends."""
    h = hashlib.sha256()
    for f in sorted((p for p in Path(folder).rglob("*") if p.suffix in (".cpp", ".h") or p.name == "sources.cmake"),
                    key=lambda p: p.relative_to(folder).as_posix()):
        h.update(f.relative_to(folder).as_posix().encode() + b"\n" + f.read_bytes().replace(b"\r\n", b"\n"))
    return h.hexdigest()


def try_translator(translator):
    """A small Xbox program of ours, translated here: the result must be, to the byte, the one obtained on Linux."""
    place = WORK / "check"
    delete(place)
    with zipfile.ZipFile(TOOLS / "windows" / "check.zip") as z:
        z.extractall(place)
    said = []
    try:
        code = run([translator, "codegen", "--ignore-stamp", "essai_manifest.toml"], cwd=place, log=said)
    except OSError as e:
        raise Stop(tr("the translator does not start (%s). If an antivirus put it aside, allow %s.",
                      "le traducteur ne démarre pas (%s). Si un antivirus l'a mis de côté, autorisez %s.") % (e, translator))
    got = signature(place / "generated") if (place / "generated").is_dir() else ""
    if code or got != (TOOLS / "windows" / "check.sha256").read_text().split()[0]:
        for line in said[-25:]:
            say(line)
        raise Stop(tr("the translator does not give the expected result on this PC (code %s): stopping rather than building a wrong game.",
                      "le traducteur ne donne pas le résultat attendu sur ce PC (code %s) : je m'arrête plutôt que de fabriquer un jeu faux.") % code)


def complete_translator(folder):
    """The archive holds none of the console's keys. To open the game's executable, the translator needs those that are in
    the engine's own source code, which has just been downloaded: they are put in their place here."""
    want, name = (TOOLS / "windows" / "translator.sha256").read_text().splitlines()[1].split()[:2]
    place = b"Taken from the engine's own source code by installer/build.py   "
    table = re.search(r"kMasterKeys = \{\{(.*?)\}\};", (SDK / "src/filesystem/xex.cpp").read_text(encoding="utf-8"), re.S)
    keys = b"".join(bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", key)).ljust(16, b"\0")
                    for key in re.findall(r"\{([^{}]*)\}", table[1])) if table else b""
    data = (folder / name).read_bytes()
    if len(keys) == len(place) and data.count(place) == 1:
        (folder / name).write_bytes(data.replace(place, keys))
    if sha256(folder / name) != want:
        raise Stop(tr("the translator could not be completed from the engine's sources: delete %s and start again",
                      "le traducteur n'a pas pu être complété à partir des sources du moteur : supprimez %s et relancez") % WORK)


def install_translator():
    """Unpacks installer/windows/translator.zip (or H3_REXGLUE, for the tests), after checking it."""
    folder = WORK / "tools" / "translator"
    if os.environ.get("H3_REXGLUE"):
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copy2(os.environ["H3_REXGLUE"], folder / ("rexglue" + EXE))
        return folder / ("rexglue" + EXE), sha256(os.environ["H3_REXGLUE"])[:16]
    archive = TOOLS / "windows" / "translator.zip"
    if not archive.is_file() or sha256(archive) != (TOOLS / "windows" / "translator.sha256").read_text().split()[0]:
        raise Stop(tr("installer\\windows\\translator.zip is missing or damaged: download the project again",
                      "installer\\windows\\translator.zip manque ou est abîmé : téléchargez de nouveau le projet"))
    delete(folder)
    with zipfile.ZipFile(archive) as z:
        z.extractall(folder)
    complete_translator(folder)
    return folder / "rexglue.exe", sha256(archive)[:16]


def translate(iso, mark, safe):
    note, game = WORK / "translation.ok", SRC / "halo3"
    translator, version = install_translator()
    done = "%s %s safe=%d" % (mark, version, safe)
    if note.is_file() and note.read_text() == done and (game / "generated/default/sources.cmake").is_file():
        return
    note.unlink(missing_ok=True)
    detail(tr("Trying the translator", "Essai du traducteur"))
    try_translator(translator)
    say(tr("  Translator checked on a test program.", "  Traducteur vérifié sur un programme d'essai."))
    detail(tr("Reading the code on your disc", "Lecture du code sur votre disque"))
    disc.extract(disc.Image(iso), disc.CODE, str(game / "assets" / "game_root"))
    detail(tr("To C++ (a few minutes)", "Traduction en C++ (quelques minutes)"))
    failed = Stop(tr("the translation of the code stopped (the log says more)", "la traduction du code s'est arrêtée (le journal en dit plus)"))
    manifest = sorted(game.glob("*_manifest.toml"))[0].name
    said = []
    code = run([translator, "codegen", "--ignore-stamp", manifest], cwd=game, log=said)
    (game / "codegen.log").write_text("\n".join(said), encoding="utf-8")
    if code:
        for line in said[-40:]:
            say(line)
        raise failed

    def tool(name, *args):
        return run([sys.executable, SRC / "tools" / name, *args], cwd=SRC)
    for gen in sorted(d for d in (game / "generated").iterdir() if d.is_dir() and list(d.glob("*_recomp.*.cpp"))):
        if safe and gen.name != "default":
            continue
        if tool("llamadas_directas.py", "--gen", gen):
            raise failed
        if safe:
            if tool("guest_memory.py", "--gen", gen):
                raise failed
        elif tool("optimize_generated.py", "--gen", gen, "--report"):
            # It writes nothing before it has understood everything: the code stays the translator's, only slower.
            say("  %s is NOT optimized (see above)" % gen.name)
    # tools/particles.sh needs a C++ compiler for this computer, which a Windows PC does not have.
    say(tr("  The particle programs are not compiled ahead on Windows: the game interprets them, a little slower.",
           "  Les programmes de particules ne sont pas compilés d'avance sous Windows : le jeu les interprète, un peu plus lentement."))
    note.write_text(done)


# ---- the compilation ----------------------------------------------------------
def compile_game(dkp, jobs, lto):
    out, env = SRC / "halo3" / "out" / "sw", {"DEVKITPRO": dkp.as_posix()}
    cmake, ninja = program("cmake"), program("ninja")
    said = []
    if run([cmake, "-S", SRC / "halo3", "-B", out, "-G", "Ninja", "-DCMAKE_MAKE_PROGRAM=" + ninja.as_posix(),
            "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_TOOLCHAIN_FILE=" + (SRC / "tools/switch/cmake/switch-devkitA64.cmake").as_posix(),
            "-DREXSDK_DIR=" + SDK.as_posix(), "-DREXGLUE_PLATFORM_SWITCH=ON", "-DREXGLUE_SWITCH_DEKO3D=ON",
            "-DHALO3_LTO=" + ("ON" if lto else "OFF")], env=env, log=said):
        for line in said[-30:]:
            say(line)
        raise Stop(tr("the compilation for the Switch could not be prepared (the log says more)",
                      "la compilation pour la Switch n'a pas pu être préparée (le journal en dit plus)"))
    if run([cmake, "--build", out, "-j", jobs], env=env, follow=True):
        raise Stop(tr("the compilation stopped (the log says more). Starting again carries on from there. Out of memory? Close other "
                      "programs, or start again with --terminal --jobs 1.",
                      "la compilation s'est arrêtée (le journal en dit plus). Relancer reprend où elle en était. Mémoire insuffisante ? "
                      "Fermez d'autres programmes, ou relancez avec --terminal --jobs 1."))
    since = (WORK / "translation.ok").stat().st_mtime
    nros = [p for d in (out, SDK / "out") if d.is_dir() for p in d.rglob("halo3.nro") if p.stat().st_mtime >= since]
    if not nros:
        raise Stop(tr("halo3.nro cannot be found after the compilation", "halo3.nro est introuvable après la compilation"))
    return nros[0]


def name_engine(nm, elf, out):
    """The names of the engine's functions and their address, with nothing of the game: enough to read the logs."""
    try:
        r = subprocess.run([str(nm), "-C", "-n", "--defined-only", str(elf)], capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=300)
    except (OSError, subprocess.SubprocessError):
        return
    lines = [x[8:140] for x in r.stdout.splitlines()
             if re.match(r"[0-9a-f]+ [tTwW] ", x) and not re.search(r" (rx_sub_|sub_|__imp__|rex_)", x)]
    if lines:
        out.write_text(time.strftime("# %Y-%m-%d %H:%M:%S\n") + "\n".join(lines) + "\n", encoding="utf-8")


def prepare_folder(dkp, nro, cpu, log, light):
    READY.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(nro, READY / "halo3-nx.nro.part")
    os.replace(READY / "halo3-nx.nro.part", READY / "halo3-nx.nro")
    analysis = ROOT / "out" / "for-analysis"        # stays here: it gives the logs' addresses a name
    analysis.mkdir(exist_ok=True)
    for elf in (nro.with_name("halo3"), nro.with_name("halo3.elf")):
        if elf.is_file():
            shutil.copyfile(elf, analysis / "halo3.elf")
            name_engine(dkp / "devkitA64/bin" / ("aarch64-none-elf-nm" + EXE), elf, analysis / "engine.txt")
            break
    text = (TOOLS / "halo3.toml.in").read_text(encoding="utf-8")
    for key, value in (("CPU", cpu), ("EFFECTS", "false" if light else "true"), ("LOG", "true" if log else "false")):
        text = text.replace("@%s@" % key, str(value))
    (READY / "halo3.toml").write_text(text, encoding="utf-8", newline="\n")


def extract_game(iso):
    need = os.path.getsize(iso) // (1 << 30) + 1
    if not (READY / "game" / "default.xex").is_file() and free_gb(ROOT) < need:
        raise Stop(tr("about %d GB must be free in this folder for the game's files",
                      "il faut environ %d Go libres dans ce dossier pour les fichiers du jeu") % need)
    READY.mkdir(parents=True, exist_ok=True)
    if run([sys.executable, "-I", TOOLS / "to_switch.py", "--iso", iso, "--folder", READY]):
        raise Stop(tr("the game's files could not be extracted (see the log)", "les fichiers du jeu n'ont pas pu être extraits (voir le journal)"))


def options():
    ap = argparse.ArgumentParser(prog="Halo 3 for Windows.bat --terminal", description="Builds halo3-nx.nro for the Switch")
    ap.add_argument("image", nargs="?", default="", help="the disc image (.iso)")
    ap.add_argument("--iso", default="", help="the same thing")
    ap.add_argument("--to", default="", metavar="TARGET", help="copy to the Switch: E:\\ (SD card) or 192.168.0.12:5000 (Wi-Fi)")
    ap.add_argument("--game-folder", action="store_true", help="extract the game's files to out\\halo3-nx\\game too")
    ap.add_argument("--cpu", type=int, choices=(0, 1224, 1785), default=0, help="the processor's speed in the game; 0 = normal")
    ap.add_argument("--jobs", type=int, default=0, help="files compiled at once, if the PC runs out of memory")
    ap.add_argument("--no-log", action="store_true", help="without the slowdown log")
    ap.add_argument("--lto", action="store_true", help="link everything at once: far longer, 16 GB of memory advised")
    ap.add_argument("--safe", action="store_true", help="without the optimization of the translated code, if the game crashes")
    ap.add_argument("--light", action="store_true", help="without motion blur or sharp slanted textures")
    ap.add_argument("--copy", action="store_true", help="only copy to --to what is already built")
    return ap.parse_args()


def work(a):
    iso = a.iso or a.image
    if not iso and LAST.is_file():
        kept = LAST.read_text(encoding="utf-8").strip()
        iso = kept if os.path.isfile(kept) else ""
    iso = os.path.abspath(iso) if iso else ""

    def copy():
        step("copy")
        if run([sys.executable, "-I", TOOLS / "to_switch.py", "--ready", READY, *(["--iso", iso] if iso else []), "--to", a.to]):
            raise SystemExit(1)         # to_switch.py said why
    if a.copy:
        if not a.to or not (READY / "halo3-nx.nro").is_file():
            raise Stop(tr("nothing to copy, or no --to", "rien à copier, ou pas de --to"))
        if not iso and not (READY / "game" / "default.xex").is_file():
            raise Stop(tr("your Halo 3 image is no longer where it was: choose it again",
                          "l'image de Halo 3 n'est plus là où elle était : choisissez-la de nouveau"))
        return copy()

    if not iso or not os.path.isfile(iso):
        raise Stop(tr("say where your Halo 3 image is (.iso)", "dites où est votre image de Halo 3 (.iso)") if not iso else
                   tr("this file does not exist: ", "ce fichier n'existe pas : ") + iso)
    if re.search(r"[^\x21-\x7e]", str(WORK)):
        raise Stop(tr("H3_WORK must be a path without spaces or accents", "H3_WORK doit être un chemin sans espace ni accent"))
    mem, cores = memory_gb(), os.cpu_count() or 1
    title(tr("Checking the PC", "Vérification du PC"))
    say(tr("  %d cores, %d GB of memory, %d GB free", "  %d cœurs, %d Go de mémoire, %d Go libres") % (cores, mem, free_gb(WORK)))
    room = 4 if (SRC / "halo3" / "out").is_dir() else 15
    if free_gb(WORK) < room:
        raise Stop(tr("about %d GB must be free on the disk of %s", "il faut environ %d Go libres sur le disque de %s") % (room, WORK))
    stay_awake()

    step("image")
    title(tr("Your Halo 3 image", "Votre image de Halo 3"))
    code = disc.check(iso)
    if code == 1:
        raise Stop(tr("this is not the version of Halo 3 that halo3-nx can translate (the log says more). It needs the original disc, "
                      "title 4D5307E6, edition 699E0227.",
                      "ce n'est pas la version de Halo 3 que halo3-nx sait traduire (le journal en dit plus). Il lui faut le disque "
                      "d'origine, titre 4D5307E6, édition 699E0227."))
    if code:
        raise Stop(tr("this Halo 3 image cannot be read (the log says more): ", "cette image de Halo 3 ne peut pas être lue (le journal en dit plus) : ")
                   + os.path.basename(iso))
    READY.mkdir(parents=True, exist_ok=True)
    LAST.write_text(iso, encoding="utf-8")

    step("tools")
    title(tr("Tools", "Outils"))
    WORK.mkdir(parents=True, exist_ok=True)
    if WIN:
        install_portables()
    dkp = install_dkp()
    say(tr("  ready", "  prêts"))
    step("sources")
    title("Sources")
    mark = prepare_sources()
    say("  halo3-nx, %s %.8s + patches/rexglue-sdk-nx.patch" % (tr("engine", "moteur"), SDK_COMMIT))
    step("translation")
    title(tr("Translating the game's code", "Traduction du code du jeu"))
    translate(iso, mark, a.safe)
    say(tr("  translated", "  traduit"))
    step("build")
    jobs = a.jobs if a.jobs > 0 else max(1, min(cores, mem // 2))       # about 2 GB of memory a file, at worst
    if a.lto and mem < 16 and not a.jobs:
        jobs = min(jobs, 2)
    title(tr("Compiling for the Switch (%d files at once)", "Compilation pour la Switch (%d fichiers à la fois)") % jobs)
    prepare_folder(dkp, compile_game(dkp, jobs, a.lto), a.cpu, not a.no_log, a.light)
    if a.game_folder:
        step("game")
        title(tr("The game's files", "Fichiers du jeu"))
        extract_game(iso)
    if a.to:
        copy()
    say(tr("\n  It is ready: %s\n  halo3-nx.nro holds the code of your copy of the game: keep it to yourself.",
           "\n  C'est prêt : %s\n  halo3-nx.nro contient le code de votre copie du jeu : gardez-le pour vous.") % READY)


def main():
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8", errors="replace")
    try:
        work(options())
        return 0
    except (Stop, disc.Unreadable) as e:
        message = str(e)
    except OSError as e:
        message = "%s (%s)" % (e.strerror or "error", e.filename) if e.filename else str(e)
    except KeyboardInterrupt:
        message = tr("interrupted", "interrompu")
    say(tr("\nStopped: ", "\nArrêt : ") + message)
    if GUI:
        say("@@error " + message.replace("\n", " "))
    return 1


if __name__ == "__main__":
    sys.exit(main())
