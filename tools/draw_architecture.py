#!/usr/bin/env python3
"""Draws docs/images/architecture.png (1080x1920, portrait, for the end of the video). The same
structure as the Mermaid diagram in docs/ARCHITECTURE.md. Needs Pillow and a CJK system font."""
import pathlib
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs/images/architecture.png"
FONT = "/System/Library/Fonts/Hiragino Sans GB.ttc"
W, H = 1080, 1920

BG, INK, SUB = (250, 244, 232), (64, 44, 28), (120, 96, 72)
COL = {"app": (232, 222, 250), "view": (214, 236, 252), "ctl": (255, 226, 196), "rules": (255, 210, 196),
       "board": (214, 242, 214), "parking": (240, 238, 200), "common": (230, 230, 230), "side": (245, 245, 240)}
EDGE = {"app": (130, 100, 190), "view": (60, 130, 190), "ctl": (210, 120, 40), "rules": (200, 70, 50),
        "board": (70, 150, 70), "parking": (160, 140, 40), "common": (120, 120, 120), "side": (150, 140, 120)}

img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)
f = lambda s, i=0: ImageFont.truetype(FONT, s, index=i)
title, h1, body, small = f(64, 1), f(40, 1), f(30), f(26)


def box(x0, y0, x1, y1, kind, head, lines):
    d.rounded_rectangle((x0 + 6, y0 + 8, x1 + 6, y1 + 8), 28, fill=(225, 214, 196))
    d.rounded_rectangle((x0, y0, x1, y1), 28, fill=COL[kind], outline=EDGE[kind], width=5)
    d.text(((x0 + x1) / 2, y0 + 22), head, font=h1, fill=INK, anchor="mt")
    y = y0 + 80
    for ln in lines:
        d.text(((x0 + x1) / 2, y), ln, font=body, fill=SUB, anchor="mt")
        y += 42
    return (x0, y0, x1, y1)


def arrow(x0, y0, x1, y1, label="", color=INK, side=1):
    d.line((x0, y0, x1, y1), fill=color, width=6)
    import math
    a = math.atan2(y1 - y0, x1 - x0)
    for s in (-1, 1):
        d.line((x1, y1, x1 - 26 * math.cos(a + s * 0.45), y1 - 26 * math.sin(a + s * 0.45)), fill=color, width=6)
    if label:
        mx, my = (x0 + x1) / 2, (y0 + y1) / 2
        d.text((mx + 16 * side, my), label, font=small, fill=color, anchor="lm" if side > 0 else "rm")


d.text((W / 2, 70), "Farm 二测 · 架构", font=title, fill=INK, anchor="mt")
d.text((W / 2, 152), "C++17 + raylib 5.5 · 逻辑 60 tick/s · 表现层插值", font=body, fill=SUB, anchor="mt")

box(60, 230, 1020, 420, "app", "app/  入口与宿主模拟", ["main.cpp：交互 · 回放 · 录制 / 渲染", "FakeGameHost（IGameHost）· InputLog"])
box(60, 500, 1020, 730, "view", "view/  表现层（raylib）", ["GameScene：固定步长时钟 · 输入 · 绘制",
                                                           "Board / Vehicle / Fx / HudView · AudioView", "只读模型 + 插值，订阅事件"])
# core frame
d.rounded_rectangle((30, 820, 1050, 1640), 36, outline=EDGE["rules"], width=4)
d.text((60, 836), "core/  纯 C++17（不 include raylib）", font=small, fill=EDGE["rules"])
box(80, 880, 1000, 1060, "ctl", "controller/", ["GameController · EventBus", "IGameHost · IPropHandler（道具）"])
box(80, 1130, 1000, 1330, "rules", "game/  RuleEngine::step", ["指令 → 行驶 → 接触仲裁 → 补位", "→ 时限 → 胜负 · 名额 · 存档"])
box(80, 1400, 530, 1600, "board", "board/  上半区", ["环 · 轨道 · 水果", "RefillPlanner 事务"])
box(550, 1400, 1000, 1600, "parking", "parking/  下半区", ["停车场网格", "生成器（依赖无环）"])

arrow(540, 420, 540, 500, "点击", side=1)
arrow(540, 730, 540, 880, "Command（带 tick）", side=1)
arrow(380, 1060, 380, 1130, "submit / step", side=-1)
arrow(700, 1130, 700, 1060, "GameEvent → EventBus", color=EDGE["view"], side=1)
arrow(300, 1330, 300, 1400)
arrow(780, 1330, 780, 1400)
# events back up to the view (right edge)
d.line((1000, 970, 1040, 970, 1040, 615, 1020, 615), fill=EDGE["view"], width=6)
d.line((1020, 615, 1044, 600), fill=EDGE["view"], width=6)
d.line((1020, 615, 1044, 630), fill=EDGE["view"], width=6)

box(60, 1690, 340, 1880, "side", "tools/", ["farm_sim", "模拟 · 求解"])
box(400, 1690, 680, 1880, "side", "tests/", ["doctest · ctest", "CI 双平台"])
box(700, 1690, 1020, 1890, "side", "assets/", ["layout.json", "关卡 · 美术", "音频"])
img.save(OUT)
print(OUT, img.size)
