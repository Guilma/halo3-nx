"""The meeting point of Halo 3's System Link games: what one console sends, the others receive.

Each datagram of a game travels in one of ours (halo3/src/halo3_link.h says how), with the sender's and the receiver's
address on a network that only exists between the players, 10.x.y.z. This program is the switch those cables would go
to: what is for everyone goes to everyone, what is for one console to that console. It never looks inside, keeps
nothing and needs no file of the game. Whoever creates the game hosts it.

Nobody is sent more than they sent before they have shown that they are where they say. Without that, anyone could write
somebody else's address on a datagram and have the games' traffic sent there. Our consoles answer a ping with a number only
they were sent. The PC version (halo-3-recomp) knows no pings: it gets a little, and the rest once it talks to a console
it can only have heard of from us.
"""
import os
import select
import socket
import struct
import time

PORT = 41001
GAME, CONTROL = b"H3SL", b"H3SC"
VERSION, HELLO, PING, PONG = 1, 1, 2, 3
RELAYED = 2
HEADER = struct.Struct(">4sBBHIIIHH")       # magic, version, flags, rate, build, from, to, from port, to port
EVERYONE = 0xFFFFFFFF
MAX_DATAGRAM = HEADER.size + 1500
QUIET = 60          # seconds without a word: gone
PING_EVERY = 5
WAITING = 256       # newcomers at once
BEHIND = 16         # consoles behind one address
RATE = 3000         # datagrams a second from one address; a host of 16 sends under 1000
FRESH = 5           # seconds: a console heard at one address is not moved to another
TIMES = 10          # bytes for each byte an address has sent, before it has shown where it is...
UNSHOWN = 64 << 10  # ...and bytes a second for all of those together
OVERHEAD = 28       # of each datagram, on the wire


def is_console(ip):
    return ip >> 24 == 10 and ip & 255 not in (0, 255)


class Player:
    """One address on the real network: a console, sometimes with others behind it."""

    def __init__(self, addr, ip, group, now):
        self.addr, self.ip, self.group, self.last = addr, ip, group, now
        self.behind = []                    # the consoles there, the first one's own included
        self.shown = False                  # it is where it says
        self.credit = 0
        self.told = set()                   # consoles it has heard of from us, until it is shown
        self.said = (None, now)             # the last thing it called to everyone
        self.ping = None                    # (number, when), not answered yet
        self.pinged = now
        self.ms = None
        self.room, self.room_at = float(RATE), now

    def name(self):
        """Two bytes of its address in the game; never its network address."""
        return "%04X" % (self.ip & 0xFFFF)


class Relay:
    """The rules, apart from the socket: send(data, addr) is given, and so is the time."""

    def __init__(self, send, limit=32, say=print):
        self.send, self.limit, self.say = send, limit, say
        self.players, self.waiting = {}, {}         # by address
        self.where = {}                             # a console's address in the game -> [player, when, directly]
        self.forwarded = self.dropped = 0
        self.unshown, self.unshown_at = float(UNSHOWN), None

    # ---- what arrives

    def heard(self, data, addr, now):
        if len(data) >= 6 and data[4] == VERSION:
            if data[:4] == GAME and HEADER.size <= len(data) <= MAX_DATAGRAM:
                return self.game(data, addr, now)
            if data[:4] == CONTROL and data[5] == HELLO and len(data) == 16:
                return self.hello(data, addr, now)
            if data[:4] == CONTROL and data[5] == PONG and len(data) == 18:
                return self.pong(data, addr, now)
        self.dropped += 1

    def hello(self, data, addr, now):
        rate, build, ip = struct.unpack(">HII", data[6:16])
        if not is_console(ip):
            self.dropped += 1
            return
        player = self.players.get(addr)
        if player is None or not player.shown or player.ip != ip:
            return self.ask(addr, ip, (build, rate), now)
        if self.take(player, now):
            player.last, player.group = now, (build, rate)
            self.learn(ip, player, True, now)

    def ask(self, addr, ip, group, now):
        """Are you there? Not more than once a second."""
        asked = self.waiting.get(addr)
        if asked and now - asked[1] < 1 or len(self.players) >= self.limit and addr not in self.players:
            return
        if asked is None and len(self.waiting) >= WAITING:
            for old in [a for a, w in self.waiting.items() if now - w[2] > 10]:
                del self.waiting[old]
            if len(self.waiting) >= WAITING:
                return
        number, first = (asked[0], asked[2]) if asked else (os.urandom(8), now)
        self.waiting[addr] = (number, now, first, ip, group)
        self.send(self.pinging(None, number), addr)

    def pong(self, data, addr, now):
        number, asked, player = data[10:18], self.waiting.get(addr), self.players.get(addr)
        if asked and asked[0] == number:
            del self.waiting[addr]
            ip, group = asked[3:]
            if player is None or player.ip != ip:
                if player is not None:
                    self.forget(player)             # the game was started again, from the same address
                known = self.where.get(ip)
                if len(self.players) >= self.limit or known and known[2] and now - known[1] < FRESH:
                    return                          # one console heard twice: the first way stays
                player = self.add(addr, ip, group, now)
                again = known and known[2]          # the same console, now at another address
                if again and known[0].addr in self.players and not known[0].behind:
                    del self.players[known[0].addr]
            else:
                again = player.shown
            player.shown, player.ms, player.last = True, (now - asked[1]) * 1000, now
            player.told.clear()
            if not again:
                self.welcome(player)
        elif player and player.ping and player.ping[0] == number:
            ms = (now - player.ping[1]) * 1000
            player.ms = ms if player.ms is None else (player.ms * 3 + ms) / 4
            player.ping, player.last = None, now

    def game(self, data, addr, now):
        _, _, flags, rate, build, ip, to, _, _ = HEADER.unpack_from(data)
        if not is_console(ip) or to != EVERYONE and not is_console(to):
            self.dropped += 1
            return
        player, group = self.players.get(addr), (build, rate)
        if player is None:
            if flags & RELAYED or len(self.players) >= self.limit or self.held(ip, None, now):
                self.dropped += 1
                return
            player = self.add(addr, ip, group, now)
        if not player.shown:
            player.credit = min(player.credit + TIMES * (len(data) + OVERHEAD), UNSHOWN)
            self.ask(addr, player.ip, group, now)           # one of ours answers
        if not self.take(player, now) or not self.learn(ip, player, not flags & RELAYED, now):
            self.dropped += 1
            return
        player.last, player.group = now, group
        if to == EVERYONE:
            # At home a console calls everyone and then us, so the same words come twice.
            said, player.said = player.said, (hash(data), now)
            if said[0] == player.said[0] and now - said[1] < .1:
                return
            out = self.marked(data, True)
            for other in list(self.players.values()):
                if other is not player and other.group == group:
                    self.give(out, other, ip, now)
            return
        there = self.where.get(to)
        if there is None or there[0] is player or there[0].group != group:
            return
        if not player.shown and to in player.told:
            player.shown = True                     # it heard of that console from us, so it is where it says
            player.told.clear()
            self.welcome(player)
        # Marked as relayed, a console keeps it. One that has the other behind it has to pass it on: not marked.
        self.give(self.marked(data, there[2]), there[0], ip, now)

    # ---- who is where

    def add(self, addr, ip, group, now):
        player = self.players[addr] = Player(addr, ip, group, now)
        self.learn(ip, player, True, now)
        return player

    def held(self, ip, player, now):
        known = self.where.get(ip)
        return known and known[0] is not player and known[2] and now - known[1] < FRESH

    def learn(self, ip, player, directly, now):
        """Where that console is. False: another address has it."""
        known = self.where.get(ip)
        if known and known[0] is player:
            if directly or not known[2]:
                known[1], known[2] = now, directly
            return True
        if self.held(ip, player, now):
            return not directly                     # passed on by a console that plays with both: fine, but not there
        if ip not in player.behind and len(player.behind) >= BEHIND:
            return False
        if known and ip in known[0].behind:
            known[0].behind.remove(ip)
        player.behind.append(ip)
        self.where[ip] = [player, now, directly]
        return True

    def forget(self, player):
        self.players.pop(player.addr, None)
        for ip in player.behind:
            if self.where.get(ip, (None,))[0] is player:
                del self.where[ip]

    def welcome(self, player):
        same = sum(p.shown and p.group == player.group for p in self.players.values())
        others = sum(p.shown and p.group != player.group for p in self.players.values())
        self.say("+ player %s is here%s. Players here: %d" % (
            player.name(), " (%d ms)" % player.ms if player.ms is not None else "", same + others))
        if others:
            self.say("! they don't all have the same version of the game: only those with the same one see each other")

    # ---- what goes out

    @staticmethod
    def marked(data, relayed):
        flags = data[5] | RELAYED if relayed else data[5] & ~RELAYED
        return data[:5] + bytes((flags,)) + data[6:]

    def take(self, player, now):
        player.room = min(RATE, player.room + (now - player.room_at) * RATE)
        player.room_at = now
        if player.room < 1:
            return False
        player.room -= 1
        return True

    def give(self, data, player, ip, now):
        if not player.shown:
            size = len(data) + OVERHEAD
            if self.unshown_at is not None:
                self.unshown = min(UNSHOWN, self.unshown + (now - self.unshown_at) * UNSHOWN)
            self.unshown_at = now
            if player.credit < size or self.unshown < size:
                self.dropped += 1
                return
            player.credit -= size
            self.unshown -= size
            if len(player.told) < 64:
                player.told.add(ip)
        self.forwarded += 1
        self.send(data, player.addr)

    def pinging(self, player, number):
        players = others = 0
        ms = 0xFFFF
        if player:
            players = sum(p.shown and p.group == player.group for p in self.players.values())
            others = sum(p.shown and p.group != player.group for p in self.players.values())
            ms = 0xFFFF if player.ms is None else min(int(player.ms), 9999)
        return CONTROL + struct.pack(">BBBBH", VERSION, PING, min(players, 255), min(others, 255), ms) + number

    def tick(self, now):
        for addr, player in list(self.players.items()):
            if now - player.last > QUIET:
                self.forget(player)
                if player.shown:
                    self.say("- player %s left. Players here: %d" % (
                        player.name(), sum(p.shown for p in self.players.values())))
            elif player.shown and now - player.pinged >= PING_EVERY:
                player.pinged = now
                player.ping = (os.urandom(8), now)
                self.send(self.pinging(player, player.ping[0]), addr)
        for addr, asked in list(self.waiting.items()):
            if now - asked[2] > 10:
                del self.waiting[addr]


def open_socket(bind, port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):          # Windows: nobody takes the port from under us
            s.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        for option in (socket.SO_RCVBUF, socket.SO_SNDBUF):
            try:
                s.setsockopt(socket.SOL_SOCKET, option, 1 << 20)
            except OSError:
                pass
        s.bind((bind, port))
        s.setblocking(False)
    except OSError:
        s.close()
        raise
    return s


def serve(sock, limit=32, say=print, stop=lambda: False):
    """Runs until stop() or Ctrl+C."""
    def send(data, addr):
        try:
            sock.sendto(data, addr)
        except OSError:
            pass                            # a full queue, a network that went: the game sends again
    relay = Relay(send, limit, say)
    ticked = 0.0
    while not stop():
        ready = select.select([sock], [], [], 0.25)[0]
        now = time.monotonic()
        for _ in range(512 if ready else 0):
            try:
                data, addr = sock.recvfrom(2048)
            except BlockingIOError:
                break
            except OSError:                 # Windows says here that a player's port has closed
                continue
            relay.heard(data, addr, now)
        if now - ticked >= 1:
            ticked = now
            relay.tick(now)
    return relay
