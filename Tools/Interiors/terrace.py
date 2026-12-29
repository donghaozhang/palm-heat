"""Make the delivery shelter and the waiting bay beside it.

Input roots: local glTF folders named old_tyre and Rockingchair_01 (1k
distribution, with the .gltf file named after the folder), the two sets of
industrial textures, and PalmDetail/Coast. Compare against terrace-sources.
The conversion needs the same tools as service_shell. No network calls.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile

import numpy as np

import lounge
from pier import expect
from service import jpeg, pack


def landing():
    m = lounge.Mesh()
    for i in range(2):
        for j in range(2):
            m.box((473.5+139.*i,-1.8,106.+212.*j),(69.41,1.8,105.92),208.,.27,2)
    return m


def steps():
    m = lounge.Mesh()
    m.box((-327.,-37.,481.),(77.,35.,57.),143.,.61,1)
    for i in range(2):
        m.box((-365.5+i*77.,-1.6,481.),(38.39,1.6,56.88),139.,.37,2)
    return m


def slab():
    m = lounge.Mesh()
    m.box((-405.,140.,538.),(4.,142.,116.5),259.,.68,1,((0,-1),))
    return m


def shelter():
    # The outer awning laps under the main one. Support positions match
    # the steel frame in the game. Rolled edges have actual thickness.
    m = lounge.Mesh()
    u,v = np.meshgrid(np.linspace(0.,1.,243), np.linspace(0.,1.,6))
    for sign in (-1.,1.):
        h = 265.-14.*v+1.04*np.cos(2.*np.pi*u*30.)
        m.grid(np.dstack((403.+285.*u,h+.18*sign,264.*v)),
               np.dstack((u*1.5,v*1.39)),flip=sign>0.)
    return m


def fence():
    m = lounge.Mesh()
    u,v = np.meshgrid(np.linspace(0.,1.,193),np.linspace(0.,1.,4))
    m.grid(np.dstack((404.+278.*u,96.*v,8.48+.5*np.cos(2.*np.pi*u*24.))),
           np.dstack((u*1.5,(1.-v)*.52)))
    return m


SURFACES = {
    'YardDeck':  (landing,'garage_floor','garage_floor',2),
    'YardStep':  (steps,'concrete_block_wall_03','T_ConcreteBlock',1),
    'YardWall':  (slab,'concrete_slab_wall_02','T_concrete_slab_wall_02',0),
    'YardShade': (shelter,'corrugated_iron_03','T_CorrugatedSteel',1),
    'YardFence': (fence,'factory_wall','T_factory_wall',0)
}


def build(models,scans,legacy,coast):
    # Keep each source tree immutable while normalising its manifest name.
    with tempfile.TemporaryDirectory() as scratch:
        base = Path(scratch).resolve()
        for name,key in [('YardRocker','Rockingchair_01'),('YardTyre','old_tyre')]:
            used = {}
            doc = models/key/(key+'.gltf')
            raw = doc.read_bytes()
            scene = json.loads(raw)
            for stream in scene['buffers']+scene['images']:
                relative = stream['uri']
                source = (models/key/relative).resolve(strict=True)
                expect(source.is_relative_to((models/key).resolve()) and not Path(relative).is_absolute(), 'local asset')
                dest = base/key/relative
                expect(dest.resolve().is_relative_to(base/key),'invalid relative path')
                dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(source,dest)
            (base/key/(key+'_1k.gltf')).write_bytes(raw)
            data = pack(base,key,1024,None,1.,used,'1k')
            used[key+'/'+key+'.gltf'] = used.pop(key+'/'+key+'_1k.gltf')
            yield name+'.phm',key,used,data

    lounge.RNG = np.random.default_rng(2734)
    for name,(make,key,prefix,root) in SURFACES.items():
        normal = ',lutrgb=g=negval'
        metal = ',lutrgb=r=248:b='+('106' if make in (fence,shelter) else '0')
        tail = ('BaseColor','NormalDX','Roughness') if root!=2 else ('diff_1k','nor_dx_1k','arm_1k')
        used, maps = {}, []
        for label,dim,q,op in zip(tail,(1024,512,512),(94,94,91),('',normal,metal if root!=2 else '')):
            src = (scans,legacy,coast)[root]/(prefix+'_'+label+('.png' if root==1 else '.jpg'))
            raw = src.read_bytes()
            used[src.name] = hashlib.sha256(raw).hexdigest()
            maps.append(jpeg(raw,dim,q,op))
        data,n,lo,hi = make().pack(maps)
        print(name,n,lo,hi,flush=True)
        yield name+'.phm',key,used,data


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for field in ('models','scans','legacy','coast','output'):
        ap.add_argument(field,type=Path)
    args = ap.parse_args()
    refs = json.loads(Path(__file__).with_name('terrace-sources.json').read_text())['bundles']
    args.output.mkdir(parents=True,exist_ok=True)
    for name,key,used,data in build(args.models,args.scans,args.legacy,args.coast):
        row = refs[name]
        expect(row['asset']==key and row['inputs']==used,'source mismatch')
        expect(row['output']==hashlib.sha256(data).hexdigest(),'output mismatch')
        (args.output/name).write_bytes(data)


if __name__=='__main__':
    main()
