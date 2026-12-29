"""Recover the second set of fittings from the checked Poly Haven folders.

Pass the parent of the 2k industrial folders and the parent of the 1k
furniture folders. No downloads. Only use the clean variant of the bin.
"""
import argparse
import hashlib
import json
from pathlib import Path

from pier import expect
from service import pack


FITTINGS = [
    ('Steel', 'Barrel_02', None),
    ('Salvage', 'barrel_03', None),
    ('Caution', 'WetFloorSign_01', None),
    ('Parcel', 'cardboard_box_01', None),
    ('Sack', 'cement_bag', None),
    ('Porter', 'hand_truck', None),
    ('Tote', 'industrial_pastic_container', None),
    ('Bin', 'metal_trash_can', [0, 1, 2, 3]),
    ('Bottle', 'propane_tank', None),
    ('Stack', 'plastic_crate_01', None),
    ('Transformer', 'utility_box_01', None),
    ('Freight', 'wooden_crate_02', None),
    ('Seat', 'ArmChair_01', None)
]


def build(industrial, furniture):
    for name, key, selection in FITTINGS:
        files = {}
        arm = key == 'ArmChair_01'
        data = pack(furniture if arm else industrial, key, 1024 if arm else 512,
                    selection, 1., files, '1k' if arm else '2k')
        yield 'Stock'+name+'.phm', key, files, data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('industrial', 'furniture', 'output'):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    record = json.loads(Path(__file__).with_name('supply-sources.json').read_text())['bundles']
    args.output.mkdir(exist_ok=True, parents=True)
    for name, key, files, data in build(args.industrial, args.furniture):
        expected = record[name]
        expect(expected['source'] == key and expected['inputs'] == files, 'source mismatch')
        expect(hashlib.sha256(data).hexdigest() == expected['output'], 'different binary')
        (args.output/name).write_bytes(data)


if __name__ == '__main__':
    main()
