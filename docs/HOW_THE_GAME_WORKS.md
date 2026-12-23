# How Capcom vs. SNK 2 works

This is a tour of how Capcom vs. SNK 2 works inside, written from this decompiled source: what happens every frame,
how a stick motion turns into a Hadouken, how the grooves change the rules, and how the computer plays. You don't
need to read C to follow it. Anything in `code font` is a real name you can search for if you want to see the code.

A few things first:

- A **frame** is one picture on the screen, about 1/60 of a second. The game counts nearly everything in frames.
- **One source, three releases.** This tour follows the Japanese arcade game, which runs on Sega's NAOMI board. The
  Dreamcast version is the same code with home modes added and a few rules changed, and the tour says where. The
  American arcade disc came a month later and has most of those rule changes too.
- **Names.** Most routines have Capcom's own names, left behind in the US PS2 version. The rest come from related
  Capcom games or from what the code does. A field called `unk_` plus a number is one we don't understand yet.

---

## The big picture: one loop per frame

The whole arcade program is one loop that goes round once a frame (`main` in `src/system.c`). Most of it is
housekeeping, like counting coins and keeping the music streaming. One call in the middle, `System_Main`, is the
actual game.

```c
while( 1 ){
	nlWaitVSync() ;			/* wait for the last picture to go out */
	/* ... */
	book_coin_ck() ;		/* count new coins */
	jamma_err_ck() ;		/* is the I/O board still there? */
	sound_vsync() ;			/* keep the music going */
	/* ... */
	System_Main() ;			/* the game itself, one frame of it */
	/* ... */
	GameTrans() ;			/* send this frame's drawing off */
	/* ... */
	vsync_wait() ;			/* wait for the screen to refresh */
	load_main() ;			/* load a bit more of a file, if one's wanted */
}
```

The Dreamcast's loop is the same shape, minus the coins. It watches the disc lid and the memory cards instead.

### The vertical blank

The screen has a short pause between pictures, the vertical blank. Sega's library calls the game then
(`VBlankInIrq`), and the game uses it to count frames and read the controls.

---

## Start-up: two programs on one disc

The arcade disc holds two programs: the game, and the operator's test menu (`src/test`). The Dreamcast has just the
game.

At start-up the game checks it's on the right board, starts the sound, and loads everything it keeps in memory the
whole time, like the fighters' data and the fonts (`system_init`, `sys_data_load`). Then it shows the title and the
warning screen. If there's no I/O board, or the board keeps reporting errors, it stops with a message.

### Loading

Files can be loaded in one go (`file_load`) or put in a queue (`LoadBinReq`). Each frame, `load_main` reads as much
of the queue as fits in that frame's spare time, so loading doesn't hold the game up. A scene that needs a file
just waits for the queue to empty (`LoadBusyCheck`).

---

## Tasks and scenes: which screen is on

The game decides what to do with numbered steps. At each level there's a number and a table of routines, and the
number picks which one runs. Capcom uses this pattern everywhere, fighters included.

The numbers live in `Sys` (`SYSTEM_WORK`, `include/system.h`), the struct for the game's global state. Capcom calls
a struct like this a "work".

The top level is the **task** (`sys_task`):

- 0: power-on
- 1: the attract mode: demo, rankings and title (`MainDemo`)
- 2: a game (`MainGame`)
- 3: the test menu on the arcade, or the mode menu on the Dreamcast

Inside a task, the next number picks the scene, and the ones after that pick steps inside the scene.

### The attract

The attract mode loops through the demo, the rankings and the title (`src/attract.c`). It rolls the random number
generator every frame, so the random numbers a game starts with depend on how long the attract has been running.

The demo is a real fight between two computer players. Both start with a full gauge and low life, and neither ever
actually loses any.

### A game

A game (`MainGame`, `src/game.c`) goes through the character select, the fights, the continue screen, the ending and
the game over. Alongside that it watches for coins and for a second player joining in.

### The fight scene

A match (`src/s_play.c`) goes: set up the stage, the versus screen, the fight, the win screen, then any boss scenes.
The fight itself has its own steps: the entrances, calling the round, the fighting (`body_main`) and the score.

---

## Inputs

### The keys

Each button and direction is one bit (`include/key.h`): `KEY_LP` is light punch, `KEY_HK` heavy kick, and so on. For
each player the game keeps what's held now, what was held last frame, what was just pressed and what was just let go.

`KEY_FORWARD` is the same bit as `KEY_LEFT`, which is forward for a fighter facing left. For a fighter facing right,
the game flips the stick first.

### A fighter's three sets of switches

Each frame, a human fighter gets three copies of its controls (`pl_lever_set`, `src/pl_main.c`):

- as read (`pl_io_buff`)
- flipped so forward is the way the fighter faces (`pl_sw_buff`), for normal attacks
- flipped so forward is toward the opponent (`pl_sp_buff`), for special moves

The last one doesn't flip while the fighters are right on top of each other, so crossing through the opponent
doesn't scramble a motion halfway.

A computer fighter never presses a virtual stick. Its scripts pick its moves directly (see "The computer player").

---

## The fight: one frame, in order

Each frame of a fight (`body_main`) does this:

```c
	turbo_check() ;
again :
	game_round_end_ck() ;		/* run the clock; has someone won the round? */
	/* ... */
	nando_move() ;			/* adjust the computer's level */
	game_move_sub() ;		/* move everything */
	if( Sys->turbo_flag && !Sys->round_clr_flag ) goto again ;	/* turbo: run one more */
	game_sort_sub() ;		/* queue everything to be drawn */
```

### Game speed

Turbo works by sometimes running two frames of the fight and only drawing the second. At the first turbo setting,
one frame in six gets an extra one. At the top setting, every other frame does.

The fight's timers count the extra frames too, so they run out sooner with turbo on. The times in this guide are for
turbo off: at the top setting, 15 seconds is really 10.

### `game_move_sub`

Everything moves in a fixed order: the fighters first, then the hit check, the scroll and the camera, then shots and
effects, then the gauges. Shots and effects freeze during a super combo's flash; the gauges always move.

Everything on screen that moves is a **work**: a fighter, a fireball, a spark, a gauge, even a letter. They all use
one struct, `PLAYER_WORK` (`include/pl_work.h`), and each has its own routine. Shots and effects borrow a work from a
pool and hand it back when they're done (`hit_work.c`).

### The clock

The round's length and the clock's speed are both settings, and the clock can be turned off. It stops during a super
combo's flash.

When time runs out, the winner is the side with more life left, measured as a share of its full life rather than in
points (`game_round_next`). The loser's next team member comes in. The winner stays, keeping its life plus a little
back for the time that was left.

---

## Fighters

### Two works, two teams

There are only two fighter works, one per side (`player_work[0]` and `[1]`). A team's members take turns in that
one work, which also remembers the whole team.

Each frame, the two fighters turn to face each other, read their controls, and one moves first (`move_player_work`).
A fighter in the middle of a throw always goes first. Otherwise it's random, so neither side always wins a tie.

### The state machine

A fighter is a state machine run by four numbers, `routine_0` to `routine_3`, each a step inside the one before.
`routine_1` is the main state:

| `routine_1` | Routine | What it is |
|---|---|---|
| 0 | `pl_move0` | free: standing, walking, jumping, attacking |
| 1 | `pl_move1` | getting hit or guarding |
| 2 | `pl_move2` | throwing |
| 3 | `pl_move3` | being thrown |
| 4 | `pl_move4` | the win pose |
| 5 | `pl_move5` | the time-over pose |
| 6 | `pl_move6` | beaten |
| 7 | `pl_move7` | the entrance |

In the free state, `routine_2` is the kind of move (a special, a super, a roll, a parry...), and `routine_3` is the
step within it.

### A round's start

At a round's start the fighter is set up from its character's data: groove, hit boxes, attacks, speeds, stun limit,
life and throws (`pl_type_set`, `src/pl_sub.c`). Its life is scaled by its ratio (next section). Below 30% of that,
it counts as nearly beaten, which matters to several rules.

The gauge carries over between rounds, except that S and K start a round empty unless they won the last one.

---

## Ratios: life and damage

In a ratio battle each team shares 4 ratio points: one fighter gets all 4, two split them 2/2 or 3/1, and three get
2/1/1. In the single and 3-on-3 battle types every fighter is ratio 2.

A fighter's ratio changes its life and how hard it hits (`pl_type_set`, `atck_calc`):

| Ratio | Life | Attack |
|---|---|---|
| 1 | ×0.80 | ×0.82 |
| 2 | ×1 (×0.80 in 3-on-3) | ×1 |
| 3 | ×1.17 | ×1.17 |
| 4 | ×1.40 | ×1.30, and ×0.8 more against another ratio 4 |

When a person plays Shin Gouki, God Rugal, Evil Ryu or Orochi Iori, they get ×0.8 life. On the Dreamcast, Shin Gouki
and God Rugal get less still (×0.5 and ×0.6).

---

## The arcade route and its bosses

A game is five matches against computer teams, then up to two bosses (`game.c`, `win_mes.c`). The five teams are
picked at random before the first match, each fighter with a random groove.

- **After the fourth match**, M. Bison or Geese can turn up for a one-on-one fight (`CpuHereCheck`). They come for a
  player who's doing well: the computer rarely got the first hit, and rarely finished them with a super. Which one
  comes depends on how many times you taunted.
- **After the fifth match**, the game scores the winner on three things: meeting that hidden fighter, a score of
  1,000,000, and enough fights finished with a super or custom combo (`BossBattleCheck`). Two out of three bring
  Akuma or Rugal. A higher bar on all three brings Shin Gouki or God Rugal instead. Otherwise there's no last boss.

There's also a secret route (`BossModeCk`), where you meet the game's bosses and hidden fighters along the way and
end with Shin Gouki or God Rugal. Once the operator has entered the right password in the test menu, you turn it on
by holding medium punch and medium kick as you start. On the Dreamcast it's light and medium punch, once it's
unlocked.

---

## Commands: from the stick to a special move

### A command table

Each motion is a short table in `src/pl_com.c`: the directions in order, then the button. Ryu's Hadouken is down,
down-forward, forward, punch:

```c
static Uint16 cmd_236p_tbl[] = { KEY_DOWN, KEY_DOWN | KEY_FORWARD, COM_LAST | KEY_FORWARD, KEY_PUNCH } ;
```

The names use keypad numbers, the way players write motions (2 is down, 6 is forward), so `cmd_623p_tbl` is the
Shoryuken.

### Reading a motion

Each command has its own little reader (`command_check`). After the first direction, each next one has to come within
12 frames, and the button within 12 frames of the last. Take too long and it starts over.

A button counts whether you press it or let it go, so you can finish a motion by releasing a button (negative edge).
A finished command also stays good for one more frame, so a move that couldn't start right away still comes out on
the next.

### Other readers

- **Charges**: hold back for 60 frames, then forward and the button, 12 frames apart (`charge_check`).
- **Dashes**: two taps within 10 frames (`fdash_check`, `bdash_check`).
- **Buttons together**, like two punches (`cmd_PP_check`).
- **Others**: turning the stick, mashing, holding a button, and button sequences like the Shun Goku Satsu's.

### What a human may do this frame

Every frame a person's commands are checked in a fixed order (`pl_special_ck`): the character's own moves first, then
the groove moves (custom combo, MAX, parry, Just Defend), then dashes and the super jump.

---

## The grooves

A **groove** is the set of rules a side plays by: C, A, P, S, N or K. S, N and K are the "SNK" grooves. The Dreamcast
also lets you build your own.

### What each groove allows

`pl_ism_set` (`pl_sub.c`) turns a groove into a set of on/off rules:

| Ability | C | A | P | S | N | K |
|---|---|---|---|---|---|---|
| dash or run | dash | dash | dash | run | run | run |
| short hop | | | yes | yes | yes | yes |
| guarding in the air | yes | | | | | |
| roll or dodge | roll | roll | | dodge | roll | |
| safe fall | | yes | | | yes | yes |
| delayed wake-up | yes | | yes | yes | | |
| parry | | | yes | | | |
| Just Defend | | | | | | yes |
| guard cancel attack | yes | yes | | yes | yes | |
| guard cancel roll | | | | | yes | |

Chain combos are off in every groove except for Morrigan, who always has them.

### The gauges

- **C** has three levels.
- **A** has one bar.
- **P** has one long bar, and only a full one counts.
- **S** fills while you hold heavy punch and heavy kick, faster at low life. Full means MAX, which drains as you go.
- **N** has three stocks. Heavy punch and heavy kick spend one on a MAX, which lasts 15 seconds.
- **K** fills when you take damage. Full means rage, for 18 seconds.

C, A, P and N fill by attacking; S and K don't (`super_add`). A taunt gives gauge to the *opponent*.

On the Japanese arcade disc, the check that's meant to stop the gauge filling once a round is over says "and" where
it means "or", so it almost never stops anything. The later versions fixed it.

### Super combo levels

The button picks a super's level, light to heavy for 1 to 3. The game then lowers it to what your groove allows and
takes the cost (`combo_calc`):

| Groove | When you can do a super | Its level | What it costs |
|---|---|---|---|
| C | one level or more | up to the levels you have | a level each |
| A | half a bar or more | 1 | half a bar |
| P | a full bar | 3 | the whole bar |
| S | nearly beaten, or in MAX | 1; 3 when both | the MAX, if on |
| N | one stock | 1; 3 in MAX | a stock, and the MAX |
| K | in rage | 3 | the rage |

A super starts with a short flash, when the opponent freezes and the attacker is invincible for a little longer. The
clock and most of the screen stop during it.

### The custom combo (A)

The code calls A's custom combo an "Original Combo". Heavy punch and heavy kick on a full gauge start it, and the
gauge becomes its timer, about 7 seconds from full. While it runs, any attack that hits can be cancelled into
another, charges are instant, and damage drops off fast as the combo grows.

### Parry (P)

Tapping forward (for high or air attacks) or down (for low ones) opens a 6-frame parry window. If it misses, the same
tap won't work again for 24 frames. A parried attack does no damage, the attacker freezes, and you get a little gauge
(a bit more on the Dreamcast). The computer parries more at higher levels, but never parries a super.

### Just Defend (K)

Tapping back opens an 8-frame window. A Just Defend blocks the attack and gives you back some life and a little
gauge (`jd_set`).

### Guard cancels, rolls and safe falls

- **Guard cancel attack**: forward with medium punch and medium kick while guarding. It costs gauge and makes you
  briefly invincible. On the Dreamcast, K can also do it in rage, which ends the rage.
- **Guard cancel roll** (N): light punch and light kick while guarding.
- **Roll**: invincible for 27 frames.
- **Safe fall**: two punches just before you land.
- Only Chun-Li, Vega, Mai and Athena can jump off the walls.

---

## Special moves and super combos

### One character's commands

Each character checks its moves in a set order, supers first. So a Shinkuu Hadouken motion, which has a Hadouken
motion inside it, gives you the super if you have the gauge and a Hadouken if you don't. Here's Ryu's Hadouken check
(`src/pl00.c`):

```c
static int cmd_hadou_ck( PLAYER_WORK *w )
{
	COM_WORK *cw = &w->com_w[1] ;

	if( cmd_236p_check( w, cw ) == 1 && !w->shot_out_cnt && pl_sp_ok_ck( w ) == 1 ){
		pl_special_set( w ) ;
		w->pl_sp_kind = 1 ;
		w->rl_flag = w->rl_waza ;
		w->atck_flag = 1 ;
		pl_sp_punch( w, cw ) ;
		return 1 ;
	}
	return 0 ;
}
```

It needs the motion, no Hadouken of his already on screen, and Ryu free to start a special. Then it starts the move,
turns him to face the opponent, and sets the strength from the punch you used.

### When a move may start

A free fighter can always start a special (`pl_sp_ok_ck`, `pl_act.c`). So can one getting up, as a reversal. A normal
attack can be cancelled into one if that attack allows it. A fighter already in a special, a roll, a parry or
dizzy can't, and nobody can once the round is over.

### The move itself

A move is a list of steps. The Hadouken's main step plays the animation and throws the fireball when the right frame
comes up:

```c
static void pl00_sp11( PLAYER_WORK *w )
{
	pl_char_move( w ) ;
	if( w->cg_type ){
		w->routine_3 ++ ;
		if( w->pl_sp_kind == 1 ) pshl00_set( w, 0 ) ;
		else pshl00_set( w, 1 ) ;
		w->shot_out_cnt ++ ;
	}
}
```

So the animation sets the timing, and the code just reacts. The fireball is a work of its own (`pshl00.c`) that
moves, hits and cleans itself up.

### The animation

Each animation frame (`FRAME_DATA`) says which picture to show, which sound to play, where the body boxes are, how it
guards, and which attack is active, if any. So a punch is just an animation whose middle frames name an attack.
Nothing in the code says when the punch comes out; the animation data does.

---

## Hits, damage and guarding

### Boxes and the hit check

Each animation frame has up to three body boxes (head, body and feet) and maybe an attack box. Throws use a separate
grab box. Once a frame, the game checks fireballs against fireballs, each fighter's attack against the other, then
fireballs against fighters (`hit_ck0`, `src/hit.c`).

Touching isn't always a hit. It doesn't count if the defender is invincible, has been juggled more than the attack
allows, or has already been hit by that same attack.

### An attack row

Every attack has a row of data (`HIT_DATA`) with its damage, stun, the opponent's reaction, how long both fighters
freeze on the hit, the gauge it gives, and what it does when guarded.

### What happens at a hit

When an attack connects, the game checks in order: a parry, then a Just Defend, then a counter move (a few characters,
like Geese, have moves that catch an attack), then a guard. If none of those, it's a hit.

### The guard gauge

Guarding wears down a hidden guard gauge. Air guards wear it faster and supers slower. When it runs out the guard
breaks and the defender is stuck for a moment. It refills a couple of seconds after the last hit. P and K have a
smaller guard gauge than the others.

### A hit

A hit that catches the opponent in the middle of an attack is a **counter hit**, which does a bit more damage and
stun. When the stun reaches a fighter's limit, it gets dizzy, and its next limit is a little higher. Stun wears off
three seconds after the last hit.

The attack's row picks how the opponent reacts: a stagger, a knock-down, a launch and so on. Some attacks, and every
KO, slow the game down for a moment.

### Damage

The damage (`calc_main`) starts from the attack's base value and goes through these steps:

1. **The base** comes from a table with a column per computer level (`dm_pow_tbl`). A person always uses the middle
   column, so the computer hits softer at low levels and harder at high ones.
2. **Combo scaling**, except for supers: after 5 hits, ×(29 − hits)/24. In an Original Combo it drops much faster.
3. **Counter hit**: ×1.2.
4. **The attacker's groove**: C up to ×1.05 as its gauge fills; S in MAX ×1.15; N in MAX ×1.20; K in rage ×1.30 to
   ×1.35. A K defender in rage takes 7/8.
5. **The attacker**: its ratio, its own low life (up to ×1.10), the damage setting, and a computer Shin Gouki or God
   Rugal (×1.5).
6. **The defender's low life**: ×0.90 at 30% or less, ×0.75 at 15% or less.
7. **A guard**: an eighth, as chip damage, if the attack does chip.

C's bonus has a slip on the Japanese arcade disc: its steps don't line up with C's levels, so a full gauge only gets
×1.02. The later versions fixed it.

Some attacks can't KO and always leave at least a sliver of life.

### Throws

A throw works if the opponent is on the ground, not invincible, and free, attacking or in a broken guard
(`catch_check`, `pl_act.c`). Each character has four throws, and the one being thrown can break out.

---

## The computer player

### Scripts

The computer plays from scripts in each character's data (`cpu.c`). A script is a list of commands like wait, walk,
jump, attack, special move and super, with if/else checks on things like distance, the gauge, what the opponent is
doing, or a dice roll. The commands don't press buttons; they put the fighter straight into the move.

### Four sets

When it's free, the computer runs one of four sets of scripts (`enemy_read`):

| `em_mode` | Script | How it picks one |
|---|---|---|
| 0 | `em_taiki` (waiting) | by how urgent things are |
| 1 | `em_atck` (attacking) | at random |
| 2 | `em_yoke` (dodging) | by what the opponent is doing |
| 3 | `em_eye` (reacting) | when something it watches for happens |

Things get more urgent as time or the computer's own life runs low. It reacts to things like an attack coming close,
a chance to reverse when it gets up, or the opponent being knocked down.

### The level

The computer has a level from 0 to 31 (`cpu_level.c`). It starts from the difficulty setting and moves during play:

- up a bit with each match you win
- up slowly during a fight, about a level every 32 seconds
- up when you do throws, specials, supers and guard cancels, so playing well makes it play better
- adjusted at the end of each round by the time and life you have left
- down a lot each time you continue

The level changes how hard it hits, how often it parries, guards in the air and falls safely, and which attack
scripts it picks.

---

## How a character's code is laid out

There are 48 characters, numbered from `PL_RYU` (0) to `PL_ROLENTO` (47) in `include/fighter.h`. Each one's code is in
a file named after its number in hex, as Capcom named it: Ryu is `pl00.c`, and Cammy, number 12, is `pl0c.c`.

### The module

Every character's file has the same entry points. Here are Ryu's:

| Entry | What it is |
|---|---|
| `pl00_appear` | the entrance |
| `pl00_win` | the win pose |
| `pl00_atck`, `pl00_jatck_set` | normal attacks, on the ground and in the air |
| `pl00_special_ck` | reading the commands |
| `pl00_special` | the special moves and supers |
| `pl00_nage` | the throws |

The shared code finds them through tables with one entry per character (`chrmove.c`). Numbers that differ by
character, like life, stun and speeds, are in `chrdef.c` and `chrmove.c`.

### A character's own work

Some characters need data no one else does, like Dhalsim's teleport distance. Each fighter's work has a small spare
area at the end for this, and a character that uses it has its own struct for it in `include/plNN_def.h`.

### Effects and shots

A character's fireballs are in `pshlNN.c`, and its other effects in `plsNN.c` and `efctNN.c`. Where we don't know
Capcom's file name, they're in `src/shlNN_*.c`, with the number in decimal. Effects everyone uses, like hit sparks,
have their own files in `src/`.

---

## The test program

The test program (`src/test`) is the operator's "GAME TEST MODE": the input test, the game's stats, its settings, and
a password that unlocks the other battle types. The game reads its settings from there.

---

## The Dreamcast version

The Dreamcast adds the home modes in `src/dc`, and changes a few rules:

- C's damage bonus lines up with its gauge levels.
- A parry gives more gauge.
- Rounds last 30, 60 or 99.
- K can guard cancel in rage.
- A person's Shin Gouki and God Rugal get less life.
- The secret route's code is light and medium punch.

The American arcade disc has all of these except the last.

### The mode menu

On the Dreamcast, task 3 is the mode menu (`home_menu.c`):

| Mode | Its code |
|---|---|
| arcade | the code above |
| survival | `surv.c` |
| versus, with handicaps | `sel_hcap.c`, `play_end.c` |
| training | `training.c` |
| groove edit | `groove_edit.c` |
| network play | `net_*.c` |
| colour edit | `col_edit.c` |
| replays | `replay_menu.c` |
| options | `option.c`, `opt_*.c` |

There's also a pause menu with each character's move list (`pause.c`).

### Training

Training can refill life, keep the gauge full, set how the dummy defends (guard, parry, Just Defend or guard cancel),
and make every hit a counter hit. It can record the dummy's moves and play them back, and show inputs, damage and
stun.

In the groove edit you build a groove from a gauge and a set of abilities, each with a point cost. A groove over the
limit can't be used online.

### The network

Network play runs over the Dreamcast's modem (`ppp.c`), which can also link two Dreamcasts directly (`net_mdm.c`). The
rest of `net_*.c` is the online lobby: rooms, chat, an on-screen keyboard, rankings and tournaments. During an online
fight both sides swap their inputs every frame.

### Replays, the memory card and the Neo Geo Pocket

A replay is just both sides' inputs. Playing it back runs the fight again from them. Replays and saves go on the
memory card (`replay_menu.c`, `vms_boot.c`).

The game can also link to *Card Fighters 2* on the Neo Geo Pocket by cable (`ngp_link.c`). Linking up unlocks every
secret.

---

## Where to look in the source

| To see... | Read |
|---|---|
| the main loop, start-up and the tasks | `src/system.c`, `src/sys_init.c`, `src/sys_task.c` |
| the attract and the demo | `src/attract.c` |
| a game's scenes, the computer's teams, the bosses | `src/game.c`, `src/route_tbl.c`, `src/win_mes.c` |
| a fight's frame, the clock, the rounds | `src/s_play.c` |
| the character select and the ratios | `src/select.c`, `src/sel_ratio.c`, `src/sel_end.c` |
| the system's work | `include/system.h`, `src/work.c` |
| the controls | `include/key.h`, `src/pl_main.c` |
| the commands | `src/pl_com.c` |
| a fighter's frame and its state machine | `src/pl_main.c`, `src/pl_nml.c` |
| a round's start, the grooves, parry and Just Defend | `src/pl_sub.c` |
| when a special or super may start, throws | `src/pl_act.c` |
| the hit check, damage, gauges and stun | `src/hit.c` |
| speeds, the damage table, the character tables | `src/chrmove.c`, `src/chrdef.c` |
| the fighter's work and the attack row | `include/pl_work.h`, `include/player.h` |
| the works, the lists and the pools | `src/hit_work.c` |
| the computer's scripts and its level | `src/cpu.c`, `src/cpu_level.c` |
| one character | `src/plNN.c`, `src/shlNN_*.c`, `include/plNN_def.h` |
| the gauges, the camera and the scroll | `src/gauge.c`, `src/cam.c`, `src/scroll.c` |
| the test program, the Dreamcast's modes | `src/test`, `src/dc` |
