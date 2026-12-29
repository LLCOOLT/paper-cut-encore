"""Syntax-checks game files with the build's flags and sums up the errors.
usage: probe.py [--arm] [--jobs N] FILE...   (paths below game/src, or 'random:N[:SEED]')"""
import collections, concurrent.futures as cf, glob, json, os, random, re, subprocess, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]
arm = '--arm' in args and not args.remove('--arm')
jobs = 8
if '--jobs' in args:
    i = args.index('--jobs'); jobs = int(args[i + 1]); del args[i:i + 2]
files = []
for a in args:
    if a.startswith('random:'):
        p = a.split(':'); every = sorted(glob.glob(root + '/game/src/**/*.cpp', recursive=True))
        random.seed(int(p[2]) if len(p) > 2 else 1); files += random.sample(every, int(p[1]))
    else:
        files += glob.glob(os.path.join(root, 'game/src', a), recursive=True)
mingw = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw')
flags = ['-std=gnu++17', '-DMATCHING=0', '-DENCORE=1', '-DNDEBUG', '-fsigned-char', '-w', '-ferror-limit=0',
         '-fsyntax-only', '-isystem', root + '/sdk/simd', '-isystem', root + '/extern', '-I' + root + '/sdk/include',
         '-I' + root + '/game/include', '-I' + root + '/game/lib/angelscript/include', '-include', root + '/sdk/include/pce/prefix.h']
cxx = [mingw + '/bin/%s-w64-mingw32-clang++.exe' % ('aarch64' if arm else 'x86_64')] + ([] if arm else ['-msse4.2', '-mfma', '-mf16c'])
pch = root + '/build-probe/prefix-%s.pch' % ('arm' if arm else 'x86')
src = root + '/sdk/include/pce/prefix.h'
deps = [src] + glob.glob(root + '/sdk/simd/*.h')
if not os.path.exists(pch) or os.path.getmtime(pch) < max(map(os.path.getmtime, deps)):
    os.makedirs(root + '/build-probe', exist_ok=True)
    subprocess.run(cxx + [f for f in flags[:-2] if f != '-fsyntax-only'] + ['-x', 'c++-header', src, '-o', pch], check=True)
flags = flags[:-2] + ['-include-pch', pch]
def run(f):
    r = subprocess.run(cxx + flags + [f], capture_output=True, text=True, errors='replace', creationflags=0x4000 if os.name == 'nt' else 0)
    return f, r.returncode, re.findall(r'^(.*?):(\d+):\d+: (?:fatal )?error: (.*)$', r.stderr, re.M)
seen = collections.OrderedDict(); ok = 0
with cf.ThreadPoolExecutor(jobs) as ex:
    for f, rc, errs in ex.map(run, files):
        ok += rc == 0
        print('ok  ' if rc == 0 else 'FAIL', len(errs), os.path.relpath(f, root + '/game/src').replace('\\', '/'), flush=True)
        for p, l, m in errs:
            seen.setdefault((os.path.basename(p), l, m), set()).add(f)
print('clean %d of %d' % (ok, len(files)))
for (p, l, m), s in sorted(seen.items(), key=lambda x: -len(x[1]))[:45]:
    print('%3d %s:%s %s' % (len(s), p, l, m[:190]))
