#!/usr/bin/env python3
"""Records which paths of the translated code run in play, for the Switch's compiler (HALO3_PROFILE in halo3/CMakeLists.txt).

The Switch's GCC reads the counters of a PC's GCC, if both are the same version: it finds a function by its name and its place
in the sources, and takes its counts if its graph of blocks is the same. So the game without a picture, built with counters,
plays on a PC in place of the console.

  tools/pc/profile_build.py build   halo3/out/pc halo3/out/count     (the PC build of tools/pc/README.md, with its clang)
  cd halo3/out/count && ninja                                        (half an hour; needs the same g++ as devkitA64's)
  ... play with halo3/out/count/halo3: each time it closes, it adds to the counters next to its objects
  tools/pc/profile_build.py collect halo3/out/count halo3/out/profile
  cmake ... -DHALO3_PROFILE=$PWD/halo3/out/profile

The translated code must stay the same between the two. The counters describe the game's code: keep them to yourself.
"""
import os
import re
import shutil
import subprocess
import sys

GROUPS = ("halo3_recompiled", "halo3_L360", "halo3_Q10", "halo3_WaveShell-Xbox", "halo3_WavesLibDLL")
# The Switch's options (REXGLUE_RECOMP_OPTIONS and the toolchain file), but for its processor: the graph must be the same.
FLAGS = ("-march=x86-64-v3 -O3 -DNDEBUG -std=gnu++23 -fasynchronous-unwind-tables -fno-strict-aliasing -ffp-contract=off -g0 -w "
         "-fprofile-generate -fno-profile-values -fprofile-update=single")


def link_command(pc, target):
    """The clang++ command that links `target` in the PC build."""
    out = subprocess.run(["ninja", "-C", pc, "-t", "commands", "-s", target], capture_output=True, text=True, check=True).stdout
    return next(part for part in out.strip().splitlines()[-1].split(" && ") if "clang++" in part)


def build(pc, to):
    pc, to = os.path.abspath(pc), os.path.abspath(to)
    with open(f"{pc}/build.ninja", encoding="utf-8") as f:
        text = f.read()
    rules = ["rule cc\n  command = g++ $flags $defines $includes -c $in -o $out\n  description = $out\n",
             "rule run\n  command = $cmd\n  description = $out\n"]
    objects = []
    for obj, group, source, body in re.findall(
            r"^build (CMakeFiles/([^/]+)\.dir/generated/\S+\.cpp\.o): \S+ (\S+)[^\n]*\n((?:  .*\n)+)", text, re.M):
        if group not in GROUPS:
            continue
        v = dict(re.findall(r"^  (\w+) = (.*)$", body, re.M))
        header = f"{pc}/CMakeFiles/{group}.dir/cmake_pch.hxx"
        flags = FLAGS + (" -fPIE -mcmodel=medium" if group == "halo3_recompiled" else " -fPIC")
        if os.path.exists(header):
            flags += f" -include {header}"
        rules.append(f"build {to}/{obj}: cc {os.path.normpath(os.path.join(pc, source))}\n  flags = {flags}\n"
                     f"  defines = {v.get('DEFINES', '')}\n  includes = {v.get('INCLUDES', '')}\n")
        objects.append(obj)
    gcov = subprocess.run(["g++", "-print-file-name=libgcov.a"], capture_output=True, text=True, check=True).stdout.strip()
    for target in [f"lib{group}.so" for group in GROUPS[1:]] + ["halo3"]:
        command = link_command(pc, target)
        used = [o for o in objects if re.search(rf"(?<!\S){re.escape(o)}(?!\S)", command)]
        for o in used:
            command = re.sub(rf"(?<!\S){re.escape(o)}(?!\S)", f"{to}/{o}", command)
        command = re.sub(r"(?<!\S)-o \S+", f"-o {to}/{target}", command, count=1)
        command = re.sub(r"--dependency-file=\S+?(?=[,\s])", f"--dependency-file={to}/{target}.d", command)
        command = command.replace("$", "$$")  # for Ninja
        rules.append(f"build {to}/{target}: run {' '.join(f'{to}/{o}' for o in used)} {pc}/{target}\n"
                     f"  cmd = cd {pc} && {command} {gcov}\n")
    os.makedirs(to, exist_ok=True)
    with open(f"{to}/build.ninja", "w", encoding="utf-8") as f:
        f.write("\n".join(rules))
    for name in os.listdir(pc):  # the engine's libraries, which do not count
        if name.startswith("librex") and not os.path.lexists(f"{to}/{name}"):
            os.symlink(f"{pc}/{name}", f"{to}/{name}")
    print(f"{len(objects)} files to compile in {to}")


def collect(counted, to):
    counted = os.path.abspath(counted)
    os.makedirs(to, exist_ok=True)
    for name in os.listdir(to):
        if name.endswith(".gcda"):
            os.remove(os.path.join(to, name))
    n = 0
    for folder, _, names in os.walk(f"{counted}/CMakeFiles"):
        for name in names:
            if name.endswith(".gcda"):  # the name GCC looks for: the object's path in its build folder, with # for /
                path = os.path.relpath(os.path.join(folder, name), counted)
                shutil.copy(os.path.join(folder, name), os.path.join(to, path.replace("/", "#")))
                n += 1
    print(f"{n} files of counters in {to}")
    return 0 if n else 1


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("build", "collect"):
        sys.exit(__doc__)
    sys.exit({"build": build, "collect": collect}[sys.argv[1]](sys.argv[2], sys.argv[3]))
