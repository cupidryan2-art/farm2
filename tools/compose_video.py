#!/usr/bin/env python3
"""Composes the final video from docs/video/EDIT_PLAN (tools/make_edit_plan.py SEG list):
1080x1920, 60 fps, H.264 CRF 18 + AAC -> takes/final_v7.mp4 (not committed).

- game segments: takes/<take>.mp4 picture + takes/edit/<take>.sfx.wav (sound effects only, from
  farm2 --render ... --render-audio X --no-music), so ONE music track can run under the whole cut
- subtitles: drawn with Pillow (ZCOOL KuaiLe, white with a dark outline; glyphs the font lacks fall
  back to Hiragino) and overlaid (this ffmpeg build has no libass / drawtext)
- every segment fades in and out over 0.2 s (picture and effects); the music does not restart
- terminal segments: cropped, enlarged and centred on a warm background
- end card: docs/images/architecture.png with a slow push-in; title card first (2 s)
Usage: python3 tools/compose_video.py [--appendix] [--out PATH]   (default takes/final_v7.mp4,
       --appendix: takes/appendix_L2_uncut.mp4)
"""
import pathlib
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import make_edit_plan as plan  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
WORK = ROOT / "takes/edit"
# --appendix: the uncut L2 game (make_edit_plan.APPENDIX) instead of the edited video
APPENDIX = "--appendix" in sys.argv
SEGMENTS = plan.APPENDIX if APPENDIX else plan.SEG
PREFIX = "appendix_" if APPENDIX else ""
TITLE_SUB = "附录：L2 完整一局（不剪辑）" if APPENDIX else None
DEFAULT_OUT = "takes/appendix_L2_uncut.mp4" if APPENDIX else "takes/final_v7.mp4"
OUT = ROOT / (sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else DEFAULT_OUT)
W, H, FPS, FADE = 1080, 1920, 60, 0.2
ZCOOL = str(ROOT / "assets_raw/zcool_kuaile/ZCOOLKuaiLe-Regular.ttf")
FALLBACK = "/System/Library/Fonts/Hiragino Sans GB.ttc"
WARM = (247, 233, 208)
MUSIC = ROOT / "assets/audio/music_happy_clappy.ogg"
MUSIC_GAIN = 0.22
SUB_Y, SUB_Y_TOP = 1310, 450  # subtitle centre: over the lane / above a win or fail panel  # the in-game music volume (assets/audio/audio.json)

# terminal crops (x, y, w, h) in the 2566 x 1318 recording, by the segment's source start time
# Left 1300 px of the 2566-px-wide recording, enlarged to 1040 px: big, readable text. Long lines
# lose their right end (ctest's dot padding, the tail of farm_sim's wrapped result line); every
# key result is in the left half (v2 tried the full width: every line whole, but the text too small).
TERMINAL_CROP = {3.5: (0, 0, 1300, 760)}     # ctest just started: the first lines at the top
TERMINAL_CROP_DEFAULT = (0, 470, 1300, 760)  # the newest lines at the bottom of the window


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("ffmpeg failed:\n" + " ".join(map(str, cmd)) + "\n" + r.stderr[-2000:])


class Fonts:
    def __init__(self, size):
        self.main = ImageFont.truetype(ZCOOL, size)
        self.alt = ImageFont.truetype(FALLBACK, size)
        from fontTools.ttLib import TTFont
        self.cmap = TTFont(ZCOOL).getBestCmap()

    def font(self, ch):
        return self.main if ord(ch) in self.cmap or ch.isspace() else self.alt


def tokens(text):
    """Unbreakable units: an ASCII run (identifier, path, number, "::", "->") stays whole; CJK and
    punctuation are single characters; a space is its own token (dropped at a line start)."""
    out, cur = [], ""
    for ch in text:
        if ch.isascii() and not ch.isspace():
            cur += ch
            continue
        if cur:
            out.append(cur)
            cur = ""
        out.append(ch)
    if cur:
        out.append(cur)
    return out


def width(s, fonts):
    return sum(fonts.font(c).getlength(c) for c in s)


def layout(text, fonts, max_w):
    if "\n" in text:  # explicit lines (the edit plan breaks long subtitles itself)
        return [ln for part in text.split("\n") for ln in layout(part, fonts, max_w)]
    lines, cur = [], ""
    for tok in tokens(text):
        if cur and width(cur + tok, fonts) > max_w:
            lines.append(cur.rstrip())
            cur = "" if tok.isspace() else tok
            continue
        # CJK closing punctuation never starts a line: keep it with the previous token
        cur += tok
    if cur:
        lines.append(cur.rstrip())
    return lines


def draw_text(img, text, fonts, center_y, fill=(255, 255, 255), stroke=(52, 34, 20), stroke_w=6, max_w=960, line_h=None):
    d = ImageDraw.Draw(img)
    size = fonts.main.size
    line_h = line_h or int(size * 1.35)
    lines = layout(text, fonts, max_w)
    y = center_y - line_h * len(lines) / 2
    for ln in lines:
        x = (W - sum(fonts.font(c).getlength(c) for c in ln)) / 2
        for ch in ln:
            f = fonts.font(ch)
            d.text((x, y), ch, font=f, fill=fill, stroke_width=stroke_w, stroke_fill=stroke)
            x += f.getlength(ch)
        y += line_h


def subtitle_png(text, path, center_y, band=False):
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    fonts = Fonts(44)
    lines = layout(text, fonts, 960)
    if len(lines) > 2 or any(width(ln, fonts) > 960 for ln in lines):
        sys.exit(f"subtitle longer than two lines, shorten it in tools/make_edit_plan.py: {text!r} -> {lines}")
    if band:  # over a busy picture (the architecture card): a translucent dark band behind the lines
        n = len(layout(text, fonts, 960))
        h = int(44 * 1.35) * n + 36
        ImageDraw.Draw(img).rounded_rectangle((40, center_y - h / 2, W - 40, center_y + h / 2), 28, fill=(40, 28, 18, 190))
    draw_text(img, text, fonts, center_y)
    img.save(path)


def title_png(path, sub=None):
    """The L2 opening frame, blurred, under a translucent dark wash; big title on top."""
    frame = WORK / "title_bg_src.png"
    run(["ffmpeg", "-v", "error", "-y", "-ss", "0.3", "-i", str(ROOT / "takes/t2_L2.mp4"), "-frames:v", "1", str(frame)])
    img = Image.open(frame).convert("RGB").resize((W, H)).filter(ImageFilter.GaussianBlur(14))
    wash = Image.new("RGBA", (W, H), (36, 22, 10, 150))
    img = Image.alpha_composite(img.convert("RGBA"), wash)
    stroke = (70, 38, 14)
    draw_text(img, "Farm 二测", Fonts(150), 780, stroke=stroke, stroke_w=10)
    draw_text(img, "环形轨道模式", Fonts(110), 975, stroke=stroke, stroke_w=9)
    draw_text(img, "C++17 + raylib · 邱睿劼", Fonts(52), 1150, fill=(255, 236, 200), stroke=stroke, stroke_w=6)
    if sub:
        draw_text(img, sub, Fonts(56), 1300, fill=(255, 255, 255), stroke=stroke, stroke_w=7)
    img.convert("RGB").save(path)


def end_card_png(path, scale=0.9):
    """docs/images/architecture.png at 90 % on its own background colour: the push-in to 1.1x ends
    at 99 %, so every box stays fully inside the frame for the whole shot."""
    art = Image.open(ROOT / "docs/images/architecture.png").convert("RGB")
    canvas = Image.new("RGB", (W, H), art.getpixel((5, 5)))
    small = art.resize((int(W * scale), int(H * scale)), Image.LANCZOS)
    canvas.paste(small, ((W - small.width) // 2, (H - small.height) // 2))
    canvas.save(path)


def terminal_bg(path, box):
    x, y, w, h = box
    img = Image.new("RGB", (W, H), WARM)
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((x - 14, y - 6, x + w + 14, y + h + 26), 30, fill=(90, 60, 30, 110))
    img.paste(shadow.filter(ImageFilter.GaussianBlur(14)), (0, 0), shadow.filter(ImageFilter.GaussianBlur(14)))
    ImageDraw.Draw(img).rounded_rectangle((x - 16, y - 16, x + w + 16, y + h + 16), 26, fill=(36, 38, 44))
    img.save(path)


def segment(i, seg, dst):
    src, a, b, _, subs = seg
    d = b - a
    pngs = []
    for k, (off, dur, text, *where) in enumerate(subs):
        p = WORK / f"{PREFIX}sub_{i:02d}_{k}.png"
        # default: over the lane, above the prop bar; "top": above a result panel (it spans ~560-1530)
        y = SUB_Y_TOP if where and where[0] == "top" else SUB_Y
        subtitle_png(text, p, y)
        pngs.append((p, off, min(off + dur, d)))
    inputs, chain, a_in = [], [], None
    if src == "title":
        p = WORK / f"title_{i:02d}.png"
        title_png(p, TITLE_SUB)
        inputs += ["-loop", "1", "-framerate", str(FPS), "-t", f"{d}", "-i", str(p)]
        chain.append(f"[0:v]fps={FPS},format=yuv420p[v0]")
    elif src == "architecture.png":
        frames = int(round(d * FPS))
        card = WORK / "end_card.png"
        end_card_png(card)
        inputs += ["-loop", "1", "-framerate", str(FPS), "-t", f"{d}", "-i", str(card)]
        chain.append(f"[0:v]scale=2160:3840,zoompan=z='1+0.1*on/{frames}':x='iw/2-(iw/zoom/2)':y='ih/2-(ih/zoom/2)'"
                     f":d=1:s={W}x{H}:fps={FPS},format=yuv420p[v0]")
    elif src == "terminal":
        cx, cy, cw, ch = TERMINAL_CROP.get(a, TERMINAL_CROP_DEFAULT)
        tw = 1040
        th = int(round(ch * tw / cw / 2) * 2)
        box = ((W - tw) // 2, (H - th) // 2 - 120, tw, th)
        bg = WORK / f"term_bg_{i:02d}.png"
        terminal_bg(bg, box)
        inputs += ["-loop", "1", "-framerate", str(FPS), "-t", f"{d}", "-i", str(bg),
                   "-ss", f"{a}", "-t", f"{d}", "-i", str(ROOT / "takes/terminal.mov")]
        chain.append(f"[1:v]fps={FPS},crop={cw}:{ch}:{cx}:{cy},scale={tw}:{th}:flags=lanczos[t]")
        chain.append(f"[0:v][t]overlay={box[0]}:{box[1]}:shortest=1,format=yuv420p[v0]")
    else:  # a rendered take: picture from the mp4, effects from the sfx wav
        inputs += ["-ss", f"{a}", "-t", f"{d}", "-i", str(ROOT / f"takes/{src}.mp4"),
                   "-ss", f"{a}", "-t", f"{d}", "-i", str(WORK / f"{src}.sfx.wav")]
        chain.append(f"[0:v]fps={FPS},format=yuv420p[v0]")
        a_in = "1:a"
    n0 = len([x for x in inputs if x == "-i"])
    last = "v0"
    for k, (p, t0, t1) in enumerate(pngs):
        inputs += ["-loop", "1", "-framerate", str(FPS), "-t", f"{d}", "-i", str(p)]
        chain.append(f"[{last}][{n0 + k}:v]overlay=0:0:enable='between(t,{t0:.3f},{t1 - 0.02:.3f})'[s{k}]")
        last = f"s{k}"
    chain.append(f"[{last}]fade=t=in:st=0:d={FADE},fade=t=out:st={d - FADE:.3f}:d={FADE},trim=duration={d},setpts=PTS-STARTPTS[v]")
    if a_in:
        chain.append(f"[{a_in}]aresample=44100,aformat=channel_layouts=stereo,apad,atrim=duration={d},"
                     f"afade=t=in:st=0:d={FADE},afade=t=out:st={d - FADE:.3f}:d={FADE}[a]")
    else:
        inputs += ["-f", "lavfi", "-t", f"{d}", "-i", "anullsrc=r=44100:cl=stereo"]
        chain.append(f"[{len([x for x in inputs if x == '-i']) - 1}:a]atrim=duration={d}[a]")
    run(["ffmpeg", "-v", "error", "-y", *inputs, "-filter_complex", ";".join(chain), "-map", "[v]", "-map", "[a]",
         "-r", str(FPS), "-c:v", "libx264", "-preset", "veryfast", "-crf", "12", "-pix_fmt", "yuv420p",
         "-c:a", "pcm_s16le", "-ar", "44100", "-ac", "2", str(dst)])


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    parts, total = [], 0.0
    for i, seg in enumerate(SEGMENTS, 1):
        dst = WORK / f"{PREFIX}seg_{i:02d}.mkv"
        segment(i, seg, dst)
        parts.append(dst)
        total += seg[2] - seg[1]
        print(f"segment {i:2d}/{len(SEGMENTS)}  {seg[0]:<18s} {seg[1]:6.1f}-{seg[2]:6.1f} s", flush=True)
    lst = WORK / f"{PREFIX}concat.txt"
    lst.write_text("".join(f"file '{p}'\n" for p in parts))
    joined = WORK / f"{PREFIX}joined.mkv"
    run(["ffmpeg", "-v", "error", "-y", "-f", "concat", "-safe", "0", "-i", str(lst), "-c", "copy", str(joined)])
    # one continuous music bed under everything (the takes' own audio is effects only)
    fc = (f"[1:a]volume={MUSIC_GAIN},atrim=duration={total:.3f},afade=t=in:st=0:d=1,"
          f"afade=t=out:st={total - 2.5:.3f}:d=2.5[m];[0:a][m]amix=inputs=2:duration=first:normalize=0,alimiter=limit=0.95:level=0[a]")
    run(["ffmpeg", "-v", "error", "-y", "-i", str(joined), "-stream_loop", "-1", "-i", str(MUSIC),
         "-filter_complex", fc, "-map", "0:v", "-map", "[a]", "-c:v", "libx264", "-preset", "medium", "-crf", "18",
         "-pix_fmt", "yuv420p", "-r", str(FPS), "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", str(OUT)])
    print(f"{OUT}  ({total:.1f} s planned)")


if __name__ == "__main__":
    main()
