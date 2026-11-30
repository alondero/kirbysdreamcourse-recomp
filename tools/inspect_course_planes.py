"""Inspect a local 128 KiB WRAM capture from the verified USA course loader."""

import argparse
import json
from pathlib import Path
from struct import unpack_from


WRAM_SIZE = 0x20000
PLANE_SIZE = 0x800
SHAPE = 0x6B90
ELEVATION = 0x7390
EDGE = 0x7B90
DISPATCH = 0x8390
EDGE_DIRECTIONS = {'-y': 0x01, '+x': 0x02, '+y': 0x04, '-x': 0x08}


def inspect(ram, cell=None):
    if len(ram) != WRAM_SIZE:
        raise ValueError('expected a complete 128 KiB WRAM capture')

    width, height = unpack_from('<HH', ram, 0x8B92)
    area = width * height
    # Match the host geometry admission policy. Other guest consumers and
    # authoring limits are described separately in docs/course-planes.md.
    if not 1 <= width <= 255 or not 1 <= height <= 255 or area > PLANE_SIZE:
        raise ValueError(f'{width}x{height} is outside the host geometry bounds')
    for index in range(area):
        shape = ram[SHAPE + index]
        elevation = ram[ELEVATION + index]
        if shape >= 28 or elevation >= 100:
            row, column = divmod(index, width)
            raise ValueError(f'cell ({column}, {row}) is outside the host geometry bounds '
                             f'(shape {shape}, elevation index {elevation})')

    view = {'schema': 1, 'width': width, 'height': height}
    if cell is not None:
        column, row = cell
        if not 0 <= column < width or not 0 <= row < height:
            raise ValueError(f'cell ({column}, {row}) is outside the {width}x{height} grid')
        index = row * width + column
        edges = ram[EDGE + index]
        shape = ram[SHAPE + index]
        view['cell'] = {
            'column': column,
            'row': row,
            'index': index,
            'void': shape == 0,
            'shape': shape,
            'elevation_index': ram[ELEVATION + index],
            'edge_raw': edges,
            'edge_collision_directions': [direction for direction, mask in EDGE_DIRECTIONS.items()
                                          if edges & mask],
            'edge_unknown_bits': edges & 0xF0,
            'dispatch_raw': ram[DISPATCH + index],
        }
    return view


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('wram', type=Path)
    parser.add_argument('--cell', type=int, nargs=2, metavar=('COLUMN', 'ROW'))
    args = parser.parse_args()
    try:
        with args.wram.open('rb') as capture:
            view = inspect(capture.read(WRAM_SIZE + 1), args.cell)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(json.dumps(view, indent=2))


if __name__ == '__main__':
    main()
