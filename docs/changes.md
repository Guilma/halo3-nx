# What this fork changes

Compared with [nx-mod/halo3-nx](https://github.com/nx-mod/halo3-nx) at commit
[`74accef`](https://github.com/nx-mod/halo3-nx/commit/74accef), where this fork began. Since then nx-mod has taken most of this
fork's work on speed, picture and sound into its own 1.0 releases, and this fork has merged nx-mod's up to 1.0.3. Who made what is
in the [README](../README.md#what-it-is-made-of).

The changes to the game are in the folders where they apply. Those to the engine are in
[`patches/rexglue-sdk-nx.patch`](../patches/rexglue-sdk-nx.patch), which the installer applies to nx-mod's
[rexglue-sdk-nx](https://github.com/nx-mod/rexglue-sdk-nx).

"Played" means that it was in a build played on a console. "Not seen yet" means that it was only checked on a computer.

## Installation

| | Original | This fork |
| --- | --- | --- |
| Building | Commands to type, with the tools to install by hand | One file to start on Windows, a Mac or Linux, then a page |
| Your disc | Files to extract and place yourself | The `.iso` is checked before anything else, and its files are taken out for you |
| Copying | By hand | To the SD card or over Wi-Fi, only what changed |
| FAT32 cards | The `.iso` does not fit | The game's files are copied one by one, or the image is split, and the game reads the parts |
| Settings | A text file to edit on the card | A menu in the game (played) |
| Bugs | | A report with the logs and settings, without any file of the game |

## Speed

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
| Graphics programs without the work that changes nothing: values no pixel reads, tests that always pass, multiplications by 1 | 10% fewer instructions a pixel, 9% a vertex, 36% fewer values passed between them, in a frame of the first level | Counted on a PC with the console's compiler. Neither seen nor timed on a console |
| The switches and loop counts the game fixes for a whole draw, written into the graphics programs | 8% fewer instructions a vertex and 4% a pixel on top of the line above, in the same frame | The same |
| Leaves and fences, which the game draws a second time for their light, are only worked out where they show: no longer behind other things, nor in their own holes | In a frame of the first level's jungle, the light is worked out for 0.62 million pixels instead of 1.70, and the pixel programs have 13% fewer instructions to run | Same picture on a PC but for 2 pixels on a leaf's edge. Neither seen nor timed on a console |
| Smaller copies between the graphics chip's pictures: not the rows nobody drew, nor what is painted over right after | 10% fewer pixels to work out in the same frame | Same picture on a PC, to the last bit. Not timed on a console |
| Particle programs run by the processor rewritten: 2.6 to 6 times fewer instructions | Lighter fights | Not timed on a console |
| Those programs compiled ahead, in a third of the code: the draws are short, so most of their time is waiting for that code | Lighter fights | Same results as the interpreter, bit for bit, on a PC. Not timed on a console |
| The Xbox 360's sounds decoded in fewer steps | Less work for the sound threads | Same sound, bit for bit, on 8,483 frames of the game's; a quarter less time on a PC. Not timed on a console |
| The sound's equalizer runs up to three filters in the time of one | Less work for the sound threads | Same sound, bit for bit, on 24 million samples of the game's; on a PC, 3.6 times faster in the menus and up to 1.4 in the level. Not timed on a console |
| The maps are unpacked with 64-bit reads and larger tables | Less work for the loading thread, at the start of a level and as textures arrive | Same bytes on 3,600 blocks of the game's maps; on a PC, 3.6 times faster than the game's loop. Not timed on a console |
| The translated code laid out by what really ran, recorded on a PC in the campaign and in a fight between two players. Your own build does not have it: the recording comes from the game's code, so it is not published | The code that runs often sits together, which the Switch's small instruction cache needs | Not timed on a console |
| Diagnostic files no longer written to the SD card during play | No more hitch every ten seconds | Played |

Measured on a console with the build of 26 December 2026: 27 frames per second on average at 864x480 and 25 at the usual
resolution, against 23 before. What came later has not been measured.

## Picture and sound

| Change | Effect | Checked |
| --- | --- | --- |
| Particles and trails run whatever the size of their program | Muzzle flashes, sparks and bullet trails, missing in the original | Four of the game's programs compared with a reference; not confirmed on a console |
| The graphics chip counts the visible pixels of lights | Light flares no longer show through walls | Not confirmed on a console |
| The level of detail, bias and filter asked for by the game are followed | Reflections blurred where they should be | Machine code checked |
| Textures replaced in place are noticed twice as soon; the page of letters is checked at every frame | No more old or incomplete text | Not seen yet |
| A texture whose first level the game lets go for a while, to save memory, keeps it | No more textures that turn blurred and back | Not seen yet |
| Textures end at their last level that is in memory | The water's ripples without black squares | Not seen yet |
| Late sound is finished instead of dropped, gaps are softened, fewer waits between threads | Less crackling when the game slows down | Simulated, not heard yet |
| The game closes even when one of its threads waits for another that is already gone | Leaving in the middle of a level could keep the game on the screen for good; after 15 seconds at most the program now ends by itself | On a PC: closed 12 times out of 12 in the middle of a level, where the second try stayed open before. Not seen on a console yet |

## Multiplayer (beta)

| Change | Effect | Checked |
| --- | --- | --- |
| System Link between consoles | They find each other on one network, with nothing to set up. Off to begin with | The real game on a computer, never on a console |
| A server for a PC, a Mac or Linux | Consoles in different homes play together | On Linux, with simulated consoles |
| **MATCHMAKING** in the game's main menu finds an open lobby by itself | The Xbox 360's own needed Bungie's servers, which are gone | Two and three real games on a computer, never on a console |

## From nx-mod's 1.0 releases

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

## Finding problems

- **Slowdown log**: when, in which level, what the frame was made of, and the likely cause.
- **Analysis photo**: a picture together with the list of everything that was drawn in it (not tried on a console yet).
- **Report** on the installer's page: gathers the logs from the card or over Wi-Fi into one `.zip`. It stays on your
  computer; you choose who gets it.
