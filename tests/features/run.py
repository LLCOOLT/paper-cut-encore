"""Enters modes, lets the automatic battle player play them, and checks that the player's file is as before.
usage: run.py [--rom FOLDER] [--exe EXE] [TEST..]     Output: build-win/features/N/TEST/log.txt"""
import argparse, glob, json, os, re, shutil, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/')
sys.path.insert(0, R + '/extern/core/tools')
from story_runner import wait_for_slot
ap = argparse.ArgumentParser(); ap.add_argument('tests', nargs='*'); ap.add_argument('--rom', default=os.environ.get('PCE_ROM'))
ap.add_argument('--exe', default=R + '/build-win/paper-cut-encore.exe'); ap.add_argument('--minutes', type=float, default=40); o = ap.parse_args()
if not o.rom: sys.exit('give the folder with your game files: --rom FOLDER')
n = 1
while os.path.exists(R + '/build-win/features/%d' % n): n += 1
OUT = R + '/build-win/features/%d' % n
# All packages, and the ones made for the tests.
shutil.copytree(R + '/features', OUT + '/features')
for name in ('taker', 'kinds', 'wanderer', 'timed', 'short_rush'): shutil.copytree(R + '/tests/features/' + name, OUT + '/features/' + name)
# For the menu's test, whose steps count rows: always the same few.
for name in ('framework', 'mode_kit', 'battle_kit', 'double_coins', 'grand_tour', 'kinds', 'taker', 'timed', 'wanderer'): shutil.copytree(OUT + '/features/' + name, OUT + '/few/' + name)
exe = OUT + '/game.exe'; shutil.copyfile(o.exe, exe)
START = 'map=gor_01 story=60 party=1,2 level=20 hp=%d fp=30 coins=55 items=ITEM_MUSHROOM,ITEM_HONEY_SYRUP'
# To the field, and a step, so that Mario stands and looks as nobody else put him; a save before the mode begins; until it is over; a save.
SCRIPT = ('press_until_seq a 1 40000\npress_until_seq a 6 20000\nwait 200\npress_until_seq a 2 30000\npress_until_control a 6000\npress right\nwait 20\n%ssave\n'
          '%swait %d\npress_until_control %s 400000\nwait 60\n%send\n')
# What goes on by itself; the fade is the one of the last loading.
CLOCK = {'nextFadeInfo', 'playTime', 'time', 'year', 'month', 'day', 'hour', 'minute', 'second'}

def saved(path):
    """A saved text. The rest of an earlier, longer one may follow it."""
    return json.JSONDecoder().raw_decode(open(path, encoding='utf8', errors='replace').read())[0]

def play(name, mode, saves=True, hp=60, power='4', settings=None, menu='', before='', features='features', pause=300, button='a', more={}):
    """The log's [mode] lines. The mode has to leave the player's file as it was; without `saves` it is not saved after it.
    With `menu` (steps of the story script) the mode is not started from outside: the steps have to.
    `before` holds steps for before the first save. `pause` is how long Mario may walk in the mode, in frames; else his
    being free again says that it is over. With `menu` nobody answers messages but the steps.
    `button` is pressed again and again while the mode is on. With `more`, other variables, only the log is looked at."""
    folder = OUT + '/' + name; os.makedirs(folder + '/save')
    open(folder + '/script.txt', 'w').write(SCRIPT % (before, menu, pause, button, 'save\n' if saves else ''))
    if settings is not None: open(folder + '/save/settings.txt', 'w', newline='\n').write(settings)
    env = {k: v for k, v in os.environ.items() if not k.startswith('PCE_')}
    env.update(PCE_ROM=o.rom, PCE_SHADERS=os.environ.get('PCE_SHADERS', R + '/local/shaders'), PCE_SAVE=folder + '/save', PCE_LOG=folder + '/log.txt',
               PCE_DUMP=folder + '/crash.dmp', PCE_SCRIPT=folder + '/script.txt', PCE_START=START % hp, PCE_AUTO_BATTLE='2', PCE_GOD_POWER=power,
               PCE_HEADLESS='1', PCE_SAVE_TEXT=folder + '/file', PCE_FEATURES=OUT + '/' + features, PCE_MODE='' if menu else mode,
               PCE_AUTO_TEXT='0' if menu else '1', **more)
    slot = wait_for_slot()
    p = subprocess.Popen([exe], env=env, cwd=folder, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: code = p.wait(o.minutes * 60)
    except subprocess.TimeoutExpired: p.kill(); p.wait(); code = 'time'
    if slot: slot.close()
    log = open(folder + '/log.txt', encoding='utf8', errors='replace').read()
    need(code == 0, '%s ended with code %s' % (name, code))
    lines = re.findall(r'^\[mode\] (.*)$', log, re.M)
    faults = re.findall(r'^\[(?:feature|script)\] .*(?:needs|has to|no text|no option|no such|not compile|No matching|Exception|waits|can.t read).*$', log, re.M)
    need([f for f in faults if 'kinds.nothing' not in f] == [], 'faults: %s' % faults)
    if more: return lines
    need('%s: entered' % mode in lines and lines[-1] == mode + ': left', 'the mode did not come to its end: %s' % lines)
    first = saved(folder + '/file1')
    if saves:
        d = differences(first, saved(folder + '/file2'))
        need(not d, 'the file has changed: ' + '; '.join(d[:12]))
    else:  # the text was written right after the first save
        need(os.path.getmtime(glob.glob(folder + '/save/data/data*_0.bin')[0]) <= os.path.getmtime(folder + '/file1'), 'the mode could save')
    return lines

class Failed(Exception): pass
def need(holds, what):
    if not holds: raise Failed(what)

def differences(a, b, path=''):
    if isinstance(a, dict) and isinstance(b, dict):
        return [d for k in sorted(set(a) | set(b)) if path or k not in CLOCK for d in differences(a.get(k), b.get(k), path + '/' + k)]
    if isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
        return [d for i, (x, y) in enumerate(zip(a, b)) for d in differences(x, y, path + '/%d' % i)]
    return [] if a == b else ['%s: %s, was %s' % (path, str(b)[:60], str(a)[:60])]

def won():
    lines = play('won', 'short_rush')
    battles = [int(l.rsplit(' ', 1)[1]) for l in lines if l.startswith('battle ')]
    ends = [int(l.rsplit(' ', 1)[1]) for l in lines if l.startswith('won, HP')]
    need(len(battles) >= 3 and len(battles) == len(ends), 'battles: %s' % lines)
    need(battles[1:] == ends[:-1], 'HP was not kept: %s, %s' % (battles, ends))
    need(ends[-1] < battles[0], 'no HP was lost, which proves nothing')
    need(lines[-2].startswith('result:') and lines[-2].endswith('won'), 'the end: %s' % lines)

def lost():
    lines = play('lost', 'short_rush', hp=10, power='0')
    need(lines[-2].startswith('result:') and lines[-2].endswith('lost'), 'the end: %s' % lines)

def spoilt(name='spoilt', saves=True):
    lines = play(name, 'taker', saves)
    need('coins 999, title Taker' in lines and 'lost, as it should be' in lines, 'the mode did not do its work: %s' % lines)

def unsaved():
    spoilt('unsaved', saves=False)

def settings():
    """What the file says, what it can't say, what it doesn't say, and what it says of others."""
    text = '# mine\nother.thing = 5\nkinds.switch = off\nkinds.choice = hard\nkinds.number = 125\nkinds.wrong = normal\ndouble_coins.battles = %s\n'
    coins = {}
    for value in ('off', 'on'):
        lines = play('settings_' + value, 'kinds', settings=text % value)
        need('kinds 0 2 hard 125 0 7' in lines and 'set truefalsefalse' in lines and 'kinds 0 2 hard 150 0 7' in lines, 'values: %s' % lines)
        after = open(OUT + '/settings_%s/save/settings.txt' % value).read()
        need(after == (text % value).replace('125', '150'), 'the settings file: %s' % after)
        coins[value] = [int(l[6:]) for l in lines if l.startswith('coins ')][0] - 55
    need(coins['off'] > 0 and coins['on'] == 2 * coins['off'], 'coins: %s' % coins)

def defaults():
    """No file yet."""
    lines = play('defaults', 'kinds')
    need('kinds 1 1 100 0 7' in lines, 'values: %s' % lines)
    need(open(OUT + '/defaults/save/settings.txt').read() == 'kinds.number = 150\n', 'the new settings file')

def press(keys): return ''.join('press %s\nwait 200\n' % key for key in keys.split())
def open_menu(keys): return press('start l x') + 'wait 100\n' + press(keys)
# The pause menu gives a key item when it is first opened, and Mario turns.
BEFORE = press('start l x b') + 'press_until_control a 6000\n'
OPTIONS = (open_menu('ddown a a a ddown a') + press('b ddown a a') + press('ddown ddown a ddown ddown a a') + press('b ddown a a b b b') +
           'press_until_control a 6000\n')
# The modes of the folder "few", as the menu lists them.
MODES = ['grand_tour', 'kinds', 'taker', 'timed', 'wanderer']
def start_mode(mode): return open_menu('a ' + 'ddown ' * MODES.index(mode) + 'a') + 'wait 500\n' + press('a')

def check_menu(lines, name):
    need('coins 999, title Taker' in lines, 'the mode did not do its work: %s' % lines)
    need('the button was pressed' in lines, 'the button: %s' % lines)
    after = open(OUT + '/' + name + '/save/settings.txt').read()
    need(after == 'double_coins.battles = on\nkinds.number = 150\n', 'the settings file: %s' % after)

def check_tour(lines):
    maps = [l for l in lines if l.startswith('on ')]
    need(('on tik_01', 'on hei_00') in zip(maps, maps[1:]), 'the maps: %s' % lines)
    tour = lines[lines.index('grand_tour: entered'):lines.index('grand_tour: left')]
    need(len([l for l in tour if l.startswith('won, HP')]) == 2, 'the battles: %s' % lines)

def check_wanderer(lines):
    need('nowhere falsefalse' in lines and 'there true hei_00' in lines and 'on true' in lines, 'the ways: %s' % lines)
    need(not [l for l in lines if 'should not' in l], 'the game over did not end the mode: %s' % lines)

def check_timed(lines):
    need('left at first true, stopped false' in lines and 'lose, on hei_00, after 6 seconds true' in lines, 'the clock: %s' % lines)

def menu():
    """Options and modes by the menu: a switch, a number on the list's second page, a button, and a mode."""
    check_menu(play('menu', 'taker', settings='', menu=OPTIONS + start_mode('taker'), features='few', before=BEFORE), 'menu')

def tour():
    """Two maps with a battle on each, and back."""
    check_tour(play('tour', 'grand_tour'))

def wanderer():
    """Places that don't exist, a changed clock, a partner sent away and a game over far from home."""
    check_wanderer(play('wanderer', 'wanderer'))

def timed():
    """A mode without battles, lost by its time limit."""
    check_timed(play('timed', 'timed', pause=6000))

def together():
    """The four above in one game, one after the other by the menu."""
    back = 'wait 300\npress_until_control a 400000\nwait 100\n'
    steps = OPTIONS + ''.join(start_mode(mode) + back for mode in ('taker', 'wanderer', 'grand_tour')) + start_mode('timed')
    lines = play('together', 'timed', settings='', menu=steps, features='few', before=BEFORE, pause=6000)
    for check in (lambda l: check_menu(l, 'together'), check_wanderer, check_tour, check_timed): check(lines)

def rush():
    """All sixteen bosses: A chooses Start on the mode's first page and goes on after each battle."""
    lines = play('rush', 'boss_rush', power='9')
    need('result: 16 of 16, won' in lines, 'the end: %s' % lines)

def pit():
    """The Pit of 1000 Trials, lost on its first floor. No question comes before floor 10."""
    lines = play('pit', 'pit_1000', hp=10, power='0', settings='pit_1000.seed = 7\n')
    need('floor 0, seed 7' in lines and lines[-2] == 'result: floor 0, lost', 'the run: %s' % lines)

def boards():
    """No results are there yet."""
    need('result: 0 boards' in play('boards', 'leaderboards'), 'the boards of a new player')

def rogue():
    """The Roguelike's first question, answered with its last row: no run begins, and none is kept."""
    lines = play('rogue', 'roguelike', button='b')
    need(not [l for l in lines if l.startswith('run: ') or l.startswith('result: ')], 'a run began: %s' % lines)
    need(not os.path.exists(OUT + '/rogue/save/roguelike_history.txt'), 'the history has a run')

def scripts():
    """Every script of the packages compiles, also those of modes and pages that no test opens, and the game goes on with all of them loaded. The options' own are loaded anyway."""
    own = re.compile(r'^script *= *(\S+)', re.M)
    files = []
    for path in sorted(glob.glob(OUT + '/features/*/*.as')):
        folder, options = os.path.dirname(path), os.path.dirname(path) + '/options.txt'
        if not (os.path.exists(options) and os.path.basename(path) in own.findall(open(options, encoding='utf8').read())):
            files.append(os.path.basename(folder) + '/' + os.path.basename(path))
    lines = play('scripts', 'short_rush', more={'PCE_CHECK_SCRIPTS': ' '.join(files)})
    need('scripts: %d of %d' % (len(files), len(files)) in lines, 'some do not compile')
    need(lines[-1] == 'short_rush: left', 'the game did not go on with all of them loaded: %s' % lines)

TESTS = [won, lost, spoilt, unsaved, settings, defaults, menu, tour, wanderer, timed, rush, pit, boards, rogue, scripts]
ALONE = [together]  # only when they are asked for
print(OUT, flush=True); bad = 0
for test in TESTS + ALONE:
    if test.__name__ not in (o.tests or [t.__name__ for t in TESTS]): continue
    try: test(); print('PASS', test.__name__, flush=True)
    except Failed as e: bad += 1; print('FAIL %s: %s' % (test.__name__, e), flush=True)
os.remove(exe); sys.exit(bad > 0)
