#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""Run against a native MAME executable; all game/config outputs are isolated.

Example (also works with Windows Python and Windows paths):
  python analog-aim.py --exe /path/to/commando --rompath /path/to/roms --output /tmp/aim-check
Add --baseline /path/to/old/commando to compare the original eight-way behavior.
"""
import argparse
import concurrent.futures
import hashlib
import json
import math
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET


def run_case(exe, rompath, output, directions, slots, scenario='sweep', sprites=False):
    directory = output / (f'{directions}-{slots}' if scenario == 'sweep' else f'{scenario}-{directions}')
    directory.mkdir(parents=True, exist_ok=True)
    (directory / 'cfg').mkdir(exist_ok=True)
    (directory / 'case.txt').write_text(f'{directions}\n{slots}\n{scenario}\n')
    mode = {8: 0, 12: 2, 16: 4}[directions]
    analog_movement = scenario.startswith('analog-movement')
    mixed_aim = 'strafe' in scenario or 'digital-aim' in scenario
    if 'strafe' in scenario:
        mode = 4
    elif 'digital-aim' in scenario:
        mode = 0
    ports = (f'<port tag=":DUAL_STICK" type="CONFIG" mask="1" defvalue="0" value="{0 if analog_movement and not mixed_aim else 1}" />'
             f'<port tag=":DUAL_STICK" type="CONFIG" mask="6" defvalue="0" value="{mode}" />'
             f'<port tag=":ENHANCEMENTS" type="CONFIG" mask="2" defvalue="0" value="{2 if slots == 10 else 0}" />')
    if analog_movement:
        ports += f'<port tag=":DUAL_STICK" type="CONFIG" mask="24" defvalue="0" value="{8 if directions == 12 else 16}" />'
    if scenario.endswith('-flipped'):
        ports += '<port tag=":DSW2" type="DIPSWITCH" mask="32" defvalue="0" value="32" />'
    (directory / 'cfg/commando.cfg').write_text(
        f'<mameconfig version="10"><system name="commando"><input>{ports}</input></system></mameconfig>')
    command = [str(exe), 'commando', '-noreadconfig', '-rompath', str(rompath),
               '-cfg_directory', 'cfg', '-snapshot_directory', 'snap',
               '-autoboot_script', str(Path(__file__).with_suffix('.lua').resolve()),
               '-video', 'none', '-sound', 'none', '-nojoystick', '-nothrottle', '-skip_gameinfo', '-seconds_to_run', '130']
    result = subprocess.run(command, cwd=directory, capture_output=True, timeout=150)
    (directory / 'run.log').write_bytes(result.stdout + result.stderr)
    assert result.returncode == 0, (directory, result.returncode, result.stderr)
    assert b'[LUA ERROR]' not in result.stdout + result.stderr, (directory, 'Lua callback failed; see run.log')
    lines = (directory / 'shots.tsv').read_text().splitlines()
    if analog_movement:
        assert {'PASS analog-movement', 'SAVED', 'LOAD_OK'}.issubset(lines), (directory, lines[-20:])
        vectors, poses, positions = {}, set(), {}
        for line in lines:
            fields = line.split('\t')
            if fields[0] == 'MOVE' and fields[2] == 'move' and (int(fields[1]) - 40) % 24 >= 8:
                sector = int(fields[3])
                theta = sector * 2 * math.pi / directions
                expected = (round(round(1332 * math.sin(theta)) * 294 / 1332), round(round(1332 * math.cos(theta)) * 256 / 1332))
                actual = tuple(map(int, fields[4:6]))
                assert actual == expected, (directory, sector, actual, expected)
                vectors[sector] = actual
            elif fields[0] == 'MOVE_POSE':
                poses.add(int(fields[1]))
            elif fields[0] == 'POSITION':
                positions[int(fields[1])] = tuple(map(int, fields[2:4]))
        assert len(vectors) == len(set(vectors.values())) == len(poses) == directions, (directory, vectors, poses)
        assert len(positions) == directions and all(x or y for x, y in positions.values()), (directory, positions)
        for sector, position in positions.items():
            assert position == tuple(5 * v for v in vectors[sector]), (directory, sector, position, vectors[sector])
        if mixed_aim:
            assert any(line.startswith('SHOT\t') for line in lines), (directory, 'No shots while strafing')
        return {'directions': directions, 'flipped': scenario.endswith('-flipped'), 'vectors': vectors,
                'full_body_poses': len(poses), 'position_checks': len(positions), 'save_load': True, 'bounds': True,
                'aim': '8' if 'digital-aim' in scenario else '16' if 'strafe' in scenario else 'off'}
    if scenario in ('movement', 'movement-flipped'):
        assert 'PASS movement' in lines and 'WALK_POSE' in lines, (directory, lines[-20:])
        frames, positions = next(map(int, line.split('\t')[1:]) for line in lines if line.startswith('WALK\t'))
        return {'flipped': scenario == 'movement-flipped', 'walking_frames': frames, 'positions': positions}
    if scenario == 'boundaries':
        assert 'PASS boundaries' in lines, (directory, lines[-20:])
        shots = [line.split('\t') for line in lines if line.startswith('SHOT\t')]
        tested = set()
        for shot in shots:
            age, phase, sector = int(shot[2]), shot[3], int(shot[4])
            assert phase != 'edge_neutral', (directory, 'deadzone edge fired')
            if phase == 'boundary' and (age - 40) % 24 >= 8:
                theta = sector * 2 * math.pi / directions
                assert (int(shot[7]), int(shot[8])) == (round(1332 * math.sin(theta)), round(1332 * math.cos(theta))), shot
                tested.add((age - 40) // 24)
            if phase == 'disconnected' and age - 40 - directions * 2 * 24 > 80:
                raise AssertionError((directory, 'kept firing without a controller', shot))
        assert len(tested) == directions * 2, (directory, tested)
        assert any(s[3] == 'edge_active' for s in shots), (directory, 'outside deadzone did not fire')
        return {'directions': directions, 'boundaries_checked': len(tested), 'deadzone_edges': True, 'disconnected': True}
    if scenario == 'lifecycle':
        assert {'PASS lifecycle', 'SAVED', 'LOAD_OK', 'FLIGHT_OK', 'AIR_OK'}.issubset(lines), (directory, lines[-20:])
        shots = [line.split('\t') for line in lines if line.startswith('SHOT\t')]
        expected = {'save16': (1231, 510), 'switch12': (-1154, -666), 'restart16': (1332, 0)}
        for phase, vector in expected.items():
            phase_shots = [s for s in shots if s[3] == phase and int(s[2]) >= {'save16': 48, 'switch12': 128, 'restart16': 278}[phase]]
            assert phase_shots and all((int(s[7]), int(s[8])) == vector for s in phase_shots), (phase, phase_shots)
        assert not any(s[3] == 'disabled' for s in shots), 'Dual Stick Off still fired from analog input'
        assert any(s[3] == 'disabled_manual' for s in shots), 'Manual fire failed with Dual Stick Off'
        return {'scenario': scenario, 'save_load': True, 'mode_changes': True, 'flight_preserved': True, 'air_support': True}
    assert f'PASS\t{directions}\t{slots}' in lines, (directory, lines[-10:])
    assert f'CAPACITY\t{slots}' in lines, (directory, 'test did not exhaust the bullet pool')
    shots = [line.split('\t') for line in lines if line.startswith('SHOT\t')]
    assert shots, (directory, 'no bullets observed')
    if sprites and directions != 8:
        poses = {tuple(map(int, line.split('\t')[1:])) for line in lines if line.startswith('POSE\t')}
        assert poses == {(i, (0 if directions == 12 else 12) + i) for i in range(directions)}, (directory, poses)
    vectors = {}
    for shot in shots:
        age, phase, sector = int(shot[2]), shot[3], int(shot[4])
        if phase == 'sweep' and (age - 40) % 32 >= 8:
            actual = (int(shot[7]), int(shot[8]))
            vectors.setdefault(sector, set()).add(actual)
            if directions != 8:
                theta = sector * 2 * math.pi / directions
                expected = (round(1332 * math.sin(theta)), round(1332 * math.cos(theta)))
                assert actual == expected, (directory, sector, actual, expected)
        assert phase != 'drift', (directory, 'neutral-zone drift fired', shot)
    assert set(vectors) == set(range(directions)), (directory, sorted(vectors))
    assert len({v for group in vectors.values() for v in group}) == directions, (directory, vectors)
    assert any(s[3] == 'manual' for s in shots), (directory, 'manual fire failed')
    # With a full pool, the unfinished burst may wait for earlier bullets to expire.
    assert sum(s[3] == 'centered' for s in shots) <= 3, (directory, 'new bursts after centering')
    pulse = [s for s in shots if s[3] in ('pulse', 'pulse_release')]
    assert len(pulse) == 3, (directory, 'one aim pulse must fire three rounds', pulse)
    assert [int(s[1]) - int(pulse[0][1]) for s in pulse] == [0, 3, 6], (directory, pulse)
    return {'directions': directions, 'slots': slots, 'shots': len(shots),
            'vectors': {str(k): sorted(v) for k, v in vectors.items()}, 'pulse_rounds': 3}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--rompath', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--sprites', action='store_true', help='Require a matching player sprite in every analog sector')
    args = parser.parse_args()
    exe, rompath, output = args.exe.resolve(), args.rompath.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    xml = subprocess.run([str(exe), '-noreadconfig', 'commando', '-listxml'], capture_output=True, timeout=30)
    assert xml.returncode == 0, xml.stderr
    machine = ET.fromstring(xml.stdout).find("machine[@name='commando']")
    setting = next(c for c in machine.findall('configuration') if c.attrib['name'] == 'Aim Directions (P1)')
    assert {(s.attrib['name'], s.attrib['value']) for s in setting.findall('confsetting')} == {('8', '0'), ('12', '2'), ('16', '4')}
    assert next(s for s in setting.findall('confsetting') if s.attrib.get('default') == 'yes').attrib['name'] == '8'
    movement_setting = next(c for c in machine.findall('configuration') if c.attrib['name'] == 'Movement Directions (P1)')
    assert {(s.attrib['name'], s.attrib['value']) for s in movement_setting.findall('confsetting')} == {('8', '0'), ('12', '8'), ('16', '16')}
    cases = [(n, slots) for n in (8, 12, 16) for slots in (6, 10)]
    report = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        futures = [pool.submit(run_case, exe, rompath, output, n, slots, sprites=args.sprites) for n, slots in cases]
        for future in futures:
            item = future.result(); report.append(item)
            print(f'{exe.name}: {item["directions"]} directions, {item["slots"]} slots passed', flush=True)
    if args.baseline:
        for slots in (6, 10):
            baseline_output = output / 'baseline'
            run_case(args.baseline.resolve(), rompath, baseline_output, 8, slots)
            before, after = baseline_output / f'8-{slots}', output / f'8-{slots}'
            assert (before / 'shots.tsv').read_bytes() == (after / 'shots.tsv').read_bytes(), (slots, '8-way trace changed')
            for image in (before / 'snap').glob('*.png'):
                assert image.read_bytes() == (after / 'snap' / image.name).read_bytes(), (slots, image.name)
        print('8-way projectile traces and snapshots match baseline', flush=True)
    lifecycle = run_case(exe, rompath, output, 16, 10, 'lifecycle')
    print('Save/load, live mode changes, in-flight trajectories, manual fire and Air Support passed', flush=True)
    boundaries = [run_case(exe, rompath, output, n, 10, 'boundaries') for n in (12, 16)]
    print('Sector boundaries, wraparound, deadzone edges and controller removal passed', flush=True)
    movement = []
    if args.sprites:
        movement = [run_case(exe, rompath, output, 16, 10, scenario) for scenario in ('movement', 'movement-flipped')]
        print('Walking while aiming, normal and flipped screens passed', flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        futures = [pool.submit(run_case, exe, rompath, output, n, 10, scenario)
                   for n in (12, 16) for scenario in ('analog-movement', 'analog-movement-flipped',
                                                     'analog-movement-strafe', 'analog-movement-digital-aim')]
        analog_movement = [future.result() for future in futures]
    print('12/16-way movement vectors, full-body poses, bounds and moving save/load passed in both orientations', flush=True)
    (output / 'validation.json').write_text(json.dumps({'exe': str(exe),
        'sha256': hashlib.sha256(exe.read_bytes()).hexdigest(), 'cases': report,
        'baseline_match': bool(args.baseline), 'directional_sprites': args.sprites,
        'lifecycle': lifecycle, 'boundaries': boundaries, 'movement': movement,
        'analog_movement': analog_movement}, indent=2) + '\n')


if __name__ == '__main__':
    main()
