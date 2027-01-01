# Tools

Scripts that extract the game, translate it and check the result. The names are in Spanish; each is translated below.

| File | What it does |
|---|---|
| `fase1_extraer.py` ("phase 1: extract") | Extracts an Xbox 360 ISO. `--solo-xex` takes out only `default.xex` |
| `iso_a_ftp.py` ("ISO to FTP") | Copies an ISO's files straight to the console's FTP server. Resumable |
| `fetch_thirdparty.py` | Fetches the SDK's third-party sources |
| `particles.sh` | Compiles the disc's particle programs to C++ (`halo3/generated/particles.inc`) |
| `tests/halo3_config_test.cpp` | Tests of adding new settings to a player's `halo3.toml` |
| `tests/halo3_shader_containers_test.py` | Tests of finding the shaders in a map, on a made-up one |
| `codegen.sh` | Runs the code generator on `halo3/`, then `llamadas_directas.py` and `optimize_generated.py` on the game and on its audio DLLs (`OPTIMIZE=0`: the first, and `guest_memory.py`) |
| `optimize_generated.py` | Optimizes the generated code with an analysis of the whole program: guest registers as locals, arguments and results in ARM registers, single-precision operations in 32 bits, displaced addresses. Same results |
| `llamadas_directas.py` ("direct calls") | Turns calls between recompiled functions without a hook into direct calls |
| `find_gaps.py`, `gap_classify.py`, `pointer_fixpoint.py` | Find functions the code generator missed |
| `lee_antes.py` ("read before") | Lists the non-volatile registers each function reads before writing ([why](../docs/toolchain.md#registers-as-c-locals)) |
| `calientes.py` ("hot ones") | Resolves the samples of `rex_perfil.log` to functions, hottest first |
| `pruebas/halo3_reglas_test.cpp` | Tests of the clocks' rules |
| `pruebas/halo3_menu_test.cpp` | The in-game menu on a PC: driven with a simulated controller and drawn to images. Built with `halo3/src/halo3_menu*.cpp`, ImGui, the SDK's UI and base libraries, spdlog and fmt |
| `pruebas/halo3_link_test.cpp` | Several consoles' networks in one program, and through a running server if its port is given: `link_test 5 41001`. Built with `halo3/src/halo3_link.cpp` and `sdk/src/xam/link_sockets.cpp`, `-std=c++23 -Isdk/include -Isdk/src -DREX_STATIC_MODULES=1` |
| `pruebas/halo3_matchmaking_test.cpp` | Crowds of consoles that choose MATCHMAKING. Built with `halo3/src/halo3_matchmaking.cpp`, `-std=c++23` |
| `tests/equalizer_test.cpp` | The equalizer of the Waves library, rewritten for the Switch's processor, against the plain way: the same bits |
| `tests/unpack_test.cpp` | The loop that unpacks the map files, rewritten, against a plain one, on data packed by zlib |
| `tests/xma_decode.py`, `tests/xma_decode.c` | The sound decoder against another version of itself, on real sounds from your own map files |
| [`pc/`](pc/README.md) | The real game on a PC without a picture, driven by a file of commands: menus, network, saves |
| `../server/tests/test_server.py` | Tests of the multiplayer server: `python3 server/tests/test_server.py` |
| `switch/cmake/` | The CMake toolchain for devkitA64 and libnx |
