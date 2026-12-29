"""Every option on at once with a piece of play, then every option off. The script log has to stay clean."""
import re
# What only opens a page, a window or a folder, asks for a controller, or listens for other computers: these have checks of their own.
SKIP = ['linked_cartridge.link', 'linked_cartridge.forget', 'soundtrack.open_folder', 'archipelago.open', 'online.open', 'online.lan_show',
        'online.direct', 'obs_overlay.other_devices', 'controllers.set_up', 'controllers.controller', 'stick_cal.measure', 'touch.move', 'controls_list.show',
        'challenge_seals.show', 'levels.open', 'lottery_editor.open', 'memory_watch.open', 'randomizer.open', 'save_states.open', 'trick_practice.open',
        'your_challenges.open', 'enemy_maker.open', 'developer_tools.open', 'save_states.named', 'crowd_control.chat', 'crowd_control.on', 'bindings', 'bindings_second', 'bindings_pad', 'rogueport_start.start']
FAULT = re.compile(r'^\[(?:script|feature)\] .*(?:needs|has to|no text|no option|no such|not compile|No matching|Exception|exception|waits|can.t|error).*$', re.M)

def faults(log): return [f for f in FAULT.findall(log) if 'kinds.' not in f]

def play(g, name):
    """A walk, the pause menu, a door, a battle."""
    g.free(); g.do('stick 100 0 40', 'press a', 'wait 60', 'stick -100 0 40', 'press b', 'wait 30', 'picture %s_field' % name)
    g.do('press start', 'wait 90', 'picture %s_menu' % name, 'press r', 'wait 60', 'press r', 'wait 60', 'press r', 'wait 60', 'press b', 'wait 60'); g.free()
    log = g.fight(BATTLE)
    g.do('warp gor_00', 'wait 60'); g.until(lambda s: s.get('state') == 'free' and s['map'] == 'gor_00', 'press a\nwait 20', 200)
    g.do('wait 60', 'picture %s_gor_00' % name, 'warp gor_01', 'wait 60'); g.until(lambda s: s.get('state') == 'free' and s['map'] == 'gor_01', 'press a\nwait 20', 200)
    return log
QUICK = True  # the picture before was taken
BATTLE = 'hei_13_02_off_1'

def check_all_on_and_off(g):
    g.free(); before = len(g.log())
    if not QUICK: play(g, 'before')
    g.do('set all on ' + ' '.join('-' + k for k in SKIP)); g.do('wait 60'); play(g, 'on')
    g.expect('ALL_ON', not faults(g.log()[before:]), 'every option on, a walk, a menu, a battle, two maps; faults: %s' % faults(g.log()[before:])[:5])
    g.do('set all off'); g.do('wait 60'); play(g, 'off')
    g.expect('ALL_OFF', not faults(g.log()), 'every option off again; faults: %s' % faults(g.log())[:5])
