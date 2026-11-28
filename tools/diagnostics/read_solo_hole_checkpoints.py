"""Recover event records from the private Course 1 Hole 1-to-2 Snes9x trace."""

import argparse
from collections import Counter
from hashlib import sha256
import json
import mmap
from pathlib import Path
from struct import Struct


WRAM_SIZE = 0x20000
SRAM_SIZE = 0x2000
SNAPSHOT_SIZE = WRAM_SIZE + SRAM_SIZE
RECORD = Struct('<8I')
EVENTS = {
    0x00F48C: 'HoleCompleted',
    0x03D4F6: 'TallyEntered',
    0x03D50A: 'ScoreCommitted',
    0x03CF26: 'ScorecardTotalComputed',
    0x03D49D: 'AcknowledgementAccepted',
    0x00F4FA: 'ProgressionCommitted',
    0x00F256: 'LoaderEntered',
    0x00C168: 'MapSelected',
    0x01A619: 'AimingEntered',
    0x01A680: 'NextHoleReady',
}


def word(memory, address):
    return memory[address] | (memory[address + 1] << 8)


def fixed_position(memory, pairs, player_offset=0):
    return [word(memory, low + player_offset) | word(memory, high + player_offset) << 16
            for low, high in pairs]


def wram_offset(address):
    if 0x7E0000 <= address <= 0x7FFFFF:
        return address - 0x7E0000
    bank, offset = address >> 16, address & 0xFFFF
    if not bank & 0x40 and offset < 0x2000:
        return offset
    return None


def event_record(memory, frame, pc, ordinal, rng_calls):
    player_offset = word(memory, 0x1803)
    return {
        'frame': frame,
        'pc': f'{pc:06X}',
        'trace_ordinal': ordinal,
        'course': word(memory, 0x6A5A),
        'hole': word(memory, 0x6A5E),
        'hole_word_offset': word(memory, 0x6A60),
        'map': word(memory, 0xABB2),
        'multiplayer': word(memory, 0x17FF),
        'extra': word(memory, 0xEAB9),
        'score_hole_1': word(memory, 0xD80A),
        'scorecard_total': word(memory, 0xD7E0),
        'stroke_counter': word(memory, 0xD82A),
        'rng_words': [word(memory, address) for address in (0x79, 0x7B)],
        'rng_calls': dict(rng_calls),
        'player_word_offset': player_offset,
        'live_position_16_16': fixed_position(memory, ((0xD9F0, 0xD9F2), (0xD9F4, 0xD9F6),
                                                      (0xD9F8, 0xD9FA))),
        'stored_position_16_16': fixed_position(memory, ((0xD8AA, 0xD8AE), (0xD8B2, 0xD8B6),
                                                        (0xD8BA, 0xD8BE)), player_offset),
        'object_registry': [[word(memory, base + byte_offset)
                             for base in (0xB4B8, 0xB4F8, 0xB538, 0xB578)]
                            for byte_offset in range(0, 0x40, 2)],
        'aim': word(memory, 0xD9B4),
        'aiming_start_delay': word(memory, 0x6B38),
        'loft': word(memory, 0xD9B6),
        'spin': [word(memory, address) for address in (0xD9B8, 0xD9BA)],
        'ability': word(memory, 0xD9C4),
        'sram_sha256': sha256(memory[WRAM_SIZE:]).hexdigest(),
    }


def summarize(trace, snapshots):
    if len(snapshots) != 2 * SNAPSHOT_SIZE:
        raise ValueError('expected two complete WRAM + SRAM boundary snapshots')
    if len(trace) % RECORD.size:
        raise ValueError('trace ends with a partial record')
    memory = bytearray(snapshots[:SNAPSHOT_SIZE])
    events = {}
    rng_calls = Counter()
    score_stores = []
    sram_writes = []
    sram_reads = 0
    previous_pc = 0

    for ordinal, record in enumerate(RECORD.iter_unpack(trace)):
        kind, frame, address, width, value, writer, dma, sram_tag = record
        if kind == ord('I'):
            pc = address & 0x7FFFFF
            if pc == 0x0087DD:
                rng_calls[f'{previous_pc:06X}'] += 1
            event = EVENTS.get(pc)
            if event and event not in events:
                events[event] = event_record(memory, frame, address, ordinal, rng_calls)
            previous_pc = address
            continue
        if kind == ord('R'):
            sram_reads += bool(sram_tag)
            continue
        if kind != ord('W') or width not in (1, 2):
            raise ValueError(f'invalid trace access at record {ordinal}')

        if sram_tag:
            offset = sram_tag - 1
            for byte_index in range(width):
                byte_offset = (offset + byte_index) % SRAM_SIZE
                index = WRAM_SIZE + byte_offset
                new = (value >> (8 * byte_index)) & 0xFF
                sram_writes.append({'frame': frame, 'pc': f'{writer:06X}',
                                    'address': f'{address:06X}', 'offset': byte_offset,
                                    'before': memory[index], 'after': new, 'dma': bool(dma)})
                memory[index] = new
            continue
        offset = wram_offset(address)
        if offset is not None:
            if (writer & 0x7FFFFF, offset, width) == (0x03D507, 0xD80A, 2):
                score_stores.append({'frame': frame, 'before': word(memory, offset), 'after': value})
            memory[offset:offset + width] = value.to_bytes(width, 'little')

    if list(events) != list(EVENTS.values()):
        raise ValueError(f'transition events missing or out of order: {list(events)}')
    if memory != snapshots[SNAPSHOT_SIZE:]:
        raise ValueError('replayed memory differs from the NextHoleReady snapshot')
    ready = events['NextHoleReady']
    tally = events['TallyEntered']['stroke_counter']
    score = tally if tally == 99 else tally - 1
    if (not score_stores or any(store['after'] != score for store in score_stores) or
            ready['score_hole_1'] != score or ready['scorecard_total'] != score or
            (ready['course'], ready['hole'], ready['hole_word_offset'], ready['map']) != (0, 1, 2, 1) or
            (ready['multiplayer'], ready['extra'], ready['player_word_offset']) != (0, 0, 0) or
            (ready['stroke_counter'], ready['aiming_start_delay']) != (2, 0)):
        raise ValueError('score or progression invariant failed')
    return {'schema': 1, 'events': events, 'score_stores': score_stores,
            'sram_reads': sram_reads, 'sram_writes': sram_writes}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    parser.add_argument('snapshots', type=Path)
    args = parser.parse_args()
    try:
        with args.trace.open('rb') as source:
            with mmap.mmap(source.fileno(), 0, access=mmap.ACCESS_READ) as data:
                result = summarize(data, args.snapshots.read_bytes())
    except (OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
