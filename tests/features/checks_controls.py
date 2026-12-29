"""Keys, controller and mouse: what the game reads of them with each option."""
import re
BITS = dict(a=0, b=1, x=2, y=3, stick_press=4, right_stick_press=5, minus=6, plus=7, zl=10, zr=11, l=12, r=13, dpad_up=15, dpad_down=16, dpad_left=17, dpad_right=18)
STICKS = dict(stick_up=('ly', 1), stick_down=('ly', -1), stick_left=('lx', -1), stick_right=('lx', 1), right_stick_up=('ry', 1), right_stick_down=('ry', -1), right_stick_left=('rx', -1), right_stick_right=('rx', 1))
PAD = {n: i for i, n in enumerate('a b x y ls rs lb rb lt rt start back left up right down'.split())}  # input::Button
VK = dict(insert=0x2d, delete=0x2e, end=0x23)
ROWS = dict(a='K088', b='K089', x='K105', y='K106', zr='K107', l='K098', r='K099', plus='K100', dpad_up='K097', dpad_down='K094', dpad_left='K095', dpad_right='K096', stick_up='K104',
            stick_down='K101', stick_left='K102', stick_right='K103', right_stick_up='K093', right_stick_down='K090', right_stick_left='K091', right_stick_right='K092')

def read(g, *steps):
    m = re.search(r'\[check\] read hold=(\w+) (?:game=\w+ )?lx=(\S+) ly=(\S+) rx=(\S+) ry=(\S+)', g.do('wait 2', 'nap 200', *steps, 'nap 200', 'wait 3', 'read'))
    return dict(hold=int(m[1], 16), lx=float(m[2]), ly=float(m[3]), rx=float(m[4]), ry=float(m[5]))
def has(state, control): return bool(state['hold'] >> BITS[control] & 1) if control in BITS else state[STICKS[control][0]] * STICKS[control][1] > 0.5

def check_keys(g):
    g.free(); g.do('hands off', 'messages 0', 'pad 0 0 0 0 0', 'nap 200'); bad, bad2 = [], []
    for c in list(BITS) + list(STICKS):
        g.set('bindings_second.' + c, 'delete'); g.do('wait 2')
        second = has(read(g, 'key %d 1' % VK['delete']), c); rest = read(g, 'key %d 0' % VK['delete']); g.do('set bindings_second.%s none' % c)
        if not second or has(rest, c): bad2.append(c)
        g.expect(ROWS.get(c, 'second_' + c), second and not has(rest, c), 'second key of %s: read while held %s, let go %s' % (c, second, has(rest, c)))
        g.set('bindings.' + c, 'insert'); g.do('wait 2'); first = has(read(g, 'key %d 1' % VK['insert']), c); g.do('key %d 0' % VK['insert'], 'set all off')
        if not first: bad.append(c)
    g.set('bindings.a', 'insert'); old = has(read(g, 'key 32 1'), 'a'); g.do('key 32 0', 'set all off'); back = has(read(g, 'key 32 1'), 'a'); g.do('key 32 0'); bad3 = []
    for c in BITS:
        g.set('bindings_pad.' + c, 'rs'); g.do('wait 9')
        if not has(read(g, 'pad %d 0 0 0 0' % (1 << PAD['rs'])), c): bad3.append(c)
        g.do('pad 0 0 0 0 0', 'set all off')
    g.do('hands on', 'messages 1'); g.expect('S515', not bad and not bad3 and not old and back, 'first keys that did nothing: %s; controller buttons: %s; the old key of A with another chosen: %s, back again: %s' % (bad, bad3, old, back))

def check_one_handed(g):
    g.free(); g.do('hands off', 'messages 0', 'set one_handed.hand left'); got = {}
    for name, control in dict(down='a', right='b', left='x', up='y', lb='l', lt='zr', ls='r', back='plus').items(): got['left ' + name] = has(read(g, 'pad %d 0 0 0 0' % (1 << PAD[name])), control)
    g.do('set one_handed.hand right')
    for name, control in dict(a='a', b='b', x='x', y='y', rb='l', rt='zr', rs='r', start='plus').items(): got['right ' + name] = has(read(g, 'pad %d 0 0 0 0' % (1 << PAD[name])), control)
    move = read(g, 'pad 0 0 0 30000 0'); g.do('pad 0 0 0 0 0', 'set one_handed.hand both', 'hands on', 'press b', 'wait 20', 'messages 1')
    g.expect('S521', all(got.values()) and move['lx'] > 0.5, '%s; the right stick moves: %s' % ({k: v for k, v in got.items() if not v} or 'all 16 buttons as said', move))

def check_menu_buttons(g):
    g.free(); g.do('hands off', 'messages 0', 'pad 0 0 0 0 0', 'nap 200', 'wait 9'); r = {}
    def field(b, c): return has(read(g, 'pad %d 0 0 0 0' % (1 << PAD[b])), c)
    field('a', 'a')
    for key, value, ok, back in (('swap', 'on', 'b', 'a'), ('confirm', 'right', 'b', 'a'), ('back', 'left', 'a', 'x')):
        g.do('set menu_buttons.%s %s' % (key, value), 'wait 12'); outside = field('a', 'a')
        g.do('pad 0 0 0 0 0', 'nap 100', 'wait 8', 'hands on')
        for _ in range(4):
            if g.stats()['state'] != 'free': break
            g.do('press start', 'wait 90')
        g.do('hands off', 'wait 12')
        busy = g.stats()['state']; inside = field(ok, 'a'), field(back, 'b'); g.do('pad 0 0 0 0 0', 'set menu_buttons.%s %s' % (key, 'off' if key == 'swap' else 'own'))
        r[key] = outside, busy, inside; g.do('hands on')
        for _ in range(8):
            if g.stats()['state'] == 'free': break
            g.do('press b', 'wait 40')
        g.do('hands off')
    g.do('hands on', 'messages 1')
    for key, row in (('swap', 'K120'), ('confirm', 'K118'), ('back', 'K117')): g.expect(row, r[key][0] and r[key][1] != 'free' and all(r[key][2]), 'on the field the bottom button is A: %s; in the pause menu (%s) confirm and back moved: %s' % r[key])

def check_stick(g):
    """A stick that rests off its middle and reaches only 70 percent."""
    g.free(); g.do('messages 0', 'set stick_cal.measure on', 'wait 30'); 
    for part in ('Let go', 'When you close'):
        g.until(lambda s: part in g.page()[0], 'wait 10', 60)
        for _ in range(12):
            if part not in g.page()[0]: break
            g.do('press a', 'wait 12')
    g.do('hands off', 'pad 0 4000 0 4000 0', 'wait 90')
    import math
    before = read(g, 'pad 0 4000 0 4000 0')
    for i in range(200): x, y = int(4000 + 20000 * math.cos(i * 0.2)), int(20000 * math.sin(i * 0.2)); g.do('pad 0 %d %d %d %d' % (x, y, x, y), 'nap 10', 'wait 2')
    g.do('pad 0 4000 0 4000 0', 'nap 40', 'wait 60', 'hands on'); print('  ', g.page()); g.free(); g.do('hands off'); x0 = g.stats()['x']; rest = read(g, 'pad 0 4000 0 4000 0'); g.do('wait 60'); still = abs(g.stats()['x'] - x0); full = read(g, 'pad 0 24000 0 24000 0'); half = read(g, 'pad 0 14000 0 14000 0')
    on = re.search(r'get \S+ (\d)', g.do('get stick_cal.on')).group(1); g.do('pad 0 0 0 0 0', 'set all off', 'hands on', 'messages 1')
    g.expect('S520', on == '1' and still < 0.02 and full['lx'] > 0.95 and 0.2 < half['lx'] < 0.8, 'the option %s; a stick resting at 4000 and reaching 24000: Mario moves by %.2f at rest, read as %.2f (before %.2f), half way %.2f, all the way %.2f' % (on, still, rest['lx'], before['lx'], half['lx'], full['lx']))

def check_prompts_and_list(g):
    g.free(); g.do('set bindings.a k', 'set controls_list.show on', 'messages 0'); t, rows = g.wait_page(); print('  ', t, rows); g.do('press b', 'wait 30', 'messages 1'); g.free()
    g.expect('S516', any('K' in r and ('A' in r or 'Jump' in r) for r in rows), 'the list of the controls: %s' % rows); g.do('set all off')

def check_wheel(g):
    g.free(); g.do('swap_to 1', 'wait 200'); g.free(); g.do('set partner_wheel.quick_swap on'); a = g.stats()['partner']; g.do('press l', 'wait 300'); g.free(); b = g.stats()['partner']; g.do('set partner_wheel.quick_swap off', 'press l', 'wait 300', 'press b'); g.free(); c = g.stats()['partner']
    g.expect('S548', a != b and c == b, 'a tap of L: partner %s, then %s; without the option %s' % (a, b, c)); g.do('swap_to 1', 'wait 200'); g.free()

def check_item_wheel(g):
    g.free(); g.do('item ITEM_USE_KINOKO', 'pouch hp 5', 'set item_wheel.items on', 'messages 0', 'hands off', 'key 82 1', 'nap 40', 'wait 6', 'key 82 0', 'wait 30', 'hands on'); a = g.stats(); t, rows = g.wait_page(); g.pick('Mushroom'); seen = g.page(); print('  ', t, rows, seen)
    g.do('messages 1', 'wait 200'); g.free(); b = g.stats(); g.do('set item_wheel.items off', 'pouch hp 60'); g.expect('S552', b['hp'] > a['hp'], 'the list %s; HP %d, then %d' % (rows, a['hp'], b['hp']))

def check_menu_mouse(g):
    g.free(); g.do('set menu_mouse.on on', 'messages 0', 'press start', 'wait 120', 'press l', 'wait 60', 'press x', 'wait 100'); g.wait_page(); log = g.do('page'); found = []
    for y in [0.9 - 0.05 * i for i in range(36)]:
        m = re.search(r'\[check\] list \S+ row (\d+)', g.do('hands off', 'mouse %.2f %.2f' % (0.5, y), 'wait 3', 'page')); found.append(m and m[1])
    g.do('hands on', 'picture menu_mouse'); print('  ', found); rows = [f for f in found if f is not None]; g.do('hands off', 'click 0', 'wait 40', 'hands on'); text = g.page()
    g.do('hands off', 'click 1', 'wait 40', 'hands on'); g.do('press b', 'wait 60', 'press b', 'wait 60', 'press b', 'wait 60', 'set menu_mouse.on off', 'messages 1'); g.free()
    g.expect('S545', len(set(rows)) > 1, 'the pointer from the top to the bottom put the cursor on rows %s; after a click %s' % (found, text))

def check_springs(g):
    g.free(); g.do('item ITEM_KEY_BELLOWS'); height = {}
    def jump(name, *steps):
        base = g.stats()['y']; g.do(*steps); top = base
        for _ in range(40): top = max(top, g.stats()['y']); g.do('wait 2')
        height[name] = round(top - base, 2); g.free()
    jump('tap', 'press a'); g.do('set hold_spring.jump on'); jump('tap with it', 'press a'); jump('held 80', 'hold a 80'); g.do('set hold_spring.jump off'); jump('held without it', 'hold a 80')
    g.expect('S547', height['held 80'] > 1.4 * height['held without it'] and abs(height['tap'] - height['tap with it']) < 0.3, 'how high Mario rises: %s' % height)
