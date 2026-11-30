#!/usr/bin/env python3
"""assets_raw/*.zip -> assets/ (English keys) + color_table.json + sprites_manifest.json.

Usage: python3 tools/process_assets.py [--raw assets_raw] [--out assets]

- Decodes the Chinese file names in the zips (stored as UTF-8 without the UTF-8 flag) and
  normalises them to NFC.
- Fruits:  水果资源_N.png              -> fruits/fruit_<fruitKey>.png
- Cars:    Gameitems_盒子_<尺寸>_<方向>_<颜色>.png -> cars/car_<s|m|l>_<dir>_<colorKey>.png
- Track:   路线.png                     -> track/route.png
- Fonts:   only the BMFonts the game uses -> fonts/
- Writes color_table.json (which color pairs are enabled, and why two are not) and
  sprites_manifest.json (pixel size + opaque bounding box of every sprite).
"""
import argparse
import json
import re
import shutil
import sys
import unicodedata
import zipfile
from pathlib import Path

from PIL import Image

# Fruit images are numbered; mapping decided by visual inspection (see docs/AI_USAGE.md).
FRUITS = {
    1: "peach", 2: "plum", 3: "dragonfruit", 4: "lemon", 5: "blueberry",
    6: "orange", 7: "watermelon", 8: "strawberry", 9: "green_apple",
}
SIZES = {"小": "s", "中": "m", "大": "l"}
DIRS = {
    "上": "up", "右上": "up_right", "右": "right", "右下": "down_right",
    "下": "down", "左下": "down_left", "左": "left", "左上": "up_left",
}
CAR_COLORS = {
    "紫": "purple", "粉": "pink", "黄": "yellow", "蓝": "blue", "橙": "orange",
    "绿": "green", "红": "red", "青": "cyan", "咖": "brown", "彩色": "rainbow",
}
# Fonts from the asset pack: none any more. Every text, numbers included, uses one font,
# ZCOOL KuaiLe (tools/subset_font.py -> fonts/ui_zh.ttf, Phase 4 step 3); the pack's BMFonts
# (fnt_bian, btn_prop_num) and Latin TTFs (Poetsen One, Passion One) are no longer shipped.
FONTS_USED = []
TTF_USED = {}
RETIRED_FONTS = ["fnt_bian.fnt", "fnt_bian.png", "btn_prop_num.fnt", "btn_prop_num.png", "poetsen_one.ttf",
                 "passion_one.ttf", "latin_charset.txt"]

# ColorId is the index in this list. Only enabled entries may appear in levels.
COLOR_TABLE = [
    {"key": "purple", "car": "purple", "fruit": "plum",        "nameZh": "紫", "hex": "#8E44D8"},
    {"key": "pink",   "car": "pink",   "fruit": "dragonfruit", "nameZh": "粉", "hex": "#E84AC0"},
    {"key": "yellow", "car": "yellow", "fruit": "lemon",       "nameZh": "黄", "hex": "#F7CB1E"},
    {"key": "blue",   "car": "blue",   "fruit": "blueberry",   "nameZh": "蓝", "hex": "#2F73E0"},
    {"key": "orange", "car": "orange", "fruit": "orange",      "nameZh": "橙", "hex": "#F57F17"},
    {"key": "green",  "car": "green",  "fruit": "watermelon",  "nameZh": "绿", "hex": "#3DBA2E"},
    {"key": "red",    "car": "red",    "fruit": "strawberry",  "nameZh": "红", "hex": "#E53030"},
]
DISABLED = [
    {"car": "cyan", "fruit": "green_apple",
     "reason": "青色车与黄绿色的青苹果色相差异明显，玩家会误以为颜色不匹配，造成视觉穿帮"},
    {"car": "brown", "fruit": "peach",
     "reason": "咖啡色车与浅橙粉色的桃子差异明显，同样会造成视觉穿帮"},
]
WILDCARD = {"car": "rainbow", "status": "extension",
            "note": "彩色车可作为万能车（收集任何颜色），列为扩展项，未在关卡中使用"}


def decode_name(info: zipfile.ZipInfo) -> str:
    name = info.filename
    if not info.flag_bits & 0x800:  # names were stored as raw UTF-8 bytes, decoded as cp437
        try:
            name = name.encode("cp437").decode("utf-8")
        except (UnicodeEncodeError, UnicodeDecodeError):
            pass
    return unicodedata.normalize("NFC", name)


def iter_zip(path: Path):
    with zipfile.ZipFile(path) as z:
        for info in z.infolist():
            name = decode_name(info)
            if info.is_dir() or "__MACOSX" in name or name.endswith(".DS_Store"):
                continue
            yield Path(name).name, z.read(info)


def opaque_bbox(img: Image.Image):
    alpha = img.convert("RGBA").getchannel("A").point(lambda a: 255 if a > 8 else 0)
    box = alpha.getbbox()
    return list(box) if box else [0, 0, img.width, img.height]


def save(data: bytes, dst: Path, manifest: dict, key: str):
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(data)
    if dst.suffix == ".png":
        with Image.open(dst) as im:
            manifest[key] = {"w": im.width, "h": im.height, "opaque": opaque_bbox(im)}


def main():
    root = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument("--raw", default=str(root / "assets_raw"))
    ap.add_argument("--out", default=str(root / "assets"))
    args = ap.parse_args()
    raw, out = Path(args.raw), Path(args.out)

    # Only remove what this script owns: fonts/ also holds ui_zh.* from tools/subset_font.py.
    for sub in ("fruits", "cars", "track"):
        shutil.rmtree(out / sub, ignore_errors=True)
    for stem in FONTS_USED:
        for ext in ("fnt", "png"):
            (out / "fonts" / f"{stem}.{ext}").unlink(missing_ok=True)
    for name in RETIRED_FONTS:
        (out / "fonts" / name).unlink(missing_ok=True)

    manifest = {}
    counts = {"fruit": 0, "car": 0, "track": 0, "font": 0, "ttf": 0}
    unknown = []

    for name, data in iter_zip(raw / "水果资源.zip"):
        stem = name[:-4] if name.endswith(".png") else name
        if stem.startswith("水果资源_"):
            idx = int(stem.split("_")[1])
            key = f"fruit_{FRUITS[idx]}"
            save(data, out / "fruits" / f"{key}.png", manifest, f"fruits/{key}.png")
            counts["fruit"] += 1
        elif stem == "路线":
            save(data, out / "track" / "route.png", manifest, "track/route.png")
            counts["track"] += 1
        elif stem.startswith("Gameitems_盒子_"):
            _, _, size, direction, color = stem.split("_")
            key = f"car_{SIZES[size]}_{DIRS[direction]}_{CAR_COLORS[color]}"
            save(data, out / "cars" / f"{key}.png", manifest, f"cars/{key}.png")
            counts["car"] += 1
        else:
            unknown.append(name)

    for name, data in iter_zip(raw / "font.zip"):
        stem, ext = name.rsplit(".", 1)
        base = name.split("/")[-1]
        if base in TTF_USED:
            save(data, out / "fonts" / TTF_USED[base], manifest, f"fonts/{TTF_USED[base]}")
            counts["ttf"] = counts.get("ttf", 0) + 1
            continue
        if stem in FONTS_USED and ext in ("fnt", "png"):
            if ext == "fnt":
                # fnt_bian.fnt declares "chars count=13" but lists 12 glyphs; raylib warns on
                # the mismatch, so rewrite the count to the real number of char lines.
                text = data.decode("utf-8")
                real = sum(1 for ln in text.splitlines() if ln.startswith("char id="))
                text = re.sub(r"^chars count=\d+", f"chars count={real}", text, flags=re.M)
                data = text.encode("utf-8")
            save(data, out / "fonts" / name, manifest, f"fonts/{name}")
            counts["font"] += 1

    expected = {"fruit": 9, "car": 3 * 8 * 10, "track": 1, "font": 2 * len(FONTS_USED), "ttf": len(TTF_USED)}
    if counts != expected or unknown:
        print(f"unexpected asset set: counts={counts} expected={expected} unknown={unknown}",
              file=sys.stderr)
        return 1

    table = {
        "comment": "ColorId = index in 'colors'. Generated by tools/process_assets.py",
        "colors": [dict(id=i, **c) for i, c in enumerate(COLOR_TABLE)],
        "disabled": DISABLED,
        "wildcard": WILDCARD,
        "carSizes": {"s": "小", "m": "中", "l": "大"},
        "carDirs": list(DIRS.values()),
    }
    (out / "color_table.json").write_text(json.dumps(table, ensure_ascii=False, indent=2) + "\n")
    (out / "sprites_manifest.json").write_text(json.dumps(manifest, indent=1, sort_keys=True) + "\n")
    print(f"ok: {counts} -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
