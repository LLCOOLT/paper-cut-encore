"""Each mode: started, a step into it, ended; the player's file is the same afterwards. Battles are played by themselves."""
import json, re, time
CLOCK = {'nextFadeInfo', 'playTime', 'time', 'year', 'month', 'day', 'hour', 'minute', 'second'}

def differences(a, b, path=''):
    if isinstance(a, dict) and isinstance(b, dict):
        return [d for k in sorted(set(a) | set(b)) if path or k not in CLOCK for d in differences(a.get(k), b.get(k), path + '/' + k)]
    if isinstance(a, list) and isinstance(b, list) and len(a) == len(b): return [d for i, (x, y) in enumerate(zip(a, b)) for d in differences(x, y, path + '/%d' % i)]
    return [] if a == b else ['%s: %s, was %s' % (path, str(b)[:50], str(a)[:50])]

def file(g, name):
    g.do('file ' + name); return json.JSONDecoder().raw_decode(open(g.folder + '/save/' + name, encoding='utf8', errors='replace').read())[0]

class Mode:
    """with Mode(g, 'dojo') as m: the mode is on and its first list is open; at the end it has been left and the file is compared."""
    def __init__(self, g, name, allowed='', power=9, god=1): self.g, self.name, self.allowed, self.power, self.god = g, name, allowed, power, god
    def __enter__(self):
        g = self.g; g.free(); self.before = file(g, 'before'); self.start = len(g.log()); g.do('player 2 %d %d' % (self.god, self.power), 'messages 0', 'mode ' + self.name)
        g.until(lambda s: s['mode'], 'wait 20', 60); g.do('wait 60'); return self
    def read(self, limit=80):
        """The texts up to the next list; None when the mode is over."""
        texts = []
        for _ in range(limit):
            text, rows = self.g.page()
            if text and (not texts or texts[-1] != text): texts.append(text)
            if rows: return texts, rows
            s = self.g.stats()
            if not s['mode'] and s.get('state') == 'free': return texts, None
            self.g.do('press a' if s.get('state') != 'battle' else 'wait 40', 'wait 20')
        raise AssertionError('neither a list nor the end; last texts %s, %s' % (texts[-2:], s))
    def choose(self, *names):
        for n in names: self.read(); self.g.pick(n)
    def close(self, limit=60):
        """Back out of every list with B."""
        for _ in range(limit):
            s = self.g.stats()
            if not s['mode'] and s.get('state') == 'free': return
            if s.get('state') == 'battle': self.g.do('wait 60'); continue
            text, rows = self.g.page(); yes = next((r for r in rows if re.match(r'(Yes|Stop|Leave|Retire)$', r.strip())), None)
            if yes and len(rows) == 2: self.g.pick(yes)
            else: self.g.do('press b' if rows else 'press a', 'wait 30')
        raise AssertionError('the mode does not end: %s %s' % (self.g.page(), self.g.stats()))
    def __exit__(self, kind, error, trace):
        if kind: print('   last page: %s; %s' % (self.g.page(), [l for l in self.g.log()[self.start:].split('\n') if l.startswith(('[mode]', '[kit]', '[script]'))][-6:]))
        g = self.g; self.close(); g.do('messages 1'); g.free(); self.log = g.log()[self.start:]
        self.changes = [d for d in differences(self.before, file(g, 'after')) if not (self.allowed and re.search(self.allowed, d))]
        self.faults = re.findall(r'^\[(?:script|feature)\] .*(?:not compile|No matching|xception|no text|no option|waits).*$', self.log, re.M)
        self.clean = not self.changes and not self.faults; self.end = 'file changes: %s; faults: %s' % (self.changes[:4], self.faults[:3])

def battles(log): return re.findall(r'\[mode\] battle (\S+), HP (-?\d+)', log), re.findall(r'\[mode\] (won|lost), HP (-?\d+)', log)

def check_boss_rush(g):
    g.do('story 405')
    with Mode(g, 'boss_rush') as m:
        t, rows = m.read(); print('  ', t, rows); m.choose('Start at'); print('  ', m.read()); m.choose('Bowser'); 
        t, rows = m.read(400); print('  ', t, rows); m.g.pick('Next' if any('Next' in r for r in rows) else rows[0]); t2, rows2 = m.read(400); print('  ', t2, rows2)
    b, e = battles(m.log); g.expect('S687', len(e) >= 2 and e[0][0] == 'won' and m.clean, 'battles %s, ends %s; %s' % (b, e, m.end))

def check_boss_remix(g):
    with Mode(g, 'boss_rush', power=1) as m:
        m.choose('Bosses:', 'Remixed'); t, rows = m.read(); strength = [r for r in rows if 'Strength' in r]; m.choose('Start')
        t, rows = m.read(400); print('  ', t, rows)
    seen = re.findall(r'\[(?:seen|kit|remix)\][^\n]*', m.log); g.expect('K008', bool(strength) and m.clean, 'the row: %s; %s; said: %s' % (strength, m.end, [s for s in seen if 'charg' in s.lower() or 'strong' in s.lower()][:4]))

def check_refights(g):
    with Mode(g, 'boss_refights') as m: t, late = m.read(); print('  ', t, late); m.choose('Lord Crump', 'Fight!'); r = m.read(400); print('  ', r)
    g.do('story 60')
    with Mode(g, 'boss_refights') as m2: t, early = m2.read(); print('  ', t, early)
    g.do('story 405'); g.expect('S688', 'You beat' in str(r) and early != late and m.clean and m2.clean, 'after the story %s..., in chapter 1 %s; the result %s; %s' % (t, early, r[0][-2:], m.end))

def check_endless(g):
    with Mode(g, 'endless_pit', 'coin') as m: m.choose('Start', 'Fight!'); r = m.read(400); print('  ', r); m.choose('Retire', 'Yes'); 
    b, e = battles(m.log); g.expect('S689', len(e) == 1 and e[0][0] == 'won' and not m.faults, 'one round: %s %s; then %s; %s; coins %s' % (b, e, r, m.end, differences(m.before.get('coin'), file(g, 'after').get('coin'))))

def check_exhibition(g):
    with Mode(g, 'exhibition') as m: t, rows = m.read(); print('  ', t, rows); m.choose('Goomba Bros'); r = m.read(400); print('  ', r)
    with Mode(g, 'exhibition') as m2: m2.choose('Golden Talon'); r2 = m2.read(600); print('  ', r2)
    g.expect('S695', 'You beat' in str(r) and 'You beat' in str(r2) and m.clean and m2.clean, '%s; %s; %s' % (r[0], r2[0], m.end + m2.end))

def check_medals(g):
    with Mode(g, 'champions_medals') as m: t, rows = m.read(); print('  ', t, rows); m.choose('Goomba Bros', 'Just win'); r = m.read(400); print('  ', r); print('  ', m.read())
    g.expect('S696', 'medal is yours' in str(r) and m.clean, '%s; %s' % (r, m.end))

def check_dojo(g):
    with Mode(g, 'dojo', power=1) as m:
        t, rows = m.read(); print('  ', t, rows); m.choose('Start'); g.until(lambda s: s.get('state') == 'battle', 'press a\nwait 20', 60); foes = []
        for _ in range(12): g.do('wait 120'); foes += [u['hp'] for u in g.stats()['units'] if u['side'] == 1][:1]
        g.do('player 0 1 1', 'wait 300', 'picture dojo'); units = g.stats()['units']
        for _ in range(30):  # nobody to run away by itself: the enemy falls when the check says so
            if g.stats().get('state') != 'battle': break
            g.do('player 2 1 1', 'wait 60')
    print('   foe HP', foes, [l for l in m.log.split('\n') if '[seen]' in l][-10:]); g.expect('S694', m.clean and len(set(foes)) >= 1, 'the enemy\'s HP while it was hit: %s; %s' % (foes, m.end))
