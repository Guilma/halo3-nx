#!/bin/bash
# Halo 3 for the Switch, made on a Mac: opens the installer in your browser.
#
# In Terminal: type  bash  and a space, drag this file onto the window, press Enter.
# You can drag your .iso after it, on the same line: it is then already chosen.
#
#   --terminal [options]   without the page, all in Terminal
#                          (--terminal --help lists the options)
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" || exit 1
. "$HERE/installer/lang.sh"
if [ "${1:-}" = --terminal ]; then
    shift
    exec bash "$HERE/installer/build.sh" "$@"
fi
[ "$(uname -s)" = Darwin ] || { tr_ "This file is for macOS." "Ce fichier est pour macOS."; echo; exit 1; }
# Python comes with Apple's developer tools
if ! xcode-select -p >/dev/null 2>&1; then
    tr_ "Apple's developer tools are needed (free). macOS is about to offer them in a window: click Install. The rest is automatic." \
        "Il faut les outils de développement d'Apple (gratuits). Une fenêtre de macOS va les proposer : cliquez sur Installer. La suite est automatique."
    echo
    xcode-select --install 2>/dev/null
    until xcode-select -p >/dev/null 2>&1; do printf '.'; sleep 10; done
    echo
fi
exec /usr/bin/env python3 -I "$HERE/installer/app.py" "$@"
