"""Reproduce the USA collision-plane loader and one-tick edge experiment."""

import argparse
import ctypes as c
import json
import os
from pathlib import Path
import re
import shutil
from struct import pack, unpack_from
import subprocess
import sys
import tempfile


TOOLS = Path(__file__).resolve().parents[1]
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
from inspect_course_planes import DISPATCH, EDGE, ELEVATION, PLANE_SIZE, SHAPE, WRAM_SIZE
from reference_capture import ROM_SHA256, digest, main as capture_reference


MAPS = {0: 'normal:1:1', 128: 'multi:1:1', 184: 'map:184', 255: 'map:255'}
PLANES = (SHAPE, ELEVATION, EDGE, DISPATCH)
MAP_TABLES = (0xA770, 0xAA70, 0xAD70, 0xB070, 0xB370, 0xC570)
MARKER = 0x0100
DONE = 0x8501
CODE = 0x10100  # WRAM offset for 7F:0100.
RESULTS = {'x_fraction': 0xD9F0, 'x_cell': 0xD9F2, 'y_fraction': 0xD9F4,
           'y_cell': 0xD9F6, 'vx': 0xD9D4, 'vy': 0xD9D6,
           'edge_direction': 0xD9E6, 'edge_response': 0xD9E8,
           'height_step': 0xDA4C, 'step_hits': 0xDA50, 'edge_hits': 0xDA52}


def word(ram, address):
    return unpack_from('<H', ram, address)[0]


def store(address, value):
    return b'\xa9' + pack('<H', value) + b'\x8d' + pack('<H', address)


def copy(source, destination):
    return b'\xad' + pack('<H', source) + b'\x8d' + pack('<H', destination)


def call(address):
    return b'\x22' + address.to_bytes(3, 'little')


FINISH = store(MARKER, DONE) + b'\x80\xfe'  # BRA to itself until the observer stops.


def snapshot(core):
    size = core.retro_serialize_size()
    buffer = c.create_string_buffer(size)
    if not core.retro_serialize(buffer, size):
        raise ValueError('reference snapshot failed')
    return buffer.raw


def reference_run(core, memory, state, program):
    edited = bytearray(state)
    offset = edited.index(b'\n') + 1
    found_registers = False
    while offset + 11 < len(edited):
        name = edited[offset:offset + 3]
        size = int(edited[offset + 4:offset + 10])
        offset += 11
        if name == b'REG' and size == 16:
            # PB, DB, P, A, D, S, X, Y, PC. Native 16-bit A/X/Y, IRQ masked.
            edited[offset:offset + size] = pack('>BB7H', 0x7F, 0x7E, 0x04,
                                               0, 0x1E00, 0x1FFF, 0, 0, 0x0100)
            found_registers = True
        if name == b'RAM' and found_registers and size == WRAM_SIZE:
            edited[offset + CODE:offset + CODE + len(program)] = program
            edited[offset + MARKER:offset + MARKER + 2] = b'\0\0'
            break
        offset += size
    else:
        raise ValueError('unexpected reference snapshot layout')
    buffer = c.create_string_buffer(bytes(edited), len(edited))
    if not core.retro_unserialize(buffer, len(buffer)):
        raise ValueError('reference snapshot restore failed')
    for _ in range(8):
        core.retro_run()
        ram = memory(2)
        if word(ram, MARKER) == DONE:
            return ram
    raise ValueError('reference trampoline did not return')


def edge_program(old, new, edit, flag):
    # Two positions on either side of one boundary, 1/256 cell from it.
    # The original height lookup populates both the saved and current samples.
    old_fractions = [0x8000, 0x8000]
    new_fractions = old_fractions.copy()
    velocity = [0, 0]
    axis = int(old[1] != new[1])
    increasing = new[axis] > old[axis]
    old_fractions[axis], new_fractions[axis] = (0xFF00, 0x0100) if increasing else (0x0100, 0xFF00)
    velocity[axis] = 0x0200 if increasing else 0xFE00
    program = b''.join(store(address, value) for address, value in zip(
        (0xD9F0, 0xD9F2, 0xD9F4, 0xD9F6, 0xD9D4, 0xD9D6, 0xD9D8,
         0x180B, 0xDA50, 0xDA52),
        (old_fractions[0], old[0], old_fractions[1], old[1], *velocity, 0, 0, 0, 0)))
    program += call(0x819479)
    program += b''.join(copy(src, dst) for src, dst in (
        (0xD9F0, 0xDA10), (0xD9F2, 0xDA12), (0xD9F4, 0xDA14), (0xD9F6, 0xDA16),
        (0xD9FC, 0xDA1C), (0xD9FE, 0xDA1E), (0xDA00, 0xDA20), (0xDA02, 0xDA22),
        (0xDA04, 0xDA24), (0xDA06, 0xDA26), (0xDA08, 0xDA28), (0xDA0A, 0xDA2A),
        (0xDA06, 0xD9F8), (0xDA08, 0xD9FA)))
    for address, value in zip((0xD9F0, 0xD9F2, 0xD9F4, 0xD9F6),
                              (new_fractions[0], new[0], new_fractions[1], new[1])):
        program += store(address, value)
    # SEP/REP for a one-byte write, then capture it before the stock roll path.
    program += b'\xe2\x20\xa9' + bytes([flag]) + b'\x8d' + pack('<H', edit) + b'\xc2\x20'
    return program + call(0x819479) + copy(edit, MARKER + 2) + call(0x8180F0) + FINISH


def compare_bytes(a, b, start, end, label):
    for offset in range(start, end):
        if a[offset] != b[offset]:
            raise ValueError(f'{label} first difference at $7E:{offset:04X}: '
                             f'{a[offset]:02X} vs {b[offset]:02X}')


def check_planes(a, b, label):
    if len(a) != WRAM_SIZE or len(b) != WRAM_SIZE:
        raise ValueError(f'{label} lacks a complete WRAM capture')
    for base in PLANES:
        compare_bytes(a, b, base, base + PLANE_SIZE, label)
    compare_bytes(a, b, 0x8B90, 0x8BB0, label)


def capture_stock(exe, rom, out, map_id, selector):
    scenario = out / f'map-{map_id}.json'
    scenario.write_text(json.dumps({'frames': 600, 'dev_hole': selector, 'screenshot': None,
                                    'checks': [{'label': 'Map index', 'frame': 599,
                                                'offset': '0xabb2', 'equals': map_id}]}), encoding='utf-8')
    command = [sys.executable, '-B', str(TOOLS / 'run_game_scenario.py'), str(scenario),
               '--exe', str(exe), '--rom', str(rom), '--fallback']
    run = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, check=True, timeout=150)
    folder = Path(run.stdout.splitlines()[0])
    return (folder / 'frames/frame_000599_wram.bin').read_bytes(), str(folder / 'result.json')


def capture_probe(exe, rom, folder, program):
    folder.mkdir()
    saves = folder / 'saves'
    saves.mkdir()
    (saves / 'save.srm').write_bytes(bytes(8192))
    (folder / 'config.ini').write_text('[General]\nAutosave = 0\nDisableFrameDelay = 1\n'
        '[Controller]\nSourceP1 = 0\nSourceP2 = 0\n'
        '[GamepadMap]\nEnableGamepad1 = false\nEnableGamepad2 = false\n', encoding='ascii')
    local_exe = folder / exe.name
    shutil.copy2(exe, local_exe)
    for dll in exe.parent.glob('*.dll'):
        shutil.copy2(dll, folder)
    payload = folder / 'probe.payload.bin'
    payload.write_bytes(program)
    env = {key: value for key, value in os.environ.items()
           if not key.upper().startswith(('SNESRECOMP_', 'KDC_', 'SDL_', 'LNG_'))}
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', SNESRECOMP_RUN_FRAMES='600',
               SNESRECOMP_LLE_BOUNCE='0', GH85_PLANE_PROBE=str(payload))
    command = [str(local_exe), '--no-launcher', '--rom', str(rom), '--dev-hole', MAPS[0]]
    with (folder / 'host.log').open('wb') as log:
        subprocess.run(command, cwd=folder, env=env, stdout=log, stderr=log, check=True, timeout=120)
    return (folder / 'plane-probe.wram.bin').read_bytes()


def check_consumer(folder, index, raw_byte, expected_mask):
    trace = (folder / 'host.log').read_text(encoding='utf-8', errors='replace')
    reads = re.findall(r'edge read 81:92B0 X=([0-9A-F]+) Y=([0-9A-F]+) A=([0-9A-F]+) '
                       r'byte=([0-9A-F]+)', trace)
    masks = re.findall(r'edge mask 81:92B6 A=([0-9A-F]+)', trace)
    if len(reads) != 1 or len(masks) != 1:
        raise ValueError(f'{folder.name} expected one edge read and one mask result')
    selector, cell, a, value = (int(field, 16) for field in reads[0])
    masked = int(masks[0], 16)
    if (cell, value, masked) != (index, raw_byte, expected_mask):
        raise ValueError(f'{folder.name} unexpected edge consumer trace')
    return {'selector': selector, 'cell': cell, 'table_word': a, 'raw_byte': value, 'masked': masked}


def experiment(core, memory, rom, out, stock, probe):
    boot = snapshot(core)
    manifest = {'rom_sha256': ROM_SHA256, 'stock_exe_sha256': digest(stock),
                'probe_exe_sha256': digest(probe), 'maps': {}, 'edges': {}}
    for map_id, selector in MAPS.items():
        # The scratch loop runs across frame boundaries. Disable guest NMI
        # before calling the unchanged loader from the restored boot state.
        code = bytes.fromhex('e220a9008f004200c220')
        code += b''.join(store(0xABB2 + i * 2, map_id * (i + 1)) for i in range(3))
        reference = reference_run(core, memory, boot, code + call(0x82B1CA) + FINISH)
        if map_id == 0:
            loaded = snapshot(core)
            map_zero = reference
        (out / f'reference-{map_id}.wram.bin').write_bytes(reference)
        host, result_path = capture_stock(stock, rom, out, map_id, selector)
        check_planes(host, reference, f'map {map_id} host/reference')
        manifest['maps'][map_id] = {'selector': selector, 'host_result': result_path,
                                    'width': word(reference, 0x8B92), 'height': word(reference, 0x8B94)}
        print(f'Map {map_id} matches in all four planes and the header', flush=True)
    check_planes((out / 'reference-184.wram.bin').read_bytes(),
                 (out / 'reference-255.wram.bin').read_bytes(), 'raw slots 184/255')
    rom_bytes = rom.read_bytes()
    for table in MAP_TABLES:
        start = 8 * 0x8000 + (table & 0x7FFF)
        if rom_bytes[start + 184*3:start + 185*3] != rom_bytes[start + 255*3:start + 256*3]:
            raise ValueError(f'raw records differ in table $88:{table:04X}')
    manifest['alias_184_255'] = 'header, four plane and A3B2 pointers equal'

    width = word(map_zero, 0x8B92)
    for direction, old, new, mask, opposite in (
        ('plus-x', (6, 2), (7, 2), 2, 8), ('minus-x', (7, 2), (6, 2), 8, 2),
        ('plus-y', (7, 2), (7, 3), 4, 1), ('minus-y', (7, 3), (7, 2), 1, 4),
    ):
        a, b = (row * width + col for col, row in (old, new))
        if (map_zero[SHAPE + a] != 1 or map_zero[SHAPE + b] != 1 or
                map_zero[ELEVATION + a] != map_zero[ELEVATION + b] or
                any(map_zero[base + index] for base in (EDGE, DISPATCH) for index in (a, b))):
            raise ValueError(f'{direction} baseline cells do not have the expected flat geometry')
        for label, edit, flag in (('stock', a, 0), ('matching', a, mask), ('opposite', a, opposite),
                                  ('upper', a, 0x80), ('destination', b, mask)):
            case = f'{direction}-{label}'
            folder = out / case
            program = edge_program(old, new, EDGE + edit, flag)
            reference = reference_run(core, memory, loaded, program)
            host = capture_probe(probe, rom, folder, program)
            (folder / 'reference.wram.bin').write_bytes(reference)
            edited = bytearray(map_zero)
            edited[EDGE + edit] = flag
            check_planes(host, edited, case)
            check_planes(reference, edited, case)
            compare_bytes(host, reference, MARKER + 2, MARKER + 4, case)
            if reference[MARKER + 2] != flag:
                raise ValueError(f'{case} edited byte was overwritten before the consumer')
            for address in RESULTS.values():
                compare_bytes(host, reference, address, address + 2, case)
            contact = label == 'matching'
            consumer = check_consumer(folder, a, flag if edit == a else 0, mask if contact else 0)
            result = {name: word(reference, address) for name, address in RESULTS.items()}
            expected = old if contact else new
            if (result['edge_hits'] != int(contact) or result['step_hits'] or result['height_step'] or
                    (result['x_cell'], result['y_cell']) != expected or
                    (result['edge_direction'] != 0xFFFF) != contact):
                raise ValueError(f'{case} unexpected response {result}')
            manifest['edges'][case] = {'consumer': consumer, 'result': result}
            print(f'{case}: edge response count {result["edge_hits"]}, position {expected}', flush=True)
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rom', type=Path, default=ROOT / "Kirby's Dream Course (USA).sfc")
    parser.add_argument('--core', type=Path, default=ROOT / 'local/reference/snes9x_libretro.dll')
    parser.add_argument('--stock-exe', type=Path, required=True)
    parser.add_argument('--probe-exe', type=Path, required=True)
    args = parser.parse_args()
    rom = args.rom.resolve()
    if rom.stat().st_size != 0x100000 or digest(rom) != ROM_SHA256:
        parser.error('expected the verified 1 MiB USA ROM')
    out = Path(tempfile.mkdtemp(prefix='course-planes-', dir=ROOT / 'local'))
    print(out, flush=True)
    capture_reference(['--rom', str(rom), '--core', str(args.core.resolve()), '--frames', '260',
                       '--output', str(out / 'reference-boot.json')],
                      after_capture=lambda core, memory: experiment(core, memory, rom, out,
                          args.stock_exe.resolve(), args.probe_exe.resolve()))


if __name__ == '__main__':
    main()
