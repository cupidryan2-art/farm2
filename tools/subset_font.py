#!/usr/bin/env python3
"""Subset ZCOOL KuaiLe (站酷快乐体, SIL OFL 1.1) to the characters used by the UI: the one font of
every title, button, hint and number (Phase 4 step 3).

Usage: python3 tools/subset_font.py [--src <ZCOOLKuaiLe-Regular.ttf>]

Inputs : assets/i18n/strings_zh.json (every UI string) + printable ASCII; the font from
         assets_raw/zcool_kuaile/ (Google Fonts: ofl/zcoolkuaile, see docs/AI_USAGE.md).
Outputs: assets/fonts/ui_zh.ttf          subset font loaded by the view layer
         assets/fonts/ui_zh_charset.txt  the exact characters (view passes them to raylib as codepoints)
         assets/fonts/OFL_ZCOOLKuaiLe.txt the font's license (OFL: shipped with the font)
"""
import argparse
import json
import sys
from pathlib import Path

from fontTools import subset

CANDIDATES = [Path(__file__).resolve().parent.parent / "assets_raw/zcool_kuaile/ZCOOLKuaiLe-Regular.ttf"]


def collect(node, out: set):
    if isinstance(node, str):
        out.update(node)
    elif isinstance(node, dict):
        for k, v in node.items():
            if k != "comment":
                collect(v, out)
    elif isinstance(node, list):
        for v in node:
            collect(v, out)


def main():
    root = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default=None)
    args = ap.parse_args()
    src = Path(args.src) if args.src else next((p for p in CANDIDATES if p.exists()), None)
    if src is None or not src.exists():
        print("ZCOOLKuaiLe-Regular.ttf not found in assets_raw/zcool_kuaile/; pass --src", file=sys.stderr)
        return 1

    chars = set(chr(c) for c in range(0x20, 0x7F))
    collect(json.loads((root / "assets/i18n/strings_zh.json").read_text("utf-8")), chars)
    chars.update("…·：！？（），。、")
    text = "".join(sorted(chars))

    out_dir = root / "assets/fonts"
    out_dir.mkdir(parents=True, exist_ok=True)
    opts = subset.Options()
    opts.layout_features = []
    opts.name_IDs = ["*"]       # keep copyright / license records
    opts.notdef_outline = True
    font = subset.load_font(str(src), opts)
    sub = subset.Subsetter(opts)
    sub.populate(text=text)
    sub.subset(font)
    missing = [c for c in text if c != " " and ord(c) not in font.getBestCmap()]
    if missing:
        print(f"warning: {src.name} has no glyph for {''.join(missing)}", file=sys.stderr)
    subset.save_font(font, str(out_dir / "ui_zh.ttf"), opts)
    (out_dir / "ui_zh_charset.txt").write_text(text, "utf-8")
    lic = src.parent / "OFL.txt"
    if lic.exists():
        (out_dir / "OFL_ZCOOLKuaiLe.txt").write_text(lic.read_text("utf-8"), "utf-8")
    old = out_dir / "ui_zh.otf"
    if old.exists():
        old.unlink()  # the former Noto Sans CJK subset
    size = (out_dir / "ui_zh.ttf").stat().st_size
    print(f"ok: {len(text)} chars from {src.name} -> ui_zh.ttf ({size // 1024} KB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
