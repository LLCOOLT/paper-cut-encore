"""Loads a game with three mods in Lua: one that checks what it can do, one with an error and one that never ends.
usage: run.py [--rom FOLDER] [--exe EXE]     Output: build-win/code_mods/log.txt"""
import argparse, os, re, shutil, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/')
ap = argparse.ArgumentParser(); ap.add_argument('--rom', default=os.environ.get('PCE_ROM')); ap.add_argument('--exe', default=R + '/build-win/paper-cut-encore.exe')
o = ap.parse_args()
if not o.rom: sys.exit('give the folder with your game files: --rom FOLDER')
out = R + '/build-win/code_mods'; shutil.rmtree(out, ignore_errors=True); os.makedirs(out + '/save')
for mod in ('probe', 'broken', 'endless'): shutil.copytree(R + '/tests/code_mods/' + mod, out + '/mods/' + mod)
# To the field, as tests/features/run.py goes there.
open(out + '/script.txt', 'w').write('press_until_seq a 1 40000\npress_until_seq a 6 20000\nwait 200\npress_until_seq a 2 30000\npress_until_control a 6000\nwait 300\nend\n')
env = {k: v for k, v in os.environ.items() if not k.startswith('PCE_')}
env.update(PCE_ROM=o.rom, PCE_SHADERS=os.environ.get('PCE_SHADERS', R + '/local/shaders'), PCE_SAVE=out + '/save', PCE_LOG=out + '/log.txt', PCE_DUMP=out + '/crash.dmp',
           PCE_SCRIPT=out + '/script.txt', PCE_START='map=gor_01 story=60 party=1,2 level=20 hp=60 fp=30 coins=55', PCE_HEADLESS='1', PCE_AUTO_TEXT='1',
           PCE_FEATURES=R + '/features', PCE_MODS=out + '/mods')
code = subprocess.run([o.exe], env=env, cwd=out, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600).returncode
lines = re.findall(r'^\[lua\] (.*)$', open(out + '/log.txt', encoding='utf8', errors='replace').read(), re.M)
faults = [l for l in lines if 'BAD' in l]
if code: faults.append('the game ended with code %s' % code)
for wanted in ('[test.probe] map gor_01', '[test.probe] done'):
    if wanted not in lines: faults.append('missing: ' + wanted)
for mod, why in (('broken', 'nil value'), ('endless', 'took too long')):
    if not [l for l in lines if l.startswith(mod + ' stopped: ') and why in l]: faults.append(mod + ' was not stopped')
sys.exit('\n'.join(faults) if faults else print('the mods: %d checks held' % len([l for l in lines if '] good ' in l])))
