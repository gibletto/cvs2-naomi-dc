"""Reads a memory trace (port/sys/mem_trace.c) and says what rollback's smallest state is, name by name.

  mtrace.py DIR EXE SYMBOLS [DIR...]   (Python 3)
  mtrace.py game EXE                   the game's code for CVS2_MTRACE_GAME (the build's programs beside EXE)
  mtrace.py names RANGES SYMS OUT [DRAWN]  the state list for CVS2_STATE_MIN (SYMS: the traced build's
                                       gen/PROGRAM/state_syms.txt; DRAWN: the trace's drawn.txt). OUT
                                       port/naomi/state_min.c writes the built-in list

DIR has the trace (mtrace.txt and mtrace_N.bin); more than one DIR is merged (a byte that's state in any run is
state). EXE is the traced build (its names, by nm). SYMBOLS is the decomp's symbols.txt, which names main RAM.

A byte is state when it was read before anything wrote it in some frame (live) and changed in some frame that
isn't a barrier. Writes in barrier frames (a file read) don't count: rollback never goes back past one.
Writes nm can't name go under the region with an offset.
Prints a summary and writes DIR/state.tsv (each name's state bytes), DIR/ranges.txt (the state's byte ranges,
gaps of MTRACE_GAP bytes (16) or less filled) and DIR/ranges_undo.txt: the same without main RAM, which the undo log
keeps, and with the live bytes that only file reads changed, so that a rollback can go back past a read.
MTRACE_NODRAW=1 (a trace from a CVS2_GAMEZ build, which marks what the game's drawing did) leaves out the bytes only
the drawing carries from frame to frame: written while drawing and never read outside it by the game's code before
it writes them. Frames run again undrawn (CVS2_RESIM_NODRAW) must neither keep nor compare those. The bytes kept
that the drawing writes too (a work's matrix, whose bytes another kind of work keeps its own data in) get "nosum"
lines in ranges_undo.txt: kept, but out of the checksum.
"""
import bisect
import os
import subprocess
import sys
from collections import defaultdict

WF, LIVE_G, LIVE_H, WNB, CHNB, WANY, RANY, WB = 1, 2, 4, 8, 16, 32, 64, 128
P_DW, P_GLIVE = 0x01, 0x40          # mem_trace.c's drawing flags (mtrace_ph_N.bin)
NOSUM = {}                          # MTRACE_NODRAW: each region's bytes the drawing writes
NM = os.environ.get("NM", "C:/msys64/mingw32/bin/nm.exe")
OBJDUMP = os.environ.get("OBJDUMP_PE", "C:/msys64/mingw32/bin/objdump.exe")


def game_code(exe):
    """the programs' code in EXE, as offsets from mtrace_frame: each program's relocatable (arc.o and the rest,
    beside EXE in the build) placed by its first routine"""
    build = os.path.dirname(exe)
    names = defaultdict(list)
    frame = None
    for line in subprocess.run([NM, exe], capture_output=True, text=True, check=True).stdout.splitlines():
        f = line.split()
        if len(f) == 3 and f[1] in "tT":
            names[f[2]].append(int(f[0], 16))
            if f[2].lstrip("_") == "mtrace_frame":
                frame = int(f[0], 16)
    spans = []
    for o in ("arc", "test", "us", "dc"):
        path = os.path.join(build, o + ".o")
        if not os.path.exists(path):
            continue
        heads = subprocess.run([OBJDUMP, "-h", path], capture_output=True, text=True, check=True).stdout.splitlines()
        size = next(int(l.split()[2], 16) for l in heads if len(l.split()) > 2 and l.split()[1] == ".text")
        syms = []
        for line in subprocess.run([NM, path], capture_output=True, text=True, check=True).stdout.splitlines():
            f = line.split()
            if len(f) == 3 and f[1] in "tT" and not f[2].startswith((".", "__sub_")):
                syms.append((int(f[0], 16), f[2]))
        at, first = min(syms)
        spans += [(a - at, a - at + size) for a in names[first]]
    spans.sort()
    merged = []
    for lo, hi in spans:
        if merged and lo <= merged[-1][1]:
            merged[-1][1] = max(merged[-1][1], hi)
        else:
            merged.append([lo, hi])
    return ",".join("%X-%X" % (lo - frame, hi - frame) for lo, hi in merged)


def read_trace(d):
    regions, named = [], []
    for line in open(os.path.join(d, "mtrace.txt")):
        f = line.split()
        if f[0] == "region":
            regions.append((int(f[1]), int(f[2], 16), int(f[3]), " ".join(f[4:])))
        elif f[0] == "named":
            named.append((int(f[1], 16), int(f[2]), " ".join(f[3:])))
    flags = {}
    nodraw = os.environ.get("MTRACE_NODRAW") == "1"
    for i, lo, n, name in regions:
        fl = bytearray(open(os.path.join(d, "mtrace_%d.bin" % i), "rb").read())
        if nodraw:
            ph = open(os.path.join(d, "mtrace_ph_%d.bin" % i), "rb").read()
            mask = NOSUM.setdefault(name, bytearray(len(ph)))
            for j, p in enumerate(ph):
                if p & P_DW:
                    mask[j] = 1
                    if not p & P_GLIVE:
                        fl[j] &= ~(LIVE_G | LIVE_H)
        flags[name] = (lo, fl)
    return flags, named


def exe_names(exe, port_lo):
    """the exe's data names by address, moved to where the run had them"""
    out = subprocess.run([NM, "-n", exe], capture_output=True, text=True, check=True).stdout.splitlines()
    names = []
    for line in out:
        f = line.split()
        if len(f) == 3 and f[1] in "dDbBrR":
            names.append((int(f[0], 16), f[2].lstrip("_")))
    base = next(a for a, n in names if n == "host_span_data_begin")
    delta = port_lo - base
    return sorted((a + delta, n) for a, n in names)


def ram_names(path):
    names = {}
    for line in open(path):
        f = line.split()
        if len(f) >= 2:
            names.setdefault(int(f[0], 16) - 0x0C000000, f[1])
    return sorted(names.items())


def namer(table):
    addrs = [a for a, _ in table]

    def name(a):
        i = bisect.bisect_right(addrs, a) - 1
        if i < 0:
            return None, 0
        return table[i][1], a - table[i][0]
    return name


# the game's arrays (pl_work.h) whose every slot is alike: a slot holds any kind of work, so what the drawing writes in
# one it may write in any
POOLS = {"work_buff": 0x144, "shot_buff": 0x184, "player_work": 0x5CC}

# the game's bss a fight never carries from frame to frame: textures, sprites, the memory card's disk, the serial
# buffers, the Dreamcast's downloads, unpacking, the text queues and the matrix stack; and the table of the fighters'
# parts in the texture cells, which follows the cells' texels (the host's, kept by no state: naomi_state.c's
# cells_keep). Every other bss name is kept, as a stage or character no trace played has its own
SCRATCH = {"common_tex_work", "sprite_work", "vms_disk_work", "peri_send_buff", "peri_recv_buff", "ReplayWork",
           "patch_buf", "char_buff", "str_buf", "str2_buf", "matrix_stack", "char_cache"}


def names(ranges, syms_txt, out, drawn=None):
    """Turns RANGES (DIR/ranges_undo.txt) into a list of variables for naomi_state.c.

    - Any variable with state in it is kept whole, since a trace only sees the fields its own fights used.
    - Lines are "sym ID OFF LEN", with ids from SYMS_TXT (the same on every build and host).
    - Words the drawing writes (DRAWN; in POOLS, at the same place in every slot) get "nosum": kept but not
      checksummed, because replayed frames aren't drawn.
    - SCRATCH variables get "skip sym ID". naomi_state.c keeps every other bss variable anyway, unchecksummed, for
      stages and characters no trace played.
    - Main RAM lines pass through. The port's own lines are dropped (naomi_state.c keeps those itself).
    - If OUT ends in .c, the list is written as C (port/naomi/state_min.c)."""
    rows = {"d": [], "b": []}
    for line in open(syms_txt):
        f = line.split()
        rows[f[1]].append((int(f[2], 16), int(f[3], 16), f[0], f[4]))
    for k in rows:
        rows[k].sort()
    starts = {k: [r[0] for r in rows[k]] for k in rows}

    def name_of(k, at):
        i = bisect.bisect_right(starts[k], at) - 1
        return i if i >= 0 and at < rows[k][i][0] + rows[k][i][1] else None

    def program_lines(path):
        for line in open(path):
            g = line.split()
            if g and g[0] == "nosum":
                g = g[1:]
            region, off, n = " ".join(g[:-2]), int(g[-2], 16), int(g[-1])
            yield region, off, n, line
    kept, ram, port = set(), [], 0
    for region, off, n, line in program_lines(ranges):
        if region == "ram":
            ram.append(line)
        elif region.startswith("port"):
            port += n
        else:
            k = "b" if region == "program bss" else "d"
            for at in range(off, off + n):
                i = name_of(k, at)
                if i is not None:
                    kept.add((k, i))
    drawn_at = {}           # (kind, name's index) -> offsets in it the drawing wrote
    for region, off, n, _ in program_lines(drawn) if drawn else ():
        k = "b" if region == "program bss" else "d"
        for at in range(off, off + n):
            i = name_of(k, at)
            if i is not None and (k, i) in kept:
                drawn_at.setdefault((k, i), set()).add(at - rows[k][i][0])
    lines, nosum = [], 0
    kept = {(k, i) for k, i in kept if rows[k][i][3].split(":")[1].split("#")[0] not in SCRATCH}
    for k, i in sorted(kept):
        lo, size, ident, key = rows[k][i]
        pool = POOLS.get(key.split(":")[1].split("#")[0])
        ds = drawn_at.get((k, i), set())
        if pool:
            ds = {o % pool + s for o in ds for s in range(0, size, pool)}
        words = [any(x in ds for x in range(w * 4, w * 4 + 4)) for w in range((size + 3) // 4)]
        w = 0
        while w < len(words):
            e = w
            while e + 1 < len(words) and words[e + 1] == words[w]:
                e += 1
            a, b = w * 4, min(e * 4 + 4, size)
            lines.append("%ssym %s %X %d\n" % ("nosum " if words[w] else "", ident, a, b - a))
            nosum += (b - a) if words[w] else 0
            w = e + 1
    total = sum(int(l.split()[-1]) for l in lines)
    # scratch variables are skipped. naomi_state.c keeps the other unseen ones unchecksummed, since the traces can't
    # tell what the drawing writes there
    unseen = skip = 0
    for i, (lo, size, ident, key) in enumerate(rows["b"]):
        if key.split(":")[1].split("#")[0] in SCRATCH:
            lines.append("skip sym %s\n" % ident)
            skip += 1
        elif ("b", i) not in kept:
            unseen += 1
            total += size
            nosum += size
    with open(out, "w", newline="\n") as f:
        if out.endswith(".c"):
            f.write("/* state_min.c  The variables rollback saves (naomi_state.c). Made by port/tools/mtrace.py names\n"
                    "   from traces of Fightcade replays: don't edit by hand */\n\n"
                    '#include "naomi_state.h"\n\nconst char state_min_text[] =\n')
            f.writelines('    "%s\\n"\n' % l.rstrip("\n") for l in lines + ram)
            f.write("    ;\n")
        else:
            f.writelines(lines + ram)
    print("%d names whole and %d more bss names, %d bytes (%d of them nosum), %d lines, %d names skipped; %d of the "
          "port's left out (its hooks keep them)" % (len(kept), unseen, total, nosum, len(lines) + len(ram), skip,
                                                     port))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "game":
        print(game_code(sys.argv[2]))
        return 0
    if len(sys.argv) in (5, 6) and sys.argv[1] == "names":
        names(*sys.argv[2:])
        return 0
    if len(sys.argv) < 4:
        print(__doc__)
        return 1
    d, exe, syms = sys.argv[1], sys.argv[2], sys.argv[3]
    flags, named = read_trace(d)
    for extra in sys.argv[4:]:
        more, _ = read_trace(extra)
        for k, (lo, fl) in more.items():
            base = flags[k][1]
            for j in range(len(base)):
                base[j] |= fl[j]
    exe_name = namer(exe_names(exe, flags["port data"][0]))
    ram_name = namer(ram_names(syms))
    per = defaultdict(lambda: [0, 0, 0, 0, 0])   # state, state by the game, live but constant, scratch, unseen
    ranges, ranges2 = [], []
    print("%-14s %9s %9s %9s %9s %9s %9s" % ("region", "size", "live", "state", "game", "scratch", "unseen"))
    # the port's own data: only what the port says is the game's (the regions today's state keeps, named in the
    # trace), unless MTRACE_PORT=all; the rest is drawing and timing, which a frame run again rightly leaves different
    port_all = os.environ.get("MTRACE_PORT") == "all"
    keep = {}
    for region, (lo, fl) in flags.items():
        if region.startswith("port") and not port_all:
            k = keep[region] = bytearray(len(fl))
            for a, n, _ in named:
                for j in range(max(a - lo, 0), min(a + n - lo, len(fl))):
                    k[j] = 1
    for region, (lo, fl) in flags.items():
        tot = [0] * 5
        run = run2 = None
        km = keep.get(region)
        for j, x in enumerate(fl):
            live = x & (LIVE_G | LIVE_H)
            change = x & (WNB | CHNB)
            cat = [bool(live and change), bool(x & LIVE_G and change), bool(live and not change),
                   bool(x & WNB and not live), bool(x & CHNB and not x & WANY)]
            if not any(cat) and not (live and x & WB):
                if run is not None:
                    ranges.append((region, run, j))
                    run = None
                if run2 is not None:
                    ranges2.append((region, run2, j))
                    run2 = None
                continue
            kept = cat[0] and (km is None or km[j])
            if kept and run is None:
                run = j
            elif not kept and run is not None:
                ranges.append((region, run, j))
                run = None
            loads = (kept or bool(live and x & WB)) and (km is None or km[j]) and region != "ram"
            if loads and run2 is None:
                run2 = j
            elif not loads and run2 is not None:
                ranges2.append((region, run2, j))
                run2 = None
            if region == "ram":
                nm, off = ram_name(j)
            else:
                nm, off = exe_name(lo + j)
            key = (region, nm or "?")
            for k in range(5):
                per[key][k] += cat[k]
                tot[k] += cat[k]
        if run is not None:
            ranges.append((region, run, len(fl)))
        if run2 is not None:
            ranges2.append((region, run2, len(fl)))
        print("%-14s %9d %9d %9d %9d %9d %9d" % (region, len(fl), tot[0] + tot[2], tot[0], tot[1], tot[3], tot[4]))
    total = sum(v[0] for v in per.values())
    print("state: %d bytes (%.1f KB) in %d ranges" % (total, total / 1024, len(ranges)))
    with open(os.path.join(d, "state.tsv"), "w") as f:
        f.write("region\tname\tstate\tgame\tlive_const\tscratch\tunseen\n")
        for (region, nm), v in sorted(per.items(), key=lambda kv: -kv[1][0]):
            f.write("%s\t%s\t%d\t%d\t%d\t%d\t%d\n" % (region, nm, *v))
    gap = int(os.environ.get("MTRACE_GAP", "16"))
    for name, rs in (("ranges.txt", ranges), ("ranges_undo.txt", ranges2)):
        merged = []
        for region, a, b in rs:
            if merged and merged[-1][0] == region and a - merged[-1][2] <= gap:
                merged[-1][2] = b
            else:
                merged.append([region, a, b])
        with open(os.path.join(d, name), "w") as f:
            for region, a, b in merged:
                mask = NOSUM.get(region) if name == "ranges_undo.txt" else None
                while a < b:
                    c, ns = a + 1, mask is not None and mask[a]
                    while c < b and (mask is not None and mask[c]) == ns:
                        c += 1
                    f.write("%s%s %X %d\n" % ("nosum " if ns else "", region, a, c - a))
                    a = c
        print("%s: %d ranges, %d bytes (gaps of %d bytes or less filled)"
              % (name, len(merged), sum(b - a for _, a, b in merged), gap))
    if NOSUM:
        # every byte of the programs' data the drawing wrote, for names (those the state keeps whole)
        with open(os.path.join(d, "drawn.txt"), "w") as f:
            for region, mask in NOSUM.items():
                if not region.startswith("program"):
                    continue
                a = 0
                while a < len(mask):
                    if not mask[a]:
                        a += 1
                        continue
                    c = a
                    while c < len(mask) and mask[c]:
                        c += 1
                    f.write("%s %X %d\n" % (region, a, c - a))
                    a = c
    print("top names by state bytes:")
    for (region, nm), v in sorted(per.items(), key=lambda kv: -kv[1][0])[:40]:
        if v[0]:
            print("  %-12s %-40s %7d" % (region, nm, v[0]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
