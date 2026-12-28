"""Check a completed in-game Mantis practice or armory-mantis controller run."""

import argparse
import math
from pathlib import Path
import re
import struct
import zlib

from check_club import events, require


def tick(line):
    stamp = re.search(r"\]\[\s*(\d+)\]", line)
    require(stamp is not None, line)
    return int(stamp[1])


def check_pose(row, contact, plant, first_person):
    # In first person the view model is relative to the lens and the body is
    # hidden. Never evaluate those preview coordinates as world-space stems.
    require(tick(row) == tick(contact), "pose and contact are on different game ticks")
    pose = events(row, "PALM_BEAN pose ")[0]
    require(pose["first"] == str(int(first_person)) and pose["links"] == "8", row)
    if first_person:
        require(plant is None, "camera rig unexpectedly loaded against the plate")
        return
    require(plant and pose["plane"] == "1", "missing loaded pose")
    require(plant["links"] == "8" and .99 <= float(plant["load"]) <= 1., plant)
    require(1.5 <= float(plant["gap"]) < 10. and 0. <= float(plant["tip_cm"]) < 10., plant)

    def point(text):
        values = tuple(map(float, re.findall(r"[XYZ]=(-?[\d.]+)", text)))
        require(len(values) == 3, text)
        return values

    # Compare the independently recorded cast and actual posed endpoint,
    # rather than treating a successful hit test as proof of a visual hit.
    tip = point(row.split(" tip=", 1)[1])
    target = point(contact)
    require(math.dist(tip, target) < 10., (tip, target))

    # Damage and display use different sphere sizes. Check the display
    # sweep separately, especially where the front rail folds around.
    require("face" in plant and "inward" in plant, "missing display plane")
    face = tuple(map(float, plant["face"].split(",")))
    inward = tuple(map(float, plant["inward"].split(",")))
    require(len(face) == len(inward) == 3, "missing display plane")
    require(abs(math.hypot(*inward) - 1.) < .00001, inward)
    require(abs(math.dist(tip, face) - float(plant["tip_cm"])) < .012, (tip, face))
    require(sum((a-b)*n for a, b, n in zip(face, tip, inward)) > 0., "tip past the presentation plane")
    return face


def validate(log, mode, asset):
    for issue in ("PALM_PLAYTEST wrong", "PALM_CLIPS lost", ": Error:", "Fatal error",
                  "Ensure condition failed", "Assertion failed"):
        require(issue not in log, issue)
    done = re.findall(r"PALM_PLAYTEST done, step (\d+) of (\d+)", log)
    require(len(done) == 1 and done[0][0] == done[0][1], "playtest was incomplete")
    require(log.count("PALM_RIFT built=20 ") == 1, "missing or duplicate tank")
    dock = next(row for row in log.splitlines() if "PALM_RIFT built=20 " in row)
    dock_y = float(events(dock, "PALM_RIFT built=20 ")[0]["Y"].rstrip(","))
    require("PALM_STORE start light=1 mask=1 cash=120" in log, "expected a fresh light start")
    require("PALM_STORE built stock=15 targets=3" in log, "incomplete shop")
    magic, count, stored = struct.unpack_from("<4sII", asset)
    require((magic, count, stored) == (b"PHR1", 24, zlib.crc32(asset[12:])), "asset mismatch")
    require(f"PALM_RIFT model=Mantis07 crc={stored:08x}" in log, "wrong revision of the tank")

    practice = mode == "practice"
    sales = events(log, "PALM_STORE sale=")
    entries = events(log, "PALM_RIFT practice ")
    if practice:
        require(not sales and len(entries) == 1, "no checkout in practice")
        require(entries[0]["equipped"] == "1" and entries[0]["cash"] == "120", "practice loadout")
    else:
        require(not entries and len(sales) == 1, "only a normal purchase should grant the bundle")
        require("PALM_STORE sale=acquire row=8 before=120 paid=8 balance=112" in log, sales)
        require(log.count("PALM_BEAN pad_hit=") == 1, "separate red stand missing")
        require("PALM_BEAN pose links=8 first=1" in log, "first person not exercised")
        require("PALM_BEAN cancelled n=3" in log, "stow during attack")
        require(log.count("PALM_RIFT probe=1 first=0") == 1, "repeat on an open hull")
        swings = events(log, "PALM_BEAN contact ")
        require([int(s["n"]) for s in swings[:3]] == [1, 2, 4] and
                all(s["reach"] == "-1" for s in swings[:2]), "missed or cancelled swing counted")

    # Cross-check order, the actual contact number, propagation delay, and
    # both ends' displacement. A duplicate fracture followed by a missing
    # one would pass an event count alone.
    expected = [1, 2] if practice else [4, 6, 7, 8, 9, 10]
    order = []
    state = "ready"
    stroke = probe = start = None
    match = plant = None
    for line in log.splitlines():
        if "PALM_BEAN contact " in line:
            stroke = int(events(line, "PALM_BEAN contact ")[0]["n"])
            probe = None
        if match and "PALM_BEAN plant " in line:
            require(plant is None, "duplicate load sample")
            require(tick(line) == tick(match), "load and contact are on different game ticks")
            plant = events(line, "PALM_BEAN plant ")[0]
        if match and "PALM_BEAN pose " in line:
            face = check_pose(line, match, plant, not practice and stroke == 10)
            if not practice and stroke == 7:
                require(float(plant["shelf"]) > .8, "nose pose did not sense the overhanging plate")
                # The lower slab ends at 300 cm. The projecting handle should take this stroke.
                require(306.9 <= face[1] - dock_y <= 311.7, "tip passed through the front recovery handle")
            match = plant = None
        if "PALM_RIFT " not in line:
            continue
        event = line.split("PALM_RIFT ", 1)[1].split()[0]
        p = events(line, "PALM_RIFT ")[0]
        if event == "probe=1" and p["first"] == "1":
            require(state == "ready" and 0 <= float(p["travel"]) <= 88.1, line)
            probe = stroke
        elif event == "contact":
            require(state == "ready" and probe == stroke and stroke is not None, line)
            order.append(stroke)
            start, lead = float(p["t"]), float(p["lead"])
            require(0 <= lead <= .155, line)
            if not practice and stroke == 6:
                require(p["facing"] == "-1", "opposite flank was not tested")
            if not practice and stroke in (7, 8):
                require(lead > .12, "no wave travel from the end")
            match, plant = line, None
            state = "struck"
        elif event == "release":
            require(match is None, "missing hand pose before release")
            require(state == "struck" and p["bands"] == "63", line)
            require(.311 <= float(p["dt"]) - lead <= .359, line)
            state = "moving"
            snapped, snap_time = 0, 0.
        elif event == "cables":
            require(state == "moving", line)
            fired, stamp = int(p["snapped"]), float(p["dt"])
            require(0 < fired <= 7 and not fired & snapped, "duplicate cable burst")
            snapped |= fired
            require(snapped == int(p["total"]) and snapped in (1, 3, 7), line)
            require(.13 <= stamp <= .44 and snap_time < stamp, line)
            snap_time = stamp
        elif event == "settled":
            require(state == "moving" and p["bands"] == p["cues"] == "63", line)
            require(snapped == 7, "not every lead broke before the hull came to rest")
            require(2.158 <= float(p["dt"]) - lead <= 2.21, line)
            ends = tuple(float(x) for x in p["ends"].split(","))
            travel = {7: (43., 0.), 8: (0., 43.)}.get(stroke, (19., 24.))
            require(ends == travel and sum(ends) == float(p["gap"]) == 43., line)
            state = "open"
        elif event == "restored":
            require(state == "open" and float(p["t"]) >= start + 2.15, line)
            state = "ready"
            stroke = probe = None
    require(state == "ready" and order == expected, ("wrong hits or missing resets", state, order))
    print(f"{mode} OK, contacts {order}, {len(order)} releases and resets, {3*len(order)} cable pairs, asset {stored:08x}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["controls", "practice"])
    parser.add_argument("log", type=Path)
    parser.add_argument("--asset", type=Path,
                        default=Path(__file__).resolve().parents[2] / "Resources/PalmDetail/Mantis07.phr")
    args = parser.parse_args()
    validate(args.log.read_text(errors="replace"), args.mode, args.asset.read_bytes())
