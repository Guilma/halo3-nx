# TODO

From nx-mod 1.0.3, with what differs in this fork. Nothing of nx-mod 1.0 has been played in this fork yet.

## Speed

Runs of 2026-12-31 in the first level, with the Xbox 360's 30 frames/s as the goal:

| Graphics clock | Levels | GPU a frame, heaviest scenes | What limits it |
| --- | --- | --- | --- |
| 307 MHz (handheld) | 10 to 21 frames/s | 64 to 75 ms | GPU |
| 768 MHz (docked) | 15 to 29 frames/s | 35 to 39 ms | CPU, mostly |

1. **The trees (GPU).** In one frame of 55 ms, 26 ms went to three shaders. Two of them are most likely the first level's trees, drawn once in
   each pass: 131 draws, 416,000 vertices, with very short pixel shaders. Their vertex shaders pass on a third less now, and all
   shaders lost the code that changed nothing (docs/deko3d-devlog.md, "Lighter shaders"). The second drawing no longer runs its shader
   where the leaves are hidden or have holes ("Equal depth"). To measure, with `gpu.deko.lighter_shaders` and `gpu.deko.equal_depth` on and off in
   the same place; the log says how many draws use it. Next: skinned meshes (people, vines) get nothing from it, as their position comes from constants
   indexed by a register, and neither does the first drawing, which writes depth and is shaded about twice over.
2. **Memory-exporting shaders (CPU).** 12 to 26 ms a frame in busy scenes, for 70 to 140 draws. This fork's runner halved it.
   `PrefetchExport` loads each program's code ahead, and that code is now a third of what it was (neither measured on the
   console). Next: more of it at once, or on the GPU.
3. **Vertex ranges (CPU).** Looking up and rechecking each draw's ranges: 3.5 to 5 us a draw, 6 to 8 ms a frame (measured in
   this fork).
4. **Copies (GPU)**: 10 to 13 ms a frame at 307 MHz. In a frame of the first level, six are of the whole scene, and the target is
   cleared or drawn over after four of them: those could hand their image over, as whole depth targets do, if target and texture had
   the same size (1200 wide and 1152x640). Two copies a frame between targets on the same EDRAM are gone, and the others there are smaller
   ("Smaller copies"; not measured on the console). The same goes for the 13 small ones of the glow (targets 320 and 80 wide, textures 288x160
   and less): each is a pass of its own with its waits.
5. **Load time.** The loop that unpacks the map files is new (halo3/PORTING.md, 15): 3.6 times faster than the game's on a PC. To time
   a level's loading on the console, where reading the card may be what takes longest.
6. **CPU in fights.** Profile of 2026-12-31 at 1020 MHz: main thread 62 % of a core and waiting for one 31 %, ring 57 %, sound 109 %
   (two mixing threads and the XMA decoder). In the worst fights (11 frames/s) the particles take 34 ms a frame of the ring
   thread, in 170 draws. Since then, faster on a PC and to measure here: the XMA decoder's scalar loops and the Waves equalizer
   (docs/audio-and-video.md).
   - **With and without a profile** (`HALO3_PROFILE`, docs/toolchain.md): the same level with both builds, to know whether it is worth
     keeping. A recording made on the console itself would also cover the renderer, which a PC does not run.
   - **The reverb**, `sub_826C2810`: one sample at a time through a long chain of delays.
   - **The game's state**: the main thread copies its 4 MB at each tick (`sub_821D5888`), twice the processor's second-level cache.
   - `DeferDepthClear` acts now: it refused the 4x surfaces Direct3D clears through. `MatchFirstPass` finds all the trees on a PC; to
     check in a log of a level, "early Z with the stencil already written".

Earlier findings: [halo3/PORTING.md](halo3/PORTING.md#14-frame-rate-in-a-match) (CPU) and
[halo3/RENDERER.md](halo3/RENDERER.md) (GPU).

## Picture and sound

7. **To check on the console** after the last fixes: bullets and muzzle flash (the largest particle programs were never run),
   light flares through walls (occlusion is now counted by the GPU), red faces in cutscenes (uam patch 29; rocks and plants look
   right).
8. **An exporting shader without its texture**: VS `267F070CEF014453` reads texture 21, which is not in guest memory, so it runs
   without it. 60 to 140 draws a frame.
9. **Wrong or missing**: water patches that vanish while turning and stay gone; the fire trail in the opening; the HUD outline
   does not fade out; the gun's outline on one side only.
10. **Loading screen**: a box with wrong colours for about a second.
11. **Thin line** at the bottom and right edges (row 559, column 1119).
12. **Audio static** while loading.
13. **Brightness**: to check in levels, menus and videos, now that the exposure follows the scene and the game's display ramp is
    used (`halo3.game_ramp`). 8_8_8_8_GAMMA targets blend in sRGB.
14. **Texture instructions still ignored**: register gradients and the fetch's own mag, min and anisotropic filters. This fork
    applies `setTexLOD`, the LOD, the bias, the base-level filter and the fetch constant's bias (nx-mod does not).
15. **Textures replaced in place** are noticed up to 16 frames late (`intervalo`, sdk `texturas.cpp`), and up to 8 times that when
    the sampled check misses the change.
16. **From [halo-3-recomp](https://github.com/george0815/halo-3-recomp)** (MIT), to see on the console: a texture whose first level
    the game lets go keeps it (`gpu.deko.keep_whole_textures`; the log says "sigue entera"), and the water's ripples end at the last
    level that is in memory, instead of black squares. Its other fix, a ripple map that changes format at the same address, is not
    needed: each format has an image of its own here.

## For players

17. **All shaders at the first start**, from the player's own files, with a loading bar. Now each is made when it first appears.
    `halo3/tools/halo3_shader_containers.py` now gets all 8,419 out of the maps with their microcode, and the translator
    takes them all; what is missing is the vertex formats and the pairs the game draws with. halo-3-recomp publishes both
    (`assets/shaders`, MIT): all 935 programs of its list come out of the maps exactly, vertex formats included (checked on a PC).
    Still to know: how many interpolators, and which specializations, each one is compiled with here. A console's `cache/` and logs
    after a few levels have them.
18. **Updates**: nx-mod's updater is left out, as it would put nx-mod's program in the place of the one built here.
19. **Multiplayer** ([docs/multiplayer.md](docs/multiplayer.md)): the real game finds its players and plays with them on a computer
    ([tools/pc](tools/pc/README.md)), never run on a console. To see there first: the Switch's own network, a whole game between two
    consoles and what it costs in speed. Later, perhaps: games that start by themselves, with the map and the teams chosen for the players.

## This fork

22. **The automatic resolution with nx-mod 1.0.3**: `UseSentSizes`, `ResolvedWidth` and the resolves rounded to 8 rows follow the
    scale on paper; never run together. To compare on the console: 1152x640, 864x480, automatic.
23. **The windshields** (Warthog): their draws are noted in the log, two pictures a session. The logs of a session are needed.
24. **Windows**: `installer/windows/translator.zip` is the one of engine 538eb9f, without the five fixes of ReXGlue 0.16.1. To
    build again, with `export_compilador` beside it so that the particle programs are compiled ahead there too.

Findings of 2026-12-26, before nx-mod 1.0 (17 minutes of play): 28 to 30 images a second in long stretches of 030 and in
Deadlock; the 1152x640 scene took 39 of the 49 ms of GPU a frame in a level; the main menu's 4x surfaces took 75 ms, and have one
sample a pixel now (`gpu.deko.muestras_4x`); slowest scenes, 150 particle draws a frame of about 8 points each, 25 ms of the
ring thread. The hitch of 0.1 to 0.2 s every ten seconds was the diagnostic prints to the SD card (`gpu.deko.anotar_planos`).

## Code

25. **The section `rexguest` is empty on the Switch** (halo3/PORTING.md, 8): the engine cannot stop one of the game's threads by force there,
    nor turn a fault in the game's code into one of its own exceptions. Giving the functions that section would take away
    GCC's grouping of what runs often; a table of their addresses would do. Meanwhile the program ends by itself 15 s after it was
    asked to close.

20. **Direct3D census**: the ~25 Direct3D functions by address in `default.xex` (XDK 2.0.6132), useful for hooking draws above the
    command ring.
21. **An English pass** over the SDK's Spanish names.
