"""Paper Cut's shared functions that Paper Cut's own game calls and nothing here does: what a feature still lacks here.
usage: unused_hooks.py PAPER_CUT_FOLDER   (after a build; writes build-win/unused_hooks.txt)"""
import collections, glob, os, re, subprocess, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/'); pc = sys.argv[1].replace('\\', '/')
nm = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/llvm-nm.exe'
objs = [l.strip('"\n') for l in open(root + '/build-win/objects.rsp')]
open(root + '/build-win/nm.rsp', 'w').write('\n'.join('"%s"' % o for o in objs))
out = subprocess.run([nm, '-A', '-g', '@' + root + '/build-win/nm.rsp'], capture_output=True, text=True, errors='replace').stdout
defined, used = {}, collections.defaultdict(set)
for l in out.split('\n'):
    m = re.match(r'(.+\.obj): *([0-9a-fA-F]*) +([A-Za-z]) (\S+)$', l)
    if not m: continue
    o, _, k, n = m.groups()
    b = re.match(r'_Z(\d+)(.+)', n)
    if b: n = b.group(2)[:int(b.group(1))]
    if k in 'Uu': used[n].add(o)
    elif '/extern/paper_cut/' in o and k in 'TBDR': defined.setdefault(n, o)
words = collections.defaultdict(set)
for top in ('port/src', 'port/settings', 'src', 'port/include'):
    for d, _, fs in os.walk(pc + '/' + top):
        for f in fs:
            if f.endswith(('.c', '.cpp', '.inc')):
                p = d.replace('\\', '/') + '/' + f; t = open(p, encoding='utf8', errors='replace').read()
                for w in set(re.findall(r'\b(\w+)\s*\(', t)): words[w].add(p[len(pc) + 1:])
rows = [(defined[n].split('/extern/paper_cut/')[1][:-4], n, sorted(words[n])) for n in defined if n in words and n not in used]
rows.sort()
with open(root + '/build-win/unused_hooks.txt', 'w', encoding='utf8') as f:
    for a, n, w in rows: f.write('%s\t%s\t%s\n' % (a, n, ' '.join(w)))
print(len([n for n in defined if n in words]), 'shared functions are called by Paper Cut\'s game;', len(rows), 'of them by nothing here, in', len({r[0] for r in rows}), 'files')
