"""Writes the order the original links its files in, which is the order its static initialisers run in: the script API's
registrations depend on it. The initialiser table of the owner's own main.elf gives it exactly for the files with an
initialiser; the others go by the place of their code.
usage: link_order.py DECOMP_FOLDER BUILD_FOLDER OUT.txt"""
import bisect, collections, csv, glob, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from elftools.elf.elffile import ELFFile
decomp, build, out = sys.argv[1:4]
NM = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/llvm-nm.exe'
e = ELFFile(open(decomp + '/orig/v101/main.elf', 'rb'))
rel = {r['r_offset']: r['r_addend'] for r in e.get_section_by_name('.rela.dyn').iter_relocations()}
tags = {t.entry.d_tag: t.entry.d_val for s in e.iter_segments() if s['p_type'] == 'PT_DYNAMIC' for t in s.iter_tags()}
table = [0x7100000000 + rel[tags['DT_INIT_ARRAY'] + i] for i in range(0, tags['DT_INIT_ARRAYSZ'], 8)]
names = {int(r['Address'], 16): r['Name'] for r in csv.DictReader(l for l in open(decomp + '/data/functions.csv', encoding='utf8') if l[0] != '#')}
where = {}
for a, n in names.items(): where.setdefault(n, []).append(a)
objs = [o.replace('\\', '/') for t in ('game', 'angelscript') for o in glob.glob(f'{build}/CMakeFiles/{t}.dir/**/*.obj', recursive=True) if 'cmake_pch' not in o]
def symbols(o):
    r = subprocess.run([NM, '--defined-only', o], capture_output=True, text=True).stdout.split('\n')
    return [l.split(' ', 2)[2] for l in r if l and l.split(' ', 2)[1] in 'Tt']
with ThreadPoolExecutor(12) as ex: syms = dict(zip(objs, ex.map(symbols, objs)))
count = collections.Counter(s for v in syms.values() for s in set(v))
place = {o: sorted(where[s][0] for s in v if count[s] == 1 and len(where.get(s, [])) == 1) for o, v in syms.items()}
by_name = collections.defaultdict(list)
for o in objs: by_name[os.path.basename(o)[:-4]].append(o)
first = {}
for i, a in enumerate(table):
    n = names.get(a) or ''
    if not n.startswith('_GLOBAL__sub_I_'): continue
    c = [o for o in by_name.get(n[15:], []) if o not in first]
    if not c: print('no file for', n, hex(a)); continue
    if len(c) > 1: c.sort(key=lambda o: min((abs(a - p) for p in place[o]), default=1 << 60))
    first[c[0]] = a
if table != sorted(table): print('the table is not in the order of the code')
key = {o: first.get(o) or (place[o][len(place[o]) // 2] if place[o] else 1 << 60) for o in objs}
order = sorted(objs, key=lambda o: (key[o], o))
rel_ = lambda o: o[len(build) + 1:].split('.dir/', 1)[1][:-4]
open(out, 'w', newline='\n').write('# The original\'s link order (tools/data/link_order.py). New files go to the end.\n' + ''.join(rel_(o) + '\n' for o in order))
print(len(table), 'initialisers,', len(first), 'matched;', sum(not place[o] and o not in first for o in objs), 'files without a place')
