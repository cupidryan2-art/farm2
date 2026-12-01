#!/usr/bin/env python3
"""Writes docs/video/EDIT_PLAN.md and docs/video/subtitles.srt from one segment list, so the
cut list and the subtitle times always agree. Source times are seconds in the rendered takes
(takes/*.mp4, from farm2 --render) and takes/terminal.mov; highlight times come from
farm2 --render-log (takes/*.highlights.txt)."""
import pathlib
ROOT = pathlib.Path(__file__).resolve().parent.parent

# (source, in, out, what is on screen, [(offset within the segment, duration, subtitle)])
SEG = [
    ("title", 0.0, 2.0, "片头标题卡：Farm 二测 · 环形轨道模式 / C++17 + raylib · 邱睿劼", []),
    ("t1_L1", 0.0, 16.0, "L1 开局、点车、车经过内圈收集；2.9 s 第一次补给飞入",
     [(0, 6, "L1 教学关：车经过内圈时收集同色水果（RuleEngine::moveTrack → resolveContacts）"),
      (6, 6, "收走后沿径向补位，屏幕外补给池飞入（RefillPlanner：plan → commit 事务）"),
      (12, 4, "点车即预占名额，x/5 牌子绑定名额状态（SlotManager）")]),
    ("t1_L1", 20.0, 26.0, "21.3 s 补给飞入 6 个",
     [(0, 6, "补位按依赖顺序播放，水果落位后才可收集（readyTick）")]),
    ("t1_L1", 59.0, 65.8, "62.2 s 胜利面板",
     [(0, 6.8, "L1 胜利：场上和补给池都收完（教学关不限时）")]),
    ("t2_L2", 0.0, 4.0, "1.5 s 切回 ×1，1.9 s 切到 ×2",
     [(0, 4, "×1 / ×2 只是表现层倍率，规则逐 tick 相同（ctest speed_x1_x2_identical）")]),
    ("t2_L2", 7.0, 25.0, "8.5 s 飞碟，14.7 s 刷新，21.1 s 抓钩",
     [(0, 6, "飞碟：吊起被挡住的车，无视遮挡、仍占名额（IPropHandler）"),
      (6, 6, "刷新：同尺寸的车之间打乱颜色，每色容量不变"),
      (12, 6, "抓钩：把候车位上的车放进暂存位，腾出名额（SlotManager）")]),
    ("t2_L2", 44.0, 50.0, "46.9 s 补给飞入",
     [(0, 6, "补给池持续补入；顶栏剩余数 = 场上 + 补给池（BoardModel）")]),
    ("t2_L2", 70.0, 80.0, "71.1 s 最后 10 秒，76.1 s 超时失败，78.5 s 复活",
     [(0, 5, "最后 10 秒：倒计时变红、每秒滴答（TimerTick → EventBus → AudioView）"),
      (5, 5, "超时失败 → 看广告复活 +30 秒（IGameHost::requestRevive）")]),
    ("t2_L2", 92.0, 97.0, "93.5 s 第二次超时，95.1 s 再复活",
     [(0, 5, "第二次超时，再复活一次：每关 2 次，超时和死局共用")]),
    ("t2_L2", 102.0, 106.9, "103.0 s 胜利",
     [(0, 4.9, "L2 胜利（复活过，最多两星）")]),
    ("t4_L3_deadlock", 0.0, 16.0, "L3 开局（7 色、每圈 3 段）；10.4 s 死局失败，13.8 s 复活",
     [(0, 8, "L3 困难：7 种颜色，急需颜色埋在停车场深处"),
      (8, 8, "死局：只在全场静止、无车可用时判定 → 复活 +1 名额")]),
    ("t4_L3_deadlock", 17.0, 21.0, "17.5 s 飞碟",
     [(0, 4, "用飞碟挖出埋在深处的急需颜色")]),
    ("t4_L3_deadlock", 72.0, 76.0, "73.4 s 超时，74.8 s 复活",
     [(0, 4, "超时 → 复活（本关第 2 次）")]),
    ("t4_L3_deadlock", 83.0, 95.7, "84.8 s 最后 10 秒，89.8 s 第三次失败，面板提示复活次数已用完",
     [(0, 6, "最后 10 秒……"), (6, 6.7, "第三次失败：复活次数已用完，只能重试")]),
    ("t5_engineering", 1.0, 10.0, "1.9 s F1 调试面板打开",
     [(0, 9, "F1 调试面板：轨道中心线、接触点、冲突区、实时路线（默认关闭）")]),
    ("t5_engineering", 11.0, 14.0, "12.1 s F2 → 顶部",
     [(0, 3, "F2 切换面板位置：顶部")]),
    ("t5_engineering", 25.0, 29.0, "25.9 s 只显示调试线，27.0 s 底部，27.8 s 顶部",
     [(0, 4, "只显示调试线 / 底部 / 顶部；按键也录进输入文件")]),
    ("t5_engineering", 30.0, 33.0, "31.4 s 存档",
     [(0, 3, "存档：完整局面写进快照（Snapshot）")]),
    ("t5_engineering", 39.0, 43.0, "40.3 s 读档",
     [(0, 4, "读档后继续 = 从未存档（ctest load_state_continues_L1）")]),
    ("terminal", 0.0, 4.0, "开始跑 ctest",
     [(0, 4, "ctest：27 项测试")]),
    ("terminal", 40.0, 44.0, "ctest 滚动（回放、×1/×2、音效、录制渲染）",
     [(0, 4, "通过真实点击路径回放整局；×1 / ×2 逐 tick 一致；同一录制渲染两次逐帧相同")]),
    ("terminal", 89.0, 93.0, "100% tests passed out of 27",
     [(0, 4, "27 项全部通过")]),
    ("terminal", 104.0, 112.0, "farm_sim L2 fast 100 局",
     [(0, 8, "farm_sim：快速玩家（1 秒反应、带时限）L2 失败率 43%")]),
    ("terminal", 117.0, 121.0, "farm_sim L3 fast 100 局",
     [(0, 4, "L3 失败率 59%")]),
    ("terminal", 132.0, 136.8, "farm_sim L2 求解器",
     [(0, 4.8, "求解器证明 L2 能清空停车场：最短 35 步")]),
    ("architecture.png", 0.0, 15.0, "docs/images/architecture.png 静帧（可缓慢推近）",
     [(0, 5, "架构：core 纯 C++17（不依赖引擎）· view 表现层 · app 宿主"),
      (5, 5, "规则固定 60 tick/s，EventBus 只通知，表现层插值"),
      (10, 5, "源码与文档：README 交付索引 · docs/ARCHITECTURE.md")]),
]

SRC = {"title": "（标题卡，tools/compose_video.py 生成）", "t1_L1": "takes/t1_L1.mp4", "t2_L2": "takes/t2_L2.mp4", "t4_L3_deadlock": "takes/t4_L3_deadlock.mp4",
       "t5_engineering": "takes/t5_engineering.mp4", "terminal": "takes/terminal.mov",
       "architecture.png": "docs/images/architecture.png"}

def ts(t, sep=","):
    ms = int(round(t * 1000)); h, ms = divmod(ms, 3600000); m, ms = divmod(ms, 60000); s, ms = divmod(ms, 1000)
    return f"{h:02d}:{m:02d}:{s:02d}{sep}{ms:03d}"
def mmss(t):
    return f"{int(t // 60)}:{t % 60:04.1f}"

def main():
    rows, srt, t0, n = [], [], 0.0, 0
    for i, (src, a, b, what, subs) in enumerate(SEG, 1):
        d = b - a
        rows.append(f"| {i} | {mmss(t0)}–{mmss(t0 + d)} | `{SRC[src]}` | {mmss(a)}–{mmss(b)} | {d:.1f} s | {what} | {' / '.join(s for _, _, s in subs) or '—'} |")
        for off, dur, text in subs:
            n += 1
            srt.append(f"{n}\n{ts(t0 + off)} --> {ts(t0 + min(off + dur, d))}\n{text}\n")
        t0 += d

    md = f"""# 剪辑方案（约 {t0 / 60:.1f} 分钟，总长 {t0:.1f} s）

    由 `tools/make_edit_plan.py` 生成，`tools/compose_video.py` 按本表直接合成成片（段间 0.2 s 淡入淡出，背景音乐跨段连续，字幕烧进画面）；字幕文件 [subtitles.srt](subtitles.srt) 与本表同源，可直接导入剪映（时间按成片计）。
    素材：`takes/*.mp4` 是 `farm2 --render` 的渲染结果（1080 × 1920，60 fps，已含音效和音乐；四条都 matches the recording）；亮点时间来自 `--render-log`。
    字幕里的模块名与 [ARCHITECTURE.md](../ARCHITECTURE.md) 一致。终端录屏是横屏，放进竖屏成片时建议居中加底色、放大到字能看清。

    | # | 成片时间 | 素材 | 素材内时间 | 时长 | 画面 | 字幕 |
    |---|---|---|---|---|---|---|
    """ + "\n".join(rows) + "\n"
    (ROOT / "docs/video/EDIT_PLAN.md").write_text(md, encoding="utf-8")
    (ROOT / "docs/video/subtitles.srt").write_text("\n".join(srt), encoding="utf-8")
    print(f"{len(SEG)} segments, {n} subtitles, {t0:.1f} s")


if __name__ == "__main__":
    main()
