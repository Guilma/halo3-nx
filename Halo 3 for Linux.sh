#!/bin/bash
# Halo 3 for the Switch, made on Linux: opens the installer in your browser.
#
# In a terminal, from this folder:   bash "Halo 3 for Linux.sh"
# You can put the path of your .iso after it: it is then already chosen.
#
#   --terminal [options]   without the page, all in the terminal
#                          (--terminal --help lists the options)
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" || exit 1
. "$HERE/installer/lang.sh"
if [ "${1:-}" = --terminal ]; then
    shift
    exec bash "$HERE/installer/build.sh" "$@"
fi
[ "$(uname -s)" = Linux ] || { tr_ "This file is for Linux." "Ce fichier est pour Linux."; echo; exit 1; }
# What is missing is installed here, where sudo can ask for a password; the page then needs nothing.
bash "$HERE/installer/build.sh" --setup || exit 1
exec python3 -I "$HERE/installer/app.py" "$@"
