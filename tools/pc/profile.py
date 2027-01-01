#!/usr/bin/env python3
"""Reads what the command `profile` of the PC bench wrote: each thread's share of a core, and its heaviest functions.

    profile.py <file> [--top 25] [--thread text] [--all]
"""
import argparse
import bisect
import collections
import re
import subprocess


def symbols(path, cache={}):
    if path not in cache:
        table = []
        for extra in ([], ["-D"]):
            text = subprocess.run(["nm", "-C", "--defined-only", *extra, path], capture_output=True, text=True).stdout
            table += [(int(a, 16), n) for a, k, n in re.findall(r"^([0-9a-f]+) (\w) (.*)$", text, re.M) if k in "tTwWiu"]
        cache[path] = sorted(set(table))
    return cache[path]


def name_of(path, offset):
    short = path.rsplit("/", 1)[-1]
    table = symbols(path) if path != "?" else []
    i = bisect.bisect_right(table, (offset, "\x7f")) - 1
    return f"{table[i][1][:90]}" if i >= 0 else f"{short}+{offset:x}"


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("file")
    p.add_argument("--top", type=int, default=25)
    p.add_argument("--thread", default="")
    p.add_argument("--all", action="store_true", help="all threads together")
    a = p.parse_args()
    lines = open(a.file).read().splitlines()
    seconds, frames = float(lines[0].split()[1]), int(lines[0].split()[3])
    threads = collections.defaultdict(collections.Counter)
    for line in lines[1:]:
        count, thread, path, offset, caller, caller_offset, game, game_offset = line.split("\t")
        if a.thread.lower() in thread.lower():
            place = name_of(path, int(offset, 16))
            if caller != "?":  # the system's library: its nearest name says little
                place = f"{path.rsplit('/', 1)[-1]}:{place.split('@')[0]}  <- {name_of(caller, int(caller_offset, 16))[:50]}"
            if game != "?":
                place = f"{place[:80]}  <= {name_of(game, int(game_offset, 16))[:40]}"
            threads["all" if a.all else thread][place] += int(count)
    total = sum(sum(c.values()) for c in threads.values())
    print(f"{seconds:.1f} s, {frames / seconds:.1f} frames a second, {total} samples")
    for thread, functions in sorted(threads.items(), key=lambda t: -sum(t[1].values())):
        n = sum(functions.values())
        if n * 50 < total:
            continue
        print(f"\n{thread}: {100 * n / total:.1f} % of the work")
        for function, count in functions.most_common(a.top):
            print(f"  {100 * count / n:5.1f} %  {function}")


if __name__ == "__main__":
    main()
