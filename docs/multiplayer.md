# Multiplayer

Play with other Switches that run this port, on the same network or from home to home through a small server of your own.
You choose **MATCHMAKING** in the game's main menu; the rest is automatic.

> [!CAUTION]
> **BETA. It has never run on a console.** The real game plays with it on a computer, without a picture
> ([what was tested](#what-was-tested)). Expect problems, and please [report them](https://github.com/Guilma/halo3-nx/issues).

> [!WARNING]
> Nintendo can ban a modded console that goes online. This port only talks to your own network and to the address you type, but
> the console itself may contact Nintendo as soon as it has Wi-Fi. Use what you normally use against that.

## Play

Everybody needs **the same version of this port**.

1. In the game, hold **L + R** and press **Plus**. In **Network**, turn **System Link** on. It is off to begin with, and nothing is
   sent while it is.
2. Only to play over the internet: type the **server's address** there, the same for everybody ([the server](#the-server)). On one
   network leave it empty: the consoles find each other.
3. Quit the game and start it again. **Consoles on this network** and **Server's answer**, on the same page, show who is heard.
4. In the main menu, choose **MATCHMAKING**. A line at the top of the screen says what is going on:
   - somebody's lobby is open: you join it, the fullest one if there are several;
   - nobody is there: your own opens, and the others come to you.
5. The lobby is the game's **CUSTOM GAMES**. Its leader chooses the map and the rules, and starts. While
   a console is still loading the map, the line that starts the game is off: wait for it.

The leader's console hosts the game: do not put it to sleep, and stay near the Wi-Fi.

### What it is not

Bungie's servers chose the players, the teams, the maps and the ranks. They are gone, and nothing here replaces them: no
playlists, no ranks, no teams made for you. MATCHMAKING finds the people; the leader does the rest.

When many consoles look at the same moment, they may end up in two or three lobbies instead of one. Leave and choose MATCHMAKING again to
join the fullest.

### By hand

The game's own way works too: in **CUSTOM GAMES** or **FORGE**, choose **NETWORK: LOCAL**, **SYSTEM LINK**, then **HOST GAME** or **FIND GAME**. The
campaign together goes the same way. It has been tried even less.

## The server

It is a meeting point for consoles in different homes: a small program for a Windows PC, a Mac or a Linux machine. It
passes the consoles' traffic along, keeps nothing, and needs no file of the game.

1. **Start it**, from this repository's folder:

   | System | How |
   | --- | --- |
   | Windows | Double-click **`halo3-nx server for Windows.bat`** |
   | Mac | Open **Terminal**, type `bash` and a space, drag **`halo3-nx server for Mac.command`** onto the window, press Enter |
   | Linux | `bash "halo3-nx server for Linux.sh"` |

   If the firewall asks, **allow** it. Keep the window open; **Ctrl+C** stops it.
2. **Let the other homes in.** On your router, send **UDP port 41001** to the computer's address, which the program shows. It may be
   called port forwarding, NAT or virtual server. Some providers share one address between several homes (CGNAT): there, ask for your
   own address, or use a rented machine.
3. **Give your friends your internet address.** They type it in the game's **Network** page.

There is no password: whoever knows the address can join. Give it to people you trust; it also tells roughly where you live.

`--port` changes the port (players then type it after the address: `halo.example.net:5000`), `--players` the number of consoles at once (32).

Several servers can be typed, with commas between them. A friend's console can take a server's place, if their router sends it UDP port
41001: type their address.

## If it does not work

| What you see | What to do |
| --- | --- |
| **Consoles on this network: None** | Same Wi-Fi for everybody, and not a guest network: these keep devices apart |
| **..., other version: 1** | That console has another version of this port |
| **Server's answer: No answer** | Is the program running? Is its port open on the router? In the server's own home, leave the address empty |
| **Name not found** | The address is mistyped, or the console has no internet |
| MATCHMAKING says to turn System Link on | It is off, or the game was not started again after turning it on |
| Found, but it cannot join | That lobby is left alone for 30 seconds and the search goes on |

The log of the game, `logs/rex/` beside it, has lines that start with `[link]` and `[matchmaking]`: attach it to your report.

## What was tested

| | |
| --- | --- |
| The network | 16 simulated consoles in one program: what was sent reached the right one, except 10 datagrams of 16,653 in one run. On the Switch's kind of processor too (emulated) |
| With the PC version | Datagrams exchanged with [halo-3-recomp](https://github.com/george0815/halo-3-recomp) 0.75.0's own network code, directly and through the server. **No game was played between the two** |
| The server | On Linux. Its Windows and Mac files have not been run on a real Windows PC or Mac |
| **The real game, on a computer** | Two and three copies of the real game, translated from the same code, without a picture, through the server: MATCHMAKING chosen with the controller, all in one lobby in 3 to 9 seconds (16 times out of 16, three of them with 40 ms to the server and 2 % of the datagrams lost), a match started, each player seen in the same place by everybody, and no one stranded when the leader is switched off: another leads half a minute later, in the match if two are left, in the lobby if only one is. [The test](../tools/pc/README.md#several-players) |
| MATCHMAKING in crowds | Who joins whom, in 3,000 simulated crowds of 2 to 8 consoles: nobody was left alone; 12 seconds on average, 36 at most |
| The menu and the messages | Drawn on a computer, in English and French |
| **On a console** | **Nothing yet**: neither a game between two consoles, nor the speed, nor the Switch's own network |

## How it works

For developers.

- `halo3/src/halo3_link.cpp`: the network the game sees. Each console has a random address, 10.x.y.z, and the game's datagrams travel
  in ours over one UDP port. The format is at the top of `halo3_link.h`.
- `sdk/`, by the patch: the game's sockets and network functions (`xam_net_link.cpp`, `link_sockets.cpp`). With System Link off,
  the engine does what it did before.
- `halo3/src/halo3_matchmaking.cpp` decides which lobby to join, without knowing the game; `halo3_matchmaking_game.cpp` asks and tells
  the game. It replaces two of its functions: the one that opens a lobby, and the menus' step at every frame.
- `server/relay.py`: the meeting point.

The datagrams and the knowledge of the game's network functions come from **halo-3-recomp** (MIT, © 2026 George Hunter Shipman).
