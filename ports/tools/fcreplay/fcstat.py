"""Statcheck for the port against a Flycast Dojo replay: each match in the replay's SCRD archives (fcrun.py)
is played again in the port, from power on through a select whose teams, grooves and stage are Flycast's, and
each round from Flycast's work as it starts (both fighters, the system's, the camera's, the effects' and their
lists, the random numbers), with both players' switches each game frame as Flycast's game read them. Each
round stops at its first game frame where a fighter, the clock or the random numbers differ, and prints what.

  python -I tools/fcreplay/fcstat.py SCRDDIR OUTDIR [--match=N] [--exe=cvs2.exe] [--lag=2] [--j=4]
      [--write=FILE]   the (first) match's script written to FILE, the executable's addresses in it, and not run:
                       a replay to watch (FCR_NM: the executable's nm; FCR_BUILD: its build, with us.o)
      [--trace=FILE [--rollback=N]]  no run: the (first) match compared with a trace made elsewhere (a netplay
                       pair's side); --rollback: a side that showed frames from a guess at the other's input,
                       whose differences must end within N game frames: a longer run that ends in the round is
                       "back in step" (a long guess, as in a mash on a bad line: the netplay checksums say whether
                       the sides agreed), one still differing at the round's end "lasting"
CVS2_DECOMP: the decomp (build/cvs2us.map, symbols_us.txt, include/, roms/ with gdl-0008.chd); FCR_BUILD: the
port's build (the fcr one, -DCVS2_FMAC=OFF, as Flycast Dojo rounds). Fightcade plays the US disc, GDL-0008, and
so does the port here (its us.o); FCR_VERSION=0007a plays the first disc instead (made-up replays).
"""
import glob, json, os, re, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import scrd  # noqa: E402
import syms  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
DECOMP = os.environ.get("CVS2_DECOMP", os.path.dirname(ROOT))
BUILD = os.environ.get("FCR_BUILD", os.path.join(ROOT, "build-fcr"))
US = os.environ.get("FCR_VERSION", "0008") == "0008"
PLW, SIDES = 0x5CC, 2           # a side's team plays in its one PLAYER_WORK
TEAM = (0x520, 0x534)           # team_pl_type .. my_stage_num: the select's choices
DUMP = [("player_work", PLW * SIDES), ("SystemWork", 0x200), ("Psw", 0x28), ("Krnd1", 4)]
KEYS = [("start", 0x8000), ("up", 0x0001), ("down", 0x0002), ("left", 0x0004), ("right", 0x0008), ("lk", 0x0010),
        ("mk", 0x0020), ("hk", 0x0040), ("lp", 0x0100), ("mp", 0x0200), ("hp", 0x0400), ("service", 0x4000)]
# not the fight: the select's and the arcade's records, and the matrices (drawn only, made with the
# host's float)
IGNORE = {"score", "gp_point", "cont_gp_point", "rank", "pl_disp_rank", "pl_sc_rank", "pl_vs_rank", "ne_dec_flag",
          "vs_record", "stage_tbl_type", "cpu_tbl_type", "my_stage_num", "obj_mtx"}
# the rest of the game's work that a round runs on, copied in as it starts
GLOBALS = ["cam_w", "fog_work", "stage_type", "work_buff", "free_top", "free_end", "Work_chain_top",
           "Work_chain_end", "Work_chain_ctr", "free_cnt", "shot_buff", "shot_free_top", "shot_free_end",
           "Hitck_chain_top", "Hitck_chain_end", "shot_cnt", "shot_free_cnt", "palette_timer", "plt_ctr_work",
           "Trans_stk_ctr", "hit_st0", "hit_st1", "bg_type"]
SYS_WORK = 0x200
POOLS = ["work_buff", "shot_buff", "player_work"]


def holders(r):
    """The other names whose words point into the works (the modules' own statics: a bonus's works, an
    effect's), copied in with them."""
    pools = [(SYMS.addr(n), SYMS.addr(n) + SYMS.size(n)) for n in POOLS]
    out = []
    for a, n in SYMS.arcade:
        if n in GLOBALS or n in ("player_work", "SystemWork", "Psw", "Krnd1") or a >= syms.FILES:
            continue
        size = SYMS.size(n)
        if size > 0x4000:
            continue
        raw = r.get(SYMS.addr(n), size)
        for at in range(0, size - 3, 4):
            v = struct.unpack_from("<I", raw, at)[0]
            if any(lo <= v < hi for lo, hi in pools):
                out.append(n)
                break
    return out


SYMS = None


def fields():
    """PLAYER_WORK's fields from the decomp's header: [offset, size, name, kind] (p pointer, f float, i other)."""
    text = open(os.path.join(DECOMP, "include", "pl_work.h")).read()
    body = text[text.index("typedef struct PLAYER_WORK {"):text.index("} PLAYER_WORK ;")]
    out = []
    for line in body.splitlines()[1:]:
        m = re.match(r"\s*(.+?)\s*;\s*/\*\s*([0-9a-f]{3})\b", line)
        if not m:
            continue
        decl, off = m.group(1), int(m.group(2), 16)
        if "(" in decl:
            name = re.search(r"\(\s*\*+\s*(\w+)", decl).group(1)
        else:
            name = re.findall(r"(\w+)\s*(?:\[[^\]]*\])*$", decl)[0]
        kind = "p" if "*" in decl else "f" if re.match(r"(Float|VEC\d|MATRIX|NLCOLOR)\b", decl) else "i"
        if out and out[-1][0] == off:
            continue
        out.append([off, 0, name, kind])
    out.sort()
    for i, f in enumerate(out):
        f[1] = (out[i + 1][0] if i + 1 < len(out) else PLW) - f[0]
    return out


PL_FIELDS = fields()


def keys(now):
    return "+".join(n for n, b in KEYS if now & b) or "-"


def steps(r, sw):
    """r_no_0 .. r_no_4 of SystemWork"""
    return tuple(r.u(sw + i, 1) for i in range(5))


class Round:
    def __init__(self, start):
        self.start, self.frames = start, []     # frames: dumps by name, each game frame from the sync's


class Match:
    def __init__(self, n):
        self.n, self.rounds, self.team, self.stage = n, [], None, None


def read_matches(scrd_dir, want=None):
    """Each match (a run of rounds within one fight scene) and its rounds: from the frame the round's works
    are made (r_no_4 2, before body_sync) each game frame (SystemWork's vblank count moved) until the
    round's next step (body_exit, 7) or the scene's end."""
    ns = dict((n, SYMS.addr(n)) for n in ("player_work", "SystemWork", "Psw", "Krnd1", "stage_type"))
    matches, match, rnd, last, i = [], None, None, None, 0
    for path in sorted(glob.glob(os.path.join(scrd_dir, "game_*.scrd")), key=lambda p: int(re.findall(r"\d+", p)[-1])):
        for head, ram in scrd.frames(path):
            r = scrd.Ram(ram)
            st = steps(r, ns["SystemWork"])
            fight = st[0] == 2 and st[2] == 2 and st[3] == 2
            if rnd is not None and (not fight or st[4] == 7):
                match.rounds.append(rnd)
                rnd = None
            if match is not None and not fight:
                if match.rounds:
                    matches.append(match)
                match = None
            if fight and match is None:
                match = Match(0)
            vbl = r.u(ns["SystemWork"] + 0x18)
            if fight and st[4] == 2 and rnd is None and (not match.rounds or match.rounds[-1].start != i):
                rnd = Round(i)
                last = None
                if match.team is None:
                    match.team = r.get(ns["player_work"] + TEAM[0], TEAM[1] - TEAM[0]), \
                        r.get(ns["player_work"] + PLW + TEAM[0], TEAM[1] - TEAM[0])
                    match.stage = r.u(ns["stage_type"], 1)
            if rnd is not None and vbl != last:
                last = vbl
                d = {name: r.get(ns[name], size) for name, size in DUMP}
                d["head"] = head
                if not rnd.frames:
                    d["globals"] = dict((g, r.get(SYMS.addr(g), SYMS.size(g))) for g in GLOBALS + holders(r))
                rnd.frames.append(d)
            i += 1
    if rnd is not None:
        match.rounds.append(rnd)
    if match is not None and match.rounds:
        matches.append(match)
    for n, m in enumerate(matches):
        m.n = n
    return [m for m in matches if want is None or m.n == want]


def word_pokes(name, raw, port):
    """Pokes for a block a word at a time (then halves and bytes), the arcade's pointers as the port's;
    a pointer the port has no place for is left as the port's."""
    out, unknown, at = [], 0, 0
    while at < len(raw):
        n = 4 if len(raw) - at >= 4 and at % 4 == 0 else 2 if len(raw) - at >= 2 and at % 2 == 0 else 1
        v = int.from_bytes(raw[at:at + n], "little")
        if n == 4 and 0x0C000000 <= v < 0x0E000000:
            v = SYMS.translate(v)
            if v is None:
                unknown += 1
                at += n
                continue
        out.append("poke 0x%x %d 0x%x" % (port + at, n, v))
        at += n
    return out, unknown


def select(match):
    """Power on, two coins and both players' starts; light punch tapped through the select with the random
    numbers held, Flycast's teams, grooves and stage kept from the fight scene's start until its fights."""
    s = ["# power on to the attract", "wait SystemWork+0 1 1", "frames 120", "coin", "frames 20", "coin", "frames 20",
         "keep Krnd1 2 0xc301", "hold 4 start -", "frames 30", "hold 4 - start",
         "# the select: tap until the fight scene", "until SystemWork+2 1 2 lp lp",
         "keep stage_type 1 %d" % match.stage]
    for side in range(SIDES):
        raw = match.team[side]
        for at in range(0, len(raw) - 3, 4):
            s.append("keep player_work+0x%x 4 0x%x" % (side * PLW + TEAM[0] + at, struct.unpack_from("<I", raw, at)[0]))
    s += ["# the versus screen: on to the fights", "until SystemWork+0 4 0x02020102 lp lp", "unkeep"]
    return s


def sw_now(d, side):
    return struct.unpack_from("<H", d["Psw"], side * 0x14)[0]


def script(match, lag):
    s = ["# match %d: %d rounds" % (match.n, len(match.rounds))] + select(match)
    for k, rnd in enumerate(match.rounds):
        first = rnd.frames[0]
        s += ["# round %d: Flycast's work as its works are made" % k, "until SystemWork+1 4 0x02020201 - -"]
        for side in range(SIDES):
            p, _ = word_pokes("player_work", first["player_work"][side * PLW:(side + 1) * PLW],
                              SYMS.port["player_work"] + side * PLW)
            s += p
        p, _ = word_pokes("SystemWork", first["SystemWork"], SYMS.port["SystemWork"])
        s += p
        p, _ = word_pokes("Psw", first["Psw"], SYMS.port["Psw"])
        s += p
        unknown = 0
        for g, raw in first["globals"].items():
            p, u = word_pokes(g, raw, SYMS.port[g])
            s += p
            unknown += u
        if unknown:
            s.append("# %d pointers the port has no place for" % unknown)
        s += ["poke Krnd1 4 0x%x" % struct.unpack_from("<I", first["Krnd1"])[0], "trace on"]
        sw = [(sw_now(d, 0), sw_now(d, 1)) for d in rnd.frames]
        s.append("now %s %s" % tuple(keys(k) for k in sw[min(1, len(sw) - 1)]))
        for g in range(len(sw) - 1):
            a, b = sw[min(len(sw) - 1, g + lag)]
            s.append("hold 1 %s %s" % (keys(a), keys(b)))
        s.append("trace off")
    s.append("quit")
    return "\n".join(s) + "\n"


NAMES = ["player_work", "SystemWork", "Psw", "Krnd1", "stage_type"]     # the names a script uses
PL_CHECKS = []      # the fighters' fields compared (main)


def run_port(text, out, exe):
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "script.txt")
    open(path, "w").write(text)
    e = dict(os.environ)
    e.update(CVS2_HUNT=path, CVS2_HUNT_SYMS=",".join("%s=0x%X" % (n, SYMS.port[n]) for n in NAMES),
             CVS2_HUNT_DUMP=",".join("%s:0x%X" % d for d in DUMP), CVS2_HUNT_TRACE=os.path.join(out, "trace.bin"),
             CVS2_FRAMES="400000", CVS2_CLOCK="946684800", SDL_VIDEODRIVER="offscreen",
             # free play: a replay's side may join mid-fight, with coins the replay doesn't show
             CVS2_FREEPLAY="1",
             CVS2_ROM=os.path.join(DECOMP, "roms"), CVS2_ARC_VERSION="0008" if US else "0007a",
             PATH="C:/msys64/mingw32/bin;" + e.get("PATH", ""))
    with open(os.path.join(out, "run.log"), "w") as log:
        r = subprocess.run([exe, "--arcade"], cwd=out, env=e, stdout=log, stderr=subprocess.STDOUT, timeout=3600)
    return r.returncode


def port_frames(path):
    size = 8 + sum(n for _, n in DUMP)
    data = open(path, "rb").read()
    out = []
    for i in range(0, len(data) - size + 1, size):
        rec, parts, at = data[i:i + size], {}, 8
        for name, n in DUMP:
            parts[name] = rec[at:at + n]
            at += n
        out.append(parts)
    return out


def show(f, raw):
    if f[3] == "f" and f[1] % 4 == 0:
        return " ".join("%.4f" % v for v in struct.unpack("<%df" % (f[1] // 4), raw))
    if f[1] in (1, 2, 4):
        return str(int.from_bytes(raw, "little", signed=True))
    return raw.hex()


def same(f, x, y):
    """x the port's, y Flycast's: the same, a pointer as the port's"""
    if x == y:
        return True
    for at in range(0, len(x) - 3, 4):
        u, v = struct.unpack_from("<I", x, at)[0], struct.unpack_from("<I", y, at)[0]
        if u != v and not (0x0C000000 <= v < 0x0E000000 and SYMS.translate(v) in (u, None)):
            return False
    return len(x) % 4 == 0 and f[0] % 4 == 0


def check(rnd, port, t):
    """What differs at the round's game frame t + 1: [(what, port, flycast)], or None."""
    a, b = port[t], rnd.frames[t + 1]
    for name, at, n in (("game_timer", 0x1C, 4), ("stage_timer", 0x120, 4)):
        if a["SystemWork"][at:at + n] != b["SystemWork"][at:at + n]:
            return [(name, str(struct.unpack_from("<i", a["SystemWork"], at)[0]),
                     str(struct.unpack_from("<i", b["SystemWork"], at)[0]))]
    if a["Krnd1"][:2] != b["Krnd1"][:2]:
        return [("random", a["Krnd1"][:2].hex(), b["Krnd1"][:2].hex())]
    if [sw_now(a, s) for s in range(2)] != [sw_now(b, s) for s in range(2)]:
        return [("Psw.new", "%04x %04x" % (sw_now(a, 0), sw_now(a, 1)), "%04x %04x" % (sw_now(b, 0), sw_now(b, 1)))]
    diffs = []
    for p, f in PL_CHECKS:
        x = a["player_work"][p * PLW + f[0]:p * PLW + f[0] + f[1]]
        y = b["player_work"][p * PLW + f[0]:p * PLW + f[0] + f[1]]
        if not same(f, x, y):
            diffs.append(("pl%d.%s" % (p, f[2]), show(f, x), show(f, y)))
    return diffs or None


def compare(rnd, port, window=None):
    """The round's first game frame where it differs: (frame, [(what, port, flycast)]), or None. With a window
    (a rollback side's trace, frames shown from a guess at the other side's input): the first frame of a run of
    differing frames longer than the window still differing at the round's end, or None; and the frames that
    differed, the longest run, and the runs longer than the window that ended in the round (first frame, length,
    what differed first)."""
    run, first, bad, most, long_runs = 0, None, 0, 0, []
    for t in range(min(len(port), len(rnd.frames) - 1)):
        d = check(rnd, port, t)
        if window is None:
            if d:
                return t + 1, d
            continue
        if d:
            bad += 1
            run, first = run + 1, first if run else (t + 1, d)
            most = max(most, run)
        else:
            if run > window:
                long_runs.append((first[0], run, first[1]))
            run = 0
    if window is None:
        return None
    if run > window:
        return first[0], first[1], bad, most, long_runs
    return None, None, bad, most, long_runs


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    opts = dict((a[2:].split("=", 1) + [""])[:2] for a in sys.argv[1:] if a.startswith("--"))
    scrd_dir, out = os.path.abspath(args[0]), os.path.abspath(args[1])
    exe = os.path.abspath(opts.get("exe") or os.path.join(BUILD, "cvs2.exe"))
    lag = int(opts.get("lag", "2"))
    global SYMS
    SYMS = syms.Symbols(DECOMP, exe, os.path.join(os.path.dirname(exe), "us.o" if US else "arc.o"), US)
    matches = read_matches(scrd_dir, int(opts["match"]) if "match" in opts else None)
    PL_CHECKS[:] = [(p, f) for p in range(SIDES) for f in PL_FIELDS if f[2] not in IGNORE]
    if "write" in opts:
        head = ["sym %s 0x%X" % (n, SYMS.port[n]) for n in NAMES]
        open(opts["write"], "w", newline="\n").write("\n".join(head) + "\n" + script(matches[0], lag))
        return
    if "trace" in opts:
        match, port, at = matches[0], port_frames(opts["trace"]), 0
        window = int(opts["rollback"]) if "rollback" in opts else None
        for k, rnd in enumerate(match.rounds):
            n = len(rnd.frames) - 1
            mine = port[at:at + n]
            at += n
            res = compare(rnd, mine, window)
            head = "match %d round %d" % (match.n, k)
            if window is not None and res[0] is not None:
                # a guess run into the round's end: the frames that put it right come between the rounds. It's back in
                # step if the next round is within the window, or (the match's last round) if it began at a guessed input
                last = k + 1 == len(match.rounds)
                nxt = None if last else match.rounds[k + 1]
                if (not last and any(check(nxt, port[at:], t) is None
                                     for t in range(min(window, len(port) - at, len(nxt.frames) - 1)))) or \
                        (last and all(d[0].startswith("Psw") for d in res[1])):
                    res = (None, None, res[2], res[3], res[4] + [(res[0], len(mine) - res[0] + 1, res[1])])
            if window is not None:
                back = "; back in step after %s" % ", ".join("%d from game frame %d" % (r[1], r[0]) for r in res[4])
                print("%s: %d of %d game frames differ, shown from a guess (most %d in a row); %s" % (
                    head, res[2], len(mine), res[3], ("port stopped early, %d of its %d game frames" % (len(mine), n))
                    if len(mine) < n else ("lasting from game frame %d" % res[0]) if res[0] is not None
                    else back[2:] if res[4] else "no lasting difference"))
                for r in res[4][:3]:
                    print("\n".join("  (from %d) %s: port %s flycast %s" % ((r[0],) + d) for d in r[2][:4]))
                res = None if res[0] is None else res[:2]
            if res is None:
                if window is None:
                    print("%s: %s for %d game frames" % (head, "same" if len(mine) >= n else "port stopped early",
                                                         len(mine)))
            else:
                if window is None:
                    print("%s: differs at game frame %d" % (head, res[0]))
                print("\n".join("  %s: port %s flycast %s" % d for d in res[1][:30]))
        return

    def one(match):
        mo = os.path.join(out, "match_%d" % match.n)
        rc = run_port(script(match, lag), mo, exe)
        trace = os.path.join(mo, "trace.bin")
        port = port_frames(trace) if os.path.exists(trace) else []
        lines, entry, at, ok = [], {"match": match.n, "exit": rc, "rounds": []}, 0, True
        for k, rnd in enumerate(match.rounds):
            n = len(rnd.frames) - 1
            mine = port[at:at + n]
            at += n
            res = compare(rnd, mine)
            head = "match %d round %d (dojo frame %d)" % (match.n, k, rnd.frames[0]["head"][0])
            if res is None:
                result = "same" if len(mine) >= n else "port stopped early"
                lines.append("%s: %s for %d game frames" % (head, result, len(mine)))
                entry["rounds"].append({"round": k, "frames": n, "result": result})
                ok = ok and result == "same"
            else:
                t, diffs = res
                lines.append("%s: differs at game frame %d (dojo frame %d)" % (head, t, rnd.frames[t]["head"][0]))
                lines += ["  %s: port %s flycast %s" % d for d in diffs[:30]]
                entry["rounds"].append({"round": k, "frames": n, "result": "differs", "t": t, "diffs": diffs[:30]})
                ok = False
        if ok and os.path.exists(trace):
            os.remove(trace)
        print(chr(10).join(lines), flush=True)
        return entry

    with ThreadPoolExecutor(int(opts.get("j", "4"))) as ex:
        results = list(ex.map(one, matches))
    json.dump(results, open(os.path.join(out, "results.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
