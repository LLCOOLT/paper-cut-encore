"""Unpacks the shader archives of an extracted game folder and counts the programs in them.

    py -I census.py <game folder> <output folder>

Writes <output>/raw/<name>.bin (unpacked archives) and <output>/census.tsv, one row per shader container and
stage. The counts come from a plain search for container headers in the bytes, not from the archive's own
tables, so that they are independent of the translation tool. The tool has to account for every row.
Needs Python 3.14 or later (compression.zstd).
"""
import collections, glob, os, struct, sys
from compression import zstd

STAGES = ("vertex", "hull", "domain", "geometry", "pixel", "compute")


def u(d, o, f):
    return struct.unpack_from("<" + f, d, o)[0]


def containers(d):
    i = d.find(b"BNSH")
    while i >= 0:
        if d[i + 0x60:i + 0x64] != b"grsc":
            raise SystemExit("container without a grsc block at %x" % i)
        yield i
        i = d.find(b"BNSH", i + 4)


def main(game, out):
    os.makedirs(out + "/raw", exist_ok=True)
    files = sorted(glob.glob(game + "/shaders/*.bfsha.zst") + glob.glob(game + "/effect/particle/*.ptcl.zst"))
    total = collections.Counter()
    with open(out + "/census.tsv", "w", newline="\n") as w:
        w.write("archive\tcontainer\tprograms\t" + "\t".join(STAGES) + "\n")
        for f in files:
            name = os.path.basename(f)[:-4]
            d = zstd.decompress(open(f, "rb").read())
            p = out + "/raw/" + name + ".bin"
            if not os.path.exists(p) or os.path.getsize(p) != len(d):
                open(p, "wb").write(d)
            row = collections.Counter()
            for index, b in enumerate(containers(d)):
                count, first = u(d, b + 0x7c, "I"), u(d, b + 0x80, "Q")
                c = collections.Counter(programs=count)
                for v in range(count):
                    program = b + u(d, b + first + v * 0x40 + 0x10, "Q")
                    for s, stage in enumerate(STAGES):
                        code = u(d, program + 8 + s * 8, "Q")
                        c[stage] += code != 0
                w.write("\t".join(map(str, [name, index, count] + [c[s] for s in STAGES])) + "\n")
                row += c
            print(name, dict(row))
            total["shaders" if "bfsha" in name else "effects", "programs"] += row["programs"]
            for s in STAGES:
                total["shaders" if "bfsha" in name else "effects", s] += row[s]
    print({k: v for k, v in total.items()})


main(*sys.argv[1:3])
