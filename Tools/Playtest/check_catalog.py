#!/usr/bin/env python3
"""Check that the display, old localized readouts and actual inventory describe the same items."""
import argparse
from pathlib import Path
import re


def check(source, descriptions, manual):
    def labels(segment):
        return re.findall(r'TEXT\("([^"]*)"\)', segment)

    def array(name):
        return labels(descriptions.split(' '+name+'[] = {',1)[1].split('};',1)[0])

    zh=array('ZH')
    en=array('EN')
    objects=source('GulfCharacter.cpp').split('constexpr FArcadeSlot Arsenal[] = {',1)[1].split('};',1)[0]
    slot=re.findall(r'\{TEXT\("([^"]+)"\), TEXT\("([^"]+)"\), (\d+),', objects)
    original=dict(re.findall(r'\{TEXT\("([^"]+)"\), TEXT\("([^"]+)"\)\}',source('PalmTextZh.inl')))
    stock=source('PalmArmoryStock.h').split('Stock[Rows] = {',1)[1].split('};',1)[0]
    offers=[tuple(map(int,v)) for v in re.findall(
        r'\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}',stock)]
    descriptions_in_guide=[l[1:-1].strip().split(' | ') for l in manual.splitlines()
                           if re.match(r'^\| [0-9GJZN-] \| ',l)]
    guide={k:(title,int(price),pack) for k,title,price,pack in descriptions_in_guide}
    if not (len(zh)==len(en)==len(slot)==11 and len(guide)==len(offers)==15):
        raise SystemExit('The catalog must cover ten firearms, the launcher and the four other offers')
    for i,key in enumerate('1234567890-'):
        model,english,count=slot[i]
        row=i if i<6 else i+3
        cost,amount,refill,limit=offers[row]
        if (model!=array('Titles')[i] or english!=en[i] or
            (i<6 and original[english]!=zh[i]) or int(count)!=amount or
            guide[key]!=(zh[i],cost,f'{refill} 元补 {amount} 发') or not 0<amount<=limit):
            raise SystemExit(f'Slot {i} label, row or ammunition mismatch: {model} {english} {zh[i]}')
    for key,row in zip('GZNJ',(6,7,8,14)):
        if guide[key][1]!=offers[row][2 if key in "GZ" else 0]:
            raise SystemExit(f'{key} price mismatch')
    print('Verified 15 offers, 11 weapon slots, multilingual labels, refills and inventory order.')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[2])
    args=parser.parse_args()
    def source(name):
        return (args.root/'Source/GulfPrototype'/name).read_text(encoding='utf-8')
    check(source,source('PalmPierArms.cpp'),(args.root/'docs/club.zh.md').read_text(encoding='utf-8'))
