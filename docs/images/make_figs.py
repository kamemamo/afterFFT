#!/usr/bin/env python3
# マニュアル用の SVG 図を docs/images に書き出す（python3 docs/images/make_figs.py）
# スクリーンショット（*.jpg）は AE 2027 で撮ったもの。overview / params はそれを埋め込んで注釈を付ける
import base64
import math
import os

OUT = os.path.dirname(os.path.abspath(__file__))
FONT = "'Hiragino Sans','Hiragino Kaku Gothic ProN','Noto Sans JP','Yu Gothic',sans-serif"
MONO = "'SF Mono',Menlo,Consolas,monospace"
INK = "#1f2328"
SUB = "#57606a"
LINE = "#d0d7de"
ACCENT = "#e8590c"  # 注釈の色
BASS, MID, HIGH, CUSTOM = "#ff4d40", "#f2c200", "#3bb8f5", "#8c959f"


def svg(w, h, body, bg="#ffffff"):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
            f'width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="{FONT}">\n'
            f'<rect width="{w}" height="{h}" fill="{bg}"/>\n{body}\n</svg>\n')


def text(x, y, s, size=14, fill=INK, anchor="start", weight="normal", family=None):
    fam = f' font-family="{family}"' if family else ""
    return (f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" '
            f'font-weight="{weight}"{fam}>{s}</text>')


def save(name, content):
    with open(os.path.join(OUT, name), "w", encoding="utf-8") as f:
        f.write(content)
    print("wrote", name)


def embed(path):
    with open(os.path.join(OUT, path), "rb") as f:
        return "data:image/jpeg;base64," + base64.b64encode(f.read()).decode()


def badge(x, y, n):
    return (f'<circle cx="{x}" cy="{y}" r="14" fill="{ACCENT}"/>'
            + text(x, y + 5, n, 15, "#fff", "middle", "bold"))


# ------------------------------------------------------------------ 1. 仕組み
def flow():
    w, h = 980, 250
    b = []
    b.append('<defs><marker id="arr" markerWidth="10" markerHeight="10" refX="8" refY="5" orient="auto">'
             f'<path d="M0,0 L10,5 L0,10 z" fill="{SUB}"/></marker></defs>')
    boxes = [
        (20, "音声レイヤー", "曲や効果音"),
        (215, "Analyze ボタン", "周波数ごとの強さを計算"),
        (410, "出力スライダー", "1 フレームごとに 0〜100"),
        (605, "エクスプレッション", "スライダーの値を参照"),
        (800, "動かしたい値", "スケール・不透明度など"),
    ]
    bw, by, bh = 160, 40, 150
    for i, (x, title, sub) in enumerate(boxes):
        fill = "#fff4e6" if i == 1 else "#f6f8fa"
        stroke = ACCENT if i == 1 else LINE
        b.append(f'<rect x="{x}" y="{by}" width="{bw}" height="{bh}" rx="12" fill="{fill}" stroke="{stroke}" stroke-width="2"/>')
        b.append(text(x + bw / 2, by + 30, title, 16, INK, "middle", "bold"))
        b.append(text(x + bw / 2, by + bh - 16, sub, 12, SUB, "middle"))
        if i < len(boxes) - 1:
            b.append(f'<line x1="{x + bw + 4}" y1="{by + bh / 2}" x2="{x + bw + 30}" y2="{by + bh / 2}" '
                     f'stroke="{SUB}" stroke-width="2.5" marker-end="url(#arr)"/>')
    cy = by + 82
    # 波形
    x0 = 20 + 20
    pts = []
    for k in range(121):
        t = k / 120
        env = 0.35 + 0.65 * abs(math.sin(t * 9.5)) * (0.6 + 0.4 * math.sin(t * 40))
        pts.append(f"{x0 + t * 120:.1f},{cy - 26 * env * math.sin(t * 95):.1f}")
    b.append(f'<polyline points="{" ".join(pts)}" fill="none" stroke="{SUB}" stroke-width="1.5"/>')
    # 帯域のバー
    vals = [0.9, 0.75, 0.45, 0.6]
    cols = [BASS, MID, HIGH, CUSTOM]
    for i, (v, c) in enumerate(zip(vals, cols)):
        x = 215 + 30 + i * 27
        b.append(f'<rect x="{x}" y="{cy + 14 - 50 * v}" width="20" height="{50 * v}" fill="{c}" rx="2"/>')
    b.append(text(215 + bw / 2, cy + 30, "Bass Mid High Custom", 10, SUB, "middle"))
    # キーフレーム
    for i in range(7):
        x = 410 + 22 + i * 19
        yy = cy - 10 * math.sin(i * 1.3) + 4
        b.append(f'<path d="M{x},{yy - 7} L{x + 7},{yy} L{x},{yy + 7} L{x - 7},{yy} z" fill="#6e7781"/>')
    b.append(f'<line x1="422" y1="{cy + 26}" x2="558" y2="{cy + 26}" stroke="{LINE}" stroke-width="2"/>')
    # 式
    b.append(f'<rect x="618" y="{cy - 30}" width="134" height="56" rx="6" fill="#24292f"/>')
    b.append(text(626, cy - 10, 'effect(...)("Bass")', 11, "#a5d6ff", family=MONO))
    b.append(text(626, cy + 10, '[100+s, 100+s]', 11, "#ffa657", family=MONO))
    # 円が大きくなる
    b.append(f'<circle cx="850" cy="{cy}" r="16" fill="none" stroke="{BASS}" stroke-width="2" stroke-dasharray="4 3"/>')
    b.append(f'<circle cx="905" cy="{cy}" r="30" fill="{BASS}"/>')
    b.append(f'<line x1="870" y1="{cy}" x2="872" y2="{cy}" stroke="{SUB}" stroke-width="2" marker-end="url(#arr)"/>')
    b.append(text(w / 2, h - 18, "Analyze を押したときに一度だけ解析し、結果はキーフレームとして残る（再生中は計算しない）", 13, SUB, "middle"))
    save("flow.svg", svg(w, h, "\n".join(b)))


# ------------------------------------------------------------------ 2. 画面全体
def overview():
    iw, ih = 1372, 830
    s = 1000 / iw
    w, h = 1000, int(ih * s) + 60
    b = [f'<image x="0" y="0" width="{iw * s:.1f}" height="{ih * s:.1f}" xlink:href="{embed("overview.jpg")}"/>']

    def width(label):
        return sum(14 if ord(ch) > 0x2000 else 8.5 for ch in label) + 16

    def box(x, y, bw, bh, n, label, lx, ly):
        b.append(f'<rect x="{x * s:.1f}" y="{y * s:.1f}" width="{bw * s:.1f}" height="{bh * s:.1f}" rx="6" '
                 f'fill="none" stroke="{ACCENT}" stroke-width="3"/>')
        b.append(badge(lx, ly, n))
        b.append(f'<rect x="{lx + 18}" y="{ly - 13}" width="{width(label):.0f}" height="26" rx="5" fill="#fff" opacity="0.95"/>')
        b.append(text(lx + 26, ly + 5, label, 14, INK, weight="bold"))

    box(2, 59, 285, 528, "1", "エフェクトコントロール", 232, 110)
    box(150, 243, 115, 20, "2", "Analyze ボタン", 232, 184)
    box(2, 260, 285, 58, "3", "出力（Bass など）", 232, 222)
    box(535, 330, 338, 189, "4", "コンポジション", 560, 222)
    box(2, 785, 420, 20, "5", "afterFFT を適用したヌル", 330, 545)
    b.append(text(12, h - 22, "① 設定と出力　② 解析ボタン　③ 結果が入るスライダー　④ 結果で動く円とバー　⑤ エフェクトを適用したレイヤー", 13, SUB))
    save("overview.svg", svg(w, h, "\n".join(b)))


# ------------------------------------------------------------------ 3. パラメーター
def params():
    iw, ih = 290, 460
    s = 1.55
    pad_top = 20
    w, h = 1000, int(ih * s) + pad_top + 60
    b = [f'<image x="10" y="{pad_top}" width="{iw * s:.1f}" height="{ih * s:.1f}" xlink:href="{embed("params.jpg")}"/>']
    groups = [
        (50, 153, "解析の設定", "FFT の細かさ・下限（Floor）・なめらかさ"),
        (155, 291, "4 つの帯域の範囲（Hz）", "Bass / Mid / High / Custom の下端と上端"),
        (291, 351, "スペクトラム", "細かく分ける本数（Off / 8 / 16 / 32）と範囲"),
        (351, 366, "Analyze ボタン", "押すと解析してキーフレームを書き込む"),
        (366, 427, "出力: 4 つの帯域", "エクスプレッションで参照する値（0〜100）"),
        (427, 442, "出力: Band 1〜N", "スペクトラムの値。開くと本数ぶん並ぶ"),
        (442, 458, "Show Meter", "レイヤー上に値をバーで表示（確認用）"),
    ]
    x0 = 10 + iw * s + 14
    # 説明の位置: ブラケットの中央に置き、近すぎるものは下へずらす
    label_y = []
    for (y0, y1, _, _) in groups:
        mid = pad_top + (y0 + y1) / 2 * s
        if label_y and mid < label_y[-1] + 46:
            mid = label_y[-1] + 46
        label_y.append(mid)
    for i, (y0, y1, title, desc) in enumerate(groups):
        ya, yb = pad_top + y0 * s + 2, pad_top + y1 * s - 2
        mid = (ya + yb) / 2
        ly = label_y[i]
        color = ACCENT if i == 3 else "#0969da"
        b.append(f'<path d="M{x0},{ya} h8 V{yb} h-8" fill="none" stroke="{color}" stroke-width="2.5"/>')
        b.append(f'<polyline points="{x0 + 8},{mid} {x0 + 16},{mid} {x0 + 24},{ly} {x0 + 30},{ly}" fill="none" stroke="{color}" stroke-width="2"/>')
        b.append(text(x0 + 36, ly - 3, title, 15, INK, weight="bold"))
        b.append(text(x0 + 36, ly + 15, desc, 12, SUB))
    save("params.svg", svg(w, h, "\n".join(b)))


# ------------------------------------------------------------------ 4. 帯域
def bands():
    w, h = 980, 400
    x0, x1 = 90, 950

    def X(f):
        return x0 + (x1 - x0) * math.log10(f / 20) / 3

    b = []
    # 目盛り
    ticks = [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000]
    for f in ticks:
        lab = f"{f // 1000}k" if f >= 1000 else str(f)
        b.append(f'<line x1="{X(f):.1f}" y1="40" x2="{X(f):.1f}" y2="330" stroke="#eaeef2" stroke-width="1"/>')
        b.append(text(X(f), 352, lab, 12, SUB, "middle"))
    b.append(text((x0 + x1) / 2, 380, "周波数 (Hz)　※ 対数目盛り：右へ 1 目盛りごとに 2〜2.5 倍", 13, SUB, "middle"))

    def row(y, lo, hi, color, name, rng, note="", txtcol="#fff"):
        b.append(f'<rect x="{X(lo):.1f}" y="{y}" width="{X(hi) - X(lo):.1f}" height="34" rx="5" fill="{color}"/>')
        b.append(text(X(lo) + 8, y + 22, f"{name}　{rng}", 13, txtcol, weight="bold"))
        if note:
            b.append(text(X(hi) + 8, y + 22, note, 12, SUB))
        b.append(text(14, y + 22, "", 12))

    b.append(text(14, 30, "Frequency Bands（既定値）", 14, INK, weight="bold"))
    row(48, 20, 250, BASS, "Bass", "20–250", "キック・ベース")
    row(90, 250, 4000, MID, "Mid", "250–4000", "", INK)
    b.append(text(X(4000) - 8, 112, "ボーカル・ギター・スネア", 12, INK, "end"))
    row(132, 4000, 20000, HIGH, "High", "4k–20k", "", INK)
    b.append(text(X(4000) - 8, 154, "ハイハット・シンバル", 12, SUB, "end"))
    b.append(f'<rect x="{X(60):.1f}" y="174" width="{X(120) - X(60):.1f}" height="34" rx="5" fill="{CUSTOM}"/>')
    b.append(text(X(120) + 8, 196, "Custom　60–120", 13, INK, weight="bold"))
    b.append(text(X(120) + 150, 196, "キックだけを狙うなど、自由に決める", 12, SUB))

    b.append(text(14, 246, "Spectrum（既定: 16 本、40〜16000 Hz を対数で等分）", 14, INK, weight="bold"))
    n, lo, hi = 16, 40, 16000
    r = (hi / lo) ** (1 / n)
    for i in range(n):
        a, c = lo * r ** i, lo * r ** (i + 1)
        t = i / (n - 1)
        col = tuple(int(round(v)) for v in (
            255 * (1 - t) + 59 * t, 77 * (1 - t) + 184 * t, 64 * (1 - t) + 245 * t))
        b.append(f'<rect x="{X(a) + 1:.1f}" y="262" width="{X(c) - X(a) - 2:.1f}" height="44" rx="3" '
                 f'fill="rgb{col}"/>')
        b.append(text((X(a) + X(c)) / 2, 289, str(i + 1), 11, "#fff", "middle", "bold"))
    b.append(text(X(lo), 322, "Band 1", 11, SUB, "middle"))
    b.append(text(X(hi), 322, "Band 16", 11, SUB, "middle"))
    save("bands.svg", svg(w, h, "\n".join(b)))


# ------------------------------------------------------------------ 5. Floor
def floor():
    w, h = 980, 430
    top, bot = 60, 340  # 0 dB と -80 dB の位置

    def Y(db):
        return top + (bot - top) * (-db) / 80

    b = ['<defs><marker id="a2" markerWidth="10" markerHeight="10" refX="8" refY="5" orient="auto">'
         f'<path d="M0,0 L10,5 L0,10 z" fill="{SUB}"/></marker></defs>']
    # 左: 曲の帯域レベル
    ax = 90
    b.append(text(20, 30, "帯域の音量（dBFS）", 14, INK, weight="bold"))
    b.append(f'<line x1="{ax}" y1="{top}" x2="{ax}" y2="{bot}" stroke="{SUB}" stroke-width="1.5"/>')
    for db in range(0, -81, -20):
        b.append(f'<line x1="{ax - 5}" y1="{Y(db)}" x2="{ax}" y2="{Y(db)}" stroke="{SUB}"/>')
        b.append(text(ax - 10, Y(db) + 4, f"{db}", 12, SUB, "end"))
    LOUD, QUIET = "#cf222e", "#0969da"
    songs = [("音量の大きい曲", -20, -3, LOUD, 160), ("小さい曲", -42, -25, QUIET, 235)]
    for name, lo, hi, col, x in songs:
        b.append(f'<rect x="{x - 14}" y="{Y(hi)}" width="28" height="{Y(lo) - Y(hi)}" rx="4" fill="{col}" opacity="0.85"/>')
        b.append(text(x, Y(lo) + 20, name, 12, col, "middle", "bold"))
        b.append(text(x + 18, Y(hi) + 4, "最大", 11, col))

    def outcol(cx, title, sub, ranges, floorlines):
        # 出力 0〜100 の目盛り（高さは dB と同じ領域を使う）
        oy0, oy1 = top + 20, bot - 20

        def O(v):
            return oy1 - (oy1 - oy0) * v / 100

        b.append(text(cx + 60, 30, title, 15, INK, "middle", "bold"))
        b.append(text(cx + 60, 48, sub, 12, SUB, "middle"))
        b.append(f'<line x1="{cx}" y1="{oy0}" x2="{cx}" y2="{oy1}" stroke="{SUB}" stroke-width="1.5"/>')
        for v in (0, 50, 100):
            b.append(f'<line x1="{cx - 5}" y1="{O(v)}" x2="{cx}" y2="{O(v)}" stroke="{SUB}"/>')
            b.append(text(cx - 8, O(v) + 4, str(v), 11, SUB, "end"))
        for (lo, hi, col, dx) in ranges:
            b.append(f'<rect x="{cx + dx}" y="{O(hi)}" width="28" height="{O(lo) - O(hi)}" rx="4" fill="{col}" opacity="0.85"/>')
            b.append(text(cx + dx + 32, O(hi) + 4, f"{hi:.0f}", 11, col))
            b.append(text(cx + dx + 32, O(lo) + 4, f"{lo:.0f}", 11, col))
        return O

    # 中: 絶対 -60
    cx = 400
    outcol(cx, "Floor From Peak オフ（絶対）", "Floor -60 dB 〜 0 dB を 0〜100 に", [
        ((-20 + 60) / 60 * 100, (-3 + 60) / 60 * 100, LOUD, 20),
        ((-42 + 60) / 60 * 100, (-25 + 60) / 60 * 100, QUIET, 80)], None)
    b.append(text(cx + 60, bot + 30, "曲ごとに値の範囲がずれ、", 13, INK, "middle"))
    b.append(text(cx + 60, bot + 48, "大きい曲は上に、小さい曲は下に固まる", 13, INK, "middle"))
    # 右: 相対 -30
    cx = 720
    outcol(cx, "Floor From Peak オン（既定）", "各帯域の最大から 30 dB 下まで を 0〜100 に", [
        ((-20 + 33) / 30 * 100, 100, LOUD, 20),
        ((-42 + 55) / 30 * 100, 100, QUIET, 80)], None)
    b.append(text(cx + 60, bot + 30, "どちらの曲も同じ範囲になり、", 13, INK, "middle"))
    b.append(text(cx + 60, bot + 48, "設定を変えずに使い回せる", 13, INK, "middle"))
    # 矢印
    for x in (300, 620):
        b.append(f'<line x1="{x - 30}" y1="200" x2="{x + 10}" y2="200" stroke="{SUB}" stroke-width="2.5" marker-end="url(#a2)"/>')
    b.append(f'<line x1="600" y1="60" x2="600" y2="{bot + 50}" stroke="{LINE}" stroke-dasharray="5 5"/>')
    b.append(text(20, h - 12, "※ 例: 大きい曲の帯域が -20〜-3 dB、小さい曲が -42〜-25 dB で動くとき（正規化をかける前の値）", 12, SUB))
    save("floor.svg", svg(w, h, "\n".join(b)))


# ------------------------------------------------------------------ 6. バーの原点
def origin():
    w, h = 760, 260
    b = []
    base = 200

    def panel(x, title, ok):
        b.append(text(x + 150, 28, title, 15, INK, "middle", "bold"))
        b.append(f'<line x1="{x + 20}" y1="{base}" x2="{x + 280}" y2="{base}" stroke="{LINE}" stroke-width="2"/>')
        for i, v in enumerate([0.3, 0.7, 1.0]):
            bx = x + 50 + i * 75
            hh = 140 * v
            if ok:
                y = base - hh
                oy = base
            else:
                y = base - 70 - hh / 2
                oy = base - 70
            b.append(f'<rect x="{bx}" y="{y}" width="40" height="{hh}" rx="3" fill="{BASS if ok else "#8c959f"}"/>')
            b.append(f'<circle cx="{bx + 20}" cy="{oy}" r="5" fill="#fff" stroke="{ACCENT}" stroke-width="2.5"/>')
        b.append(text(x + 150, base + 30, "○ = レイヤーの原点（スケールの中心）", 12, SUB, "middle"))

    panel(20, "原点が中央だと上下に伸びる", False)
    panel(420, "原点を下端にすると上に伸びる", True)
    save("bar-origin.svg", svg(w, h, "\n".join(b)))


if __name__ == "__main__":
    flow()
    overview()
    params()
    bands()
    floor()
    origin()
