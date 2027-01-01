#!/usr/bin/env python3
"""The multiplayer server's tests: python3 server/tests/test_server.py

The relay's rules with a pretend clock, then the real program on this computer alone (127.0.0.1). No game files; nothing
leaves the computer. A few seconds."""
import contextlib
import io
import os
import signal
import socket
import struct
import subprocess
import sys
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT))
import halo3_server  # noqa: E402
import relay  # noqa: E402

ALL = relay.EVERYONE
BUILD, RATE = 0xE96D1EE7, 30


def ip(i):
    return 0x0A010000 | i


def game(source, to=ALL, body=b"x" * 50, flags=0, build=BUILD, rate=RATE):
    return relay.HEADER.pack(b"H3SL", 1, flags, rate, build, source, to, 1001, 1001) + body


def hello(source, build=BUILD):
    return b"H3SC" + struct.pack(">BBHII", 1, 1, RATE, build, source)


def pong(source, ping):
    return b"H3SC" + struct.pack(">BBI", 1, 3, source) + ping[10:18]


def relayed(data, yes=True):
    return relay.Relay.marked(data, yes)


class Rules(unittest.TestCase):
    def setUp(self):
        self.out, self.said, self.now = [], [], 100.0
        self.relay = relay.Relay(lambda d, a: self.out.append((d, a)), limit=5, say=self.said.append)

    def heard(self, data, addr):
        self.out.clear()
        self.relay.heard(data, addr, self.now)
        return list(self.out)

    def games(self, data, addr):
        return [x for x in self.heard(data, addr) if x[0][:4] == b"H3SL"]

    def join(self, i, addr=None, build=BUILD):
        addr = addr or ("198.51.100.%d" % i, 41001)
        asked = self.heard(hello(ip(i), build), addr)
        self.assertEqual(len(asked), 1)
        self.assertEqual((asked[0][0][:6], asked[0][1], len(asked[0][0])), (b"H3SC\1\2", addr, 18))
        self.heard(pong(ip(i), asked[0][0]), addr)
        return addr

    def pc(self, i):
        """The PC version: no hello, no answer to a ping; a search to everyone once a second."""
        addr = ("203.0.113.%d" % i, 41001)
        self.heard(game(ip(i)), addr)
        return addr

    def test_everyone_or_one(self):
        a, b, c = self.join(1), self.join(2), self.join(3)
        g = game(ip(1))
        self.assertEqual(sorted(self.heard(g, a)), sorted([(relayed(g), b), (relayed(g), c)]))
        g = game(ip(1), ip(3), flags=1)
        self.assertEqual(self.heard(g, a), [(relayed(g), c)])
        self.assertEqual(relayed(g)[5], 3)                              # the secure mark stays
        self.assertEqual(self.heard(game(ip(1), ip(9)), a), [])         # nobody has that address
        self.assertEqual(self.heard(game(ip(1), ip(1)), a), [])

    def test_the_same_words_twice(self):
        a, b = self.join(1), self.join(2)
        g = game(ip(1))
        self.assertEqual((len(self.heard(g, a)), len(self.heard(g, a))), (1, 0))
        self.now += 1
        self.assertEqual(len(self.heard(g, a)), 1)

    def test_nothing_before_the_answer(self):
        a = self.join(1)
        victim = ("192.0.2.9", 41001)
        got = self.heard(hello(ip(7)), victim)                          # somebody else's address on it
        self.assertEqual([d[:6] for d, _ in got], [b"H3SC\1\2"])
        self.assertEqual(self.heard(hello(ip(7)), victim), [])          # one question a second at most
        self.heard(pong(ip(7), b"H3SC\1\2xxxxguessing"), victim)
        self.assertEqual(self.heard(game(ip(1)), a), [])
        self.assertNotIn(victim, self.relay.players)
        for _ in range(12):
            self.now += 1
            self.relay.tick(self.now)
        self.assertNotIn(victim, self.relay.waiting)

    def test_little_for_who_has_not_shown(self):
        """Somebody writes a victim's address on searches: what the victim gets stays small."""
        hosts = [self.join(i) for i in range(1, 5)]
        victim, got, put = ("192.0.2.9", 41001), 0, 0
        for second in range(20):
            self.now += 1
            for n in range(200):
                self.now += .001
                search = game(ip(99), body=b"%d.%d" % (second, n))
                put += len(search) + 28
                self.heard(search, victim)
                got += sum(len(d) + 28 for d, to in self.out if to == victim)
                for i, h in enumerate(hosts):                           # and every host answers with a large datagram
                    got += sum(len(d) + 28 for d, to in self.heard(game(ip(i + 1), ip(99), b"z" * 1400), h) if to == victim)
        self.assertLessEqual(got, relay.TIMES * put)
        self.assertLessEqual(got / 24, relay.UNSHOWN * 1.1)
        self.assertFalse(self.relay.players[victim].shown)

    def test_the_pc_version(self):
        """It finds a game within a few searches, and has all of it once it talks to the host."""
        host = self.join(1)
        pc = self.pc(2)
        for searches in range(1, 6):
            self.now += 1
            self.relay.tick(self.now)
            self.assertEqual(len(self.games(game(ip(2)), pc)), 1)       # the host hears it
            if self.games(game(ip(1), ip(2), b"a game" * 200), host):
                break
        self.assertLessEqual(searches, 3)
        self.assertFalse(self.relay.players[pc].shown)
        join = game(ip(2), ip(1), b"join", flags=1)
        self.assertEqual(self.games(join, pc), [(relayed(join), host)])
        self.assertTrue(self.relay.players[pc].shown)
        for n in range(300):
            self.now += .002
            self.assertEqual(len(self.games(game(ip(1), ip(2), b"%d" % n + b"s" * 1300), host)), 1)
        self.assertEqual(len(self.said), 2)

    def test_two_pcs(self):
        """Neither answers pings: each has only heard of the other from us."""
        a, b = self.pc(1), self.pc(2)
        for _ in range(4):
            self.now += 1
            self.games(game(ip(1)), a)
            self.games(game(ip(2)), b)
        self.games(game(ip(1), ip(2)), a)
        self.games(game(ip(2), ip(1)), b)
        self.assertTrue(self.relay.players[a].shown and self.relay.players[b].shown)

    def test_a_stranger_who_guesses(self):
        self.join(1)
        pc = self.pc(2)
        self.games(game(ip(2), ip(1)), pc)                              # it has not heard of 1 from us
        self.assertFalse(self.relay.players[pc].shown)

    def test_rubbish(self):
        a, b = self.join(1), self.join(2)
        good = game(ip(1))
        for d in (b"", b"H3SL", good[:23], b"H3SL\2" + good[5:], b"H3SC\1\1", hello(ip(1)) + b"!", b"GET / HTTP/1.1\r\n\r\n",
                  os.urandom(300), good + b"\0" * 1500, game(0x0B000001), game(0x0A0000FF), game(0x0A000000), game(ip(1), 5),
                  game(ip(1), 0x0A0000FF), b"H3SC\1\2" + b"x" * 12, b"H3SC\1\3" + b"x" * 12, hello(0), b"H3SC\1\4" + b"x" * 12):
            self.assertEqual(self.heard(d, a), [], d[:8])
        self.assertEqual(len(self.relay.players), 2)
        self.assertEqual(len(self.games(good, a)), 1)

    def test_versions_do_not_mix(self):
        a, b = self.join(1), self.join(2, build=7)
        self.assertEqual(self.games(game(ip(1)), a), [])
        self.assertEqual(self.games(game(ip(2), ip(1), build=7), b), [])
        self.assertIn("same version", self.said[-1])
        self.now += 6
        self.out.clear()
        self.relay.tick(self.now)
        self.assertEqual([d[6:8] for d, _ in self.out], [b"\1\1", b"\1\1"])  # one of its own, one of the others

    def test_full(self):
        for i in range(1, 6):
            self.join(i)
        self.assertEqual(self.heard(hello(ip(6)), ("198.51.100.6", 1)), [])
        self.assertEqual(self.heard(game(ip(6)), ("198.51.100.6", 1)), [])
        self.relay.limit = 100
        for i in range(2000):                                           # a flood of newcomers takes no memory
            self.heard(hello(ip(7)), ("10.1.%d.%d" % (i >> 8, i & 255), 2))
        self.assertLessEqual(len(self.relay.waiting), relay.WAITING)

    def test_leaves_and_comes_back(self):
        a, b = self.join(1), self.join(2)
        for _ in range(relay.QUIET + 2):
            self.now += 1
            self.heard(hello(ip(1)), a)
            self.relay.tick(self.now)
        self.assertEqual(list(self.relay.players), [a])
        self.assertIn("left", self.said[-1])
        self.assertEqual(self.heard(game(ip(1), ip(2)), a), [])
        self.join(2, b)
        self.assertEqual(len(self.relay.players), 2)

    def test_a_game_started_again(self):
        """The same console and port, with a new address in the game."""
        a, b = self.join(1), self.join(2)
        self.join(3, a)
        self.assertEqual(len(self.relay.players), 2)
        g = game(ip(2), ip(3))
        self.assertEqual(self.games(g, b), [(relayed(g), a)])
        self.assertEqual(self.games(game(ip(2), ip(1)), b), [])

    def test_moves(self):
        """A router that changes the player's port in the middle: the same player, somewhere else."""
        a, b = self.join(1), self.join(2)
        self.now += relay.FRESH + 1
        new = self.join(1, ("198.51.100.1", 50000))
        self.assertEqual(set(self.relay.players), {b, new})
        g = game(ip(2), ip(1))
        self.assertEqual(self.games(g, b), [(relayed(g), new)])

    def test_nobody_takes_an_address_in_use(self):
        a, b = self.join(1), self.join(2)
        thief = ("192.0.2.66", 1)
        asked = self.heard(hello(ip(1)), thief)
        self.heard(pong(ip(1), asked[0][0]), thief)
        self.assertEqual(self.games(game(ip(1)), thief), [])
        g = game(ip(2), ip(1))
        self.assertEqual(self.games(g, b), [(relayed(g), a)])

    def test_behind_another(self):
        """Only the host knows the server; its neighbour's datagrams come and go through it, unmarked on the way back."""
        host, far = self.join(1), self.join(2)
        g = relayed(game(ip(3), ip(2)))                                 # passed on by the host
        self.assertEqual(self.games(g, host), [(g, far)])
        back = game(ip(2), ip(3))
        self.assertEqual(self.games(back, far), [(back, host)])
        self.assertEqual(self.games(back, host), [])                    # never back to where it came from

    def test_ping(self):
        a = self.join(1)
        self.now += 6
        self.out.clear()
        self.relay.tick(self.now)
        ping = self.out[0][0]
        self.now += .05
        self.relay.heard(pong(ip(1), ping), a, self.now)
        self.assertAlmostEqual(self.relay.players[a].ms, 12.5, places=1)
        self.now += 6
        self.out.clear()
        self.relay.tick(self.now)
        self.assertEqual(self.out[0][0][6:10], bytes((1, 0, 0, 12)))

    def test_too_much(self):
        a, b = self.join(1), self.join(2)
        sent = sum(len(self.heard(game(ip(1), ip(2)), a)) for _ in range(relay.RATE * 2))
        self.assertLessEqual(sent, relay.RATE)
        self.now += 1
        self.assertEqual(len(self.heard(game(ip(1), ip(2)), a)), 1)

    def test_rubbish_from_everywhere(self):
        """Random datagrams that look right, from a few addresses: no exception, and the tables stay small."""
        import random
        r = random.Random(3)
        addrs = [("198.51.100.%d" % i, 41001) for i in range(8)]
        for n in range(20000):
            self.now += r.random() * .1
            kind = r.randrange(6)
            d = (game(ip(r.randrange(300)), r.choice((ALL, ip(r.randrange(300)))), os.urandom(r.randrange(60)), r.randrange(4))
                 if kind < 3 else hello(ip(r.randrange(300))) if kind == 3
                 else b"H3SC\1\3" + os.urandom(12) if kind == 4 else os.urandom(r.randrange(80)))
            addr = r.choice(addrs)
            self.out.clear()
            self.relay.heard(d, addr, self.now)
            for out, to in list(self.out):
                if out[:6] == b"H3SC\1\2" and r.random() < .5:
                    self.relay.heard(pong(ip(r.randrange(300)), out), to, self.now)
            if n % 50 == 0:
                self.relay.tick(self.now)
        self.assertLessEqual(len(self.relay.players), 5)
        self.assertLessEqual(len(self.relay.where), 5 * relay.BEHIND)


class Console:
    """A game, as halo3_link.cpp behaves towards a server."""

    def __init__(self, i, port):
        self.ip, self.to = ip(i), ("127.0.0.1", port)
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.bind(("127.0.0.1", 0))
        self.s.settimeout(.2)

    def hello(self):
        self.s.sendto(hello(self.ip), self.to)

    def send(self, to, body):
        self.s.sendto(game(self.ip, to, body), self.to)

    def recv(self, wait=2.0):
        end = time.monotonic() + wait
        while time.monotonic() < end:
            try:
                d, a = self.s.recvfrom(2048)
            except socket.timeout:
                continue
            if d[:6] == b"H3SC\1\2":
                self.s.sendto(pong(self.ip, d), a)
            elif d[:4] == b"H3SL":
                return d[24:]
        return None


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Program(unittest.TestCase):
    """The program itself, as the launchers start it."""

    def start(self, command=None):
        self.port = free_port()
        command = command or [sys.executable, "-I", str(ROOT / "halo3_server.py")]
        p = subprocess.Popen(command + ["--bind", "127.0.0.1", "--port", str(self.port)], stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.lines = []
        self.reader = threading.Thread(target=lambda: self.lines.extend(iter(p.stdout.readline, "")), daemon=True)
        self.reader.start()
        self.addCleanup(lambda: (p.poll() is None and p.kill(), p.wait(), self.reader.join(2), p.stdout.close()))
        self.assertTrue(self.until("running"), self.lines)
        return p

    def until(self, text, wait=5):
        end = time.monotonic() + wait
        while time.monotonic() < end:
            if any(text in s for s in list(self.lines)):
                return True
            time.sleep(.02)
        return False

    def test_a_game_through_it(self):
        p = self.start()
        a, b = Console(1, self.port), Console(2, self.port)
        self.addCleanup(a.s.close)
        self.addCleanup(b.s.close)
        for c in (a, b):
            c.hello()
            c.recv(.3)
        self.assertTrue(self.until("Players here: 2"), self.lines)
        a.send(ALL, b"who has a game?")
        self.assertEqual(b.recv(), b"who has a game?")
        b.send(a.ip, b"I do")
        self.assertEqual(a.recv(), b"I do")
        for i in range(300):
            a.send(b.ip, b"%04d" % i + b"z" * 1400)
            self.assertEqual(b.recv()[:4], b"%04d" % i)
        p.send_signal(signal.SIGINT)
        self.assertEqual(p.wait(5), 0)
        self.assertTrue(self.until("Stopped."))
        self.assertFalse([s for s in self.lines if "127.0.0.1:" in s or "Traceback" in s], self.lines)

    @unittest.skipUnless(sys.platform.startswith("linux"), "the Linux launcher")
    def test_stopped_as_a_service(self):
        p = self.start(["bash", str(ROOT.parent / "halo3-nx server for Linux.sh")])
        p.send_signal(signal.SIGTERM)
        self.assertEqual(p.wait(5), 0)
        self.assertTrue(self.until("Stopped."))

    def test_port_taken(self):
        port = free_port()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.bind(("127.0.0.1", port))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(halo3_server.main(["--bind", "127.0.0.1", "--port", str(port)]), 1)
            self.assertIn("is taken", out.getvalue())


if __name__ == "__main__":
    unittest.main()
