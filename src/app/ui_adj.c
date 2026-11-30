/* ui_adj.c - adj_view_t -> 480x272 の 8bpp(CLUT8)の面(輝度調整画面。標準Cのみ。docs/design.md §15.5)
 * 座標・字・色・ramp は生成物(adj_assets.h / adj_data.c)の定数だけを使う。規則は tools/gen_adjust_assets.py の render() と同じ
 * (ホスト試験 H-B6 ⑤ で A0〜A7 の全画素を突き合わせる)。F30(「−」「+」「%」と数字)は株価画面の ui_glyphs[UI_FONT_30] を使う。
 * APP_BRIGHT = 0 では中身が消える(adj_data.c も)。 */
#include <stddef.h>
#include "gfx.h"
#include "adj_assets.h"
#include "bright_core.h"
#include "ui_render.h"

#if APP_BRIGHT

/* 時間帯の目安(「7〜9時」)は定数 APP_BRIGHT_T_* の時(÷ 60)から作る。60 の倍数でない境界は #error(窓の試験ビルドは -DAPP_BRIGHT_T_ANY_MIN=1 で迂回。目安の文字は切り捨ての時になる) */
#ifndef APP_BRIGHT_T_ANY_MIN
#if (((APP_BRIGHT_T_MORN) % 60) != 0) || (((APP_BRIGHT_T_DAY) % 60) != 0) || (((APP_BRIGHT_T_EVE) % 60) != 0) || (((APP_BRIGHT_T_NIGHT) % 60) != 0)
#error "APP_BRIGHT_T_* must be multiples of 60 (the hour hints on the adjust screen). Define APP_BRIGHT_T_ANY_MIN=1 for minute windows."
#endif
#endif

enum { ALIGN_LEFT = 0, ALIGN_CENTER = 1 };
enum { ST_BTN = 0, ST_BTN_ON, ST_OK, ST_OK_ON, ST_BACK, ST_BACK_ON, ST_DIS, ST_N };        /* ボタンの色 */
enum { UNDER_ROW = 0, UNDER_HDR };                                                          /* ボタンの下の色 */

typedef struct { uint8_t fill, text, inner; } btn_style_t;                                  /* 内側の色の添字 / 字の ramp / 内側の角の ramp */

static const btn_style_t k_style[ST_N] = {
    { ADJ_I_BTN,     ADJ_R_BTN_WHITE,     ADJ_R_BTN_EDGE },
    { ADJ_I_BTN_ON,  ADJ_R_BTN_ON_WHITE,  ADJ_R_BTN_ON_EDGE },
    { ADJ_I_OK,      ADJ_R_OK_WHITE,      ADJ_R_OK_EDGE },
    { ADJ_I_OK_ON,   ADJ_R_OK_ON_WHITE,   ADJ_R_OK_ON_EDGE },
    { ADJ_I_BACK,    ADJ_R_BACK_WHITE,    ADJ_R_BACK_EDGE },
    { ADJ_I_BACK_ON, ADJ_R_BACK_ON_WHITE, ADJ_R_BACK_ON_EDGE },
    { ADJ_I_DIS,     ADJ_R_DIS_DIM,       0u },                                             /* 無効は縁なし(inner は使わない) */
};

static const uint8_t k_min_pct[4] = ADJ_MIN_PCT_TABLE;

/* 字番号の並びの送り幅の合計 */
static int32_t seq_width(const ui_glyph_t *gl, const uint8_t *ids, uint8_t n)
{
    int32_t wd = 0;
    uint8_t i;

    for (i = 0u; i < n; i++) {
        wd += (int32_t)gl[ids[i]].adv;
    }
    return wd;
}

/* 字番号の並びを描く(ui_clock.c の draw_seq と同じ規則): CENTER は x -= Σadv / 2。各字は gfx_a8_ramp(... ramp, ramp, -1) */
static void draw_seq(uint8_t *fb, const ui_glyph_t *gl, const uint8_t *pool, const uint8_t *ids, uint8_t n, int32_t x, int32_t y, uint8_t align, uint8_t ramp)
{
    const ui_glyph_t *g;
    uint8_t i;

    if (align == (uint8_t)ALIGN_CENTER) {
        x -= seq_width(gl, ids, n) / 2;
    }
    for (i = 0u; i < n; i++) {
        g = &gl[ids[i]];
        if (g->w != 0u) {
            gfx_a8_ramp(fb, &pool[g->off], g->w, g->h, x + g->bx, y - g->by, adj_ramp[ramp], adj_ramp[ramp], -1);
        }
        x += (int32_t)g->adv;
    }
}

static void text20(uint8_t *fb, const uint8_t *ids, uint8_t n, int32_t x, int32_t y, uint8_t align, uint8_t ramp)
{
    draw_seq(fb, adj_g20, adj_glyph_pool, ids, n, x, y, align, ramp);
}

/* 角 4 枚(r x r の A8 を左上・右上・左下・右下の順に並べた mask)を、x, y, w, h の箱の四隅に重ねる */
static void corner4(uint8_t *fb, const uint8_t *mask, int32_t r, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t ramp)
{
    const uint8_t *rp = adj_ramp[ramp];
    int32_t sz = r * r;

    gfx_a8_ramp(fb, &mask[0], r, r, x, y, rp, rp, -1);                           /* 左上 */
    gfx_a8_ramp(fb, &mask[sz], r, r, x + w - r, y, rp, rp, -1);                  /* 右上 */
    gfx_a8_ramp(fb, &mask[2 * sz], r, r, x, y + h - r, rp, rp, -1);              /* 左下 */
    gfx_a8_ramp(fb, &mask[3 * sz], r, r, x + w - r, y + h - r, rp, rp, -1);      /* 右下 */
}

/* 縁(ADJ_EDGE_W)つきの角丸ボタン。無効(ST_DIS)は縁なし */
static void draw_button(uint8_t *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t style, uint8_t under)
{
    const btn_style_t *st = &k_style[style];
    uint8_t edge = (style == (uint8_t)ST_DIS) ? (uint8_t)ADJ_I_DIS : (uint8_t)ADJ_I_EDGE;
    uint8_t ramp_out = (style == (uint8_t)ST_DIS) ? (uint8_t)ADJ_R_DIS_ROW : ((under == (uint8_t)UNDER_HDR) ? (uint8_t)ADJ_R_EDGE_HDR : (uint8_t)ADJ_R_EDGE_ROW);

    gfx_fill8(fb, x, y, w, h, edge);
    corner4(fb, &adj_corner_out[0][0], (int32_t)ADJ_RAD_OUT, x, y, w, h, ramp_out);
    if (style != (uint8_t)ST_DIS) {
        gfx_fill8(fb, x + ADJ_EDGE_W, y + ADJ_EDGE_W, w - (2 * ADJ_EDGE_W), h - (2 * ADJ_EDGE_W), st->fill);
        corner4(fb, &adj_corner_in[0][0], (int32_t)ADJ_RAD_IN, x + ADJ_EDGE_W, y + ADJ_EDGE_W, w - (2 * ADJ_EDGE_W), h - (2 * ADJ_EDGE_W), st->inner);
    }
}

/* ボタンの字(ボタンの箱の中央・ベースライン base) */
static void button_text20(uint8_t *fb, int32_t x, int32_t w, const uint8_t *ids, uint8_t n, uint8_t style)
{
    text20(fb, ids, n, x + (w / 2), (int32_t)ADJ_HDR_LABEL_BASE, (uint8_t)ALIGN_CENTER, k_style[style].text);
}

/* 値の字(F30。株価画面の字): 数字は番号そのもの、'+' = 12、'−' = 13、'%' = 14 */
#define G30_PLUS   (12u)
#define G30_MINUS  (13u)
#define G30_PCT    (14u)

static void text30(uint8_t *fb, const uint8_t *ids, uint8_t n, int32_t cx, int32_t y, uint8_t ramp)
{
    draw_seq(fb, ui_glyphs[UI_FONT_30], ui_glyph_pool, ids, n, cx, y, (uint8_t)ALIGN_CENTER, ramp);
}

/* v(0〜199)を 1〜3 桁の字番号で ids に足す(数字 0〜9 の字番号は数字そのもの)。先頭の 0 は付けない */
static uint8_t put_num(uint8_t *ids, uint8_t n, uint16_t v)
{
    if (v >= 100u) {
        ids[n++] = (uint8_t)(v / 100u);
    }
    if (v >= 10u) {
        ids[n++] = (uint8_t)((v / 10u) % 10u);
    }
    ids[n++] = (uint8_t)(v % 10u);
    return n;
}

static void draw_row(uint8_t *fb, const adj_view_t *v, uint8_t i)
{
    static const uint8_t k_name[4] = { ADJ_G20_MORN, ADJ_G20_DAY, ADJ_G20_EVE, ADJ_G20_NIGHT };
    static const uint16_t k_t[4] = { APP_BRIGHT_T_MORN, APP_BRIGHT_T_DAY, APP_BRIGHT_T_EVE, APP_BRIGHT_T_NIGHT };
    int32_t y0 = (int32_t)ADJ_ROW_Y + ((int32_t)ADJ_ROW_PITCH * (int32_t)i);
    uint8_t val = v->v[i];
    uint8_t ids[8];
    uint8_t n, style;

    gfx_fill8(fb, ADJ_ROW_X, y0, ADJ_ROW_W, ADJ_ROW_H, ADJ_I_ROW);
    if (v->cur == i) {
        gfx_fill8(fb, ADJ_ROW_X, y0, ADJ_BAND_W, ADJ_ROW_H, ADJ_I_ACC);                          /* 今の時間帯の帯 */
    }
    if (v->sel == i) {                                                                           /* 選択の枠(上・下・左・右の順) */
        gfx_fill8(fb, ADJ_ROW_X, y0, ADJ_ROW_W, ADJ_FRAME_W, ADJ_I_SEL);
        gfx_fill8(fb, ADJ_ROW_X, y0 + ADJ_ROW_H - ADJ_FRAME_W, ADJ_ROW_W, ADJ_FRAME_W, ADJ_I_SEL);
        gfx_fill8(fb, ADJ_ROW_X, y0, ADJ_FRAME_W, ADJ_ROW_H, ADJ_I_SEL);
        gfx_fill8(fb, ADJ_ROW_X + ADJ_ROW_W - ADJ_FRAME_W, y0, ADJ_FRAME_W, ADJ_ROW_H, ADJ_I_SEL);
    }
    text20(fb, &k_name[i], 1u, ADJ_LABEL_X, y0 + ADJ_LABEL_BASE, (uint8_t)ALIGN_LEFT, ADJ_R_ROW_WHITE);
    n = put_num(ids, 0u, (uint16_t)(k_t[i] / 60u));                                              /* 目安 = 「始まり〜終わり時」(終わり = 次の時間帯の始まり) */
    ids[n++] = (uint8_t)ADJ_G20_TILDE;
    n = put_num(ids, n, (uint16_t)(k_t[(i + 1u) & 3u] / 60u));
    ids[n++] = (uint8_t)ADJ_G20_HOUR;
    text20(fb, ids, n, ADJ_LABEL_X + ADJ_NAME_ADV + ADJ_HINT_GAP, y0 + ADJ_LABEL_BASE, (uint8_t)ALIGN_LEFT, ADJ_R_ROW_DIM);

    style = (val <= k_min_pct[i]) ? (uint8_t)ST_DIS : ((v->pressed == (uint8_t)(ADJ_BTN_MINUS0 + i)) ? (uint8_t)ST_BTN_ON : (uint8_t)ST_BTN);          /* 「−」 */
    draw_button(fb, ADJ_MINUS_X, y0 + ADJ_MINUS_Y, ADJ_MINUS_W, ADJ_MINUS_H, style, (uint8_t)UNDER_ROW);
    ids[0] = (uint8_t)G30_MINUS;
    text30(fb, ids, 1u, ADJ_MINUS_X + (ADJ_MINUS_W / 2), y0 + ADJ_VAL_BASE, k_style[style].text);
    style = (val >= 100u) ? (uint8_t)ST_DIS : ((v->pressed == (uint8_t)(ADJ_BTN_PLUS0 + i)) ? (uint8_t)ST_BTN_ON : (uint8_t)ST_BTN);               /* 「+」 */
    draw_button(fb, ADJ_PLUS_X, y0 + ADJ_PLUS_Y, ADJ_PLUS_W, ADJ_PLUS_H, style, (uint8_t)UNDER_ROW);
    ids[0] = (uint8_t)G30_PLUS;
    text30(fb, ids, 1u, ADJ_PLUS_X + (ADJ_PLUS_W / 2), y0 + ADJ_VAL_BASE, k_style[style].text);

    n = put_num(ids, 0u, val);                                                                   /* 数値「45%」 */
    ids[n++] = (uint8_t)G30_PCT;
    text30(fb, ids, n, ADJ_VAL_CX, y0 + ADJ_VAL_BASE, (uint8_t)ADJ_R_ROW_WHITE);

    gfx_fill8(fb, ADJ_BAR_X, y0 + ADJ_BAR_Y, ADJ_BAR_W, ADJ_BAR_H, ADJ_I_BARBG);               /* バー: 塗りの幅 = 値 x 64 / 100(切り捨て) */
    if ((((int32_t)val * ADJ_BAR_W) / 100) != 0) {
        gfx_fill8(fb, ADJ_BAR_X, y0 + ADJ_BAR_Y, ((int32_t)val * ADJ_BAR_W) / 100, ADJ_BAR_H, ADJ_I_BAR);
    }
}

void ui_render_adj(const adj_view_t *v, uint8_t *fb)
{
    static const uint8_t k_title[5] = { ADJ_G20_TITLE0, ADJ_G20_TITLE1, ADJ_G20_TITLE2, ADJ_G20_TITLE3, ADJ_G20_TITLE4 };
    static const uint8_t k_ok[2]    = { ADJ_G20_OK0, ADJ_G20_OK1 };
    static const uint8_t k_back[2]  = { ADJ_G20_BACK0, ADJ_G20_BACK1 };
    uint8_t ok, bk, i;

    if ((v == NULL) || (fb == NULL)) {
        return;
    }
    gfx_fill8(fb, 0, 0, GFX_W, GFX_H, ADJ_I_BG);                                                 /* 1 地(左 480 列の全画素) */
    gfx_fill8(fb, 0, 0, GFX_W, ADJ_HDR_H, ADJ_I_HDR);                                            /* 2 ヘッダー */
    text20(fb, k_title, 5u, ADJ_TITLE_X, ADJ_TITLE_BASE, (uint8_t)ALIGN_LEFT, ADJ_R_HDR_WHITE);
    ok = ((v->preview != 0u) || (v->pressed == (uint8_t)ADJ_BTN_OK)) ? (uint8_t)ST_OK_ON : (uint8_t)ST_OK;     /* 3 確認・戻る */
    bk = (v->pressed == (uint8_t)ADJ_BTN_BACK) ? (uint8_t)ST_BACK_ON : (uint8_t)ST_BACK;
    draw_button(fb, ADJ_OK_X, ADJ_OK_Y, ADJ_OK_W, ADJ_OK_H, ok, (uint8_t)UNDER_HDR);
    button_text20(fb, ADJ_OK_X, ADJ_OK_W, k_ok, 2u, ok);
    draw_button(fb, ADJ_BACK_X, ADJ_BACK_Y, ADJ_BACK_W, ADJ_BACK_H, bk, (uint8_t)UNDER_HDR);
    button_text20(fb, ADJ_BACK_X, ADJ_BACK_W, k_back, 2u, bk);
    for (i = 0u; i < 4u; i++) {                                                                  /* 4 行 */
        draw_row(fb, v, i);
    }
}

#else
typedef int ui_adj_unit_t;      /* APP_BRIGHT = 0 でも空の翻訳単位にしない */
#endif /* APP_BRIGHT */
