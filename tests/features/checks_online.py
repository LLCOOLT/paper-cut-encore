"""Two games in one room, over tests/online/relay.py on this computer: no server elsewhere takes part.

  python tests/online/relay.py 8787
  python tests/features/live.py start F1 --start "map=gor_01 .." --env TTYD_ONLINE_RELAY=ws://127.0.0.1:8787 PCE_LIVE_RUNS=1 PCE_ROOM=host
  (the log of F1 says "the room's code is CODE")
  python tests/features/live.py start F1_guest --start "map=gor_01 .." --env TTYD_ONLINE_RELAY=ws://127.0.0.1:8787 PCE_LIVE_RUNS=1 PCE_ROOM=CODE
  python tests/features/live.py run F1 tests/features/checks_online.py[::check_room,check_talk]

PCE_LIVE_RUNS=1 is needed: without it a game stands still between two steps, and the other one takes that for a lost connection.
The checks follow each other: check_room lets the guest into the host's adventure, the others are in it."""
import re, threading, time


def guest(g):
    if not hasattr(g, 'guest'):
        g.guest = type(g)(g.folder + '_guest')
        g.guest.wait_ready()
    return g.guest


def lines(game, before=0):
    return re.findall(r'^\[online\] (.*)$', game.log()[before:], re.M)


def together(*pairs):
    """Steps of both games at once: (game, step ..)."""
    threads = [threading.Thread(target=game.do, args=steps) for game, *steps in pairs]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()


def wait_for(holds, seconds=40):
    end = time.time() + seconds
    while time.time() < end:
        if holds():
            return True
        time.sleep(0.5)
    return False


def places(game):
    log = game.do('people')
    return {n: (float(x), float(y), float(z)) for n, x, y, z in re.findall(r'person (.+?) x=(\S+) y=(\S+) z=(\S+)', log)}


def check_room(g):
    """The guest is asked whether to come along, and has the host's file and place after a yes."""
    b = guest(g)
    text, rows = b.wait_page()
    b.take(next(i for i, row in enumerate(rows) if row.strip() == 'Yes'))
    # He is given the partner's seat by himself; these checks want a Mario of his own in the guest's game.
    wait_for(lambda: 'player 2 has character' in g.log(), 20)
    b.do('seat 0')
    came = wait_for(lambda: b.stats().get('state') == 'free' and b.stats()['map'] == g.stats()['map'])
    host, other = g.stats(), b.stats()
    g.expect('room world', came and host['coin'] == other['coin'], 'asked "%s"; then on %s with %s coins, the host on %s with %s' % (
        text, other['map'], other['coin'], host['map'], host['coin']))


def check_map(g):
    """The guest comes after the host, and the people of the map are at the same places in both games."""
    b = guest(g)
    g.do('warp hei_02')
    came = wait_for(lambda: all(s.get('state') == 'free' and s['map'] == 'hei_02' for s in (g.stats(), b.stats())))
    time.sleep(3)
    here, there = places(g), places(b)
    far = {n: max(abs(p - q) for p, q in zip(here[n], there[n])) for n in here if n in there and here[n][1] > -500}
    g.expect('room map', came, 'both on hei_02')
    g.expect('room people', bool(far) and max(far.values()) < 6, 'furthest apart: %s' % far)


def check_talk(g):
    """A talk of the host's is seen by the guest, who stands still meanwhile and can walk again after it."""
    b = guest(g)
    g.do('warp gor_01')
    wait_for(lambda: all(s.get('state') == 'free' and s['map'] == 'gor_01' for s in (g.stats(), b.stats())))
    time.sleep(2)
    before = len(b.log())
    g.do('talk クリボー２')
    time.sleep(2)
    text, seen, state = g.page()[0], b.page()[0], b.stats().get('state')
    for _ in range(12):
        if g.stats().get('state') == 'free':
            break
        g.do('press a')
        time.sleep(1)
    time.sleep(1)
    g.expect('room talk', bool(text) and text == seen and state == 'busy', 'the host reads "%s", the guest "%s" (%s)' % (text, seen, state))
    g.expect('room talk_end', b.stats().get('state') == 'free', 'afterwards: %s; %s' % (b.stats().get('state'), lines(b, before)[-3:]))


def check_battle(g):
    """A battle of the host's is fought by both, turn by turn alike."""
    b = guest(g)
    logs = len(g.log()), len(b.log())
    together((g, 'player 2 1 4'), (b, 'player 2 1 4'))
    # Only an enemy of the map calls the other player: the host is put onto one.
    g.do('warp hei_02')
    wait_for(lambda: g.stats().get('map') == b.stats().get('map') == 'hei_02' and g.stats().get('state') == b.stats().get('state') == 'free', 60)
    enemies = re.findall(r'person (\S+) x=(\S+) y=(\S+) z=(\S+)', g.do('people'))
    here = [enemy for enemy in enemies if float(enemy[2]) > -500]
    if here:
        g.do('put %s %.1f %s' % (here[-1][1], float(here[-1][2]) + 0.3, here[-1][3]))
    both = wait_for(lambda: g.stats().get('state') == b.stats().get('state') == 'battle')
    ended = wait_for(lambda: g.stats().get('state') != 'battle' and b.stats().get('state') != 'battle', 240)
    alone = [line for line in lines(g, logs[0]) + lines(b, logs[1]) if re.search("alone|didn't come|without this game", line)]
    time.sleep(3)
    host, other = g.stats(), b.stats()
    g.expect('room battle', both and ended and not alone and host['hp'] == other['hp'], 'both in it: %s, ended: %s, %s; HP %s and %s' % (
        both, ended, alone or 'never alone', host['hp'], other['hp']))


def check_garble(g):
    """Broken and cut messages, read before each good one, harm neither game: a map change, a talk and a battle go as before."""
    b = guest(g)
    logs = len(g.log()), len(b.log())
    together((g, 'garble 3'), (b, 'garble 3'))
    check_map(g)
    check_talk(g)
    check_battle(g)
    together((g, 'garble 0'), (b, 'garble 0'))
    broken = g.log()[logs[0]:].count('[garble]'), b.log()[logs[1]:].count('[garble]')
    g.expect('room garble', min(broken) > 100 and g.stats().get('state') and b.stats().get('state'), 'both go on after %d and %d broken messages' % broken)


def check_leave(g):
    """Once the host leaves the room, the guest has the file again that was played before."""
    b = guest(g)
    before = len(b.log())
    g.do('leave_room')
    # What now is asked first, as in Paper Cut: back to the own adventure or to the title.
    if wait_for(lambda: b.page()[1], 40):
        b.take(0)
    back = wait_for(lambda: 'Your own file is back' in b.log()[before:], 60)
    s = b.stats()
    g.expect('room leave', back, 'the guest is on %s with %s coins' % (s['map'], s['coin']))
