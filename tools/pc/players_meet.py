#!/usr/bin/env python3
"""Real games and the server on this PC, from MATCHMAKING to a match: tools/pc/README.md.

    players_meet.py <folder of the PC build> <folder of the game's files> [--players 2] [--meet 1]
                    [--delay 0] [--loss 0] [--fight 0] [--keep folder]

All choose MATCHMAKING in the main menu with the controller, and must end up in one lobby. The leader starts the game.
Each player walks, and all games must agree on where everybody is. Then the leader's game is stopped at once, as when a
console is switched off: another must lead, in the match if two are left, in the lobby if only one is.

Nothing here goes to the network but what the games and the server say to each other at 127.0.0.1; System Link also
greets its own network, so run it where there is none: bwrap --dev-bind / / --unshare-net --die-with-parent ...
"""

import argparse
import heapq
import math
import os
import pathlib
import random
import re
import select
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = pathlib.Path(__file__).resolve()
SERVER = HERE.parents[2] / "server" / "halo3_server.py"
NAMES = ("One", "Two", "Three", "Four")


class Failed(Exception):
    pass


class Road(threading.Thread):
    """Between a game and the server, both ways: each datagram takes its time, a little more or less, or gets lost."""

    def __init__(self, port, delay_ms, loss, seed):
        super().__init__(daemon=True)
        self.delay, self.loss, self.chance = delay_ms / 1000, loss / 100, random.Random(seed)
        self.near, self.far = (socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(2))
        self.near.bind(("127.0.0.1", port))
        self.far.connect(("127.0.0.1", 41001))
        self.game, self.waiting, self.number = None, [], 0
        self.start()

    def run(self):
        while True:
            wait = max(0, self.waiting[0][0] - time.monotonic()) if self.waiting else 1
            for s in select.select([self.near, self.far], [], [], wait)[0]:
                try:
                    data, sender = s.recvfrom(2048)
                except OSError:
                    continue  # nobody there yet
                if s is self.near:
                    self.game = sender
                if self.chance.random() >= self.loss:
                    self.number += 1
                    at = time.monotonic() + self.delay * self.chance.uniform(0.8, 1.2)
                    heapq.heappush(self.waiting, (at, self.number, s is self.near, data))
            while self.waiting and self.waiting[0][0] <= time.monotonic():
                _, _, out, data = heapq.heappop(self.waiting)
                try:
                    self.far.send(data) if out else self.near.sendto(data, self.game)
                except OSError:
                    pass


class Game:
    def __init__(self, build, files, folder, name, port, server):
        self.name = name
        self.folder = folder / name
        self.folder.mkdir(parents=True, exist_ok=True)
        self.commands = self.folder / "commands"
        self.commands.write_text("")
        self.read = 0
        self.asked = 0
        settings = {
            "app.config_file": self.folder / "halo3.toml", "app.user_root": self.folder / "user",
            "app.cache_root": self.folder / "cache", "app.log_root": self.folder / "log", "title.game_root": files,
            "hid.drivers": "commands", "log.console": "false", "halo3.system_link": "true", "halo3.link_port": port,
            "halo3.link_server": server, "halo3.player_name": name}
        for old in (self.folder / "log").glob("*.log"):
            old.unlink()
        environment = dict(os.environ, HALO3_COMMANDS=str(self.commands), SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
        self.process = subprocess.Popen(
            [build / "halo3"] + [f"--{k}={v}" for k, v in settings.items()], cwd=self.folder, env=environment,
            stdout=(self.folder / "output").open("w"), stderr=subprocess.STDOUT, preexec_fn=lambda: os.nice(19))

    def say(self, *lines):
        with self.commands.open("a") as f:
            f.write("".join(line + "\n" for line in lines))

    def log(self):
        return "".join(p.read_text(errors="replace") for p in sorted((self.folder / "log").glob("*.log")))

    def wait(self, pattern, seconds):
        """The next line with this pattern, after the last one found."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            text = self.log()
            if found := re.compile(pattern).search(text, self.read):
                self.read = found.end()
                return found
            if self.process.poll() is not None:
                raise Failed(f"{self.name}: the game stopped, code {self.process.returncode}")
            time.sleep(0.2)
        raise Failed(f"{self.name}: no '{pattern}' in {seconds} s")

    def state(self):
        self.say("state")
        words = self.wait(r"\[pc\] state: (.*)", 20)[1].split()
        return {k: int(v) for k, v in zip(words[::2], words[1::2])}

    def until(self, seconds, **wanted):
        end = time.monotonic() + seconds
        while True:
            state = self.state()
            if all(state[k] == v for k, v in wanted.items()):
                return state
            if time.monotonic() > end:
                raise Failed(f"{self.name}: not {wanted} in {seconds} s, but {state}")
            time.sleep(0.5)

    def players(self):
        self.say("players")
        text = self.wait(r"\[pc\] players:(.*)", 20)[1]
        return {name: tuple(map(float, at.split(","))) if at else None
                for name, _, at in re.findall(r" \d+ (\S*) ([0-9A-F]{8})(?:@(\S+))?", text)}


def leader_of(games):
    leads = [g for g in games if g.state()["leads"]]
    if len(leads) != 1:
        raise Failed(f"who leads? {[g.name for g in leads]}")
    return leads[0]


def meet(games, chance, first):
    for game in games:
        # At first, a press only gives the menu its light, on CAMPAIGN. MATCHMAKING is the next line, and lit after a lobby.
        if first:
            game.say("pad DOWN 200", "wait 800", "pad DOWN 200", "wait 800")
        game.say(f"wait {chance.randrange(4000)}", "pad A 120")
    for game in games:
        game.wait(r"\[matchmaking\] looking for a lobby", 30)
    began = time.monotonic()
    for game in games:
        game.until(90, players=len(games), kind=2, network=1)
    return leader_of(games), time.monotonic() - began


def leave(games, leader):
    left = len(games)
    for game in [g for g in games if g is not leader] + [leader]:
        if left > 1:  # it asks whether to leave the others
            game.say("pad B 120", "wait 1800", "pad UP 150", "wait 600", "pad A 120")
            game.until(30, players=1)
        game.say("pad B 120", "wait 1500")
        game.until(30, session=0)
        left -= 1
        if left:
            leader.until(30, players=left)


def near(a, b):
    return math.dist(a, b) < 0.5  # a body at rest: the game itself leaves a few hundredths


def fight(games, seconds, chance):
    """Everybody runs, turns, jumps, shoots and changes weapons at random; then they stop, and must agree."""
    for game in games:
        for _ in range(seconds):
            game.say(f"stick {chance.randint(-60, 60)} {chance.randint(40, 127)} {chance.randint(-90, 90)} {chance.randint(-25, 25)} 700",
                     f"pad {chance.choice(['RT', 'RT', 'RT', 'RT', 'A', 'A+RT', 'B', 'X', 'Y', 'RB', 'LB'])} {chance.choice([100, 300, 600])}")
    time.sleep(seconds)
    end = time.monotonic() + seconds + 60
    for game in games:  # it answers once it has done all that
        game.say("state")
        game.wait(r"\[pc\] state: ", end - time.monotonic())
    while True:  # some may be dead, or in the air
        time.sleep(1)
        seen = [g.players() for g in games]
        if all(at and near(at, seen[0][name]) for s in seen for name, at in s.items() if seen[0][name]) and all(seen[0].values()):
            return
        if time.monotonic() > end:
            raise Failed(f"after the fight they do not agree: {seen}")


def test(games, arguments):
    chance = random.Random(arguments.seed)
    for game in games:
        game.wait(r"\[pc\] the menus run", 120)
        game.say("wait 3000")
    for i in range(arguments.meet):
        if i:
            leave(games, leader)
        leader, seconds = meet(games, chance, i == 0)
        print(f"ok  met {i + 1}: {leader.name} leads, {seconds:.1f} s", flush=True)

    leader.until(60, start=5)  # ready: until then the line that starts the game is off (7, the map still loads for somebody)
    leader.say("pad A 300")  # longer than a slow frame
    for game in games:
        game.until(120, menu=3, players=len(games))
    end = time.monotonic() + 60
    while any(at is None for at in leader.players().values()):
        if time.monotonic() > end:
            raise Failed("a player has no body")
        time.sleep(1)
    print("ok  all are in the match", flush=True)

    for walker in games:
        witness = next(g for g in games if g is not walker)
        before = witness.players()[walker.name]
        walker.say("stick 0 120 0 0 1200", "wait 1500")
        walker.state()
        time.sleep(1.5)
        began = time.monotonic()
        while True:  # a slow game shows where the walker was going until it hears where they stopped
            seen = [g.players() for g in games]
            if any(set(s) != {g.name for g in games} for s in seen):
                raise Failed(f"who is there? {seen}")
            late = time.monotonic() - began
            if all(near(s[n], seen[0][n]) for s in seen for n in s):
                break
            if late > 15:
                raise Failed(f"they do not agree: {seen}")
            time.sleep(0.5)
        if near(before, seen[0][walker.name]):
            raise Failed(f"{walker.name} did not move")
        print(f"ok  {walker.name} walked, and all games say so" + (f", after {late:.1f} s" if late > 1 else ""), flush=True)

    if arguments.fight:
        fight(games, arguments.fight, chance)
        print(f"ok  after {arguments.fight} s of fighting, all agree on where everybody is", flush=True)
        for game in games:
            game.say("quit")
        for game in games:
            if code := game.process.wait(60):
                raise Failed(f"{game.name} ended with {code}")
        return

    leader.process.send_signal(signal.SIGKILL)
    began = time.monotonic()
    others = [g for g in games if g is not leader]
    for game in others:
        game.until(120, menu=2 if len(others) == 1 else 3, players=len(others))
    print(f"ok  {leader.name}'s console was switched off: {leader_of(others).name} leads {time.monotonic() - began:.0f} s later")
    for game in others:
        game.say("quit")
    for game in others:
        if code := game.process.wait(30):
            raise Failed(f"{game.name} ended with {code}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("files", type=pathlib.Path)
    parser.add_argument("--players", type=int, default=2, choices=(2, 3, 4))
    parser.add_argument("--meet", type=int, default=1, help="how often they meet in the lobby")
    parser.add_argument("--delay", type=float, default=0, help="milliseconds from a game to the server")
    parser.add_argument("--loss", type=float, default=0, help="of a hundred datagrams on that way, how many are lost")
    parser.add_argument("--fight", type=int, default=0, help="seconds of fighting; then all close their game, and nobody is switched off")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--keep", type=pathlib.Path, help="the folder for saves and logs, kept")
    arguments = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        folder = (arguments.keep or pathlib.Path(temporary)).resolve()
        folder.mkdir(parents=True, exist_ok=True)
        running = [subprocess.Popen([sys.executable, SERVER], stdout=(folder / "server").open("w"), stderr=subprocess.STDOUT)]
        try:
            games = []
            for i, name in enumerate(NAMES[:arguments.players]):
                server = "127.0.0.1"
                if arguments.delay or arguments.loss:
                    Road(41021 + i, arguments.delay, arguments.loss, arguments.seed + i)
                    server += f":{41021 + i}"
                games.append(Game(arguments.build.resolve(), arguments.files.resolve(), folder, name, 41011 + i, server))
            running += [g.process for g in games]
            test(games, arguments)
            print("everything passed")
            return 0
        except Failed as error:
            print(f"FAILED  {error}")
            return 1
        finally:
            for process in running:
                if process.poll() is None:
                    process.kill()


if __name__ == "__main__":
    sys.exit(main())
