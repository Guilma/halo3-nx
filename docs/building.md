# Building by hand

The installer does all of this for you, on Windows, a Mac or Linux: see the [README](../README.md#how-to-use-it). These are
the same steps, one by one.

You need [devkitPro](https://devkitpro.org/wiki/Getting_Started) (devkitA64, libnx, deko3d), CMake 3.25+, Ninja, Git,
Python 3.10+, a C++ compiler for your PC (Clang 19 or newer; Clang 20 was used; on an x86-64 Linux, lld too), and your own copy of Halo 3.

## 1. Get the sources

```sh
git submodule update --init sdk
git -C sdk apply "$PWD/patches/rexglue-sdk-nx.patch"            # this fork's changes to the engine
python3 sdk/tools/switch_setup.py
git -C sdk submodule update --init --depth 1 thirdparty/sdl3   # the code generator's build needs it
```

## 2. Add the game's code

The port only works with the `default.xex` it was made for: title `4D5307E6`, media ID `699E0227`, 8,929,280 bytes,
SHA-256 starting `9874333512964921`. It is region-free, so any disc whose `default.xex` matches will do.

From your disc into `halo3/assets/game_root/` (ignored by git): `default.xex`, `WaveShell-Xbox.dll`, `WavesLibDLL.dll`,
`waves/L360.dll`, `waves/Q10.dll`. `tools/fase1_extraer.py <iso> -o <folder>` extracts a disc image.

## 3. Translate it to C++

```sh
cmake -S sdk -B sdk/out/linux-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_TOOLS_ONLY=ON
cmake --build sdk/out/linux-arm64 --target rexglue -j2
PYTHON=python3 REXGLUE=$PWD/sdk/out/linux-arm64/rexglue tools/codegen.sh halo3
```

`REXGLUE_TOOLS_ONLY` leaves out the desktop graphics backends (Vulkan, glslang, MoltenVK), which the generator does not
use. On x86-64 add `-DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2` (SSSE3). `rexglue` ends up in
`sdk/out/<platform>/`: `linux-amd64`, `linux-arm64`, `mac-arm64`...

Then the particle programs, which are in the disc's maps (an `.iso` or an extracted game folder):

```sh
tools/particles.sh <iso or game folder>
```

Without this the game works, but its particles take about 1.4 times as long. It should say `8419 distinct containers` and
list nine programs with their operations; `particles.inc` is then about 2.4 MB. Generate it again after
updating: a file made by another version stops the build. `tools/tests/particles_test.sh` checks it against the interpreter.

## 4. Build the NRO

```sh
cmake -S halo3 -B halo3/out/lto -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/switch/cmake/switch-devkitA64.cmake \
  -DREXSDK_DIR=$PWD/sdk -DREXGLUE_PLATFORM_SWITCH=ON -DREXGLUE_SWITCH_DEKO3D=ON \
  -DHALO3_LTO=ON
cmake --build halo3/out/lto -j2
```

`HALO3_LTO` (link-time optimization) makes the game faster and the build slower; it is off by default.

`tools/codegen.sh` also optimizes the generated code (`tools/optimize_generated.py`). To tell whether a fault is in that
step, run it with `OPTIMIZE=0` and build with `-DHALO3_PLAIN_MEMORY=ON`, which needs the unoptimized code.

A build folder only works at the path it was made in: after moving the repository, make a new one.

## 5. Copy it to the SD card

`halo3/out/lto/halo3.nro` and `halo3/halo3.toml`, as the [README](../README.md#copying-by-hand) says (there the program is called
`halo3-nx.nro`).
