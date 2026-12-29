"""Lists objects that are one in the original and several in this build (local/aliases.txt). A value set under one name is
then missing under the other: make the second a reference. Constants and zero vectors are harmless.
usage: aliases.py ADDRESSES.tsv PROGRAM.exe OUT.txt   (addresses.py writes the first)"""
import collections, os, subprocess, sys
tsv, exe, out = sys.argv[1:4]
B = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/'
A = collections.defaultdict(set)
for l in open(tsv):
    n, a = l.rstrip('\n').split('\t')[:2]
    if n.startswith('local:'): n = n.split(':', 2)[2]
    n = n.split('.llvm.')[0]
    if '.str' in n or n.startswith(('.L', '_ZTV', '_ZTI', '_ZTS', '_ZGV', '__')): continue
    A[a].add(n)
S = collections.defaultdict(set)
for l in subprocess.run([B + 'llvm-nm.exe', exe], capture_output=True, text=True).stdout.split('\n'):
    p = l.split(' ', 2)
    if len(p) == 3 and p[1] in 'DBRdbr': S[p[2]].add(p[0])
rows = []
for a, ns in A.items():
    h = sorted(n for n in ns if n in S)
    if len(h) > 1 and not set.intersection(*[S[n] for n in h]): rows.append(a + ' ' + ' | '.join(h))
d = subprocess.run([B + 'llvm-cxxfilt.exe'], input='\n'.join(rows), capture_output=True, text=True).stdout
open(out, 'w', encoding='utf8').write(d); print(len(rows), 'objects with several places')
