"""One running game that checks many features, one after the other: starts it, sends steps, reads what the log says.
usage: live.py start FOLDER [--start "map=gor_01 story=60 .."] [--headless] [--save FOLDER] [--env NAME=VALUE ..] [--exe EXE]
           starts a game that waits for steps and stays until it ends (run it in the background); FOLDER: its log, its save, its script
       live.py send FOLDER STEP ..     sends steps of a story script, and the ones of game/src/encore/pilot_checks.cpp without "where"
       live.py run FOLDER FILE ..      runs the functions check_* of Python files with the game; each says what it measured
In a check: g.do(STEP ..) returns the new part of the log; g.stats() numbers; g.expect(ID, holds, what) keeps a result."""
import argparse, json, os, re, shutil, subprocess, sys, time, traceback
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace('\\', '/')
sys.path[:0] = [R + '/extern/core/tools', R + '/tests/features']; sys.dont_write_bytecode = True
OWN = set('set get keep button mode stats page row battle player messages pouch item drop wear warp script file key mouse click wheel push touch type clip sound picture hands pad pads settings search read shake unit random nap net param layers window styles later places people things put leave_room seat call garble watch letter motion choose to_title checksave plug letters holds computer'.split())
BOOT = 'press_until_seq a 1 2000000\npress_until_seq a 6 2000000\nwait 200\npress_until_seq a 2 2000000\npress_until_control a 200000\n'  # frames pass faster than the disk reads
START = 'map=gor_01 story=60 party=1,2 level=20 hp=60 fp=30 coins=55 sp=300 maxsp=300 stars=3 items=ITEM_MUSHROOM,ITEM_HONEY_SYRUP'

def read(path):
    try: return open(path, 'rb').read().decode('utf8', 'replace').replace('\r\n', '\n')
    except OSError: return ''

def wait_for_memory(need=7.5, limit=600):
    """A game reserves about 4 GB: starting one with less than that left ends others too. PCE_TURN=1: the caller has waited."""
    if os.name != 'nt' or os.environ.get('PCE_TURN'): return
    import ctypes, random, time
    class Status(ctypes.Structure):
        _fields_ = [('size', ctypes.c_uint32), ('load', ctypes.c_uint32)] + [(n, ctypes.c_uint64) for n in ('ram', 'ram_free', 'all', 'free', 'v', 'v_free', 'x')]
    end = time.time() + limit; time.sleep(random.random() * 6)
    while True:
        m = Status(); m.size = ctypes.sizeof(m); ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
        if m.free > need * 2**30: return
        if time.time() > end: raise SystemExit('no memory for another game (%.1f GB free)' % (m.free / 2**30))
        time.sleep(4 + random.random() * 6)

def start(o):
    wait_for_memory()
    from story_runner import wait_for_slot
    folder = os.path.abspath(o.folder).replace('\\', '/'); os.makedirs(folder, exist_ok=True)
    save = folder + '/save'
    if o.all:  # their pages before the game would stop the way in
        o.env = ['PCE_ALL_FEATURES=1'] + o.env; o.settings = 'title_menu.on = off;adventure_setup.on = off' + (';' + o.settings if o.settings else '')
    if o.save: shutil.copytree(o.save, save, dirs_exist_ok=True)
    os.makedirs(save, exist_ok=True)
    if not o.raw or o.keys:  # the pilot's presses pass the features by, and the menu over the title is one
        os.makedirs(save + '/paper_cut', exist_ok=True)
        with open(save + '/paper_cut/settings.txt', 'a', newline='\n') as f: f.write('title_menu=0\n' + ''.join(k.strip() + '\n' for k in (o.keys or '').split(';') if k.strip()))
    if not o.raw and 'adventure_setup.on' not in (o.settings or ''): o.settings = 'adventure_setup.on = off' + (';' + o.settings if o.settings else '')  # (the page of a new file, too)
    if o.settings: open(save + '/settings.txt', 'w', newline='\n').write(o.settings.replace(';', '\n') + '\n')
    shutil.rmtree(folder + '/features', ignore_errors=True); shutil.copytree(R + '/features', folder + '/features')
    for name in ('taker', 'kinds', 'timed', 'wanderer', 'short_rush'): shutil.copytree(R + '/tests/features/' + name, folder + '/features/' + name)
    shutil.copytree(R + '/extern/paper_cut/assets', folder + '/assets', dirs_exist_ok=True)
    exe = folder + '/game.exe'; shutil.copyfile(o.exe, exe)
    for f in ('live.txt', 'log.txt'): open(folder + '/' + f, 'w').close()
    if os.path.exists(folder + '/ended'): os.remove(folder + '/ended')
    open(folder + '/script.txt', 'w', newline='\n').write(BOOT if not o.raw else o.raw.replace(';', '\n') + '\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith('PCE_')}
    env.update(PCE_ROM=os.environ['PCE_ROM'], PCE_SHADERS=os.environ.get('PCE_SHADERS', R + '/local/shaders'), PCE_SAVE=save, PCE_LOG=folder + '/log.txt',
               PCE_DUMP=folder + '/crash.dmp', PCE_SCRIPT=folder + '/script.txt', PCE_LIVE=folder + '/live.txt', PCE_FEATURES=folder + '/features',
               TTYD_OFFSCREEN='1',  # Paper Cut's code shows none of the system's windows then
               PCE_RELAY='ws://127.0.0.1:9')  # nobody answers there: no test asks a real relay
    if o.start: env['PCE_START'] = o.start
    env['PCE_HEADLESS' if o.headless else 'PCE_FAST'] = '1'
    env.update(p.split('=', 1) for p in o.env); env = {k: v for k, v in env.items() if v or not k.startswith('PCE_')}  # NAME= takes it away
    if env.get('PCE_RELAY'): env.setdefault('TTYD_ONLINE_RELAY', env['PCE_RELAY'])  # the name that Paper Cut's rooms read
    slot = wait_for_slot(); print('started', time.strftime('%H:%M'), flush=True)
    p = subprocess.Popen([exe], env=env, cwd=folder, stdout=open(folder + '/out.txt', 'w'), stderr=subprocess.DEVNULL)
    open(folder + '/pid', 'w').write(str(p.pid))
    code = p.wait()
    if slot: slot.close()
    open(folder + '/ended', 'w').write(str(code)); print('ended with code', code, time.strftime('%H:%M'), flush=True)
    if os.path.exists(folder + '/crash.dmp'): print(where_crashed(folder))

def where_crashed(folder):
    lldb = os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/lldb.exe'
    r = subprocess.run([lldb, '-b', '-o', 'target create "%s/game.exe" -c "%s/crash.dmp"' % (folder, folder), '-o', 'bt 24'], capture_output=True, text=True, errors='replace').stdout
    return '\n'.join(re.sub(r'^.*?`', '   ', l)[:200] for l in r.split('\n') if 'frame #' in l)

class Ended(Exception): pass

class Game:
    def __init__(self, folder): self.folder = folder.replace('\\', '/').rstrip('/'); self.results = []
    def log(self): return read(self.folder + '/log.txt')
    def wait_ready(self):
        sent = read(self.folder + '/live.txt').count('\n')
        while True:
            log = self.log()
            if '[pilot] LIVE %d lines done' % sent in log: return log
            if os.path.exists(self.folder + '/ended'): raise Ended(log[-1500:])
            time.sleep(0.05)
    def do(self, *steps):
        """Sends the steps and returns what the log says meanwhile. A step that fails drops the ones after it."""
        before = len(self.wait_ready())
        lines = [l for s in steps for l in s.split('\n') if l.strip()]
        lines = [x for l in lines for x in (['where ' + l] + ['wait 9'] * l.startswith(('set ', 'keep ')) if l.split()[0] in OWN else [l])]  # the keys' options are read every 8 frames
        with open(self.folder + '/live.txt', 'a', encoding='utf8', newline='\n') as f: f.write('\n'.join(lines) + '\n')
        return self.wait_ready()[before:]
    def stats(self):
        out = {'units': []}
        for kind, l in re.findall(r'^\[check\] (stats|mario|camera|battle|unit) (.*)$', self.do('stats'), re.M):
            d = {k: num(v) for k, v in re.findall(r'(\w+)=(\S*)', l)}
            if kind == 'unit': out['units'].append(d)
            else: out.update(d)
        return out
    def until(self, holds, step='wait 20', limit=200, each=None):
        """Sends `step` again and again until holds(stats)."""
        for _ in range(limit):
            s = self.stats()
            if holds(s): return s
            if each: each(s)
            self.do(step)
        raise AssertionError('not reached: %s' % {k: v for k, v in s.items() if k in ('state', 'map', 'mode', 'page', 'hp')})
    def free(self, limit=300):
        """Until Mario can walk; what stands in between is answered with A."""
        if self.stats().get('state') == 'battle': self.do('player 2 1 60'); self.until(lambda s: s.get('state') != 'battle', 'wait 60', limit)
        for i in range(limit):
            s = self.stats()
            if s.get('state') == 'free' and not s['page']: return s
            self.do('press a' if i < 60 or i % 4 else 'press b', 'wait 20')  # B closes a menu that is up
        raise AssertionError('Mario is not free: %s' % {k: v for k, v in s.items() if k in ('state', 'map', 'mode', 'page', 'hp')})
    def page(self):
        """The open message and list: (text, [rows])."""
        log = self.do('page')
        return ' / '.join(re.findall(r'^\[seen\] text: (.*)$', log, re.M)), [r for r in re.findall(r'^\[seen\] row \d+: (.*)$', log, re.M)]
    def wait_page(self, limit=60):
        still = 0
        for _ in range(limit):
            log = self.do('page'); text = ' / '.join(re.findall(r'^\[seen\] text: (.*)$', log, re.M)); rows = re.findall(r'^\[seen\] row \d+: (.*)$', log, re.M)
            if rows: return text, rows
            still = still + 1 if re.search(r'^\[check\] message \S+ waits', log, re.M) else 0  # a list comes a little after its text
            self.do('press a' if still > 4 else 'wait 8')
            if still > 4: still = 0
        raise AssertionError('no list came; the message: ' + text)
    def pick(self, *names):
        """Chooses the row with this text, turning the pages of a long list; one after another for several names."""
        for name in names:
            seen = []
            for _ in range(40):
                text, rows = self.wait_page()
                found = next((i for i, r in enumerate(rows) if (name.search(r) if hasattr(name, 'search') else name.lower() in r.lower())), None)
                if found is not None: break
                more = next((i for i, r in enumerate(rows) if r.strip().startswith('More')), None)
                if more is None or seen.count(rows) > 2: raise AssertionError('no row %s in %s' % (name, seen + [rows]))
                seen.append(rows); self.take(more, (text, rows)); self.do('wait 30')
            else: raise AssertionError('no row %s' % name)
            self.take(found, (text, rows))
    def take(self, row, before=None):
        """Chooses a row by its place. A press just after a list came up is lost: then once more."""
        before = before or self.wait_page()
        for _ in range(4):
            self.do('row %d' % row, 'wait 4', 'press a', 'wait 30')
            if self.page() != before: return
    def option(self, **kw):
        for k, v in kw.items(): assert ' done' in self.do('set %s %s' % (k.replace('__', '.'), v)), k
    def set(self, key, value): log = self.do('set %s %s' % (key, value)); assert ' done' in log, log
    def fight(self, name, auto=2, god=0, power=4, limit=400, turns=3):
        """A battle played by itself; returns its log. After so many turns it is ended by strong hits."""
        self.free(); self.do('player %d %d %d' % (auto, god, power)); before = len(self.log())
        log = self.do('battle ' + name); assert 'begins' in log, log
        self.until(lambda s: s.get('state') == 'battle', 'wait 10', 100)
        self.until(lambda s: s.get('state') != 'battle' or s.get('turn', 0) <= 1, 'wait 10', limit)  # the number of the last battle stays until this one begins
        self.until(lambda s: s.get('state') != 'battle' or s.get('turn', 0) > turns, 'wait 60', limit); self.do('player %d %d %d' % (auto, god, max(power, 60)))
        self.until(lambda s: s.get('state') != 'battle', 'wait 60', limit); self.free()
        return self.log()[before:]
    def expect(self, ids, holds, what):
        for i in ids.split(): self.results.append((i, 'PASS' if holds else 'FAIL', what))
        print('%s %s: %s' % ('PASS' if holds else 'FAIL', ids, what), flush=True)

def num(v):
    try: return int(v)
    except ValueError:
        try: return float(v)
        except ValueError: return v

def run(folder, files):
    g = Game(folder); g.wait_ready()
    for f in files:
        path, _, only = f.partition('::')
        space = {'__file__': path}; exec(compile(open(path, encoding='utf8').read(), path, 'exec'), space)
        for name, check in list(space.items()):
            if not name.startswith('check_') or only and name not in only.split(','): continue
            print('-- ' + name, flush=True); began = time.time()
            try: check(g)
            except Ended as e: print('ENDED in %s: %s' % (name, str(e)[-600:]), flush=True); return
            except Exception: print('BROKEN %s: %s' % (name, traceback.format_exc()[-900:]), flush=True); recover(g)
            print('   %d s' % (time.time() - began), flush=True)
    with open(g.folder + '/results.tsv', 'a', encoding='utf8') as f: f.write(''.join('\t'.join(r) + '\n' for r in g.results))

def recover(g):
    """Back to the field after a check that broke off."""
    try:
        g.do('set all off', 'messages 1', 'player 2 0 9'); g.until(lambda s: s.get('state') == 'free' and not s['page'] and not s['mode'], 'press b\nwait 20\nhold l+r 90', 60)
    except Ended: raise
    except Exception as e: print('   not back on the field: %s' % e, flush=True)

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('what'); ap.add_argument('folder'); ap.add_argument('rest', nargs='*')
    ap.add_argument('--start', default=START); ap.add_argument('--headless', action='store_true'); ap.add_argument('--save'); ap.add_argument('--raw'); ap.add_argument('--keys', help="Paper Cut's settings: 'key=value;key=value'")
    ap.add_argument('--settings'); ap.add_argument('--all', action='store_true', help='with the features that are not ready too'); ap.add_argument('--env', nargs='*', default=[]); ap.add_argument('--exe', default=R + '/build-quick/paper-cut-encore.exe'); o = ap.parse_args()
    if o.what == 'start': start(o)
    elif o.what == 'send': print('\n'.join(l for l in Game(o.folder).do(*o.rest).split('\n') if l.strip() and not re.search(r'\[(watch|gfx|wait)\]|LIVE \d', l))[-7000:])
    else: run(o.folder, o.rest)
