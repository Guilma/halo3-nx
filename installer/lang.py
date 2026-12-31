"""English, or French with H3_LANG=fr (the button at the top of the page sets it)."""
import os


def language():
    return "fr" if os.environ.get("H3_LANG", "").startswith("fr") else "en"


def tr(english, french):
    return french if language() == "fr" else english
