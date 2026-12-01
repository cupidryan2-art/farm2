#!/usr/bin/env python3
"""Writes docs/video/EDIT_PLAN.md and docs/video/subtitles.srt from one segment list, so the
cut list and the subtitle times always agree. Source times are seconds in the rendered takes
(takes/*.mp4, from farm2 --render) and takes/terminal.mov; highlight times come from
farm2 --render-log (takes/*.highlights.txt)."""
import pathlib
ROOT = pathlib.Path(__file__).resolve().parent.parent

# (source, in, out, what is on screen, [(offset within the segment, duration, subtitle[, "top"])])
# "top": the subtitle goes above a result panel (win / fail / revive) instead of the default spot;
# "mid": the empty band between the start screen's tagline and its buttons
SEG = [
    ("title", 0.0, 2.0, "片头标题卡：Farm 二测 · 环形轨道模式 / C++17 + raylib · 邱睿劼", []),
    ("start_screen", 0.0, 2.0, "开始界面静帧（farm2 --start-screen-shot）",
     [(0.2, 1.8, "开始界面", "mid")]),
    ("t1_L1", 0.0, 16.0, "L1 开局、点车、车经过内圈收集；2.9 s 第一次补给飞入",
     [(0, 6, "L1 教学关：车经过内圈时收集同色水果\nRuleEngine::moveTrack → resolveContacts"),
      (6, 6, "收走后沿径向补位，屏幕外补给池飞入\nRefillPlanner：plan → commit 事务"),
      (12, 4, "点车即预占名额，x/5 牌子绑定名额\nSlotManager")]),
    ("t1_L1", 20.0, 26.0, "21.3 s 补给飞入 6 个",
     [(0, 6, "补位按依赖顺序播放，水果落位后才可收集\nreadyTick")]),
    ("t1_L1", 59.0, 65.8, "62.2 s 胜利面板",
     [(0, 6.8, "L1 胜利：场上和补给池都收完", "top")]),
    ("t2_L2", 0.0, 4.0, "1.5 s 切回 ×1，1.9 s 切到 ×2",
     [(0, 4, "×1 / ×2 只是表现层倍率，规则逐 tick 相同\nctest speed_x1_x2_identical")]),
    ("t2_L2", 7.0, 25.0, "8.5 s 飞碟，14.7 s 刷新，21.1 s 抓钩",
     [(0, 6, "飞碟：吊起被挡住的车，仍占名额\nIPropHandler"),
      (6, 6, "刷新：同尺寸的车互换颜色，每色容量不变"),
      (12, 6, "抓钩：把候车位上的车放进暂存位，腾出名额\nSlotManager")]),
    ("t2_L2", 44.0, 50.0, "46.9 s 补给飞入",
     [(0, 6, "补给池持续补入，顶栏 = 场上 + 补给池\nBoardModel")]),
    ("t2_L2", 70.0, 80.0, "71.1 s 最后 10 秒，76.1 s 超时失败，78.5 s 复活",
     [(0, 5, "最后 10 秒：倒计时变红、每秒滴答\nTimerTick → EventBus → AudioView"),
      (5, 5, "超时 → 看广告复活 +30 秒\nIGameHost::requestRevive", "top")]),
    ("t2_L2", 92.0, 97.0, "93.5 s 第二次超时，95.1 s 再复活",
     [(0, 5, "第二次超时，再复活一次\n每关 2 次，超时和死局共用", "top")]),
    ("t2_L2", 102.0, 106.9, "103.0 s 胜利",
     [(0, 4.9, "L2 胜利（复活过，最多两星）", "top")]),
    ("t4_L3_deadlock", 0.0, 16.0, "L3 开局（7 色、每圈 3 段）；10.4 s 死局失败，13.8 s 复活",
     [(0, 8, "L3 困难：7 种颜色，急需颜色埋在停车场深处"),
      (8, 8, "死局：全场静止且无车可用才判定\n复活 +1 名额", "top")]),
    ("t4_L3_deadlock", 17.0, 21.0, "17.5 s 飞碟",
     [(0, 4, "用飞碟挖出埋在深处的急需颜色")]),
    ("t4_L3_deadlock", 72.0, 76.0, "73.4 s 超时，74.8 s 复活",
     [(0, 4, "超时 → 复活（本关第 2 次）", "top")]),
    ("t4_L3_deadlock", 83.0, 95.7, "84.8 s 最后 10 秒，89.8 s 第三次失败，面板提示复活次数已用完",
     [(0, 6, "最后 10 秒……"), (6, 6.7, "第三次失败：复活次数已用完，只能重试", "top")]),
    ("t5_engineering", 1.0, 10.0, "1.9 s F1 调试面板打开",
     [(0, 9, "F1 调试面板：中心线、接触点、冲突区、路线")]),
    ("t5_engineering", 11.0, 14.0, "12.1 s F2 → 顶部",
     [(0, 3, "F2 切换面板位置：顶部")]),
    ("t5_engineering", 25.0, 29.0, "25.9 s 只显示调试线，27.0 s 底部，27.8 s 顶部",
     [(0, 4, "只显示调试线 / 底部 / 顶部\n按键也录进输入文件")]),
    ("t5_engineering", 30.0, 33.0, "31.4 s 存档",
     [(0, 3, "存档：完整局面写进快照\nSnapshot", "top")]),
    ("t5_engineering", 39.0, 43.0, "40.3 s 读档",
     [(0, 4, "读档后继续 = 从未存档\nctest load_state_continues_L1", "top")]),
    ("terminal", 3.5, 7.5, "粘贴并运行 ctest，出现 Start 1",
     [(0, 4, "ctest（录制时为 27 项，现在为 28 项）")]),
    ("terminal", 40.0, 44.0, "ctest 滚动（回放、×1/×2、音效、录制渲染）",
     [(0, 4, "通过真实点击路径回放整局\n×1/×2 逐 tick 一致，渲染两次逐帧相同")]),
    ("terminal", 89.0, 93.0, "100% tests passed out of 27",
     [(0, 4, "27 项全部通过\n（录制时为 27 项，现在为 28 项）")]),
    ("terminal", 104.0, 112.0, "farm_sim L2 fast 100 局",
     [(0, 8, "farm_sim：快速玩家（1 秒反应、带时限）\nL2 失败率 43%（录制于 D52 之前，现在 41%）")]),
    ("terminal", 117.0, 121.0, "farm_sim L3 fast 100 局",
     [(0, 4, "L3 失败率 59%\n（录制于 D52 之前，现在 44%）")]),
    ("terminal", 132.0, 136.8, "farm_sim L2 求解器",
     [(0, 4.8, "求解器找到 35 步解，证明 L2 停车场能清空\n（搜索预算内未证明最短）")]),
    ("architecture.png", 0.0, 15.0, "docs/images/architecture.png 静帧，缓慢推近（不放字幕，每个框完整可见）", []),
]

# Appendix video (submitted separately): the whole L2 game of takes/t2_L2 without cuts. Subtitle
# times are the events of its render log (takes/t2_L2.highlights.txt), shifted by the 2 s title.
APPENDIX = [
    ("title", 0.0, 2.0, "片头标题卡（附录：L2 完整一局，不剪辑）", []),
    ("t2_L2", 0.0, 106.9, "takes/t2_L2 全程",
     [(0.2, 3.0, "L2 普通关：完整一局，不剪辑\n全程 ×2 速度（1.9 s 起）"),
      (1.9, 3.0, "切到 ×2（表现层倍率，规则不变）"),
      (8.5, 3.5, "道具：飞碟，吊起被挡住的车"),
      (14.7, 3.5, "道具：刷新，同尺寸的车互换颜色"),
      (21.1, 3.5, "道具：抓钩，把候车位上的车放进暂存位"),
      (46.9, 3.0, "补给池水果从屏幕外飞入"),
      (71.1, 4.5, "最后 10 秒：倒计时变红、每秒滴答"),
      (76.1, 2.4, "超时失败", "top"),
      (78.5, 3.0, "看广告复活 +30 秒", "top"),
      (88.5, 4.5, "又到最后 10 秒"),
      (93.5, 1.6, "第二次超时", "top"),
      (95.1, 3.0, "再复活一次（每关 2 次）", "top"),
      (103.0, 3.9, "L2 胜利", "top")]),
]

SRC = {"title": "（标题卡，tools/compose_video.py 生成）", "t1_L1": "takes/t1_L1.mp4", "t2_L2": "takes/t2_L2.mp4", "t4_L3_deadlock": "takes/t4_L3_deadlock.mp4",
       "t5_engineering": "takes/t5_engineering.mp4", "terminal": "takes/terminal.mov", "start_screen": "takes/edit/start_screen.png",
       "architecture.png": "docs/images/architecture.png"}

def ts(t, sep=","):
    ms = int(round(t * 1000)); h, ms = divmod(ms, 3600000); m, ms = divmod(ms, 60000); s, ms = divmod(ms, 1000)
    return f"{h:02d}:{m:02d}:{s:02d}{sep}{ms:03d}"
def mmss(t):
    return f"{int(t // 60)}:{t % 60:04.1f}"

XFADE = 0.2   # cross-dissolve between segments: segment k starts XFADE before segment k-1 ends
CUT_TAG = "（中间剪辑）"  # shown 2 s at the top right when a segment skips ahead in the same take


def jumped(segs, i):
    """True when segment i (0-based) continues the previous segment's take after skipping time,
    so the in-game timer jumps: the cut gets a visible tag."""
    return i > 0 and segs[i][0] == segs[i - 1][0] and segs[i][1] > segs[i - 1][2] + 0.01 and segs[i][0][:2] in ("t1", "t2", "t4", "t5")


def starts(segs):
    out, t = [], 0.0
    for src, a, b, *_ in segs:
        out.append(t)
        t += (b - a) - XFADE
    return out, t + XFADE


def main():
    rows, srt, n = [], [], 0
    t_start, total = starts(SEG)
    for i, (src, a, b, what, subs) in enumerate(SEG, 1):
        d = b - a
        t0 = t_start[i - 1]
        if jumped(SEG, i - 1):
            what = f"{CUT_TAG}右上角标注 2 s；" + what
        rows.append(f"| {i} | {mmss(t0)}–{mmss(t0 + d)} | `{SRC[src]}` | {mmss(a)}–{mmss(b)} | {d:.1f} s | {what} | {' / '.join(s[2].replace(chr(10), '<br>') for s in subs) or '—'} |")
        for off, dur, text, *_ in subs:
            n += 1
            srt.append(f"{n}\n{ts(t0 + off)} --> {ts(t0 + min(off + dur, d))}\n{text}\n")
    t0 = total

    md = f"""# 剪辑方案（约 {t0 / 60:.1f} 分钟，总长 {t0:.1f} s）

    由 `tools/make_edit_plan.py` 生成，`tools/compose_video.py` 按本表直接合成成片（段间 0.2 s 交叉溶解、没有黑帧，表中"成片时间"已扣除重叠；同一条素材中间跳过一段时，右上角标注"（中间剪辑）"；背景音乐跨段连续，字幕烧进画面）；字幕文件 [subtitles.srt](subtitles.srt) 与本表同源，可直接导入剪映（时间按成片计）。
    素材：`takes/*.mp4` 是 `farm2 --render` 的渲染结果（1080 × 1920，60 fps，已含音效和音乐；五条都 matches the recording）。其中 t1_L1、t2_L2、t4_L3_deadlock 用加入 D52 兜底补位之前的提交 `53a70b5` 渲染（录制时的版本），t0、t5 用当前版本渲染，见 [SELF_REVIEW.md](../SELF_REVIEW.md) 第 1.4 节；亮点时间来自 `--render-log`。
    字幕里的模块名与 [ARCHITECTURE.md](../ARCHITECTURE.md) 一致。终端录屏是横屏，放进竖屏成片时建议居中加底色、放大到字能看清。

    | # | 成片时间 | 素材 | 素材内时间 | 时长 | 画面 | 字幕 |
    |---|---|---|---|---|---|---|
    """ + "\n".join(rows) + "\n"
    md = "\n".join(ln[4:] if ln.startswith("    ") else ln for ln in md.split("\n"))  # the template sits indented in main()
    (ROOT / "docs/video/EDIT_PLAN.md").write_text(md, encoding="utf-8")
    (ROOT / "docs/video/subtitles.srt").write_text("\n".join(srt), encoding="utf-8")
    print(f"{len(SEG)} segments, {n} subtitles, {t0:.1f} s")


if __name__ == "__main__":
    main()
