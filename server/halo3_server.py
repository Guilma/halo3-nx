#!/usr/bin/env python3
"""halo3-nx's multiplayer server, for Windows, macOS and Linux.

A meeting point: players write this computer's address in their game's menu, and choose MATCHMAKING: the first opens a
lobby, the others arrive in it. It needs nothing but Python's standard library (3.9 or newer), and no file of the game.
"""
import argparse
import errno
import signal
import socket
import sys
import threading
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import relay  # noqa: E402


def say(text=""):
    print(text, flush=True)


def home_address():
    """This computer's address on its own network, or None. Nothing is sent: the system only picks the way out."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))
        return s.getsockname()[0]
    except OSError:
        return None
    finally:
        s.close()


def main(argv=None):
    p = argparse.ArgumentParser(prog="halo3-nx server", description="halo3-nx's multiplayer server: a meeting point.")
    p.add_argument("--port", type=int, default=relay.PORT, help="the UDP port players use (default %d)" % relay.PORT)
    p.add_argument("--players", type=int, default=32, help="consoles at once (default 32; a game holds 16)")
    p.add_argument("--bind", default="0.0.0.0", help=argparse.SUPPRESS)
    args = p.parse_args(argv)
    if not (1 <= args.port <= 65535 and 2 <= args.players <= 128):
        p.error("a number is out of range")
    say("halo3-nx server\n")
    try:
        sock = relay.open_socket(args.bind, args.port)
    except OSError as e:
        if e.errno in (errno.EADDRINUSE, getattr(errno, "WSAEADDRINUSE", -1), errno.EACCES):
            say("UDP port %d is taken: another server or a PC copy of the game is running here. Close it, or add\n"
                "--port %d and have players type it after the address." % (args.port, args.port + 1))
        else:
            say("The network can't be used: %s" % e)
        return 1
    # a service being stopped, a Terminal window being closed: as Ctrl+C
    for name in ("SIGTERM", "SIGHUP"):
        number = getattr(signal, name, None)
        if number and threading.current_thread() is threading.main_thread() and signal.getsignal(number) != signal.SIG_IGN:
            signal.signal(number, signal.default_int_handler)
    here = home_address() or "this computer's address"
    other = "" if args.port == relay.PORT else ":%d" % args.port
    say("The server is running. Keep this window open; Ctrl+C stops it.\n")
    if other:
        say("  On your own network   %s%s" % (here, other))
    else:
        say("  On your own network   nothing to type, the consoles find it")
        say("                        (if they don't: %s)" % here)
    say("  From somewhere else   your Internet address%s. On your router, send UDP port %d to %s" % (other, args.port, here))
    say("  In the game           L + R + Plus, Network: System Link on, and the address. Then MATCHMAKING\n")
    try:
        relay.serve(sock, args.players, say)
    except KeyboardInterrupt:
        say()
    finally:
        sock.close()
    say("Stopped.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
