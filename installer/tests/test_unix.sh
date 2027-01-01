#!/usr/bin/env bash
# The Mac and Linux launchers, on Linux: the system's own commands are simulated, the engine's sources and patch are the
# real ones, the compilation is feigned. No file of the game. It downloads the engine (about 200 MB).
#
#   bash installer/tests/test_unix.sh Darwin|Linux
#
# CACHE_WORK=folder keeps the downloaded sources from one run to the next. MAC_BASH=... : another bash, like Apple's 3.2.
set -euo pipefail
SYSTEM="${1:-Linux}"
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
SH="${MAC_BASH:-$(command -v bash)}"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; bad=0
ok() { if eval "$2"; then echo "ok    $1"; else echo "NOT   $1"; bad=1; fi; }
B="$T/bin"; mkdir -p "$B" "$T/brew/opt" "$T/brew/bin" "$T/home" "$T/tmp"
for f in /bin/* /usr/bin/*; do case "${f##*/}" in bash|sh|uname|df|brew|open|ninja|cmake|sudo|clang*|lld*|ld.lld*|zenity|kdialog|osascript|apt-get|apt-cache|dnf|pacman|zypper|dkp-pacman|xdg-open) ;; *) ln -sfn "$f" "$B/${f##*/}" ;; esac; done
ln -sf "$SH" "$B/bash"; ln -sf "$SH" "$B/sh"; ln -sf "$(command -v python3)" "$B/python3"; ln -sf "$(command -v python3)" "$T/brew/bin/python3"; ln -sf "$(command -v git)" "$B/git"
fake() { rm -f "$B/$1"; { echo "#!$SH"; cat; } > "$B/$1"; chmod +x "$B/$1"; }
fake df <<<'echo head; echo "disk 1 1 99999999 1% /"'; fake sync <<<'exit 0'
if [ "$SYSTEM" = Darwin ]; then
    LAUNCHER="Halo 3 for Mac.command" WORK=.halo3-nx-mac PLACE=mac-arm64
    rm -f "$B/nproc" "$B/sha256sum"
    fake uname <<<'case "${1:-}" in -m) echo arm64 ;; *) echo Darwin ;; esac'
    fake sysctl <<<'case "$2" in hw.ncpu) echo 6 ;; hw.memsize) echo 8589934592 ;; esac'
    fake sw_vers <<<'echo 15.7'; fake xcode-select <<<'exit 0'; fake caffeinate <<<'exit 0'; fake defaults <<<'printf "(\n    \"fr-FR\"\n)\n"'
    fake open <<<"echo \"\$@\" >> '$T/opened'"; fake chflags <<<"echo \"\$@\" >> '$T/chflags'"
    fake osascript <<<"echo '$T/My games/Halo 3.iso'"
    fake brew <<X
case "\$1" in --prefix) echo "$T/brew" ;; install) shift; echo "\$@" >> "$T/installed"; for f in "\$@"; do mkdir -p "$T/brew/opt/\$f"; done ;; esac
X
else
    LAUNCHER="Halo 3 for Linux.sh" WORK=.halo3-nx PLACE=linux-amd64
    fake uname <<<'case "${1:-}" in -m) echo x86_64 ;; *) echo Linux ;; esac'
    # a distribution with an old Clang, whose installer brings a new one
    fake clang++ <<<'case "$1" in -dumpversion) echo 18.1.3 ;; *) echo "Ubuntu clang version 18.1.3" ;; esac'
    fake apt-cache <<<'[ "$2" = clang-20 ]'; fake sudo <<<'exec "$@"'
    fake apt-get <<X
shift 2; echo "\$@" >> "$T/installed"
printf '#!%s\ncase "\$1" in -dumpversion) echo 20.1.2 ;; *) echo "clang version 20.1.2" ;; esac\n' "$SH" > "$B/clang++-20"; chmod +x "$B/clang++-20"; cp "$B/clang++-20" "$B/clang-20"; cp "$B/clang++-20" "$B/ld.lld-20"
X
fi
# "cmake" builds the translator (a script that writes a little of what the real one does) and the .nro (a text)
cat > "$T/translator" <<X
#!$SH
mkdir -p generated/default; [ -f assets/game_root/waves/Q10.dll ] || exit 3
echo ok > generated/default/sources.cmake
printf 'DEFINE_REX_FUNC(sub_82000000) {\n\tREX_FUNC_PROLOGUE();\n\tctx.r3.s64 = 1;\n\treturn;\n}\n' > generated/default/halo3_recomp.0.cpp
for t in 8 16 32 64; do
  echo "#define REX_LOAD_U\$t(x) (*reinterpret_cast<volatile u\$t*>(base + static_cast<u32>(x) + REX_PHYS_HOST_OFFSET(x)))"
  echo "#define REX_STORE_U\$t(x, y) (*reinterpret_cast<volatile u\$t*>(base + static_cast<u32>(x) + REX_PHYS_HOST_OFFSET(x)) = (y))"
  echo "#define REX_STACK_LOAD_U\$t(x) (*reinterpret_cast<volatile u\$t*>(REX_STACK_ADDR(x)))"
  echo "#define REX_STACK_STORE_U\$t(x, y) (*reinterpret_cast<volatile u\$t*>(REX_STACK_ADDR(x)) = (y))"
done > generated/default/halo3_pch.h
echo translated >> "$T/translations"
X
fake cmake <<X
[ "\$1" != --version ] || { echo "cmake version 3.28.3"; exit 0; }
echo "\$@" >> "$T/cmake"
case " \$* " in
*" --target rexglue "*) d="\${2%/out/translator}"; mkdir -p "\$d/out/$PLACE"; cp "$T/translator" "\$d/out/$PLACE/rexglue"; chmod +x "\$d/out/$PLACE/rexglue"; echo "[1/2] one"; echo "[2/2] two" ;;
*" --build "*) [ ! -e "$T/fail" ] || { echo "error: on purpose"; exit 1; }; mkdir -p "\$2"; echo "[5/10] five"; sleep 1; echo nro > "\$2/halo3.nro"; echo elf > "\$2/halo3" ;;
esac
X
fake ninja <<<'exit 0'
D="$T/devkitpro"; mkdir -p "$D"/devkitA64/bin "$D"/libnx/include "$D"/tools/bin "$D"/portlibs/switch/lib
printf '#!%s\nexit 0\n' "$SH" | tee "$D/devkitA64/bin/aarch64-none-elf-g++" > "$D/tools/bin/elf2nro"; chmod +x "$D"/devkitA64/bin/* "$D"/tools/bin/*
touch "$D/libnx/switch.specs" "$D/libnx/include/deko3d.h" "$D/portlibs/switch/lib/libjpeg.a"

R="$T/My folder"; mkdir -p "$R" "$T/My games"; (cd "$REPO" && tar c --exclude=./.git --exclude=./out --exclude=./sdk . | tar x -C "$R")
python3 "$HERE/make_disc.py" "$R/installer" "$T/My games"
CACHE="${CACHE_WORK:-}"; if [ -n "$CACHE" ] && [ -d "$CACHE" ]; then cp -a "$CACHE" "$T/home/$WORK"; rm -rf "$T/home/$WORK/translation.ok" "$T/home/$WORK/halo3-nx/sdk/out"; fi
W="$T/home/$WORK"; O="$R/out/halo3-nx"; I="$T/My games"
clean() { env -i PATH="$B" HOME="$T/home" TMPDIR="$T/tmp" DEVKITPRO="$D" LANG="${SPEAK:-en_US.UTF-8}" ${HTTPS_PROXY:+"HTTPS_PROXY=$HTTPS_PROXY"} ${SSL_CERT_FILE:+"SSL_CERT_FILE=$SSL_CERT_FILE"} ${GIT_SSL_CAINFO:+"GIT_SSL_CAINFO=$GIT_SSL_CAINFO"} "$@"; }
go() { (cd / && clean "$SH" "$R/$LAUNCHER" --terminal "$@" < /dev/null); }
must() { go "$@" > "$T/log" 2>&1 || { tail -40 "$T/log"; exit 1; }; }

go --check > "$T/log" 2>&1; ok "--check says what is missing and installs nothing" 'grep -q "to install" "$T/log" && [ ! -e "$T/installed" ]'
if [ "$SYSTEM" = Darwin ]; then
    ok "in English, on a French Mac too" 'grep -q "Checking the Mac" "$T/log"'
else
    SPEAK=fr_FR.UTF-8 go --check > "$T/log" 2>&1; ok "in English, on a French computer too" 'grep -q "Checking the computer" "$T/log"'
    ! go --iso "$I/Halo 3.iso" > "$T/log" 2>&1; ok "without someone to answer, nothing is installed: the command is given" 'grep -q "sudo apt-get install -y clang-20 lld-20" "$T/log" && [ ! -e "$T/installed" ]'
    clean apt-get install -y clang-20 lld-20
fi
! go "$I/other.iso" > "$T/log" 2>&1; ok "another edition is refused" 'grep -q "that halo3-nx can translate" "$T/log" && [ ! -e "$O/halo3-nx.nro" ]'
! go --iso "$I/nothing.iso" > "$T/log" 2>&1; ok "any other file too" 'grep -q "cannot be read" "$T/log"'
must "$I/Halo 3.iso" --cpu 1785
ok "the dragged .iso is enough: everything follows" '[ -f "$O/halo3-nx.nro" ] && [ "$(wc -l < "$T/translations")" = 1 ]'
ok "the engine has its patch" 'grep -q "changes the scale while playing" "$W/halo3-nx/sdk/src/x360/deko/dibujos.cpp"'
ok "the port's sources are this folder's" 'cmp -s "$R/halo3/src/halo3_menu.cpp" "$W/halo3-nx/halo3/src/halo3_menu.cpp" && [ -f "$W/halo3-nx/shaders/XenosRecomp/shader_common.glsl" ]'
ok "the engine's libraries are there" '[ -f "$W/halo3-nx/sdk/thirdparty/SPIRV-Cross/spirv_glsl.cpp" ] && [ -f "$W/halo3-nx/sdk/thirdparty/uam/uam_api.h" ] && [ -f "$W/halo3-nx/sdk/thirdparty/spdlog/CMakeLists.txt" ]'
ok "the translated code was optimized" 'grep -q REX_HOST_D "$W/halo3-nx/halo3/generated/default/halo3_pch.h" && [ -f "$W/halo3-nx/halo3/generated/default/halo3_registers.h" ]'
ok "the settings chosen" 'grep -qx "cpu_mhz = 1785" "$O/halo3.toml" && grep -qx "registro_ralentizaciones = true" "$O/halo3.toml" && ! grep -q "@" "$O/halo3.toml"'
ok "what names the logs' addresses stays on the computer" '[ -f "$R/out/for-analysis/halo3.elf" ]'
ok "a normal build by default" 'grep -q "HALO3_LTO=OFF" "$T/cmake"'
[ -z "$CACHE" ] || [ -d "$CACHE" ] || cp -a "$W" "$CACHE"

mkdir -p "$T/SD/switch/another"; echo keep > "$T/SD/switch/another/x.nro"
must --to "$T/SD" --lto; S="$T/SD/switch/halo3-nx"
ok "again: not translated twice, not installed twice, the image is remembered" '[ "$(wc -l < "$T/translations")" = 1 ] && [ "$(wc -l < "$T/installed")" = 1 ] && grep -q "HALO3_LTO=ON" "$T/cmake"'
ok "on the card: the program, and the game taken from the image" '[ -f "$S/halo3-nx.nro" ] && [ "$(find "$S/game" -type f | wc -l)" = 5 ] && [ ! -e "$S/game/.extracting" ] && cmp -s "$S/game/default.xex" "$W/halo3-nx/halo3/assets/game_root/default.xex"'
ok "nothing else is touched" '[ -f "$T/SD/switch/another/x.nro" ] && ! grep -qxs -- "-R arch $T/SD/switch" "$T/chflags"'
echo save > "$S/save"; echo x > "$S/game/WavesLibDLL.dll"; echo m > "$S/game/.extracting"
must --to "$T/SD" --no-log
ok "a damaged file is copied again, and the mark of an incomplete copy goes" '[ "$(wc -c < "$S/game/WavesLibDLL.dll")" = 300 ] && [ ! -e "$S/game/.extracting" ] && [ -f "$S/save" ]'
ok "without the slowdown log" 'grep -qx "registro_ralentizaciones = false" "$S/halo3.toml"'
must --game-folder; ok "--game-folder: the whole game beside it" '[ -f "$O/game/waves/L360.dll" ] && [ ! -e "$O/game/.extracting" ]'
touch "$T/fail"; ! go > "$T/log" 2>&1; ok "a failed compilation is said" 'grep -q "error: on purpose" "$T/log" && grep -q "carries on from there" "$T/log"'; rm "$T/fail"
echo "// new" >> "$R/halo3/src/halo3_menu.cpp"; echo "# new" > "$R/tools/new.txt"; must; before="$(stat -c %Y "$W/halo3-nx/halo3/src/halo3_app.h")"; rm "$R/tools/new.txt"; must
ok "a changed source is copied, the others are not, a deleted one goes, and nothing is translated again" 'grep -q "// new" "$W/halo3-nx/halo3/src/halo3_menu.cpp" && [ ! -e "$W/halo3-nx/tools/new.txt" ] && [ "$(wc -l < "$T/translations")" = 1 ] && [ "$(stat -c %Y "$W/halo3-nx/halo3/src/halo3_app.h")" = "$before" ]'
echo "REX_HOOK_RAW(sub_82FFFFF0) {}" >> "$R/halo3/src/halo3_menu.cpp"; must; ok "one more of the game's functions replaced: translated again" '[ "$(wc -l < "$T/translations")" = 2 ]'
printf '\n' >> "$R/patches/rexglue-sdk-nx.patch"; must; ok "a changed patch is applied again, and the code translated with it" '[ "$(wc -l < "$T/translations")" = 3 ]'
must --safe --light; ok "--safe: code not optimized; --light: fewer effects" 'grep -q REX_GUEST_VOLATILE "$W/halo3-nx/halo3/generated/default/halo3_pch.h" && ! grep -q REX_HOST_D "$W/halo3-nx/halo3/generated/default/halo3_pch.h" && grep -qx "anisotropico_del_juego = false" "$O/halo3.toml"'

rm -rf "$R/out"; mkdir -p "$T/vol/SD/Nintendo"
clean python3 "$HERE/drive_page.py" "$R/$LAUNCHER" "$R" "$T" "$SH" 6 > "$T/log" 2>&1 || { cat "$T/log"; exit 1; }
ok "the page: language, choose, build, copy, report, split, fail, stop" true
exit $bad
