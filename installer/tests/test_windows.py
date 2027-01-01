"""The Windows version, driven on Linux: the same Python programs, sources, patch and optimizer, and the translator's
output or, with H3_TEST_REXGLUE=path, the real Linux translator on the test program; devkitPro and the compilation are
feigned. Not tried here: what only a real Windows does.

    python3 installer/tests/test_windows.py
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import drive_page  # noqa: E402
import make_disc  # noqa: E402

T = Path(tempfile.mkdtemp())
R, I, W, D, B = T / "My folder é", T / "My games", T / "work", T / "devkitPro", T / "bin"
O, bad = R / "out/halo3-nx", 0


def ok(what, true):
    global bad
    print(("ok    " if true else "NOT   ") + what, flush=True)
    bad += not true


shutil.copytree(REPO, R, ignore=lambda d, n: {".git", "out", "sdk", "__pycache__"} & set(n) if Path(d) == REPO else {"__pycache__"} & set(n))
I.mkdir()
B.mkdir()
good = make_disc.prepare(R / "installer", I)
for p in ("devkitA64/bin/aarch64-none-elf-g++", "tools/bin/elf2nro", "libnx/switch.specs", "libnx/include/deko3d.h", "portlibs/switch/lib/libjpeg.a"):
    (D / p).parent.mkdir(parents=True, exist_ok=True)
    (D / p).write_text("#!/bin/sh\n")


def fake(name, text):
    (B / name).write_text(text)
    (B / name).chmod(0o755)


fake("ninja", "#!/bin/sh\n")
fake("cmake", """#!/bin/bash
echo "$@" >> "%s/cmake"
case " $* " in
*" --build "*) [ ! -e "%s/fail" ] || { echo "error: on purpose"; exit 1; }; echo "[5/10] five"; sleep 1; echo nro > "$2/halo3.nro"; echo elf > "$2/halo3" ;;
*) mkdir -p "$4" ;;
esac
""" % (T, T))
with zipfile.ZipFile(HERE / "generated.zip") as z:      # what the translator gives for the test program
    z.extractall(T / "generated")
real = os.environ.get("H3_TEST_REXGLUE", "")
fake("rexglue", """#!/bin/bash
case "$3" in essai*)
    [ ! -e "%s/wrong" ] || { mkdir -p generated; echo wrong > generated/a.cpp; exit 0; }
    %s ;;
esac
[ -f assets/game_root/waves/Q10.dll ] || exit 3
echo translated >> "%s/translations"; rm -rf generated; cp -r "%s/generated" generated
find generated -name "*.cpp" -o -name "*.h" | xargs sed -i 's/$/\\r/'
""" % (T, 'exec "%s" "$@"' % real if real else "exit 0", T, T))
if not real:        # without it, the test program's result is not checked
    (R / "installer/windows/check.sha256").write_text("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n")
    (B / "rexglue").write_text((B / "rexglue").read_text().replace("    exit 0 ;;", "    mkdir -p generated; exit 0 ;;"))
env = dict(os.environ, PATH="%s:%s" % (B, os.environ["PATH"]), DEVKITPRO=str(D), H3_WORK=str(W), H3_REXGLUE=str(B / "rexglue"),
           H3_AS_WINDOWS="1", H3_VOLUMES=str(T / "vol"), HOME=str(T), LANG="fr_FR.UTF-8")


def go(*args):
    r = subprocess.run([sys.executable, "-I", "-X", "utf8", str(R / "installer/build.py"), *map(str, args)], env=env, cwd="/", capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


try:
    c, d = go(I / "other.iso")
    ok("another edition is refused before anything", c == 1 and "that halo3-nx can translate" in d and not W.exists())
    c, d = go(I / "nothing.iso")
    ok("any other file too", c == 1 and "cannot be read" in d)
    (T / "wrong").touch()
    c, d = go(I / "Halo 3.iso")
    ok("a translator that is wrong is stopped", c == 1 and "expected result" in d and not (T / "translations").exists())
    (T / "wrong").unlink()
    if not (W / "sdk.ok").is_file():
        sys.exit(d[-3000:])
    G = W / "src"
    ok("the engine has its patch, the port's sources are this folder's", "changes the scale while playing" in (G / "sdk/src/x360/deko/dibujos.cpp").read_text(encoding="utf-8")
       and (G / "halo3/src/halo3_menu.cpp").read_bytes() == (REPO / "halo3/src/halo3_menu.cpp").read_bytes().replace(b"\r\n", b"\n"))
    changed = subprocess.run(["git", "-C", str(G / "sdk"), "ls-files", "-m"], capture_output=True, text=True).stdout.split()
    ok("no Windows line end in the sources", not any(b"\r\n" in (G / "sdk" / x).read_bytes() for x in changed if (G / "sdk" / x).is_file()))
    ok("the engine's libraries are there", all((G / "sdk/thirdparty" / p).is_file() for p in ("uam/uam_api.h", "spdlog/CMakeLists.txt", "SPIRV-Cross/spirv_glsl.cpp")))
    ok("libmspack's Unix links are real files", "lzxd_decompress" in (G / "sdk/thirdparty/libmspack/cabextract/mspack/lzxd.c").read_text())
    c, d = go(I / "Halo 3.iso", "--cpu", "1785")
    print(d[-1500:] if c else "", end="")
    ok("the image is enough: everything follows", c == 0 and (O / "halo3-nx.nro").is_file())
    h = (G / "halo3/generated/default/halo3_pch.h").read_bytes()
    ok("the code was optimized, in spite of the translator's Windows line ends", b"REX_HOST_D" in h and (G / "halo3/generated/default/halo3_registers.h").is_file())
    t = (O / "halo3.toml").read_text()
    ok("the settings chosen", "\ncpu_mhz = 1785\n" in t and "\nregistro_ralentizaciones = true\n" in t and "@" not in t)
    (T / "SD").mkdir()
    S = T / "SD/switch/halo3-nx"
    c, d = go("--to", T / "SD", "--no-log", "--light", "--lto")
    ok("again: not translated twice; copied to the card, game included", c == 0 and (T / "translations").read_text().count("translated") == 1
       and (S / "game/default.xex").read_bytes() == good and not (S / "game/.extracting").exists() and "HALO3_LTO=ON" in (T / "cmake").read_text()
       and "registro_ralentizaciones = false" in (S / "halo3.toml").read_text())
    c, d = go("--safe", "--game-folder")
    h = (G / "halo3/generated/default/halo3_pch.h").read_bytes()
    ok("--safe and --game-folder", c == 0 and b"REX_HOST_D" not in h and (O / "game/waves/L360.dll").is_file())
    # the translator that Windows gets
    with zipfile.ZipFile(R / "installer/windows/translator.zip") as z:
        names = z.namelist()
    import hashlib
    ok("the Windows translator is whole, with its licences", hashlib.sha256((R / "installer/windows/translator.zip").read_bytes()).hexdigest() ==
       (R / "installer/windows/translator.sha256").read_text().split()[0] and "rexglue.exe" in names and "COPYING-GPL-disassembler.txt" in names)
    r = subprocess.run([sys.executable, "-c", "import sys; sys.path.insert(0, sys.argv[1]); import build; print(build.install_translator()[0])",
                        str(R / "installer")], env={k: v for k, v in env.items() if k != "H3_REXGLUE"}, capture_output=True, text=True)
    ok("it is completed from the engine's sources", r.returncode == 0 and r.stdout.strip().endswith("rexglue.exe"))
    bat = (R / "Halo 3 for Windows.bat").read_bytes()
    ok("the launcher is plain ASCII with Windows line ends", bat.isascii() and bat.count(b"\n") == bat.count(b"\r\n") > 40)
    # the page
    shutil.rmtree(R / "out")
    (T / "vol/SD/Nintendo").mkdir(parents=True)
    os.environ["HOME"] = str(T)
    app = subprocess.Popen([sys.executable, "-I", "-X", "utf8", str(R / "installer/app.py"), "--no-open"], stdout=subprocess.PIPE, text=True, env=env)
    page = drive_page.Page(app)
    drive_page.everything(page, I / "Halo 3.iso", T / "vol/SD", R, T / "fail", 5)
    app.wait(5)
    ok("the page: language, choose, build, copy, report, split, fail, stop", True)
finally:
    shutil.rmtree(T, ignore_errors=True)
sys.exit(bool(bad))
