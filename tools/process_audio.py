#!/usr/bin/env python3
"""D44: assets_raw/audio (Kenney CC0 packs + "Happy Clappy Loop") -> assets/audio/*.ogg.

Only the files the game uses are converted. Sources and licences: docs/AI_USAGE.md ("资源说明").
Each entry: output name -> (source path under assets_raw/audio, max seconds or None).
Kenney's files are already OGG Vorbis and are copied byte for byte unless they are cut; cut sounds and
the WAV music go through ffmpeg's built-in Vorbis encoder (Homebrew's ffmpeg has no libvorbis; the
built-in one only encodes stereo). Volumes live in assets/audio/audio.json
(view/AudioView reads them), not in the files, so balancing needs no re-encode.
"""
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
RAW = ROOT / "assets_raw" / "audio"
OUT = ROOT / "assets" / "audio"

IFACE = "kenney_interface-sounds/Audio/"
IMPACT = "kenney_impact-sounds/Audio/"
DIGITAL = "kenney_digital-audio/Audio/"
CASINO = "kenney_casino-audio/Audio/"
JINGLE = "kenney_music-jingles/Audio/Pizzicato jingles/"

SOUNDS = {
    "car_tap": (IFACE + "select_001.ogg", None),
    "car_bump": (IMPACT + "impactSoft_medium_000.ogg", None),
    "fruit_load": (IFACE + "pluck_001.ogg", None),
    "car_full_leave": (IFACE + "confirmation_001.ogg", None),
    "refill": (IFACE + "drop_002.ogg", None),
    "prop_ufo": (DIGITAL + "phaserUp1.ogg", None),
    "prop_claw": (IMPACT + "impactMetal_light_000.ogg", None),
    "prop_shuffle": (CASINO + "card-shuffle.ogg", 1.2),
    "timer_tick": (IFACE + "tick_002.ogg", None),
    "fail_timeout": (JINGLE + "jingles_PIZZI14.ogg", None),
    "fail_deadlock": (JINGLE + "jingles_PIZZI01.ogg", None),
    "win": (JINGLE + "jingles_PIZZI02.ogg", None),
    "speed_x2": (IFACE + "switch_007.ogg", None),  # D44 playtest: the toggles were too sharp
    "speed_x1": (IFACE + "switch_006.ogg", None),
    "button": (IFACE + "click_001.ogg", None),
}
MUSIC = {"music_happy_clappy": "HappyClappyLoop.wav"}


def duration(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(path)],
                         capture_output=True, text=True).stdout.strip()
    return float(out or 0)


def convert(src, dst, cut):
    if not src.exists():
        sys.exit(f"missing source {src} (put the packs into assets_raw/audio, see docs/AI_USAGE.md)")
    if duration(src) <= 0:
        sys.exit(f"unreadable or empty source {src}")
    if src.suffix == ".ogg" and not cut:
        shutil.copyfile(src, dst)
    else:
        cmd = ["ffmpeg", "-v", "error", "-y", "-i", str(src)]
        if cut:  # keep the start, fade out the last 0.2 s
            cmd += ["-t", str(cut), "-af", f"afade=t=out:st={cut - 0.2}:d=0.2"]
        cmd += ["-ac", "2", "-ar", "44100", "-c:a", "vorbis", "-strict", "experimental", "-b:a", "128k", str(dst)]
        subprocess.run(cmd, check=True)
    print(f"{dst.name:26s} {duration(src):6.2f} s -> {duration(dst):6.2f} s  {dst.stat().st_size // 1024:4d} KB  <- {src.relative_to(RAW)}")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (rel, cut) in SOUNDS.items():
        convert(RAW / rel, OUT / f"{name}.ogg", cut)
    for name, rel in MUSIC.items():
        convert(RAW / rel, OUT / f"{name}.ogg", None)


if __name__ == "__main__":
    main()
