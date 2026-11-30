#!/usr/bin/env python3
"""gen_adjust_assets.py - 輝度調整画面(docs/design.md §15.5、Phase 8a)のアセットとプレビューの生成。

  python tools/gen_adjust_assets.py                 # プレビュー PNG を tools/assets/adjust/preview に出す
  python tools/gen_adjust_assets.py --check         # ファイルを書かない。検査と ROM の内訳の表示だけ(失敗 = 終了コード 1)
  --preview-dir DIR   既定 tools/assets/adjust/preview
  --states-dir DIR    既定 tests/host/data/states(A0.state〜A7.state。設計 §15.5)
  --emit-c8 DIR       8 状態を Python の描画のまま 512x272x8bit の A0.c8〜A7.c8(と adj.pal)に書く(H-B6 ⑤ の突き合わせ用)
  --font PATH         既定 C:\\Windows\\Fonts\\NotoSansJP-VF.ttf
  --emit-c            C の生成物(adj_assets.h adj_data.c)を --out-dir(既定 src/app)に書く
  --out-dir DIR       --emit-c の出力先

色・座標・文言はすべてこのファイルの表(設計 §15.5)。乱数・時刻を使わない(再実行で同じ出力)。Pillow と numpy が必要。
プレビューの画素は、パネルに出る色(パレットの RGB565 を RGB888 へ複製)。株価・時計の生成ツールから部品を import するだけで、そちらは変えない。
描画の規則(C の ui_render_adj が同じことをする):
  ① 全画素を書く ② 平らな矩形は index の塗り ③ 文字は A8 を 16 段(lv33 = (a8+4)>>3 を l = (lv33*16+16)>>5)の ramp で重ねる
  ④ ボタンは「縁色の矩形 → 縁の外の角 4 枚(A8。縁色 -> 下の色の 8 段 ramp)→ 内側の矩形 → 内側の角 4 枚(内側の色 -> 縁色)」
"""
import argparse
import hashlib
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))     # python -I はスクリプトのフォルダを足さない

import numpy as np
from PIL import Image, ImageDraw

import gen_clock_assets as K
import gen_stock_assets as G
from gen_stock_assets import Fonts, W, H, S, contrast, hexrgb, mix565, pal_argb, panel_rgb, rgb565

LEFT, CENTER = 0, 1

# ---- 色(設計 §15.5。配色はここだけ。BACK_ON は設計にない「戻る」の押下色 = 追加)----
COL = dict(BG="#0B1220", HDR="#16213A", ROW="#1A2540", BTN="#2C4A7C", BTN_ON="#3A62A6", DIS="#222B40", EDGE="#5C7DB8",
           OK="#245C44", OK_ON="#2F7F5E", BACK="#7A2E3A", BACK_ON="#A0404F", ACC="#F0B840", SEL="#5FA8FF", BAR="#5FA8FF",
           BARBG="#2A3454", WHITE="#F4F7FF", DIM="#8DA0C4")
# (前景, 地) の文字の ramp(16 段)。設計 §15.5 のコントラストの表の組 + 追加分(白/OK_ON、白/BACK_ON)
TEXT_RAMPS = (("WHITE", "HDR"), ("WHITE", "ROW"), ("DIM", "ROW"), ("WHITE", "BTN"), ("WHITE", "BTN_ON"), ("DIM", "DIS"),
              ("WHITE", "OK"), ("WHITE", "OK_ON"), ("WHITE", "BACK"), ("WHITE", "BACK_ON"))
BTN_FILLS = ("BTN", "BTN_ON", "OK", "OK_ON", "BACK", "BACK_ON")      # 縁(EDGE)つきのボタンの色
CORNER_N = 8                                                          # 角の ramp の段数
TEXT_N = 16

# ---- レイアウト(設計 §15.5 の座標表。動かすのはここだけ)----
HDR_H = 44
TITLE_X, TITLE_BASE = 14, 29
BTN_OK, BTN_BACK = (232, 4, 112, 36), (356, 4, 116, 36)               # 見える矩形 x, y, w, h
HIT_OK, HIT_BACK = (226, 0, 350, 44), (350, 0, 480, 44)               # 当たり判定 x0, y0, x1, y1(右・下は含まない)
HDR_LABEL_BASE = 29
ROW_X, ROW_W, ROW_H, ROW_PITCH, ROW_Y = 8, 464, 52, 56, 48            # Y0 = 48 + 56 i
BAND_W, FRAME_W = 6, 2
LABEL_X, LABEL_BASE, HINT_GAP, NAME_ADV = 22, 33, 8, 20                 # NAME_ADV = 時間帯名(朝昼夕夜)の送り幅
MINUS, PLUS = (152, 4, 64, 44), (324, 4, 64, 44)                      # x, Y0 からの y, w, h
HIT_LABEL_X, HIT_MINUS_X, HIT_PLUS_X = (0, 144), (144, 224), (316, 396)
VAL_CX, VAL_BASE = 270, 37
BAR = (400, 20, 64, 12)
EDGE_W, R_OUT, R_IN = 2, 8, 6                                         # ボタンの縁の太さと、角の半径(外・内)。R_OUT = 0 で四角
NAMES = "朝昼夕夜"
T_MORN, T_DAY, T_EVE, T_NIGHT = 420, 540, 1020, 1320                  # APP_BRIGHT_T_*(分。bright_core.h の既定と同じ。60 の倍数・昇順であること)
MIN_PCT = (5, 5, 5, 0)                                                # 時間帯ごとの最小(夜だけ 0)
BTN_IDS = dict(minus=0, plus=4, ok=8, back=9)                         # adj.pressed の番号: 0..3 = 行の「−」、4..7 = 行の「+」、8 = 確認、9 = 戻る、255 = なし

CH20 = "0123456789時〜朝昼夕夜輝度の調整戻る確認"                        # 25 字(設計 §15.5「字」)
CH30 = "0123456789+\u2212%"                                           # 株価画面の F30(30px・太さ 700)の字。ROM には数えない(株価の ui_glyphs を使う)
KEYS = ("scr", "adj.v0", "adj.v1", "adj.v2", "adj.v3", "adj.cur", "adj.sel", "adj.pressed", "adj.preview")
TITLES = ("A0 昼・既定値(70/100/45/5)", "A1 夜(今)・選択 = 夜", "A2 夜 0%(−が無効)", "A3 朝 5%(−が無効)", "A4 夜 100%(+が無効)",
          "A5 「+」を押下中(夕)", "A6 確認のプレビュー中", "A7 時刻未同期(今の時間帯なし)")
NSTATE = 8


def extras():
    """参考(契約外)。設計の A0〜A7 に無い見え方を 1 枚で見る。状態ファイルは作らない"""
    def st(v, cur, sel, pressed=255, preview=0):
        return {"scr": 2, "adj.v0": v[0], "adj.v1": v[1], "adj.v2": v[2], "adj.v3": v[3], "adj.cur": cur, "adj.sel": sel, "adj.pressed": pressed, "adj.preview": preview}
    d = (70, 100, 45, 5)
    return (("X0 全て最大(+ が全部無効)", st((100, 100, 100, 100), 0, 0)), ("X1 全て最小(− が全部無効)", st((5, 5, 5, 0), 3, 3)),
            ("X2 今 = 朝・選択 = 朝", st(d, 0, 0)), ("X3 今 = 夕・選択 = 夕", st(d, 2, 2)),
            ("X4 「−」を押下中(朝)", st(d, 0, 0, BTN_IDS["minus"] + 0)), ("X5 「確認」を押下中", st(d, 1, 1, BTN_IDS["ok"])),
            ("X6 「戻る」を押下中", st(d, 1, 1, BTN_IDS["back"])), ("X7 桁数(5 / 100 / 45 / 0)", st((5, 100, 45, 0), 3, 1)))


def hours():
    h = [t // 60 for t in (T_MORN, T_DAY, T_EVE, T_NIGHT)]
    return ["%d〜%d時" % (h[i], h[(i + 1) % 4]) for i in range(4)]


def c565(n):
    return rgb565(hexrgb(COL[n]))


def hex565(n):
    r, g, b = (int(x) for x in panel_rgb(np.array([c565(n)]))[0])
    return "#%02X%02X%02X" % (r, g, b)


# ------------------------------------------------------------------ 全アセット
def make_masks(r):
    """角 4 枚(r x r)。半径 r の円の外側の濃度(外側 = 255)。左上・右上・左下・右下"""
    im = Image.new("L", (2 * r * S, 2 * r * S), 0)
    ImageDraw.Draw(im).ellipse([0, 0, 2 * r * S - 1, 2 * r * S - 1], fill=255)
    inv = 255 - np.asarray(im.resize((2 * r, 2 * r), Image.BOX), dtype=np.uint8)
    return [inv[:r, :r].copy(), inv[:r, r:].copy(), inv[r:, :r].copy(), inv[r:, r:].copy()]


def ramp_specs():
    """文字の ramp((地, 前景, 段数))と、角の ramp。順序が決まっている(パレットの並びになる)"""
    sp = [(bg, fg, TEXT_N) for fg, bg in TEXT_RAMPS]
    outs = (("EDGE", "ROW"), ("EDGE", "HDR"), ("DIS", "ROW"))             # 縁の外の角: 縁色 -> 下の色(無効のボタンは縁なし = 自分の色 -> 下の色)
    sp += [(a, b, CORNER_N) for a, b in outs] + [(f, "EDGE", CORNER_N) for f in BTN_FILLS]
    return sp


def build(fonts):
    a = {}
    K.FONTS["FADJ"] = (20, 700, CH20)                                     # 時計の bake_font を字の集合だけ変えて使う(株価・時計の生成物は変わらない)
    pool, tab20 = bytearray(), []
    for (w, h, bx, by, adv, data) in K.bake_font(fonts, "FADJ"):
        tab20.append((len(pool), w, h, bx, by, adv))
        pool += data
    used = {G.GLYPH_CHARS.index(c) for c in CH30}
    _, g30 = G.build_font(fonts, 30, 700, used)
    pool30, tab30 = bytearray(), []
    for c in CH30:
        w, h, bx, by, adv, data = g30[G.GLYPH_CHARS.index(c)]
        tab30.append((len(pool30), w, h, bx, by, adv))
        pool30 += data
    a["fonts"] = {"F20": dict(chars=CH20, tab=tab20, pool=bytes(pool)), "F30": dict(chars=CH30, tab=tab30, pool=bytes(pool30))}
    pal, idx = [], {}

    def put(v):
        v = int(v)
        if v not in idx:
            idx[v] = len(pal)
            pal.append(v)
        return idx[v]
    a["I"] = {n: put(c565(n)) for n in COL}
    a["ramp"] = {}
    for bg, fg, n in ramp_specs():
        a["ramp"][(bg, fg, n)] = [a["I"][bg]] + [put(mix565(c565(bg), c565(fg), 32 * l // n)) for l in range(1, n + 1)]
    a["used_n"] = len(pal)
    a["pal565"] = np.array(pal + [c565("BG")] * (256 - len(pal)), dtype=np.uint16)
    a["pal"] = [pal_argb(int(p)) for p in a["pal565"]]
    a["mask_out"], a["mask_in"] = make_masks(R_OUT) if R_OUT else [], make_masks(R_IN) if R_OUT else []
    return a


def digest(a, renders):
    h = hashlib.sha256()
    h.update(a["pal565"].tobytes())
    for f in a["fonts"].values():
        h.update(f["pool"])
        h.update(repr(f["tab"]).encode())
    for m in a["mask_out"] + a["mask_in"]:
        h.update(m.tobytes())
    h.update(repr(sorted(a["ramp"].items())).encode())
    for r in renders:
        h.update(r.tobytes())
    return h.hexdigest()


# ------------------------------------------------------------------ 状態(設計 §15.5)
def parse_state(path):
    v = {}
    with open(path, encoding="utf-8") as f:
        for ln, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            k, _, n = line.partition("=")
            k = k.strip()
            if k not in KEYS:
                raise SystemExit("%s:%d: 未知のキー %s" % (path, ln, k))
            v[k] = int(n)
    miss = [k for k in KEYS if k not in v]
    if miss:
        raise SystemExit("%s: キーが足りない %s(全部書く)" % (path, miss))
    return v


def validate_state(v, name):
    errs = []
    if v["scr"] != 2:
        errs.append("%s: scr=2 でない" % name)
    for i in range(4):
        x = v["adj.v%d" % i]
        if not (MIN_PCT[i] <= x <= 100 and x % 5 == 0):
            errs.append("%s: adj.v%d = %d が範囲(%d〜100 の 5 刻み)外" % (name, i, x, MIN_PCT[i]))
    if not 0 <= v["adj.cur"] <= 4 or not 0 <= v["adj.sel"] <= 3 or v["adj.preview"] not in (0, 1) or not (0 <= v["adj.pressed"] <= 9 or v["adj.pressed"] == 255):
        errs.append("%s: cur / sel / preview / pressed が範囲外" % name)
    return errs


# ------------------------------------------------------------------ 描画
class Painter:
    def __init__(self, a):
        self.a = a
        self.fb = np.full((H, W), 255, dtype=np.uint8)                    # 255 = まだ書いていない(全画素を書くことの検査)
        self.rects = []

    def fill(self, x, y, w, h, name):
        if not (0 <= x and 0 <= y and x + w <= W and y + h <= H and w > 0 and h > 0):
            raise SystemExit("矩形が画面外: %s %s" % (name, (x, y, w, h)))
        self.fb[y:y + h, x:x + w] = self.a["I"][name]

    def a8(self, arr, x, y, bg, fg, n):
        h, w = arr.shape
        if not (0 <= x and 0 <= y and x + w <= W and y + h <= H):
            raise SystemExit("A8 が画面外: %s" % ((x, y, w, h),))
        l = (((arr.astype(np.int32) + 4) >> 3) * n + 16) >> 5            # 33 段 -> n 段(.5 は上へ)
        ramp = np.asarray(self.a["ramp"][(bg, fg, n)], dtype=np.uint8)
        sub = self.fb[y:y + h, x:x + w]
        self.fb[y:y + h, x:x + w] = np.where(l != 0, ramp[l], sub)

    def text(self, font, s, x, y, align, bg, fg, name):
        F = self.a["fonts"][font]
        ks = [F["chars"].index(c) for c in s]
        x -= sum(F["tab"][k][5] for k in ks) // 2 if align == CENTER else 0
        pool, ink = np.frombuffer(F["pool"], dtype=np.uint8), None
        for k in ks:
            off, gw, gh, bx, by, ad = F["tab"][k]
            self.a8(pool[off:off + gw * gh].reshape(gh, gw), x + bx, y - by, bg, fg, TEXT_N)
            q = (x + bx, y - by, x + bx + gw, y - by + gh)
            ink = q if ink is None else (min(ink[0], q[0]), min(ink[1], q[1]), max(ink[2], q[2]), max(ink[3], q[3]))
            x += ad
        self.rects.append((name, ink))

    def corners(self, x, y, w, h, masks, r, bg, fg):
        for m, (cx, cy) in zip(masks, ((x, y), (x + w - r, y), (x, y + h - r), (x + w - r, y + h - r))):
            self.a8(m, cx, cy, bg, fg, CORNER_N)

    def button(self, rect, fill, under, name):
        """縁(EDGE_W)つきの角丸ボタン。無効(DIS)は縁なし"""
        x, y, w, h = rect
        edge = fill if fill == "DIS" else "EDGE"
        self.fill(x, y, w, h, edge)
        if R_OUT:
            self.corners(x, y, w, h, self.a["mask_out"], R_OUT, edge, under)
        if edge != fill:
            self.fill(x + EDGE_W, y + EDGE_W, w - 2 * EDGE_W, h - 2 * EDGE_W, fill)
            if R_OUT:
                self.corners(x + EDGE_W, y + EDGE_W, w - 2 * EDGE_W, h - 2 * EDGE_W, self.a["mask_in"], R_IN, fill, edge)
        self.rects.append((name + "枠", (x, y, x + w, y + h)))


def row_y(i):
    return ROW_Y + ROW_PITCH * i


def render(a, v):
    p = Painter(a)
    hint = hours()
    p.fill(0, 0, W, H, "BG")                                               # 1 地
    p.fill(0, 0, W, HDR_H, "HDR")                                          # 2 ヘッダー
    p.text("F20", "輝度の調整", TITLE_X, TITLE_BASE, LEFT, "HDR", "WHITE", "タイトル")
    ok = "OK_ON" if (v["adj.preview"] or v["adj.pressed"] == BTN_IDS["ok"]) else "OK"      # 3 確認・戻る
    bk = "BACK_ON" if v["adj.pressed"] == BTN_IDS["back"] else "BACK"
    for rect, fill, s, nm in ((BTN_OK, ok, "確認", "確認"), (BTN_BACK, bk, "戻る", "戻る")):
        p.button(rect, fill, "HDR", nm)
        p.text("F20", s, rect[0] + rect[2] // 2, HDR_LABEL_BASE, CENTER, fill, "WHITE", nm + "字")
    for i in range(4):                                                     # 4 行
        Y0, val = row_y(i), v["adj.v%d" % i]
        p.fill(ROW_X, Y0, ROW_W, ROW_H, "ROW")
        if v["adj.cur"] == i:
            p.fill(ROW_X, Y0, BAND_W, ROW_H, "ACC")
        if v["adj.sel"] == i:
            p.fill(ROW_X, Y0, ROW_W, FRAME_W, "SEL")
            p.fill(ROW_X, Y0 + ROW_H - FRAME_W, ROW_W, FRAME_W, "SEL")
            p.fill(ROW_X, Y0, FRAME_W, ROW_H, "SEL")
            p.fill(ROW_X + ROW_W - FRAME_W, Y0, FRAME_W, ROW_H, "SEL")
        p.text("F20", NAMES[i], LABEL_X, Y0 + LABEL_BASE, LEFT, "ROW", "WHITE", "行%d名" % i)
        p.text("F20", hint[i], LABEL_X + NAME_ADV + HINT_GAP, Y0 + LABEL_BASE, LEFT, "ROW", "DIM", "行%d目安" % i)
        for kind, (mx, my, mw, mh), s, dis in (("minus", MINUS, "\u2212", val <= MIN_PCT[i]), ("plus", PLUS, "+", val >= 100)):
            fill = "DIS" if dis else "BTN_ON" if v["adj.pressed"] == BTN_IDS[kind] + i else "BTN"
            p.button((mx, Y0 + my, mw, mh), fill, "ROW", "行%d%s" % (i, kind))
            p.text("F30", s, mx + mw // 2, Y0 + VAL_BASE, CENTER, fill, "DIM" if dis else "WHITE", "行%d%s字" % (i, kind))
        p.text("F30", "%d%%" % val, VAL_CX, Y0 + VAL_BASE, CENTER, "ROW", "WHITE", "行%d値" % i)
        bx, by, bw, bh = BAR
        p.fill(bx, Y0 + by, bw, bh, "BARBG")
        fw = val * bw // 100
        if fw:
            p.fill(bx, Y0 + by, fw, bh, "BAR")
        p.rects.append(("行%dバー" % i, (bx, Y0 + by, bx + bw, Y0 + by + bh)))
    return p.fb, p.rects


# ------------------------------------------------------------------ 検査
def overlap(p, q):
    return p[0] < q[2] and q[0] < p[2] and p[1] < q[3] and q[1] < p[3]


def contains(o, i):
    return o[0] <= i[0] and o[1] <= i[1] and i[2] <= o[2] and i[3] <= o[3]


def hit_rects():
    """名前 -> 当たり判定 (x0, y0, x1, y1)。設計 §15.5 の表"""
    h = {"確認": HIT_OK, "戻る": HIT_BACK}
    for i in range(4):
        Y0 = row_y(i)
        h["行%d名" % i] = (HIT_LABEL_X[0], Y0, HIT_LABEL_X[1], Y0 + ROW_PITCH)
        h["行%dminus" % i] = (HIT_MINUS_X[0], Y0, HIT_MINUS_X[1], Y0 + ROW_PITCH)
        h["行%dplus" % i] = (HIT_PLUS_X[0], Y0, HIT_PLUS_X[1], Y0 + ROW_PITCH)
    return h


def visible_rects():
    v = {"確認": (BTN_OK[0], BTN_OK[1], BTN_OK[0] + BTN_OK[2], BTN_OK[1] + BTN_OK[3]), "戻る": (BTN_BACK[0], BTN_BACK[1], BTN_BACK[0] + BTN_BACK[2], BTN_BACK[1] + BTN_BACK[3])}
    for i in range(4):
        Y0 = row_y(i)
        v["行%d名" % i] = (LABEL_X, Y0, LABEL_X + NAME_ADV + HINT_GAP + 88, Y0 + ROW_H)     # 名 + 目安(最長 8 字分)の領域
        v["行%dminus" % i] = (MINUS[0], Y0 + MINUS[1], MINUS[0] + MINUS[2], Y0 + MINUS[1] + MINUS[3])
        v["行%dplus" % i] = (PLUS[0], Y0 + PLUS[1], PLUS[0] + PLUS[2], Y0 + PLUS[1] + PLUS[3])
    return v


# 設計 §15.5 のコントラスト表(文字は 4.5 以上、図形は 3 以上)。(前景, 地, 下限, 設計の値 または None)
CONTRAST = (("WHITE", "HDR", 4.5, 14.93), ("WHITE", "ROW", 4.5, 14.17), ("WHITE", "BTN", 4.5, 8.24), ("WHITE", "BTN_ON", 4.5, 5.63),
            ("WHITE", "OK", 4.5, 7.29), ("WHITE", "BACK", 4.5, 8.60), ("DIM", "ROW", 4.5, 5.76), ("DIM", "DIS", 4.5, 5.35),
            ("EDGE", "ROW", 3.0, 3.67), ("WHITE", "OK_ON", 4.5, None), ("WHITE", "BACK_ON", 4.5, None),
            ("EDGE", "HDR", 3.0, None), ("SEL", "ROW", 3.0, None), ("ACC", "ROW", 3.0, None), ("BAR", "BARBG", 3.0, None))


def check_all(a, fonts, states, renders, rects, extra_renders):
    errs, warns, info = [], [], {}
    pal = a["pal565"]
    # ① パレット: 使う数 <= 256、各 ramp が mix565 と一致(誤差 0)、段の最後 = 前景そのもの、ARGB
    if a["used_n"] > 256:
        errs.append("パレットが 256 色を超える %d" % a["used_n"])
    for (bg, fg, n), r in a["ramp"].items():
        if len(r) != n + 1 or int(pal[r[0]]) != c565(bg) or int(pal[r[n]]) != c565(fg):
            errs.append("ramp %s->%s(%d 段)の端が地・前景でない" % (bg, fg, n))
        for l in range(1, n):
            if int(pal[r[l]]) != int(mix565(c565(bg), c565(fg), 32 * l // n)):
                errs.append("ramp %s->%s の段 %d が mix565 と違う" % (bg, fg, l))
    for i in range(256):
        if a["pal"][i] != pal_argb(int(pal[i])) or (a["pal"][i] >> 24) != 0xFF:
            errs.append("adj_pal[%d] が 0xFF000000 | RGB565 を 8bit に広げた値でない" % i)
    for i in range(a["used_n"], 256):
        if int(pal[i]) != c565("BG"):
            errs.append("未使用の添字 %d が BG と同じ色でない" % i)
    info["colors"] = (len(COL), len(a["ramp"]), a["used_n"])
    # ② フォント
    miss = fonts.missing(CH20 + CH30, 24, 700)
    if miss:
        errs.append("フォントに無い文字: %s" % "".join(miss))
    for name, F in a["fonts"].items():
        for i, c in enumerate(F["chars"]):
            if F["tab"][i][1] == 0:
                errs.append("%s のグリフ %r が空" % (name, c))
    adv = {n: {c: a["fonts"][n]["tab"][i][5] for i, c in enumerate(a["fonts"][n]["chars"])} for n in a["fonts"]}
    info["adv"] = adv
    if len(CH20) != 25 or len(set(CH20)) != 25:
        errs.append("F20 の字が 25 字でない(%d)" % len(CH20))
    for n, spec in (("F20", {"0": 12, "朝": 20, "〜": 20}), ("F30", {"0": 18, "%": 29})):
        for c, w in spec.items():
            if adv[n][c] != w:
                warns.append("送り幅 %s %r = %d(設計 §15.5 は %d)" % (n, c, adv[n][c], w))
    # ③ コントラスト(RGB565 後の色。WCAG 相対輝度比)
    con = []
    for fg, bg, lim, dv in CONTRAST:
        raw, shown = contrast(COL[fg], COL[bg]), contrast(hex565(fg), hex565(bg))
        con.append((fg, bg, lim, dv, raw, shown))
        if shown < lim:
            errs.append("コントラスト不足 %s/%s: %.2f < %.1f(RGB565 後)" % (fg, bg, shown, lim))
        if dv is not None and abs(raw - dv) > 0.006:
            errs.append("コントラスト %s/%s = %.2f が設計の %.2f と違う" % (fg, bg, raw, dv))
    info["contrast"] = con
    # ④ 当たり判定: 見える矩形を含む・重ならない・画面内・行の境界
    hit, vis = hit_rects(), visible_rects()
    for k, hr in hit.items():
        if not contains((0, 0, W, H), hr):
            errs.append("当たり判定 %s が画面外 %s" % (k, hr))
        if not contains(hr, vis[k]):
            errs.append("当たり判定 %s %s が見える矩形 %s を含まない" % (k, hr, vis[k]))
    ks = list(hit)
    for i in range(len(ks)):
        for j in range(i + 1, len(ks)):
            if overlap(hit[ks[i]], hit[ks[j]]):
                errs.append("当たり判定が重なる %s %s" % (ks[i], ks[j]))
    if HDR_H > row_y(0) or row_y(3) + ROW_PITCH != H:
        errs.append("ヘッダーと行の並びが 272 に合わない")
    if any(t % 60 for t in (T_MORN, T_DAY, T_EVE, T_NIGHT)) or not T_MORN < T_DAY < T_EVE < T_NIGHT:
        errs.append("時間帯の境界が 60 の倍数・昇順でない")
    gap = (ROW_Y - HDR_H, MINUS[2], PLUS[2])
    info["hit"] = (len(hit), gap)
    # ⑤ 状態: 全画素を書く・添字の範囲・文字や部品の矩形が収まり重ならない
    worst = {}
    for n, (fb, rc) in enumerate(zip(renders + extra_renders, rects)):
        nm = ("A%d" % n) if n < NSTATE else ("X%d" % (n - NSTATE))
        if int((fb == 255).sum()):
            errs.append("%s: 書かれていない画素が %d" % (nm, int((fb == 255).sum())))
        if int(fb.max()) >= a["used_n"] and int((fb == 255).sum()) == 0:
            errs.append("%s: 添字 %d(>= 使う数 %d)を使っている" % (nm, int(fb.max()), a["used_n"]))
        r = dict(rc)
        for k, q in rc:
            if not contains((0, 0, W, H), q):
                errs.append("%s: %s が画面外 %s" % (nm, k, q))
        txt = [(k, q) for k, q in rc if not k.endswith("枠") and not k.endswith("バー")]
        for i in range(len(txt)):
            for j in range(i + 1, len(txt)):
                if overlap(txt[i][1], txt[j][1]):
                    errs.append("%s: %s と %s が重なる %s %s" % (nm, txt[i][0], txt[j][0], txt[i][1], txt[j][1]))
        for b in ("確認", "戻る"):                                             # ボタンの字は縁より内側・上下左右 4px 以上あく
            inner = (r[b + "枠"][0] + 4, r[b + "枠"][1] + 4, r[b + "枠"][2] - 4, r[b + "枠"][3] - 4)
            if not contains(inner, r[b + "字"]):
                errs.append("%s: %s の字 %s が枠 %s に収まらない" % (nm, b, r[b + "字"], inner))
        if not contains((0, 0, W, HDR_H), r["タイトル"]) or overlap(r["タイトル"], r["確認枠"]):
            errs.append("%s: タイトルがヘッダーに収まらない・ボタンと重なる" % nm)
        for i in range(4):
            Y0 = row_y(i)
            rowbox = (ROW_X, Y0, ROW_X + ROW_W, Y0 + ROW_H)
            for k in ("名", "目安", "minus字", "plus字", "値"):
                if not contains(rowbox, r["行%d%s" % (i, k)]):
                    errs.append("%s: 行%d の %s が行の矩形をはみ出す" % (nm, i, k))
            for k in ("minus", "plus"):
                inner = r["行%d%s枠" % (i, k)]
                inner = (inner[0] + 4, inner[1] + 4, inner[2] - 4, inner[3] - 4)
                if not contains(inner, r["行%d%s字" % (i, k)]):
                    errs.append("%s: 行%d の %s の字がボタンに収まらない" % (nm, i, k))
                c = r["行%d%s字" % (i, k)]
                bc = r["行%d%s枠" % (i, k)]
                if abs((c[0] + c[2]) / 2 - (bc[0] + bc[2]) / 2) > 1.0 or abs((c[1] + c[3]) / 2 - (bc[1] + bc[3]) / 2) > 1.5:
                    errs.append("%s: 行%d の %s の字がボタンの中央から 1px 以上ずれる 字 %s 枠 %s" % (nm, i, k, c, bc))
            if r["行%d目安" % i][2] > HIT_LABEL_X[1]:
                errs.append("%s: 行%d の目安が名の当たり判定(x < %d)を出る %s" % (nm, i, HIT_LABEL_X[1], r["行%d目安" % i]))
            vq = r["行%d値" % i]
            if vq[0] < r["行%dminus枠" % i][2] + 4 or vq[2] > r["行%dplus枠" % i][0] - 4:
                errs.append("%s: 行%d の数値が「−」「+」の間(余白 4)に収まらない %s" % (nm, i, vq))
            worst["値"] = max(worst.get("値", 0), vq[2] - vq[0])
            worst["目安右端"] = max(worst.get("目安右端", 0), r["行%d目安" % i][2])
        # バーの塗りの幅は、描画の式と別に、描いた画素から数え直す(下)
    for n, (fb, rc) in enumerate(zip(renders, rects)):
        v = states[n]
        for i in range(4):
            Y0, val = row_y(i), v["adj.v%d" % i]
            row = fb[Y0 + BAR[1] + BAR[3] // 2, BAR[0]:BAR[0] + BAR[2]]
            fw = int((row == a["I"]["BAR"]).sum())
            if fw != val * BAR[2] // 100:
                errs.append("A%d: 行%d のバーの塗り %d px が 値 x 64 / 100 = %d と違う" % (n, i, fw, val * BAR[2] // 100))
    if len(states) != NSTATE:
        errs.append("状態ファイルが %d 枚でない" % NSTATE)
    info["worst"] = worst
    return errs, warns, info


def rom_table(a):
    f = a["fonts"]["F20"]
    corner = sum(m.size for m in a["mask_out"] + a["mask_in"])
    return [("字 A8(F20 25 字。F30 は株価の字を使う)", len(f["pool"])), ("字の表(25 x 12)", len(f["tab"]) * 12), ("パレット", 1024),
            ("ramp %d 本(文字 %d x 17 + 角 %d x 9)" % (len(a["ramp"]), len(TEXT_RAMPS), len(a["ramp"]) - len(TEXT_RAMPS)),
             len(TEXT_RAMPS) * (TEXT_N + 1) + (len(a["ramp"]) - len(TEXT_RAMPS)) * (CORNER_N + 1)),
            ("角の A8(外 %d x %d x 4 + 内 %d x %d x 4)" % (R_OUT, R_OUT, R_IN, R_IN), corner), ("座標・色の表(推定)", 700)]


# ------------------------------------------------------------------ プレビュー(PNG)
def pil_rgb(fb, pal565):
    return Image.fromarray(panel_rgb(pal565[fb]))


def sheet_png(fbs, titles, pal, ft, cols):
    cap, gap = 24, 16
    rows = (len(fbs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * W + (cols + 1) * gap, rows * (H + cap) + (rows + 1) * gap), (52, 56, 64))
    dr = ImageDraw.Draw(sheet)
    for n, fb in enumerate(fbs):
        x, y = gap + (n % cols) * (W + gap), gap + (n // cols) * (H + cap + gap)
        dr.text((x, y + 4), titles[n], font=ft, fill=(236, 239, 244))
        sheet.paste(pil_rgb(fb, pal), (x, y + cap))
    return sheet


def write_previews(a, fonts, renders, extra_titles, extra_renders, pdir):
    os.makedirs(pdir, exist_ok=True)
    pal = a["pal565"]
    for n, fb in enumerate(renders):
        pil_rgb(fb, pal).save(os.path.join(pdir, "state_A%d.png" % n))
    ft = K.title_font(fonts)
    sheet_png(renders, TITLES, pal, ft, 2).save(os.path.join(pdir, "sheet.png"))
    sheet_png(extra_renders, extra_titles, pal, ft, 2).save(os.path.join(pdir, "extra.png"))
    chip = 28                                                              # palette: 16 x 16。固定色(COL)の左上に白、未使用に灰の点
    im = np.full((16 * chip, 16 * chip, 3), 255, dtype=np.uint8)
    for i in range(256):
        r, c = divmod(i, 16)
        im[r * chip + 1:(r + 1) * chip - 1, c * chip + 1:(c + 1) * chip - 1] = panel_rgb(np.array([[pal[i]]]))[0, 0]
        if i < len(COL):
            im[r * chip + 3:r * chip + 7, c * chip + 3:c * chip + 7] = (255, 0, 255)
        if i >= a["used_n"]:
            im[r * chip + 12:r * chip + 16, c * chip + 12:c * chip + 16] = (128, 128, 128)
    Image.fromarray(im).save(os.path.join(pdir, "palette.png"))


def emit_c8(a, renders, d):
    os.makedirs(d, exist_ok=True)
    for n, fb in enumerate(renders):
        out = np.zeros((H, 512), dtype=np.uint8)
        out[:, :W] = fb
        with open(os.path.join(d, "A%d.c8" % n), "wb") as f:
            f.write(out.tobytes())
    with open(os.path.join(d, "adj.pal"), "wb") as f:                      # 256 x LE 0xAARRGGBB。tools/c8png.py png に渡せる
        f.write(np.array(a["pal"], dtype="<u4").tobytes())


# ------------------------------------------------------------------ C の生成物(adj_assets.h / adj_data.c。名前はすべて adj_ / ADJ_ で始める)
BTN_LABEL0 = 10                                                        # 当たり判定の番号: 10〜13 = 行のラベル(押すとその行を選ぶ)。255 = なし
HIT_IDS = dict(zip(("確認", "戻る") + tuple("行%dminus" % i for i in range(4)) + tuple("行%dplus" % i for i in range(4)) + tuple("行%d名" % i for i in range(4)),
                   (BTN_IDS["ok"], BTN_IDS["back"]) + tuple(BTN_IDS["minus"] + i for i in range(4)) + tuple(BTN_IDS["plus"] + i for i in range(4)) + tuple(BTN_LABEL0 + i for i in range(4))))


def ramp33(a, key):
    """gfx_a8_ramp 用の 33 段の表。濃度のレベル lv(0..32)→ ramp[(lv * n + 16) >> 5]。Python の a8() と同じ丸め"""
    n = key[2]
    r = a["ramp"][key]
    return [r[(lv * n + 16) >> 5] for lv in range(33)]


def ramp_cname(key):
    return "ADJ_R_%s_%s" % (key[0], key[1])


def c_files(a, fonts):
    hdr = "/* Generated by tools/gen_adjust_assets.py. 手で編集しない。font=%s sha256=%s */\n" % (os.path.basename(fonts.path), fonts.sha)
    out = {}
    keys = list(a["ramp"].keys())
    f20 = a["fonts"]["F20"]
    ch = f20["chars"]
    hit = hit_rects()
    # --- adj_assets.h ---
    t = hdr + "#ifndef ADJ_ASSETS_H\n#define ADJ_ASSETS_H\n\n#include <stdint.h>\n\n"
    t += "#include \"wifi_sw.h\"      /* APP_BRIGHT は手書きの wifi_sw.h が定義する(0 のとき adj_data.c・ui_adj.c の中身が消える) */\n"
    t += "#include \"ui_assets.h\"    /* ui_glyph_t の型と、F30 の字(株価の ui_glyphs)を借りる。株価の名前は足さない・変えない */\n\n"
    t += "#define ADJ_PAL_ID       (9)      /* ui_pal_id / ui_pal_ptr のパレット番号 */\n#define ADJ_USED_N       (%d)     /* 使う添字の数(以降は BG と同じ色) */\n\n" % a["used_n"]
    t += "/* パレットの添字(色。設計 §15.5) */\n" + "".join("#define ADJ_I_%-6s (%d)\n" % (n, a["I"][n]) for n in COL)
    t += "\n/* ramp の番号(adj_ramp[k]。33 段。名前 = ADJ_R_<地>_<前景>) */\nenum {\n" + "".join("    %s,\n" % ramp_cname(k) for k in keys) + "    ADJ_R_N\n};\n\n"
    t += "/* F20 の字番号(数字 0〜9 は数字そのもの) */\n#define ADJ_G20_N        (%d)\n" % len(ch)
    for nm, c in (("HOUR", "時"), ("TILDE", "〜"), ("MORN", "朝"), ("DAY", "昼"), ("EVE", "夕"), ("NIGHT", "夜"), ("TITLE0", "輝"), ("TITLE1", "度"), ("TITLE2", "の"),
                  ("TITLE3", "調"), ("TITLE4", "整"), ("BACK0", "戻"), ("BACK1", "る"), ("OK0", "確"), ("OK1", "認")):
        t += "#define ADJ_G20_%-7s (%d)\n" % (nm, ch.index(c))
    t += "\n/* 座標(設計 §15.5 の表。動かすのは gen_adjust_assets.py の表) */\n"
    for nm, v in (("HDR_H", HDR_H), ("TITLE_X", TITLE_X), ("TITLE_BASE", TITLE_BASE), ("HDR_LABEL_BASE", HDR_LABEL_BASE), ("ROW_X", ROW_X), ("ROW_W", ROW_W), ("ROW_H", ROW_H),
                  ("ROW_PITCH", ROW_PITCH), ("ROW_Y", ROW_Y), ("BAND_W", BAND_W), ("FRAME_W", FRAME_W), ("LABEL_X", LABEL_X), ("LABEL_BASE", LABEL_BASE), ("HINT_GAP", HINT_GAP),
                  ("NAME_ADV", NAME_ADV), ("VAL_CX", VAL_CX), ("VAL_BASE", VAL_BASE), ("EDGE_W", EDGE_W), ("RAD_OUT", R_OUT), ("RAD_IN", R_IN)):
        t += "#define ADJ_%-14s (%d)\n" % (nm, v)
    for nm, r in (("OK", BTN_OK), ("BACK", BTN_BACK), ("MINUS", MINUS), ("PLUS", PLUS), ("BAR", BAR)):
        t += "#define ADJ_%s_X (%d)\n#define ADJ_%s_Y (%d)\n#define ADJ_%s_W (%d)\n#define ADJ_%s_H (%d)\n" % (nm, r[0], nm, r[1], nm, r[2], nm, r[3])
    t += "/* 行のボタン・バーの _Y は、行の上端 Y0 からの距離。ヘッダーの OK・BACK は画面の y */\n"
    t += "#define ADJ_MIN_PCT_TABLE { %s }    /* 時間帯ごとの最小(夜だけ 0) */\n" % ", ".join("%du" % m for m in MIN_PCT)
    t += "\n/* 当たり判定の番号(bright_adj_hit の戻り値)。0〜3 = 行の「−」、4〜7 = 行の「+」、8 = 確認、9 = 戻る、10〜13 = 行のラベル、255 = なし */\n"
    t += "#define ADJ_BTN_MINUS0   (%d)\n#define ADJ_BTN_PLUS0    (%d)\n#define ADJ_BTN_OK       (%d)\n#define ADJ_BTN_BACK     (%d)\n#define ADJ_BTN_LABEL0   (%d)\n#define ADJ_BTN_NONE     (255)\n" % (
        BTN_IDS["minus"], BTN_IDS["plus"], BTN_IDS["ok"], BTN_IDS["back"], BTN_LABEL0)
    t += "#define ADJ_HIT_N        (%d)\n/* 当たり判定の矩形 { x0, y0, x1, y1, 番号 }(右・下は含まない。互いに重ならない) */\n#define ADJ_HIT_TABLE { \\\n" % len(hit)
    t += ", \\\n".join("    { %d, %d, %d, %d, %d }" % (tuple(r) + (HIT_IDS[k],)) for k, r in hit.items()) + " \\\n}\n\n"
    t += "extern const uint8_t adj_glyph_pool[%d];\nextern const ui_glyph_t adj_g20[ADJ_G20_N];\n" % len(f20["pool"])
    t += "extern const uint8_t adj_corner_out[4][%d];\nextern const uint8_t adj_corner_in[4][%d];\n" % (R_OUT * R_OUT, R_IN * R_IN)
    t += "extern const uint8_t adj_ramp[ADJ_R_N][33];\nextern const uint32_t adj_pal[256];     /* 0xFFRRGGBB。pal_id = ADJ_PAL_ID */\n"
    t += "\n#endif /* ADJ_ASSETS_H */\n"
    out["adj_assets.h"] = t
    # --- adj_data.c ---
    t = hdr + "#include \"adj_assets.h\"\n\ntypedef int adj_data_unit_t;      /* APP_BRIGHT = 0 でも空の翻訳単位にしない */\n\n#if APP_BRIGHT\n\n"
    t += "const uint8_t adj_glyph_pool[%d] = {\n%s\n};\n\n" % (len(f20["pool"]), G.carr(list(f20["pool"]), 24, "0x%02X"))
    t += "const ui_glyph_t adj_g20[ADJ_G20_N] = {\n"
    for (off, gw, gh, bx, by, ad), c in zip(f20["tab"], ch):
        assert -128 <= bx < 128 and -128 <= by < 128 and gw < 256 and gh < 256 and ad < 256
        t += "    { %du, %d, %d, %d, %d, %d }, /* %s */\n" % (off, gw, gh, bx, by, ad, c)
    t += "};\n\n"
    for nm, ms, r in (("out", a["mask_out"], R_OUT), ("in", a["mask_in"], R_IN)):
        t += "const uint8_t adj_corner_%s[4][%d] = {\n" % (nm, r * r)
        for i, m in enumerate(ms):
            t += "    { /* %s */\n%s\n    },\n" % (("左上", "右上", "左下", "右下")[i], G.carr(m.ravel().tolist(), 32))
        t += "};\n\n"
    t += "const uint8_t adj_ramp[ADJ_R_N][33] = {\n"
    for k in keys:
        t += "    { %s }, /* %s */\n" % (",".join(str(v) for v in ramp33(a, k)), ramp_cname(k))
    t += "};\n\n/* パレット(0xFFRRGGBB。RGB565 の各色を 8bit に広げた値) */\nconst uint32_t adj_pal[256] __attribute__((aligned(4))) = {\n%s\n};\n\n#endif /* APP_BRIGHT */\n" % G.carr(a["pal"], 8, "0x%08Xu")
    out["adj_data.c"] = t
    return out


def write_c(a, fonts, d):
    os.makedirs(d, exist_ok=True)
    for name, text in c_files(a, fonts).items():
        with open(os.path.join(d, name), "w", newline="\n", encoding="utf-8") as f:
            f.write(text)


# ------------------------------------------------------------------ main
def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--preview-dir", default=os.path.join(here, "assets", "adjust", "preview"))
    ap.add_argument("--states-dir", default=os.path.join(here, "..", "tests", "host", "data", "states"))
    ap.add_argument("--emit-c8", default=None, metavar="DIR")
    ap.add_argument("--emit-c", action="store_true", help="C の生成物(adj_assets.h adj_data.c)を --out-dir に書く")
    ap.add_argument("--out-dir", default=os.path.join(here, "..", "src", "app"), help="--emit-c の出力先(既定 src/app)")
    ap.add_argument("--font", default=G.DEFAULT_FONT)
    ap.add_argument("--check", action="store_true", help="ファイルを書かず、検査と表示だけ")
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")
    if not os.path.exists(args.font):
        print("フォントが見つからない: %s (--font で指定)" % args.font, file=sys.stderr)
        return 2
    states = []
    for n in range(NSTATE):
        p = os.path.join(args.states_dir, "A%d.state" % n)
        if not os.path.exists(p):
            print("状態ファイルが無い: %s" % p, file=sys.stderr)
            return 2
        states.append(parse_state(p))
    errs = [e for n, v in enumerate(states) for e in validate_state(v, "A%d" % n)]
    ex = extras()
    fonts = Fonts(args.font)
    a = build(fonts)
    out = [render(a, v) for v in states + [s for _, s in ex]]
    renders, rects = [o[0] for o in out], [o[1] for o in out]
    dg = digest(a, renders)
    a2 = build(fonts)                                                      # 再実行で同じか(乱数・時刻なし)
    dg2 = digest(a2, [render(a2, v)[0] for v in states + [s for _, s in ex]])
    e2, warns, info = check_all(a, fonts, states, renders[:NSTATE], rects, renders[NSTATE:])
    errs += e2
    if dg != dg2:
        errs.append("2 回の生成で出力が違う(%s / %s)" % (dg[:12], dg2[:12]))
    print("フォント: %s sha256=%s" % (os.path.basename(args.font), fonts.sha))
    nc, nr, un = info["colors"]
    print("パレット: 固定色 %d + ramp %d 本(文字 %d 本は %d 段、角 %d 本は %d 段)→ 使う添字 %d / 256(重複する色は共有)。誤差 0(全 ramp が mix565 と一致)" % (
        nc, nr, len(TEXT_RAMPS), TEXT_N, nr - len(TEXT_RAMPS), CORNER_N, un))
    for n, d in info["adv"].items():
        print("送り幅 %s: " % n + " ".join("%s=%d" % (c, w) for c, w in d.items() if not c.isdigit()) + " 数字=%d" % d["0"])
    print("コントラスト(WCAG。左 = 色の値、右 = RGB565 後。文字 >= 4.5、図形 >= 3):")
    for fg, bg, lim, dv, raw, shown in info["contrast"]:
        print("  %-6s/%-8s %5.2f(565 後 %5.2f)下限 %.1f  設計 %s" % (fg, bg, raw, shown, lim, "%.2f" % dv if dv else "(設計に無い組)"))
    print("当たり判定 %d 個(見える矩形を含む・重ならない)。ヘッダーと行の隙間 %d px。数値の最大幅 %d px(「−」「+」の間 = %d px)。目安の右端の最大 x = %d(当たり判定 < %d)" % (
        info["hit"][0], info["hit"][1][0], info["worst"].get("値", 0), PLUS[0] - MINUS[0] - MINUS[2], info["worst"].get("目安右端", 0), HIT_LABEL_X[1]))
    rows = rom_table(a)
    print("ROM(アセット): " + " / ".join("%s %d" % r for r in rows) + " = %d バイト(設計 §15.12 の見積は約 9,000)" % sum(r[1] for r in rows))
    print("出力の sha256(パレット・字・角・ramp・8 状態 + 参考 8 枚の描画): %s(2 回の生成で %s)" % (dg, "一致" if dg == dg2 else "不一致"))
    for w in warns:
        print("警告:", w)
    if errs:
        for e in errs:
            print("NG:", e, file=sys.stderr)
        return 1
    print("検査 OK")
    if args.check:
        return 0
    write_previews(a, fonts, renders[:NSTATE], [t for t, _ in ex], renders[NSTATE:], args.preview_dir)
    print("プレビュー: %s" % os.path.normpath(args.preview_dir))
    if args.emit_c8:
        emit_c8(a, renders[:NSTATE], args.emit_c8)
        print(".c8: %s" % os.path.normpath(args.emit_c8))
    if args.emit_c:
        write_c(a, fonts, args.out_dir)
        print("C: %s(adj_assets.h adj_data.c)" % os.path.normpath(args.out_dir))
    return 0


if __name__ == "__main__":
    sys.exit(main())
