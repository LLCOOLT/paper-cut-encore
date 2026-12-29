"""What the options change in battles: the same battle without and with each, and the numbers of both."""
import re
SMALL, HARD = 'hei_13_02_off_1', 'tik_15_04_off_2'  # two Goombas of 2 HP; two Hammer Bros. of 7 HP

def battle(g, name=SMALL, power=0, options=None, god=0, auto=2, **pouch):
    """Plays the battle with these options, puts them back, and says what happened."""
    options = options or {}
    old = {k: int(re.search(r'get \S+ (-?\d+)', g.do('get ' + k)).group(1)) for k in options}
    g.do('pouch maxhp 60', 'pouch maxfp 30', 'pouch hp 60', 'pouch fp 30', 'pouch php 10', 'pouch points 0', *('pouch %s %s' % p for p in pouch.items()))
    for k, v in options.items(): g.set(k, v)
    g.do('wait 10'); a = g.stats(); log = g.fight(name, auto=auto, god=god, power=power); b = g.stats()
    raw = {k: v for k, v in old.items()}
    for k, v in raw.items(): g.do('set %s %s' % (k, value(g, k, v)))
    start = re.search(r'\[battle\] start: (.*)', log).group(1)
    foes = [int(m) for m in re.findall(r'\d+/(\d+) foe', start)]
    hits = [int(m) for m in re.findall(r'hit on \d+:MARIO for (-?\d+) HP', log)]
    return dict(log=log, start=start, foes=foes, hits=hits, allhits=[int(m) for m in re.findall(r'hit on [12]:\S+ for (-?\d+) HP', log)],
                coins=b['coin'] - a['coin'], points=b['points'] - a['points'], a=a, b=b, over=re.search(r'\[battle\] over: (.*)', log).group(1), turns=int(re.search(r', (\d+) turns', log).group(1)),
                first=first_hits(log))

def first_hits(log):
    """The most damage of one hit on ours."""
    return max([int(m) for m in re.findall(r'hit on [12]:\S+ for (-?\d+) HP', log)] or [0])

def value(g, key, number):
    """What the options file calls the value `number` of a choice or switch."""
    import live
    name, option = key.split('.')
    for line in open(live.R + '/features/%s/options.txt' % name, encoding='utf8'):
        m = re.match(r'%s = (\w+) ?([^,]*),' % option, line)
        if m: return ('off', 'on')[number] if m[1] == 'switch' else m[2].split()[number] if m[1] == 'choice' else number
    return number

def check_difficulty(g):
    n = battle(g, HARD, 1, auto=1); g.normal = n
    r = battle(g, HARD, 1, {'difficulty.level': 'custom', 'difficulty.enemy_hp': 200}, auto=1); g.expect('S014', r['foes'] == [2 * h for h in n['foes']], 'enemy HP %s, with 200%% %s' % (n['foes'], r['foes']))
    r = battle(g, HARD, 1, {'difficulty.level': 'custom', 'difficulty.enemy_attack': 300}, auto=1); g.expect('S015', r['first'] >= 2.5 * n['first'] > 0, 'the hardest hit %d, with 300%% %d' % (n['first'], r['first']))
    h = battle(g, HARD, 1, {'difficulty.level': 'hard'}, auto=1); e = battle(g, HARD, 1, {'difficulty.level': 'easy'}, auto=1)
    g.expect('S013', e['foes'][0] < n['foes'][0] < h['foes'][0] and e['first'] < n['first'] < h['first'], 'HP easy %s, original %s, hard %s; hits %d, %d, %d' % (e['foes'], n['foes'], h['foes'], e['first'], n['first'], h['first']))

def check_level_sync(g):
    n = battle(g, SMALL, 9); r = battle(g, SMALL, 9, {'level_sync.mode': 'always'})
    g.expect('S016', r['foes'][0] > n['foes'][0] and r['points'] >= 6 > n['points'], 'level 20: HP %s, with it %s; star points %d, with it %d' % (n['foes'], r['foes'], n['points'], r['points']))

def check_rewards(g):
    keep = {'fixed_random.on': 'on'}
    n = [battle(g, 'tik_gesso', 9, keep, level=1) for _ in range(2)]; r = battle(g, 'tik_gesso', 9, dict(keep, **{'battle_rewards.coins': 'x3'}), level=1)
    g.expect('S021', 0 < 2.5 * n[0]['coins'] <= r['coins'], 'coins of the same battle %d, with x3 %d' % (n[0]['coins'], r['coins']))
    s = battle(g, 'tik_gesso', 9, dict(keep, **{'battle_rewards.star_points': 'x2'}), level=1)
    g.expect('S022', s['points'] == 2 * n[0]['points'] > 0, 'star points %d, with x2 %d' % (n[0]['points'], s['points']))
    lines = [re.findall(r'\[random\].*', x['log']) for x in n]
    g.expect('S357', lines[0] and n[0]['coins'] == n[1]['coins'] and n[0]['allhits'] == n[1]['allhits'], 'twice the same battle: coins %s, hits %s; the log: %s' % ([x['coins'] for x in n], [x['allhits'] for x in n], lines[0][:1]))
    d = battle(g, 'tik_gesso', 9, dict(keep, **{'double_coins.battles': 'on'}), level=1); g.expect('double_coins', d['coins'] == 2 * n[0]['coins'] > 0, 'coins %d, doubled %d' % (n[0]['coins'], d['coins']))
    z = battle(g, 'tik_gesso', 9, {'run_rules.no_levels': 'on'}, level=1); g.expect('S047a K016', z['points'] == 0 < n[0]['points'], 'star points %d, without level-ups %d' % (n[0]['points'], z['points']))
    g.do('pouch level 20')

def check_challenges(g):
    n = g.normal
    r = battle(g, HARD, 1, {'challenges.one_hit_ko': 'on'}); g.expect('S041', r['first'] >= 10 and 'LOST' in r['over'], 'the first hit takes %d; %s' % (r['first'], r['over'][:12]))
    r = battle(g, HARD, 1, {'challenges.guarding': 'none'}); s = battle(g, HARD, 1, {'challenges.guarding': 'superguards'})
    g.expect('S042', r['first'] == s['first'] == n['first'] + 1, 'the guard always in time: hit %d, guarding none %d, superguards only %d' % (n['first'], r['first'], s['first']))

def check_sets(g):
    def get(*keys): return [int(re.search(r'get \S+ (-?\d+)', g.do('get ' + k)).group(1)) for k in keys]
    keys = ('difficulty.level', 'difficulty.enemy_hp', 'difficulty.enemy_attack', 'challenges.guarding', 'challenges.commands', 'challenges.no_items', 'challenges.one_hit_ko')
    g.set('challenges.rules', 'glass_cannon'); g.do('wait 20'); a = get(*keys); g.set('challenges.rules', 'superguards'); g.do('wait 20'); b = get(*keys)
    g.set('challenges.no_items', 'off'); g.do('wait 20'); c = get('challenges.rules'); g.set('challenges.rules', 'original'); g.do('wait 20'); d = get(*keys)
    g.expect('S038', a[:3] == [3, 50, 300] and b[3] == 1 and b[5] == 1 and c == [7] and d[3:] == [0, 0, 0, 0] and d[0] == 0, 'glass cannon %s, superguards %s, one changed: %s, original %s' % (a, b, c, d))
    keys = ('difficulty.level', 'easy_first_strike.wider', 'challenges.commands', 'partner_wheel.quick_swap')
    g.set('presets.preset', 'story'); g.do('wait 20'); a = get(*keys); g.set('presets.preset', 'challenge'); g.do('wait 20'); b = get(*keys)
    g.set('difficulty.level', 'easy'); g.do('wait 20'); c = get('presets.preset'); g.set('presets.preset', 'original'); g.do('wait 20'); d = get(*keys)
    g.expect('S001', a == [1, 1, 0, 1] and b[0] == 2 and b[2] == 1 and c == [7] and d == [0, 0, 0, 0], 'story %s, challenge %s, one changed: %s, original %s' % (a, b, c, d)); g.do('set all off')

def check_run_rules(g):
    g.do('pouch bp 30', 'item ITEM_BADGE_POWER_PLUS', 'wear ITEM_BADGE_POWER_PLUS'); a = g.stats(); log = g.do('set run_rules.no_badges on', 'wait 60', 'page'); g.free(); b = g.stats(); g.set('run_rules.no_badges', 'off')
    g.expect('S047b K015', b['bp'] > a['bp'] and '[check] message' in log, 'free BP with a badge on %d, with the rule %d; the message: %s' % (a['bp'], b['bp'], re.findall(r'\[seen\] text: (.*)', log)[:1]))
    g.set('run_rules.one_partner', 'on'); g.do('wait 20', 'swap_to 2', 'wait 200'); g.free(); r = battle(g, SMALL, 9); g.set('run_rules.one_partner', 'off'); s = battle(g, SMALL, 9)
    g.expect('S047c K017', r['a']['partner'] == 2 and 'NOKOTAROU' not in r['start'] and 'NOKOTAROU' in s['start'], 'Koops out with the rule: %s; without: %s' % (r['start'][30:90], s['start'][30:90]))
    g.do('swap_to 1', 'wait 200'); g.free(); g.set('run_rules.permadeath', 'on'); g.do('wait 20')
    r = battle(g, HARD, 1, {'difficulty.level': 'custom', 'difficulty.enemy_attack': 300}, maxhp=200, hp=200, php=1); s = battle(g, SMALL, 9); g.set('run_rules.permadeath', 'off'); t = battle(g, SMALL, 9)
    gone = 'hit on 2:' in r['log']; g.expect('S046', gone and 'CHRISTINE' not in s['start'] and 'CHRISTINE' in t['start'], 'Goombella hit: %s; the next battle: %s; without the rule: %s; %s' % (gone, s['start'][30:90], t['start'][30:90], r['over'][:12]))

def check_luigi(g):
    a = g.stats(); g.do('set luigi_challenge.bp bp32', 'set luigi_challenge.rule on', 'wait 60'); g.free(); b = g.stats(); g.do('item ITEM_BADGE_BOUGYO_PLUS', 'wear ITEM_BADGE_BOUGYO_PLUS'); c = g.stats()
    r = battle(g, SMALL, 9, level=1); g.do('pouch level 20', 'set luigi_challenge.rule off', 'wait 60'); g.free(); d = g.stats()
    g.expect('S039 K014', b['maxbp'] == 32 and b['bp'] - c['bp'] == 1 and r['points'] == 0 and d['maxbp'] == a['maxbp'], 'BP %d, with it %d; Defend Plus costs %d; star points %d; afterwards BP %d' % (a['maxbp'], b['maxbp'], b['bp'] - c['bp'], r['points'], d['maxbp']))

def check_stat_caps(g):
    g.do('pouch bp 99', 'pouch level 60'); r = {}
    for limit in ('original', 'doubled'):
        g.set('stat_caps.limit', limit); g.do('pouch maxhp 200', 'pouch maxfp 195'); a = g.stats()
        g.do('pouch points 99'); g.do('player 2 0 9'); r[limit] = level_up(g); g.do('wait 30'); b = g.stats(); r[limit + ' hp'] = (a['maxhp'], b['maxhp'], a['maxfp'], b['maxfp'], a['maxbp'], b['maxbp'], b['level'])
    g.expect('S027', max(r['original hp'][1], 200) == 200 and r['original hp'][5] == 99 and r['doubled hp'][5] > 99, 'HP, FP, BP before and after a level-up: %s; doubled %s' % (r['original hp'], r['doubled hp'])); g.do('set stat_caps.limit original', 'pouch bp 30', 'pouch level 20')

def level_up(g):
    before = len(g.log()); g.do('battle ' + 'gor_02_01_off_1'); g.until(lambda s: s.get('state') == 'battle', 'wait 10', 100); g.do('pouch points 99')
    g.until(lambda s: s.get('state') != 'battle', 'pouch points 99\nwait 30', 400); g.free(); return g.log()[before:]

def check_commands(g):
    n = battle(g, HARD, 1); r = battle(g, HARD, 1, {'challenges.commands': 'hardest'})
    print('   original', re.findall(r'action command[^\n]*', n['log'])[:6]); print('   hardest', re.findall(r'action command[^\n]*', r['log'])[:6])

def check_no_items(g):
    g.do('player 0 0 0', 'messages 1', 'set challenges.no_items on', 'item ITEM_USE_KINOKO', 'battle ' + SMALL); g.until(lambda s: s.get('state') == 'battle', 'wait 10', 100)
    g.do('wait 700', 'picture noitems_1', 'press right', 'wait 30', 'picture noitems_2', 'press right', 'wait 30', 'picture noitems_3', 'press a', 'wait 60', 'picture noitems_4'); g.do('set challenges.no_items off', 'player 2 1 9'); g.until(lambda s: s.get('state') != 'battle', 'wait 60', 200); g.free()

def check_remix(g):
    n = battle(g, SMALL, 9)
    a = battle(g, SMALL, 9, {'remix.preset': 'remix'}); b = battle(g, SMALL, 9, {'remix.preset': 'remix'}); c = [battle(g, SMALL, 9, {'remix.preset': 'remix', 'remix.seed_low': s}) for s in (2, 3)]
    kinds = lambda r: re.findall(r'\d+:(\w+) \d+/\d+ foe', r['start'])
    g.expect('S030 S035 K171', kinds(a) == kinds(b) and len({tuple(kinds(x)) for x in [n, a] + c}) > 2, 'the game %s; remix %s, again %s; other seeds %s' % (kinds(n), kinds(a), kinds(b), [kinds(x) for x in c]))
    m = battle(g, SMALL, 9, {'remix.preset': 'master_quest'}); g.expect('S036', len(kinds(m)) > len(kinds(n)), 'the game %s; Master Quest %s' % (kinds(n), kinds(m))); g.do('set all off')
