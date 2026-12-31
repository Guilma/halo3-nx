# The installer

How to use it is in the [main README](../README.md#how-to-use-it). This page is for those who want to read or change it.

| File | What it does |
| --- | --- |
| `../Halo 3 for Mac.command`, `../Halo 3 for Linux.sh`, `../Halo 3 for Windows.bat` | Find Python and start `app.py` |
| `app.py`, `index.html` | The page. Served to this computer alone (`127.0.0.1`, with a new key at each start); it runs the build and shows how far it is |
| `build.sh` | The build on a Mac and on Linux |
| `build.py` | The build on Windows |
| `sources.py` | Copies this repository to the work folder, and rewrites only what changed so that little is compiled again |
| `disc.py` | Checks the disc image and reads the game's files from it |
| `to_switch.py` | Copies to an SD card or over Wi-Fi (FTP), what changed only |
| `split_iso.py` | Splits an image for FAT32 cards |
| `report.py` | Gathers logs and settings for a bug report, without any file of the game |
| `halo3.toml.in` | The settings file that goes with the game |
| `lang.sh`, `lang.py` | English, or French with the page's button or `H3_LANG=fr` |

`app.py` needs Python 3.9 or newer and nothing else.

## What a build does

1. Checks the disc image, and installs what is missing.
2. Copies this repository to a work folder: `~/.halo3-nx-mac`, `~/.halo3-nx` or `C:\halo3-nx` (`H3_WORK` changes it).
3. Fetches the engine, [rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx), at the exact commit written in `build.sh`
   and `build.py`, and applies [`patches/rexglue-sdk-nx.patch`](../patches/rexglue-sdk-nx.patch).
4. Compiles the translator (on Windows, unpacks `windows/translator.zip`), translates the game's code to C++, and optimizes it
   ([`tools/optimize_generated.py`](../tools/optimize_generated.py)).
5. Compiles for the Switch with devkitPro, and puts the result in `out/halo3-nx`.

## The translator for Windows

Compiling the translator on Windows would take a second compiler of several gigabytes, so `windows/translator.zip` holds it
ready to use. It is ReXGlue's `rexglue` tool, built from this repository's version of the engine (the commit above with the
patch applied), with `REXGLUE_TOOLS_ONLY`, Clang 20 and the mingw-w64 libraries.

- `translator.sha256` is checked before each use.
- The archive holds none of the Xbox 360's keys. To open the game's executable, the translator needs those written in the
  engine's own source code: `build.py` puts them in from there, once it has downloaded it.
- The translator then has to give the expected result on a small test program (`windows/check.zip`, written for this
  purpose: it contains nothing from the game).

The tool includes the PowerPC disassembler of GNU binutils, so as a whole it is under the GNU GPL, version 2 or later. Its
source is the commit and the patch above. Its licences and those of its libraries are inside the archive. To use your own
build instead, set `H3_REXGLUE` to its path.

## Tests

They pretend the long steps, and need neither a console nor the game.

```sh
bash installer/tests/test_unix.sh Linux
bash installer/tests/test_unix.sh Darwin      # a Mac's commands are stand-ins; MAC_BASH=/path/to/bash-3.2 for its own bash
python3 installer/tests/test_windows.py
```
