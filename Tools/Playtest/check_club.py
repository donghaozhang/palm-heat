"""Accept a completed Palm Heat game.log from one of the club or armory scripts."""

import argparse
import re
from pathlib import Path


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def events(log, prefix):
    return [dict(re.findall(r"(\w+)=([^ ]+)", line)) for line in log.splitlines() if prefix in line]


def visit(log, starter):
    require("PALM_STORE built stock=9 targets=3" in log, "incomplete display or practice room")
    drive = re.findall(r"PALM_PLAYTEST drive line=\d+ there .+? at=V\(X=([-\d.]+)", log)
    require(len(drive) >= 2 and float(drive[0]) > 3482 and float(drive[-1]) < 3160, "door crossing")
    sales = events(log, "PALM_STORE sale=")
    expected = (
        [("acquire", 3, 76), ("refill", 3, 9), ("short", 5, 0), ("refill", 7, 20)]
        if starter
        else [("refill", i, charge) for i, charge in enumerate((4, 5, 7, 9, 6, 18, 10, 20))]
        + [("refill", 7, 20), ("full", 7, 0)]
    )
    require(len(sales) == len(expected), "transaction count")
    balance = 120
    for receipt, (kind, row, fee) in zip(sales, expected):
        require(receipt["sale"] == kind and int(receipt["row"]) == row, receipt)
        require(int(receipt["before"]) == balance and int(receipt["paid"]) == fee, receipt)
        balance -= fee
        require(int(receipt["balance"]) == balance, receipt)
    closed = events(log, "PALM_STORE close ")
    require(len(closed) >= 2 and int(closed[-1]["cash"]) == balance, "unexpected checkout on exit")
    hits = events(log, "PALM_STORE range ")
    if starter:
        require("PALM_STORE start light=1 mask=1 cash=120" in log, "launch with -PalmStarterKit")
        require(int(closed[0]["equipped"]) == 4 and int(closed[0]["mask"]) == 9, closed[0])
        require(int(closed[-1]["clip"]) == 30 and int(closed[-1]["reserve"]) == 88, closed[-1])
        require(len(hits) == 2, "a blocked or duplicate shot counted")
        require(all(e["row"] == "3" and e["target"] == "1" for e in hits), hits)
    else:
        require(int(sales[-1]["stock"]) == 100 and int(closed[0]["mask"]) == 63, sales[-1])
        require(len(hits) == 7, "five aligned shots, one intentional miss and one shoulder shot")
        for i, event in enumerate(hits[:5]):
            require(int(event["row"]) == i and int(event["target"]) == i % 3, event)
        require(hits[5]["target"] == "-1" and hits[5]["points"] == "0", hits[5])
        require(hits[6]["row"] == "3" and hits[6]["target"] == "1", hits[6])
        require(int(closed[-1]["reserve"]) == 148 and int(closed[-1]["clip"]) == 30, closed[-1])
    score = landed = 0
    for number, event in enumerate(hits, 1):
        points = int(event["points"])
        require(points in (0, 2, 4, 6, 8, 10) and (points > 0) == (int(event["target"]) >= 0), event)
        score += points
        landed += points > 0
        require(int(event["hits"]) == landed and int(event["attempts"]) == number, event)
        require(int(event["total"]) == score, event)
    return f"{len(sales)} receipts, balance ${balance}, {landed}/{len(hits)} hits, {score} points"


def club(log):
    waits = re.findall(r"PALM_PLAYTEST until line=\d+ (\w+) there", log)
    require(waits == ["seated", "out"] * 3, waits)
    for name in ("Solano", "Cinder", "Sable"):
        require(f"PALM_COACH fitted={name} lacquer=3 doors=2" in log, name)
        trace = events(log, "PALM_COACH act=" + name + " ")
        require(trace and trace[-1]["live"] == "0", name + " exit")
        brake = [e for e in trace if e["brake"] == "1" and e["boarding"] == "0" and e["live"] == "1"]
        require(any(float(e["speed"]) > 70 for e in brake), name + " braking")
        if name == "Cinder":
            require(any(float(e["travel"]) == 1 for e in brake), "air brake never reached full extension")
            require(float(trace[-1]["travel"]) == 0, "air brake stayed open")
        for action in ("board", "brake"):
            clip = f"{name.lower()}-{action}.mp4"
            require(any("PALM_CLIPS wrote" in line and clip in line for line in log.splitlines()), clip)
    return "3 entries, 3 braking events, 3 exits, Cinder wing returned"


def bundle(log, poor):
    require("PALM_STORE built stock=9 targets=3" in log and "PALM_BEAN pad=1" in log, "missing showcase or pad")
    require("PALM_STORE start light=1 mask=1 cash=120" in log, "use -PalmStarterKit")
    records = events(log, "PALM_STORE sale=")
    totals = [(r["sale"], int(r["row"]), int(r["paid"]), int(r["balance"]), int(r["mask"])) for r in records]
    draws = events(log, "PALM_BEAN equipped ")
    require("PALM_SHOT gun=" not in log and "PALM_STORE range " not in log, "unexpected gunfire")
    if poor:
        require(totals == [("acquire", 5, 98, 22, 33), ("refill", 7, 20, 2, 33), ("short", 8, 0, 2, 33)], totals)
        require(not draws and "PALM_BEAN locked cash=2 mask=33" in log, "incorrect ownership")
        return "balance $2, no extra charge, melee equipment still locked"

    require(totals == [("acquire", 8, 8, 112, 257), ("full", 8, 0, 112, 257)], totals)
    require("PALM_BEAN locked cash=120 mask=1" in log, "equipment available before purchase")
    require(len(draws) == 5, "draw, switch gun, holster, reopen, cancel and draw")
    for r in draws:
        require((r["links"], r["cash"], r["mask"], r["clip"], r["reserve"])
                == ("8", "112", "257", "12", "72"), r)
    cards = events(log, "PALM_STORE close ")
    require(len(cards) == 3, cards)
    for card in cards:
        require((card["row"], card["clip"], card["reserve"], card["cash"], card["mask"])
                == ("8", "12", "72", "112", "257"), card)
    attacks = events(log, "PALM_MELEE swing ")
    require([r["n"] for r in attacks] == list("123456"), attacks)
    require(all(r["clip"] == "MM_Attack_01" for r in attacks), "check the striking hand")
    times = [float(r["game_s"]) for r in attacks]
    require(all(b - a >= .749 for a, b in zip(times, times[1:])), "swing cooldown")
    steps = [float(r["hero"].split(",")[0]) for r in attacks]
    require(steps[3] < steps[0] - 150, "the fourth attempt needs a clear miss")
    contacts = events(log, "PALM_BEAN contact ")
    require([r["n"] for r in contacts] == list("12346"), contacts)
    require(all(.295 < float(r["dt"]) < .375 for r in contacts), "check contact frame")
    require([r["n"] for r in events(log, "PALM_BEAN cancelled ")] == ["5"], "cancel before contact")
    require([r["n"] for r in events(log, "PALM_MELEE miss ")] == ["4"], "miss from outside reach")
    hits = events(log, "PALM_BEAN pad_hit=")
    require([r["pad_hit"] for r in hits] == list("1234"), hits)
    for hit, index in zip(hits, (0, 1, 2, 5)):
        delay = float(hit["t"]) - times[index]
        require(.295 < delay < .375, (index, delay))
    require("PALM_BEAN pad_home=4" in log, "pad failed to reset after the first-person swing")
    return "one purchase, 4 hits, 1 intentional miss, 1 interrupted swing, pistol unchanged"


def ride(log):
    require("PALM_STORE start light=1" not in log, "use the default loadout")
    waits = re.findall(r"PALM_PLAYTEST until line=\d+ (\w+) there", log)
    require(waits == ["seated", "out"], waits)
    sales = events(log, "PALM_STORE sale=")
    require(len(sales) == 1 and sales[0]["row"] == "8" and sales[0]["paid"] == "8", sales)
    changes = events(log, "PALM_BEAN equipped ")
    require(len(changes) == 3 and len(events(log, "PALM_BEAN stowed ")) == 3, changes)
    for change in changes:
        require((change["cash"], change["mask"], change["clip"], change["reserve"])
                == ("112", "319", "12", "72"), change)
    ordering = re.findall(r"PALM_BEAN (equipped|stowed) |PALM_PLAYTEST until line=\d+ (seated|out) there", log)
    require([a or b for a, b in ordering] == ["equipped", "stowed", "seated", "out",
                                              "equipped", "stowed", "equipped", "stowed"], ordering)
    require("PALM_MELEE swing " not in log and "PALM_SHOT gun=" not in log, "unexpected attack while boarding")
    return "auto-stow on entry, blocked in car, redraw after exit, pistol and cash unchanged"


def spacing(log):
    require("PALM_BEAN pad=1" in log and "PALM_STORE start light=1 mask=1" in log, "use -PalmStarterKit")
    swings = events(log, "PALM_MELEE swing ")
    distances = [151, 183, 199, 208, 215, 228, 241, 128, 100, 81]
    require([round(2843 - float(r["hero"].split(",")[0])) for r in swings] == distances, swings)
    contacts = events(log, "PALM_BEAN contact ")
    require(len(contacts) == len(distances) and all(.295 < float(r["dt"]) < .375 for r in contacts), contacts)
    poses = events(log, "PALM_BEAN pose ")
    require(len(poses) == len(distances) and all(r["links"] == "8" for r in poses), "missing a visible link")
    for i, distance in enumerate(distances):
        require(f"spring{distance}.mp4" in log, distance)
        if distance <= 151:
            require(float(swings[i]["step"]) == 0 and float(poses[i]["curve"]) > 0, "check close swing")
            require(float(swings[i]["contact_clip_s"]) < float(swings[4]["contact_clip_s"]), "stop the arm sooner")
    # The sixth attempt can touch the wide box but misses the red cylinder.
    # The seventh is beyond both. Neither attempt should score a pad hit.
    order = list(range(1, 11))
    require([int(r["n"]) for r in swings] == order and [int(r["n"]) for r in contacts] == order, "swing order")
    checks = events(log, "PALM_BEAN pad_check ")
    landed = [1, 2, 3, 4, 5, 8, 9, 10]
    require([int(e["n"]) for e in checks if e["accepted"] == "1"] == landed, checks)
    require([int(e["n"]) for e in checks] == [i for i in order if i != 7], checks)
    require(all(float(e["gap"]) <= 2.81 for e in checks if e["accepted"] == "1"), "out of reach")
    require(any(e["n"] == "6" and e["accepted"] == "0" and float(e["gap"]) > 2.8 for e in checks), checks)
    require([e["n"] for e in events(log, "PALM_MELEE miss ")] == ["6", "7"], "distance misses")
    scores = events(log, "PALM_BEAN pad_hit=")
    require([int(e["pad_hit"]) for e in scores] == list(range(1, 9)) and "PALM_BEAN pad_home=8" in log, scores)
    require([int(e["pad_home"]) for e in events(log, "PALM_BEAN pad_home=")] == list(range(1, 9)), "pad recovery")
    for score, number in zip(scores, landed):
        delta = float(score["t"]) - float(swings[number - 1]["game_s"])
        require(abs(delta - float(contacts[number - 1]["dt"])) < .002, "contact and score disagree")
    return "10 distances, 8 pad hits, 2 genuine misses, no cropped links on contact"


def check(mode, log):
    done = re.findall(r"PALM_PLAYTEST done, step (\d+) of (\d+)", log)
    require(len(done) == 1 and done[0][0] == done[0][1], "incomplete or repeated script")
    for line in log.splitlines():
        if any(x in line for x in ("PALM_PLAYTEST wrong", "PALM_CLIPS lost", "Fatal error",
                                   "Assertion failed", "Ensure condition failed", ": Error:")):
            raise ValueError(line)
        if "PALM_PLAYTEST" in line and " late " in line:
            raise ValueError(line)
    if mode == "ride":
        return ride(log)
    if mode == "reach":
        return spacing(log)
    if mode in ("bundle", "poor"):
        return bundle(log, mode == "poor")
    return club(log) if mode == "drive" else visit(log, mode == "checkout")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("drive", "inventory", "checkout", "bundle", "poor", "ride", "reach"))
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    print(check(args.mode, args.log.read_text(encoding="utf-8", errors="replace")))
