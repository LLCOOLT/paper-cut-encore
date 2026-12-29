"""Live checks of options: battle comfort, remix codes, controllers, haptics, free camera, touch options."""
import re
from checks_tools import closed

FAULT = re.compile(r'^\[(?:script|feature)\] .*(?:not compile|No matching|Exception|exception|no text|no option|waits).*$', re.M)

def get_opt(g, key):
    m = re.search(r'get \S+ (-?\d+)', g.do('get ' + key))
    return int(m.group(1)) if m else None

def check_f5_options(g):
    g.free()
    before = len(g.log())
    toggles = [
        'audience_requests.requests', 'easy_first_strike.wider',
        'battle_comfort.no_hazards', 'battle_comfort.no_throws', 'battle_comfort.auto_win',
        'spring_jump.standing_only', 'smart_enemies.choose', 'sound_gallery.tracks',
        'remix.fights', 'remix.traits', 'remix.bosses', 'remix.notes',
    ]
    vals_on = {}
    for k in toggles:
        g.set(k, 'on')
        vals_on[k] = get_opt(g, k)
    g.do('wait 15')
    # Test Remix shareable code copy/round-trip
    g.do('clip none', 'button remix.copy_code', 'wait 20')
    code = re.findall(r'\[check\] clip (.*)', g.do('clip'))
    for k in toggles:
        g.set(k, 'off')
    g.do('wait 15')
    faults = FAULT.findall(g.log()[before:])
    g.expect('F5_MORE', all(v == 1 for v in vals_on.values()) and not faults, 'vals=%s faults=%s' % (vals_on, faults[:3]))
    g.expect('S035_CODE', any('PCERMX1:' in c for c in code), 'remix copied code=%r' % code[:1])

def check_f8_options(g):
    g.free()
    before = len(g.log())
    for k, v in [
        ('button_prompts.show', 'on'),
        ('controller_light.show', 'on'),
        ('controller_light.red', 10),
        ('controller_light.green', 15),
        ('controller_light.blue', 20),
        ('controllers.rumble', 'on'),
        ('controllers.rumble_strength', 80),
        ('haptics.commands', 'on'),
        ('haptics.strength', 75),
        ('free_camera.on', 'on'),
        ('free_camera.mouse', 'on'),
        ('free_camera.mouse_speed', 120),
        ('free_camera.mouse_invert', 'on'),
        ('touch.show', 'on'),
        ('touch.opacity', 60),
        ('touch.size', 110),
        ('touch.auto_run', 'on'),
        ('touch.stick_fixed', 'on'),
        ('touch.tap_a', 'on'),
        ('touch.dpad', 'on'),
        ('music_comfort.map', 'on'),
    ]:
        g.set(k, v)
    g.do('wait 20')
    # Verify a few readbacks
    ok = (get_opt(g, 'controller_light.blue') == 20 and
          get_opt(g, 'haptics.strength') == 75 and
          get_opt(g, 'free_camera.on') == 1 and
          get_opt(g, 'touch.show') == 1 and
          get_opt(g, 'music_comfort.map') == 1)
    g.do('set all off', 'wait 15')
    faults = FAULT.findall(g.log()[before:])
    g.expect('F8_MORE', ok and not faults, 'ok=%s faults=%s' % (ok, faults[:3]))
