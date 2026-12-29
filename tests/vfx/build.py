"""Builds the effect library and its tests into build-vfx/, and runs the tests.
usage: build.sh [--no-run] [--asan] NAME [ARGUMENT...]   (NAME: a file of tests/vfx without .cpp)
The tests read the effect files from local/shaders/raw (docs/EFFECTS.md, "Tests")."""
import concurrent.futures as cf, glob, os, re, subprocess, sys
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/')
mingw, vulkan = os.environ['PCE_MINGW'], os.environ['PCE_VULKAN']
LOW = 0x4000 if os.name == 'nt' else 0  # below-normal priority
args = sys.argv[1:]
run = '--no-run' not in args or args.remove('--no-run')
asan = '--asan' in args and not args.remove('--asan')
name, arguments = args[0], args[1:]
out = root + ('/build-vfx-asan' if asan else '/build-vfx')
extra = ['-fsanitize=address,undefined', '-fno-sanitize=alignment,function,vptr,enum', '-fno-sanitize-recover=undefined'] if asan else []
cxx = mingw + '/bin/x86_64-w64-mingw32-clang++.exe'
flags = ['-std=gnu++17', '-DMATCHING=0', '-DENCORE=1', '-fsigned-char', '-fno-strict-aliasing', '-fno-finite-loops',
         '-fno-delete-null-pointer-checks', '-fwrapv', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-missing-field-initializers',
         '-Wno-sign-compare', '-O1', '-g', '-msse4.2', '-mfma', '-mf16c', '-fmax-type-align=8',
         '-isystem', root + '/sdk/simd', '-isystem', root + '/extern', '-I' + root + '/sdk/include', '-isystem', root + '/game/include',
         '-isystem', vulkan + '/Include', '-I' + root + '/host/src', '-I' + root + '/sdk/src', '-I' + root + '/tests/gfx',
         '-I' + out]
files = glob.glob(root + '/sdk/src/vfx/*.cpp') + glob.glob(root + '/sdk/src/gfx/*.cpp') + glob.glob(root + '/host/src/vulkan/*.cpp')
files += [root + '/sdk/src/g3d/binary_file.cpp', root + '/sdk/src/g3d/res_shader.cpp', root + '/sdk/src/util/misc.cpp']
files += [root + '/tests/vfx/%s.cpp' % name] + ([root + '/tests/gfx/lib/common.cpp'] if name == 'draw' else [])
os.makedirs(out, exist_ok=True)
open(out + '/test_shaders.h', 'a').close()  # tests/gfx/common.h includes it; nothing here uses its shaders
times = {}

def modified(path):
    if path not in times:
        times[path] = os.path.getmtime(path) if os.path.exists(path) else 1e20
    return times[path]

def object_of(f):
    return out + '/' + os.path.relpath(f, root).replace('\\', '_').replace('/', '_') + '.o'

def compile_one(f):
    o, d = object_of(f), object_of(f) + '.d'
    if os.path.exists(o) and os.path.exists(d):
        deps = re.split(r'(?<!\\)\s+', open(d).read().replace('\\\n', ' ').split(': ', 1)[1].strip())
        if all(modified(x) <= os.path.getmtime(o) for x in deps):
            return True, ''
    prefix = ['-include', 'pce/prefix.h'] if '/vfx' in f.replace(root, '') else []  # as CMakeLists.txt has it
    r = subprocess.run([cxx] + flags + prefix + extra + ['-MD', '-MF', d, '-c', f, '-o', o], capture_output=True, text=True, creationflags=LOW)
    return r.returncode == 0, r.stderr

bad = 0
with cf.ThreadPoolExecutor(5) as pool:
    for f, (ok, text) in zip(files, pool.map(compile_one, files)):
        if text and (not ok or 'vfx' in f):
            print(text)
        bad += not ok
if bad:
    sys.exit('%d files did not compile' % bad)
exe = '%s/%s.exe' % (out, name)
subprocess.run([cxx] + extra + [object_of(f) for f in files] + ['-o', exe, '-luser32', '-lgdi32'], check=True, creationflags=LOW)
if run:
    env = dict(os.environ, VK_ADD_LAYER_PATH=vulkan + '/Bin', PATH=mingw + '/x86_64-w64-mingw32/bin;' + os.environ['PATH'])
    sys.exit(subprocess.run([exe] + arguments, env=env, cwd=root, creationflags=LOW).returncode)
