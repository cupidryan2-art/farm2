#!/usr/bin/env python3
"""Subset Noto Sans CJK SC (SIL OFL 1.1) to the characters used by the UI.

Usage: python3 tools/subset_font.py [--src <NotoSansCJKsc-Bold.otf>]

Inputs : assets/i18n/strings_zh.json (every UI string) + printable ASCII.
Outputs: assets/fonts/ui_zh.otf          subset font loaded by the view layer
         assets/fonts/ui_zh_charset.txt  the exact characters (view passes them to raylib as codepoints)
"""
import argparse
import json
import sys
from pathlib import Path

from fontTools import subset

CANDIDATES = [
    Path.home() / "Library/Fonts/NotoSansCJKsc-Bold.otf",
    Path("/Library/Fonts/NotoSansCJKsc-Bold.otf"),
    Path("/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc"),
]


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
        print("Noto Sans CJK SC Bold not found; pass --src", file=sys.stderr)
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
    subset.save_font(font, str(out_dir / "ui_zh.otf"), opts)
    (out_dir / "ui_zh_charset.txt").write_text(text, "utf-8")
    size = (out_dir / "ui_zh.otf").stat().st_size
    print(f"ok: {len(text)} chars from {src.name} -> ui_zh.otf ({size // 1024} KB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
