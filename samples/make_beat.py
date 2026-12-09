#!/usr/bin/env python3
"""サンプル用のビート（sample-beat.wav）を作る。

外部の音源を使わず、キック・スネア・ハイハット・ベース・リードをその場で合成する。
帯域ごとの動きが分かりやすいように、小節ごとに楽器を足していく構成にしている。

  1〜2 小節: キックとハイハット
  3〜4 小節: ベースが入る
  5〜8 小節: スネアとリードが入る
  9 小節:    ブレイク（リードとハイハットだけ）
  10〜11 小節: 全部
  12 小節:   キック 1 発で終わる

使い方: python3 make_beat.py [出力ファイル]
"""
import math
import random
import struct
import sys
import wave

RATE = 48000
BPM = 120
BEAT = 60 / BPM            # 1 拍の秒数
BAR = BEAT * 4
BARS = 12
LENGTH = BAR * BARS

N = int(LENGTH * RATE)
mix = [0.0] * N
rng = random.Random(1)


def add(start_sec, samples, gain):
    i0 = int(start_sec * RATE)
    for i, v in enumerate(samples):
        j = i0 + i
        if j >= N:
            break
        mix[j] += v * gain


def kick():
    out, phase = [], 0.0
    for i in range(int(0.35 * RATE)):
        t = i / RATE
        freq = 45 + 110 * math.exp(-t * 30)       # 155 Hz から 45 Hz へ下がる
        phase += 2 * math.pi * freq / RATE
        out.append(math.sin(phase) * math.exp(-t * 9))
    return out


def snare():
    out = []
    for i in range(int(0.22 * RATE)):
        t = i / RATE
        noise = rng.uniform(-1, 1) * math.exp(-t * 22)
        body = math.sin(2 * math.pi * 190 * t) * math.exp(-t * 30)
        out.append(0.7 * noise + 0.5 * body)
    return out


def hihat(length):
    # 白色雑音の差分で低い成分を落とし、高音だけにする
    out, prev = [], 0.0
    for i in range(int(length * RATE)):
        t = i / RATE
        n = rng.uniform(-1, 1)
        out.append((n - prev) * 0.5 * math.exp(-t * (60 if length < 0.1 else 14)))
        prev = n
    return out


def bass_note(freq, length):
    out = []
    for i in range(int(length * RATE)):
        t = i / RATE
        env = min(1.0, t * 200) * math.exp(-t * 12)
        # 基音と 2 倍音（低音域に収まる）
        v = math.sin(2 * math.pi * freq * t) + 0.35 * math.sin(4 * math.pi * freq * t)
        out.append(v * env)
    return out


def lead_note(freq, length):
    out = []
    for i in range(int(length * RATE)):
        t = i / RATE
        env = min(1.0, t * 300) * math.exp(-t * 20)
        # 奇数倍音を重ねた四角波に近い音（中音域）
        v = sum(math.sin(2 * math.pi * freq * k * t) / k for k in (1, 3, 5, 7))
        out.append(v * env)
    return out


def note_hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12)


KICK, SNARE = kick(), snare()
HAT_CLOSED, HAT_OPEN = hihat(0.06), hihat(0.25)

bass_line = [33, 33, 45, 33, 36, 36, 38, 40]          # A1 を中心にした 8 分音符
lead_line = [69, 72, 76, 72, 74, 77, 81, 77,          # A4 からのアルペジオ（16 分音符）
             72, 76, 79, 76, 71, 74, 79, 74]

for bar in range(BARS):
    t0 = bar * BAR
    last = bar == BARS - 1
    brk = bar == 8
    if last:
        add(t0, KICK, 0.9)
        break
    for beat in range(4):
        tb = t0 + beat * BEAT
        if not brk:
            add(tb, KICK, 0.9)
        if bar >= 4 and beat in (1, 3) and not brk:
            add(tb, SNARE, 0.45)
    for e in range(8):
        te = t0 + e * BEAT / 2
        if e % 2 == 1 and bar >= 4:
            add(te, HAT_OPEN, 0.22)
        else:
            add(te, HAT_CLOSED, 0.3)
        if bar >= 2 and not brk:
            add(te, bass_note(note_hz(bass_line[e]), BEAT / 2), 0.45)
    if bar >= 4:
        for s in range(16):
            ts = t0 + s * BEAT / 4
            add(ts, lead_note(note_hz(lead_line[s]), BEAT / 4), 0.12)

peak = max(abs(v) for v in mix)
scale = 0.89 / peak                                   # 約 -1 dBFS にそろえる

out = sys.argv[1] if len(sys.argv) > 1 else "sample-beat.wav"
with wave.open(out, "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(b"".join(struct.pack("<h", int(v * scale * 32767)) for v in mix))
print(f"{out}: {LENGTH:.1f} 秒, {RATE} Hz, モノラル")
