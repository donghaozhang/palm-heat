#!/usr/bin/env python3
"""Sort every step of a playtest that had him get into or out of a car: done, broken off by the game's own rules, or failed.

    python3 Tools/Playtest/check_boarding.py game.log [--script steps.txt] [--json rows.json]

Every "until seated" and "until out" ends up in one class, with the lines of the log that prove it (the report is in Chinese):
  done         PALM_DRIVERIDE in / out is there; out also by PALM_BOARD_SEAM out=1 (his own body put down beside the car, whoever has the camera),
               but only after an F pressed in that same car, and not when the body was cut from the seat to the street
  broken off   arrested, dead, flat on his back, pulled out by the police: only with a line that says so
  failed       all the rest: what the log cannot explain, a round that had no car ready, a wait that "passed" though nothing was done
A drive that ran out of time with him still at the wheel is listed by itself: police cars in the way do that too.

Exit code: 0 all explained, 1 failed steps, 2 only drives that did not arrive, 3 the run is not whole.
A wait that ran out of time never turns into a pass here, and no limit is touched.
"""
import argparse
import json
import re
import sys
from pathlib import Path

# F with a car in reach always leaves one of these lines (AGulfCharacter::Interact): PALM_BW START, PALM_DRIVERIDE in, PALM_DOOR waits.
REACH_NOTE = "旧日志没有 key 行，靠排除法：够得着车时按 F 必留 PALM_DRIVERIDE in 或 PALM_DOOR waits，这里都没有"

RULES = [
    ("until", r"PALM_PLAYTEST until line=(?P<step>\d+) (?P<what>\w+) (?P<how>there|late) after=(?P<after>[\d.]+)"),
    ("drive", r"PALM_PLAYTEST drive line=(?P<step>\d+) (?P<how>there|late) after=(?P<after>[\d.]+) at=V\(X=(?P<x>[-\d.]+), Y=(?P<y>[-\d.]+).*kmh=(?P<kmh>[-\d.]+)"),
    ("key", r"PALM_PLAYTEST key line=(?P<step>\d+) F (?P<rest>.*)"),
    ("state", r"PALM_PLAYTEST state line=(?P<step>\d+) (?P<what>\w+) (?P<how>there|late) (?P<rest>.*)"),
    ("go", r"PALM_PLAYTEST go line=(?P<step>\d+) moves=(?P<who>\w+) to=(?P<to>[-\d.,]+) (?P<rest>.*)"),
    ("knock", r"PALM_PLAYTEST fresh line=\d+ knocks him out on purpose"),
    ("say", r"PALM_PLAYTEST say (?P<text>.*)"),
    ("done", r"PALM_PLAYTEST (?P<how>[\w ]+), step (?P<n>\d+) of (?P<of>\d+)"),
    ("in", r"PALM_DRIVERIDE in id=(?P<car>\S+)"),
    ("walk", r"PALM_BW START id=(?P<car>\S+)"),
    ("out", r"PALM_DRIVERIDE out id=(?P<car>\S+)"),
    ("stood", r"PALM_BOARD_SEAM id=(?P<car>\S+) out=1 hip=(?P<hip>[\d.]+) head=(?P<head>[\d.]+) foot_l=(?P<foot_l>[\d.]+) foot_r=(?P<foot_r>[\d.]+)"),
    ("cut", r"PALM_LIFT_ESCAPE closed=1"),
    ("cop", r"PALM_COPDOOR officer=(?P<man>\d+) opens the door of (?P<car>.+?): out"),
    ("cuff", r"PALM_CUFF (?P<how>begin|taken|release|evade) officer=(?P<man>\d+)"),
    ("abort", r"PALM_BOARDABORT id=(?P<car>\S+) phase=(?P<phase>\w+) why=(?P<why>\w+) .*?hero=(?P<hero>[-\d.,]+) car=(?P<at>[-\d.,]+)"),
    ("waits", r"PALM_DOOR waits car="),
    ("down", r"PALM_STAGGER down who=\S+ hero=1"),
    ("up", r"PALM_STAGGER (?:up|stands) who=GulfCharacter"),
    ("dead", r"PALM_MELEE hero_down"),
]
STEPPED = 60.       # cm: the game itself takes a wider gap between the last picture and the first one on foot for another place (FPalmBoardNewB::HandOver)
RULES = [(k, re.compile(v)) for k, v in RULES]
CLOCK = re.compile(r"\bt=(\d+\.\d+)")
FRAME = re.compile(r"^\[[^\]]*\]\[\s*(\d+)\]")


class Event:
    def __init__(self, kind, line, clock, text, data):
        self.kind, self.line, self.t, self.text = kind, line, clock, text
        self.__dict__.update({k: v for k, v in data.items() if k not in ("line",)})

    def shown(self):
        text = re.sub(r"^\[[^\]]*\]\[\s*\d+\]", "", self.text)
        text = re.sub(r"^\w+: (?:Display|Warning|Error): ", "", text)
        return f"日志第 {self.line} 行：{text[:170]}"


def words(rest):
    return dict(re.findall(r"(\w+)=(\S+)", rest))


def read_log(path):
    events, script = [], None
    clock, clock_frame, pace = 0.0, 0, 1 / 30       # game time where a line last told it; the frames since then carry it on
    with open(path, encoding="utf-8", errors="replace") as log:
        for number, text in enumerate(log, 1):
            if "PALM_" not in text:
                continue
            text = text.rstrip("\n")
            frame = FRAME.match(text)
            frame = int(frame.group(1)) if frame else clock_frame
            since = (frame - clock_frame) % 1000
            now = clock + since * pace
            found = CLOCK.search(text)
            if found and clock - .2 <= float(found.group(1)) <= clock + 120.:      # "t=" is also the time into a boarding
                told = float(found.group(1))
                if since >= 5 and told > clock:
                    pace = (told - clock) / since
                now = clock = told
                clock_frame = frame
            if "PALM_PLAYTEST script " in text and script is None:
                got = re.search(r"PALM_PLAYTEST script (.+?) steps=\d+", text)
                script = got.group(1) if got else None
            for kind, rule in RULES:
                got = rule.search(text)
                if got:
                    events.append(Event(kind, number, now, text, got.groupdict()))
                    break
    return events, script


def read_script(path):
    """Line number -> (step, arguments), and where the repeat begins and ends."""
    lines, loop = {}, None
    for number, raw in enumerate(Path(path).read_text(encoding="utf-8").splitlines(), 1):
        text = raw.split("#", 1)[0].strip()
        if not text:
            continue
        head, *rest = text.split()
        lines[number] = (head, rest)
        if head == "repeat":
            loop = [number, None]
        elif head == "end" and loop:
            loop[1] = number
    return lines, loop


def between(lines, loop, first, last):
    """The script's lines between two steps, round the end of the repeat if need be."""
    order = sorted(lines)
    if first is None or first < last:
        return [n for n in order if (first or 0) < n < last]
    if not loop or loop[1] is None:
        return []
    return [n for n in order if first < n < loop[1]] + [n for n in order if loop[0] < n < last]


class Judge:
    def __init__(self, events, lines, loop):
        self.lines, self.loop = lines, loop
        self.events = events
        self.in_car = False
        self.car = None             # the car he was last seen to get into
        self.why = None             # why he is on foot: (reason, proof)
        self.car_at = None          # where a broken-off boarding left the car
        self.goes = {}              # line of a "go" -> did the car come along the last time, why not, where to
        self.under_way = None       # a boarding that began before the step that waits for it
        self.rows = []

    def add(self, step, verdict, reason, proof):
        self.rows.append(dict(line=step.line, step=int(step.step), what=getattr(step, "what", "drive"), how=step.how,
                              after=float(step.after), verdict=verdict, reason=reason,
                              proof=[p.shown() for p in [*proof, step.state if step.how == "late" else None] if p]))

    def run(self):
        window, last = [], None
        for index, event in enumerate(self.events):
            if event.kind not in ("until", "drive"):
                window.append(event)
                continue
            number = int(event.step)
            script = between(self.lines, self.loop, last, number) if self.lines else []
            after = self.events[index + 1] if index + 1 < len(self.events) else None
            event.state = after if after and after.kind == "state" and after.step == event.step else None
            self.judge(event, window, script)
            window, last = [], number
        return self.rows

    def judge(self, step, window, script):
        deeds = [self.lines[n] for n in script]
        was_in_car, was_why = self.in_car, self.why
        fresh = any(d[0] == "fresh" for d in deeds) or any(e.kind == "knock" for e in window)
        real_deaths = [e for e in window if e.kind == "dead"]
        if fresh and real_deaths:
            real_deaths = real_deaths[1:]           # the first one is the script's own doing
        if fresh:
            self.in_car, self.why, self.under_way = False, None, None
            was_in_car, was_why = False, None
        taken = [e for e in window if e.kind == "cuff" and e.how == "taken"]
        boards = [e for e in window if e.kind in ("in", "walk")]
        aborts = [e for e in window if e.kind == "abort" and e.phase == "enter"]
        cops = [e for e in window if e.kind == "cop"]
        outs = [e for e in window if e.kind == "out"]
        key = next((e for e in reversed(window) if e.kind == "key"), None)
        told = words(key.rest) if key else {}
        if self.under_way and not boards:
            boards = [self.under_way]
        place, came = None, {}
        for go in (n for n in script if self.lines[n][0] == "go"):
            try:
                place = tuple(float(v) for v in self.lines[go][1][:2])
            except ValueError:
                continue
            if not fresh:
                came[go] = (was_in_car, was_why, place)

        if step.kind == "drive":
            self.drive(step, was_in_car, was_why, taken, cops, real_deaths, outs)
        elif step.what == "seated":
            self.seated(step, window, deeds, was_in_car, was_why, taken, boards, aborts, real_deaths, key, told, place)
        elif step.what == "out":
            stood = self.out(step, window, was_in_car, was_why, outs, cops, taken, real_deaths)
            if stood:
                self.in_car, self.why = False, ("自己下的车", [stood])
        elif step.how == "late":
            self.add(step, "真实失败", f"等 {step.what} 超时", [])

        self.goes.update(came)
        self.under_way = boards[-1] if boards and not aborts and step.kind == "until" and step.what != "seated" else None
        for e in window:                            # where that leaves him
            if e.kind == "abort":
                self.car_at = (e.at, e)
            if e.kind == "out":
                keep = self.why if self.why and self.why[0] == "被警察拉下车" else None
                self.in_car, self.why = False, keep or ("自己下的车", [e])
            elif e.kind == "cop":
                self.in_car, self.why = False, ("被警察拉下车", [e])
            elif e.kind == "cuff" and e.how == "taken":
                self.in_car, self.why = False, ("被捕", [e])
            elif e.kind == "dead" and e in real_deaths:
                self.in_car, self.why = False, ("死亡重生", [e])
        if step.kind == "until" and step.what == "seated":
            if step.how == "there":
                self.in_car, self.why = True, None
                self.car = boards[-1].car if boards else None
            elif not self.why or self.why[0] in ("自己下的车",):
                self.why = ("没坐上", [step])
                self.in_car = False

    def seated(self, step, window, deeds, was_in_car, was_why, taken, boards, aborts, dead, key, told, place):
        began = boards[-1] if boards else None
        if step.how == "there":
            if began:
                return self.add(step, "完成", f"坐上 {began.car}", [began])
            return self.add(step, "真实失败", "没有上车动作却算坐上（上一步其实没下车）" if was_in_car else "日志里没有上车记录，说不清", [step])
        abort = next((a for a in aborts if began and a.line > began.line), None)
        if abort and abort.why == "dead":
            return self.add(step, "正常打断", "上车途中死亡", [began, abort])
        if abort:
            cuff = [e for e in taken if e.line < abort.line]
            if cuff:
                begin = [e for e in window if e.kind == "cuff" and e.how == "begin" and e.man == cuff[-1].man and e.line < cuff[-1].line]
                return self.add(step, "正常打断", "上车途中被捕", [began, begin[-1] if begin else None, cuff[-1], abort])
            if dead:
                return self.add(step, "正常打断", "上车途中死亡重生", [began, dead[-1], abort])
            return self.add(step, "真实失败", f"上车中途作废（{abort.why}），没有被捕或死亡的记录", [began, abort])
        if began:
            return self.add(step, "真实失败", "开始上车了却没坐稳，也没有作废记录", [began, step])

        # From here on: he pressed F and no boarding began.
        pressed = key.t if key else step.t - float(step.after)
        if "t" in told:
            pressed = float(told["t"])
        caught = [e for e in taken if e.t <= pressed + .05]
        if caught:
            return self.add(step, "正常打断", "按 F 之前已经被捕", [caught[-1], key])
        if [e for e in dead if e.t <= pressed + .05] or told.get("dead") == "1":
            return self.add(step, "正常打断", "按 F 时已经死亡", [dead[-1] if dead else None, key])
        lying = None
        for e in window:
            if e.t > pressed + .05:
                break
            lying = e if e.kind == "down" else None if e.kind == "up" else lying
        if lying or told.get("down") == "1":
            return self.add(step, "正常打断", "按 F 时倒在地上，还没站稳", [lying, key])
        moved = any(d[0] in ("go", "fresh") for d in deeds)
        waits = [e for e in window if e.kind == "waits"]
        no_car = told.get("reach") == "-" if told else not waits
        proof = [key] if key else []
        if waits or (told and not no_car):
            return self.add(step, "真实失败", "车就在手边，按了 F 却没能开始上车", proof + waits[:1] + [step])
        if was_why and was_why[0] in ("被捕", "死亡重生", "被警察拉下车") and not moved:
            return self.add(step, "正常打断", f"之前{was_why[0]}，车不在身边，按 F 够不着车", was_why[1] + proof + [step])
        note = "剧本没把车备好：按 F 时身边没有能上的车"
        if taken:
            note += f"；按下 {taken[0].t - pressed:.1f} 秒后才被捕，不是被捕挡住的"
        for line, (car_came, why, spot) in self.goes.items():
            if place and not car_came and max(abs(spot[0] - place[0]), abs(spot[1] - place[1])) < 600.:
                note += f"。这里的车本该由上一轮第 {line} 行的 go 带来，那次只挪了人（{why[0] if why else '不在车上'}）"
                proof = (why[1] if why else []) + proof
                if self.car_at:
                    note += f"，车留在 {self.car_at[0]}"
                    proof.append(self.car_at[1])
                break
        if not told:
            note += "。" + REACH_NOTE
        self.add(step, "真实失败", note, proof + taken[:1] + [step])

    def on_foot(self, step, window):
        """The proof that he got out though a fixed camera had the picture, or why there is none. PALM_DRIVERIDE out is printed by the driving camera only."""
        stood = [e for e in window if e.kind == "stood"]
        if not stood:
            return None, "没有下车记录却算下了车，说不清", []
        last = stood[-1]
        key = next((e for e in reversed(window) if e.kind == "key" and e.line < last.line), None)
        gap = max(float(v) for v in (last.hip, last.head, last.foot_l, last.foot_r))
        cut = [e for e in window if e.kind == "cut" and e.line > last.line]
        if len(stood) > 1:
            return None, f"一步里有 {len(stood)} 次下车接缝，说不清是哪一次", stood
        if not key or words(key.rest).get("car", "-") == "-":
            return None, "有下车接缝，前面却没有在车上按 F 的记录，说不清", [last]
        if last.car != self.car:
            return None, f"下车接缝是 {last.car} 的，他坐的是 {self.car or '不明'}，说不清", [key, last]
        if not step.state or words(step.state.rest).get("car") != "-":
            return None, "有下车接缝，步骤结束时却没有“人不在车上”的记录，说不清", [key, last]
        if cut or gap > STEPPED:
            return None, f"没有走门下车：人被直接挪到车外（{gap:.0f} 厘米），要另看", [key, last, *cut]
        return [key, last], None, None

    def out(self, step, window, was_in_car, was_why, outs, cops, taken, dead):
        if step.how == "late":
            return self.add(step, "真实失败", "没下成车", [step])
        if was_in_car and outs:
            pulled = [c for c in cops if c.line < outs[-1].line]
            return self.add(step, "完成", f"{'被警察拉下' if pulled else '下了'} {outs[-1].car}", [outs[-1]])
        if was_in_car and (taken or dead):
            return self.add(step, "正常打断", "下车前被捕或死亡", (taken or dead)[-1:])
        if was_in_car:
            proof, doubt, seen = self.on_foot(step, window)
            if doubt:
                return self.add(step, "真实失败", doubt, seen + [step])
            self.add(step, "完成", f"下了 {proof[-1].car}（固定机位，凭下车接缝）", proof + [step.state])
            return proof[-1]
        reason, proof = was_why or ("原因不明", [])
        if reason in ("被捕", "死亡重生", "被警察拉下车"):
            return self.add(step, "正常打断", f"空过：之前已经{reason}，人不在车上，这一步没有测到下车", proof)
        self.add(step, "真实失败", f"空过：人本来就不在车上（{reason}），这一步没有测到下车", proof + [step])

    def drive(self, step, was_in_car, was_why, taken, cops, dead, outs):
        hit = (cops or taken or dead)
        if step.how == "there":
            if taken or dead:
                self.add(step, "正常打断", "空过：路上" + ("被捕，是送到警局才算“到了”" if taken else "死亡，不是开到的"), (taken or dead)[-1:])
            elif not was_in_car and was_why and was_why[0] in ("被捕", "死亡重生", "被警察拉下车", "没坐上"):
                self.add(step, "空过", f"人不在车上（{was_why[0]}），是走过去的", was_why[1])
            return
        if hit:
            return self.add(step, "正常打断", "开车途中" + ("被警察拉下车" if cops else "被捕" if taken else "死亡"), [hit[-1]])
        if not was_in_car and was_why and was_why[0] in ("被捕", "死亡重生", "被警察拉下车"):
            return self.add(step, "正常打断", f"之前{was_why[0]}，人在走路，走不到", was_why[1])
        if not was_in_car:
            return self.add(step, "空过", f"人不在车上（{was_why[0] if was_why else '没上过车'}），走不到；跟着前面那一步", was_why[1] if was_why else [])
        self.add(step, "开车没到", f"还在车上，{float(step.after):.0f} 秒没开到，车速 {step.kmh} 公里/时", [step])


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("log")
    ask.add_argument("--script", help="剧本；不给就用日志里写的那一份")
    ask.add_argument("--json", help="另存一份明细")
    want = ask.parse_args()
    events, script = read_log(want.log)
    script = want.script or script
    lines, loop = {}, None
    if script and Path(script).is_file():
        lines, loop = read_script(script)
    else:
        print("注意：找不到剧本，看不出步骤之间的 go 和 fresh，会多算失败。")
    rows = Judge(events, lines, loop).run()
    done = [e for e in events if e.kind == "done"]
    if not rows:
        print("日志里没有 PALM_PLAYTEST until／drive 的记录。")
        return 3

    tally = {}
    for row in rows:
        kind = "上车" if row["what"] == "seated" else "下车" if row["what"] == "out" else "开车" if row["what"] == "drive" else "其他"
        tally.setdefault(kind, {}).setdefault(row["verdict"], []).append(row)
    print(f"日志：{want.log}\n剧本：{script or '没有'}")
    for kind in ("上车", "下车", "开车", "其他"):
        if kind in tally:
            print(f"{kind}：" + "，".join(f"{v} {len(r)}" for v, r in tally[kind].items()))
    late = [r for r in rows if r["how"] == "late"]
    print(f"超时 {len(late)} 步：" + ("、".join(f"第 {r['step']} 行（日志第 {r['line']} 行）" for r in late) or "无"))
    seams = [r for r in rows if "凭下车接缝" in r["reason"]]
    if seams:
        print(f"固定机位下车 {len(seams)} 步，凭下车接缝认定：" + "、".join(f"第 {r['step']} 行" for r in seams))
    shown = [r for r in rows if r["verdict"] != "完成"]
    for row in shown:
        print(f"\n[{row['verdict']}] 剧本第 {row['step']} 行 {row['what']} {'超时' if row['how'] == 'late' else '算到了'} {row['after']:.2f} 秒：{row['reason']}")
        for proof in row["proof"]:
            print("    " + proof)
    if want.json:
        Path(want.json).write_text(json.dumps(rows, ensure_ascii=False, indent=1), encoding="utf-8")

    failed = [r for r in rows if r["verdict"] == "真实失败"]
    stuck = [r for r in rows if r["verdict"] == "开车没到"]
    whole = bool(done) and done[-1].n == done[-1].of
    print()
    if failed:
        print(f"结论：真实失败 {len(failed)} 步，退出码 1。")
        return 1
    if not whole:
        print("结论：剧本没有跑完，退出码 3。")
        return 3
    if stuck:
        print(f"结论：上下车都说得清；开车没到 {len(stuck)} 步要另看，退出码 2。")
        return 2
    print("结论：上下车都说得清，退出码 0。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
