"""Prepare eight CC0 finish samples for the procedural shop painter.

Run with the local Poly Haven 1k surface directory, PalmDetail/Coast and
the output folder as arguments. Keep the native shop atlas at its old size.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

FINISHES = ('clay_roof_tiles_02', 'cobblestone_floor_01', 'cobblestone_large_01',
            'large_sandstone_blocks_01', 'stone_wall', 'white_plaster_rough_01',
            'white_sandstone_bricks_03', 'fine_grained_wood')


def prepare(surfaces, coast):
    files = {}
    args, graph = [], []
    for i,key in enumerate(FINISHES):
        wood = key=='fine_grained_wood'
        f = (coast if wood else surfaces)/(key+('_col_1k.jpg' if wood else '_diff_1k.jpg'))
        files[f.name] = hashlib.sha256(f.read_bytes()).hexdigest()
        args += ['-threads','1','-i',str(f)]
        graph.append(f'[{i}:v]scale=128:128:flags=lanczos,format=rgb24[t{i}]')
    graph.append(''.join(f'[t{i}]' for i in range(len(FINISHES)))+'hstack=inputs=8[out]')
    data = subprocess.check_output(['ffmpeg','-v','error','-filter_complex_threads','1']+args+
        ['-filter_complex',';'.join(graph),'-map','[out]','-c:v','png','-frames:v','1','-threads','1',
         '-pix_fmt','rgb24','-f','image2pipe','pipe:1'])
    return files,data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('surfaces','coast','out'):
        parser.add_argument(key,type=Path)
    args = parser.parse_args()
    record = json.loads(Path(__file__).with_name('frontage-sources.json').read_text())
    refs,data = prepare(args.surfaces,args.coast)
    if record['inputs']!=refs or record['output']!=hashlib.sha256(data).hexdigest():
        raise ValueError('different source set or conversion')
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/'Frontage.png').write_bytes(data)


if __name__=='__main__':
    main()
