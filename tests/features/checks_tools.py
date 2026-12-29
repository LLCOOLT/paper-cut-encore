"""The tools: save states, rewind, warps, the file's editor, the makers, LiveSplit and the overlay (with stand-ins on this computer)."""
import glob, json, os, re, socket, threading, time, urllib.request
F = {'F%d' % i: 0x6f + i for i in range(1, 13)}
def key(n, frames=4): return ['hands off', 'key %d 1' % n, 'nap 40', 'wait %d' % frames, 'key %d 0' % n, 'nap 40', 'wait 4', 'hands on']
def goto(g, place, limit=300):
    name = place.split()[0]; g.free(); log = g.do('warp ' + place, 'wait 30'); assert 'begins' in log, log
    g.until(lambda s: s.get('state') == 'free' and s['map'] == name, 'press a\nwait 20', limit); g.do('wait 60')
def closed(g):
    g.do('messages 0')
    for _ in range(20):
        if g.stats().get('state') == 'free' and not g.stats()['page']: break
        g.do('press b', 'wait 25')
    g.do('messages 1'); g.free()
def place(g): s = g.stats(); return s['map'], round(s['x'], 1), round(s['z'], 1), s['coin']
def near(a, b, d=0.6): return a[0] == b[0] and abs(a[1] - b[1]) < d and abs(a[2] - b[2]) < d
def said(log, what=''): return [l for l in re.findall(r'^\[seen\] (.*)$', log, re.M) if what in l]

def check_states(g):
    goto(g, 'gor_01'); g.do('pouch coin 77', 'wait 5'); a = place(g); g.do('messages 0', 'set save_states.open on'); t, rows = g.wait_page(); print('  ', t, rows); g.take(0); t, rows = g.wait_page(); g.pick('Save here'); g.do('wait 60'); closed(g)
    goto(g, 'gor_02'); g.do('pouch coin 5'); g.do('messages 0', 'set save_states.open on'); t, rows = g.wait_page(); g.take(0); g.pick('Load'); 
    if any('Yes' in r for r in g.page()[1]): g.pick('Yes')
    g.do('messages 1', 'wait 100'); g.free(); b = place(g); g.expect('S345', near(a, b) and a[3] == b[3], 'saved at %s, loaded from gor_02 with 5 coins: %s; the slot: %s' % (a, b, rows[:1]))
    g.do('set save_states.quick on'); a = place(g); g.do(*key(F['F6'])); g.do('wait 90', 'stick 100 0 60', 'pouch coin 5'); away = place(g); g.do(*key(F['F7'])); g.do('wait 60'); g.free(); b = place(g)
    g.do('set save_states.quick off', 'set save_states.keys on'); g.do(*key(F['F5'])); g.do('wait 90', 'stick 100 0 60'); away2 = place(g); g.do(*key(F['F8'])); g.do('wait 60'); g.free(); c = place(g); g.do('set save_states.keys off')
    g.expect('S346', near(a, b) and a[3] == b[3] and not near(a, away, 1) and near(a, c), 'F6 at %s, away at %s, F7: %s; F5, away at %s, F8: %s' % (a, away, b, away2, c))

def check_rewind(g):
    goto(g, 'nok_00'); r = {}
    def walk(n): 
        path = []
        for i in range(n): g.do('stick %d 0 15' % (100 if i % 8 < 4 else -100)); path.append(place(g))
        return path
    g.do('set rewind.on on', 'set rewind.key r', 'set rewind.length 10', 'wait 5'); a = place(g); path = walk(4); z = place(g); g.do('hands off', 'key 82 1', 'nap 40'); back = []
    for _ in range(8): g.do('wait 8'); back.append(place(g)[1])
    g.do('key 82 0', 'nap 40', 'hands on', 'wait 20'); end = place(g); g.free(); print('  ', a, path, back, end); g.expect('S151', abs(end[1] - a[1]) < abs(z[1] - a[1]) / 2 and len(set(back)) > 3, 'from %s to %s; R held, x: %s; let go at %s' % (a, z, back, end))
    for length in (5, 60):
        g.set('rewind.length', length); g.do('set rewind.on off', 'set rewind.on on', 'wait 5'); path = walk(40); log = g.do('hands off', 'key 82 1', 'nap 100', 'wait 300', 'key 82 0', 'nap 40', 'hands on', 'wait 20'); r[length] = said(log, 'ewind'); g.free()
    g.expect('S152', bool(r[5]) and bool(r[60]) and r[5] != r[60], 'with 5 and 60 seconds: %s ... %s; %s ... %s' % (r[5][:1], r[5][-1:], r[60][:1], r[60][-1:])); k = {}
    for name, code in (('f3', F['F3']), ('f4', F['F4']), ('home', 0x24)):
        g.set('rewind.key', name); walk(3); o = said(g.do(*key(82, 30)), 'ewind'); n = said(g.do(*key(code, 30)), 'ewind'); k[name] = not o and bool(n)
    g.set('rewind.button', 'right_stick'); walk(3); k['right stick'] = bool(said(g.do('hands off', 'pad 0 0 0 0 0', 'nap 200', 'wait 2', 'pad 32 0 0 0 0', 'nap 200', 'wait 30', 'pad 0 0 0 0 0', 'nap 200', 'hands on'), 'ewind')); g.do('set all off'); g.free(); g.expect('S153', all(k.values()), 'the new key rewinds and R does not: %s' % k)

def check_warps(g):
    g.free(); g.do('messages 0', 'button warps.room'); t, rows = g.wait_page(); print('  ', t, rows); g.pick('Petalburg'); t, r2 = g.wait_page(); print('  ', t, r2); g.take(0); t, r3 = g.wait_page(); print('  ', t, r3); g.take(0); g.do('messages 1', 'wait 100'); g.free(); a = place(g)
    g.expect('S348', a[0].startswith('nok'), 'Petalburg, %s, %s: Mario is in %s' % (r2[0], r3[0], a)); g.do('messages 0', 'button warps.saves'); print('  ', g.wait_page()); g.pick('Keep this moment'); g.do('type spot', 'wait 60'); print('  ', g.page()); closed(g); goto(g, 'gor_01'); g.do('pouch coin 3'); g.do('messages 0', 'button warps.saves'); t, rows = g.wait_page(); g.pick('spot')
    if any(x in ' '.join(g.page()[1]) for x in ('Yes', 'Jump')): g.pick(re.compile('Yes|Jump'))
    g.do('messages 1', 'wait 100'); g.free(); b = place(g); g.expect('S347', near(a, b) and a[3] == b[3], 'kept at %s, back from gor_01 with 3 coins: %s; the list: %s' % (a, b, rows))

def check_editor(g):
    g.free(); g.do('messages 0', 'button file_editor.stats'); r = {}
    for row, value, field in (('Coins', 123, 'coin'), ('Level', 33, 'level'), ('Star Pieces', 7, 'pieces')):
        try: g.pick(re.compile('^' + row + ':')); g.do('type %d' % value, 'wait 60'); r[row] = g.stats().get(field), value
        except AssertionError as e: r[row] = str(e)[:150], value
    closed(g); print('  ', r); g.expect('S364', all(a == b for a, b in r.values()), 'typed in the editor, then in the file: %s' % r)
    before = g.do('file ed1') and open(g.folder + '/save/ed1', encoding='utf8', errors='replace').read(); g.do('messages 0', 'button file_editor.items'); print('  ', g.wait_page()); g.pick('Give'); t, rows = g.wait_page(); print('  ', t, rows); g.take(0); print('  ', g.page()); closed(g)
    g.do('messages 0', 'button file_editor.badges'); print('  ', g.wait_page()); closed(g); g.do('messages 0', 'button file_editor.party'); print('  ', g.wait_page()); closed(g); g.do('messages 0', 'button file_editor.story'); print('  ', g.wait_page()); closed(g)

def check_lag(g):
    g.free(); r = {}
    for v in ('off', '300'):
        g.set('simulated_lag.delay', v); n = len(g.log()); g.do('player 0 0 0', 'battle hei_13_02_off_1'); g.until(lambda s: s.get('state') == 'battle', 'wait 10', 100); g.do('wait 700', 'hands off', 'pad 0 0 0 0 0', 'nap 200', 'wait 2')
        seen = re.findall(r'game=(\w+)', g.do('pad 8192 0 0 0 0', 'nap 100', *['wait 1', 'read'] * 30)); r[v] = next((i for i, x in enumerate(seen) if int(x, 16)), -1)
        g.do('pad 0 0 0 0 0', 'hands on', 'player 2 1 9'); g.until(lambda s: s.get('state') != 'battle', 'wait 60', 200); g.free(); said_ = said(g.log()[n:], '300')
    g.set('simulated_lag.delay', 'off'); g.expect('S363', 7 <= r['300'] - r['off'] <= 11 and bool(said_), 'frames until the game sees a press: %s; said %s' % (r, said_[:2]))

def check_random(g):
    r = {}
    for v in ('on', 'off'):
        g.set('fixed_random.on', v); r[v] = []
        for _ in range(2): n = len(g.log()); goto(g, 'hei_01'); g.do('wait 60'); r[v].append(re.findall(r'\[random\].*', g.log()[n:]))
    g.do('messages 0'); n = []
    for _ in range(2): g.do('button fixed_random.numbers'); g.pick('Set now'); g.do('wait 10'); g.do('button fixed_random.numbers') if not g.page()[1] else 0; n.append(re.findall(r'next random number: (\S+)', g.wait_page()[0])); closed(g); g.do('messages 0')
    g.do('messages 1', 'set all off'); g.expect('S358', bool(n[0]) and n[0] == n[1], 'the next number after Set now, twice: %s' % n); print('   random', r)

def check_frames(g):
    """F9 holds the main loop and with it the player of the steps, so the keys come by the clock."""
    goto(g, 'gor_01'); g.do('set frame_advance.keys on', 'wait 9', 'hands off'); r = {}
    for name, keys in (('without', ()), ('held', ((F['F9'], 1, 50), (F['F9'], 0, 250), (F['F9'], 1, 3000), (F['F9'], 0, 3200))), ('with F10', ((F['F9'], 1, 50), (F['F9'], 0, 250), (F['F10'], 1, 1000), (F['F10'], 0, 1100), (F['F9'], 1, 3000), (F['F9'], 0, 3200)))):
        t = time.time(); log = g.do(*['key %d %d %d' % k for k in keys], 'nap 100' if keys else 'nap 1', 'wait 60'); r[name] = round(time.time() - t, 1), re.findall(r'\[frame\] (.*)', log); g.do('nap 200', 'wait 5')
    g.do('hands on', 'set frame_advance.keys off')
    g.expect('S355', r['held'][0] - r['without'][0] > 2 and r['held'][1] == ['the game is held', 'the game goes on'], '60 frames take (seconds, log) %s' % r)

class Server:
    """A stand-in for LiveSplit's server on this computer: it writes down what comes."""
    def __init__(self, port): self.lines = []; self.s = socket.socket(); self.s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); self.s.bind(('127.0.0.1', port)); self.s.listen(); threading.Thread(target=self.run, daemon=True).start()
    def run(self):
        while True:
            try: c, _ = self.s.accept()
            except OSError: return
            threading.Thread(target=self.read, args=(c,), daemon=True).start()
    def read(self, c):
        while True:
            try: d = c.recv(4096)
            except OSError: return
            if not d: return
            self.lines += d.decode('utf8', 'replace').split()

def check_livesplit(g):
    g.free(); g.do('messages 0', 'set livesplit.on on', 'nap 3000', 'wait 60', 'button livesplit.connection'); t, rows = g.wait_page(); closed(g); port = int(re.search(r'(\d{4,5})', t + ' '.join(rows))[1]); server = Server(port); g.do('messages 0', 'button livesplit.connection'); g.pick('Try again'); g.do('nap 1500', 'wait 30'); closed(g); g.do('messages 0', 'button livesplit.connection'); t2, rows2 = g.wait_page(); closed(g)
    g.do('messages 0', 'button speedrun_timer.run'); print('  ', g.wait_page()); g.pick('Start'); closed(g); g.do('nap 500', 'wait 60'); goto(g, 'gor_02'); g.do('messages 0', 'button speedrun_timer.run'); g.pick('Split'); closed(g); g.do('nap 500', 'wait 30'); lines = server.lines; server.s.close(); g.do('set livesplit.on off', 'messages 0', 'button speedrun_timer.run'); g.pick('Reset'); closed(g)
    from collections import Counter
    g.expect('S344', 'not found' in t and 'Connected' in t2, 'without a server: %s; with one: %s' % (t, t2)); g.expect('S343', any('start' in l for l in lines) and any('split' in l for l in lines), 'the stand-in for LiveSplit got: %s' % dict(Counter(lines).most_common(12)))

def check_timer(g):
    g.free(); g.do('set speedrun_timer.corner top_left', 'messages 0', 'button speedrun_timer.run'); g.pick('Start'); closed(g); n = len(g.log()); g.do('wait 600'); a = said(g.log()[n:], ':'); g.do('messages 0', 'button speedrun_timer.run'); g.pick('Split'); t, rows = g.page(); closed(g); g.do('messages 0', 'button speedrun_timer.run'); t, rows = g.wait_page(); g.pick('Reset'); closed(g); g.do('set speedrun_timer.corner off'); print('  ', t, rows)
    g.expect('S338', len(a) > 3, 'shown over 20 seconds: %s ... %s' % (a[:2], a[-2:])); g.expect('S342', 'Running' in t, 'after Start and Split: %s' % t)

def check_overlay(g):
    g.free(); r = {}
    for port in (18934, 18936):
        g.do('set obs_overlay.port %d' % port, 'set obs_overlay.on on', 'nap 800', 'wait 30'); r[port] = []
        for p in (18934, 18936):
            try: r[port].append(urllib.request.urlopen('http://127.0.0.1:%d/' % p, timeout=3).read(300).decode('utf8', 'replace'))
            except Exception as e: r[port].append(type(e).__name__)
    g.do('set obs_overlay.on off', 'nap 500', 'wait 20'); r = {k: [('page' if '<' in x else x) for x in v] for k, v in r.items()}; g.expect('S380', r[18934][0] == 'page', 'the page on port 18934: %s' % r); g.expect('S381', r[18936] [1] == 'page' and r[18936][0] != 'page', 'asked on 18934 and 18936 with each port chosen: %s' % r)

def check_photo(g):
    goto(g, 'gor_01'); a = g.stats(); g.do('set photo_mode.on on', 'messages 0', 'hands off', 'pad 48 0 0 0 0', 'nap 60', 'wait 4', 'pad 0 0 0 0 0', 'nap 60', 'wait 20', 'pad 0 20000 0 0 0', 'nap 60', 'wait 40', 'pad 0 0 0 0 0', 'nap 60', 'wait 4', 'pad 1 0 0 0 0', 'nap 60', 'wait 4', 'pad 0 0 0 0 0', 'nap 60', 'wait 20'); b = g.stats(); f = glob.glob(g.folder + '/**/photos/*.png', recursive=True)
    g.do('pad 2 0 0 0 0', 'nap 60', 'wait 4', 'pad 0 0 0 0 0', 'nap 60', 'wait 20', 'hands on', 'messages 1'); c = g.stats(); g.do('stick 100 0 20'); d = g.stats(); g.do('set photo_mode.on off'); g.free(); g.expect('S377', len(f) == 1 and a['x'] == b['x'] == c['x'] and d['x'] != c['x'], 'pictures %s; Mario at %s, %s, %s, and walking again %s' % ([os.path.basename(x) for x in f], a['x'], b['x'], c['x'], d['x']))

def check_screenshot(g):
    before = set(glob.glob(g.folder + '/**/photos/*.png', recursive=True)); g.free(); g.do('button screenshot.take', 'wait 40', 'nap 1500'); one = set(glob.glob(g.folder + '/**/photos/*.png', recursive=True)) - before; g.do('set screenshot.key on'); g.do(*key(F['F12'])); g.do('wait 40', 'nap 1500', 'set screenshot.key off'); two = set(glob.glob(g.folder + '/**/photos/*.png', recursive=True)) - before
    g.expect('S378', len(one) == 1 and len(two) == 2, 'pictures after the button %d, after F12 %d' % (len(one), len(two)))

def check_clip(g):
    g.free(); g.do('set clip_that.on on', 'wait 600', 'hands off', 'pad %d 0 0 0 0' % (64 | 128 | 16), 'nap 60', 'wait 6', 'pad 0 0 0 0 0', 'nap 60', 'hands on'); log = g.do('wait 200', 'nap 4000', 'wait 60'); f = glob.glob(g.folder + '/**/clips/*.mp4', recursive=True); g.do('set clip_that.on off', 'press b'); g.free(); g.expect('S379', len(f) == 1 and os.path.getsize(f[0]) > 20000, 'said %s; the clip: %s' % (said(log, 'lip')[:3], [(os.path.basename(x), os.path.getsize(x)) for x in f]))

def check_enemy_maker(g):
    g.free(); g.do('messages 0', 'set enemy_maker.open on'); print('  ', g.wait_page()); g.pick('New enemy'); g.do('type goomba', 'wait 60'); t, rows = g.wait_page(); print('  ', t, rows); g.take(0); t, rows = g.wait_page(); print('  ', t, rows)
    for row, value in (('HP in percent', 200), ('Size in percent', 200)): g.pick(row); g.do('type %d' % value, 'wait 40'); print('  ', g.page())
    t, rows = g.wait_page(); g.pick('Copy the code'); code = re.findall(r'\[check\] clip (.*)', g.do('clip')); closed(g); g.set('enemy_maker.use', 'on'); hp = {}
    for v in ('on', 'off'): g.set('enemy_maker.use', v); g.do('player 0 0 0', 'battle hei_13_02_off_1'); g.until(lambda s: s.get('state') == 'battle', 'wait 10', 100); g.do('wait 200'); hp[v] = [u['hp'] for u in g.stats()['units'] if u['side'] == 1]; g.do('picture enemy_' + v, 'player 2 1 9'); g.until(lambda s: s.get('state') != 'battle', 'wait 60', 200); g.free()
    g.expect('S375', max(hp['on']) == 2 * max(hp['off']) and hp['on'] != hp['off'], 'the enemies\' HP with the made Goomba %s, without %s' % (hp['on'], hp['off'])); print('  ', rows, code)

def check_developer(g):
    goto(g, 'gor_01'); g.do('messages 0', 'set developer_tools.open on'); t, rows = g.wait_page(); print('  ', t, rows); g.pick('Triggers'); t2, r2 = g.wait_page(); g.do('press b', 'wait 30'); closed(g); g.do('messages 0', 'set developer_tools.open on'); g.pick('Exits'); t3, r3 = g.wait_page(); print('  ', r2, r3); g.take(0); g.do('messages 1', 'wait 100'); g.free(); a = g.stats()['map']; goto(g, 'gor_01'); g.do('messages 0', 'set developer_tools.open on'); g.pick('Noclip'); closed(g); y = g.stats()['y']
    g.do('hands off', 'pad 0 0 0 0 30000', 'nap 60', 'wait 30', 'pad 0 0 0 0 0', 'nap 60', 'wait 4', 'hands on'); up = g.stats()['y']; g.do('wait 30'); still = g.stats()['y']; g.do('set all off'); goto(g, 'gor_02'); g.expect('S362', up > y + 1 and abs(still - up) < 0.5 and a != 'gor_01' and bool(r2), 'height %.1f, lifted %.1f, left alone %.1f; the exit %s led to %s; triggers %s' % (y, up, still, r3[0], a, r2[:3]))
