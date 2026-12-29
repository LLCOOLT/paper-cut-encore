"""Lists what a map of your copy of the game holds, by the names that story scripts can walk to.
usage: names.py [--rom FOLDER] MAP [WORD]     WORD: only names with it, in any case"""
import glob, os, re, sys
from compression import zstd
a = sys.argv[1:]
rom = a[a.index('--rom') + 1] if '--rom' in a else os.environ.get('PCE_ROM') or sys.exit(__doc__)
if '--rom' in a: del a[a.index('--rom'):a.index('--rom') + 2]
if not a: sys.exit(__doc__)
word = a[1].lower() if len(a) > 1 else ''
for path in sorted(glob.glob(f'{rom}/data/map/{a[0]}/data_*.elf.zst')):
    kind = os.path.basename(path)[5:].split('.')[0]
    if kind == 'GobjRes': continue
    data = zstd.decompress(open(path, 'rb').read())
    data = data[:data.find(b'data_' + kind.encode() + b'.cpp')]
    names = [n.decode('utf8', 'ignore') for n in re.findall(rb'[^\x00-\x1f\x7f]{3,}', data[0x40:])]
    names = [n for n in dict.fromkeys(names) if n.isprintable() and '�' not in n and word in n.lower()]
    print(f'{kind}: {" ".join(names)}')
