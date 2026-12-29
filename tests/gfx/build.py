"""Builds the graphics layer and its tests into build-gfx/, and runs the tests.
usage: build.py [--no-run] [NAME...]   (NAME: a file of tests/gfx without .cpp; all of them by default)
Needs PCE_MINGW (llvm-mingw) and PCE_VULKAN (the Vulkan SDK: headers, glslang, the validation layer)."""
import concurrent.futures as cf, glob, os, re, subprocess, sys
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/')
mingw = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw')
vulkan = os.environ.get('PCE_VULKAN', 'C:/VulkanSDK')
out = root + '/build-gfx'
LOW = 0x4000 if os.name == 'nt' else 0  # below-normal priority
args = sys.argv[1:]
run = '--no-run' not in args or args.remove('--no-run')
cxx = [mingw + '/bin/x86_64-w64-mingw32-clang++.exe']
flags = ['-std=gnu++17', '-DMATCHING=0', '-DENCORE=1', '-fsigned-char', '-fno-strict-aliasing', '-fno-finite-loops',
         '-fno-delete-null-pointer-checks', '-fwrapv', '-Wall', '-Wno-unused-variable', '-O1', '-g', '-msse4.2', '-mfma', '-mf16c',
         '-isystem', root + '/sdk/simd', '-isystem', root + '/extern', '-I' + root + '/sdk/include', '-isystem', root + '/game/include',
         '-I' + root + '/game/lib/angelscript/include', '-isystem', vulkan + '/Include', '-I' + root + '/host/src', '-I' + root + '/sdk/src', '-I' + out]
library = glob.glob(root + '/host/src/vulkan/*.cpp') + glob.glob(root + '/sdk/src/gfx/*.cpp')
library += [root + '/sdk/src/g3d/binary_file.cpp', root + '/sdk/src/g3d/res_shader.cpp', root + '/sdk/src/util/misc.cpp']
zstd = glob.glob(root + '/extern/zstd/lib/common/*.c') + glob.glob(root + '/extern/zstd/lib/decompress/*.c')
library += glob.glob(root + '/tests/gfx/lib/*.cpp')
window = root + '/host/src/window.cpp'  # only for its own test: it needs the game's side of ending
tests = [root + '/tests/gfx/%s.cpp' % a for a in args] or glob.glob(root + '/tests/gfx/*.cpp')
os.makedirs(out, exist_ok=True)

def shaders():
    """tests/gfx/shaders/*.vert ... as arrays in build-gfx/test_shaders.h."""
    text = ''
    for f in sorted(glob.glob(root + '/tests/gfx/shaders/*')):
        name = re.sub(r'\W', '_', os.path.basename(f))
        r = subprocess.run([vulkan + '/Bin/glslangValidator.exe', '-V', '--target-env', 'vulkan1.1', '--quiet', '--vn', name,
                            '-o', out + '/one.h', f], capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stdout)
        text += re.sub(r'(?m)^\s*(//|#pragma).*\n', '', open(out + '/one.h').read())
    if not os.path.exists(out + '/test_shaders.h') or open(out + '/test_shaders.h').read() != text:
        open(out + '/test_shaders.h', 'w').write(text)

def object_of(f):
    return out + '/' + os.path.relpath(f, root).replace('\\', '_').replace('/', '_') + '.o'

def compile_one(f):
    o = object_of(f); d = o + '.d'
    if os.path.exists(o) and os.path.exists(d):
        deps = re.split(r'(?<!\\)\s+', open(d).read().replace('\\\n', ' ').split(': ', 1)[1].strip())
        if all(os.path.exists(x) and os.path.getmtime(x) <= os.path.getmtime(o) for x in deps):
            return True, ''
    r = subprocess.run((cxx + flags if f.endswith('.cpp') else [mingw + '/bin/x86_64-w64-mingw32-clang.exe', '-O2', '-DZSTD_DISABLE_ASM']) + ['-MD', '-MF', d, '-c', f, '-o', o], capture_output=True, text=True, creationflags=LOW)
    return r.returncode == 0, r.stderr

shaders()
bad = 0
if any(os.path.basename(t).startswith('tool_') for t in tests):
    library += zstd
with cf.ThreadPoolExecutor(4) as pool:
    files = library + [window] + tests
    for f, (ok, text) in zip(files, pool.map(compile_one, files)):
        if text:
            print(text)
        bad += not ok
if bad:
    sys.exit('%d files did not compile' % bad)
env = dict(os.environ, VK_ADD_LAYER_PATH=vulkan + '/Bin', PATH=mingw + '/x86_64-w64-mingw32/bin;' + os.environ['PATH'])
failed = []
for t in tests:
    name = os.path.basename(t)[:-4]
    exe = out + '/' + name + '.exe'
    subprocess.run(cxx + [object_of(t)] + [object_of(f) for f in library + [window] * (name == 'window')] + ['-o', exe, '-luser32', '-lgdi32'], check=True, creationflags=LOW)
    if run and not name.startswith('tool_'):
        print('==', name, flush=True)
        if subprocess.run([exe], env=env, timeout=80, cwd=out).returncode:
            failed.append(name)
if failed:
    sys.exit('failed: ' + ' '.join(failed))
