#!/usr/bin/env python3
"""Step 5: writes docs/video/sample_input.json, a scripted input recording in the same format as
farm2 --record-input (app/InputLog.h): L2 from the start, tap a few cars, switch to x2, open F1.
It stands in for a live session so the sample video and the determinism ctest have a fixed input."""
import json, pathlib, sys

OUT = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parent.parent / "docs/video/sample_input.json"
F1 = 1
ROOT = pathlib.Path(__file__).resolve().parent.parent
# where each L2 lot car is drawn: RouteNetwork::lotCarCenter (half cell 44 px, lot centred, originY 1396)
layout = json.loads((ROOT / "assets/layout.json").read_text())["parking"]
half = layout["cell"] / 2
origin_x = (1080 - layout["cols"] * half) / 2
length_half = {0: 3, 1: 4, 2: 5}  # small / medium / large car length in half cells
cars = {c["id"]: c for c in json.loads((ROOT / "assets/levels/L2.lot.json").read_text())["cars"]}
def center(cid):
    c = cars[cid]
    w, h = (2, length_half[c["size"]]) if c["dir"] in (0, 2) else (length_half[c["size"]], 2)
    return (origin_x + (c["x"] + w / 2) * half, layout["originY"] + (c["y"] + h / 2) * half)
# the cars the fast policy sends first (tests/data/L2_fast_win.json), in that order
order = [c["target"] for c in json.loads((ROOT / "tests/data/L2_fast_win.json").read_text())["commands"]
         if c["type"] == "TapLotCar"][:8]
frames = [40, 100, 160, 280, 380, 640, 740, 860]
taps = [(f, *center(cid)) for f, cid in zip(frames, order[:5])]
taps.append((470, 166, 1104))                  # x1 -> x2
taps += [(f, *center(cid)) for f, cid in zip(frames[5:], order[5:])]
taps.sort()
keys = {560: F1}                               # F1 panel on
FRAMES = 1200

def pos_at(f):
    """pointer: rests at (540, 1600), glides (ease in-out, 24 frames) to each tap target"""
    prev = (540.0, 1600.0)
    for start, x, y in taps:
        t0 = start - 24
        if f < t0:
            return prev
        if f < start:
            k = (f - t0) / 24.0
            k = k * k * (3 - 2 * k)
            return (prev[0] + (x - prev[0]) * k, prev[1] + (y - prev[1]) * k)
        prev = (float(x), float(y))
    return prev

events, last = [], None
for f in range(FRAMES):
    x, y = pos_at(f)
    down = any(start <= f < start + 6 for start, _, _ in taps)
    e = [f, round(x, 2), round(y, 2), 1 if down else 0, keys.get(f, 0)]
    if last is None or e[1:] != last[1:]:
        events.append(e)
    last = e
doc = {"version": 1, "level": "L2", "startScreen": False, "prefs": [], "quickSave": None,
       "frames": FRAMES, "events": events, "comment": "scripted (tools/make_sample_input.py), same format as --record-input"}
OUT.write_text(json.dumps(doc) + "\n")
print(f"{OUT}: {FRAMES} frames, {len(events)} input changes")
