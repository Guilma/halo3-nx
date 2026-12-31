# English, or French with H3_LANG=fr (the button at the top of the page sets it). Sourced by the launchers and build.sh.
case "${H3_LANG:-}" in fr*) H3_LANG=fr ;; *) H3_LANG=en ;; esac
export H3_LANG
tr_() { if [ "$H3_LANG" = fr ]; then printf '%s' "$2"; else printf '%s' "$1"; fi; }      # tr_ "English" "Français"
