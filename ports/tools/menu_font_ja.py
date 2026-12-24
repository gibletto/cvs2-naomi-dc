"""menu_font_ja.py MPLUS_J10R.BDF: port/sdl/menu_font_ja.inc, the M+ letters that the menus use"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "port", "sdl")
W, H = 10, 11


def read(path):
    glyphs, up = {}, 0
    for block in open(path, encoding="latin-1").read().split("STARTCHAR")[1:]:
        code = int(re.search(r"ENCODING (\d+)", block)[1])
        w, h, x, y = map(int, re.search(r"BBX (\S+) (\S+) (\S+) (\S+)", block).groups())
        bits = block.split("BITMAP\n")[1].split("ENDCHAR")[0].split()
        rows, top = [0] * H, 9 - y - h      # the baseline is under row 8
        for i, b in enumerate(bits):
            v = int(b, 16) >> (len(b) * 4 - w) << (W - w - x)
            if v:
                rows[top + i] = v
        glyphs[bytes([code >> 8 | 0x80, code & 0xFF | 0x80]).decode("euc_jp", "ignore")] = rows
    return glyphs


glyphs = read(sys.argv[1])
glyphs["～"] = glyphs.get("～") or glyphs.get("〜")
used = sorted({c for name in ("menu_words.c", "menu_sdl.c", "menu_look.c")
               for c in open(os.path.join(ROOT, name), encoding="utf-8").read() if ord(c) > 127})
missing = [c for c in used if not glyphs.get(c)]
if missing:
    sys.exit("not in the font: " + " ".join("U+%04X" % ord(c) for c in missing))
with open(os.path.join(ROOT, "menu_font_ja.inc"), "w", encoding="utf-8", newline="\n") as f:
    f.write("/* From M+ BITMAP FONTS, Copyright 2002-2005 COZ (NOTICE.md): the letters the menus use, by tools/menu_font_ja.py.\n"
            "   10 by 11: rows from the top, bit 9 the left column */\n")
    f.write("static const struct {\n    unsigned short code, row[%d];\n} wide[] = {\n" % H)
    for c in used:
        f.write("    { 0x%04X, { %s } },\n" % (ord(c), ", ".join("0x%03X" % r for r in glyphs[c])))
    f.write("};\n")
print(len(used), "letters")
