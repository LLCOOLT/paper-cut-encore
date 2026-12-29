"""What is only visible: the same place without and with each option. How much of the picture changed is measured; the sheet is to be looked at."""
import os, re

def shot(g, name, *steps):
    g.do(*steps, 'picture ' + name); return g.folder + '/save/%s.png' % name

def changed(a, b):
    """The part of the picture that differs clearly, in percent, and the mean colours of both."""
    from PIL import Image, ImageChops
    x, y = (Image.open(p).convert('RGB').resize((320, 180)) for p in (a, b)); d = ImageChops.difference(x, y).convert('L'); mean = lambda i: tuple(sum(c) // len(c) for c in zip(*i.getdata()))
    return round(100 * sum(1 for v in d.getdata() if v > 12) / (320 * 180), 1), mean(x), mean(y)

def sheet(paths, out, columns=3, width=640):
    from PIL import Image, ImageDraw
    pictures = [Image.open(p).convert('RGB').resize((width, width * 9 // 16)) for p in paths]; h = width * 9 // 16; rows = (len(pictures) + columns - 1) // columns
    s = Image.new('RGB', (columns * width, rows * (h + 16)))
    for i, p in enumerate(pictures): s.paste(p, (i % columns * width, i // columns * (h + 16) + 16)); ImageDraw.Draw(s).text((i % columns * width + 4, i // columns * (h + 16) + 2), os.path.basename(paths[i]), fill='white')
    s.save(out, quality=85); return out

def goto(g, place, limit=300):
    name = place.split()[0]; g.free(); log = g.do('warp ' + place, 'wait 30'); assert 'begins' in log, log
    g.until(lambda s: s.get('state') == 'free' and s['map'] == name, 'press a\nwait 20', limit); g.do('wait 90')

def pack(g, name):
    """The pictures as JPG: the game's own are 8 MB each."""
    from PIL import Image
    for f in os.listdir(g.folder + '/save'):
        if f.endswith('.png') and '/' not in f: p = g.folder + '/save/' + f; Image.open(p).convert('RGB').save(g.folder + '/' + f[:-4] + '.jpg', quality=85); os.remove(p)

def check_fun(g):
    goto(g, 'gor_01'); g.do('set fixed_random.on off'); p = [shot(g, 'fun_none', 'wait 30')]; r = {}
    for key in ('big_heads', 'cool_mode', 'spinning_paper'):
        g.set('fun.' + key, 'on'); p.append(shot(g, 'fun_' + key, 'wait 45')); r[key] = changed(p[0], p[-1])[0]
        if key == 'spinning_paper': p += [shot(g, 'fun_spin_2', 'wait 9'), shot(g, 'fun_spin_3', 'wait 9')]
        g.set('fun.' + key, 'off')
    p.append(shot(g, 'fun_off', 'wait 45')); print('   changed', r, 'off again', changed(p[0], p[-1])[0]); sheet(p, g.folder + '/sheet_fun.jpg')

def check_gravity(g):
    g.free(); r = {}
    for v in ('off', 'on'):
        g.set('fun.moon_gravity', v); g.do('wait 10'); base = g.stats(); g.do('press a'); ys = []
        for _ in range(60): s = g.stats(); ys.append(s['y'] - base['y']); g.do('wait 2')
        air = sum(1 for y in ys if y > 0.05); a = g.stats()['x']; g.do('stick 100 0 40'); b = g.stats()['x']; g.do('stick -100 0 40'); g.free(); r[v] = round(max(ys), 2), air, round(abs(b - a), 2)
    g.set('fun.moon_gravity', 'off'); g.expect('S236', r['on'][1] > 1.5 * r['off'][1] and r['on'][2] < r['off'][2], 'a jump (mario_moon): height, samples in the air, way walked: %s' % r)

def check_day_night(g):
    goto(g, 'gor_01'); p = [shot(g, 'day_off')]; g.set('day_night.mode', 'cycle'); r = {}; seen = ''
    for hour in (12, 18, 21, 6):
        seen += g.do('set day_night.hour %d' % hour, 'wait 90'); p.append(shot(g, 'day_%d' % hour)); r[hour] = changed(p[0], p[-1])
    clock = lambda: [m for m in re.findall(r'\[seen\] hud: (.*)', seen)]
    print('   ', r, clock()); g.expect('S462', any('9' in c for c in clock()) and r[21][0] > 20 and r[12][0] < 15, 'the clock %s; changed at 12: %s %%, at 21: %s %%' % (clock(), r[12][0], r[21][0]))
    seen = g.do('set day_night.clock 24', 'set day_night.hour 19', 'wait 60'); g.expect('S465', '19:' in seen, '24 hours: %s' % clock())
    seen = g.do('set day_night.length 12', 'wait 1200'); fast = clock(); seen = g.do('set day_night.freeze on', 'wait 60'); seen = g.do('wait 1200'); g.expect('S461', len(fast) > 3, '40 seconds at 12 minutes a day: %s' % fast); g.expect('S463', not clock(), '40 seconds frozen: %s' % clock())
    g.do('set day_night.freeze off', 'set day_night.shows_time off', 'wait 15'); seen = g.do('wait 600'); g.expect('S464', not clock() and fast, 'without the time shown: %s' % clock()); g.do('set all off', 'wait 60'); p.append(shot(g, 'day_off_again')); sheet(p, g.folder + '/sheet_day.jpg')

def check_colours(g):
    goto(g, 'gor_01'); p = [shot(g, 'colour_off')]; r = {}
    for k in ('protanopia', 'deuteranopia', 'tritanopia'): g.set('colour_filter.kind', k); p.append(shot(g, 'colour_' + k, 'wait 10')); r[k] = changed(p[0], p[-1])
    g.set('colour_filter.strength', 30); p.append(shot(g, 'colour_30', 'wait 10')); r[30] = changed(p[0], p[-1]); g.do('set all off'); print('  ', r); sheet(p, g.folder + '/sheet_colour.jpg')

def check_mirror(g):
    goto(g, 'gor_01'); p = [shot(g, 'mirror_off')]; g.set('mirror.world', 'on'); p.append(shot(g, 'mirror_on', 'wait 20')); a = g.stats()['x']; g.do('stick 100 0 20'); b = g.stats()['x']
    from PIL import Image, ImageOps
    Image.open(p[0]).convert('RGB').transpose(Image.FLIP_LEFT_RIGHT).save(p[0][:-4] + '_flipped.png'); same = changed(p[0][:-4] + '_flipped.png', p[1])[0]; full = changed(p[0], p[1])[0]
    p.append(shot(g, 'mirror_walked')); g.do('player 0 0 0', 'battle hei_13_02_off_1'); g.until(lambda s: s.get('state') == 'battle', 'wait 10', 100); p.append(shot(g, 'mirror_battle', 'wait 700')); g.do('player 2 1 9'); g.until(lambda s: s.get('state') != 'battle', 'wait 30', 300); g.free()
    g.do('press start', 'wait 100'); p.append(shot(g, 'mirror_menu')); g.do('press b', 'wait 60'); g.free(); g.do('set mirror.world off'); sheet(p, g.folder + '/sheet_mirror.jpg')
    g.expect('S025', same < full / 2 and b < a, 'against the flipped picture %s %% differ, against the plain one %s %%; the stick to the right moves Mario by %.2f' % (same, full, b - a))

def check_physics(g):
    goto(g, 'gor_01'); r = []
    for v in ('off', 'lively'):
        g.set('paper_physics.strength', v); g.do('wait 20', 'stick 100 0 6'); r.append(shot(g, 'physics_%s_run' % v)); g.do('stick 100 0 14'); r.append(shot(g, 'physics_%s_run2' % v)); g.do('wait 3'); r.append(shot(g, 'physics_%s_stop' % v)); g.do('stick -100 0 20', 'wait 30')
    g.set('paper_physics.strength', 'off'); sheet(r, g.folder + '/sheet_physics.jpg')

def check_transitions(g):
    p = []
    for kind in ('fade', 'popup', 'turned', 'folded'):
        goto(g, 'gor_01'); g.set('room_transitions.kind', kind); g.do('where links'); g.do('press_until_control a 2000'); g.do('enter e_bero'); 
        for i in range(8): p.append(shot(g, 'room_%s_%d' % (kind, i), 'wait 8'))
        g.free()
    g.do('set all off'); sheet(p, g.folder + '/sheet_rooms.jpg', 8, 320)
