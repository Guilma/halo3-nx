# Halo 3 for the Nintendo Switch

> [!CAUTION]
> **BETA branch, never run on a console.** It has [multiplayer](docs/multiplayer.md) and the newest work on speed, tried only on a
> computer, without a picture. It may crash, or not connect at all. To play, take the
> [main version](https://github.com/Guilma/halo3-nx) instead.

**Testers wanted.** If you have a Switch that runs homebrew and your own disc, [here is what to look at](#help-test-the-beta).

Halo 3 (Xbox 360) running natively on a modded Nintendo Switch. You build it from your own disc, on **Windows, a Mac or
Linux**, with an installer that opens in your browser. It is not an emulator: the game's own code is translated to C++ and
compiled for the Switch, and its pictures are drawn by a renderer written for it.

This is a fork of [nx-mod/halo3-nx](https://github.com/nx-mod/halo3-nx), which did the port itself. It adds the installer, a
settings menu in the game, multiplayer between consoles, and work on speed, picture and sound.

<p align="center"><img src="docs/images/installer-choose.jpg" width="560" alt="The installer's page: the disc image, the options and the Build button"></p>

> [!NOTE]
> You need your own copy of the game. This repository contains no game data and no game code, and the file you build
> contains code from your copy: keep it to yourself.

**In this page:** [where it stands](#where-it-stands) · [what you need](#what-you-need) · [how to use it](#how-to-use-it) ·
[playing together](#playing-together-beta) · [help test the beta](#help-test-the-beta) · [what it is made of](#what-it-is-made-of) · [known bugs](#known-bugs) ·
[what was tested](#what-was-tested) · [legal](#legal)

**Also from this fork:** [Halo 2 for the Switch](https://github.com/Guilma/h2nx), with the same kind of installer.

## Where it stands

| | |
| --- | --- |
| Playing | Campaign levels and a multiplayer map have been played, with sound |
| Speed | The Xbox 360 ran at 30 frames per second. Here 25 to 27 on average, and well below in big fights (build of 26 December 2026). nx-mod measures 18 to 30 with its version 1.0.3, and 10 to 18 in big fights |
| Saves, achievements, settings | On the SD card, beside the game |
| Playing together | Beta, never tried on a console. No playlists and no ranks |
| Picture | Some things are still missing or wrong: [known bugs](#known-bugs) |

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
   A **forwarder**, an icon on the home menu, does without holding R: in [sphaira](https://github.com/ITotalJustice/sphaira), choose
   `halo3-nx.nro`, press **X**, then **Install Forwarder**. For its picture, the game's first start leaves `icon.jpg` beside it.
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

### Without the page

Everything can be done from a terminal. `--terminal --help` lists the options:

```sh
bash "Halo 3 for Linux.sh" --terminal --iso "Halo 3.iso" --to 192.168.0.12:5000
bash "Halo 3 for Mac.command" --terminal --iso "Halo 3.iso" --to "/Volumes/SWITCH SD"
"Halo 3 for Windows.bat" --terminal --iso "Halo 3.iso" --to E:\
```

The work is done in `~/.halo3-nx-mac`, `~/.halo3-nx` or `C:\halo3-nx`. Delete that folder to start afresh or to get the
room back.

## Playing together (beta)

Turn **System Link** on in the **Network** section, start the game again, and choose **MATCHMAKING** in its main menu: it joins an
open lobby, or opens one and waits for the others. On one network there is nothing else to do; over the internet, one of you runs a
small server. There is no password and no playlist. All of it: [docs/multiplayer.md](docs/multiplayer.md).

## Help test the beta

Nobody has run this branch on a console yet, so even "it starts" is news. Keep the `.nro` you had: to go back, put it in place of this one.

| What to try | What to tell |
| --- | --- |
| Start the game, load a campaign level | Does it get there? How many seconds does the level take, with this version and with the main one? |
| A big fight, with the frame counter on (L + R + Plus, **Speed**) | The lowest number, in the same fight with both versions |
| Explosions, sparks, smoke, water, music and voices | Anything missing, wrong or crackling |
| Leave in the middle of a level | Does the game close, and how fast? |
| **MATCHMAKING**, alone or with a second Switch | Does a lobby open? Do they find each other? Does the match start? |

Tell it in an [issue](https://github.com/Guilma/halo3-nx/issues), with your Switch's model, handheld or docked, and the report that **A bug?** makes
on the installer's page. Never attach the `.iso`, the `.nro` or files of the game. A modded console that goes online can be banned by
Nintendo: System Link is off until you turn it on.

## What it is made of

### Merged and adapted

Code of these projects is in this repository, or in the engine it uses.

| From | What it brings | Version | How |
| --- | --- | --- | --- |
| [nx-mod/halo3-nx](https://github.com/nx-mod/halo3-nx) (GPL-3.0) | The port itself: bringing Halo 3 up, its fixes, graphics and sound. Then brightness, glare, shorter graphics programs, particle programs compiled ahead, the background file reader | Up to 1.0.3, [`6770d24`](https://github.com/nx-mod/halo3-nx/commit/6770d24) | Merged, with its history. Left out: its updater, which would replace the file you built with nx-mod's own, and its pictures of the game |
| [nx-mod/rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx) (BSD-3-Clause) | The engine: [ReXGlue](https://github.com/rexglue/rexglue-sdk) by Tom Clay, built on the work of [Xenia](https://xenia.jp), with a Switch layer and the deko3d renderer | [`37c7ce9`](https://github.com/nx-mod/rexglue-sdk-nx/commit/37c7ce9), ReXGlue 0.16.1 | Submodule, plus this fork's [patch](patches/rexglue-sdk-nx.patch) |
| [halo-3-recomp](https://github.com/george0815/halo-3-recomp) by George Hunter Shipman (MIT) | Multiplayer: the datagrams, so that both can understand each other, and where the game's own network functions are. The names of the game's unpacking functions. Two fixes to the picture: textures that stay whole, the water's ripples | 0.75.0 | Adapted to this engine and to the Switch |
| [nfsmw-nx](https://github.com/StevensND/nfsmw-nx) by StevensND (GPL-3.0) | Where the project began, with [NFSMW Recompiled](https://github.com/madelrandel-blip/NFSMW-Recompiled) by madelrandel-blip: Switch layer, renderer, documentation | | This repository goes on from its history |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) by hedge-dev (MIT) | The translator of the Xbox 360's graphics programs | | In `shaders/`, changed |
| [haloce-nx](https://github.com/nx-mod/haloce-nx) (CC0) | Copying the game out of a disc image at the first start | | Adapted by nx-mod |
| ReXGlue forks by [stuken](https://github.com/stuken/rexglue-sdk) and [furqanagwan](https://github.com/furqanagwan/rexglue-sdk) | Xbox 360 instructions translated right | | Applied by nx-mod, credited in each commit |
| [uam](https://github.com/devkitPro/uam), by way of [SwitchWakerHD](https://github.com/centollOS/SwitchWakerHD) and [fh1-nx](https://github.com/KazekiKitten/fh1-nx) | The compiler of graphics programs that runs on the console, and its patches | | In the engine |

It goes both ways: nx-mod took this fork's work on speed, picture and sound into its own version 1.0
([`69b0a60`](https://github.com/nx-mod/halo3-nx/commit/69b0a60)).

### Made in this fork

| | |
| --- | --- |
| Installer | The page for Windows, Mac and Linux, the check of your disc, the copy to the card or over Wi-Fi, the bug report |
| In the game | The settings menu, the console's faster modes, a resolution that adapts by itself |
| Speed | The optimizer of the translated code, particle programs in a third of the code, less work for each draw, each sound and each block of the maps |
| Multiplayer | System Link for the Switch, MATCHMAKING in the game's menu, the server |
| Picture and sound | The level of detail the game asks for, light flares hidden by walls, smoother sound when the game slows down |
| Tools | [The real game on a PC without a picture](tools/pc/README.md): matches between several copies, where the processor's time goes, each new function compared with the game's |

Every change, its effect and how it was checked: [docs/changes.md](docs/changes.md).

### Read, not copied

[xenon-pc-comp](https://github.com/summers-aaron/xenon-pc-comp) (what Halo 3 needs on ReXGlue),
[reNut](https://github.com/masterspike52/reNut), [sa2-nx](https://github.com/ChanseyIsTheBest/sa2-nx),
[naruto-rise-of-a-ninja-nx](https://github.com/malinkin-s/naruto-rise-of-a-ninja-nx) and
[Thorhax's deko3d reference](https://github.com/Thorhax/Thorhax-deko3d-reference) (drawing with deko3d).

Built with [devkitPro](https://devkitpro.org)'s devkitA64 and [libnx](https://github.com/switchbrew/libnx). Every library and licence:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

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
| **Leaving in the middle of a level** could freeze the game on the screen | Fixed on a computer, to confirm on a console. If it happens, close it with the HOME button |
| **Multiplayer** | Beta: never tried on a console. No playlists and no ranks |

More detail, for developers: [TODO.md](TODO.md). To report a bug, use **A bug?** on the installer's page and attach the report
to an [issue](https://github.com/Guilma/halo3-nx/issues). Say what your Switch is, handheld or docked, and which level.
Never attach the `.iso`, the `.nro` or files of the game.

## What was tested

| | |
| --- | --- |
| Playing | Campaign levels and a multiplayer map, on one modded Switch, with builds made on a Mac. The last changes, and everything that came from nx-mod 1.0, have not been played yet |
| Multiplayer | On a computer only: matches between two and three copies of the real game, without a picture. [What exactly](docs/multiplayer.md#what-was-tested) |
| Speed, sound and loading | The last changes were timed and compared with the game's own code on a computer: the same sound and the same unpacked maps, to the last bit. [Each change and its check](docs/changes.md). Nothing of it was timed on a console |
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

## Legal

Unofficial fan port with no affiliation to Microsoft or Bungie. "Halo" is a trademark of Microsoft. You provide your
own legally obtained copy of the game. Running homebrew requires custom firmware, which violates Nintendo's terms and
can get a console banned.

Source code is under the GPL-3.0 license (see [LICENSE](LICENSE)), inherited from nfsmw-nx. The SDK changes are under
the SDK's BSD-3-Clause license, and the shader translator changes under MIT. The installer is under the GPL-3.0 too; the
translator supplied for Windows is under the GPL 2.0 or later ([details](installer/README.md)).
