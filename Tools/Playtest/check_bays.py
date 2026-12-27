#!/usr/bin/env python3
"""Verify Palm Heat in-game paper transport with actual traces, clocks and ammo."""
from __future__ import annotations
import argparse
import math
from pathlib import Path
import re

SCENARIOS=('trio','guardLine','inspect','pattern','cycle','expiry','abandon','moving','rainPaper','perforate','allHands','indoor')


def require(value,reason):
    if not value:
        raise ValueError(reason)


def instrumented(rows,kind):
    # This path checks the source of the physical holes independently of
    # reported ring values. Small tolerances include the rounded log input.
    samples=rows('PALM_BAYS haul ')
    if kind in ('indoor','allHands'):
        require(not samples,'unexpected activation')
        return
    require([int(a['back']) for a in samples]==[0,1],'wrong motor strokes')
    require(all(int(a['samples'])==44400 and int(a['interlock'])==1 for a in samples),
            'motor speed or safety interlock')
    groups=rows('PALM_BAYS group ')
    if kind=='abandon':
        require(not groups,'test left before docking')
        return
    require([int(a['lane']) for a in groups]==[1,2,3],'missing group readings')
    hits=rows('PALM_BAYS hit ')
    first=rows('PALM_BAYS collect ')[0]
    for lane,row in enumerate(groups,1):
        marks=[(float(h['across']),float(h['up'])) for h in hits
               if int(h['lane'])==lane and float(h['t'])<=float(first['t'])][-48:]
        n=len(marks)
        require(int(row['count'])==n,'misreported visible marks')
        span=max((math.dist(a,b) for a in marks for b in marks),default=0.)
        require(abs(float(row['span'])-span)<.021,'misreported group diameter')
        for i,key in enumerate(('across','up')):
            mid=sum(m[i] for m in marks)/max(n,1)
            require(abs(float(row[key])-mid)<.011,'misreported group centre')
    if kind=='trio':
        require([int(row['count']) for row in groups]==[1,2,3], 'wrong impact assigned to lane')
    if kind=='guardLine':
        require(len(rows('PALM_SHOT gun='))==1 and not rows('PALM_TOSS wind ') and len(hits)==1,
                'unexpected live round or throw in store')
        require([r.get('slot') for r in rows('PALM_LOADOUT ')][-3:]==['0','5','0'],'weapon selections missing')
    print('Visible print readings and motor verified',[(r['count'],r['span']) for r in groups])


def check(kind,game):
    raw=Path(game).read_text(errors='replace')
    require(kind in SCENARIOS,'unknown script')
    require(not re.search(r'PALM_PLAYTEST wrong|: (?:Fatal|Error):|Ensure condition failed|Assertion failed|late after',raw),'incomplete commands or engine error')
    completed=re.findall(r'PALM_PLAYTEST done, step (\d+) of (\d+),',raw)
    require(len(completed)==1 and completed[0][0]==completed[0][1],'incomplete playtest')
    def data(prefix):
        return [dict(re.findall(r'(\w+)=([^ ]+)',line.partition(prefix)[2]))
                for line in raw.splitlines() if prefix in line]
    mat=data('PALM_BAYS materials=')
    require(len(mat)==1 and mat[0].get('pbr')=='1' and 'PALM_BAYS materials=1 source=' in raw,'missing albedo, relief or roughness')
    require('PALM_BAYS built lanes=3 clad=1' in raw,'missing station geometry')
    pegs=data('PALM_BAYS seat ')
    require({(int(e['row']),int(e['side'])) for e in pegs}==
            {(i,sign) for i in range(9,15) for sign in (-1,1)},'incomplete rack mountings')
    require(all(int(e['fit'])==1 and math.isfinite(float(e['down'])) for e in pegs),
            'shelf support placed without a measured contact')
    instrumented(data,kind)
    if kind=='indoor':
        print('Three moving targets and working textured walls')
        return
    hands=data('PALM_HAND ')
    require(hands and all(e.get('grip')=='1' and float(e['scale'])>0. for e in hands),'missing grip or item')
    if kind=='allHands':
        require({int(e['slot']) for e in hands}==set(range(11))-{5},'check all ten sight lines')
        require(all(e.get('support')=='1' and int(e['carrier'])==int(int(e['slot']) in (0,6,7,9,10))
                    for e in hands), 'unexpected support glove or magazine')
        built={e['id'] for e in data("PALM_PROP ") if e['built']=='1' and int(e['triangles'])>0}
        for key in ('grip_brace','grip_cradle','grip_support','load_short','view_tern','load_tern',
                    'view_palma','load_palma','view_breaker','load_breaker'):
            require(key in built,'mesh missing from the live equipment '+key)
        discharges=data("PALM_SHOT gun=")
        require(discharges and all(a.get('fitted')=='1' and a.get('pov')=='1' and a['jam']=='0'
                for a in discharges), 'visible view muzzle absent or obstructed')
    seen=re.findall(r'PALM_BAYS (collect|inspect|return|ready|hit|hold)\b(.*)|PALM_STORE (range) (.*)',raw)
    phase='ready'
    attempts=hits=points=0
    peak=0
    marks=[0,0,0]
    travel=[]
    holds=[]
    contact=[]
    previous=-1.
    end=None
    for action,body,scored,result in seen:
        cmd=action or scored
        row=dict(re.findall(r'(\w+)=([^ ]+)',body or result))
        if cmd=='range':
            require(phase=='ready','discharge during collection or return')
            attempts+=1
            best=max(contact,default=0)
            require(int(row['points'])==best,'the score is not the best recorded pellet')
            contact=[]
            points+=best
            hits+=int(best>0)
            require((attempts,hits,points)==tuple(int(row[k]) for k in ('attempts','hits','total')),'score drift')
            continue
        t=float(row['t'])
        require(t>=previous,'non-monotonic game clock')
        previous=t
        if cmd=='hit':
            require(phase=='ready','impact on a travelling sheet')
            lane=int(row['lane'])-1
            require(0<=lane<3,'invalid stall')
            radius=math.hypot(float(row['across']),float(row['up']))
            value=int(row['ring'])
            # Coordinates print to two decimals. At the boundary either
            # neighbouring ring may own a real sub-millimetre difference.
            require(value in [sum(2 for r in (8,15,22,29,36) if radius+bias<=r)
                              for bias in (-.008,.008)],'score ring differs from physical hit')
            contact.append(value)
            marks[lane]+=1
            peak=max(peak,marks[lane])
            require(int(row['stored'])==min(marks[lane],48),'missing or unbounded tear instances')
        elif cmd=='hold':
            require(phase!='ready','unexpected lockout')
            holds.append(int(row['rounds']))
        else:
            valid=(phase,cmd) in [('ready','collect'),('collect','inspect'),('inspect','return'),('return','ready')]
            if kind=='abandon' and phase=='collect' and cmd=='return':
                valid=True
            require(valid,f'bad travel {phase} -> {cmd}')
            if cmd in ('ready','inspect'):
                dt=t-travel[-1][1]
                require(1.848<=dt<=1.92,'incorrect travel time')
                require(float(row['depth'])==(-805. if cmd=='inspect' else -1350.),'wrong dock')
            require((int(row['marks']),int(row['shots']))==(sum(marks),attempts),'pattern or ammo changed in transit')
            if cmd=='return':
                require(int(row['auto'])==int(kind in ('expiry','abandon')),'wrong reset trigger')
                if kind=='expiry':
                    require(14.93<=t-travel[-1][1]<=15.08,'review dwell')
                marks=[0,0,0]
                attempts=hits=points=0
            if cmd=='ready':
                end=t
            phase=cmd
            travel.append((cmd,t))
    require(not contact,'unscored hit')
    require(phase=='ready','carriage still moving')
    if kind=='allHands':
        require(not travel and attempts>=10 and hits>=10,'missing discharges or contacts')
    else:
        require(end and [a for a,_ in travel]==(['collect','return','ready'] if kind=='abandon' else
                ['collect','inspect','return','ready']),'duplicate switch or missing stage')
        if kind in ('inspect','cycle','rainPaper'):
            require(len(holds)==2 and holds[0]==holds[1],'lockout did not preserve loaded ammo')
        if kind=='moving':
            require(holds and attempts==1,'held trigger caused a late discharge')
        if kind=='perforate':
            require(peak>48,'insufficient impacts to check ring replacement')
        if kind=='cycle':
            require(peak>2,'missing pellet scatter')
        if kind=='guardLine':
            require(attempts==0 and hits==0,'unexpected discharge after return')
        elif kind not in ('pattern','perforate','rainPaper'):
            require(attempts==1 and hits==1,'fresh target was not scored')
        elif kind=='pattern':
            require(peak>=2 and attempts==0,'pattern missing or fresh sheet already hit')
        else:
            require(hits>0,'no score after return')
    print(f'{kind}: peak {peak}, lockouts {len(holds)}, fresh hits {hits}/{attempts}, points {points}')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('kind',choices=SCENARIOS)
    parser.add_argument('log',type=Path)
    args=parser.parse_args()
    check(args.kind,args.log)
