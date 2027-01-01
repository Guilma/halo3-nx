# The game on a PC, without a picture

To try what needs the real game and no screen: the menus, the network, the saves, a replaced function. The game runs at its
own pace, in a few hundred MB, and obeys a file of commands. **It is not a PC version**: for that, see
[halo-3-recomp](https://github.com/george0815/halo-3-recomp).

It says nothing about the picture, the speed or the Switch's own files: those need a console.

| File | |
| --- | --- |
| `halo3_pc.cpp` | Reads the commands and answers in the log |
| `halo3_pad.cpp` | The controller those commands hold |
| `halo3_profile.cpp`, `profile.py` | Where each thread's time goes, down to the game's functions |
| `halo3_sound_check.cpp`, `halo3_unpack_check.cpp` | Run the game's equalizer and ours on the same sound, its unpacking and ours on the same data, and compare |
| `players_meet.py` | Two to four games and the server: MATCHMAKING, the lobby, a match, and a console that goes away |

## Build

On Linux, with clang 20, lld, CMake and Ninja, after `tools/codegen.sh` has translated the game:

```bash
cmake -G Ninja -S halo3 -B halo3/out/pc -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 \
  -DCMAKE_C_FLAGS=-march=x86-64-v3 -DCMAKE_CXX_FLAGS=-march=x86-64-v3 \
  -DREXGLUE_RECOMP_OPTIMIZATION=O1
cmake --build halo3/out/pc --target halo3
```

The engine asks for the development files of X11 and Wayland even though nothing is drawn.

## Run

```bash
mkdir -p /tmp/h3 && : > /tmp/h3/commands
HALO3_COMMANDS=/tmp/h3/commands SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy halo3/out/pc/halo3 \
  --title.game_root=/path/to/the/game --app.config_file=/tmp/h3/halo3.toml --app.user_root=/tmp/h3/user \
  --app.cache_root=/tmp/h3/cache --app.log_root=/tmp/h3/log --hid.drivers=commands &
echo "pad START" >> /tmp/h3/commands
echo "screens" >> /tmp/h3/commands
echo "state" >> /tmp/h3/commands
grep '\[pc\]' /tmp/h3/log/*.log
```

One command on each line, obeyed in order while the menus run:

| Command | |
| --- | --- |
| `pad A 120` | Holds a button for 120 ms: `A` `B` `X` `Y` `START` `BACK` `UP` `DOWN` `LEFT` `RIGHT` `LB` `RB` `RT`, several with `+` |
| `stick 0 120 0 0 900` | Pushes the left stick (x, y) and the right one, from -127 to 127, for 900 ms |
| `wait 500` | The next command in 500 ms |
| `state` | What the game is doing: playing or not, in a lobby, how many players, and what the matchmaking is at |
| `screens` | The menus that are open: layer, window, and the number of its name (`10080` the main menu, `100A9` the CUSTOM GAMES lobby) |
| `players` | In a match: each player's name, body, and where it is |
| `call 824790C8 1` | Calls a function of the game, with numbers in hexadecimal, and says what it returned |
| `peek 8280A2E4 4` | Four words of the game's memory |
| `dump 8280A2E4 4096 /tmp/h3/state` | Copies that many bytes of the game's memory into a file |
| `profile 15 /tmp/h3/profile.txt` | Samples every thread for 15 s and writes the file that `profile.py` reads |
| `quit` | Closes the game |

Every setting can be given as `--name=value`: `--halo3.system_link=true --halo3.link_port=41002` for a second copy on the same computer.

The menus run about half a minute after the start. The first press there only gives the menu its light.

## Where the time goes

`profile` interrupts the game a thousand times per second of processor time, and notes the instruction, and the game function
that led to it. Then, before building again (the names come from the program):

```bash
tools/pc/profile.py /tmp/h3/profile.txt --top 20
```

It finds the game functions worth rewriting. It does not say how long they take on the Switch: the processor is another one, and
the thread that reads the graphics commands is not the console's. To estimate one loop there, give its ARM code to
`llvm-mca -mcpu=cortex-a57`.

With `-DHALO3_CHECK=ON`, every sound goes through the game's own equalizer and through
[ours](../../halo3/src/halo3_equalizer.cpp), and every block of the map files through both
[unpacking loops](../../halo3/src/halo3_unpack.h). The terminal counts the differences: there must be none.

## Several players

```bash
bwrap --dev-bind / / --unshare-net --die-with-parent \
  tools/pc/players_meet.py halo3/out/pc /path/to/the/game --players 2 --meet 10
```

All choose MATCHMAKING with their controllers, meet in one lobby, play, walk, and must agree on where everybody is. Then the
leader's game is stopped at once, and another must lead. With `--fight 20` they run, jump and shoot at random for 20 s first, must
still agree, and then close by themselves. `--delay 40 --loss 2` makes the way from each game to the server take
40 ms and lose 2 datagrams of a hundred, as between two homes. `bwrap` gives them a network of their own, with nobody else on it.
Each game takes most of a processor core and 650 MB.
