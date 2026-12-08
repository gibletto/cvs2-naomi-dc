# OSC output: the fight's state

The PC, Linux and MiSTer builds can send what's happening in the fight over the network as
[OSC](https://opensoundcontrol.stanford.edu/) messages. That's for scoreboards, stage lights, LED displays and
visuals (TouchDesigner, Chataigne, Max). It only reads the game, so it changes nothing there, and it's off until you
tell it where to send. Contributed by danielhuebert.

## Turning it on

In `cvs2.cfg` (on the MiSTer, `games/cvs2/cvs2.cfg`):

```
osc = scoreboard-pc:9000      # HOST or HOST:PORT (9000 if none); off by default
```

Or set `CVS2_OSC=HOST:PORT` in the environment (or `CVS2_OSC_HOST` and `CVS2_OSC_PORT`). Once it starts, the log
says `osc: sending to ...`.

The 3DS and the PSP don't have it. Building with `-DCVS2_OSC=OFF` leaves it out.

## The messages

It sends over UDP: one OSC bundle each frame something changes, and once a second otherwise, so a receiver that
starts late catches up. A bundle is under 1.4 KB, so it fits in one packet.

| Address                | Type | Meaning                                                |
|------------------------|------|--------------------------------------------------------|
| `/cvs2/frame`          | i    | the frame it was sent on                               |
| `/cvs2/mode`           | s    | `arcade`, `us` (the US disc), `dc` or `test`           |
| `/cvs2/active`         | i    | 1 while a game program runs (not the test program)     |
| `/cvs2/p1/health`      | f    | vitality / its maximum, 0 to 1                         |
| `/cvs2/p1/vital`       | i    | vitality: 14400 full, below 0 once beaten              |
| `/cvs2/p1/char`        | i    | the character, 0 to 47                                 |
| `/cvs2/p1/name`        | s    | its name (`Ryu`)                                       |
| `/cvs2/p1/groove`      | i    | 0 C, 1 A, 2 P, 3 S, 4 N, 5 K                           |
| `/cvs2/p1/super`       | i    | the power gauge                                        |
| `/cvs2/p1/super/max`   | i    | the full gauge, by groove: C 168, A 144, P 192, S 100, N 216, K 72 |
| `/cvs2/p1/super/level` | i    | as the game shows it: C's level and N's stocks (0 to 3); 1 when full in the others |
| `/cvs2/p1/max`         | i    | frames of MAX left (S and N; K's rage, 1080), 0 if none |
| `/cvs2/p1/max/part`    | f    | how much MAX is left, 1 to 0, as the gauge drains      |
| `/cvs2/p1/combo`       | i    | frames left of the A groove's Original Combo, 0 if none |
| `/cvs2/p1/combo/part`  | f    | how much of it is left, 1 to 0                         |
| `/cvs2/p1/stun`        | f    | stun / the stun that dizzies, 0 to 1                   |
| `/cvs2/p1/guard`       | i    | the guard gauge, 48 at most, broken below 0            |
| `/cvs2/p1/rounds`      | i    | rounds won                                             |
| `/cvs2/p1/ko`          | i    | 0, 1 beaten, 2 the KO scored, 3 the slow-down, 4 voice |
| `/cvs2/p1/cpu`         | i    | 1 while the computer plays this side                   |
| `/cvs2/p1/active`      | i    | 1 while this fighter is in the fight                   |
| `/cvs2/p2/...`         |      | the same for player 2                                  |
| `/cvs2/time`           | i    | the clock's seconds left                               |
| `/cvs2/round/no`       | i    | the round, from 0                                      |
| `/cvs2/round/over`     | i    | 1 once the round is over                               |
| `/cvs2/round/timeover` | i    | 1 when the clock ran out                               |
| `/cvs2/round/winner`   | i    | the side that won, 0 or 1, or -1                       |
| `/cvs2/round/result`   | i    | 0 a KO, 1 both beaten, 2 a draw, 3 a win on time       |
| `/cvs2/match/type`     | i    | 0 ratio, 1 single, 2 3-on-3                            |

The players and the round are only sent while `/cvs2/active` is 1.

## How it reads the game

Each version of the game (the arcade disc, the US disc and the Dreamcast) is built with `port/game/fight.c`, which
copies the values above out of that version's own data. `port/sdl/osc.c` sends them once a frame, after the game's
own frame, so it keeps up when you switch version with F9. On Linux and the MiSTer it sends from a thread of its
own, so the game never waits on the network. If the network can't take a bundle, that bundle is dropped.

## Without the game

`tools/osc-sim.py` sends the same bundles from a made-up match, so you can set up a receiver anywhere Python 3 runs:

```sh
python3 tools/osc-sim.py                                   # to 127.0.0.1:9000
python3 tools/osc-sim.py --p1 Akuma --p2 "M. Bison" --fps 60
python3 tools/osc-sim.py --host scoreboard-pc --port 9000
```

`--mode`, `--match-type` (0, 1 or 2) and `--seed` (to get the same match again) set the rest.
