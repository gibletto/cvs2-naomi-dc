# Cheats: infinite vitality, infinite gauge, infinite time

Neither method has been run on hardware or in an emulator yet. The source build compiles as a syntax check only
(gcc `-fsyntax-only` with and without `TARGET_DC`).

## 0. The ports' F1 menu (PC and Linux)

The CHEATS tab (next to SETTINGS) has five rows, each on or off and taking effect at once: INFINITE VITALITY P1 and P2,
INFINITE GAUGE P1 and P2, and INFINITE TIME. They work on every version (arcade or Dreamcast), and the two players are
independent. They're kept in `cvs2.cfg` as `cheat_vitality_p1`, `cheat_vitality_p2`, `cheat_gauge_p1`, `cheat_gauge_p2`
and `cheat_time`, and are off in netplay (forced off on every frame of a session, and the menu refuses to change them
there) and in test runs. The code is the same `cheat_apply()` as below, reading `host_cheats`. The 3DS, PSP and MiSTer
front ends have no such rows yet.

## 1. Built into the source for the original hardware builds (exact, all three versions)

`cheat_apply()` in `src/s_play.c` runs at the start of every fight frame, before hits are resolved. It is compiled in
only when `CVS2_CHEATS` is defined, so a normal build is unchanged and still matches the shipped bytes.

| Cheat | What it does |
|---|---|
| `CHEAT_VITAL(side)` | that side's vitality (`damage_new`, and `damage_old` so the red bar doesn't show) set to `damage_max` |
| `CHEAT_GAUGE(side)` | that side's power gauge topped up to the groove's maximum with the game's own `super_calc` (C 168, A 144, P 192, S 100, N 216, K 72) |
| `CHEAT_TIME` | `Sys->round_timer0` held at the round's starting time (not applied with no clock) |

In these builds every cheat is always on, for both sides. To change that, edit `cheat_flags` in `src/s_play.c`.

Build:

```
make CHEATS=1            # arcade (JP); also: make us CHEATS=1, make dc CHEATS=1
set CHEATS=1 & build.bat # Windows (also: build.bat us, build.bat dc)
```

With vitality and time both infinite, a round never ends. Quit to the menu to leave it.

## 2. Raw RAM values (for emulator cheat engines)

All values are little-endian 16-bit (`Sint16`) writes, applied every frame. Addresses are the SH-4 addresses from
`symbols*.txt`. Fighter work offsets: vitality `+148`, max vitality `+14C`, gauge `+1E6`. The fighter works are 0x5CC
bytes apart on the arcade discs and 0x5D4 on the Dreamcast. Clock seconds are at `SystemWork + 10C`.

| | JP arcade (`cvs2mf`) | US arcade (`cvs2`) | Dreamcast |
|---|---|---|---|
| P1 vitality | `0C240C68` | `0C2419A8` | `8C34EAE8` |
| P2 vitality | `0C241234` | `0C241F74` | `8C34F0BC` |
| P1 gauge | `0C240D06` | `0C241A46` | `8C34EB86` |
| P2 gauge | `0C2412D2` | `0C242012` | `8C34F15A` |
| Clock (seconds) | `0C224C80` | `0C2259C4` | `8C332AF8` |

Values:

- **Clock:** `0063` (99).
- **Vitality:** the full amount depends on the fighter and the ratio (12800 to 15600), so a fixed write is an
  approximation. `3200` (12800) never exceeds any fighter's maximum. For an exact value, write the word at `+14C` into
  `+148`, which needs a copy-style cheat in the emulator or the source build above.
- **Gauge:** the full amount depends on the groove, so a fixed value can't suit every groove. Use `00A8` (C, 168),
  `0090` (A, 144), `00C0` (P, 192), `0064` (S, 100), `00D8` (N, 216) or `0048` (K, 72), or use the source build.
  Raw writes skip the max-level sound and `sp_gauge_up`, which S and K use.
