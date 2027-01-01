#!/bin/bash
# From your disc image of Halo 3 (Xbox 360) to halo3-nx.nro, on a Mac or on Linux.
# The page (installer/app.py) runs this program; it can also be used alone:
#
#   bash "Halo 3 for Mac.command" --terminal [options]
#   bash "Halo 3 for Linux.sh" --terminal [options]
#
#   --iso FILE       the disc image (.iso); on a Mac, without it, a window asks
#   --to TARGET      copy to the Switch too, game included: the SD card's folder
#                    or 192.168.0.12:5000 (Wi-Fi, an FTP screen)
#   --game-folder    extract the game's files to out/halo3-nx/game too
#   --cpu 1785       a faster processor while playing (heat, battery); 1224 too,
#                    0 = the console's own speed (default)
#   --no-log         without the slowdown log
#   --lto            link the whole game's code at once: far longer, 16 GB of memory advised
#   --safe           without the optimization of the translated code, if the game crashes: clearly slower
#   --light          fewer effects: blurrier slanted textures, no motion blur
#   --jobs N         files compiled at once, if the computer runs out of memory
#   --check          say what is installed and what is missing, and do nothing
#   --setup          only install what is missing (Linux)
#   --copy           only copy to --to what is already built
#   --extract        only extract the game's files
#
# Run it again after a stop or an update: what is done is not done twice.
# Sources and compilation go to a work folder of their own: ~/.halo3-nx-mac or
# ~/.halo3-nx (delete it to start afresh, or set H3_WORK=...).
set -uo pipefail
TOOLS="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" || exit 1
ROOT="$(cd "$TOOLS/.." && pwd)"
ME="$TOOLS/build.sh"
. "$TOOLS/lang.sh"
OS="$(uname -s)"

# The exact version of the engine that patches/ applies to
SDK_URL="${H3_SDK_URL:-https://github.com/nx-mod/rexglue-sdk-nx.git}"
SDK_COMMIT=37c7ce9dd75d389427a2700925db990cccf2b327

DKP="${DEVKITPRO:-/opt/devkitpro}"
DKP_PKG="https://github.com/devkitPro/pacman/releases/latest/download/devkitpro-pacman-installer.pkg"
DKP_APT="https://apt.devkitpro.org/install-devkitpro-pacman"
DKP_PAGE="https://devkitpro.org/wiki/devkitPro_pacman"
FORMULAS="cmake ninja python"
READY="$ROOT/out/halo3-nx"
LAST="$ROOT/out/last-disc.txt"

ISO="" TO="" CHECK=0 SETUP=0 COPY=0 EXTRACT=0 FOLDER=0 CPU=0 LOG=1 LTO=0 SAFE=0 LIGHT=0 JOBS=""
GUI="${H3_GUI:-}"        # the page: @@ lines as well, and windows for the questions
title()   { printf '\n\033[1;36m== %s\033[0m\n' "$*"; }
good()    { printf '  \033[32m✓\033[0m %s\n' "$*"; }
missing() { printf '  \033[33m•\033[0m %s\n' "$*"; }
step()    { [ -z "$GUI" ] || echo "@@step $1"; }
detail()  { [ -z "$GUI" ] || echo "@@detail $*"; }
stop()    {
    printf '\n\033[31m%s%s\033[0m\n' "$(tr_ 'Stopped: ' 'Arrêt : ')" "$*" >&2
    [ -z "$GUI" ] || printf '@@error %s\n' "$(printf '%s' "$*" | tr '\n' ' ')"
    exit 1
}
root()    { if [ -n "${SUDO_ASKPASS:-}" ]; then sudo -A "$@"; else sudo "$@"; fi; }
yes_()    {   # a question, yes by default
    local r
    if [ -n "$GUI" ] && [ "$OS" = Darwin ]; then
        osascript -e 'on run argv' -e 'display dialog (item 1 of argv) with title "Halo 3 for Switch" buttons {item 3 of argv, item 2 of argv} default button 2 cancel button 1' \
            -e 'end run' "$1" "$(tr_ Yes Oui)" "$(tr_ No Non)" >/dev/null 2>&1
        return
    fi
    [ -t 0 ] && [ -z "$GUI" ] || return 1
    printf '%s %s ' "$1" "$(tr_ '[Y/n]' '[O/n]')"
    read -r r || return 1
    case "$r" in [nN]*) return 1 ;; *) return 0 ;; esac
}
needs()   { [ "$1" -ge 2 ] || stop "$2: $(tr_ "a value is missing" "il manque une valeur")"; }

while [ $# -gt 0 ]; do
    case "$1" in
    --iso)          needs $# "$1"; ISO="$2"; shift 2 ;;
    --to)           needs $# "$1"; TO="$2"; shift 2 ;;
    --cpu)          needs $# "$1"; CPU="$2"; shift 2 ;;
    --jobs)         needs $# "$1"; JOBS="$2"; shift 2 ;;
    --game-folder)  FOLDER=1; shift ;;
    --no-log)       LOG=0; shift ;;
    --lto)          LTO=1; shift ;;
    --safe)         SAFE=1; shift ;;
    --light)        LIGHT=1; shift ;;
    --check)        CHECK=1; shift ;;
    --setup)        SETUP=1; shift ;;
    --copy)         COPY=1; shift ;;
    --extract)      EXTRACT=1; shift ;;
    -h|--help)      sed -n '2,29p' "$ME" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*)             stop "$(tr_ "unknown option: $1 (see --help)" "option inconnue : $1 (voir --help)")" ;;
    *)              ISO="$1"; shift ;;      # a file dragged onto the window
    esac
done
case "$OS" in Darwin|Linux) ;; *) stop "$(tr_ "this program is for macOS and Linux" "ce programme est pour macOS et Linux")" ;; esac
case "$CPU" in 0|1224|1785) ;; *) stop "--cpu: 0, 1224, 1785" ;; esac
case "$JOBS" in *[!0-9]*|0) stop "--jobs: 1, 2, 3..." ;; esac

if [ "$OS" = Darwin ]; then     # Homebrew (Apple silicon, then Intel) before the system's old tools
    for d in /usr/local/bin /opt/homebrew/bin; do
        case ":$PATH:" in *":$d:"*) ;; *) if [ -d "$d" ]; then PATH="$d:$PATH"; fi ;; esac
    done
    export PATH
fi

# devkitPro's compiler takes no space in its paths, and compiling is faster on
# the computer's own disk than in a shared folder.
if [ "$OS" = Darwin ]; then WORK="${H3_WORK:-$HOME/.halo3-nx-mac}"; else WORK="${H3_WORK:-$HOME/.halo3-nx}"; fi
case "$WORK" in *[[:space:]]*) if [ "$OS" = Darwin ]; then WORK=/Users/Shared/halo3-nx-mac; else WORK="/var/tmp/halo3-nx-$(id -u)"; fi ;; esac

clean_card() {          # $1: the card. Only the game's folder is touched.
    if [ "$OS" = Darwin ]; then
        # macOS puts an "archive" flag on folders, with which the Switch takes
        # them for split files, and leaves ._name files.
        chflags -R arch "$1/switch/halo3-nx" 2>/dev/null
        find "$1/switch/halo3-nx" \( -name '._*' -o -name .DS_Store \) -delete 2>/dev/null
        chflags arch "$1/switch" 2>/dev/null
    fi
    sync
}
show_lines() {          # to_switch.py's lines, for a terminal
    while IFS= read -r l; do
        if [ -n "$GUI" ]; then echo "$l"; continue; fi
        case "$l" in
        "@@detail "*) printf '\r  %s        ' "${l#@@detail }" ;;
        "@@error "*)  printf '\n  %s\n' "${l#@@error }" ;;
        "@@"*) ;;
        *) printf '\n  %s\n' "$l" ;;
        esac
    done
}
copy_to() {
    local with=()
    if [ -n "$ISO" ] && [ -f "$ISO" ]; then with=(--iso "$ISO"); fi
    python3 -I "$TOOLS/to_switch.py" --ready "$READY" ${with[@]+"${with[@]}"} --to "$1" | show_lines
    [ "${PIPESTATUS[0]}" = 0 ] || return 1
    if [ -d "$1" ]; then clean_card "$1"; fi
}
if [ -z "$ISO" ] && [ -f "$LAST" ]; then
    ISO="$(cat "$LAST")"
    [ -f "$ISO" ] || ISO=""
fi

if [ $COPY = 1 ]; then
    [ -f "$READY/halo3-nx.nro" ] && [ -n "$TO" ] || stop "$(tr_ "nothing to copy, or no --to" "rien à copier, ou pas de --to")"
    [ -f "$READY/game/default.xex" ] || [ -n "$ISO" ] || stop "$(tr_ "your Halo 3 image is no longer where it was: choose it again" "l'image de Halo 3 n'est plus là où elle était : choisissez-la de nouveau")"
    step copy
    copy_to "$TO" || exit 1
    exit 0
fi

free_gb() { df -Pk "$1" 2>/dev/null | awk 'NR == 2 { print int($4 / 1048576) }'; }
extract_game() {
    local need
    need=$(($(wc -c < "$ISO") / 1073741824 + 1))
    if [ ! -f "$READY/game/default.xex" ] && [ "$(free_gb "$ROOT")" -lt "$need" ]; then
        stop "$(tr_ "about $need GB must be free in this folder for the game's files" "il faut environ $need Go libres dans ce dossier pour les fichiers du jeu")"
    fi
    mkdir -p "$READY"
    python3 -I "$TOOLS/to_switch.py" --iso "$ISO" --folder "$READY" | show_lines
    [ "${PIPESTATUS[0]}" = 0 ]
}
if [ $EXTRACT = 1 ]; then
    [ -n "$ISO" ] && [ -f "$ISO" ] || stop "--iso \"Halo 3.iso\""
    step game
    extract_game || stop "$(tr_ "the game's files could not be extracted (see the log)" "les fichiers du jeu n'ont pas pu être extraits (voir le journal)")"
    exit 0
fi

# ---- what is needed -------------------------------------------------------
has_formula() { [ -d "$(brew --prefix 2>/dev/null)/opt/$1" ]; }
missing_formulas() { local f; for f in $FORMULAS; do has_formula "$f" || printf '%s ' "$f"; done; }
has_dkp() {
    [ -x "$DKP/devkitA64/bin/aarch64-none-elf-g++" ] && [ -f "$DKP/libnx/switch.specs" ] && [ -x "$DKP/tools/bin/elf2nro" ] &&
        [ -f "$DKP/libnx/include/deko3d.h" ] && [ -f "$DKP/portlibs/switch/lib/libjpeg.a" ]
}
dkp_runs() { "$DKP/devkitA64/bin/aarch64-none-elf-g++" --version >/dev/null 2>&1; }
at_least() { [ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -1)" = "$2" ]; }     # version, minimum
find_clang() {          # the engine's translator asks for Clang 19 or newer
    local c v
    for c in ${CXX:-} clang++ clang++-22 clang++-21 clang++-20 clang++-19; do
        command -v "$c" >/dev/null || continue
        v="$("$c" -dumpversion 2>/dev/null)"
        case "$("$c" --version 2>/dev/null)" in *clang*) ;; *) continue ;; esac
        if [ "${v%%.*}" -ge 19 ] 2>/dev/null; then CLANGXX="$(command -v "$c")"; return 0; fi
    done
    return 1
}
find_lld() { local l; for l in ld.lld-23 ld.lld-22 ld.lld-21 ld.lld-20 ld.lld; do command -v "$l" >/dev/null && return 0; done; return 1; }
# The names of the packages, for the distribution's own installer
if [ "$OS" = Linux ]; then
    if command -v apt-get >/dev/null; then PKG=apt; elif command -v dnf >/dev/null; then PKG=dnf
    elif command -v pacman >/dev/null; then PKG=pacman; elif command -v zypper >/dev/null; then PKG=zypper; else PKG=""; fi
fi
missing_packages() {
    local ninja=ninja-build clang=clang v
    case "$PKG" in pacman|zypper) ninja=ninja ;; esac
    command -v git >/dev/null || printf 'git '
    command -v curl >/dev/null || printf 'curl '
    command -v ninja >/dev/null || printf '%s ' $ninja
    v="$(cmake --version 2>/dev/null | sed -n '1s/[^0-9]*\([0-9.]*\).*/\1/p')"
    [ -n "$v" ] && at_least "$v" 3.25 || printf 'cmake '
    if ! find_clang; then
        if [ "$PKG" = apt ]; then
            for v in 20 19 21 22; do
                if apt-cache show "clang-$v" >/dev/null 2>&1; then clang="clang-$v"; break; fi
            done
        fi
        printf '%s ' "$clang"
    fi
    # The engine links its translator with lld on an x86-64 Linux.
    if [ "$(uname -m)" = x86_64 ] && ! find_lld; then
        v="${clang#clang}"
        if [ -z "$v" ] && [ "$PKG" = apt ]; then v="$("${CLANGXX:-clang++}" -dumpversion 2>/dev/null)"; v="-${v%%.*}"; fi
        printf 'lld%s ' "$v"
    fi
}

if [ "$OS" = Darwin ]; then
    title "$(tr_ "Checking the Mac" "Vérification du Mac")"
    MEM=$(($(sysctl -n hw.memsize) / 1073741824)) CORES="$(sysctl -n hw.ncpu)" SYSTEM="macOS $(sw_vers -productVersion)"
else
    title "$(tr_ "Checking the computer" "Vérification de l'ordinateur")"
    MEM=$(($(awk '/^MemTotal/ { print $2 }' /proc/meminfo) / 1000000)) CORES="$(nproc)"
    SYSTEM="$(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-Linux}")"
fi
good "$SYSTEM ($(uname -m)), $CORES $(tr_ cores cœurs), $MEM $(tr_ "GB of memory" "Go de mémoire")"
clt=1 brew=1 absent=""
if [ "$OS" = Darwin ]; then
    xcode-select -p >/dev/null 2>&1 || clt=0
    command -v brew >/dev/null || brew=0
    if [ $clt = 1 ]; then good "$(tr_ "Apple's developer tools" "outils de développement d'Apple")"; else missing "$(tr_ "Apple's developer tools: to install" "outils de développement d'Apple : à installer")"; fi
    if [ $brew = 1 ]; then good "Homebrew"; else missing "Homebrew: $(tr_ "to install" "à installer")"; fi
    if [ $brew = 1 ]; then absent="$(missing_formulas)"; else absent="$FORMULAS"; fi
else
    absent="$(missing_packages)"
fi
if [ -z "$absent" ]; then good "$(tr_ "build programs" "programmes de compilation")"; else missing "$(tr_ "to install:" "à installer :") $absent"; fi
if has_dkp; then good "$(tr_ "devkitPro (the Switch's compiler)" "devkitPro (compilateur Switch)")"; else missing "$(tr_ "devkitPro (the Switch's compiler): to install or complete" "devkitPro (compilateur Switch) : à installer ou à compléter")"; fi
room=15
[ -d "$WORK/halo3-nx/halo3/out" ] && room=4
above="$WORK"; while [ ! -d "$above" ]; do above="$(dirname "$above")"; done
free="$(free_gb "$above")"
if [ "${free:-0}" -ge $room ]; then good "$free $(tr_ "GB free on the disk" "Go libres sur le disque")"; else missing "$free $(tr_ "GB free: about $room are needed" "Go libres : il en faut environ $room")"; fi
[ $CHECK = 0 ] || exit 0

# ---- Linux: the distribution's packages, then devkitPro ----------------------
setup_linux() {
    local tmp cmd
    if [ -n "$absent" ]; then
        case "$PKG" in
        apt) cmd="apt-get install -y $absent" ;;
        dnf) cmd="dnf install -y $absent" ;;
        pacman) cmd="pacman -S --needed --noconfirm $absent" ;;
        zypper) cmd="zypper --non-interactive install $absent" ;;
        *) stop "$(tr_ "install these programs, then start again:" "installez ces programmes, puis relancez :") $absent" ;;
        esac
        title "$(tr_ "Programs of your distribution" "Programmes de votre distribution")"
        echo "  sudo $cmd"
        yes_ "  $(tr_ "Install them now?" "Les installer maintenant ?")" || stop "$(tr_ "in a terminal, run this, then start again:" "dans un terminal, lancez ceci puis recommencez :") sudo $cmd"
        # shellcheck disable=SC2086
        root $cmd || stop "$(tr_ "your distribution could not install everything (see above)" "votre distribution n'a pas pu tout installer (voir au-dessus)")"
        find_clang || stop "$(tr_ "Clang 19 or newer is needed, and your distribution has an older one. Ubuntu 24.04, Debian 13 and Fedora 41 or newer have it." "il faut Clang 19 ou plus récent, et votre distribution en a un plus ancien. Ubuntu 24.04, Debian 13, Fedora 41 et les suivantes l'ont.")"
        v="$(cmake --version 2>/dev/null | sed -n '1s/[^0-9]*\([0-9.]*\).*/\1/p')"
        at_least "${v:-0}" 3.25 || stop "$(tr_ "CMake 3.25 or newer is needed, and your distribution has $v" "il faut CMake 3.25 ou plus récent, et votre distribution a la version $v")"
    fi
    has_dkp && return
    title "$(tr_ "devkitPro, the Switch's compiler" "devkitPro, le compilateur pour la Switch")"
    if ! command -v dkp-pacman >/dev/null && [ "$PKG" = apt ]; then
        echo "  $(tr_ "Its own installation program adds devkitPro's package source to your system:" "Son programme d'installation ajoute la source de paquets de devkitPro à votre système :") $DKP_APT"
        yes_ "  $(tr_ "Download it and run it now, with sudo?" "Le télécharger et le lancer maintenant, avec sudo ?")" || stop "$(tr_ "install devkitPro, then start again:" "installez devkitPro, puis relancez :") $DKP_PAGE"
        tmp="$(mktemp -d)"
        curl -fsSL -o "$tmp/install-devkitpro-pacman" "$DKP_APT" || stop "$(tr_ "devkitPro could not be downloaded: check the connection" "devkitPro n'a pas pu être téléchargé : vérifiez la connexion à Internet")"
        root bash "$tmp/install-devkitpro-pacman" || stop "$(tr_ "devkitPro was not installed (see above)" "l'installation de devkitPro n'a pas abouti (voir au-dessus)")"
        rm -rf "$tmp"
    fi
    if command -v dkp-pacman >/dev/null; then cmd=dkp-pacman
    elif [ "$PKG" = pacman ] && pacman -Sl dkp-libs >/dev/null 2>&1; then cmd=pacman
    else
        stop "$(tr_ "devkitPro has to be added by hand on this distribution. Follow $DKP_PAGE, install the packages switch-dev and switch-libjpeg-turbo, then start again." \
                    "devkitPro s'ajoute à la main sur cette distribution. Suivez $DKP_PAGE, installez les paquets switch-dev et switch-libjpeg-turbo, puis relancez.")"
    fi
    echo "  sudo $cmd -Sy --needed switch-dev switch-libjpeg-turbo"
    root $cmd -Sy --needed --noconfirm switch-dev switch-libjpeg-turbo ||
        stop "$(tr_ "devkitPro could not install the Switch's tools (see above; starting again is often enough)" "devkitPro n'a pas pu installer les outils Switch (voir au-dessus ; relancer suffit souvent)")"
    has_dkp || stop "$(tr_ "devkitPro's Switch tools are incomplete in" "les outils Switch de devkitPro sont incomplets dans") $DKP"
}
if [ $SETUP = 1 ]; then
    [ "$OS" = Darwin ] || setup_linux
    exit 0
fi
[ "${free:-0}" -ge $room ] || stop "$(tr_ "about $room GB must be free on this disk; there are ${free:-0}" "il faut environ $room Go libres sur ce disque ; il y en a ${free:-0}")"

# ---- the image: checked first, the rest happens without you ----------------
if [ -z "$ISO" ] && [ "$OS" = Darwin ]; then
    title "$(tr_ "Your Halo 3 image" "Votre image de Halo 3")"
    echo "  $(tr_ "Choose it in the window that opens (.iso, Xbox 360)." "Choisissez-la dans la fenêtre qui s'ouvre (.iso, Xbox 360).")"
    ISO="$(osascript -e 'on run argv' -e 'activate' -e 'POSIX path of (choose file with prompt (item 1 of argv))' -e 'end run' \
        "$(tr_ "Your disc image of Halo 3 (Xbox 360)" "Votre image disque de Halo 3 (Xbox 360)")" 2>/dev/null)" || stop "$(tr_ "no image chosen" "aucune image choisie")"
fi
[ -n "$ISO" ] || stop "$(tr_ "say where your image is:" "dites où est votre image :") --iso \"Halo 3.iso\""
[ -f "$ISO" ] || stop "$(tr_ "this file does not exist:" "ce fichier n'existe pas :") $ISO"
mkdir -p "$ROOT/out" "$READY"
if [ $clt = 1 ]; then
    step image
    title "$(tr_ "Your Halo 3 image" "Votre image de Halo 3")"
    python3 -I "$TOOLS/disc.py" "$ISO"
    case $? in
    0) ;;
    1) stop "$(tr_ "this is not the version of Halo 3 that halo3-nx can translate (the log says more). It needs the original disc, title 4D5307E6, edition 699E0227." "ce n'est pas la version de Halo 3 que halo3-nx sait traduire (le journal en dit plus). Il lui faut le disque d'origine, titre 4D5307E6, édition 699E0227.")" ;;
    *) stop "$(tr_ "this Halo 3 image cannot be read (the log says more):" "cette image de Halo 3 ne peut pas être lue (le journal en dit plus) :") $(basename "$ISO")" ;;
    esac
fi
printf '%s\n' "$ISO" > "$LAST"

# ---- install what is missing ------------------------------------------------
step tools
if [ "$OS" = Linux ]; then
    if [ -n "$absent" ] || ! has_dkp; then
        [ -z "$GUI" ] || stop "$(tr_ "something is missing. Close this page and start \"Halo 3 for Linux.sh\" in a terminal: it installs it there." "il manque quelque chose. Fermez cette page et lancez « Halo 3 for Linux.sh » dans un terminal : il l'installe là.")"
        setup_linux
    fi
    find_clang || stop "Clang 19+"
    PY="$(command -v python3)" CLANG="$(dirname "$CLANGXX")/$(basename "$CLANGXX" | sed 's/clang++/clang/')"
else
    caffeinate -i -w $$ &      # the Mac does not go to sleep during the work
    if [ $clt = 0 ]; then
        title "$(tr_ "Apple's developer tools" "Outils de développement d'Apple")"
        echo "  $(tr_ "macOS is about to offer them in a window: click Install." "Une fenêtre de macOS va les proposer : cliquez sur Installer.")"
        xcode-select --install 2>/dev/null
        until xcode-select -p >/dev/null 2>&1; do printf '.'; sleep 10; done
        echo
        python3 -I "$TOOLS/disc.py" "$ISO" || stop "$(tr_ "this Halo 3 image will not do (see above)" "cette image de Halo 3 ne convient pas (voir au-dessus)")"
    fi
    if [ $brew = 0 ]; then
        title "Homebrew"
        echo "  $(tr_ "Homebrew (https://brew.sh) installs the free programs that the build needs." "Homebrew (https://brew.sh) installe les programmes libres dont la compilation a besoin.")"
        yes_ "  $(tr_ "Install it now, with its official program?" "L'installer maintenant, avec son programme officiel ?")" ||
            stop "$(tr_ "install Homebrew from https://brew.sh, then start again" "installez Homebrew depuis https://brew.sh puis relancez")"
        program="$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)" ||
            stop "$(tr_ "Homebrew could not be downloaded: check the connection" "Homebrew n'a pas pu être téléchargé : vérifiez la connexion à Internet")"
        detail "Homebrew ($(tr_ "macOS asks for your password" "macOS demande votre mot de passe"))"
        if [ -n "$GUI" ]; then export NONINTERACTIVE=1; fi
        /bin/bash -c "$program" || stop "$(tr_ "Homebrew was not installed" "l'installation de Homebrew n'a pas abouti")"
        for d in /usr/local/bin /opt/homebrew/bin; do [ -x "$d/brew" ] && PATH="$d:$PATH"; done
        command -v brew >/dev/null || stop "$(tr_ "Homebrew is installed but cannot be found: start again" "Homebrew est installé mais introuvable : relancez")"
    fi
    absent="$(missing_formulas)"
    if [ -n "$absent" ]; then
        title "Homebrew: $absent"
        detail "Homebrew: $absent"
        # shellcheck disable=SC2086
        brew install $absent || stop "$(tr_ "Homebrew could not install everything (see the log)" "Homebrew n'a pas pu tout installer (voir le journal)")"
    fi
    PY="$(brew --prefix)/bin/python3"       # halo3-nx's scripts ask for more than Apple's Python
    [ -x "$PY" ] || PY="$(command -v python3)"
    CLANG=/usr/bin/clang CLANGXX=/usr/bin/clang++

    rosetta() {
        if [ -z "$GUI" ]; then softwareupdate --install-rosetta; return; fi
        yes_ "$(tr_ "The compiler needs Rosetta, Apple's Intel translation. Install it, and accept its licence (apple.com/legal/sla)?" "Le compilateur a besoin de Rosetta, la traduction Intel d'Apple. L'installer, et accepter sa licence (apple.com/legal/sla) ?")" &&
            softwareupdate --install-rosetta --agree-to-license
    }
    if ! has_dkp; then
        title "$(tr_ "devkitPro, the Switch's compiler" "devkitPro, le compilateur pour la Switch")"
        detail "devkitPro ($(tr_ "macOS asks for your password" "macOS demande votre mot de passe"))"
        pacman=""
        find_pacman() {
            local p
            for p in "$DKP/pacman/bin/dkp-pacman" /usr/local/bin/dkp-pacman; do
                if [ -x "$p" ]; then pacman="$p"; return 0; fi
            done
            return 1
        }
        if ! find_pacman; then
            tmp="$(mktemp -d)"
            curl -fL --progress-bar -o "$tmp/devkitpro.pkg" "$DKP_PKG" ||
                stop "$(tr_ "devkitPro could not be downloaded: check the connection" "devkitPro n'a pas pu être téléchargé : vérifiez la connexion à Internet")"
            root installer -pkg "$tmp/devkitpro.pkg" -target / || stop "$(tr_ "devkitPro was not installed" "l'installation de devkitPro n'a pas abouti")"
            rm -rf "$tmp"
            find_pacman || stop "$(tr_ "devkitPro is installed but dkp-pacman cannot be found" "devkitPro est installé mais dkp-pacman est introuvable")"
        fi
        if ! "$pacman" --version >/dev/null 2>&1 && [ "$(uname -m)" = arm64 ] && ! /usr/bin/pgrep -q oahd; then
            rosetta || stop "$(tr_ "Rosetta was not installed" "Rosetta n'a pas été installé")"
        fi
        root "$pacman" -Sy --needed --noconfirm switch-dev switch-libjpeg-turbo ||
            stop "$(tr_ "devkitPro could not install the Switch's tools (see the log; starting again is often enough)" "devkitPro n'a pas pu installer les outils Switch (voir le journal ; relancer suffit souvent)")"
        has_dkp || stop "$(tr_ "devkitPro's Switch tools are incomplete in" "les outils Switch de devkitPro sont incomplets dans") $DKP"
    fi
    if ! dkp_runs && [ "$(uname -m)" = arm64 ]; then rosetta || stop "$(tr_ "Rosetta was not installed" "Rosetta n'a pas été installé")"; fi
fi
dkp_runs || stop "$(tr_ "devkitPro's compiler does not start:" "le compilateur de devkitPro ne démarre pas :") $DKP/devkitA64/bin/aarch64-none-elf-g++ --version"
export DEVKITPRO="$DKP"

# ---- the sources: this folder's, and the engine at a known version --------------
SRC="$WORK/halo3-nx" SDK="$WORK/halo3-nx/sdk"
fingerprint() { if command -v shasum >/dev/null; then cat "$@" | shasum -a 256; else cat "$@" | sha256sum; fi | cut -c1-16; }
follow() {  # shows ninja's progress; the rest goes to the log as it is
    while IFS= read -r l; do
        echo "$l"
        [ -n "$GUI" ] || continue
        case "$l" in "["*/*"]"*)
            n="${l#[}"; n="${n%%/*}"; t="${l#*/}"; t="${t%%]*}"
            case "$n$t" in *[!0-9]*|"") ;; *)
                echo "@@percent $((100 * n / (t > 0 ? t : 1)))"; echo "@@detail $n / $t" ;;
            esac ;;
        esac
    done
}
take() {        # url, version, folder: that exact version, without the history
    if [ ! -d "$3/.git" ]; then git init -q "$3" || return 1; fi
    if ! git -C "$3" cat-file -e "$2^{commit}" 2>/dev/null; then
        git -C "$3" fetch -q --depth 1 "$1" "$2" || return 1
    fi
    git -C "$3" checkout -q -f --detach "$2" || return 1
    # The files added by an earlier patch; what git ignores (compilation) stays.
    git -C "$3" clean -fdq -e /thirdparty
}
step sources
title "$(tr_ "Sources" "Sources")"
mkdir -p "$WORK"
patch="$ROOT/patches/rexglue-sdk-nx.patch"
engine="$SDK_COMMIT $(fingerprint "$patch")"
if [ "$(cat "$WORK/sdk.ok" 2>/dev/null)" != "$engine" ]; then
    rm -f "$WORK/sdk.ok"
    if [ -d "$SDK/.git" ] && [ "$(git -C "$SDK" rev-parse HEAD 2>/dev/null)" != "$SDK_COMMIT" ]; then
        # Another version of the engine: its libraries, the translation and the compilations are to be done again.
        rm -rf "${SDK:?}/thirdparty" "${SDK:?}/out" "${SRC:?}/halo3/out" "${SRC:?}/halo3/generated" "$WORK/translation.ok"
    fi
    detail "$(tr_ "The ReXGlue engine" "Le moteur ReXGlue")"
    take "$SDK_URL" "$SDK_COMMIT" "$SDK" || stop "$(tr_ "halo3-nx's engine could not be downloaded (github.com/nx-mod/rexglue-sdk-nx): check the connection" "le moteur de halo3-nx n'a pas pu être téléchargé (github.com/nx-mod/rexglue-sdk-nx) : vérifiez la connexion à Internet")"
    git -C "$SDK" apply --whitespace=nowarn "$patch" || stop "$(tr_ "the engine's patch does not apply: delete $WORK and start again" "le correctif du moteur ne s'applique pas : supprimez $WORK et relancez")"
    detail "$(tr_ "The engine's libraries" "Les bibliothèques du moteur")"
    (cd "$SDK" && "$PY" tools/switch_setup.py) ||
        stop "$(tr_ "the engine's libraries could not be downloaded. Start again: what is there is kept." "les bibliothèques du moteur n'ont pas pu être téléchargées. Relancez : ce qui est déjà là est gardé.")"
    printf '%s\n' "$engine" > "$WORK/sdk.ok"
fi
rules="$(python3 -I "$TOOLS/sources.py" "$ROOT" "$SRC")" || stop "$(tr_ "the sources could not be copied to $WORK" "les sources n'ont pas pu être copiées dans $WORK")"
good "halo3-nx, $(tr_ engine moteur) $(printf %.8s $SDK_COMMIT) + patches/rexglue-sdk-nx.patch"

# A compilation takes about 2 GB of memory a file, at worst
if [ -z "$JOBS" ]; then
    JOBS=$((MEM / 2)); [ $JOBS -le "$CORES" ] || JOBS=$CORES; [ $JOBS -ge 1 ] || JOBS=1
fi

# ---- the translation tool, for this computer ---------------------------------
step translator
title "$(tr_ "Translation tool ($JOBS files at once)" "Outil de traduction ($JOBS fichiers à la fois)")"
extra=()
if [ "$OS" = Darwin ]; then
    apple="$(/usr/bin/clang --version 2>/dev/null | sed -n 's/^Apple clang version \([0-9]*\).*/\1/p')"
    if [ -n "$apple" ] && [ "$apple" -lt 17 ]; then
        stop "$(tr_ "Apple's developer tools are too old (version $apple, 17 or newer is needed). Update them: Settings, General, Software Update; or in Terminal: sudo rm -rf /Library/Developer/CommandLineTools, then xcode-select --install." \
            "les outils de développement d'Apple sont trop anciens (version $apple, il faut la 17 ou plus). Mettez-les à jour : Réglages, Général, Mise à jour de logiciels ; ou dans le Terminal : sudo rm -rf /Library/Developer/CommandLineTools, puis xcode-select --install.")"
    fi
    if [ "$(uname -m)" = arm64 ]; then arch=arm64; else arch=x86_64; fi
    extra=(-DCMAKE_OSX_ARCHITECTURES=$arch -DCMAKE_OSX_DEPLOYMENT_TARGET=13.3)
fi
case "$(uname -m)" in arm64|aarch64) chip="-march=armv8-a" ;; *) if [ "$OS" = Darwin ]; then chip="-march=x86-64-v3"; else chip="-march=x86-64-v2"; fi ;; esac
TRANS="$SDK/out/translator"
cmake -S "$SDK" -B "$TRANS" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="$CLANG" -DCMAKE_CXX_COMPILER="$CLANGXX" \
    -DCMAKE_C_FLAGS="$chip" -DCMAKE_CXX_FLAGS="$chip" ${extra[@]+"${extra[@]}"} \
    -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_TOOLS_ONLY=ON -DREXGLUE_WARNINGS_AS_ERRORS=OFF -DPython3_EXECUTABLE="$PY" > "$WORK/translator.log" 2>&1 ||
    { tail -30 "$WORK/translator.log"; stop "$(tr_ "the translation tool could not be prepared (the log says more)" "l'outil de traduction n'a pas pu être préparé (le journal en dit plus)")"; }
cmake --build "$TRANS" --target rexglue -j "$JOBS" 2>&1 | follow
[ "${PIPESTATUS[0]}" = 0 ] || stop "$(tr_ "the translation tool does not compile on this computer (the log says more). Updating its developer tools often helps." "l'outil de traduction ne se compile pas sur cet ordinateur (le journal en dit plus). Mettre à jour ses outils de développement aide souvent.")"
if [ "$OS" = Darwin ]; then REXGLUE="$(ls "$SDK"/out/mac-*/rexglue 2>/dev/null | head -1)"; else REXGLUE="$(ls "$SDK"/out/linux-*/rexglue 2>/dev/null | head -1)"; fi
[ -x "$REXGLUE" ] || stop "$(tr_ "the translation tool cannot be found after its compilation" "l'outil de traduction est introuvable après sa compilation")"
good "$(tr_ ready prêt)"

# ---- the game's code, translated to C++ ----------------------------------------
step translation
title "$(tr_ "Translating the game's code" "Traduction du code du jeu")"
done_="$engine $rules safe=$SAFE"
if [ "$(cat "$WORK/translation.ok" 2>/dev/null)" != "$done_" ] || [ ! -f "$SRC/halo3/generated/default/sources.cmake" ]; then
    rm -f "$WORK/translation.ok"
    detail "$(tr_ "Reading the code on your disc" "Lecture du code sur votre disque")"
    python3 -I "$TOOLS/disc.py" --code "$ISO" "$SRC/halo3/assets/game_root" || stop "$(tr_ "the game's code could not be read in the image" "le code du jeu n'a pas pu être lu dans l'image")"
    detail "$(tr_ "To C++ (a few minutes)" "Traduction en C++ (quelques minutes)")"
    (cd "$SRC" && OPTIMIZE=$((1 - SAFE)) PYTHON="$PY" REXGLUE="$REXGLUE" /bin/bash tools/codegen.sh halo3) ||
        { tail -40 "$SRC/halo3/codegen.log" 2>/dev/null; stop "$(tr_ "the translation of the code stopped (the log says more)" "la traduction du code s'est arrêtée (le journal en dit plus)")"; }
    printf '%s\n' "$done_" > "$WORK/translation.ok"
fi
good "$(tr_ translated traduit)"

# The particle programs, in the disc's maps, as C++ too. Without them the game interprets them: slower, never wrong.
if [ "$(cat "$WORK/particles.ok" 2>/dev/null)" != "$done_" ] || [ ! -f "$SRC/halo3/generated/particles.inc" ]; then
    rm -f "$WORK/particles.ok"
    detail "$(tr_ "The particle programs (a few minutes)" "Les programmes de particules (quelques minutes)")"
    if PYTHON="$PY" CXX="$CLANGXX" /bin/bash "$SRC/tools/particles.sh" "$ISO" > "$WORK/particles.log" 2>&1 &&
        [ -s "$SRC/halo3/generated/particles.inc" ]; then
        printf '%s\n' "$done_" > "$WORK/particles.ok"
        good "$(tr_ "particle programs compiled" "programmes de particules compilés")"
    else
        rm -f "$SRC/halo3/generated/particles.inc"
        missing "$(tr_ "the particle programs were not compiled ahead (particles.log says why): fights will be a little slower" "les programmes de particules n'ont pas été compilés d'avance (voir particles.log) : les combats seront un peu plus lents")"
    fi
fi

# ---- the Switch's program --------------------------------------------------------
step build
lto=OFF; [ $LTO = 0 ] || lto=ON
[ $LTO = 0 ] || [ $JOBS -le 2 ] || [ $MEM -ge 16 ] || JOBS=2
title "$(tr_ "Compiling for the Switch ($JOBS files at once)" "Compilation pour la Switch ($JOBS fichiers à la fois)")"
BUILD="$SRC/halo3/out/sw"
cmake -S "$SRC/halo3" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$SRC/tools/switch/cmake/switch-devkitA64.cmake" -DREXSDK_DIR="$SDK" \
    -DREXGLUE_PLATFORM_SWITCH=ON -DREXGLUE_SWITCH_DEKO3D=ON -DHALO3_LTO=$lto > "$WORK/switch.log" 2>&1 ||
    { tail -30 "$WORK/switch.log"; stop "$(tr_ "the compilation for the Switch could not be prepared (the log says more)" "la compilation pour la Switch n'a pas pu être préparée (le journal en dit plus)")"; }
cmake --build "$BUILD" -j "$JOBS" 2>&1 | follow
[ "${PIPESTATUS[0]}" = 0 ] || stop "$(tr_ "the compilation stopped (the log says more). Starting again carries on from there. Out of memory? Start again in a terminal with --terminal --jobs 1." "la compilation s'est arrêtée (le journal en dit plus). Relancer reprend où elle en était. Mémoire insuffisante ? Relancez dans un terminal avec --terminal --jobs 1.")"
NRO="$(find "$BUILD" "$SDK/out" -name halo3.nro -newer "$WORK/translation.ok" 2>/dev/null | head -1)"
[ -n "$NRO" ] || stop "$(tr_ "halo3.nro cannot be found after the compilation" "halo3.nro est introuvable après la compilation")"

# ---- the folder to copy -------------------------------------------------------------
cp "$NRO" "$READY/halo3-nx.nro.part" && mv "$READY/halo3-nx.nro.part" "$READY/halo3-nx.nro" || stop "$(tr_ "halo3-nx.nro could not be written in" "halo3-nx.nro n'a pas pu être écrit dans") $READY"
mkdir -p "$ROOT/out/for-analysis"       # stays on the computer: it gives the logs' addresses a name
elf="$(dirname "$NRO")/halo3"; [ -f "$elf" ] || elf="$elf.elf"
if [ -f "$elf" ]; then
    cp "$elf" "$ROOT/out/for-analysis/halo3.elf"
    # The names of the engine's functions and their address, with nothing of the game.
    { echo "# $(date '+%Y-%m-%d %H:%M:%S')"
      "$DKP/devkitA64/bin/aarch64-none-elf-nm" -C -n --defined-only "$elf" 2>/dev/null | grep -E '^[0-9a-f]+ [tTwW] ' |
          grep -vE ' (rx_sub_|sub_|__imp__|rex_)' | cut -c9-140; } > "$ROOT/out/for-analysis/engine.txt" || true
fi
log=true; [ $LOG = 1 ] || log=false
effects=true; [ $LIGHT = 0 ] || effects=false
sed -e "s/@CPU@/$CPU/" -e "s/@EFFECTS@/$effects/" -e "s/@LOG@/$log/" "$TOOLS/halo3.toml.in" > "$READY/halo3.toml"
if [ $FOLDER = 1 ]; then
    step game
    title "$(tr_ "The game's files" "Fichiers du jeu")"
    extract_game || stop "$(tr_ "the game's files could not be extracted (see the log)" "les fichiers du jeu n'ont pas pu être extraits (voir le journal)")"
fi
good "$READY"
[ -z "$GUI" ] || exit 0

# ---- on the SD card ---------------------------------------------------------------------
title "$(tr_ "It is ready" "C'est prêt")"
if [ -z "$TO" ] && [ -t 0 ]; then
    for v in /Volumes/* /media/*/* /run/media/*/*; do
        if [ -w "$v" ] && { [ -d "$v/Nintendo" ] || [ -d "$v/atmosphere" ]; } &&
            yes_ "  $(tr_ "SD card found: $v. Copy the game to it now?" "Carte SD trouvée : $v. Y copier le jeu maintenant ?")"; then
            TO="$v"; break
        fi
    done
fi
if [ -n "$TO" ]; then
    copy_to "$TO" || stop "$(tr_ "the copy did not finish" "la copie n'est pas allée au bout")"
    good "$(tr_ "copied. Eject the card before you take it out." "copié. Éjectez la carte avant de la retirer.")"
else
    echo "  $(tr_ "Copy the folder $READY to the SD card's switch folder, with your .iso inside (exFAT card);" "Copiez le dossier $READY dans le dossier switch de la carte SD, et votre .iso à l'intérieur (carte exFAT) ;")"
    echo "  $(tr_ "or start again with --to, which copies everything to any card." "ou relancez avec --to, qui copie tout, sur n'importe quelle carte.")"
fi
echo
echo "  $(tr_ "On the Switch: hold R while you start a game, then open Halo 3 in the Homebrew Menu." "Sur la Switch : maintenez R en lançant un jeu, puis ouvrez Halo 3 dans le menu Homebrew.")"
echo "  $(tr_ "halo3-nx.nro holds the code of your copy of the game: keep it to yourself." "halo3-nx.nro contient le code de votre copie du jeu : gardez-le pour vous.")"
