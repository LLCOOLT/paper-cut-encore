"""Live checks: makers, trials, expanded seeds, memory watch, replays, levels."""
import re
from checks_tools import closed
from checks_journal import open_switch, visit_mode

FAULT = re.compile(r'^\[(?:script|feature)\] .*(?:not compile|No matching|Exception|exception|no text|no option|waits).*$', re.M)

def get_opt(g, key):
    m = re.search(r'get \S+ (-?\d+)', g.do('get ' + key))
    return int(m.group(1)) if m else None

def check_tools_more(g):
    for row, btn in [
        ('S373', 'your_challenges.open'),
        ('S365', 'lottery_editor.open'),
        ('S370', 'trick_practice.open'),
        ('MEMORY_WATCH', 'memory_watch.open'),
        ('LEVELS', 'levels.open'),
    ]:
        t, rows, faults = open_switch(g, btn)
        g.expect(row, (bool(t) or bool(rows)) and not faults, '%s t=%r rows=%r faults=%s' % (btn, t[:40], rows[:3], faults[:2]))

    # Replays + memory watch corner + Pit/Tower expanded 0..99,999 seeds
    g.free()
    before = len(g.log())
    g.set('memory_watch.corner', 'top_left')
    g.set('replays.record', 'on')
    g.set('pit_1000.seed_high', 42)
    g.set('pit_1000.seed', 314)
    g.set('paper_tower.seed_high', 12)
    g.set('paper_tower.seed', 345)
    g.set('time_trials.ghost', 'on')
    g.set('levels.map_changes', 'on')
    g.do('wait 15')
    ok = (get_opt(g, 'pit_1000.seed_high') == 42 and get_opt(g, 'pit_1000.seed') == 314 and
          get_opt(g, 'paper_tower.seed_high') == 12 and get_opt(g, 'paper_tower.seed') == 345 and
          get_opt(g, 'memory_watch.corner') != 0)
    g.do('set all off', 'wait 15')
    faults = FAULT.findall(g.log()[before:])
    g.expect('S712_S714', ok and not faults, 'expanded seeds ok=%s faults=%s' % (ok, faults[:3]))

def check_f1_f2_modes(g):
    for row, name in [
        ('S693', 'battle_maker'),
        ('S692', 'battle_puzzles'),
        ('S690', 'glitz_career'),
        ('S698', 'leaderboards'),
        ('FIELD_TRIALS', 'field_trials'),
        ('S699', 'ghost_races'),
    ]:
        t, rows, faults = visit_mode(g, name)
        g.expect(row, (bool(t) or bool(rows)) and not faults, '%s t=%r rows=%r faults=%s' % (name, t[:40], rows[:3], faults[:2]))
