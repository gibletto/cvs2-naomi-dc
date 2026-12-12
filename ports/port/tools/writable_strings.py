"""The string literals of some of the game's modules made writable and padded as SHC laid them out, so that the
Dreamcast's English patch can put its text in them (port/dc/dc_eng.c): gcc's assembly of each module rewritten.

usage: writable_strings.py LIST OUTDIR [--underscore]
    LIST: the modules' assembly, one file to a line (gcc -S's, named as their objects, MODULE.c.o or .obj)
    OUTDIR/MODULE.s: each module again, for the build to assemble in place of its C

Each literal (a label .LCn, LCn or $LCn whose data is only .ascii, .string or .asciz) moves from its read-only
section to .data, 4-aligned and padded to a multiple of 4, as SHC's own: room for the text the patch put in SHC's
padding. port_strings_MODULE lists them in their order, ended by 0, for the host to find them (host_place). The
code and every other datum stay as gcc wrote them.
"""
import re
import sys
from pathlib import Path

LABEL = re.compile(r"^(\.LC|LC|\$LC)\d+:\s*$")
STRING = re.compile(r"^\s*\.(ascii|string|asciz|base64)\s")


def rewrite(text, module, pre):
    lines, out, moved = text.splitlines(), [], []
    i = 0
    while i < len(lines):
        if LABEL.match(lines[i]):
            j = i + 1
            while j < len(lines) and STRING.match(lines[j]):
                j += 1
            if j > i + 1:
                moved.append(lines[i:j])
                i = j
                continue
        out.append(lines[i])
        i += 1
    table = f"{pre}port_strings_{module}"
    # port_text_MODULE: where the literals start, so that no datum's room (state_syms.py) runs into them; gcc orders
    # them differently for each CPU
    out += ["", "\t.data", "\t.balign 4", f"{pre}port_text_{module}:"]
    for lit in moved:
        out += ["\t.balign 4"] + lit
    out += ["\t.balign 4", f"\t.globl\t{table}", f"{table}:"]
    out += [f"\t.long\t{lit[0][:-1].strip()}" for lit in moved] + ["\t.long\t0", ""]
    return "\n".join(out), len(moved)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    pre = "_" if "--underscore" in sys.argv else ""
    out = Path(args[1])
    out.mkdir(parents=True, exist_ok=True)
    total = 0
    for line in open(args[0]):
        src = Path(line.strip())
        if not line.strip():
            continue
        module = src.name.split(".")[0]
        text, n = rewrite(src.read_text(encoding="latin-1"), module, pre)
        (out / f"{module}.s").write_text(text, encoding="latin-1", newline="\n")
        total += n
    print(f"writable_strings: {total} literals made writable")


if __name__ == "__main__":
    main()
