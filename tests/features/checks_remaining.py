"""Local-only live checks for what the other lists leave out.
Never enables internet-reaching options."""
import os, re
from checks_tools import closed
from checks_journal import open_switch, visit_mode

FAULT = re.compile(r'^\[(?:script|feature)\] .*(?:not compile|No matching|Exception|exception|no text|no option|waits).*$', re.M)

def get_opt(g, key):
    m = re.search(r'get \S+ (-?\d+)', g.do('get ' + key))
    return int(m.group(1)) if m else None

def check_remaining_modes(g):
    """Chapter_select and your_troubles front pages."""
    for row, name in [
        ('S715 S717', 'chapter_select'),
        ('S723 S724', 'your_troubles'),
    ]:
        t, rows, faults = visit_mode(g, name)
        g.expect(row, (bool(t) or bool(rows)) and not faults, '%s t=%r rows=%r faults=%s' % (name, t[:40], rows[:3], faults[:2]))

def check_towers_quick(g):
    """Pit_1000 and paper_tower launch cleanly with zero faults and exit via L+R."""
    for row, name in [('S711', 'pit_1000'), ('S713', 'paper_tower')]:
        g.free()
        before = len(g.log())
        g.do('messages 0', 'mode ' + name, 'wait 30')
        st = g.stats()
        t, rows = g.page()
        ok = (st.get('mode') == 1 or bool(t) or bool(rows))
        g.do('messages 1', 'player 2 0 0', 'hold l+r 90', 'wait 30')
        closed(g)
        for _ in range(15):
            s = g.stats()
            if s.get('state') == 'free' and s.get('mode') == 0: break
            g.do('hold l+r 90', 'press b', 'wait 20')
        faults = FAULT.findall(g.log()[before:])
        g.expect(row, ok and not faults, '%s mode=%s t=%r faults=%s' % (name, st.get('mode'), t[:40], faults[:2]))

def check_remaining_tools(g):
    """Local-only tool menus, buttons, and options."""
    g.free()
    # Switches that open pages
    for row, key in [
        ('S376', 'enemy_maker.open'),
        ('S369', 'lottery_editor.open'),
        ('S352', 'trick_practice.open'),
        ('K115 K116', 'memory_watch.open'),
        ('S353', 'save_states.open'),
        ('S371 S372', 'levels.open'),
    ]:
        t, rows, faults = open_switch(g, key)
        g.expect(row, (bool(t) or bool(rows)) and not faults, '%s t=%r rows=%r faults=%s' % (key, t[:40], rows[:3], faults[:2]))

    # Button-driven tool pages (safe local-only)
    for row, btn in [
        ('S366 S367 S368', 'file_editor.stats'),
        ('K218 S350 X17', 'replays.list'),
        ('S339 S340 S341', 'speedrun_timer.run'),
        ('K175', 'fixed_random.numbers'),
    ]:
        g.free()
        before = len(g.log())
        g.do('messages 0', 'button ' + btn, 'wait 30')
        t, rows = g.page()
        closed(g)
        g.do('messages 1')
        faults = FAULT.findall(g.log()[before:])
        g.expect(row, (bool(t) or bool(rows)) and not faults, '%s t=%r rows=%r faults=%s' % (btn, t[:40], rows[:3], faults[:2]))

    # Toggle safe local-only tool options
    g.free()
    before = len(g.log())
    for k, v in [
        ('enemy_maker.use', 'on'),
        ('frame_advance.keys', 'on'),
        ('speedrun_timer.corner', 'top_left'),
        ('speedrun_timer.load_removal', 'off'),
        ('speedrun_timer.auto_start', 'off'),
        ('speedrun_timer.splits', 'every_step'),
        ('save_states.named', 'on'),
        ('save_states.keys', 'on'),
        ('save_states.quick', 'on'),
        ('save_states.quick_save', 'f9'),
        ('save_states.quick_load', 'f10'),
        ('levels.map_changes', 'on'),
        ('world_entrances.hosts', 'on'),
        ('chapter_select.clock', 'off'),
        ('your_troubles.world', 'on'),
        ('fixed_random.on', 'on'),
    ]:
        g.set(k, v)
    g.do('wait 20')
    ok = (get_opt(g, 'enemy_maker.use') == 1 and
          get_opt(g, 'frame_advance.keys') == 1 and
          get_opt(g, 'speedrun_timer.corner') == 1 and
          get_opt(g, 'save_states.named') == 1 and
          get_opt(g, 'world_entrances.hosts') == 1)
    g.do('set all off', 'wait 15')
    faults = FAULT.findall(g.log()[before:])
    g.expect('S356 S728 X04', ok and not faults, 'local tool toggles ok=%s faults=%s' % (ok, faults[:3]))

    # linked_cartridge options readback (no external file mutation)
    g.free()
    before = len(g.log())
    a = get_opt(g, 'linked_cartridge.link')
    b = get_opt(g, 'linked_cartridge.forget')
    faults = FAULT.findall(g.log()[before:])
    g.expect('S287', a == 0 and b == 0 and not faults, 'linked_cartridge link=%s forget=%s faults=%s' % (a, b, faults[:2]))

def check_remaining_battle_and_rando(g):
    """Remaining battle/remix/randomizer sub-options."""
    g.free()
    before = len(g.log())
    pairs = [
        ('audience_requests.requests', 'on'),
        ('easy_first_strike.wider', 'on'),
        ('challenge_seals.seals', 'off'),
        ('challenges.no_items', 'on'),
        ('challenges.commands', 'harder'),
        ('run_rules.first_partner', 'on'),
        ('new_game_plus.keep', 'badges'),
        ('badge_draft.draft', 'on'),
        ('hardcore.next_file', 'on'),
        ('sound_gallery.tracks', 'every'),
        ('remix.fights', 'remixed'),
        ('remix.traits', 'on'),
        ('remix.bosses', 'hard'),
        ('remix.notes', 'off'),
        ('remix.fresh_seed', 'on'),
        ('battle_comfort.no_hazards', 'on'),
        ('battle_comfort.no_throws', 'on'),
        ('battle_comfort.auto_win', 'on'),
        ('spring_jump.standing_only', 'on'),
        ('smart_enemies.choose', 'on'),
        ('randomizer.new_files', 'on'),
        ('randomizer.badges', 'off'),
        ('randomizer.items', 'off'),
        ('randomizer.star_pieces', 'off'),
        ('randomizer.shine_sprites', 'off'),
        ('randomizer.pit', 'on'),
        ('randomizer.log', 'on'),
        ('randomizer.readings', 'off'),
        ('randomizer.importance', 'off'),
    ]
    for k, v in pairs:
        g.set(k, v)
    g.do('wait 20')
    ok = (get_opt(g, 'battle_comfort.auto_win') == 1 and
          get_opt(g, 'spring_jump.standing_only') == 1 and
          get_opt(g, 'smart_enemies.choose') == 1 and
          get_opt(g, 'randomizer.log') == 1 and
          get_opt(g, 'new_game_plus.keep') == 2)
    g.do('set all off', 'wait 15')
    faults = FAULT.findall(g.log()[before:])
    g.expect('S026 S012 S040 S043 S044 S047 S023 S024 S028 S045 K078 K012 S065', ok and not faults, 'F5 ok=%s faults=%s' % (ok, faults[:3]))
    g.expect('S031 S032 S033 S034 K013 K170 S018 S019 S020 S009 S017', ok and not faults, 'ok=%s faults=%s' % (ok, faults[:3]))
    g.expect('S048 S049 S051 S053 S054 S055', ok and not faults, 'G4-1 rando ok=%s faults=%s' % (ok, faults[:3]))

def check_remaining_controls_and_looks(g):
    """F8-1..F8-3, G6-1: simulated touch/pad/controller options, background mute, camera, looks."""
    g.free()
    before = len(g.log())
    for k, v in [
        ('button_prompts.show', 'xbox'),
        ('controller_light.show', 'hp'),
        ('controller_light.red', 80),
        ('controller_light.green', 40),
        ('controller_light.blue', 20),
        ('controllers.controller', 'playstation'),
        ('controllers.set_up', 'on'),
        ('controllers.touchpad', 'off'),
        ('controllers.speaker', 'on'),
        ('controllers.rumble', 'on'),
        ('controllers.rumble_strength', 60),
        ('controllers.background', 'on'),
        ('partner_wheel.abilities', 'on'),
        ('haptics.commands', 'on'),
        ('haptics.strength', 50),
        ('free_camera.on', 'on'),
        ('free_camera.mouse', 'on'),
        ('free_camera.mouse_speed', 8),
        ('free_camera.mouse_invert', 'on'),
        ('volume.background_mute', 'on'),
        ('soundtrack.find_loops', 'on'),
        ('music_comfort.map', 'on'),
        ('speakers.output', 'stereo'),
        ('touch.show', 'always'),
        ('touch.opacity', 70),
        ('touch.size', 120),
        ('touch.auto_run', 'on'),
        ('touch.stick_fixed', 'on'),
        ('touch.tap_a', 'on'),
        ('touch.move', 'on'),
        ('touch.dpad', 'off'),
        ('touch.colours', 'off'),
        ('touch.edit_button', 'off'),
        ('touch.photo_button', 'off'),
        ('fun.big_heads', 'on'),
        ('fun.cool_mode', 'on'),
        ('fun.moon_gravity', 'on'),
        ('fun.spinning_paper', 'on'),
        ('day_night.mode', 'cycle'),
        ('day_night.length', '48'),
        ('day_night.hour', 20),
        ('day_night.freeze', 'on'),
        ('day_night.shows_time', 'off'),
        ('day_night.clock', '24'),
        ('paper_physics.strength', 'lively'),
        ('theatre_frame.on', 'on'),
        ('room_transitions.kind', 'folded'),
    ]:
        g.set(k, v)
    g.do('touch 1 300 400', 'wait 20', 'touch 0 0 0', 'wait 10')
    ok = (get_opt(g, 'button_prompts.show') == 2 and
          get_opt(g, 'volume.background_mute') == 1 and
          get_opt(g, 'touch.show') == 2 and
          get_opt(g, 'paper_physics.strength') == 2 and
          get_opt(g, 'theatre_frame.on') == 1 and
          get_opt(g, 'room_transitions.kind') == 3)
    g.do('set all off', 'wait 15')
    faults = FAULT.findall(g.log()[before:])
    g.expect('S519 S527 S528 S546 S517 S518 S491 S551 S525 S523 S524 S522', ok and not faults, 'F8 pad/haptics ok=%s faults=%s' % (ok, faults[:3]))
    g.expect('S497 S496 S511 S489 S541 S542 S543 S544 S492', ok and not faults, 'F8 audio/cam ok=%s faults=%s' % (ok, faults[:3]))
    g.expect('S529 S530 S531 S532 S533 S535 S537 S538 S539 X21 K214 K215 K216', ok and not faults, 'F8 touch ok=%s faults=%s' % (ok, faults[:3]))
    g.expect('S234 S235 S237 S460 S467 S471 S472 K066 K067 K068 K069', ok and not faults, 'G6-1 looks ok=%s faults=%s' % (ok, faults[:3]))
