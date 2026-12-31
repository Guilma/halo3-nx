# TODO

1. **Frame rate in levels and the main menu.** To measure on the console: the faster CPU run of memory-exporting shaders
   (1.6 to 1.9 times on a phone; it took up to 21 ms a frame) and the vertices read by the GPU's vertex fetch. Earlier findings:
   [halo3/PORTING.md](halo3/PORTING.md#14-frame-rate-in-a-match) (CPU) and [halo3/RENDERER.md](halo3/RENDERER.md) (GPU).
   Since the run of 2026-12-26 (GPU 49 ms a frame in a level, 39 of them the 1152x640 scene): the scene can be drawn smaller
   (`gpu.deko.escena_octavos`, off by default, never run on the console), and the background shader compiler no longer
   holds the process's malloc lock and is 2.7 to 4 times faster (uam patch 28), as it was still catching up after six
   minutes of play.
   Second run of 2026-12-26 (17 minutes): 28 to 30 images a second in long stretches of 030 and in Deadlock. The hitch of
   0.1 to 0.2 s every ten seconds was the diagnostic prints to the SD card, now off (`gpu.deko.anotar_planos`). The main
   menu took 75 ms of GPU: its 4x surfaces now have one sample a pixel (`gpu.deko.muestras_4x`), not yet run on the
   console. Slowest scenes: 150 particle draws a frame of about 8 points each, 25 ms of the ring thread. The runner of the
   exporting shaders is rewritten: 4, 8 or 16 lanes by the size of the draw, constants indexed by an address register read
   once when all lanes agree, fetches decoded ahead, exports checked against their stream all at once. 2.6 times fewer
   instructions for 16 points, 4.5 to 6 for 8 or fewer, the same results bit for bit; not yet timed on the console. Next
   on that thread: looking up and rechecking each draw's vertex ranges (3.5 to 5 us a draw, 6 to 8 ms a frame).
   Then, for every draw (all to time on the console): the lines of a recheck are asked for ahead, and what has not changed
   in 256 checks is looked at by its ends every other frame; a shader the game loads again (it does for nearly every
   draw) is known by its address and eight of its words instead of being swapped, compared and hashed whole; registers
   written again as they were, booleans already bound and the stage timers (one draw in 16 now) cost next to nothing.
2. **Structured loops in vertex shaders** (`halo3.bucles_estructurados_etapas`, now on): the GPU fault is fixed in uam
   (patch 27), not yet run on the console.
3. **Memory export on the CPU**: the particle and contrail spawns and updates (1650 to 2244 words) were never run without
   the shader pack, as their translation leaves the exports out and the CPU path looked for them there; and only the
   first 8 stream constants were accepted (the largest update has 11). Both fixed, checked against Xenia's interpreter
   with the four real shaders; not yet run on the console. About 200,000 instructions for a draw of 16 points.
4. **Audio static** while loading.
5. **Load time.**
6. **Direct3D census**: the ~25 Direct3D functions by address in `default.xex` (XDK 2.0.6132), useful for hooking draws
   above the command ring.
7. **Texture instructions still ignored**: register gradients and the fetch's own mag, min and anisotropic filters
   (`setTexLOD`, the LOD, the bias and the base-level filter are applied now, and the fetch constant's bias).
8. **Loading screen**: a box with wrong colours for about a second.
9. **Thin line** at the bottom and right edges (row 559, column 1119).
10. **Wrong or missing**: muzzle flash and bullets; water patches that vanish while turning and stay gone; the fire trail
    in the opening; the HUD outline does not fade out; the gun's outline on one side only. Light flares show through walls:
    occlusion queries are now counted by the GPU (`gpu.deko.contar_oclusion`), to check on the console.
11. **SDK**: first console run on ReXGlue v0.16; networking for system link; an English pass over the Spanish names.
12. **Gamma curve**: gamma textures now get the Xenos's piecewise-linear curve as they load (`GammaDelXenos`, sdk
    `texturas.cpp`), which is brighter than sRGB in the dark. To check on the console. Still open: the display ramp the game
    loads is skipped (`halo3.game_ramp`), and 8_8_8_8_GAMMA targets blend in sRGB.
13. **From halo-3-recomp** (https://github.com/george0815/halo-3-recomp, MIT), to check here: textures the game demotes to
    mip 1 keep their full size.
14. **Textures replaced in place** are noticed up to 16 frames late (`intervalo`, sdk `texturas.cpp`), and up to 8 times
    that when the sampled check misses the change, as nfsmw-nx found with its maps.
