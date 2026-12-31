#!/bin/bash
# On a Mac, sudo calls this (SUDO_ASKPASS) to install Homebrew or devkitPro: the password goes from this window to sudo,
# and nowhere else.
. "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/lang.sh"
exec osascript -e 'on run argv' -e 'activate' \
    -e 'text returned of (display dialog (item 1 of argv) with title "Halo 3 for Switch" default answer "" with hidden answer buttons {item 2 of argv, "OK"} default button "OK" cancel button 1 with icon caution)' \
    -e 'end run' \
    "$(tr_ "Installing the build tools (Homebrew, devkitPro). Your Mac password is passed to sudo, and is not kept." "Installation des outils de compilation (Homebrew, devkitPro). Votre mot de passe de session Mac est transmis à sudo, et n'est pas conservé.")" \
    "$(tr_ Cancel Annuler)"
