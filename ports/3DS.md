# Capcom vs. SNK 2 on the 3DS

This plays both the arcade game and the Dreamcast version (*Millionaire Fighting 2001*). A New 3DS plays both at full
speed. An original 3DS or 2DS plays both well too, as the CIA. Most testing has been with the CIA, so if `cvs2.3dsx`
doesn't work for you, use the CIA.

No game data comes with it. You need one or more of these:

- MAME's `cvs2mf` set (the Japanese arcade disc, GDL-0007A)
- MAME's `cvs2` set (the US arcade disc, GDL-0008)
- the Japanese Dreamcast disc

The picture shows up a frame later than on the PC, since the 3DS draws one frame while the game runs the next. Your
presses still land on the same frames.

## Installing

Copy the zip's `sd` folder to the root of your SD card. Then install `cvs2.cia` with FBI, or start `cvs2.3dsx` from
the Homebrew Launcher. On an Old 3DS or 2DS, use the CIA: there the 3dsx only has room for the Dreamcast version.

Or install the latest CIA straight from FBI: go to Remote Install, Scan QR Code, and scan this. Then make the folders
below for your game data.

![FBI QR code for the latest cvs2.cia](port/ctr/cia/install-qr.png)

    https://github.com/gibletto/cvs2-naomi-dc/releases/latest/download/cvs2.cia

Sound needs the usual `sdmc:/3ds/dspfirm.cdc`.

## The game's data

    sdmc:/3ds/cvs2/
        cvs2.3dsx
        roms/cvs2/      MAME's gdl-0007a.chd or gdl-0008.chd (or both), and cvs2gd.zip (or cvs2.zip)
        disc/           the Japanese Dreamcast disc: an image of it, or its files
        cvs2.cfg        settings
        cvs2.log        the last run's log

**Arcade discs.** The first time you start one, it decrypts the disc into a single file in `roms/cvs2/`
(`SNKGD_SL.BIN`, or `SNKGD_SL_0008.BIN` for the US disc), with a progress bar on the bottom screen. Leave 160 MB
free for it. This only happens once per disc, and afterwards you can delete the CHD and the zip. If it's interrupted, it
starts over next time.

**The Dreamcast disc.** Put an image of it in `disc/` (a `.gdi` with its tracks, a `.cue` with its `.bin`s, a `.chd`,
or track 3 as an `.iso`; so far only a `.gdi` has been tried), or the disc's own files (`1ST_READ.BIN` and the rest).
The first start packs everything into one file, `disc/CVS2DISC.PAK` (220 MB), because opening lots of separate files
is slow on the 3DS's SD card. Afterwards you can delete the image, or everything in `disc/` except `CVS2DISC.PAK`.

- Packing needs about 230 MB free on the SD card. If there isn't room, the game says so, reads loose files as they
  are, and packs them on a later start.
- Packing loose files shows a "ONE-TIME DISC PACK" screen and takes a few minutes on an Old 3DS.
- If packing fails for some other reason, `disc/CVS2DISC.NO` says why. Delete it to try again.
- `CVS2_DISC_PACK=0` in `env.txt` (in `sdmc:/3ds/cvs2/`) skips the pack and reads the loose files.

The bottom screen uses CvS2's own font, taken from your Dreamcast files or the decrypted arcade disc. Until one of
those is there, it uses the 3DS's plain letters.

**Choosing a version.** With both versions there, it asks which one to play (touch NAOMI or DREAMCAST, or use left,
right and A) and remembers it as `mode =` in `cvs2.cfg`. With both arcade discs, GDL-0007A plays. To change disc,
touch SWITCH on the bottom screen, then NAOMI, then pick the disc (B cancels). That's kept as `version =`, and the
game restarts on the new disc. Each disc keeps its own settings and bookkeeping.

## Controls

| Button            |                                   |
|-------------------|-----------------------------------|
| D-pad, Circle Pad | move                              |
| Y X L (or ZL)     | light, medium, heavy punch        |
| B A R (or ZR)     | light, medium, heavy kick         |
| START             | start                             |
| SELECT            | coin                              |
| SELECT + START    | switch to the other version       |
| SELECT + B        | quit                              |

On the Dreamcast version, Y X L B A R are the pad's X Y L A B R.

The bottom screen also has, for the arcade version only:

- CONTROLS: move the six buttons around. It's kept as `keys =` in `cvs2.cfg`.
- TEST: the arcade's test button. It opens the arcade's test menu (input test, game data, the game's settings) on the
  bottom screen. Up and down choose, light punch picks, and EXIT goes back to the game.
- SERVICE: the arcade's service button, held down while you touch it.

## Settings

`cvs2.cfg` has one `key = value` per line. The first start writes every setting into it, commented out, with its
default and a note. To change one, remove the `#` at the start of its line and set the value. Changes take effect
the next time you start the game. A newer version adds its new settings at the end and leaves yours alone.

- `scale = stretch`: fill the top screen. By default the game is drawn 1:1 in the middle, with CvS2's diamonds in
  the bars on each side. The bottom screen's NATIVE and STRETCH buttons set this.
- `wide = on`: use all 800 columns of the top screen, so the game's 640 show one to one. On by default on a New 3DS.
  The bottom screen's HI RES and LO RES buttons set this.
- `pillars = off`: leave the side bars black.
- `volume = 0` to `100`: the game's volume, under the console's own slider (100, the default, is the arcade's
  own level).
- `sound_limit = off`: let loud voices clip over the music, like the arcade board's own mix. It's on by default,
  which keeps the sound in range.
- `country = usa` or `japan`: the arcade board's country, for both discs. By default (`auto`) GDL-0007A plays as
  Japan, with Japanese names and text, and GDL-0008 as the USA. Fightcade's board is Japan's. Changing it resets the
  arcade's settings once.
- `unlock = all`: open every hidden fighter. On the arcade that's Evil Ryu, Orochi Iori, Shin Akuma and God Rugal; on
  the Dreamcast it's Shin Akuma, God Rugal, the hidden stages and the options' secrets. The memory card only keeps
  what you really won. The default, `earned`, leaves them for you to win.
- `arcade =` and `dc =`: use other data folders.

## Netplay

Play someone over a LAN or the internet, on another 3DS, a PC, Linux or a MiSTer. You need a New 3DS or New 2DS XL.
An Old 3DS or 2DS can't keep up, so the page tells you that instead of starting.

The 3DS only plays delay-based: each frame waits for the other player's input, and nothing is ever replayed.
(Rollback would cost more than a frame's time here.) If the other side is set to rollback, both play delay-based.
Both sides need the same release and the same game data, and both play the host's version.

It's for friendly games, not tournaments. Wi-Fi adds lag and jitter, so expect a frame or two more delay than on a
wired PC or MiSTer. The 3DS screen's speed can't change, so against a slower MiSTer it skips a frame now and then,
spread out evenly, and adds a frame of delay to cover it.

Touch NETPLAY on the bottom screen to pause the game and open the Netplay page:

- HOST ON PORT 7000: host on that UDP port (`net_port`).
- JOIN ON THIS NETWORK: join the first host on your network.
- JOIN BY CODE OR IP: type the host's code (like `600010-302N4H-MASW94`) or `IP:PORT`. The last one you joined is
  kept as `net_last =` and offered again.
- DELAY: frames of input delay, set with left and right. AUTO (the default) picks it from the ping, or set 0 to 10.
  The longer of the two sides' delays is used. It's kept as `net_delay =`.
- BACK (or B): back to the game.

Touch a row, or use up, down and A. A session restarts the game for the match. While it connects, the bottom screen
says what it's doing:

- A host shows its address and port, and then its code to send to the other player.
- A joiner shows the ping, and a code of its own in case the host asks for it.
- Both warn you if a game or player on your network is on another version.
- CANCEL (or B) gives up, goes back to the page and restarts the game on its own.

During the match the bottom screen shows which player you are (the host is P1), the ping and the delay. The other
bottom-screen buttons and SELECT+START are off. LEAVE ends the match and carries on alone; SELECT+B quits. If the
other player leaves, the connection drops or the two games go out of step, the match stops, the game restarts alone,
and the Netplay page says why.

You can also start a session when the game starts, in `cvs2.cfg`:

- `net_host = 7000`: host on that UDP port.
- `net_join = lan`: join the first host on your network. Or `net_join =` a host's code or `IP:PORT`.
- `net_delay`: as above.
- `net_port`, `net_stun`, `net_relay`, `net_open` and `net_peer` work as on the PC (PLAYING.md's Netplay).

If it can't connect, or you cancel, the Netplay page opens. Remove the `net_host` or `net_join` line to start alone
again.

## Building it

See the 3DS section of `ports/README.md` in the source.
