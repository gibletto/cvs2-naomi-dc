# Capcom vs. SNK 2 on the MiSTer

This runs the arcade game and the Dreamcast version on the MiSTer's ARM CPU, with the Pinedra GPU core drawing the
picture. Install Pinedra GPU first (release 20261123 or later, or 20261124 or later for `rate`). It isn't part of
this package, and you don't need any other core.

- Pinedra GPU: [download and install it](https://www.patreon.com/pinedragpu/posts/pinedra-gpu-for-175129847) as its
  author describes on [Patreon](https://www.patreon.com/pinedragpu).

## Installing

Copy `cvs2-mister-VERSION.tar.gz` and `cvs2_setup.sh` into `/media/fat/Scripts`, then run `cvs2_setup` from the
MiSTer's Scripts menu. It tells you which Pinedra it found, puts the game's files in place, adds a `[CVS2 Pinedra]`
section to MiSTer.ini and tells you which game data it found. It saves a dated copy of MiSTer.ini first.

- Run `cvs2_setup` again to update from a newer package, and after you update Pinedra.
- Or run `cvs2_update` from the Scripts menu to update over the network. It downloads the latest release, checks it
  and installs it. If the download fails, nothing changes.
- `cvs2_setup.sh --uninstall` removes everything except your game data and saves.

Apart from MiSTer.ini, it only writes these:

    /media/fat/MiSTer_CVS2                  the MiSTer main that starts the game on Pinedra's core
    /media/fat/_Other/CVS2 Arcade (Pinedra).mgl      the menu entries
    /media/fat/_Other/CVS2 Arcade USA (Pinedra).mgl
    /media/fat/_Other/CVS2 Dreamcast (Pinedra).mgl
    /media/fat/Scripts/cvs2_setup.sh
    /media/fat/Scripts/cvs2_update.sh
    /media/fat/games/cvs2/                  the game (cvs2-pinedra, bin/), this README, licenses/, logs/

## The game's data

No game data comes with it. You need at least one of these:

- The arcade: MAME's `cvs2mf` set (GDL-0007A, Japan), its `cvs2` set (GDL-0008, the US disc) or both, in
  `games/cvs2/roms/cvs2`. That's the CHD, `gdl-0007a.chd` or `gdl-0008.chd`, plus `cvs2gd.zip` (or `cvs2.zip`),
  which is the same for both. An already decrypted `SNKGD_SL.BIN` works too.
- The Dreamcast: your own Japanese disc in `games/cvs2/disc`, as a `.chd`, a `.gdi` with its tracks, a `.cue` with
  its `.bin`s, an `.iso` of track 3, or its files (`1ST_READ.BIN` and the rest). Once the game is running, it reads
  the disc into memory in the background (under a minute for a CHD), so loads stay smooth.

The first start of each arcade disc turns its CHD into a plain image next to it, so later loads are quick. It takes
about two minutes and 159 MB of space. After that you can delete the CHD and the zip.

The data can also go on a USB drive or a network share, in the same folders. The game itself and your saves stay on
the SD card. To use some other folder, set `CVS2_ROM=` or `CVS2_DC_DISC=` in `games/cvs2/env.txt`.

The Dreamcast version can play in English with Derek Pascarella's
[translation patch, release 1.2](https://github.com/DerekPascarella/Capcomvs.SNK2-EnglishPatchDreamcast/releases/tag/1.2).
Put its `.dcp` file next to your disc (the patch file, not a patched disc). The next Dreamcast start installs it and
plays in English from then on. Your disc isn't changed, but its folder has to be writable. `language = ja` in
`games/cvs2/cvs2.cfg` goes back to Japanese.

In the menu, under _Other, "CVS2 Arcade (Pinedra)" starts the arcade game, "CVS2 Arcade USA (Pinedra)" the US disc
and "CVS2 Dreamcast (Pinedra)" the Dreamcast version. If something's missing, the game says so and goes back to the
menu, and `games/cvs2/logs/last-run.log` has the details.

Each arcade disc keeps its own saves and plays like its own board: the Japanese disc as Japan and the US disc as the
USA. In `games/cvs2/cvs2.cfg`:

- `version = 0008`: "CVS2 Arcade" plays the US disc when you have both
- `country = usa` or `japan`: use this country for both discs (Fightcade's board is Japan's). Changing it resets
  the arcade's settings once. It's also **Region** on the Game settings page below.

## Controls

Set the buttons once in the OSD (System, Define joystick buttons), like for any core. It asks for the game's own
buttons in order: LP, MP, HP, LK, MK, HK (light, medium and heavy punch, then kick), Coin, Start, Test and Service,
then HP2 and HK2, then Pause. HP2 and HK2 are a second heavy punch and kick for an eight-button stick or pad (L2 and
R2, say). Test opens the arcade's own test program.

A pad you haven't set up yet plays like the cabinet, Y X L over B A R:

| Button      |                            |
|-------------|----------------------------|
| D-pad       | move                       |
| Y, X, L     | light, medium, heavy punch |
| B, A, R     | light, medium, heavy kick  |
| Select      | coin                       |
| Start       | start                      |

Test, Service, HP2, HK2 and Pause aren't on any button until you set them. The first pad is player 1's, the second player
2's.

A button map from an older version of this game carries over at the next start (L2 becomes HP2, R2 HK2, L3 Test
and R3 Service). The maps are in `config/inputs`.

The arcade's test program uses player 1's controls, like on the cabinet, and its EXIT goes back to the game.

## The OSD

F12 (or your pad's OSD button) opens it.

The analog video settings belong to Pinedra. You set them once for all its games in Pinedra Collection, under
Settings, Display: 31 kHz 480p or 15 kHz, interlaced or progressive at 15 kHz, 60 or 50 Hz (the game is made for
60), and which output the frame rate follows.

The game's own settings are in its options menu or the arcade's test program. Everything else is in
`games/cvs2/cvs2.cfg`, which the game writes on its first start with every setting commented out and a note on each.
To change one, remove the `#` at the start of its line and set the value. New versions add new settings to the end
and leave your lines alone.

`log = off` writes no logs (`logs/last-run.log` and `logs/wrapper.log`) and leaves the old ones as they are. Saves and
settings are still saved. Turn it back on before you report a bug.

- `sound_limit = off`: let the sound clip where loud voices meet the music, like the arcade board's own mix (it's on
  by default)
- `unlock = all`: open every hidden fighter, from the next start. On the arcade that's Evil Ryu, Orochi Iori, Shin
  Akuma and God Rugal; on the Dreamcast, Shin Akuma, God Rugal, the hidden stages and the options' secrets. The
  memory card only keeps what you've really won. It's also on the Game settings page below.
- `match_type = 3on3` (or `single`): the arcade's other match types. 3 on 3 is three equal fighters each. Single is one
  each, first to two rounds. `ratio` is the normal game.
- `boss_rush = on`: fight the bosses one after another when you play alone, with no continues.
- `osc = HOST:PORT`: send the fight's state over the network, for a scoreboard or stage lights on another machine
  (OSC.md in the source lists the messages). Off by default.
- `crop = 24`: cut lines off the top and bottom (any number up to 120), so the rest fills more of an HDMI screen.
  It applies from the next start. Leave it off on a CRT, where it stretches the picture taller instead. It's also
  on the Game settings page below.
- `rate`, `vsync` and `vrr`: the speed, below.

And in `games/cvs2/env.txt`:

- `PND_240P=1`: for a 15 kHz CRT, draw the game in 240 lines without interlace (`PND_240P=0` turns it off)

The game adds these lines at the end of the OSD's page:

- **Pause** stops the game, with PAUSED on screen and the sound off, until you pick **Resume** (same line) or press
  the Pause button. Not in netplay, while a replay plays, or in the test program.
- **Game settings** has the arcade test program's settings, on two pages. They're saved the same way the test
  program saves them.
  - Page 1, the game rules: difficulty, damage, timer speed, game speed, **Match type** and **Boss rush** (above),
    then free play, continue, join-in and event.
  - Page 2: sound, demo sound and **Volume** (0 to 100, `volume` in `cvs2.cfg`), then **Palettes** (custom
    colours, below), **Unlock bosses** (`unlock`,
    above), **Crop** (above), **Region** (the board's country, above), **Test menu** (opens the arcade's test
    program) and **Default settings**.

  To change page, pick the line above the footnote, or press left or right on Back. Free play and the volume change
  straight away, and so do the palettes. Unlock bosses and Boss rush work from the next game. The settings marked
  `*` take effect when the game starts. Change one and it shows "(new)", then pick **Restart to take the changes** at the bottom of
  the page. Settings you can't change right now are greyed out: in netplay, while a replay plays, or in the test
  program. The Dreamcast version keeps its game settings in its own Options, so its page has just the volume,
  palettes, unlock bosses, boss rush and crop.
- **Netplay**, below.
- **Restart the game** starts just the game again, not the MiSTer. In netplay it leaves the session first.

### Custom colours

You can give the fighters your own colours, from indexed PNGs like the ones PalMod and most galleries save.

1. Make a folder named `palettes` in `games/cvs2`.
2. Put the PNG in it, named after the fighter and the button you pick them with: `iori-hp.png`. The buttons are `lp`,
   `mp`, `hp`, `lk`, `mk`, `hk`, `ppp` and `kkk`. Plain `iori.png` is used for every button that has no file of its own.

In netplay, you and the other player see each other's colours. You don't need any files to see theirs. **Palettes** on
the Game settings page chooses between everyone's colours (All), only yours (Mine), or none (Off). You can change it
during a match.

### Speed

The game runs at 59.94 frames a second, the Dreamcast's speed, with the TV's refresh set to match. To change it, set
`rate` in `games/cvs2/cvs2.cfg`:

- `rate = arcade`: 59.79, the arcade board at 31 kHz
- `rate = arcade15`: 59.01, the arcade board at 15 kHz
- `rate = 57` to `61`: any rate in that range

The analog output follows the rate, but HDMI doesn't, and with vsync on the game waits for HDMI even with no cable
plugged in. So on a CRT you'd drop a frame now and then. To fix that, pick one:

- `vsync = off` in `cvs2.cfg`: the game keeps its own time
- `vsync_adjust=1` (or `2`) under `[CVS2 Pinedra]` in MiSTer.ini: HDMI follows the game
- `vrr = on` in `cvs2.cfg`, for a FreeSync TV on HDMI: each frame shows as soon as it's ready

If you start the game from Pinedra Collection (release 20261128 or later), its Frame rate setting picks the rate
instead and overwrites the `rate` line each time. The cfg's own `rate` only counts when you start from the menu
entries under _Other.

To play it like the arcade, put this in `games/cvs2/cvs2.cfg`:

```
rate = arcade
vsync = off
sound_limit = off
```

and pick 31 kHz 480p in Pinedra's Display settings. For the board at 15 kHz, use `rate = arcade15` with Display's
15 kHz, interlaced, and 240p off: the board drew 480 lines interlaced, not 240p. From Pinedra Collection, pick the
same Frame rate there. `games/cvs2/logs/last-run.log` has a line starting `pinedra: the analog output at` that shows
the rate the CRT got.

### Other video settings

For a TV with only S-Video or composite, set `vga_mode=svideo` or `vga_mode=cvbs` in MiSTer.ini (with
`vga_scaler=0`), and 15 kHz in Pinedra Collection's Display settings.

If your board's HDMI chip makes the OSD or the core lag, MiSTer.ini's `spd_quirk` (1 to 3) works in the game too,
under `[MiSTer]` or `[CVS2 Pinedra]`. It's off unless you set it. 3 is safe without Direct Video and a scaler made
for the MiSTer. `games/cvs2/logs/wrapper.log` says `spd_quirk=N` when it's on.

## Netplay

Two players over a LAN or the internet, against another MiSTer or a PC on the same release. Press F12, then go to
the Netplay page:

- **Play online:** opens the lobby on the game's own screen, where you find someone to play. The first time, scan the QR
  code with your phone and sign in. Move with the stick; button 1 or Start chooses and button 2 goes back. You can host a
  game and keep playing while you wait. **Connection** is on Relay, which keeps your IP address from the other player.
  If the relay is ever off, it asks you both before playing directly. Finished games are listed on the lobby's website,
  with your name only if you chose that when you signed up.
  To leave a match, hold Start and Coin, or use this page.
- **On screen:** what a match from the lobby shows at the top: nothing, names, names and ping, or all.
- **Host a game:** the game restarts and waits (UDP port 7000), and the page shows a code to give the other player.
- **Join on this network:** joins the first game hosted on your network.
- **Join with a code:** enter the host's code, one character at a time.
- **Mode** and **Input delay:** leave them on Rollback and Auto, which suit a LAN and the internet alike. Auto (prefer
  delay) gives a long-distance match fewer corrections for a little more delay, and Auto (prefer rollback) does the
  opposite. Your delay only changes your own screen. Delay mode is for a wired LAN tournament. The page explains
  each choice. Settings kept by an earlier release go back to these defaults once.

Both players start a fresh game with the host's game and settings, and no saves are read or written. Your own game
comes back when the session ends. Netplay's settings are kept in `games/cvs2/netplay.txt`. The connection is
encrypted, and only someone with your code can join over the internet.

## The ARM's clock

While the game runs, the Pinedra driver speeds the ARM up to 1000 MHz and puts it back when the game ends. That's
what keeps the arcade version at full speed; at the MiSTer's usual 800 MHz a fight runs a bit slow. If your board
doesn't like 1000 MHz (the game hangs or the MiSTer stops answering), set `PND_CPU_MHZ=800` in
`games/cvs2/env.txt`.

## Lurches and dropped frames

The game needs nearly all of one of the ARM's two cores. Anything else that takes time on it makes the game drop
frames, from small hitches to big lurches. Known causes:

- Danik's Hybrid Ports
- older versions of Zaparoo and of Pinedra; update them
- certain Bluetooth pads, keyboards and adapters. A wired pad, or the pad's own USB dongle, avoids it

If you still see lurches, please post `games/cvs2/logs/last-run.log` in a GitHub issue. It lists your devices and
the programs running, and for each lurch, what took the time.

## Quitting

Hold Start and Coin for two seconds: the game ends and the MiSTer's menu comes back. Or choose Core in the OSD's
System page and load another one.

## Licences

The game's port is under the licence in `licenses/LICENSE.txt`. MiSTer_CVS2 is built from Main_MiSTer and is under
the GNU AGPL 3.0; its source is in `licenses/MiSTer_CVS2`. Pinedra GPU is © its author and is not included.
Netplay uses GekkoNet, zpp_bits and Monocypher, whose licences are next to it in `licenses`.
