"""A test run reaches nothing but this computer (host/src/net_guard.cpp). First every way out is tried by itself; only when each was
refused are the features that ask a service switched on. To be started with --env PCE_RELAY= so that the room's own address is asked.
Twice: Windows says which connections the program has, and the log which ones were refused."""
import re, subprocess

def sockets(g):
    """What Windows knows of the program's sockets: their far ends, and the near ends of those that listen or wait for datagrams."""
    pid = open(g.folder + '/pid').read(); far, near = set(), set()
    for l in subprocess.run(['netstat', '-ano'], capture_output=True, text=True).stdout.split('\n'):
        w = l.split()
        if len(w) < 4 or w[-1] != pid: continue
        host = lambda a: a.rsplit(':', 1)[0]
        if w[0] == 'TCP' and w[3] != 'LISTENING': far.add(host(w[2]))
        else: near.add(host(w[1]))
    return far, near
HERE = {'127.0.0.1', '[::1]'}

def check_net(g):
    tried = re.findall(r'^\[net\] tried (.*): (.*)$', g.do('net'), re.M); print('  ', tried); assert len(tried) >= 11 and all(r == 'refused' for _, r in tried), 'NOT every way is closed; nothing is switched on'
    save = g.folder + '/save/'; far, near = sockets(g)
    for name, text in (('crowd_control', 'papercuttest'), ('crowd_kick', 'papercuttest'), ('crowd_rumble', 'https://rumble.com/-livestream-api/get-data?key=papercuttest'), ('crowd_pomf', 'papercuttest'), ('crowd_ssn', 'papercuttest'),
                       ('crowd_youtube', '@papercuttest'), ('crowd_youtube_key', 'papercuttest')): open(save + name + '.txt', 'w').write(text + '\n')
    n = len(g.log()); g.free(); refused = {}
    def look(name, *steps, turns=6):
        at = len(g.log()); g.do(*steps)
        for _ in range(turns): g.do('wait 20', 'nap 250'); a, b = sockets(g); far.update(a); near.update(b)
        refused[name] = sorted(set(re.findall(r'^\[net\] refused (.*)$', g.log()[at:], re.M)))
    for site in ('twitch', 'kick', 'rumble', 'pomf', 'ssn', 'youtube'): look(site, 'set crowd_control.from ' + site, 'set crowd_control.on on'); g.do('set crowd_control.on off')
    look('network of the house', 'set online.lan_show on', 'set online.direct all', 'messages 0', 'set online.open on'); g.pick('Look for rooms'); look('list of rooms')
    for _ in range(6): g.do('press b', 'wait 30')
    g.do('messages 0', 'set online.open on'); g.pick('Host a room for friends')
    for _ in range(4):
        rows = g.page()[1]
        if any(r.strip() == 'No' for r in rows): g.pick(re.compile('^No'))
        g.do('type Test', 'wait 20')
    look('online room', turns=8); look('notes and goal', 'set online.notes on', 'set online.echoes on', 'set online.goal on'); g.do('set obs_overlay.other_devices on', 'set obs_overlay.on on'); look('overlay for others')
    g.do('set all off', 'messages 1'); print('   refused:', refused); print('   far ends', far, 'near ends', near)
    asked = [k for k in refused if k not in ('overlay for others', 'notes and goal', 'list of rooms', 'network of the house')]
    g.expect('NET', all(refused[k] for k in asked) and far <= HERE and near <= HERE and '[tools] Twitch: papercuttest, reading' not in g.log()[n:], 'refused %s; connected to %s, waiting on %s' % (refused, sorted(far), sorted(near)))
