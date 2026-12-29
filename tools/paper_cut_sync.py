#!/usr/bin/env python3
"""Which files of extern/paper_cut wait: features/paper_cut/waiting.txt.

A file of Paper Cut's that calls something this game can't answer yet would stop the program when it gets there. So such a
file is left out of the program, and every file that needs one of those, until all is answered in features/paper_cut. A run
of this tool after a full build of the objects (all files, waiting or not) writes the list again; tools/link.py leaves those
objects out.

    python tools/paper_cut_sync.py [BUILD_FOLDER]      writes the list, says what the most files wait for
"""
import collections
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")
BUILD = ROOT + "/" + next((a for a in sys.argv[1:] if a[0] != "-"), "build-win")
NM = os.environ.get("PCE_MINGW", "C:/tools/llvm-mingw") + "/bin/llvm-nm"
LIST = ROOT + "/features/paper_cut/waiting.txt"
WHOLE = ("game", "host", "sdk", "core", "zstd", "opus", "imgui", "angelscript", "recomp_achievements")


def symbols(path):
    for _ in range(3):  # (on a very busy computer one of these thousands now and then never ends)
        try:
            text = subprocess.run([NM, "-g", path], capture_output=True, text=True, errors="replace", timeout=60).stdout
            break
        except subprocess.TimeoutExpired:
            pass
    else:
        sys.exit("llvm-nm doesn't end for " + path)
    defined, needed = set(), set()
    for line in text.split("\n"):
        m = re.match(r"(?:[0-9a-f]+|\s+) (\w) (\S+)$", line)
        if m and m[1] == "U":
            needed.add(m[2])
        elif m and m[1] != "w":
            defined.add(m[2])
    return path, defined, needed


def main():
    made = set(re.findall(r"CMakeFiles/[^\s:|]+\.obj", open(BUILD + "/build.ninja", encoding="utf8", errors="replace").read()))
    made = [BUILD + "/" + o for o in made if os.path.exists(BUILD + "/" + o) and "cmake_pch" not in o]
    with ThreadPoolExecutor(12) as pool:
        table = {p: (d, n) for p, d, n in pool.map(symbols, made)}
    ours = {p for p in table if "/paper_cut.dir/" in p}
    rest = [p for p in table if p not in ours and any(f"/{t}.dir/" in p for t in WHOLE)]
    # (what the compiler's own libraries and Windows answer is nobody's here: only names that look like the port's count)
    port = re.compile(r"port[A-Z]|gPort|gPixl_|PAD[A-Z]|VI[A-Z]|OS[A-Z]|GX[A-Z]|DVD[A-Z]|aurora_|launcher[A-Z]|gLauncher|modmgr|codecard|cardart|"
                      r"rtName|port_ap_native|port_crowd|_ZN4rdef|salPc|\bss[LN]|remakeart|portrows|portui|port_evt|modsets|creations|qrcodegen_|gamelook|bindact|mapedit|spmpixl")
    fixed = set().union(*(table[p][0] for p in rest))
    named = lambda s: port.search(s) is not None
    allDefined = fixed.union(*(table[p][0] for p in ours))
    unjoined = ("directors_cut.cpp",)  # its badges are the GameCube game's own items
    waits = {p for p in ours if p.endswith(tuple("/" + f + ".obj" for f in unjoined))}
    why = {p: ["(not joined)"] for p in waits}
    while True:
        have = fixed.union(*(table[p][0] for p in ours - waits))
        more = {p for p in ours - waits if any(named(s) and s not in have for s in table[p][1])}
        if not more:
            break
        for p in more:
            why[p] = sorted(s for s in table[p][1] if named(s) and s not in have)
        waits |= more
    short = lambda p: re.sub(r"\.obj$", "", p.split("/extern/paper_cut/")[-1])
    with open(LIST, "w", encoding="utf8", newline="\n") as file:
        file.write("# Made by tools/paper_cut_sync.py: Paper Cut's files that wait for something this game doesn't answer yet.\n")
        file.writelines(f"{short(p)}\n" for p in sorted(waits, key=short))
    wanted = sorted({s for p in rest for s in table[p][1] if named(s)} - set().union(fixed, *(table[p][0] for p in ours - waits)))
    print(len(ours) - len(waits), "of", len(ours), "files take part;", len(waits), "wait")
    if wanted:
        print("the game's own files need, and it waits or is missing:", " ".join(f"{s}[{next((short(p) for p in ours if s in table[p][0]), '-')}]" for s in wanted))
    missing = collections.Counter(s for p in waits for s in why[p] if s not in allDefined)
    alone = collections.Counter(tuple(s for s in why[p] if s not in allDefined) for p in waits)
    print(len(missing), "functions missing; the most wanted:", ", ".join(f"{s} {n}" for s, n in missing.most_common(40)))
    print("--why:" if "--why" in sys.argv else "")
    if "--why" in sys.argv:
        for p in sorted(waits, key=lambda p: (len(why[p]), short(p))):
            print(short(p), len(why[p]), " ".join(s + ("" if s not in allDefined else "*") for s in why[p][:14]))


if __name__ == "__main__":
    main()
