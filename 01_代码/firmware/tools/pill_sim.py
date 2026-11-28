# -*- coding: utf-8 -*-
"""
乐伴 · 吃药提醒逻辑仿真器 v2（与 leban_pill.ino v2 同步）
验证：到点触发 / 重复提醒 / 确认窗口 / 延后 / 静默 / 免打扰 / 漏服 / 跨天
用法：python pill_sim.py
"""
SLOTS = [(8, 0), (12, 30), (19, 0)]
REPEAT = 300          # 普通重复间隔 5 分钟
WIN = 60
SILENT = 30 * 60
MAX_RING = 3
DND_S, DND_E = 22, 7
LATE_MIN = 120
DEFER = 600            # "等一会儿"延后 10 分钟

A = {1: "A1 该吃药啦", 2: "A2 记得吃药哦，我再提醒一次",
     3: "A3 好的，已记录", 4: "A4 今天的提醒已关闭",
     5: "A5 好的", 6: "A6 记得吃药哦，我最后提醒一次"}


class Sim:
    def __init__(self, slots=None):
        self.slots = slots or SLOTS
        self.st = "IDLE"
        self.slot = -1
        self.cnt = 0
        self.done = [False] * 3
        self.mute = [False] * 3
        self.miss = [False] * 3
        self.first = {}
        self.t_ring = 0
        self.t_silent = 0
        self.defer = 0
        self.muted = False
        self.t = 0
        self.log = []

    def ev(self, m):
        hh, mm, ss = self.t // 3600, (self.t % 3600) // 60, self.t % 60
        self.log.append("  %02d:%02d:%02d  %s" % (hh, mm, ss, m))

    def dnd(self):
        return self.t // 3600 >= DND_S or self.t // 3600 < DND_E

    def start_ring(self, i):
        self.muted = self.dnd()
        if self.muted:
            self.ev("槽%d 到点，22:00-07:00 免打扰 → 静音提醒（屏幕仍显示提醒表情）" % (i + 1))
        self.slot = i
        self.cnt = 1
        self.t_ring = self.t
        self.defer = 0
        self.st = "RINGING"
        self.first.setdefault(i, self.t)
        self.st = "RINGING"
        if self.muted: self.ev("  第1次（静音）")
        else:          self.ev("播 %s（第1次）" % A[1])

    def on_key(self, k):
        if k in (1, 2, 3):
            in_win = True if self.defer else (self.t - self.t_ring <= WIN)
            if self.st == "RINGING" and in_win:
                self.done[self.slot] = True
                self.t_silent = self.t + SILENT
                self.st = "TAKEN"
                self.defer = 0
                if self.muted:
                    self.ev("用户「知道了」→ 已记录（夜间静音，不播报），静默 %d 分钟" % (SILENT // 60))
                else:
                    self.ev("用户「知道了」→ 播 %s，静默 %d 分钟" % (A[3], SILENT // 60))
                self.slot = -1
            else:
                self.ev("用户确认，但不在窗口内 → 忽略")
        elif k == 4:
            if self.st == "RINGING":
                self.defer = self.t + DEFER
                self.ev("用户「等一会儿」→ 播 %s，10 分钟后继续（已播%d次）"
                        % (A[5], self.cnt))
        elif k == 5:
            for i in range(3):
                if not self.miss[i]:
                    self.done[i] = True
            self.st = "IDLE"
            self.slot = -1
            self.defer = 0
            self.ev("用户「取消提醒」→ 播 %s，今天剩余时段全关" % A[4])

    def step(self, fire=None):
        now_min = self.t // 60

        if self.st == "IDLE":
            for i in range(3):
                if self.done[i] or self.mute[i] or self.miss[i]:
                    continue
                sm = self.slots[i][0] * 60 + self.slots[i][1]
                if sm <= now_min < sm + LATE_MIN:
                    self.start_ring(i)
                    break

        if self.st == "RINGING":
            if self.defer:
                if self.t >= self.defer:
                    self.defer = 0
                    self.t_ring = self.t
                    if self.cnt >= MAX_RING:
                        self.ev("延后到期但已播满 %d 次 → 判【漏服】，本时段不再提醒" % MAX_RING)
                        self.miss[self.slot] = True
                        self.st = "IDLE"
                        self.slot = -1
                    else:
                        self.cnt += 1
                        if self.muted:
                            self.ev("延后到期 → 第%d次（静音）" % self.cnt)
                        else:
                            self.ev("延后到期 → 第%d次 播 %s"
                                    % (self.cnt, A[6] if self.cnt >= MAX_RING else A[2]))
            elif self.t - self.t_ring >= REPEAT:
                if self.cnt < MAX_RING:
                    self.cnt += 1
                    self.t_ring = self.t
                    self.ev("未确认 → 第%d次 播 %s"
                            % (self.cnt, A[6] if self.cnt >= MAX_RING else A[2]))
                else:
                    if self.muted:
                        self.ev("播满 3 次未确认 → 夜间静音，只记“提醒过”，不判漏服")
                    else:
                        self.ev("播满 3 次仍无确认 → 判【漏服】，本时段不再提醒")
                        self.miss[self.slot] = True
                    self.muted = False
                    self.st = "IDLE"
                    self.slot = -1

        if self.st == "TAKEN" and self.t > self.t_silent:
            self.ev("静默结束 → 回 IDLE")
            self.st = "IDLE"

        if fire:
            self.on_key(fire)

        self.t += 1


def run(title, slots=None, script=None):
    """script: {槽号: [(延迟秒, 按键号), ...]}，延迟相对该槽首次播报"""
    script = script or {}
    s = Sim(slots)
    print("\n=== %s ===" % title)
    pending = {k: list(v) for k, v in script.items()}

    for _ in range(24 * 3600):
        fire = None
        if s.st == "RINGING" and s.slot in pending and pending[s.slot]:
            d, key = pending[s.slot][0]
            base = s.first.get(s.slot)
            if base is not None and s.t >= base + d:
                pending[s.slot].pop(0)
                fire = key
        s.step(fire)

    for line in s.log:
        print(line)
    mark = ["✓" if s.done[i] else ("漏" if s.miss[i] else "✗") for i in range(3)]
    print("  收尾：槽1=%s 槽2=%s 槽3=%s" % (mark[0], mark[1], mark[2]))


if __name__ == "__main__":
    print("=" * 64)
    print(" 乐伴 · 吃药提醒 状态机仿真 v2（与固件 v2 同步）")
    print(" 08:00/12:30/19:00 · 重复 60s×3 · 窗口 60s · 静默 30min")
    print(" 免打扰 22:00-07:00 · 延后 10min · 超过 2h 不再补播")
    print("=" * 64)

    run("场景1 正常：三顿都当场确认", script={0: [(3, 1)], 1: [(3, 1)], 2: [(3, 1)]})
    run("场景2 重复提醒：5 分钟一次，第 3 次播完才确认", script={0: [(605, 1)], 1: [(3, 1)], 2: [(3, 1)]})
    run("场景3 漏服：12:30 完全没人理", script={0: [(3, 1)], 2: [(3, 1)]})
    run("场景4 免打扰：19:00 换成 23:10", slots=[(8, 0), (12, 30), (23, 10)],
        script={0: [(3, 1)], 1: [(3, 1)], 2: [(3, 1)]})
    run("场景5 取消：08:00 说「取消提醒」", script={0: [(2, 5)]})
    run("场景6 延后：08:00 说「等一会儿」，10 分钟后再说「知道了」",
        script={0: [(2, 4), (605, 1)], 1: [(3, 1)], 2: [(3, 1)]})
    run("场景7 延后后一直不确认：验证延后也是最多 3 次",
        script={0: [(2, 4)], 1: [(3, 1)], 2: [(3, 1)]})
