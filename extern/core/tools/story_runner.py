"""Plays a game's story from the scripts in story/, one after another, each from the save that the one before it wrote.
An engine runs it through a small script of its own: run(ENGINE), see run() for what ENGINE holds.
usage: story.py [--from NAME] [--to NAME] [--only NAME] [--start] [--exe EXE] [--rom FOLDER] [--out FOLDER] [--shots]
  NAME     the beginning of a script's name (05, 38b)
  --script FILE  that script alone, for trying something out; it starts at its '#start' line
  --headless  no window, no drawing, as fast as it goes; --fast: the same with the drawing
  --live   after the script (or its first --lines N lines) the game waits for steps: send them with story_live.py
  --start  begin at the first script's '#start' line (map, story, partners, items) in place of a save
A script's first lines: '#start map=.. story=.. party=..', '#end story=.. map=..' (checked), '#env NAME=VALUE ...'.
An engine whose way through a segment differs has a script of the same name in its own folder, used in place of ours."""
import argparse, glob, os, re, shutil, subprocess, sys, tempfile, time
CORE = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
BOOT = 'press_until_seq a 1 40000\npress_until_seq a 6 20000\nwait 200\npress_until_seq a 2 30000\n'
FIRST = 'press_until_seq a 1 40000\npress_until_seq a 6 20000\nwait 200\n'


def shrink(folder):
    """The game's pictures are large PNG files: each becomes a JPG, where Pillow is there to do it."""
    try: from PIL import Image
    except ImportError: return
    for name in sorted(os.listdir(folder)):
        if name.endswith('.png'):
            path = os.path.join(folder, name)
            try: Image.open(path).convert('RGB').save(path[:-4] + '.jpg', quality=90)
            except OSError: continue  # (cut off as the game ended)
            os.remove(path)


def wait_for_slot():
    """Keeps the number of games running at once, over all runners of this computer, at the number in the file `limit`
    of the temporary folder's pcc-games; without that file there is no limit. The one that has waited longest is next;
    PCC_FIRST=1 goes ahead of the others. Keep what it returns while the game runs."""
    folder = os.path.join(tempfile.gettempdir(), 'pcc-games')
    ticket = '%d-%017.6f-%d.wait' % (0 if os.environ.get('PCC_FIRST') else 1, time.time(), os.getpid())
    try:
        while True:
            try: limit = int(open(os.path.join(folder, 'limit')).read())
            except (OSError, ValueError): return None
            open(os.path.join(folder, ticket), 'w').close()  # written again each time: an old one's runner is gone
            waiting = []
            for f in glob.glob(os.path.join(folder, '*.wait')):
                try: age = time.time() - os.path.getmtime(f)
                except OSError: continue
                if age < 15: waiting.append(os.path.basename(f))
                elif age > 600:
                    try: os.remove(f)
                    except OSError: pass
            if min(waiting, default=ticket) >= ticket:
                for k in range(limit):
                    slot = open(os.path.join(folder, 'slot%d' % k), 'a+')
                    try:  # (the system lets go of the lock when the runner ends, however it ends)
                        slot.seek(0)
                        if os.name == 'nt': import msvcrt; msvcrt.locking(slot.fileno(), msvcrt.LK_NBLCK, 1)
                        else: import fcntl; fcntl.flock(slot, fcntl.LOCK_EX | fcntl.LOCK_NB)
                        return slot
                    except OSError: slot.close()
            time.sleep(0.25)
    finally:
        try: os.remove(os.path.join(folder, ticket))
        except OSError: pass


def run(engine):
    """engine: root, exe, scripts (its own ones), out: paths; prefix: of its environment variables; env: more of them
    (a dict); lldb: the debugger that reads a crash dump (or None)."""
    ap = argparse.ArgumentParser()
    for a in ('script', 'from', 'to', 'only', 'exe', 'rom', 'out', 'save'): ap.add_argument('--' + a, dest=a + '_')
    ap.add_argument('--start', action='store_true'); ap.add_argument('--shots', action='store_true'); ap.add_argument('--keep-going', action='store_true')
    ap.add_argument('--fast', action='store_true', help='no window, faster than real time'); ap.add_argument('--headless', action='store_true', help='the same without drawing')
    ap.add_argument('--minutes', type=float, default=25)
    ap.add_argument('--live', action='store_true'); ap.add_argument('--lines', type=int)
    o = ap.parse_args()
    scripts = sorted(glob.glob(CORE + '/story/[0-9]*.txt'), key=os.path.basename)
    scripts = [own if os.path.exists(own := engine['scripts'] + '/' + os.path.basename(p)) else p for p in scripts]
    X = engine['prefix']
    if o.script_: scripts, o.only_ = [o.script_], ''
    names = [os.path.basename(p)[:-4] for p in scripts]
    def at(prefix): return next(i for i, n in enumerate(names) if n.startswith(prefix))
    o.start = o.start or bool(o.script_)
    first = at(o.only_ or o.from_) if o.only_ or o.from_ else 0
    last = first if o.only_ else at(o.to_) if o.to_ else len(names) - 1
    out = (o.out_ or engine['out']).replace('\\', '/')
    rom = o.rom_ or os.environ.get(X + 'ROM') or sys.exit('give the folder with your game files: --rom FOLDER')
    exe = o.exe_ or engine['exe']
    if not o.exe_:  # a copy, so that a new build can be linked while the runs go on
        for k in range(1, 40):
            copy = os.path.splitext(engine['exe'])[0] + '-story%d.exe' % k
            try: shutil.copyfile(exe, copy); exe = copy; break
            except PermissionError: pass
    def line(text, key): return ' '.join(re.findall(r'^#%s (.*)$' % key, text, re.M))
    save = o.save_
    if save is None and first > 0 and not o.start: save = out + '/' + names[first - 1] + '/save'
    bad = 0
    for i in range(first, last + 1):
        text, folder = open(scripts[i], encoding='utf8').read(), out + '/' + names[i]
        os.makedirs(folder, exist_ok=True)
        # (each run has its own numbered save folder: nothing is deleted)
        n = 1
        while os.path.exists(folder + '/save%d' % n): n += 1
        mine = folder + '/save%d' % n
        env = dict(os.environ, **engine['env'])
        def put(name, value): env[X + name] = value
        def get(name): return env[X + name]
        for name, value in (('ROM', rom), ('SAVE', mine), ('LOG', folder + '/log.txt'), ('DUMP', folder + '/crash%d.dmp' % n), ('SCRIPT', folder + '/script.txt'),
                            ('AUTO_BATTLE', '1'), ('GOD', '1'), ('GOD_POWER', '4'), ('WATCH', '1')): put(name, value)
        if o.start and i == first and line(text, 'start'):
            put('START', line(text, 'start')); os.makedirs(mine)
        elif save: shutil.copytree(save, mine)
        else: os.makedirs(mine)
        if o.lines is not None: text = '\n'.join(text.split('\n')[:o.lines]) + '\n'
        if o.live:
            text = re.sub(r'(?m)^(save|end)[ \t]*(#.*)?$', '', text)
            put('LIVE', folder + '/live.txt'); open(get('LIVE'), 'w').close(); open(folder + '/recorded.txt', 'w', encoding='utf8', newline='\n').write(text.rstrip('\n') + '\n')
            if os.path.exists(folder + '/live.ended'): os.remove(folder + '/live.ended')
        if o.headless: put('HEADLESS', '1')
        if o.fast: put('FAST', '1')
        for pair in line(text, 'env').split():
            k, v = pair.split('=', 1); env[k.replace('TTYD_', X).replace('AUTO_CHOICE', 'CHOICE')] = v
        if o.shots: put('SCREENSHOTS', folder + '/shots%d' % n); os.makedirs(get('SCREENSHOTS'), exist_ok=True)
        open(get('SCRIPT'), 'w', encoding='utf8', newline='\n').write((FIRST if i == 0 and not o.script_ else BOOT) + text)
        slot = wait_for_slot()
        began = time.time(); p = subprocess.Popen([exe], env=env, cwd=folder, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try: code = p.wait(o.minutes * 60)
        except subprocess.TimeoutExpired: p.kill(); p.wait(); code = 'time'
        if slot: slot.close()
        if o.live: open(folder + '/live.ended', 'w').close()
        if o.shots: shrink(get('SCREENSHOTS'))
        log = open(folder + '/log.txt', encoding='utf8', errors='replace').read() if os.path.exists(folder + '/log.txt') else ''
        end = re.search(r'\[pilot\] END map=(\S*) story=(\d+)', log); want = dict(x.split('=') for x in line(text, 'end').split())
        why = '' if code == 0 and end else 'crash' if os.path.exists(get('DUMP')) else 'code %s' % code
        if end and not why and (want.get('map', end[1]) != end[1] or want.get('story', end[2]) != end[2]): why = 'ended at %s, story %s' % (end[1], end[2])
        print('%s %-22s %4d s %s' % ('PASS' if not why else 'FAIL', names[i], time.time() - began, why), flush=True)
        if why:
            bad += 1
            if engine['lldb'] and os.path.exists(get('DUMP')):  # where it crashed
                r = subprocess.run([engine['lldb'], '-b', '-o', 'target create "%s" -c "%s"' % (exe, get('DUMP')), '-o', 'bt 24', '-o', 'disassemble -c 6', '-o', 'register read'], capture_output=True, text=True, errors='replace').stdout
                open(folder + '/crash.txt', 'w', encoding='utf8').write(r)
                print('\n'.join(re.sub(r'^.*?`', '   ', l)[:170] for l in r.split('\n') if 'frame #' in l or '->' in l), flush=True)
            print('\n'.join(l for l in log.split('\n') if '[pilot]' in l or '[battle]' in l)[-1800:], flush=True)
            if not o.keep_going: break
        save = folder + '/save'
        if not why:
            if os.path.exists(save): os.rename(save, folder + '/save_before%d' % n)
            shutil.copytree(mine, save)
    return bad
