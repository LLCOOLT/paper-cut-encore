"""Runs battles by the names of their groups, played by the game itself.
usage: battle.py NAME[,NAME..] [--at "map=gor_01 story=60 party=1"] [--power K] [--no-god] [--real] [--shots] [--minutes M]
Output: build-win/battle/N/{log.txt,shots,crash.dmp}."""
import argparse, os, shutil, subprocess, sys, time
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
sys.path.insert(0, R + '/extern/core/tools'); import story_runner
ap = argparse.ArgumentParser(); ap.add_argument('names'); ap.add_argument('--at', default='map=gor_01 story=60 party=1')
ap.add_argument('--power', default='4'); ap.add_argument('--no-god', action='store_true'); ap.add_argument('--shots', action='store_true')
ap.add_argument('--real', action='store_true', help='with a window, in real time'); ap.add_argument('--minutes', type=float, default=15)
ap.add_argument('--exe', default=R + '/build-win/paper-cut-encore.exe'); ap.add_argument('--rom', default=os.environ.get('PCE_ROM')); o = ap.parse_args()
if not o.rom: sys.exit('give the folder with your game files: --rom FOLDER')
n = 1
while os.path.exists(R + '/build-win/battle/%d' % n): n += 1
folder = R + '/build-win/battle/%d' % n; os.makedirs(folder + '/save')
open(folder + '/script.txt', 'w').write('press_until_seq a 1 9000\npress_until_seq a 6 3000\nwait 200\npress_until_seq a 2 30000\npress_until_control a 6000\nwait 100000000\n')
env = dict(os.environ, PCE_ROM=o.rom, PCE_SHADERS=os.environ.get('PCE_SHADERS', R + '/local/shaders'), PCE_SAVE=folder + '/save', PCE_LOG=folder + '/log.txt',
           PCE_DUMP=folder + '/crash.dmp', PCE_SCRIPT=folder + '/script.txt', PCE_START=o.at, PCE_BATTLE=o.names, PCE_AUTO_BATTLE='2', PCE_WATCH='1')
if not o.no_god: env.update(PCE_GOD='1', PCE_GOD_POWER=o.power)
if not o.real: env['PCE_HEADLESS'] = '1'
if o.shots: env['PCE_SCREENSHOTS'] = folder + '/shots'; os.makedirs(folder + '/shots')
exe = folder + '/game.exe'; shutil.copyfile(o.exe, exe)  # so that a build can go on
slot = story_runner.wait_for_slot()
began = time.time(); p = subprocess.Popen([exe], env=env, cwd=folder, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try: code = p.wait(o.minutes * 60)
except subprocess.TimeoutExpired: p.kill(); p.wait(); code = 'time'
if slot: slot.close()
os.remove(exe)
log = open(folder + '/log.txt', encoding='utf8', errors='replace').read()
print('\n'.join(l for l in log.split('\n') if ('[battle]' in l and 'action command:' not in l and 'command over' not in l) or 'FAIL' in l)); print(folder, 'code', code, '%d s' % (time.time() - began))
