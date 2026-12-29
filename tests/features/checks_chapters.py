"""Each point of the story that Warps offers. A crash ends the game, so this file goes last; FIRST: where to go on."""
import os, re
from checks_tools import closed
FIRST = int(os.environ.get('FIRST', 0))

def check_chapters(g):
    """Each point of the story: Mario must be able to walk there."""
    r = []
    for i in range(FIRST, 11):
        g.free(); g.do('messages 0', 'button warps.chapter'); t, rows = g.wait_page(); name = 'Prologue' if i == 0 else 'Start of Chapter %d' % i if i < 9 else ('Shadow Queen' if i == 9 else 'Postgame')
        try: g.pick(name, 'Jump there'); g.do('messages 1', 'wait 100'); s = g.until(lambda s: s.get('state') == 'free' and not s['page'], 'press a\nwait 20', 1200); r.append((name, s['map'], s.get('story'), s.get('level'), s.get('stars')))
        except AssertionError as e: r.append((name, 'FAILED: ' + str(e)[:120])); closed(g)
        print('  ', r[-1])
    g.expect('S349', all(len(x) > 2 for x in r) and len({x[1:3] for x in r}) >= len(r) - 2, 'map, story, level, Crystal Stars at each point: %s' % r)

