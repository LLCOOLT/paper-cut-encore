"""Live checks: journal, recipe book, album, adventure book, guard notes, troubles, modes_shown, and side modes."""
import re
from checks_tools import closed

FAULT = re.compile(r'^\[(?:script|feature)\] .*(?:not compile|No matching|Exception|exception|no text|no option|waits).*$', re.M)

def open_button(g, key):
    g.free()
    before = len(g.log())
    g.do('messages 0', 'button ' + key, 'wait 30')
    t, rows = g.wait_page()
    closed(g)
    g.do('messages 1')
    faults = FAULT.findall(g.log()[before:])
    return t, rows, faults

def visit_mode(g, name):
    g.free()
    before = len(g.log())
    g.do('messages 0', 'mode ' + name)
    g.until(lambda s: s.get('mode'), 'wait 20', 80)
    g.do('wait 40')
    t, rows = g.page()
    for _ in range(30):
        s = g.stats()
        if not s.get('mode') and s.get('state') == 'free':
            break
        cur_t, cur_r = g.page()
        yes = next((r for r in cur_r if re.match(r'^(Yes|Stop|Leave|Retire|Back)$', r.strip())), None)
        if yes and len(cur_r) == 2 and yes.strip() != 'Back':
            g.pick(yes)
        else:
            g.do('press b' if cur_r else 'press a', 'wait 25')
    g.do('messages 1')
    g.free()
    faults = FAULT.findall(g.log()[before:])
    return t, rows, faults

def open_switch(g, key):
    g.free()
    before = len(g.log())
    g.do('messages 0', 'set ' + key + ' on', 'wait 30')
    t, rows = g.wait_page()
    closed(g)
    g.do('set ' + key + ' off', 'messages 1')
    faults = FAULT.findall(g.log()[before:])
    return t, rows, faults

def check_journal_and_books(g):
    t, rows, faults = open_button(g, 'journal.open')
    g.expect('S737', bool(rows) and not faults, 'journal rows=%r faults=%s' % (rows[:4], faults[:3]))
    t, rows, faults = open_button(g, 'journal.recipes')
    g.expect('S731', bool(t or rows) and not faults, 'recipes t=%r rows=%r faults=%s' % (t[:50], rows[:3], faults[:3]))
    t, rows, faults = open_button(g, 'journal.roster')
    g.expect('JOURNAL_ROSTER', bool(t or rows) and not faults, 'roster t=%r rows=%r faults=%s' % (t[:50], rows[:3], faults[:3]))
    # Lists and books in the game's own windows: what they print is in the log.
    g.free()
    before = len(g.log())
    g.do('button adventure_book.open', 'wait 60', 'hands off')
    printed = re.findall(r'^\[seen\] hud: (.*)$', g.log()[before:], re.M)
    for _ in range(3):
        g.do('pad 0x2 0 0 0 0', 'wait 4', 'pad 0 0 0 0 0', 'wait 30')
    g.do('hands on')
    faults = FAULT.findall(g.log()[before:])
    g.expect('S214', 'Progress' in printed and not faults, 'adventure_book %r faults=%s' % (printed[:6], faults[:3]))
    t, rows, faults = open_button(g, 'guard_notes.list')
    g.expect('S734', bool(t or rows) and not faults, 'guard_notes t=%r rows=%r faults=%s' % (t[:50], rows[:3], faults[:3]))

def check_f6_switches(g):
    g.free()
    before = len(g.log())
    for k in ('adventure_book.books', 'adventure_book.defeats', 'adventure_book.clues', 'adventure_book.scrapbook',
              'adventure_book.chapters', 'your_troubles.world', 'guard_notes.on', 'star_finder.on',
              'world_entrances.hosts', 'chapter_select.clock', 'troubles.several'):
        g.set(k, 'on')
    g.do('wait 20')
    for k in ('adventure_book.books', 'adventure_book.defeats', 'adventure_book.clues', 'adventure_book.scrapbook',
              'adventure_book.chapters', 'your_troubles.world', 'guard_notes.on', 'star_finder.on',
              'world_entrances.hosts', 'chapter_select.clock', 'troubles.several'):
        g.set(k, 'off')
    faults = FAULT.findall(g.log()[before:])
    g.expect('F6_SWITCHES', not faults, 'toggled 11 F6 switches; faults=%s' % faults[:3])

def check_modes_shown(g):
    g.free()
    g.set('modes_shown.bingo', 'off')
    g.set('modes_shown.quiz_party', 'off')
    g.do('wait 10')
    b = re.search(r'get \S+ (-?\d+)', g.do('get modes_shown.bingo')).group(1)
    q = re.search(r'get \S+ (-?\d+)', g.do('get modes_shown.quiz_party')).group(1)
    g.set('modes_shown.bingo', 'on')
    g.set('modes_shown.quiz_party', 'on')
    g.expect('S729', b == '0' and q == '0', 'modes_shown toggled bingo=%s quiz_party=%s' % (b, q))

def check_side_modes(g):
    modes = [
        ('S718', 'trophy_room'),
        ('S721', 'gallery'),
        ('S719', 'screening_room'),
        ('S725', 'box_office'),
        ('S722', 'curtain_call'),
        ('S726', 'this_week'),
        ('S681', 'quiz_party'),
        ('S683', 'tattle_cards'),
        ('S682', 'bingo'),
    ]
    for row, name in modes:
        t, rows, faults = visit_mode(g, name)
        g.expect(row, not faults and (bool(t) or bool(rows)), '%s t=%r rows=%r faults=%s' % (name, t[:40], rows[:3], faults[:2]))
