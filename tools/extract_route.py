#!/usr/bin/env python3
"""Extract the centerline of the Ω-shaped track from assets/track/route.png.

Usage: python3 tools/extract_route.py [--spacing 4] [--sigma 10]

Pipeline: alpha mask -> skeletonize -> shortest skeleton path between the two leg ends
(drops skeleton spurs) -> Gaussian smoothing -> uniform arc-length resampling.
Also measures the road half-width (distance transform) and fits a circle to the loop part,
because the fruit rings are laid out around the loop's outer edge.

Outputs (all coordinates in source-image pixels, y down):
  assets/route_centerline.json
  docs/images/route_overlay.png   (for visual inspection)
"""
import argparse
import heapq
import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from skimage.morphology import skeletonize

NEIGHBORS = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]


def skeleton_path(skel: np.ndarray):
    """Shortest 8-connected path between the leftmost and rightmost skeleton endpoints."""
    ys, xs = np.nonzero(skel)
    pts = set(zip(ys.tolist(), xs.tolist()))

    def nbrs(p):
        for dy, dx in NEIGHBORS:
            q = (p[0] + dy, p[1] + dx)
            if q in pts:
                yield q, (1.4142 if dy and dx else 1.0)

    ends = [p for p in pts if sum(1 for _ in nbrs(p)) == 1]
    if len(ends) < 2:
        raise RuntimeError(f"expected >=2 skeleton endpoints, got {len(ends)}")
    start = min(ends, key=lambda p: p[1])
    goal = max(ends, key=lambda p: p[1])

    dist = {start: 0.0}
    prev = {}
    heap = [(0.0, start)]
    while heap:
        d, p = heapq.heappop(heap)
        if p == goal:
            break
        if d > dist[p]:
            continue
        for q, w in nbrs(p):
            nd = d + w
            if nd < dist.get(q, math.inf):
                dist[q] = nd
                prev[q] = p
                heapq.heappush(heap, (nd, q))
    path = [goal]
    while path[-1] != start:
        path.append(prev[path[-1]])
    path.reverse()
    return np.array([(x, y) for y, x in path], dtype=float)


def resample(points: np.ndarray, spacing: float) -> np.ndarray:
    seg = np.linalg.norm(np.diff(points, axis=0), axis=1)
    s = np.concatenate([[0.0], np.cumsum(seg)])
    n = int(s[-1] // spacing)
    targets = np.linspace(0.0, n * spacing, n + 1)
    if s[-1] - targets[-1] > 1e-6:
        targets = np.append(targets, s[-1])
    return np.stack([np.interp(targets, s, points[:, 0]), np.interp(targets, s, points[:, 1])], 1)


def fit_circle(p: np.ndarray):
    """Algebraic (Kasa) least-squares circle fit -> (cx, cy, r)."""
    x, y = p[:, 0], p[:, 1]
    a = np.stack([x, y, np.ones_like(x)], 1)
    b = x * x + y * y
    c, *_ = np.linalg.lstsq(a, b, rcond=None)
    cx, cy = c[0] / 2, c[1] / 2
    return cx, cy, math.sqrt(c[2] + cx * cx + cy * cy)


def math_angle(cx, cy, x, y):
    """Angle in degrees, counter-clockwise from +x with y pointing UP (screen y is flipped)."""
    return math.degrees(math.atan2(-(y - cy), x - cx))


def main():
    root = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=str(root / "assets/track/route.png"))
    ap.add_argument("--out", default=str(root / "assets/route_centerline.json"))
    ap.add_argument("--overlay", default=str(root / "docs/images/route_overlay.png"))
    ap.add_argument("--spacing", type=float, default=4.0, help="resample spacing (source px)")
    ap.add_argument("--sigma", type=float, default=10.0, help="smoothing sigma (source px)")
    ap.add_argument("--ring-tol", type=float, default=0.06, help="relative radius tolerance")
    args = ap.parse_args()

    img = Image.open(args.image).convert("RGBA")
    mask = np.array(img.getchannel("A")) > 127
    mask = ndimage.binary_fill_holes(mask)
    edt = ndimage.distance_transform_edt(mask)

    raw = skeleton_path(skeletonize(mask))
    dense = resample(raw, 1.0)
    smooth = np.stack([ndimage.gaussian_filter1d(dense[:, i], args.sigma, mode="nearest")
                       for i in range(2)], 1)
    pts = resample(smooth, args.spacing)

    hw = np.array([edt[int(round(y)), int(round(x))] for x, y in pts])
    interior = hw[len(hw) // 10: -len(hw) // 10]          # ignore the rounded end caps
    half_width = float(np.median(interior))

    # Loop fit: seed with points above the neck, then grow to every point near the circle.
    seed = pts[pts[:, 1] < np.percentile(pts[:, 1], 35)]
    cx, cy, r = fit_circle(seed)
    for _ in range(3):
        d = np.abs(np.hypot(pts[:, 0] - cx, pts[:, 1] - cy) - r)
        on = d < args.ring_tol * r
        # keep only the longest contiguous run (the loop), not stray leg points
        best, cur, best_rng = 0, 0, (0, 0)
        for i, flag in enumerate(on):
            cur = cur + 1 if flag else 0
            if cur > best:
                best, best_rng = cur, (i - cur + 1, i)
        i0, i1 = best_rng
        cx, cy, r = fit_circle(pts[i0:i1 + 1])
    ring = pts[i0:i1 + 1]
    dev = np.hypot(ring[:, 0] - cx, ring[:, 1] - cy) - r
    s = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])

    # Outer road edge along the loop (where the innermost fruit ring touches the road).
    outer_r = np.array([edt_r for edt_r in
                        (np.hypot(x - cx, y - cy) + edt[int(round(y)), int(round(x))]
                         for x, y in ring)])

    a0 = math_angle(cx, cy, *ring[0])
    a1 = math_angle(cx, cy, *ring[-1])
    sweep = (a0 - a1) % 360.0                             # clockwise travel
    result = {
        "comment": "Generated by tools/extract_route.py. Source-image pixels, y down. "
                   "Travel: left leg -> clockwise around the loop -> right leg.",
        "source": "track/route.png",
        "imageSize": [img.width, img.height],
        "spacing": args.spacing,
        "length": round(float(s[-1]), 2),
        "halfWidth": round(half_width, 2),
        "points": [[round(float(x), 2), round(float(y), 2)] for x, y in pts],
        "loop": {
            "center": [round(cx, 2), round(cy, 2)],
            "radius": round(r, 2),
            "rmsDeviation": round(float(np.sqrt(np.mean(dev ** 2))), 2),
            "maxDeviation": round(float(np.max(np.abs(dev))), 2),
            "outerEdgeRadius": {"min": round(float(outer_r.min()), 2),
                                "median": round(float(np.median(outer_r)), 2),
                                "max": round(float(outer_r.max()), 2)},
            "indexRange": [int(i0), int(i1)],
            "arcLengthRange": [round(float(s[i0]), 2), round(float(s[i1]), 2)],
            "startAngleDeg": round(a0, 2),
            "endAngleDeg": round(a1, 2),
            "clockwiseSweepDeg": round(sweep, 2),
        },
        "entry": [round(float(pts[0][0]), 2), round(float(pts[0][1]), 2)],
        "exit": [round(float(pts[-1][0]), 2), round(float(pts[-1][1]), 2)],
    }
    Path(args.out).write_text(json.dumps(result, indent=1) + "\n")

    # ---- overlay for visual inspection ----
    scale = 1
    bg = Image.new("RGBA", img.size, (250, 246, 236, 255))
    bg.alpha_composite(img)
    ov = Image.new("RGBA", img.size, (0, 0, 0, 0))
    dr = ImageDraw.Draw(ov)
    dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(40, 170, 60, 255), width=2)
    orr = float(np.median(outer_r))
    dr.ellipse([cx - orr, cy - orr, cx + orr, cy + orr], outline=(30, 90, 220, 255), width=2)
    dr.line([tuple(p) for p in raw], fill=(255, 255, 255, 140), width=1)
    dr.line([tuple(p) for p in pts], fill=(230, 30, 30, 255), width=3)
    for i in range(0, len(pts), 25):
        x, y = pts[i]
        dr.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(255, 210, 0, 255))
    for p, col in ((ring[0], (255, 0, 255, 255)), (ring[-1], (255, 0, 255, 255)),
                   (pts[0], (0, 0, 0, 255)), (pts[-1], (0, 0, 0, 255))):
        dr.ellipse([p[0] - 8, p[1] - 8, p[0] + 8, p[1] + 8], outline=col, width=3)
    dr.line([cx - 6, cy, cx + 6, cy], fill=(40, 170, 60, 255), width=2)
    dr.line([cx, cy - 6, cx, cy + 6], fill=(40, 170, 60, 255), width=2)
    # direction arrows
    for i in range(40, len(pts) - 5, 60):
        (x0, y0), (x1, y1) = pts[i], pts[i + 4]
        ang = math.atan2(y1 - y0, x1 - x0)
        tip = (x0 + math.cos(ang) * 22, y0 + math.sin(ang) * 22)
        dr.polygon([tip,
                    (x0 + math.cos(ang + 2.5) * 12, y0 + math.sin(ang + 2.5) * 12),
                    (x0 + math.cos(ang - 2.5) * 12, y0 + math.sin(ang - 2.5) * 12)],
                   fill=(255, 255, 255, 255))
    bg.alpha_composite(ov)
    legend = ImageDraw.Draw(bg)
    lines = [
        "red: smoothed centerline (yellow dot every 100px, white arrows = travel direction)",
        "white thin: raw skeleton path   black rings: entry / exit",
        f"green: loop circle fit  c=({cx:.1f},{cy:.1f}) r={r:.1f}  rms={result['loop']['rmsDeviation']}"
        f"  max={result['loop']['maxDeviation']}",
        f"blue: outer road edge r={orr:.1f}   magenta: loop start/end  sweep={sweep:.1f} deg cw",
        f"halfWidth={half_width:.1f}  length={s[-1]:.0f}  points={len(pts)}",
    ]
    for k, t in enumerate(lines):
        legend.text((10, 470 + k * 16), t, fill=(20, 20, 20, 255))
    Path(args.overlay).parent.mkdir(parents=True, exist_ok=True)
    if scale != 1:
        bg = bg.resize((img.width * scale, img.height * scale))
    bg.convert("RGB").save(args.overlay)

    print(json.dumps({k: v for k, v in result.items() if k not in ("points",)}, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
