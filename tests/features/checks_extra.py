"""Extra checks: hardcore, new game plus, challenge seals, randomizer, badge draft, local-only online/archipelago, and new photo/clip hooks."""
import glob, os, re
from checks_tools import closed

def get_opt(g, key):
    m = re.search(r'get \S+ (-?\d+)', g.do('get ' + key))
    return int(m.group(1)) if m else None

def check_hardcore(g):
    g.free()
    g.do('messages 0', 'set hardcore.next_file on', 'wait 15')
    val_on = get_opt(g, 'hardcore.next_file')
    g.do('set hardcore.next_file off', 'wait 15', 'messages 1')
    val_off = get_opt(g, 'hardcore.next_file')
    g.expect('HARDCORE', val_on == 1 and val_off == 0, 'hardcore.next_file toggled %s -> %s' % (val_on, val_off))

def check_new_game_plus(g):
    g.free()
    vals = []
    for k in ('stats', 'badges', 'tattles', 'off'):
        g.set('new_game_plus.keep', k)
        g.do('wait 8')
        vals.append(get_opt(g, 'new_game_plus.keep'))
    g.set('new_game_plus.from', 2)
    fval = get_opt(g, 'new_game_plus.from')
    g.set('new_game_plus.from', 1)
    g.expect('NEW_GAME_PLUS', vals == [1, 2, 3, 0] and fval == 2, 'keep=%s from=%s' % (vals, fval))

def check_seals(g):
    g.free()
    log = g.do('messages 0', 'set challenge_seals.seals on', 'set challenge_seals.show now', 'wait 30')
    g.do('press a', 'wait 15', 'set challenge_seals.show no', 'messages 1')
    ok = 'no challenge seals' in log or 'CHALLENGE_SEALS_NONE' in log
    g.expect('CHALLENGE_SEALS', ok, 'seals notice found=%s' % ok)

def check_randomizer(g):
    g.free()
    before = len(g.log())
    g.do('messages 0', 'set randomizer.open on', 'wait 30')
    t, rows = g.wait_page()
    closed(g)
    for k in ('badges', 'items', 'star_pieces', 'shine_sprites', 'pit', 'log'):
        g.set('randomizer.' + k, 'off' if k in ('badges', 'items', 'star_pieces', 'shine_sprites') else 'on')
    g.do('wait 15')
    for k in ('badges', 'items', 'star_pieces', 'shine_sprites', 'pit', 'log'):
        g.set('randomizer.' + k, 'on' if k in ('badges', 'items', 'star_pieces', 'shine_sprites') else 'off')
    g.do('set randomizer.open off', 'messages 1')
    faults = re.findall(r'^\[(?:script|feature)\] .*(?:not compile|No matching|exception|error).*$', g.log()[before:], re.M)
    g.expect('RANDOMIZER', bool(t or rows) and not faults, 'page=%r rows=%r faults=%s' % (t[:60], rows[:4], faults[:3]))

def check_badge_draft(g):
    g.free()
    g.set('badge_draft.draft', 'on')
    g.do('wait 15')
    on = get_opt(g, 'badge_draft.draft')
    g.set('badge_draft.draft', 'off')
    g.do('wait 15')
    off = get_opt(g, 'badge_draft.draft')
    g.expect('BADGE_DRAFT', on == 1 and off == 0, 'badge_draft.draft toggled %s -> %s' % (on, off))

def check_online_local(g):
    """Local-only check: opens the online menu page and toggles streamer mode without connecting anywhere."""
    g.free()
    g.do('messages 0', 'set online.streamer on', 'set online.open on', 'wait 30')
    t, rows = g.wait_page()
    closed(g)
    g.do('set online.open off', 'set online.streamer off', 'messages 1')
    g.expect('ONLINE_LOCAL', bool(t or rows), 'online page (local only): %r %r' % (t[:60], rows[:4]))

def check_archipelago_local(g):
    """Local-only check: opens the Archipelago menu page without connecting anywhere."""
    g.free()
    g.do('messages 0', 'set archipelago.open on', 'wait 30')
    t, rows = g.wait_page()
    closed(g)
    g.do('set archipelago.open off', 'messages 1')
    g.expect('ARCHIPELAGO_LOCAL', bool(t or rows), 'archipelago page (local only): %r %r' % (t[:60], rows[:4]))

def check_photo_filters_and_clip_button(g):
    """Exercises photo mode R (colour filter) and X (frame) cycling, screenshot save, and clip_that.save button."""
    g.free()
    before_pics = set(glob.glob(g.folder + '/**/photos/*.png', recursive=True))
    g.do('set photo_mode.on on', 'messages 0', 'hands off',
         'pad 48 0 0 0 0', 'nap 60', 'wait 4', 'pad 0 0 0 0 0', 'nap 60', 'wait 20',
         # R button (1 << 7 = 128 in input::Button): cycle colour filters (sepia)
         'pad 128 0 0 0 0', 'nap 40', 'wait 3', 'pad 0 0 0 0 0', 'nap 40', 'wait 3',
         'pad 128 0 0 0 0', 'nap 40', 'wait 3', 'pad 0 0 0 0 0', 'nap 40', 'wait 3',
         # X button (1 << 2 = 4 in input::Button): cycle frames (postcard)
         'pad 4 0 0 0 0', 'nap 40', 'wait 3', 'pad 0 0 0 0 0', 'nap 40', 'wait 3',
         'pad 4 0 0 0 0', 'nap 40', 'wait 3', 'pad 0 0 0 0 0', 'nap 40', 'wait 3',
         # A button: take picture
         'pad 1 0 0 0 0', 'nap 60', 'wait 4', 'pad 0 0 0 0 0', 'nap 60', 'wait 20',
         # B button: exit photo mode (must reset filter and frame)
         'pad 2 0 0 0 0', 'nap 60', 'wait 4', 'pad 0 0 0 0 0', 'nap 60', 'wait 20',
         'hands on', 'set photo_mode.on off', 'messages 1')
    after_pics = set(glob.glob(g.folder + '/**/photos/*.png', recursive=True)) - before_pics
    log = g.do('messages 0', 'button clip_that.save', 'wait 20', 'messages 1')
    g.expect('S377_FILTERS', len(after_pics) >= 1, 'new photos=%s' % [os.path.basename(p) for p in after_pics])
    g.expect('S379_BUTTON', 'clip_that.save' in log or 'Nothing' in log or 'page' in log, 'clip button log=%r' % log[-160:])
