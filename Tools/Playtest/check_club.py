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
    require("PALM_STORE built stock=8 targets=3" in log, "incomplete display or practice room")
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
        require(hits[6]["row"] == "3", hits[6])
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


def check(mode, log):
    done = re.findall(r"PALM_PLAYTEST done, step (\d+) of (\d+)", log)
    require(len(done) == 1 and done[0][0] == done[0][1], "incomplete or repeated script")
    for line in log.splitlines():
        if any(x in line for x in ("PALM_PLAYTEST wrong", "PALM_CLIPS lost", "Fatal error", ": Error:")):
            raise ValueError(line)
        if "PALM_PLAYTEST" in line and " late " in line:
            raise ValueError(line)
    return club(log) if mode == "drive" else visit(log, mode == "checkout")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("drive", "inventory", "checkout"))
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    print(check(args.mode, args.log.read_text(encoding="utf-8", errors="replace")))
