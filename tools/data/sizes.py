"""Compares the size of each object in the decompilation with the room it has in the original (up to the next known address).
A table that is too small makes the port write over its neighbours; matching the code cannot show it.
usage: sizes.py DECOMP_FOLDER ADDRESSES.tsv OUT.txt"""
import bisect, collections, glob, os, subprocess, sys
from concurrent.futures import ProcessPoolExecutor
from elftools.elf.elffile import ELFFile
root, tsv, out = sys.argv[1:4]
def sizes(p):
    r = {}; e = ELFFile(open(p, 'rb')); b = os.path.basename(p)
    for y in e.get_section_by_name('.symtab').iter_symbols():
        if y['st_info']['type'] == 'STT_OBJECT' and y['st_size'] and isinstance(y['st_shndx'], int):
            sec = e.get_section(y['st_shndx']).name
            r[y.name] = (y['st_size'], sec, b); r['local:' + b + ':' + sec.split('.', 2)[-1]] = (y['st_size'], sec, b)
    return r
if __name__ == '__main__':
    A = {l.split('\t')[0]: int(l.split('\t')[1], 16) for l in open(tsv)}
    S = {}
    objs = glob.glob(root + '/build/lto/*.lto.o') + glob.glob(root + '/build/obj/**/*.o', recursive=True)
    with ProcessPoolExecutor(6) as ex:
        for r in ex.map(sizes, objs, chunksize=16):
            for k, v in r.items(): S.setdefault(k, v)
    known = sorted(set(A.values())); rows = []
    for n, a in A.items():
        if n not in S: continue
        size, sec, b = S[n]; i = bisect.bisect_right(known, a)
        room = known[i] - a if i < len(known) else 0
        rows.append((room - size, a, size, room, sec.split('.')[1], n))
    f = subprocess.run([os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/llvm-cxxfilt.exe'], input='\n'.join(r[5].split(':')[-1] if r[5].startswith('local:') else r[5] for r in rows), capture_output=True, text=True).stdout.split('\n')
    rows = sorted(zip(rows, f), key=lambda x: -abs(x[0][0]))
    with open(out, 'w', encoding='utf8') as o:
        for (d, a, size, room, sec, n), name in rows: o.write(f'{d:#x}\t{a:#x}\t{size:#x}\t{room:#x}\t{sec}\t{name}\t{n}\n')
    print(len(rows), 'objects;', sum(r[0][0] > 0x40 for r in rows), 'with more room than size;', sum(r[0][0] < 0 for r in rows), 'larger than their room')
