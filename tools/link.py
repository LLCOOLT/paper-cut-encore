"""Links the program from build-win's objects. A first try finds what is missing; tools/gen_missing.py then writes stand-ins
that print their name and stop. usage: link.py [BUILD_FOLDER]. For Windows on ARM: PCE_ARCH=aarch64, a folder that was made with
cmake/mingw-arm64.cmake, and SDL's library for it in FOLDER-sdl3."""
import glob, os, re, subprocess, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
build = os.path.join(root, next((a for a in sys.argv[1:] if a[0] != '-'), 'build-win')).replace('\\', '/')
bin_ = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/%s-w64-mingw32-clang++.exe' % os.environ.get('PCE_ARCH', 'x86_64')
objs = []
for t in ('host', 'sdk', 'game', 'angelscript', 'zstd', 'core', 'paper_cut', 'opus', 'imgui', 'recomp_achievements', 'vpx'):
    objs += glob.glob(f'{build}/CMakeFiles/{t}.dir/**/*.obj', recursive=True)
objs = [o.replace('\\', '/') for o in objs if 'cmake_pch' not in o]
# Only what the build makes now: a file that left the lists still has its object in the folder.
made = set(re.findall(r'CMakeFiles/[^\s:|]+\.obj', open(build + '/build.ninja', encoding='utf8', errors='replace').read()))
objs = [o for o in objs if o[len(build) + 1:] in made]
# The build folder keeps the object of a file that was removed: it must not come back into the program that way.
gone = [o for o in objs if not any(os.path.exists(os.path.join(p, o[len(build) + 1:].split('.dir/', 1)[1][:-4])) for p in (root, build))]
objs = [o for o in objs if o not in gone]
if gone: print('left out, their files are gone:', ', '.join(os.path.basename(o) for o in gone))
# Paper Cut's files that wait for what this game doesn't answer yet (tools/paper_cut_sync.py)
waiting = {l.strip() for l in open(root + '/features/paper_cut/waiting.txt') if l[0] != '#'}
objs = [o for o in objs if '/paper_cut.dir/' not in o or o.split('/extern/paper_cut/')[-1][:-4] not in waiting]
# The start-up code runs the files' static initialisers from the last file to the first. The original's order is needed:
# scripts' types have to be registered before what uses them. Files that are not the original's run first.
order = {l.strip(): i for i, l in enumerate(open(root + '/tools/link_order.txt')) if l[0] != '#'}
objs.sort(key=lambda o: (-order.get(o[len(build) + 1:].split('.dir/', 1)[1][:-4], -1), o))
open(build + '/objects.rsp', 'w').write('\n'.join(f'"{o}"' for o in objs))
sdl_lib = (build + '-sdl3' if 'PCE_ARCH' in os.environ else root.replace('\\', '/') + '/build-sdl3') + '/libSDL3.a'
extra_libs = [sdl_lib] if os.path.exists(sdl_lib) else []
extra_libs += glob.glob(build + '/zlib-ng/*.a')
flags = ['-static', '-g', '-Wl,--disable-dynamicbase', '@' + build + '/objects.rsp'] + extra_libs + ['-Wl,--stack,8388608', '-lbcrypt', '-lws2_32', '-lwinhttp', '-lole32', '-loleaut32', '-luuid', '-luser32', '-lgdi32', '-lwinmm', '-lsynchronization', '-limm32', '-lversion', '-lsetupapi', '-lcfgmgr32', '-lmfplat', '-lmfreadwrite', '-lmfuuid', '-ldbghelp', '-lshell32', '-ladvapi32']
# The program's picture and its version, which Windows keeps inside the program (port/windows).
version = re.search(r'PCE_VERSION "([^"]+)"', open(root + '/game/include/encore/version.h').read()).group(1)
numbers = (re.findall(r'\d+', version) + ['0'] * 4)[:4]
subprocess.run([bin_.replace('clang++', 'windres'), '-I', root + '/port/windows', '-D', 'VERSION_NUMBERS=' + ','.join(numbers),
                '-D', 'VERSION_TEXT=\\"' + version + '\\"', root.replace('\\', '/') + '/port/windows/paper-cut-encore.rc', build + '/program.res.o'], check=True)
flags.append(build + '/program.res.o')
def link(extra, log):
    r = subprocess.run([bin_] + flags + extra + ['-o', build + '/paper-cut-encore.exe'], capture_output=True, text=True, errors='replace')
    open(log, 'w', encoding='utf8').write(r.stderr)
    return r
stubs = build + '/missing.S'
r = link(['-Wl,--error-limit=0', '-Wl,--no-demangle', '-Wl,--allow-multiple-definition'] if '--look' in sys.argv else ['-Wl,--error-limit=0', '-Wl,--no-demangle'], build + '/link1.log')
if r.returncode:
    other = [l for l in r.stderr.split('\n') if 'error:' in l and 'undefined symbol' not in l]
    print(len(objs), 'objects; other errors:', len(other)); print('\n'.join(other[:25]))
    subprocess.run([sys.executable, root + '/tools/gen_missing.py', build + '/link1.log', stubs, build + '/missing.txt'] + (['--arm'] if os.environ.get('PCE_ARCH') == 'aarch64' else []), check=True)
    r = link([stubs], build + '/link2.log')
else: open(build + '/missing.txt', 'w').close()
print('linked' if r.returncode == 0 else 'failed:\n' + r.stderr[-3000:])
sys.exit(r.returncode)
