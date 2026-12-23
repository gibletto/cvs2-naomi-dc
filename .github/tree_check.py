"""The checks CI can make on the decomp without the game's files or Hitachi's compiler: each object the four link
lists name has its source (those of Sega's SDK libraries aside), each Python tool compiles, and nothing in the tree
looks like game data.

usage: python3 .github/tree_check.py   (from anywhere)
"""
import py_compile
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LISTS = ("cvs2.sub", "cvs2test.sub", "cvs2dc.sub", "cvs2us.sub")
# an object's folder under build\obj, and where its source is looked for
FOLDERS = {"": ("src", "src/lib/*"), "us": ("src", "src/lib/*"), "test": ("src/test",),
           "dc": ("src/dc", "src/dc/lib/*", "src", "src/lib/*")}
SOURCES = (".c", ".src", ".cpp")
DATA = (".bin", ".chd", ".gdi", ".cdi", ".iso", ".cue", ".zip", ".7z", ".bmp", ".raw", ".adx", ".afs", ".pvr")
BIG = 5 << 20


def source(folders, name):
    """NAME's source, or a library's NAME as LIBRARY_NAME (two libraries' modules of one name)"""
    for f in folders:
        for d in sorted(ROOT.glob(f)):
            for ext in SOURCES:
                if (d / (name + ext)).is_file():
                    return d / (name + ext)
    lib, _, rest = name.partition("_")
    for f in folders:
        if f.endswith("/*") and rest:
            for ext in SOURCES:
                if (ROOT / f[:-1] / lib / (rest + ext)).is_file():
                    return ROOT / f[:-1] / lib / (rest + ext)
    return None


def committed():
    """the files a commit would take: git's tracked and new ones, less what .gitignore keeps out"""
    try:
        out = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "-z"], cwd=ROOT, capture_output=True,
                             check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        sys.exit("tree_check.py needs git and the tree's .git")
    return [ROOT / n for n in out.decode().split("\0") if n and (ROOT / n).is_file()]


def main():
    errors = []
    linked = sdk = 0
    for sub in LISTS:
        for line in (ROOT / sub).read_text().splitlines():
            words = line.split()
            if len(words) != 2 or words[0] != "input":
                continue
            parts = words[1].split("\\")
            if parts[:2] == ["build", "sdk"]:
                sdk += 1
                continue
            folder = "\\".join(parts[2:-1])
            if parts[:2] != ["build", "obj"] or not parts[-1].endswith(".obj") or folder not in FOLDERS:
                errors.append("%s: %s is neither the source's object nor the SDK's" % (sub, words[1]))
                continue
            linked += 1
            if source(FOLDERS[folder], parts[-1][:-4]) is None:
                errors.append("%s: no source for %s" % (sub, words[1]))
    tools = sorted({*ROOT.glob("tools/*.py"), *ROOT.glob(".github/*.py"), *ROOT.glob("ports/port/tools/*.py"),
                    *ROOT.glob("ports/tools/**/*.py")})
    with tempfile.TemporaryDirectory() as tmp:
        for t in tools:
            try:
                py_compile.compile(str(t), cfile=str(Path(tmp) / "t.pyc"), doraise=True)
            except py_compile.PyCompileError as e:
                errors.append("%s: %s" % (t.relative_to(ROOT).as_posix(), e.msg.strip()))
    files = committed()
    for p in files:
        rel = p.relative_to(ROOT).as_posix()
        if p.suffix.lower() in DATA:
            errors.append("%s: a data file" % rel)
        elif p.stat().st_size > BIG:
            errors.append("%s: %d MB" % (rel, p.stat().st_size >> 20))
    for e in errors:
        print(e)
    print("%d objects from source, %d from the SDK's libraries, %d Python tools, %d files: %s"
          % (linked, sdk, len(tools), len(files), "%d problems" % len(errors) if errors else "all right"))
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
