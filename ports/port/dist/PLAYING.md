# Capcom vs. SNK 2: playing

`cvs2.exe` plays both the arcade game and the Dreamcast version. `cvs2dc.exe` plays only the Dreamcast one. On
Linux the `.AppImage` plays both. No game data comes with it, so you'll need your own.

## The game's data

**The arcade.** Put MAME's set in a `roms/cvs2` folder beside the executable. Either disc works, or both:

- `cvs2mf` (GDL-0007A, the Japanese disc): `gdl-0007a.chd`
- `cvs2` (GDL-0008, the US disc): `gdl-0008.chd`

Add the zip with the PIC, `cvs2gd.zip` (or `cvs2.zip`). It's the same for both discs. The CHD can also sit in its own
`cvs2`, `cvs2mf` or `cvs2gd` folder in there, the way MAME keeps it. A decrypted `SNKGD_SL.BIN` (`SNKGD_SL_0008.BIN`
for the US disc) works too.

The first time, the game decrypts the CHD into a `.BIN` file beside it, with a progress bar. That takes a few
seconds to a minute, and only happens once.

**The Dreamcast.** Put your own Japanese disc (T-1249M) in a `disc` folder beside the executable. Any of these work,
and the game reads them as they are:

- a `.chd`
- a `.gdi` with its track files
- a `.cue` with its `.bin` tracks (Redump's set)
- an `.iso` of track 3, or track 3's `.bin` on its own
- the disc's files, already extracted (`1ST_READ.BIN` and the rest)

**Somewhere else.** Set `arcade = ...` or `dc = ...` in `cvs2.cfg`, or give the folder on the command line, like
`cvs2 --dc D:\games\cvs2-disc`.

If the game finds both versions, it asks which one to play. Pick with left and right (or the mouse), then press A or
Enter. B or Escape quits. It remembers your answer as `mode` in `cvs2.cfg`; take that line out to be asked again.

If something's missing, the game tells you what and where. Put it there and press A or Enter. It all happens in the
game's own window, so it works with a controller in Steam's Game Mode.

## Keys

|                 | Player 1        | Player 2        |
|-----------------|-----------------|-----------------|
| move            | arrows          | I J K L         |
| punch (L, M, H) | A S D           | R T Y           |
| kick (L, M, H)  | Z X C           | F G H           |
| start           | 1               | 2               |

- 5: coin. 9: service.
- F1: the menu, on four tabs. On a pad, hold the right shoulder and press Back, or click both sticks (L3 and R3).
  Tab, or a shoulder button on a pad, changes the tab. Shift+Tab goes back. Escape (B on a pad) closes the menu.
  The mouse works too: click a tab or a row, click a value to change it (the `<` goes back, a right click too), or
  turn the wheel over it.
  - CONTROLS: press Enter on a control, then press the key or button you want for it, and then for each control
    below it in turn, down to COIN. F2 skips one, Escape or F1 finishes. On a pad, hold Back until the row says
    SKIP, or Start until it says FINISH, and let go (a quick press sets them like any other button). Delete puts a
    control back to its default.
    DEFAULT CONTROLS puts back all of one player's.
  - SETTINGS: the menus' language, free play, UNLOCK BOSSES, BOSS RUSH, MATCH TYPE, REGION, the test menu, REMIND ME
    and a restart. A setting marked `*` takes effect from the next start. Change one and it shows (NEW), and RESTART
    THE GAME becomes RESTART TO TAKE THE CHANGES.
  - DISPLAY: the renderer, the picture, PALETTES (custom colours, below), the scale and full screen, and the game's
    speed (RATE), VSYNC and VRR. These work right away.
  - SOUND: the volume, where the sound goes, and LIMIT.
  - NETPLAY: host or join a game, and its mode and input delay (see [Netplay](#netplay)).
- F5 in the menu, or Y on a pad: English or Japanese menus (日本語 / English). The button at the top right does the
  same. The menus start in your computer's language. On the MiSTer it's button 3 in the lobby.
- F2: the arcade's test button. It opens the arcade's own test menu (its settings, book-keeping and board tests),
  using player 1's controls. Pick EXIT to go back to the game.
- F3: frame times. In a netplay match, it changes what shows at the top instead: nothing, names,
  names and ping, or all.
- P or Pause: pause, and press again to carry on. P only works if no control uses it. Not in netplay.
- F9: switch between the arcade and the Dreamcast.
- F10: scaling (integer, fit, stretch).
- F11 or Alt+Enter: full screen.
- Escape: quit.

Controllers: the first one plugged in is player 1, the second is player 2.

| Button                 |                     |
|------------------------|---------------------|
| d-pad, left stick      | move                |
| West (X), North (Y)    | light, medium punch |
| left or right shoulder | heavy punch         |
| South (A), East (B)    | light, medium kick  |
| left or right trigger  | heavy kick          |
| Start                  | start               |
| Back                   | coin                |

On an arcade stick the top row punches and the bottom row kicks, like on the cabinet.

## Settings

Most settings are in F1 while you play. All of them live in `cvs2.cfg` beside the executable. The game writes that
file the first time it starts, with every setting commented out and a short note on each. To change one, remove the
# at the start of its line and set the value. New versions add their new settings to the end and leave your lines
alone.

### Renderer (`renderer`)

- `gpu` (default): the graphics card draws the game at your screen's resolution, so it's sharp. Needs Vulkan or
  Direct3D 12.
- `gl`: OpenGL (2.1 is enough), for an older card. Also sharp, but without the `aa`, `sprites` and `hud` settings.
- `soft`: the CPU draws the game at the arcade's own 640 by 480. For a PC whose graphics card can't run it. You'll
  want four or more CPU cores.

If one can't start, the game falls back to the next one by itself. F1's RENDERER row shows which one is drawing.

### Picture, on the GPU or GL (`resolution`, `aa`)

- `resolution = auto` (default): draws at the size it's shown on screen. That's 1280 by 960 full screen on a
  1080p display.
- `resolution = 1` to `12`: draws at that many times 640 by 480. `1` is the arcade's own size and the easiest on a
  slow card.
- `aa = 1` to `4` (GPU only): draws that many times larger again and shrinks it down, for smoother edges. Each step
  is a lot more work for the card. `1` is off.

F1's PICTURE row shows the size it's drawing at.

### Picture, in software (`render`)

- `exact` (default): every pixel as the arcade draws it.
- `fast`: no texture smoothing. A bit faster.
- `lite+fast`: very close to exact, and faster than `fast`.
- `fast+half`: drawn at half size. Much faster, but small text blurs.
- `lite`, `half`: the same without `fast`, so they keep texture smoothing.
- `nofog`: no fog.
- `nosort`: doesn't sort see-through effects pixel by pixel.

### Sprites (`sprites`, GPU only)

How the characters and other flat pictures look when drawn larger:

- `sharp` (default): crisp pixels at any size.
- `smooth`: smoothed pixels.
- `pixel`: no smoothing at all.
- `arcade`: the arcade's own filtering.

### HUD (`hud`, GPU only)

The timer, gauges, text and menus:

- `arcade` (default): the arcade's own pixels.
- `smooth`: smoothed.
- `sharp`: the same as the sprites.

### Custom colours (`custom_colors`)

You can give the fighters your own colours.

1. Find or make a PNG of the fighter in the colours you want. It has to be an indexed PNG, which carries its own list
   of colours. PalMod saves these, and so do most galleries. Save the original picture, not a screenshot or a preview.
2. Put it in a folder named `palettes`, beside `cvs2.cfg`.
3. Name it after the fighter and the button you pick them with: `iori-hp.png`. The buttons are `lp`, `mp`, `hp`, `lk`,
   `mk`, `hk`, `ppp` and `kkk`. Plain `iori.png` is used for every button that has no file of its own.

In netplay, you and the other player see each other's colours, with nothing to download. F4, or PALETTES under
DISPLAY, picks whose you see:

- `all` (default): everyone's.
- `mine`: only yours.
- `off`: nobody's. Yours aren't sent to the other player either.

If a file isn't used, `cvs2.log` says why.

### The window

- `scale` (also F10 or F1's SCALE): how the picture fits the window.
  - `integer` (default): the largest whole multiple of 640 by 480 that fits. Every pixel of the art stays the same
    size, like on the arcade's monitor.
  - `fit`: as large as fits, at 4:3. Some pixels come out a little wider than others.
  - `stretch`: fills the whole window.
- `pillars`: what goes around a smaller picture. `on` (default) shows CvS2's diamonds, `off` shows black.
- `fullscreen` (also F1's FULL SCREEN):
  - `off` (default): a window.
  - `desktop`: the whole screen, at your desktop's settings.
  - `exclusive`: the whole screen in the game's own display mode, picking a high refresh rate for the least delay.
    Alt+Tab gives the desktop its mode back. On Wayland you get `desktop` instead.
- `fullscreen_kind`: which full screen F11 and Alt+Enter use. The game keeps the last one you picked here.
- `refresh = 60`: makes exclusive full screen use 60 Hz. `auto` is the default.
- `vrr` (or F1's VRR): variable refresh (G-Sync, FreeSync) in exclusive full screen. `auto` (default) asks NVIDIA's
  driver. With another card, set `on` if your display has it turned on, or `off` if it doesn't.
- `vsync` (or F1's VSYNC): `auto` (default), `on`, or `off` to stop waiting for the display. With it off the picture
  may tear.
- `rate` (or F1's RATE): how fast the game runs. The sound follows it. Not changeable during netplay.
  - `dc` (default): the Dreamcast's speed.
  - `arcade`: the arcade board's speed, a touch slower.
  - `arcade15`: the board on a 15 kHz arcade monitor, slower again.
  - or a number of frames a second, from 57 to 61.
- `dc_rate`: the Dreamcast version's own speed. F1's RATE sets it when you're playing that version. Without it, the
  Dreamcast version runs at `rate` too.

With exclusive full screen on a G-Sync or FreeSync display, every frame is shown once, at the game's own speed. A
normal 60 Hz display shows a frame twice now and then.

### Arcade disc (`version`)

If you have both arcade discs, F1's ARCADE DISC picks one, from the next start:

- `auto` (default): GDL-0007A.
- `0007a`: GDL-0007A, the Japanese disc.
- `0008`: GDL-0008, the US disc.

`cvs2 --version 0008` picks one for a single run.

### Free play (`freeplay`, the arcade)

`freeplay = on` (or F1's FREE PLAY) lets you start games with START, no coins. It works right away.

### Match type (`match_type`, the arcade)

The arcade has three kinds of match, which it normally hides behind passwords in the test menu. F1's MATCH TYPE sets it
too. It takes effect from the next start.

- `ratio`: the normal game. Your team shares 4 points.
- `3on3`: three fighters each, all of equal strength.
- `single`: one fighter each, first to win two rounds.

On the Dreamcast, pick it in the game's own menus.

### Boss rush (`boss_rush`)

`boss_rush = on` (or F1's BOSS RUSH) makes your games against the computer a run of bosses that ends with Shin Akuma or God
Rugal. There are no continues. It works from the next game, with any match type. On the Dreamcast it's for arcade mode.
It's off in netplay.

### Country (`country`, the arcade)

The country the arcade board is set to. It changes the text and a few rules, like the fighters' Japanese names or
the US warning screen. It takes effect from the next start. F1's REGION sets it too.

- `auto` (default): follows the disc. GDL-0007A plays as Japan, GDL-0008 as the USA.
- `japan` or `usa`: that country, for both discs.
- `export`, `korea` or `australia`: the board's other countries, in English. Korea gets the ASIA title screen and a
  harder default difficulty.

Fightcade's board is set to Japan. Changing the country resets the arcade's own settings (the test menu's) once.

### Unlock (`unlock`)

`unlock = all` (or `on`, `yes`, `1`, or F1's UNLOCK BOSSES) opens everything the game keeps hidden, from the next game
on. `earned` (the default, also `off`) keeps only what you've won. The log says which one each game is using.

- On the arcade: Evil Ryu, Orochi Iori, Shin Akuma and God Rugal on the select screen. The arcade never lets anyone
  pick them.
- On the Dreamcast: Shin Akuma, God Rugal, the two hidden stages and the options' secrets, like groove edit, the
  extra options and the full music test.

Your memory card still only keeps what you really won. A groove saved over 4000 points stays out of network games,
as in the original.

### Language (`language`, the Dreamcast)

The Dreamcast version can play in English with Derek Pascarella's English translation patch, release 1.2
(https://github.com/DerekPascarella/Capcomvs.SNK2-EnglishPatchDreamcast/releases/tag/1.2). Download its `.dcp` file
and put it in `disc` or beside the executable. Don't patch the disc yourself.

The next time the game starts, it asks whether to install it. It keeps the English files in `CVS2ENG.PAK` in `disc`
and leaves your disc untouched. You can delete the `.dcp` afterwards.

- `language = en`: English (installs the patch first if its `.dcp` is there).
- `language = ja`: Japanese.

F1's DC LANGUAGE sets it too, from the next start. The patch only works on the Japanese disc, version 1.001 as
Redump has it. Any other disc, or one that's already patched, plays as it is.

### OSC output (`osc`)

`osc = HOST:PORT` (or just `HOST`, for port 9000) sends what's happening in the fight to another program, for a
scoreboard, stage lights or visuals. It sends each side's character, health, gauges, groove and rounds, plus the
clock. It's off by default. OSC.md in the source lists the messages.

### The log

Each run writes `cvs2.log` next to the game: the data it found, the renderer, the controllers, and why it stopped, if
it does. The run before is kept as `cvs2.old.log`. If the game freezes for 5 seconds or more, the log says where it
was stuck. If it crashes, the log says where, and on Windows `cvs2-crash.dmp` is written next to it. Attach `cvs2.log`
(and `cvs2-crash.dmp`, if there is one) to a bug report.

`console = yes` (Windows) also opens a console window showing the log as it's written. Off by default.

`log = off` writes no log and no crash dump, and leaves the old ones as they are. Saves and settings are still saved.
For one run, set `CVS2_LOG=off` instead. Turn it back on before you report a bug.

## Netplay

Two players can play over a LAN or the internet, each with their own player 1 controls. It uses
[GekkoNet](https://github.com/HeatXD/GekkoNet). The other side can be a PC, a Linux machine, a MiSTer or a New 3DS
(delay-based only; see 3DS.md).

Both players need the same release and the game data for whatever the host is playing. Netplay always starts from
the game's defaults and doesn't touch your saves. The host's match type, unlock, free play and country settings are used, and boss rush is off.
**Play online** has the match type and the bosses in its own settings, and shows what each host has chosen
(+B means the bosses are unlocked). F1, F2,
F9 and the pause are off during a match; Escape leaves.

Matches from **Play online** go through our relay, so the other player can't see your IP address. In every other kind of
match they can, so only play those with people you trust, or use a relay of your own (below).

**From the game:** press F1 and go to the **NETPLAY** tab.

- **Play online:** the lobby, where you find someone to play. The first time, scan the QR code or open the address
  shown, and sign in. You see everyone who's there and whether they're hosting, idle, busy or
  playing. Join someone who's hosting, challenge someone who's idle, or host a game and keep playing while you wait.
  Turn **Challenges** off to show as busy. If you turn someone down, they have to wait before asking again: 5
  seconds, 5, 10, then 30 each time. You can also ignore them, for this session or forever, when they ask or by picking
  them in the list. Pick them again to stop ignoring them. When someone wants to
  play, you choose **Play** or **Not now**. The pings by each game are
  guesses from where you both are: through the relay, then direct in brackets. The real one shows in the match. After a match you're both back in the lobby. **Connection** is how your
  matches connect: **Relay** hides your IP address. **Direct** can have a lower ping, but you can see each other's IP
  address. It's only used when you've both chosen it. When direct would be much better, you can also pick **Join direct**
  for that match alone, and the other player picks **Play direct** or **Play by relay**. If the relay is ever off, the game asks you both if you'd like to play
  directly instead, and only goes ahead if you both say yes.
- **Private lobby:** in the lobby, pick **Private lobby** to make one, and give your friends its code. They pick
  **Private lobby** too and put the code in. Only the players in it see each other, and you stay in it between matches
  until you leave. A code is also a combo of eight moves, like up, up, down, HK: pick **Enter a combo** and do it with
  the buttons you play with. On a PC, CTRL+C copies both and CTRL+V pastes either. It closes ten minutes after
  everyone's gone, or after two hours with no match and nobody new. Its games aren't listed on the website: only the
  two who played can see them, on their account's **Your matches** page.
- **Your sign-in** is in `lobby.key` next to the game. Don't share that file, or a copy of the folder with it in.
- **Game stats:** games you finish from **Play online** are listed on the lobby's website: who played, who won, and each
  round's result, time left and longest combo. The player you fought always sees your name. Only game stats and your player name are shown, never your email or
  anything private. You choose whether to show your name when you sign up, and you can change it on your account page. If
  you don't, you're "Anonymous".
- **Host:** the game waits, showing your code. Ctrl+C (or Y on a pad) copies it. Send it to the other
  player. On the same network they don't need it.
- **Join on this network:** joins the first game hosted on your network.
- **Join with code or IP:** paste (Ctrl+V) or type the host's code, or an `IP:PORT`, and press Enter. On a pad, press
  A, then build the code one character at a time with up and down. A code you copied earlier is already filled in.
- **Mode** and **Input delay:** see "Which settings?" below. The defaults suit most matches.
- **Show stats:** each player's name and connection, at the top of the screen. Choose none, names,
  names and ping, or all. F3 goes through them during a match. The ping is green up to 60 ms, yellow
  up to 120 and red above that. `R` is how many frames rollback just had to guess, and `D` is the input delay in frames.

If a router blocks the joining player, their screen shows a code of its own. The host pastes it into **Their code**,
and then both routers let each other through.

**From the command line** (handy for shortcuts, launchers and chat bots; on Linux use the AppImage instead of
`cvs2`):

- `cvs2 --host` or `cvs2 --host PORT`: host.
- `cvs2 --join CODE`, `cvs2 --join IP:PORT` or `cvs2 --join lan`: join.
- `cvs2 cvs2://join/CODE`: opens the F1 menu's NETPLAY tab with the code filled in. Press Enter to join. A
  `cvs2://` link handler can pass this to the game.

**In `cvs2.cfg`**, for a machine that should always host or join:

- `net_host = 7000`: host on that port at every start.
- `net_join = lan`, `net_join = CODE` or `net_join = IP:PORT`: join at every start.
- `net_peer = CODE` (host): the joining player's code, if their router blocks them. Set it and start again.
- `net_stun`: the server that tells the host its public address for the code (Google's by default). `off` asks
  none.
- `net_open = on`: lets anyone who finds your port join by address. Only needed if you forward the port on your
  router and want people to join by IP. On a LAN or a VPN (Radmin, Hamachi) you don't need it.
- `net_relay = ADDRESS`: host through a relay (someone's server running `cvs2-relay`). Your code becomes the
  relay's, so the other player never sees your address. A relay also gets past routers that block a direct game.
- `net_mode = delay`: Delay, with no rollback (see below).
- `net_delay`: `auto` (the default), `auto_delay` (prefer delay), `auto_rollback` (prefer rollback), or a fixed 0 to
  10 frames (see below).
- `net_challenges = off`: in the lobby, nobody can challenge you unless you host.
- `menu_language`: the menus' language, `en`, `ja` or `auto` (the computer's, the default).
- `net_stats`: what shows at the top of a match: `off`, `names`, `ping` (names and ping) or `all` (the default).
- `net_delay_most`: the most delay plain `auto` picks. 2 by default, or 3 on a screen of 120 Hz or more, which shows
  each frame sooner, so the extra frame feels about the same.
- `net_prediction`: how many frames rollback can guess ahead (8 by default).
- `net_saving = full`: rollback keeps every frame, guessed or not. By default it keeps only the frames where both
  players' inputs are known, so each frame costs about the same, even on a laggy link. Both sides have to pick
  `full` for it to be used.

A code is new every time you host, and only someone with it can join from the internet. Give it only to the person
you're playing, and keep it off your stream.

The match is encrypted. If the two games ever fall out of step (different builds, or a cheat), the match stops and
tells you. At the end, the screen says how often the other side's inputs stalled, which points to a bad connection or
a lag switch.

**Which settings?**

Leave Mode on **Rollback** and Input delay on **Auto**. That suits a LAN, a good connection and a far one.

In rollback, your input shows after a few frames of delay. The game guesses the other player's input until it
arrives, and corrects the picture if the guess was wrong.

- **Auto** picks your delay from the ping before each round: 1 frame on a LAN, and up to 2 (3 on a screen of 120 Hz
  or more) over the internet.
- **Auto (prefer delay)** goes up to 6 frames, enough to cover a long trip. The game feels heavier, but there are
  far fewer corrections. Good for long distances.
- **Auto (prefer rollback)** stays at 1 frame. The game feels snappy, but on a long trip the characters jump more
  when they're corrected.
- **0 to 6** keeps it fixed.

Your delay only changes your own screen. The other player's game is the same whatever you pick, so each of you can
choose your own.

**Delay** makes each frame wait for the other player's input. Nothing is ever corrected, but a late packet
pauses the game. It's for a wired LAN tournament, with Input delay on 1. If either side picks it, both play it, with
the longer of the two delays. A 3DS always plays this way.

Both play at the slower side's speed.

**Running a relay:** on a 64-bit Linux server, grab `cvs2-relay-linux-x86_64` from the release page and run it. It
needs nothing else. Open UDP port 7100 and ports 40000-40999 to it. `--help` shows the other options. The Windows and
Linux packages come with one too.

## Sound

The sound comes from the game's own sound driver, just like the board. Where loud voices meet the music, the board's
mix clips.

- `sound_limit = on` (or F1's LIMIT): keeps the sound from clipping. Off by default, so you hear the board's
  mix exactly.
- `audio_device` (or F1's OUTPUT): plays on another output. Give its name, or any part of the name that only
  that output has. If it's missing or unplugged, the default output plays and the log lists the names.
- `audio_exclusive` (Windows, or F1's MODE): `off` (default) shares the output with other programs. `on`
  takes it for the game alone, for less delay.
- `volume` (or F1's VOLUME): from 0 (off) to 100 (the default). In exclusive mode some sound cards ignore
  Windows' volume, so turn the game down here.
- To start with no sound at all, set `CVS2_SOUND=0` before running the game.

In exclusive mode, other programs on that output go quiet while you play, and come back when the game is paused (F1)
or in the background. You don't need to close an ASIO host on the same card.

Sometimes exclusive mode is refused, for example when another program already holds the output or it's running at a
different sample rate. The game then shares the output, and the log says why. F1's MODE shows EXCLUSIVE, SHARED
or SHARED (EXCLUSIVE REFUSED).

## As the arcade

These settings in `cvs2.cfg` get you closest to a real cabinet:

```
rate = arcade
fullscreen = exclusive
vrr = on
scale = integer
pillars = off
renderer = gpu
resolution = 1
aa = 1
hud = arcade
# your sound card's own output, as F1's OUTPUT or the log names it, e.g.
audio_device = Output 1/2
audio_exclusive = on
```

- **Speed:** `rate = arcade` is the board's speed on a normal arcade monitor. Use `arcade15` for a 15 kHz monitor.
- **Every frame shown once:** use exclusive full screen with `vrr = on` on a G-Sync or FreeSync display.
- **The board's pixels:** `scale = integer` keeps every pixel the same size, with black around it like a cabinet's
  bezel. `resolution = 1` and `aa = 1` draw at the board's 640 by 480, 3D included. `resolution = auto` keeps the
  2D the same and only sharpens the 3D.
- **Sound in time with the picture:** pick your card's own output in F1's OUTPUT, and check that F1's MODE says
  EXCLUSIVE. Shared mode, and virtual devices like Voicemeeter's inputs, add enough delay to hear the sound
  lag behind. If exclusive mode is refused because an ASIO host is running at another sample rate, set the output to
  the same rate (Windows' Sound settings, the output's Properties, Advanced).

## Updates

On PC and Linux, the game checks GitHub for a newer release each time it starts. If there is one, it asks: UPDATE
NOW, LATER, or DON'T REMIND ME. F1 also shows it at the top right on every tab, with UPDATE NOW,
whatever you picked. Press up from a tab's top row to reach it, or click it.

UPDATE NOW downloads the release, checks its signature, installs it over this copy, and restarts the game. Your
settings and saves stay as they are. If anything goes wrong, nothing is changed. The signature is made with a key
that only the maintainer holds, not GitHub, so a package changed on GitHub after it was signed won't install.

The game can't update itself in a folder it can't write to, or on Linux when it isn't run from its AppImage. Then
UPDATE NOW offers the releases page instead.

- F1's CHECK NOW, under SETTINGS, looks for a newer release straight away.
- F1's REMIND ME (or `update_remind = off` in `cvs2.cfg`) turns off the question at the start. F1 still shows a new
  release.
- `update_check = off` stops the check at the start. CHECK NOW still works. A check asks GitHub over HTTPS, so
  GitHub sees your IP address, as with any web page.

## Saves

These sit beside the executable:

- `vmu_save_A1.bin`: the Dreamcast's memory card. It's the same file Flycast uses.
- `eeprom.bin` and `backup.bin`: the arcade's settings and book-keeping.
- `eeprom-0008.bin` and `backup-0008.bin`: the same for the US disc.

## Linux and a Steam Machine

The Linux build is one file, `CvS2-i686.AppImage`. It's a 32-bit program, so it needs the system's 32-bit C
library, FUSE, and the 32-bit Vulkan driver (or the OpenGL one, for GL). SteamOS and Steam install them. Unpack it in
a folder you can write to, like your home folder. The game data, `cvs2.cfg` and the saves all go beside the AppImage.

On a Steam Machine or Steam Deck:

1. In Desktop Mode, unpack it (say into `~/Games/cvs2`) and put the game data in `roms/cvs2` and `disc` there.
2. In Steam, choose Games, "Add a Non-Steam Game to My Library", Browse, and pick the `.AppImage`.
3. Back in Game Mode it's in your library, and the controller works like on a PC.

To always start one version, put `--arcade` or `--dc` in its Launch Options.
