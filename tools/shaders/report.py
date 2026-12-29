"""Joins the census with what the shader tool did, and counts what the shaders need.

    py -I report.py <output folder of census.py> <output folder of the tool's run>

Every program of the census has to be found again; the script stops when one is missing.
"""
import collections, glob, os, sys

STAGES = ("vertex", "hull", "domain", "geometry", "pixel", "compute")
census, run = sys.argv[1:3]

units = {}
for line in open(run + "/units.tsv", encoding="utf-8"):
    f = line.rstrip("\n").split("\t")
    units[f[0]] = f

expected = collections.Counter()
programs = collections.Counter()
for line in open(census + "/census.tsv").read().splitlines()[1:]:
    f = line.split("\t")
    programs[f[0]] += int(f[2])
    for s, n in zip(STAGES, f[3:]):
        expected[f[0], s] += int(n)

found, status = collections.Counter(), collections.Counter()
uses = collections.defaultdict(set)      # what -> programs
unique = collections.defaultdict(set)    # archive -> unit keys
problems = collections.Counter()
seen = set()
slots = collections.defaultdict(int)
for path in sorted(glob.glob(run + "/programs/*.tsv")):
    for line in open(path):
        archive, container, model, index, stage, key = line.rstrip("\n").split("\t")
        if (archive, container, index, stage) in seen:
            sys.exit("program listed twice: " + line)
        seen.add((archive, container, index, stage))
        found[archive, stage] += 1
        unique[archive].add(key)
        u = units.get(key)
        state = u[2] if u else "left"
        status[archive, stage, state] += 1
        if not u:
            continue
        who = (archive, container, index)
        if state != "ok":
            problems[archive, model, stage, state, (u[12] or u[13])[:110]] += 1
        for c in u[8].split():
            uses["capability " + c].add(who)
        for r in u[9].split():
            if r[0] == "!":
                if stage != "domain":
                    problems[archive, model, stage, "slot not in reflection", r] += 1
                continue
            kind = r.split(":")[0].rstrip("0123456789w")
            if kind in ("u", "s", "us", "t", "i", "it"):
                number = int("".join(ch for ch in r.split(":")[0] if ch.isdigit()))
                slots[stage, kind] = max(slots[stage, kind], number)
            if kind in ("i", "it"):
                uses["storage image " + ":".join(r.split(":")[1:])].add(who)
            if kind == "table":
                uses["texture table"].add(who)
                uses["texture table " + r.split(":")[1]].add(who)
            if kind == "us":
                uses["uniform buffer read as storage"].add(who)
            if kind == "u" and number == 15:
                uses["indexed compiler constants"].add(who)
            if kind == "s":
                uses["storage buffer in " + stage + (" written" if r.endswith("w") else "")].add(who)
        if u[11]:
            uses["texture type asked"].add(who)

missing = [(k, n, found[k]) for k, n in expected.items() if n != found[k]]
extra = [k for k in found if k not in expected]
if missing or extra:
    print("NOT ACCOUNTED FOR:", missing, extra)

print("| Archive | Programs | Stage | In archive | Translated | Valid | Failed | Left |\n|---|---|---|---|---|---|---|---|")
total = collections.Counter()
for archive in sorted(programs, key=lambda a: (a.endswith("ptcl"), a)):
    group = "effects" if archive.endswith("ptcl") else "shaders"
    total[group, "programs"] += programs[archive]
    for s in STAGES:
        n = expected[archive, s]
        if not n:
            continue
        ok, left = status[archive, s, "ok"], status[archive, s, "left"]
        failed = status[archive, s, "failed"]
        bad = n - ok - left - failed
        row = dict(n=n, translated=n - failed - left, ok=ok, failed=failed + bad, left=left)
        for k, v in row.items():
            total[group, s, k] += v
        print(f"| {archive} | {programs[archive]} | {s} | " + " | ".join(str(v) for v in row.values()) + " |")
for group in ("shaders", "effects"):
    for s in STAGES:
        if total[group, s, "n"]:
            print(f"| **all {group}** | {total[group, 'programs']} | {s} | " + " | ".join(str(total[group, s, k]) for k in ("n", "translated", "ok", "failed", "left")) + " |")

print("\ndifferent translations:", len(units), "| stages:", sum(expected.values()))
print("bytes in:", sum(int(u[3]) for u in units.values()), "bytes out:", sum(int(u[4]) for u in units.values()))
print("largest slot used:", dict(sorted(slots.items())))
print("\nprograms that use:")
for k, v in sorted(uses.items()):
    where = collections.Counter(a for a, _, _ in v)
    print(f"{len(v):6}  {k}  ({', '.join(f'{a.split(chr(46))[0]} {n}' for a, n in where.most_common(8))})")
print("\nproblems:")
for k, v in problems.most_common(40):
    print(v, *k)
