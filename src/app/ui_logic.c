/* ui_logic.c - 株価ビューの画面の状態(標準Cのみ。docs/design.md §6・§13.3・§15.4) */
#include <string.h>
#include "ui_logic.h"

enum { TS_IDLE = 0, TS_PEND, TS_HELD, TS_BLOCK };    /* 待機 / 押下確定待ち / 押下中 / 無視して離し待ち */

static void ev_push(ui_t *u, ui_ev_type_t type, ui_src_t src, uint16_t x, uint16_t y)
{
    if (type == UI_EV_TAP) {
        if (u->screen == (uint8_t)UI_SCR_ADJ) {
            return;                      /* 調整画面ではタップ・UART の x を無視する(更新要求にしない。画面も戻さない。§15.5) */
        }
        ui_set_screen(u, (uint8_t)UI_SCR_STOCK, u->now);       /* タップ = 株価画面へ戻す(§13.3)。更新要求は app_main が UI_EV_TAP を見て行う */
    }
    if (u->ev_n >= UI_EV_Q) {
        u->ev_lost++;                    /* 満杯なら新しいものを捨てる */
        return;
    }
    u->ev[u->ev_h].type = (uint8_t)type;
    u->ev[u->ev_h].src  = (uint8_t)src;
    u->ev[u->ev_h].x    = x;
    u->ev[u->ev_h].y    = y;
    u->ev_h = (uint8_t)((u->ev_h + 1u) % UI_EV_Q);
    u->ev_n++;
}

void ui_init(ui_t *u, uint32_t now_ms)
{
    memset(u, 0, sizeof(*u));
    u->view.net       = (uint8_t)STK_NET_OFF;
    u->view.clock_min = (uint16_t)STK_NONE16;
    u->view.upd_min   = (uint16_t)STK_NONE16;
    u->cview.clock_min = (uint16_t)CLK_CLOCK_NONE;
    u->cview.kind      = (uint8_t)CLK_UNKNOWN;
    u->rep_btn = (uint8_t)ADJ_BTN_NONE;
    u->aview.pressed = 255u;
    u->aview.cur     = (uint8_t)BR_SLOT_NONE;
    u->t_scr = now_ms;
    u->now   = now_ms;
}

bool ui_event_pop(ui_t *u, ui_ev_t *out)
{
    if ((u == NULL) || (u->ev_n == 0u)) {
        return false;
    }
    if (out != NULL) {
        *out = u->ev[u->ev_t];
    }
    u->ev_t = (uint8_t)((u->ev_t + 1u) % UI_EV_Q);
    u->ev_n--;
    return true;
}

void ui_tap_inject(ui_t *u, ui_src_t src)
{
    ev_push(u, UI_EV_TAP, src, 0u, 0u);
}

bool ui_touch_down(const ui_t *u)
{
    return u->down != 0u;
}

void ui_update(ui_t *u, const nav_sample_t *s, uint32_t now)
{
    bool down, multi;
    uint32_t el;

    u->now = now;                        /* 標本なしでも更新する(ui_tap_inject が使う) */
    if (s == NULL) {
        return;                          /* 標本なし: 状態を変えない */
    }
    if (u->armed == 0u) {                /* 固着ガード: 離した標本が UI_ARM_N 個続くまで、押下はすべて無視する */
        u->arm_cnt = s->pressed ? 0u : (uint8_t)(u->arm_cnt + 1u);
        if (u->arm_cnt >= (uint8_t)UI_ARM_N) {
            u->armed = 1u;
            u->ts = TS_IDLE;
            u->tcnt = 0u;
        }
        return;
    }
    down  = s->pressed && (s->x < (uint16_t)UI_TOUCH_W) && (s->y < (uint16_t)UI_TOUCH_H);   /* 範囲外の座標は押下にしない */
    multi = down && (s->points >= 2u);
    u->down = down ? 1u : 0u;
    if ((u->ts == TS_IDLE) || (u->ts == TS_PEND)) {
        if (!down) {
            u->ts = TS_IDLE;
            u->tcnt = 0u;
        } else if (multi) {
            u->ts = TS_BLOCK;            /* 2点以上は押下にしない。全部離れるまで無視 */
            u->tcnt = 0u;
        } else {
            u->ts = TS_PEND;
            u->tcnt++;
            if (u->tcnt >= UI_TAP_DOWN_N) {
                u->ts = TS_HELD;
                u->tcnt = 0u;
                u->t_down = now;
                u->px = s->x;
                u->py = s->y;
                u->rep_n = 0u;
                u->press_adj = (u->screen == (uint8_t)UI_SCR_ADJ) ? 1u : 0u;
                u->rep_btn = bright_adj_hit(s->x, s->y);
                if (u->rep_btn > (uint8_t)(ADJ_BTN_PLUS0 + 3)) {
                    u->rep_btn = (uint8_t)ADJ_BTN_NONE;       /* リピートは − / + だけ */
                }
                if (u->screen == (uint8_t)UI_SCR_ADJ) {
                    ev_push(u, UI_EV_PRESS, UI_SRC_TOUCH, u->px, u->py);
                }
            }
        }
    } else if (down) {                   /* HELD / BLOCK: 触れている間は離しのカウントを戻す */
        u->tcnt = 0u;
        if (u->ts == TS_HELD) {
            el = (uint32_t)(now - u->t_down);
            if (u->screen == (uint8_t)UI_SCR_ADJ) {
                if ((u->rep_btn != (uint8_t)ADJ_BTN_NONE) && (bright_adj_hit(s->x, s->y) != u->rep_btn)) {
                    u->rep_btn = (uint8_t)ADJ_BTN_NONE;       /* 別のボタンへ動いた: 離すまで再開しない */
                }
                if ((u->rep_btn != (uint8_t)ADJ_BTN_NONE) &&
                    (el >= ((uint32_t)UI_REP_FIRST_MS + ((uint32_t)UI_REP_MS * (uint32_t)u->rep_n)))) {
                    u->rep_n++;
                    ev_push(u, UI_EV_REPEAT, UI_SRC_TOUCH, u->px, u->py);
                }
            } else if (el >= (uint32_t)APP_ADJ_HOLD_MS) {
                u->ts = TS_BLOCK;        /* 長押し: 1 回だけ。離れるまで何も起こさない(タップにしない) */
                ev_push(u, UI_EV_LONG, UI_SRC_TOUCH, u->px, u->py);
            } else {
                /* 押し続けている */
            }
            if ((u->ts == TS_HELD) && (el > UI_TAP_HOLD_MAX_MS)) {
                u->ts = TS_BLOCK;        /* 長すぎる押しはタップにしない。離れるまで待つ */
            }
        }
    } else {
        u->tcnt++;
        if (u->tcnt >= UI_TAP_UP_N) {
            if ((u->ts == TS_HELD) && (u->screen != (uint8_t)UI_SCR_ADJ) && (u->press_adj == 0u) && ((uint32_t)(now - u->t_down) <= UI_TAP_HOLD_MAX_MS)) {
                ev_push(u, UI_EV_TAP, UI_SRC_TOUCH, 0u, 0u);
            }
            u->ts = TS_IDLE;
            u->tcnt = 0u;
        }
    }
}

void ui_set_view(ui_t *u, const stk_view_t *v)
{
    if (v != NULL) {
        u->view = *v;
    }
}

void ui_set_clk(ui_t *u, const clk_view_t *v)
{
    if (v != NULL) {
        u->cview = *v;
    }
}

void ui_set_adj(ui_t *u, const adj_view_t *v)
{
    if (v != NULL) {
        u->aview = *v;
    }
}

void ui_set_screen(ui_t *u, uint8_t scr, uint32_t now_ms)
{
    u->screen = (scr <= (uint8_t)UI_SCR_ADJ) ? scr : (uint8_t)UI_SCR_STOCK;
    u->t_scr  = now_ms;
}

void ui_screen_step(ui_t *u, uint32_t now_ms)
{
    uint32_t el = (uint32_t)(now_ms - u->t_scr);
    bool usable = (u->cview.clock_min <= (uint16_t)CLK_MINUTES_MAX);

    if (u->screen == (uint8_t)UI_SCR_ADJ) {
        return;                          /* 調整中は自動で切り替えない(t_scr も動かさない。§15.5) */
    }
    if (u->screen == (uint8_t)UI_SCR_CLOCK) {
        if (!usable || (el >= (uint32_t)APP_DWELL_CLOCK_MS)) {
            ui_set_screen(u, (uint8_t)UI_SCR_STOCK, now_ms);
        }
    } else if (usable && (el >= (uint32_t)APP_DWELL_STOCK_MS)) {
        ui_set_screen(u, (uint8_t)UI_SCR_CLOCK, now_ms);        /* 使えない間は t_scr を動かさず待つ */
    } else {
        /* そのまま */
    }
}

uint8_t ui_pal_id(const ui_t *u)
{
    if (u->screen == (uint8_t)UI_SCR_ADJ) {
        return (uint8_t)ADJ_PAL_ID;
    }
    return (u->screen == (uint8_t)UI_SCR_CLOCK) ? (uint8_t)(1u + clk_view_kind(&u->cview)) : 0u;
}

bool ui_view_changed(const ui_t *u)
{
    if ((u->drawn_valid == 0u) || (u->screen != u->drawn_screen)) {
        return true;
    }
    if (u->screen == (uint8_t)UI_SCR_ADJ) {
        return memcmp(&u->aview, &u->adrawn, sizeof(u->aview)) != 0;
    }
    if (u->screen == (uint8_t)UI_SCR_CLOCK) {
        return memcmp(&u->cview, &u->cdrawn, sizeof(u->cview)) != 0;
    }
    return memcmp(&u->view, &u->drawn, sizeof(u->view)) != 0;
}

void ui_view_mark(ui_t *u)
{
    if (u->screen == (uint8_t)UI_SCR_ADJ) {
        u->adrawn = u->aview;
    } else if (u->screen == (uint8_t)UI_SCR_CLOCK) {
        u->cdrawn = u->cview;
    } else {
        u->drawn = u->view;
    }
    u->drawn_screen = u->screen;
    u->drawn_valid = 1u;
}
