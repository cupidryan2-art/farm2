#!/usr/bin/env python3
"""Draws docs/images/vehicle_states.png: the vehicle state machine of docs/ARCHITECTURE.md section 3
(the Mermaid stateDiagram), for places that cannot render Mermaid (the delivery PDF)."""
import math
import pathlib

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs/images/vehicle_states.png"
FONT = "/System/Library/Fonts/Hiragino Sans GB.ttc"
W, H = 1820, 1380
INK, SUB, LINE = (64, 44, 28), (110, 84, 60), (120, 96, 72)
img = Image.new("RGB", (W, H), (250, 244, 232))
d = ImageDraw.Draw(img)
f = lambda s, i=0: ImageFont.truetype(FONT, s, index=i)
head, lab, small = f(34, 1), f(24), f(22)

S = {  # state -> (centre x, centre y, fill)
    "InParking": (800, 160, (240, 238, 200)),
    "ToEntrance": (800, 380, (214, 236, 252)),
    "OnTrack": (800, 600, (214, 236, 252)),
    "Leaving": (430, 840, (255, 226, 196)),
    "Gone": (430, 1080, (230, 230, 230)),
    "ToSlot": (1170, 840, (214, 242, 214)),
    "Parked": (1170, 1060, (214, 242, 214)),
    "Stashed": (1170, 1280, (232, 222, 250)),
}
BW, BH = 300, 90


def box(name):
    x, y, fill = S[name]
    d.rounded_rectangle((x - BW / 2, y - BH / 2, x + BW / 2, y + BH / 2), 26, fill=fill, outline=LINE, width=4)
    d.text((x, y), name, font=head, fill=INK, anchor="mm")


def arrow(pts, label="", at=0.5, side="r", color=LINE):
    d.line(pts, fill=color, width=5, joint="curve")
    (x0, y0), (x1, y1) = pts[-2], pts[-1]
    a = math.atan2(y1 - y0, x1 - x0)
    for s in (-1, 1):
        d.line((x1, y1, x1 - 24 * math.cos(a + s * 0.45), y1 - 24 * math.sin(a + s * 0.45)), fill=color, width=5)
    if label:
        k = min(int(at * (len(pts) - 1)), len(pts) - 2)
        mx, my = (pts[k][0] + pts[k + 1][0]) / 2, (pts[k][1] + pts[k + 1][1]) / 2
        for i, ln in enumerate(label.split("\n")):
            d.text((mx + (14 if side == "r" else -14), my - 14 + 30 * i), ln, font=lab, fill=SUB, anchor="lm" if side == "r" else "rm")


def edge(name, which):  # point on a box edge: top / bottom / left / right
    x, y, _ = S[name]
    return {"t": (x, y - BH / 2), "b": (x, y + BH / 2), "l": (x - BW / 2, y), "r": (x + BW / 2, y)}[which]


d.text((W / 2, 24), "车辆状态（VehicleState，只在 RuleEngine::setState 中改变）", font=f(36, 1), fill=INK, anchor="mt")
for n in S:
    box(n)
arrow([edge("InParking", "b"), edge("ToEntrance", "t")], "点击：出口无遮挡且有名额（预占名额）\n或飞碟吊起（无视遮挡，仍占名额）")
arrow([edge("ToEntrance", "b"), edge("OnTrack", "t")], "汇入点有空档")
x, y = edge("OnTrack", "b")
arrow([(x - 60, y), (430, 750), edge("Leaving", "t")], "满载经过分流点", at=0.0, side="l")
arrow([(x + 60, y), (1170, 750), edge("ToSlot", "t")], "未满经过分流点", at=0.0)
arrow([edge("Leaving", "b"), edge("Gone", "t")], "车尾完全出屏：\n释放名额（幂等）")
arrow([edge("ToSlot", "b"), edge("Parked", "t")], "停进自己的候车位\n（名额保留）")
arrow([edge("Parked", "b"), edge("Stashed", "t")], "抓钩放进暂存位\n（释放名额）")
xr, yr = edge("Parked", "r")
arrow([(xr, yr - 20), (1450, yr - 20), (1450, 400), edge("ToEntrance", "r")], "再次点击\n（倒车出位）", at=0.5)
xs, ys = edge("Stashed", "r")
arrow([(xs, ys), (1640, ys), (1640, 360), (edge("ToEntrance", "r")[0], 360)], "点击且有名额\n（空中送回）", at=0.5)
d.text((W / 2, H - 18), "失败 / 胜利见 ARCHITECTURE.md 第 3 节；名额释放的断言只允许 Gone 和 Stashed", font=small, fill=SUB, anchor="mb")
img.save(OUT)
print(OUT, img.size)
