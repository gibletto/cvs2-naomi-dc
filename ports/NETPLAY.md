# Netplay

Play *Capcom vs. SNK 2* against someone else on Windows, Linux, the MiSTer or a New 3DS. This page has two parts:

- **[Playing](#playing)**: the online lobby, private lobbies, and playing with a code or on your own network.
- **[How it works](#how-it-works)**: for anyone reading or changing the code.

## Playing

| Machine | Online lobby | With a code or on your network | Type |
|---|---|---|---|
| Windows, Linux | yes | yes | rollback or delay-based |
| MiSTer | yes | yes | rollback or delay-based |
| New 3DS, New 2DS XL | not yet | yes | delay-based only |

An Old 3DS is too slow for netplay, and the PSP doesn't have it.

**You both need the same version of this port.** If someone in the lobby has another version, you'll see them but you
can't play them until one of you updates. You also both need the game data for whatever the host is playing.

### Signing in

The online lobby is free. On a PC, press F1, go to **NETPLAY** and pick **Play online**. On the MiSTer, press F12 and
look on the Netplay page.

<img src="https://github.com/gibletto/cvs2-naomi-dc/releases/download/1.0.0-rc1/sign-in.png" width="560" alt="The sign-in screen, with a QR code and a code to type">

Scan the QR code with your phone, or open [decomp-lobby.com/link](https://decomp-lobby.com/link) and type the code.
Sign in with Google, or with a code we email you, then pick a player name. You only do this once on each device.

Your sign-in is kept in `lobby.key` next to the game. Treat it like a password: don't share that file, or a copy of
the folder with it in.

### The public lobby

This is where you meet other players.

<img src="https://github.com/gibletto/cvs2-naomi-dc/releases/download/1.0.0-rc1/lobby.png" width="560" alt="The lobby, with players hosting, idle, busy and playing, and a ping beside each">

- **Hosting:** they're waiting for someone. Pick them and choose **Join**.
- **Idle:** they're here but not hosting. You can still **challenge** them.
- **Busy:** they don't want challenges right now.
- **Playing:** they're in a match.

Nobody about? Pick **Host a game** and go back to playing. The game tells you when someone wants to join.

The ping is a guess from where you both are. Green is good (up to 60 ms), yellow is playable (up to 120), and red will
feel laggy.

When someone wants to play, you decide:

<img src="https://github.com/gibletto/cvs2-naomi-dc/releases/download/1.0.0-rc1/challenge.png" width="560" alt="SuperKen from Europe wants to play: play, not now, ignore this session, ignore forever">

If you pick **Not now**, they have to wait a bit before asking again. You can also ignore someone for this session or
forever, and undo it later from the list. Don't want challenges at all? Turn **Challenges** off.

After a match, you're both back in the lobby.

### Private lobbies

A private lobby is just for you and your friends. Nobody else can see it.

<img src="https://github.com/gibletto/cvs2-naomi-dc/releases/download/1.0.0-rc1/private-lobby.png" width="560" alt="A private lobby with its six-letter code and the same code as a combo">

1. In the lobby, pick **Private lobby**, then **Make one**.
2. Give your friends the code. On a PC, Ctrl+C copies it.
3. They pick **Private lobby** too, then **Enter a code**.

If you made the lobby, you can also put someone out. Pick them in the list, then **Kick from lobby**. They can't come
back to that lobby, watch its matches or see its replays, except the ones they played in.

**No keyboard? Every code is also a combo.** Pick **Enter a combo** and do the eight moves with your stick and
buttons.

<img src="https://github.com/gibletto/cvs2-naomi-dc/releases/download/1.0.0-rc1/enter-combo.png" width="560" alt="Entering a friend's combo, with four of the eight moves done">

Up to 32 of you can be in there, and you stay in it between matches. It closes ten minutes after everyone has left, or
after two hours with no matches and nobody new.

### Relay or direct?

**Connection** in the lobby is how your matches connect.

| | Relay (the normal setting) | Direct |
|---|---|---|
| How it goes | through a relay server near you | straight from you to them |
| Your IP address | hidden from the other player | they can see it, and you can see theirs |
| Ping | a bit higher | as low as it gets |
| Routers | works when a router would block you | a router can get in the way |

The relay is [Cloudflare's](https://developers.cloudflare.com/realtime/turn/), with servers all over the world, so it
usually adds only a few ms: two games in the same house had about 8 to 16 ms through it. What the games send each other is
encrypted, so the relay can't read it. If one of you can't reach it, you play through our own relay instead, which can be further
away.

Direct is only used when you've **both** picked it, so only pick it with people you trust. If one of you is on Relay,
you both get the relay. If the relay is ever down, the game asks you both before connecting directly.

The lobby shows both pings, like `235(20)`: the relay first, then direct in brackets. They're guesses from where you both
are. When direct would be much better, you can pick **Join direct** for just that match:

1. You pick **Join direct** (or **Challenge direct**).
2. The other player is told, and picks **Play direct**, **Play by relay** or **Not now**.
3. You only connect directly if you both picked direct. If not, you play by relay.

Your **Connection** setting stays as it was.

### During a match

<img src="https://github.com/gibletto/cvs2-naomi-dc/releases/download/1.0.0-rc1/match.png" width="560" alt="A match, with both players' names and pings at the top">

At the top you see:

- both names
- your ping
- **R**: how many frames rollback just had to guess
- **D**: your input delay, in frames

F3 shows more, less or nothing. On the MiSTer, it's **On screen** on the Netplay page.

To leave a match, press Escape. On the MiSTer, hold Start and Coin.

### Watching matches and replays

Matches being played show up in the lobby with a small TV beside them. Pick one and choose **Watch**. You
join at what's happening now, a few seconds behind the players, even if the match started a while ago. Up to 100 people
can watch the same match.

**Replays** in the lobby lists the latest finished matches. Pick one to watch it from the start, or press left and right
to start from a later game. The website has a watch link beside matches too.

- **Start** to pause, and again to carry on. A live match then jumps to what's happening now.
- **Left** to rewind 10 seconds, **Right** to skip 10 seconds. Hold either to go faster and faster.
- **An attack button with Left or Right** to move 30 seconds at a time.
- **Up** to show the time, and again to hide it.
- **Hold Start** to restart from the beginning.
- **Hold Down** to leave. You go back to the lobby you came from.
- **Mouse** (PC): while paused, click or drag the bar to go anywhere in the match. The wheel moves 10 seconds.

**Don't want to be watched?** Turn **Spectators** off in the lobby. A match can only be watched if both of you have it
on, and nobody who watches connects to you. If you're "Anonymous" on the website, you're anonymous to anyone watching.
In a private lobby, only the people in it can watch live, and only those who were there can watch the replay.

Replays aren't deleted after a while. New versions of the game play the old ones. A replay from a newer version than
yours needs you to update first.

### Match results and your privacy

Finished games from the public lobby are listed on [decomp-lobby.com](https://decomp-lobby.com/games?game=cvs2), with
stats for the fighters and grooves. You choose whether your name is on them. If you'd rather not, you're "Anonymous",
though the player you fought still sees your name. Matches from a private lobby aren't listed: only the two who played
can see them.

We don't keep your email address, only a scrambled version of it. There's no chat, no ads and no tracking, and you can
delete your account whenever you like. The rest is in the [privacy page](https://decomp-lobby.com/privacy).

### Playing without the lobby

You don't need to sign in for any of these. They're on the same **NETPLAY** page:

- **On your own network:** one of you picks **Host**, and the other picks **Join on this network**.
- **Over the internet:** the host sends the code on their screen to the other player, who picks **Join with code or
  IP** (**Join with a code** on the MiSTer). If a router blocks them, their screen shows a code of its own for the
  host to type in.

You can see each other's IP address this way, unless the host uses a relay of their own. Only play with people you
trust, and keep the code off your stream.

### Which settings?

Leave **Mode** on Rollback and **Input delay** on Auto. That suits most matches, near or far.

Playing someone a long way off, and the characters jump about? Try **Auto (prefer delay)**. It feels a little heavier,
but there's less jumping. Your input delay doesn't change the other player's game, so you can each pick your own.

Every setting, and the command line, is in [PLAYING.md](port/dist/PLAYING.md#netplay). The MiSTer and the 3DS have their
own pages: [MISTER.md](MISTER.md#netplay) and [3DS.md](3DS.md#netplay).

### If something goes wrong

Open an issue and attach the log: `cvs2.log` next to the game, or `games/cvs2/logs/last-run.log` on the MiSTer. Never
attach `lobby.key`.

## How it works

The rest of this page is about the code.

### An example

Without the lobby, one player hosts, and the other joins with the code the host's screen shows:

```
cvs2 --host
cvs2 --join 600010-302N4H-MASW94
```

Here's what happens:

1. The host asks a STUN server what its address looks like from the internet. That address and a fresh random key
   make up its code.
2. The joining side reads the address from the code and says hello, proving it has the key.
3. The host checks the key and answers. It doesn't keep anything about the joiner until they answer back, so fake
   hellos can't tie it up. Then the match starts.
4. Both sides now share keys nobody else has, and everything they send is encrypted. Both restart the game from the
   same defaults and play the host's version (the arcade disc or the Dreamcast). On the Dreamcast version, each player
   keeps their own language, English or Japanese.

On a LAN, `--join lan` finds the host by itself, so you don't need a code. A host can also go through a relay
(`net_relay`) so neither player sees the other's address.

### Where it lives

- `port/net/net_play.c`: the session: the handshake, both kinds of play, the LAN search, the codes and the checks.
  It's built on [GekkoNet](https://github.com/HeatXD/GekkoNet), kept in `port/ext/gekkonet` (`VERSION.txt` lists our
  changes to it).
- `port/net/net_udp.c`: the socket and LAN broadcasts.
- `port/net/net_code.c`: room codes and STUN messages, tested and fuzzed by `test_net_code.c`.
- `port/net/net_relay.c`: talking to a relay. `port/relay/cvs2_relay.c` is the relay itself, and `net_relay.h`
  describes how they talk.
- `port/net/lobby.c`: the online lobby: signing in, who's there, challenges and private lobbies. `lobby_link.c` is its
  connection to the server, and `port/sdl/lobby_view.c` draws its screens. `lobby_turn.c` takes a match through a TURN
  service (`net_turn.c` is the client), and `lobby_relay.c` through the lobby's own relay.
- `port/net/net_report.c`: a lobby match's finished games as whole numbers, read once a frame can't be rolled back any more,
  so both sides get the same. `lobby_report.c` sends them.
- `port/ext/monocypher`: [Monocypher](https://monocypher.org), for the keys (X25519) and encryption
  (XChaCha20-Poly1305).
- `port/naomi/naomi_state.c`, `state_undo.c`, `state_syms.c`, `state_min.c` and `port/sys/state_watch.c`: saving and
  loading the game for rollback, and the checksum. `port/game/draw_wrap.c` skips drawing on replayed frames.
- `port/sys/mem_trace.c` and `port/tools/mtrace.py`: the memory trace build that works out what rollback has to save.
- The front ends: `port/sdl/netplay.c` and `netmenu_sdl.c` (Windows, Linux), `port/mister/mister_net.c` (MiSTer) and
  `port/ctr/ctr_net.c` with `ctr_netmenu.c` (3DS). Each fills in a `NET_FRONT` with its clock, its connecting screen
  and whether it can roll back.

### Rollback and delay-based

There are two ways to play:

- **Rollback** guesses the other player's input and keeps going. When the real input arrives and the guess was
  wrong, it goes back, puts the right input in and quickly replays the frames up to now. You don't wait on a slow
  line, but you might see the odd jump.
- **Delay-based** waits each frame for the other player's input. Nothing is ever replayed, but a late packet holds
  the game up for a moment.

Both add a few frames of input delay. If either side asks for delay-based, both play delay-based, with the longer of
the two delays. Both sides also need the same release and the same game data. In delay-based play, auto picks the
delay once, as the match starts, from the middle one of seven pings, so a slow packet or two while joining don't raise
it: enough for the trip, with about half a frame to spare for a late packet. Off a wired LAN, packets often come late, and each one late pauses both sides.

#### Each side's own delay

In rollback, each side plays with its own delay, and it only changes its own rollbacks. GekkoNet keeps the two sides
in step by comparing how far ahead each one is, and it counts each side's delay in that. So a side with 3 frames
more delay than the other runs 3 frames behind it: the other side's input reaches it 3 frames sooner, and it rolls
back that much less. The other side's input delay and rollbacks are what they'd be anyway. (GGPO shares the gain
between the two instead.)

The number of rollbacks stays the same: any frame shown on a guess gets corrected when the guess was wrong. What
delay cuts is how many frames a correction changes. The end report's "frames shown on a guess" line measures it. At
a 130 ms ping it was 4.1 frames with no delay and 0.7 with 3, while the other side's stayed near 3.3 either way. The
rollbacks' "frames each" count is bigger, since a rollback replays from the last kept save.

With `net_delay = auto`, a side picks its delay from the ping 6 seconds in, as the game starts up, and again each
time the game sets up a round, before the round's input counts. It reads GekkoNet's ping four times a second and
keeps the last 16 seconds. It picks enough frames for the trip of the middle ping plus how far they usually stray
from it, and 4 ms to spare, up to `net_delay_most` (2, or 3 on a screen of 120 Hz or more). It raises the delay at
once, but lowers it only when two set-ups in a row want it lower. A delay raised repeats the side's last input for
the new frames, and one lowered leaves out as many of its new inputs, which is why it only changes then.
`net_delay = auto_delay` (prefer delay) is auto up to 6 frames, and `auto_rollback` (prefer rollback) auto up to 1.
If a match ends with auto at its most and big corrections, the end text suggests prefer delay.

Both play at the slower side's speed. A PC just switches to it. A MiSTer or a 3DS screen runs at a fixed speed, so
if it's the faster one, it skips a frame now and then to stay level. A button pressed in a skipped frame, or while
the game waits on a late packet, counts in the next frame instead of being lost. In delay-based play it spreads those skips out
evenly and adds a frame of delay to cover them.

#### Staying in step

Both sides have to work out every frame exactly the same way, or the two games drift apart. So floating-point maths
is set up to behave the same on every machine, the same way the arcade's CPU does it. The game's timers count frames
at the speed both sides agreed on, not each machine's own.

Sound is the tricky part. It runs alongside the game, sometimes on its own thread, and it can be turned off. So the
game never reads anything back from the sound chip: it only remembers what it asked for. Which music is playing and
which sound packs are loaded are part of the game's saved state. Replayed frames don't play their sound. Afterwards
the sound is brought in line with what the game now expects: a song that only the corrected frames start begins a
few frames late, and one you've already heard isn't started again.

#### Saving for rollback

To go back, rollback needs a saved copy of the game. It only saves what the game carries from one frame to the
next in a fight, about 134 KB. The list of what that is (`state_min.c`) comes from memory traces of recorded
Fightcade matches. Anything the list doesn't mention is still saved, just left out of the checksum, so a variable
renamed or added later can't break rollback. Main RAM and the program's data are saved by tracking which pages
changed, so only those get copied.

By default rollback only saves the last frame where both players' inputs are known. When a guess turns out wrong, it
loads that frame and replays every frame since with the inputs it now has. That's one save a frame however many
guesses miss, which matters on the MiSTer, where a save costs more than replaying a frame. Replayed frames aren't
drawn, since nobody sees them. With `net_saving = full` in `cvs2.cfg` (on both sides) it saves every frame played on a
guess instead. Delay-based play never saves.

#### The checks

Every 16th frame, both sides make a checksum of the game's state and compare them. To keep it cheap, the sum is
worked out a bit at a time over the next 15 frames. Delay-based play keeps a running sum instead. The checksum looks
past things that differ harmlessly between machines, like where something sits in memory, so the same game sums the
same on a PC, a MiSTer or a 3DS. If the sums ever differ, the match ends and says so.

When one player's Dreamcast version is in English and the other's in Japanese, the text really is different, so the sum
leaves it out: the names listed in `port/data/text_names_dc.txt`, and main memory, where the game's files are loaded.
Everything about the fight is still compared. The words after a win take a set time then, so that a button press skips
them on the same frame for both players. The big screen in the ending leaves out the five names that aren't the same in
both languages (Vega, M. Bison, Balrog, Akuma and Shin Akuma); the words under it still say them.

### Safety

- Nothing from the network is loaded as game state or run by the game. The other side only sends checked handshake
  details, button presses, checksums and fighters' colours. Saves are never read, written or sent.
- Custom colours are sent as plain colour values, never as the PNG. Each side checks what comes: the exact size, a real
  fighter, and no see-through colours. They only change what's drawn, not the game. `custom_colors = off` or `mine`
  hides the other player's.
- Over the internet, you can only join with the code's key. The host checks that first, so someone scanning for
  games learns nothing. A LAN or VPN join doesn't need a key.
- The host doesn't keep anything for a hello, so fake ones can't hold up the game.
- Each run makes new keys, and everything after the start is encrypted. Forged, damaged or repeated packets are
  dropped.
- It never answers a stranger with more than they sent, and it limits how often it answers, so it can't be used to
  flood someone else.
- If the two games ever go out of step, the match ends and says so. Waits of a tenth of a second or more for the
  other side's input are counted and shown at the end. In rollback, so are the times the other side's new inputs come 3 frames or
  more apart, which a lag switch or a delay lowered in the middle of a round makes: the log has them all, and the
  end shows them from 10 on (a network makes a few a match).
- A session gives up if it hasn't started within a minute, or if it goes quiet for 10 seconds.

The game runs as native code, so a player who found a way to steer it could reach your machine. Only button presses
and colours get through to it, but still: only play with people you trust, and use a relay to keep your address from them.

### Finding each other

- **Lobby:** both games are signed in to the lobby's server, which gives them a relay to meet at. If both players
  chose direct, they swap join codes through the server instead.
- **LAN:** the joining side calls out on the network (on the host's port, 7000), and a waiting host answers.
- **Code:** a short code holding the host's internet address, port and key. Many routers only let the joiner in
  once the host has sent something their way, so the joiner also shows a code of its own for the host to enter.
- **Address:** `IP:PORT`, on a LAN or VPN, or over the internet to a forwarded port with `net_open = on`.
- **A relay of your own:** `cvs2-relay` runs on any server and passes packets between the two players, so neither sees the other's
  address. Each host gets its own port on it, which goes into the host's code. It's built to shrug off floods and
  fake requests, and it doesn't log addresses. `tools/linux/relay.sh` builds it as one file for a 64-bit Linux
  server.

### Testing

Run two copies on one machine, each in its own folder with its own `cvs2.cfg`:

```
cvs2 --host 7124
cvs2 --join 127.0.0.1:7124
```

Switches, set in the environment:

- `CVS2_NET_LAG=ms,jitter,loss`: fakes a bad line.
- `CVS2_NET_CUT=every,for`: a lag switch: goes quiet for `for` ms every `every` ms.
- `CVS2_NET_HOLD=frame,frames`: goes quiet from that frame for that many frames (under 15), so the other side has to
  roll back over it.
- `CVS2_NET_MODE=delay`: plays delay-based.
- `CVS2_NET_DELAY_FIXED=1`: delay-based play keeps the delay you set, instead of raising it from the ping.
- `CVS2_NET_DELAY_MOST=N`: like `net_delay_most`.
- `CVS2_NET_TEST_DELAYS=d,d,...`: rollback takes these delays at the round set-ups, one each, instead of auto's.
- `CVS2_NET_SUMS=N`: compares the checksum every N frames instead of 16 (set it the same on both sides).
- `CVS2_NET_SAVE_ALL=1`: saves every frame, not just the ones a rollback might go back to.
- `CVS2_NET_LIMITED=0`: saves every frame played on a guess, like `net_saving = full`.
- `CVS2_NET_PREDICTION=N`: how many frames rollback can guess ahead, like `net_prediction`.
- `CVS2_STATE_MIN=all`: saves the whole game instead of the built-in list. `CVS2_STATE_MIN=file` uses a list from
  `port/tools/mtrace.py names` instead.
- `CVS2_RESIM_NODRAW=0`: draws replayed frames too.
- `CVS2_NET_SAVES_CHECK=1`: stops the program if a load finds nothing saved, or a save finds memory changed that it
  didn't expect (for the gates).
- `CVS2_NET_AHEAD=0`: on the MiSTer, does a save's prep at the save, not early while it waits for the screen.
- `CVS2_NET_SOCK_THREAD=1`: sends and reads on a thread of their own (Linux). It's on by default on a New 3DS, where
  `=0` turns it off. It's off on the MiSTer, where it made things slower.
- `CVS2_NET_SOCK_CPU=N` (Linux) or `CVS2_NET_SOCK_CORE=N` (3DS): which core that thread runs on.
- `CVS2_NET_SOCK_WAIT=ms`: how long that thread waits for a send before reading (2 by default).
- `CVS2_NET_POLL_THREAD=1`: runs the polling between frames on its own thread (Linux; `CVS2_NET_POLL_CPU=N` picks
  the core).
- `CVS2_NET_O3DS=1`: lets an Old 3DS try netplay anyway.
- `CVS2_NET_TEST_UNKEPT=frame`: from that frame on, saves only the checked frames, so a load that finds nothing ends
  the match.
- `CVS2_STATE_LATER_CHECK=1`: also works out each checksum all at once, to compare with the spread-out one.
- `CVS2_NET_STRESS=N`: rolls back N frames every frame and replays them, comparing the checksums.
- `CVS2_NET_TEST_DESYNC=frame`: this side alone holds left for 30 frames from that frame, to check the match ends.
- `CVS2_NET_RELAY=ip:port`: hosts through a relay.
- `CVS2_NET_LOG=file`: writes this side's checksums, to compare.
- `CVS2_STATE_SUMS=file` with `CVS2_STATE_SUMS_AT=frame`: writes a sum for each piece of the state at that frame, to
  find what differs.
- `CVS2_STATE_DUMP=frame,...`: dumps the state as those frames are saved.

run.log's "the socket's calls a frame" and "a frame's packets" lines show how much socket and encryption work each
frame does.

The gates (see MAINTAINING.md), in `tools/maint/` unless noted:

- `state_gate.sh`: saves, loads and replays, comparing the checksums.
- `fc_netpair.sh`: a Fightcade match played by two sides, each checked against Flycast.
- `net_attack.sh`: a pair on a hostile network, with the sanitizers on.
- `net_sound.sh`: pairs with one side's sound off or stalling, and the sound of replayed frames.
- `net_mister.sh`: the MiSTer build against the PC's.
- `test_net_code`: fuzzes the codes and STUN messages.
