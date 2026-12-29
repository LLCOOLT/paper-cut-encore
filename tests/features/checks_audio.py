"""What is heard: the loudness of what goes to the loudspeakers, and which music files are opened."""
import math, os, re, struct, time, wave

def loud(g, *steps, frames=90, use_master=False):
    """The loudness left and right over the next frames (scaled by host master volume if use_master=True)."""
    g.do('sound'); m = re.search(r'\[check\] sound frames=(\d+) left=(\S+) right=(\S+) volume=(\S+)', g.do(*steps, 'wait %d' % frames, 'nap 300', 'sound')); assert m and int(m[1]) > 0, 'no sound was mixed: ' + str(m and m[0]); scale = float(m[4]) if use_master else 1.0; return float(m[2]) * scale, float(m[3]) * scale
def mean(p): return round((p[0] + p[1]) / 2, 1)
def streams(log): return re.findall(r'^\[seen\] stream: (.*)$', log, re.M)
def goto(g, place, limit=300):
    name = place.split()[0]; g.free(); n = len(g.log()); log = g.do('warp ' + place, 'wait 30'); assert 'begins' in log, log
    g.until(lambda s: s.get('state') == 'free' and s['map'] == name, 'press a\nwait 20', limit); g.do('wait 60'); return g.log()[n:]

def check_volume(g):
    """Music alone (hei_00), effects alone, the sea alone (muj_01), and master output volume."""
    jump = ('press a', 'wait 30', 'press a'); mute = lambda *k: ['set volume.%s_mute %s' % (x, 'on' if x in k else 'off') for x in ('music', 'sfx', 'ambience')]; r = {}
    goto(g, 'hei_00')
    g.do(*mute('sfx', 'ambience'), 'wait 60'); r['music'] = [mean(loud(g))]
    for v in (50, 0): g.set('volume.music', v); g.do('wait 40'); r['music'].append(mean(loud(g)))
    g.set('volume.music', 100); g.do(*mute('sfx', 'ambience', 'music'), 'wait 40'); r['music'].append(mean(loud(g))); g.do(*mute('sfx', 'ambience'), 'wait 40'); r['music'].append(mean(loud(g)))
    for part, room, others, steps in (('sfx', 'muj_01', ('music', 'ambience'), jump), ('ambience', 'hei_00', ('music', 'sfx'), ())):
        goto(g, room)
        g.do(*mute(*others), 'wait 60'); r[part] = [mean(loud(g, *steps))]
        for v in (50, 0): g.set('volume.' + part, v); g.do('wait 40'); r[part].append(mean(loud(g, *steps)))
        g.set('volume.' + part, 100); g.do(*mute(*others, part), 'wait 40'); r[part].append(mean(loud(g, *steps))); g.do(*mute(*others), 'wait 40'); r[part].append(mean(loud(g, *steps)))
    g.do(*mute(), 'wait 40'); r['all'] = [mean(loud(g, use_master=True))]
    for v in (50, 0): g.set('volume.master', v); g.do('wait 40'); r['all'].append(mean(loud(g, use_master=True)))
    g.set('volume.master', 100); g.set('volume.mute', 'on'); g.do('wait 40'); r['all'].append(mean(loud(g, use_master=True))); g.set('volume.mute', 'off'); g.do('wait 40'); r['all'].append(mean(loud(g, use_master=True))); print('   100, 50, 0, muted, on again:', r)
    ok = lambda v: v[0] > 1 and 0.05 * v[0] < v[1] < 0.9 * v[0] and v[2] < 0.05 * v[0] + 0.1
    muted = lambda v: v[0] > 1 and v[3] < 0.05 * v[0] + 0.1 and v[4] > 0.3 * v[0]
    for part, row, row2 in (('all', 'F04', 'K125'), ('music', 'S483', 'K122'), ('sfx', 'S484', 'K182'), ('ambience', 'S485', 'K004')):
        g.expect(row, ok(r[part]), '%s alone, loudness at 100, 50, 0: %s' % (part, r[part][:3])); g.expect(row2, muted(r[part]), '%s alone, loudness open, muted, open again: %s' % (part, [r[part][0]] + r[part][3:]))

def check_volume_keys(g):
    g.free(); get = lambda: [int(x) for x in re.findall(r'get \S+ (-?\d+)', g.do('get volume.master', 'get volume.mute'))]; a = get(); r = [a]
    for key, shift in ((120, 0), (121, 0), (120, 1), (121, 0), (114, 0), (114, 0)):
        g.do(*['key 160 %d' % shift, 'wait 2', 'key %d 1' % key, 'wait 3', 'key %d 0' % key, 'key 160 0', 'nap 200', 'wait 90']); r.append(get())
    g.do('set volume.master 100', 'set volume.mute off'); g.expect('S482', r[1][0] == a[0] - 5 and r[2][0] == a[0] and r[3][0] == a[0] - 1 and r[5][1] == 1 and r[6][1] == 0, 'volume and mute after F9, F10, Shift+F9, F10, F3, F3: %s' % r)

def check_mono(g):
    goto(g, 'gor_01'); g.do('set volume.music_mute on', 'wait 60'); r = {}
    for v in ('device', 'mono', 'headphones', 'stereo'): g.set('speakers.output', v); g.do('wait 20'); r[v] = loud(g, 'press a', 'stick 100 0 40', 'press a', frames=60); g.do('stick -100 0 40')
    g.do('set volume.music_mute off', 'set speakers.output device', 'wait 60'); m = {}
    for v in ('device', 'headphones'): g.set('speakers.output', v); g.do('wait 30'); m[v] = loud(g, frames=240)
    g.do('set speakers.output device'); print('  ', r, m); g.expect('K074', abs(r['mono'][0] - r['mono'][1]) < 0.02 * max(r['mono']) + 0.05 and max(r['mono']) > 0.5, 'left and right with each choice: %s' % r)
    g.expect('X20', 0.5 < sum(m['headphones']) / sum(m['device']) < 2 and m['headphones'] != m['device'], 'the room\'s music: as the device %s, headphones %s' % (m['device'], m['headphones']))

def check_carry_on(g):
    """Back in the meadow within five minutes: the music goes on where it was. Seen by the place in the file."""
    def visit(): goto(g, 'hei_00'); g.do('wait 600'); goto(g, 'nok_00'); g.do('wait 200'); log = goto(g, 'hei_00'); return re.findall(r'\[seen\] music: (.*)', log)
    off = visit(); g.set('music_comfort.carry_on', 'on'); on = visit(); g.set('music_comfort.carry_on', 'off'); print('  ', off, on); at = lambda l: max([int(x) for s in l for x in re.findall(r'from (\d+)', s)] or [0]); g.expect('S510', at(on) > 5000 and at(off) == 0, 'the meadow\'s music begins at (ms) without the option %s, with it %s' % (off, on))

def check_voices(g):
    g.free(); g.do('set volume.music_mute on', 'set volume.ambience_mute on'); r = {}
    for v in (0, 100): g.set('partner_voices.volume', v); g.do('swap_to 1', 'wait 330'); g.free(); g.do('sound'); log = g.do('swap_to 2', 'wait 60', 'sound'); r[v] = re.findall(r'\[seen\] voice: .*', log), re.findall(r'left=(\S+)', log)[-1:]; g.free()
    g.do('set volume.music_mute off', 'set volume.ambience_mute off', 'set partner_voices.volume 0'); g.expect('S487', not r[0][0] and bool(r[100][0]) and float(r[100][1][0]) > float(r[0][1][0]), 'a change of the partner with 0 and 100: %s' % r)

AREAS = [('S499', 'rogueport', 'tik_01'), ('S500', 'petal', 'hei_01'), ('S501', 'boggly', 'win_01'), ('S502', 'glitzville', 'tou_01'), ('S503', 'twilight', 'gra_01'), ('S504', 'keelhaul', 'muj_02'), ('S505', 'express', 'hom_00'), ('S506', 'fahr', 'bom_03'), ('S507', 'palace', 'las_01'), ('S508', 'pit', 'jon_01')]
def check_battle_music(g):
    def play(): n = len(g.log()); g.do('player 2 1 9', 'battle hei_13_02_off_1'); g.until(lambda s: s.get('state') == 'battle', 'wait 10', 100); g.until(lambda s: s.get('state') != 'battle', 'wait 60', 200); g.free(); return [s for s in streams(g.log()[n:]) if 'BTL' in s]
    for row, area, place in AREAS:
        try: goto(g, place); own = play(); g.set('battle_music.' + area, 'hooktail'); new = play(); g.set('battle_music.' + area, 'own'); g.expect(row, any('Boss_S1' in s for s in new) and not any('Boss_S1' in s for s in own), 'on %s: the area\'s own %s, with the choice %s' % (place, own, new))
        except AssertionError as e: print('  ', row, place, e); g.do('set all off')

def check_jukebox(g):
    goto(g, 'hei_00'); g.do('set jukebox.tracks on', 'messages 0', 'hands off', 'key 89 1', 'nap 40', 'wait 4', 'key 89 0', 'wait 30', 'hands on'); t, rows = g.wait_page(); n = len(g.log()); print('  ', t, rows); g.take(1); g.do('messages 1', 'wait 120'); g.free(); a = streams(g.log()[n:]); l = mean(loud(g))
    g.do('messages 0', 'hands off', 'key 89 1', 'nap 40', 'wait 4', 'key 89 0', 'wait 30', 'hands on'); t2, rows2 = g.wait_page(); g.do('press b', 'messages 1', 'wait 20'); g.free(); n = len(g.log()); goto(g, 'nok_00'); b = streams(g.log()[n:]); l2 = mean(loud(g)); g.set('jukebox.tracks', 'off')
    g.expect('S512', bool(a) and l > 1 and l2 > 1, 'the chosen track opened %s, loudness %s; in the next room %s, loudness %s' % (a, l, b, l2)); g.expect('S513', len(rows) >= 1 and rows2[0] != rows[0], 'the list %s; while one plays %s' % (rows, rows2))

def tone(path, seconds, pitch=440):
    """A sound of our own; no music of anybody."""
    with wave.open(path, 'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(b''.join(struct.pack('<hh', *[int(9000 * math.sin(2 * math.pi * pitch * i / 48000))] * 2) for i in range(48000 * seconds)))

def check_soundtrack(g):
    folder = next((d for d, s, f in os.walk(g.folder) if os.path.basename(d) == 'music'), None); 
    if not folder: folder = g.folder + '/save/music'; os.makedirs(folder, exist_ok=True)
    tone(folder + '/BGM_FLD_Plain_S1.wav', 20); r = {}
    for v in ('game', 'yours', 'shuffled', 'shuffled_yours'): g.set('soundtrack.music', v); g.do('wait 10'); goto(g, 'gor_01'); r[v] = [s for s in streams(goto(g, 'hei_00')) if 'FLD' in s], loud(g)
    print('  ', r); g.set('soundtrack.music', 'yours'); open(folder + '/BGM_FLD_Plain_S1.wav', 'wb').write(b'not a sound'); goto(g, 'gor_01'); broken = streams(goto(g, 'hei_00')), loud(g); g.set('soundtrack.music', 'game')
    mine = lambda v: any('replaced' in s for s in r[v][0]); g.expect('K065', mine('yours') and not mine('game') and mean(broken[1]) > 1, 'music opened in the meadow: the game %s, yours %s, with a broken file %s' % (r['game'], r['yours'], broken))
    g.expect('K123', r['shuffled'][0] != r['game'][0], 'shuffled: %s, the game\'s %s' % (r['shuffled'][0], r['game'][0])); g.expect('K124 S493', len({str(v[0]) for v in r.values()}) >= 3, 'opened with each of the four choices: %s' % {k: v[0] for k, v in r.items()})
