# Halo 3 for the Nintendo Switch

> [!CAUTION]
> **This is the BETA branch: [multiplayer](docs/multiplayer.md), never tested on a console.** It was only checked on a computer. It
> may crash, or not connect at all. To play, take the [main version](https://github.com/Guilma/halo3-nx) instead.

Halo 3 (Xbox 360) running natively on a modded Nintendo Switch, built from your own disc on **Windows, a Mac or Linux**
with an installer that opens in your browser.

This is a fork of [nx-mod/halo3-nx](https://github.com/nx-mod/halo3-nx), which did the port itself: the game's PowerPC
code is translated to C++ with [ReXGlue](https://github.com/rexglue/rexglue-sdk), and frames are drawn by a native deko3d
renderer. It is not an emulator. This fork adds the installer, a settings menu in the game, multiplayer between consoles
(beta), and work on speed, picture and sound: see [what it changes](#what-this-fork-changes) and [what is still wrong](#known-bugs).

<p align="center"><img src="docs/images/installer-choose.jpg" width="560" alt="The installer's page: the disc image, the options and the Build button"></p>

> [!NOTE]
> You need your own copy of the game. This repository contains no game data and no game code, and the file you build
> contains code from your copy: keep it to yourself.

> [!IMPORTANT]
> The port is still being worked on. The levels can be played with sound, at about 25 to 27 frames per second on average
> and less in big fights.

**Also from this fork:** [Halo 2 for the Switch](https://github.com/Guilma/h2nx), with the same kind of installer.

## What you need

| | |
| --- | --- |
| The game | An image (`.iso`) of the original Halo 3 disc for Xbox 360: title `4D5307E6`, edition `699E0227`. The installer checks it first and tells you if it is another one |
| The console | A Switch that runs homebrew (custom firmware), with about 7 GB free on its SD card (15 GB if you copy the `.iso` by hand) |
| The computer | 15 GB free and an Internet connection. 8 GB of memory works; more is faster |
| Time | The first build is long, from under an hour on a fast computer to several hours on a small one. The next ones only redo what changed |

| System | Version |
| --- | --- |
| Windows | 10 or 11, 64-bit |
| macOS | 13.3 or newer, Apple silicon or Intel, with Apple's command line tools 17 or newer |
| Linux | A distribution with Clang 19 and CMake 3.25 or newer: Ubuntu 24.04, Debian 13, Fedora 41, Arch, or newer |

## How to use it

### 1. Download this project

Click **Code**, then **Download ZIP** at the top of this page, and extract the whole archive. Or:

```sh
git clone -b beta-multiplayer-untested https://github.com/Guilma/halo3-nx.git
```

There is nothing else to fetch: the installer downloads the engine and the tools itself.

### 2. Start the installer

#### Windows

1. Right-click the ZIP, **Extract All**. Do not start it from inside the archive.
2. In the extracted folder, double-click **`Halo 3 for Windows.bat`**. You can also drop your `.iso` on it.
3. If Windows shows a blue "Windows protected your PC" window, click **More info**, then **Run anyway**: the file is not signed.
4. A black window opens, then the page in your browser. Keep the black window open.

If Python is missing, it is installed with Windows' own `winget`. The first build also opens devkitPro's page (the
Switch's compiler): download its Windows installer, run it, and keep the choices it offers, **Switch Development** at
least, in `C:\devkitPro`. The build notices when it is done and carries on. Everything else is automatic.

#### Mac

1. Open **Terminal** (in Applications, Utilities).
2. Type `bash` and a space, drag **`Halo 3 for Mac.command`** from the extracted folder onto the window, and press Enter.
   You can drag your `.iso` after it, on the same line.
3. The page opens in your browser. Keep Terminal open.

Go through Terminal rather than double-clicking: macOS blocks files that come from the Internet and are not signed. If
Apple's tools, Homebrew or devkitPro are missing, the installer adds them; macOS then asks for your password.

#### Linux

1. Open a terminal in the extracted folder.
2. Run:

   ```sh
   bash "Halo 3 for Linux.sh"
   ```

   You can put the path of your `.iso` after it.
3. It lists the packages that are missing and asks before installing them with `sudo`. Then the page opens in your browser.
   Keep the terminal open.

On Debian and Ubuntu it adds devkitPro too. On other distributions, install it first from
[devkitPro's page](https://devkitpro.org/wiki/devkitPro_pacman), with the packages `switch-dev` and
`switch-libjpeg-turbo`. To choose the image in a window, `zenity` or `kdialog` is needed; without them, the page asks for
its path.

### 3. On the page, the same on the three systems

The page is in English, with a button for French. It is served by the program on your computer, to your computer alone, and
sends nothing to the Internet.

1. **Choose** your Halo 3 `.iso`.
2. Leave the options as they are the first time:

   | Option | What it does |
   | --- | --- |
   | Faster processor while playing | 1785 MHz, the speed the console uses to load its own games. Hotter, shorter battery life. Can be changed in the game |
   | Slowdown log | Notes what the game was doing each time the frame rate drops. On to begin with; can be changed in the game |
   | Prepare the game's files in a folder too | Only to copy everything by hand |
   | Lighter graphics | No motion blur, and floors less sharp far away. Can be changed in the game |
   | Thorough build | Links all the code at once. Much longer, 16 GB of memory advised |
   | Careful translation | Leaves out this fork's code optimizer. Only if the game crashes: it is slower |

3. Click **Build**. You can stop at any time: the next build carries on from there.

   <img src="docs/images/installer-build.jpg" width="460" alt="The installer while it builds, with the six steps and a progress bar">

4. When it is ready, **copy it to the Switch** from the page, in one of two ways:
   - **SD card in the computer**: click **Copy to** followed by the card's name.
   - **Wi-Fi**: on the Switch, open the FTP screen of Sphaira or ftpd. Type the address it shows (like `192.168.0.12:5000`) and
     click **Copy over Wi-Fi**.

   The game's files are taken out of your `.iso` and written straight to the card, FAT32 or exFAT, about 7 GB. The next
   times, only what changed is copied.

   <details><summary>The page when it is ready</summary><img src="docs/images/installer-copy.jpg" width="460" alt="The file that was built, copying to the SD card or over Wi-Fi, the next steps, and the bug report"></details>

### Copying by hand

Copy the folder `out/halo3-nx` to the card so that it ends up as `/switch/halo3-nx`, and put your disc image in it:

- **exFAT card**: the `.iso` as it is.
- **FAT32 card**: it refuses files over 4 GB. Click **Split the ISO** on the page and copy all the parts together.

```
/switch/halo3-nx/
    halo3-nx.nro
    halo3.toml
    Halo 3.iso          or its parts
```

The first start takes the game out of the image, into `game/`. After that you can delete the image from the card. For a new
version, copy **only `halo3-nx.nro`**: replacing the folder would delete the game and your saves.

### 4. On the Switch

1. Hold **R** while you start an installed game: this opens the Homebrew Menu with all the console's memory. Then open Halo 3.
   From the album, there is not enough memory.
2. The first minutes stutter, and the first menu can flicker with pieces missing: the console is preparing its graphics
   programs. They are kept in `/switch/halo3-nx/cache`, so do not delete that folder.
3. In the game, hold **L + R** and press **Plus** for the settings. **ZL** and **ZR** change the section.

| Section | What is in it |
| --- | --- |
| Speed | Full or lighter graphics, resolution (automatic by default), processor speed, fast handheld mode, faster loading, frame counter |
| Picture | Brightness, motion blur, texture filtering, particles and glows, water |
| Sound | Volume, mute, sound buffer |
| Controls | Buttons by letter or by position, rumble, the game's language |
| Network | Multiplayer: System Link, the server's address, who is heard |
| More | Slowdown log, note this moment, analysis photo, achievements, all of the engine's settings, reset, quit |

Your choices are kept in `halo3-menu.toml`, next to the game. If the menu does not open, start the game again and hold **L**
during the first second: a text page offers the same settings. The menu follows the console's language (English or French).

### Playing together (beta)

Turn **System Link** on in the **Network** section, start the game again, and choose **MATCHMAKING** in its main menu: it joins an
open lobby, or opens one and waits for the others. On one network there is nothing else to do; over the internet, one of you runs a
small server. All of it: [docs/multiplayer.md](docs/multiplayer.md).

### Without the page

Everything can be done from a terminal. `--terminal --help` lists the options:

```sh
bash "Halo 3 for Linux.sh" --terminal --iso "Halo 3.iso" --to 192.168.0.12:5000
bash "Halo 3 for Mac.command" --terminal --iso "Halo 3.iso" --to "/Volumes/SWITCH SD"
"Halo 3 for Windows.bat" --terminal --iso "Halo 3.iso" --to E:\
```

The work is done in `~/.halo3-nx-mac`, `~/.halo3-nx` or `C:\halo3-nx`. Delete that folder to start afresh or to get the
room back.

## What this fork changes

It started from [nx-mod/halo3-nx](https://github.com/nx-mod/halo3-nx) at commit
[`74accef`](https://github.com/nx-mod/halo3-nx/commit/74accef), and the tables below compare it with that version. Since then
nx-mod has taken this fork's work on speed, picture and sound into its own 1.0 releases, and this fork includes nx-mod's up
to 1.0.3 ([`6770d24`](https://github.com/nx-mod/halo3-nx/commit/6770d24)): see
[what came from nx-mod](#from-nx-mods-10-releases).

**Still only here:** the installer, the menu in the game, multiplayer, the console's faster modes, the resolution that adapts by itself, and
the level of detail the game asks for in its textures. **Left out on purpose:** nx-mod's updater, which would replace the
file you built with nx-mod's own.

The changes to the game are in the folders where they apply. Those to the engine are in
[`patches/rexglue-sdk-nx.patch`](patches/rexglue-sdk-nx.patch), which the installer applies to nx-mod's
[rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx).

"Played" means that it was in a build played on a console. "Not seen yet" means that it was only checked on a computer.

### Installation

| | Original | This fork |
| --- | --- | --- |
| Building | Commands to type, with the tools to install by hand | One file to start on Windows, a Mac or Linux, then a page |
| Your disc | Files to extract and place yourself | The `.iso` is checked before anything else, and its files are taken out for you |
| Copying | By hand | To the SD card or over Wi-Fi, only what changed |
| FAT32 cards | The `.iso` does not fit | The game's files are copied one by one, or the image is split, and the game reads the parts |
| Settings | A text file to edit on the card | A menu in the game (played) |
| Bugs | | A report with the logs and settings, without any file of the game |

### Speed

| Change | Effect | Checked |
| --- | --- | --- |
| The translated code is optimized once more, over the whole program: Xbox registers kept in the processor's own, arguments and results in registers, single-precision maths, vector instructions rewritten for ARM | 41% fewer instructions and 69% fewer memory accesses on a test program | Played. 1,747 tests of Xbox 360 instructions; 12 differ, on numbers below 10⁻³⁸ and on values a game may not read |
| One floating-point mode for all the code | The processor no longer empties its queue between scalar and vector maths | Played |
| The console's official fast handheld mode is asked for | Processor from 1020 to 1224 MHz, graphics from 307 to 460 MHz | Played |
| Processor at 1785 MHz on loading screens, and while playing if you choose it | Shorter loading; faster where the processor is the limit | Played |
| Waiting threads spin briefly, then sleep | A core is no longer kept busy for nothing | Played |
| Less work for each draw: unchanged registers, programs and vertices are not looked at again, and the frame is sent in pieces | The graphics chip waits less for the processor | Played |
| Lower resolutions for the scene, or one that adapts by itself as you play, with texts and sights kept at full size | Lighter scenes without blurred letters | 864x480 played. The automatic one and the full-size texts: not seen yet |
| Graphics programs compiled 2.7 to 4 times faster on the console | Shorter stutter in the first minutes | Played |
| Particle programs run by the processor rewritten: 2.6 to 6 times fewer instructions | Lighter fights | Not timed on a console |
| Diagnostic files no longer written to the SD card during play | No more hitch every ten seconds | Played |

Measured on a console with the build of 26 December 2026: 27 frames per second on average at 864x480 and 25 at the usual
resolution, against 23 before. What came later has not been measured.

### Picture and sound

| Change | Effect | Checked |
| --- | --- | --- |
| Particles and trails run whatever the size of their program | Muzzle flashes, sparks and bullet trails, missing in the original | Four of the game's programs compared with a reference; not confirmed on a console |
| The graphics chip counts the visible pixels of lights | Light flares no longer show through walls | Not confirmed on a console |
| The level of detail, bias and filter asked for by the game are followed | Reflections blurred where they should be | Machine code checked |
| Textures replaced in place are noticed twice as soon; the page of letters is checked at every frame | No more old or incomplete text | Not seen yet |
| Late sound is finished instead of dropped, gaps are softened, fewer waits between threads | Less crackling when the game slows down | Simulated, not heard yet |

### Multiplayer (beta)

| Change | Effect | Checked |
| --- | --- | --- |
| System Link between consoles | They find each other on one network, with nothing to set up. Off to begin with | Simulated consoles, never on a real one |
| A server for a PC, a Mac or Linux | Consoles in different homes play together | On Linux, with simulated consoles |
| **MATCHMAKING** in the game's main menu finds an open lobby by itself | The Xbox 360's own needed Bungie's servers, which are gone | The choice of a lobby is simulated; inside the game, not seen yet |

### From nx-mod's 1.0 releases

None of this has been played in this fork yet.

| Change | Effect | Checked by nx-mod |
| --- | --- | --- |
| The game can measure the brightness of its picture again, and its own display ramp is used | Levels were up to 7 times too dark | On a console |
| Light that gathered in patches at the right of the screen; shadow maps read at their real width | Right glare and shadows | Not on a console yet |
| Two faults in the compiled graphics programs (registers reused too early) | Red faces in cutscenes, among others | To confirm |
| Particle programs compiled ahead on your computer, and their code loaded ahead | Lighter fights. Not on Windows, where the game interprets them. Their script found no program on the disc; here it finds the nine there are | In part |
| Water and plants out of view are left out; motion blur takes fewer samples; fewer full-screen copies | Less work for the graphics chip | Not measured |
| Each texture's sign, size and the game's switches written into the graphics programs | Shorter programs | Not measured |
| Map files read by a thread of their own; the drawing thread has its own core, the sound threads the other two | The game waits less | Not measured |
| ReXGlue 0.16.1 | Five instructions of the Xbox 360 translated right | By ReXGlue's tests |
| An older `halo3.toml` gets the settings it lacks | Nothing to copy by hand after an update | Tests |

### Finding problems

- **Slowdown log**: when, in which level, what the frame was made of, and the likely cause.
- **Analysis photo**: a picture together with the list of everything that was drawn in it (not tried on a console yet).
- **Report** on the installer's page: gathers the logs from the card or over Wi-Fi into one `.zip`. It stays on your
  computer; you choose who gets it.

## Known bugs

| Bug | State |
| --- | --- |
| **New graphics programs** after this version | The console makes them all again once: the first minutes stutter more than usual |
| **Vehicle glass** (the Warthog's windshield) looks opaque or shows blue patches | Cause not found. This version notes these draws in the log to find out |
| **Frame rate**: 25 to 27 on average, and well below in big fights (13.8 measured) | Being worked on |
| **Stutter in the first minutes**, and a flickering first menu with missing pieces | Expected after each new version, while the console prepares its graphics programs. Shorter than in the original |
| **Crackling sound** when the frame rate drops, and noise while loading | Changes made, not heard yet |
| **Bullets, muzzle flashes, light flares through walls** | Fixes made, to confirm on a console |
| **Water** patches that vanish while turning | Open |
| **Loading screen**: a box with wrong colours for about a second | Open |
| **HUD**: its outline does not fade out, and the gun's outline shows on one side only | Open |
| **A thin line** at the bottom and right edges of the picture | Open |
| **The fire trail** in the opening is wrong | Open |
| **Multiplayer** | Beta: never tried on a console. No playlists and no ranks |

More detail, for developers: [TODO.md](TODO.md). To report a bug, use **A bug?** on the installer's page and attach the report
to an [issue](https://github.com/Guilma/halo3-nx/issues). Say what your Switch is, handheld or docked, and which level.
Never attach the `.iso`, the `.nro` or files of the game.

## What was tested

| | |
| --- | --- |
| Playing | Campaign levels and a multiplayer map, on one modded Switch, with builds made on a Mac. The last changes, and everything that came from nx-mod 1.0, have not been played yet |
| Multiplayer | On a computer only: [what exactly](docs/multiplayer.md#what-was-tested) |
| Linux | Before nx-mod 1.0 was included: a complete build on Ubuntu 24.04 from the code of a real disc: check of the image, downloads, translator, translation, compilation, `.nro`. The Switch's compiler was already there, so installing devkitPro was not part of it, and that `.nro` has not been played |
| Mac | Builds made on a Mac with an earlier version of this installer. This version ran against simulated macOS commands, with Apple's own bash 3.2 |
| Windows | Before nx-mod 1.0 was included, and with a translator that lacks ReXGlue 0.16.1's five fixes: the launcher, the page, the downloads, the engine's patch and the translator were run with real Windows programs under Wine. **A complete build on a real Windows PC has not been done yet** |

Each launcher has its tests in [`installer/tests`](installer/tests). They need no game files.

## In this repository

| Folder | Contents |
| --- | --- |
| `installer/` | The page and the programs behind it ([README](installer/README.md)) |
| `patches/` | This fork's changes to the engine |
| `halo3/` | The game: manifest, codegen fixes, hooks, graphics glue, in-game menu, CMake project |
| `sdk/` | **Submodule**: nx-mod's [`rexglue-sdk-nx`](https://github.com/nx-mod/rexglue-sdk-nx), the [ReXGlue](https://github.com/rexglue/rexglue-sdk) engine with a Switch layer and the deko3d renderer. The installer fetches it itself |
| `shaders/` | Xenos shader translator |
| `server/` | The multiplayer server ([how to use it](docs/multiplayer.md#the-server)) |
| `tools/` | Codegen, optimizer and build scripts |
| `docs/` | Documentation: start with [docs/README.md](docs/README.md). Building by hand: [docs/building.md](docs/building.md) |

## Credits

- **[nx-mod](https://github.com/nx-mod/halo3-nx)**: halo3-nx, the port this fork starts from, and its engine
  [rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx).
- **[StevensND](https://github.com/StevensND/nfsmw-nx)**: nfsmw-nx, where this project began (as xbox360-nx): its
  Switch layer, renderer and documentation. The two have since gone separate ways.
- **[madelrandel-blip](https://github.com/madelrandel-blip/NFSMW-Recompiled)**: NFSMW Recompiled, which nfsmw-nx
  started from.
- **[Tom Clay](https://github.com/rexglue/rexglue-sdk)**: the ReXGlue SDK, built on the work of the
  **[Xenia](https://xenia.jp)** team.
- ReXGlue forks whose codegen fixes are applied here, with credit in each commit:
  **[stuken](https://github.com/stuken/rexglue-sdk)** (D3D pack/unpack, vmsum, fctid/fres, FPSCR) and
  **[furqanagwan](https://github.com/furqanagwan/rexglue-sdk)** (stwcx. reservations, mffs, vsl).
- **[halo-3-recomp](https://github.com/george0815/halo-3-recomp)** (MIT, © 2026 George Hunter Shipman): the multiplayer's
  datagrams, so that both can understand each other, and the knowledge of the game's own network functions.
- **[haloce-nx](https://github.com/nx-mod/haloce-nx)** (CC0): the first-launch copy of the game out of a disc image.
- **[summers-aaron](https://github.com/summers-aaron/xenon-pc-comp)**: xenon-pc-comp, Halo 3 on ReXGlue for Linux.
  Used as a reference for what Halo 3 needs; none of its code is copied.
- **[masterspike52](https://github.com/masterspike52/reNut)**'s reNut, the Direct3D-level renderer, and the ports
  that brought it to deko3d: **[ChanseyIsTheBest](https://github.com/ChanseyIsTheBest/sa2-nx)** (sa2-nx and its
  deko3d renderer guide), **[malinkin-s](https://github.com/malinkin-s/naruto-rise-of-a-ninja-nx)** (Naruto: Rise
  of a Ninja, an XDK of Halo 3's era) and **[Thorhax](https://github.com/Thorhax/Thorhax-deko3d-reference)** (the
  deko3d case study). Used as references; none of their code is copied.
- **[hedge-dev](https://github.com/hedge-dev/XenosRecomp)**: XenosRecomp.
- **[centollOS](https://github.com/centollOS/SwitchWakerHD)** and fh1-nx: the uam shader compiler patches.
- **[devkitPro](https://devkitpro.org) and [switchbrew](https://github.com/switchbrew/libnx)**: devkitA64 and libnx.
- The other libraries listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Legal

Unofficial fan port with no affiliation to Microsoft or Bungie. "Halo" is a trademark of Microsoft. You provide your
own legally obtained copy of the game. Running homebrew requires custom firmware, which violates Nintendo's terms and
can get a console banned.

Source code is under the GPL-3.0 license (see [LICENSE](LICENSE)), inherited from nfsmw-nx. The SDK changes are under
the SDK's BSD-3-Clause license, and the shader translator changes under MIT. The installer is under the GPL-3.0 too; the
translator supplied for Windows is under the GPL 2.0 or later ([details](installer/README.md)).
