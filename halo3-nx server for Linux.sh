#!/bin/bash
# halo3-nx's multiplayer server on Linux.
#
# In a terminal, from this folder:   bash "halo3-nx server for Linux.sh"
# --help lists the options.
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" || exit 1
[ "$(uname -s)" = Linux ] || { echo "This file is for Linux."; exit 1; }
command -v python3 >/dev/null || { echo "Python 3 is missing: install it with your distribution's software (package python3), then start this again."; exit 1; }
exec python3 -I "$HERE/server/halo3_server.py" "$@"
