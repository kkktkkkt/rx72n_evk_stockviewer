/* app_main.c - 株価ビュー(docs/design.md §7.2・§13・§15)。取得の結果(stk_ui)を表示(ui_set_view -> ui_render)へつなぐ。時計・天気画面との切り替えは ui_screen_step。
 * 長押し(UI_EV_LONG)で輝度調整画面(UI_SCR_ADJ。§15.5)。調整画面の押下(PRESS / REPEAT)は bright_adj_press へ、時間切れは bright_update の BR_CHG_ADJ_END
 * 起動: app_log_init -> [boot] -> ui_init + 面0に描画 -> lcd_init -> touch_init -> 10msタイマ -> [perf] -> wx_init -> ループ
 * ループ: app_log_poll -> 反映待ちの完了確認 -> (10msごと)[hb]/[err]/UART1文字/touch/stk_ui -> ui_set_view/ui_update/[ev]+更新要求 -> wx_poll(APP_WX_PRODUCT) -> 描画(裏面 -> 入れ替え)
 * 表示の入力: APP_STK_PREVIEW = 1 は決まった 8 状態、APP_CLK_PREVIEW = 1 / 2 は決まった株価 + 時計・天気(§13.2)、APP_WX_PRODUCT = 1 は取得の結果(stk_ui)、どれも 0 は「起動中・オフライン」のまま。
 * 時計・天気画面の値(ui_set_clk)は、製品では clk_ui(取得の結果)、プレビューでは固定の値。時刻が未同期の間は ui_screen_step が切り替えず、株価画面のまま。
 * 描画: 画面のパレットが今表示中のものと違うときは、lcd_flip_pal(NoReflect 1 回 + BufferChange)で面とパレットを同じ垂直同期で入れ替える。
 * UART出力の仕様: docs/design-uart.md §10・docs/design.md §7.5。ログ用の大きいバッファは static(メインループ専用。割り込みから使わない)。 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "platform.h"
#include "r_cmt_rx_if.h"
#include "board_pins.h"
#include "app_debug.h"
#include "app_logfmt.h"
#include "nav_logic.h"
#include "touch_decode.h"
#include "touch_ft5x.h"
#include "lcd_panel.h"
#include "gfx.h"
#include "ui_logic.h"
#include "ui_render.h"
#include "ui_assets.h"
#if APP_CLK_PREVIEW
#include "clk_assets.h"
#endif
#include "app_main.h"
#if APP_BRIGHT
#include "bright_core.h"         /* 8b: 時間帯の自動輝度(docs/design.md §15) */
#include "bl_pwm.h"              /* [hw] 用の bl_read_hw_status */
#endif
#if APP_WIFI_ON
#include "wifi_at.h"
#endif

#define APP_TICK_HZ        (1000u / NAV_SAMPLE_MS)    /* 100Hz = 10ms */
#define APP_HB_TICKS       (APP_TICK_HZ)              /* [hb] 周期 = 1秒(100tick) */
#define APP_ERR_A_TICKS    (10u)                      /* [err] (A) は100msに1行まで */
#define APP_ERR_B_TICKS    (APP_TICK_HZ)              /* [err] (B) は1秒に1行まで */
#define APP_PREVIEW_TICKS  (300u)                     /* APP_STK_PREVIEW: 8 状態を 3 秒ごとに切り替える。APP_CLK_PREVIEW = 1: 株価 ↔ 時計・天気を 3 秒ごと */

static volatile uint32_t s_tick;                 /* 10ms ごとに +1(CMT割り込み) */

static ui_t    s_ui;                             /* 状態機械(メインループ専用) */
#if APP_WX_PRODUCT
static stk_view_t s_view;                        /* 取得の結果から作った表示用の値(stk_ui)。10ms ごとに作り直す */
static clk_view_t s_cview;                       /* 時計・天気画面の表示用の値(clk_ui)。同じく 10ms ごと */
#endif
static uint8_t s_back;                           /* 次に描く面(表示中でない方)。表示中 = s_back ^ 1 */
static bool    s_flip_pending;                   /* lcd_flip を受け付けた。表示面が変わるまで裏面に書かない */
static bool    s_draw_ok;                        /* LCD が使える(lcd_init 成功、flip の致命エラーなし) */
static uint8_t s_pal_shown;                      /* 今表示しているパレット番号(0 = 株価。R_GLCDC_Open が ui_pal を書いた) */
static uint8_t s_pal_next;                       /* 受け付けた入れ替えのパレット番号(完了で s_pal_shown になる) */

#if APP_CLK_PREVIEW
/* 株価画面の固定の表示値(状態 S1 と同じ。ui_preview_view は APP_STK_PREVIEW = 1 のときだけ作られるため、ここに持つ) */
static const stk_view_t s_clk_stock = {
    .net = (uint8_t)STK_NET_ON, .have_any = 1u, .clock_min = 555u, .upd_min = 552u,
    .row = {
        { .have = 1u, .mkt = (uint8_t)STK_MKT_TRADING, .price_x100 = 243300,  .diff_x100 = 5500,   .pct_bp = 231 },
        { .have = 1u, .mkt = (uint8_t)STK_MKT_TRADING, .price_x100 = 5754123, .diff_x100 = -13313, .pct_bp = -23 },
        { .have = 1u, .mkt = (uint8_t)STK_MKT_CLOSED,  .price_x100 = 718278,  .diff_x100 = 0,      .pct_bp = 0 },
    },
};
#endif

/* ログ用(メインループ専用) */
static char           s_line[APPLOG_LINE_MAX];
static applog_state_t s_st;
static uint8_t        s_scan[APP_DBG_FOUND_MAX];
static uint32_t       s_err_code;                /* 最後に [err] (A) で出した値 */
static uint32_t       s_err_detail;
static uint32_t       s_err_tick;
static bool           s_err_sent;                /* (A) を一度でも出したか */
static uint32_t       s_rxerr_tick;
static bool           s_rxerr_sent;

#if APP_BRIGHT   /* ---- 8b 時間帯の自動輝度 ---- */
static bright_t s_br;
static uint16_t s_br_clk = STK_NONE16;          /* [bl] の clk 用(直近の bright_update に渡した時刻) */
static bool     s_bl_ok;                        /* lcd_init と lcd_bl_start が成功した(失敗のとき lcd_bl_set を呼ばない) */
static uint8_t  s_adj_btn = (uint8_t)ADJ_BTN_NONE;   /* 調整画面で押下確定したボタン番号(離れるまでの押下表示に使う) */
#endif

static void tick_callback(void *pdata)
{
    (void)pdata;
    s_tick++;
}

/* s_line に整形済みの n バイトを送る(n == 0 は整形失敗として drop に数える) */
static void emit(size_t n)
{
    app_log_line(s_line, n);
}

static void log_state(const char *tag, bool with_range)
{
    s_st.tick            = g_app_dbg.tick;
    s_st.err_code        = g_app_dbg.err_code;
    s_st.err_detail      = g_app_dbg.err_detail;
    s_st.i2c_fail_total  = g_app_dbg.i2c_fail_total;
    s_st.drop            = app_log_drops();
    s_st.frames          = g_app_dbg.frames;
    s_st.uf              = g_app_dbg.uf;
    s_st.raw_x           = g_app_dbg.raw_x;
    s_st.raw_y           = g_app_dbg.raw_y;
    s_st.x_min           = g_app_dbg.x_min;
    s_st.x_max           = g_app_dbg.x_max;
    s_st.y_min           = g_app_dbg.y_min;
    s_st.y_max           = g_app_dbg.y_max;
    s_st.raw_points      = g_app_dbg.raw_points;
    s_st.scr             = g_app_dbg.scr;
    s_st.demo            = g_app_dbg.demo;
    s_st.i2c_fail_streak = g_app_dbg.i2c_fail_streak;
    s_st.found_count     = g_app_dbg.found_count;
    emit(applog_fmt_state(s_line, sizeof(s_line), tag, &s_st, with_range));
}

static void log_scan(void)
{
    uint8_t i;
    uint8_t n = g_app_dbg.found_count;

    if (n > APP_DBG_FOUND_MAX) {
        n = (uint8_t)APP_DBG_FOUND_MAX;
    }
    for (i = 0u; i < n; i++) {
        s_scan[i] = g_app_dbg.found_addr[i];
    }
    emit(applog_fmt_scan(s_line, sizeof(s_line), n, s_scan));
}

/* ok=1 のときは err=0 detail=0 固定。ok=0 のときは g_app_dbg の値 */
static void log_init(const char *stage, bool ok)
{
    emit(applog_fmt_init(s_line, sizeof(s_line), stage, ok,
                         ok ? 0u : g_app_dbg.err_code, ok ? 0u : g_app_dbg.err_detail));
}

static void log_err(uint32_t code, uint32_t detail)
{
    emit(applog_fmt_err(s_line, sizeof(s_line), code, detail));
}

/* タップを `[ev] btn=tap src=<touch|uart>` にする(設計 §7.5) */
static void log_event(const ui_ev_t *e)
{
    if (e->type == (uint8_t)UI_EV_TAP) {
        emit(applog_fmt_ev_tap(s_line, sizeof(s_line), (e->src == (uint8_t)UI_SRC_TOUCH) ? "touch" : "uart"));
    }
}

/* 入れ替えを受け付けた画面を `[scr] ...` にする(設計 §13.9。受け付けるたびに 1 行)。tick は [hb] と同じ 10ms カウンタ */
static void log_scr(uint8_t pal)
{
    const clk_view_t *c = &s_ui.cview;

    if (s_ui.screen == (uint8_t)UI_SCR_ADJ) {      /* [scr] to=adj pal=9(§15.9) */
        emit(applog_fmt_scr_adj(s_line, sizeof(s_line), c->clock_min, clk_view_kind(c), c->have != 0u, c->temp, g_app_dbg.tick));
        return;
    }
    emit(applog_fmt_scr(s_line, sizeof(s_line), s_ui.screen == (uint8_t)UI_SCR_CLOCK, pal, c->clock_min,
                        clk_view_kind(c), c->have != 0u, c->temp, g_app_dbg.tick));
}

/* [err] (A) g_app_dbg の (err_code, err_detail) の変化 / (B) UART受信異常 */
static void log_errors(uint32_t now)
{
    uint32_t code   = g_app_dbg.err_code;
    uint32_t detail = g_app_dbg.err_detail;
    uint32_t ev;

    if ((applog_err_changed(code, detail, s_err_code, s_err_detail) != 0) &&
        (!s_err_sent || (applog_due(now, s_err_tick, APP_ERR_A_TICKS) != 0))) {
        s_err_code   = code;
        s_err_detail = detail;
        s_err_tick   = now;
        s_err_sent   = true;
        log_err(code, detail);
    }
    if (!s_rxerr_sent || (applog_due(now, s_rxerr_tick, APP_ERR_B_TICKS) != 0)) {
        ev = app_log_rx_event();
        if (ev != 0u) {
            s_rxerr_tick = now;
            s_rxerr_sent = true;
            log_err(APP_ERR_UART_RX, ev);
        }
    }
}

#if APP_BRIGHT
/* 8b: [bl] を 1 行(状態 = s_br。cause を渡す)。tick は [hb] と同じ 10ms カウンタ */
static void log_bl(uint8_t cause)
{
    emit(applog_fmt_bl(s_line, sizeof(s_line), bright_mode_name(s_br.target), bright_cause_name(cause), s_br.target, s_br.cur,
                       bright_slot_name(s_br.slot), s_br_clk, g_app_dbg.tick));
}

/* 8b: s のとき [hw](P67・GPTW1 のレジスタの値) */
static void log_hw(void)
{
    applog_hw_t hw;

    bl_read_hw_status(&hw);
    emit(applog_fmt_hw(s_line, sizeof(s_line), &hw));
}

/* 8c: [adj] を 1 行(状態 = s_br。ev = adj_ev_t)。m d e n = 朝・昼・夕・夜の設定値 */
static void log_adj(uint8_t ev)
{
    emit(applog_fmt_adj(s_line, sizeof(s_line), bright_adj_ev_name(ev), bright_slot_name(s_br.sel), s_br.val[0], s_br.val[1], s_br.val[2], s_br.val[3], g_app_dbg.tick));
}

/* 8c: 調整画面を開く(長押し・UART a)。すでに開いていれば何もしない。選択行 = 今の時間帯(未同期は昼) */
static void adj_open(uint32_t now_ms)
{
    if (s_ui.screen == (uint8_t)UI_SCR_ADJ) {
        return;
    }
    bright_adj_enter(&s_br, now_ms);
    ui_set_screen(&s_ui, (uint8_t)UI_SCR_ADJ, now_ms);
    s_adj_btn = (uint8_t)ADJ_BTN_NONE;
    log_adj((uint8_t)ADJ_EV_ENTER);
}

/* 8c: 調整画面を閉じた後(bright_core 側は閉じ済み)。株価画面へ戻す(切り替えタイマは最初から。更新要求にはしない)。ev = ADJ_EV_CLOSE / ADJ_EV_TIMEOUT */
static void adj_close(uint32_t now_ms, uint8_t ev)
{
    ui_set_screen(&s_ui, (uint8_t)UI_SCR_STOCK, now_ms);
    s_adj_btn = (uint8_t)ADJ_BTN_NONE;
    log_adj(ev);
}

/* 8c: bright_adj_press / bright_adj_next の結果を [adj] にする(NONE = 変わらなかった = 行なし。CLOSE は呼び出し側が adj_close) */
static void adj_result(uint8_t ev)
{
    if (ev != (uint8_t)ADJ_EV_NONE) {
        log_adj(ev);
    }
}

/* 8c: ui_logic のイベント。LONG = 調整画面へ、PRESS / REPEAT = 押した場所のボタンの操作(タップ = 更新要求は tick_step が見る) */
static void adj_event(const ui_ev_t *e, uint32_t now_ms)
{
    uint8_t btn, ev;

    if (e->type == (uint8_t)UI_EV_LONG) {
        adj_open(now_ms);
    } else if ((e->type == (uint8_t)UI_EV_PRESS) || (e->type == (uint8_t)UI_EV_REPEAT)) {
        btn = bright_adj_hit(e->x, e->y);
        if (e->type == (uint8_t)UI_EV_PRESS) {
            s_adj_btn = btn;
        }
        ev = bright_adj_press(&s_br, btn, now_ms);
        if (ev == (uint8_t)ADJ_EV_CLOSE) {
            adj_close(now_ms, ev);
        } else {
            adj_result(ev);
        }
    } else {
        /* TAP など */
    }
}

/* 8c: 調整画面の表示値(設定値・今の時間帯・選択行・プレビュー + 押している間のボタン)を ui へ渡す */
static void adj_view_step(void)
{
    adj_view_t av;

    bright_adj_view(&s_br, &av);
    if (ui_touch_down(&s_ui) && (s_adj_btn <= (uint8_t)ADJ_BTN_BACK)) {
        av.pressed = s_adj_btn;
    }
    ui_set_adj(&s_ui, &av);
}

/* 8b: bright_update の結果を反映する。cur が変われば lcd_bl_set、目標が変われば [bl]、なめらかな変化が終われば [bl cause=reach]。
 * 8c: 調整画面が操作なしで閉じたら(BR_CHG_ADJ_END)株価画面へ戻して [adj] ev=timeout */
static void bright_apply(uint8_t chg, uint32_t now_ms)
{
    if (((chg & BR_CHG_CUR) != 0u) && s_bl_ok) {
        lcd_bl_set(s_br.cur);
    }
    if ((chg & BR_CHG_ADJ_END) != 0u) {
        adj_close(now_ms, (uint8_t)ADJ_EV_TIMEOUT);
    }
    if ((chg & BR_CHG_TARGET) != 0u) {
        log_bl(s_br.cause);
    }
    if ((chg & BR_CHG_REACH) != 0u) {
        log_bl((uint8_t)BRIGHT_C_REACH);
    }
}
#endif

/* 受信コマンド(1 tick に1文字): x = 更新(タップと同じ)、s ? は応答、b a n + - は輝度の試験用(§15.9。n + - は調整画面の間だけ)。それ以外(p d を含む)は無視(設計 §7.3) */
static void uart_command(uint32_t now_ms)
{
    int ch = app_log_getc();

    (void)now_ms;                /* APP_WX_PRODUCT = 0 では使わない */
    if (ch < 0) {
        return;
    }
    switch (applog_cmd_parse(ch)) {
    case APPLOG_CMD_WX:    ui_tap_inject(&s_ui, UI_SRC_UART); break;     /* 更新の仮想タップ(調整画面の間は ui_logic が捨てる)。取得は UI_EV_TAP を見て tick_step が行う */
#if APP_BRIGHT
    case APPLOG_CMD_BL:    bright_force_next(&s_br); break;              /* 試験用。次の bright_update(同じ tick)で [bl cause=uart] */
    case APPLOG_CMD_ADJ:                                                 /* 試験用: 調整画面を開く / 閉じる */
        if (s_ui.screen == (uint8_t)UI_SCR_ADJ) {
            bright_adj_leave(&s_br, now_ms);
            adj_close(now_ms, (uint8_t)ADJ_EV_CLOSE);
        } else {
            adj_open(now_ms);
        }
        break;
    case APPLOG_CMD_NEXT:  adj_result(bright_adj_next(&s_br, now_ms)); break;     /* 調整画面の間だけ: 選択行を次へ(ほかは bright_core が NONE を返す) */
    case APPLOG_CMD_UP:    adj_result(bright_adj_press(&s_br, (uint8_t)(ADJ_BTN_PLUS0 + s_br.sel), now_ms)); break;     /* 選択行 +5% */
    case APPLOG_CMD_DOWN:  adj_result(bright_adj_press(&s_br, (uint8_t)(ADJ_BTN_MINUS0 + s_br.sel), now_ms)); break;    /* 選択行 -5% */
#endif
    case APPLOG_CMD_STATE:
        log_state("st", true);
        if (g_app_dbg.found_count > 0u) {
            log_scan();
        }
#if APP_WX_PRODUCT
        wx_log_state(now_ms);
#endif
#if APP_BRIGHT
        log_bl((uint8_t)BRIGHT_C_STATE);
        log_adj((uint8_t)ADJ_EV_STATE);
        log_hw();
#endif
        break;
    case APPLOG_CMD_HELP:
        emit(applog_fmt_help(s_line, sizeof(s_line)));
        break;
    default:
        break;                   /* 未知の文字は無視 */
    }
}

/* 10ms ごとの処理 */
static void tick_step(uint32_t now, uint32_t *last_hb, uint32_t *last_uf, bool touch_ok)
{
    static nav_sample_t smp;
    const nav_sample_t *real = NULL;
    uint32_t now_ms = now * NAV_SAMPLE_MS;
    ui_ev_t  ev;

    g_app_dbg.tick = now;
    if (applog_due(now, *last_hb, APP_HB_TICKS) != 0) {
        *last_hb = now;
        log_state("hb", false);  /* タッチ処理より前。touch_ok や読取失敗で飛ばされない */
    }
    log_errors(now);
    uart_command(now_ms);        /* 1 tick に1文字。touch_ok 判定より前 */

    /* 失敗した周期は標本なし(NULL)として渡す(状態を壊さない)。touch_ok が偽でも ui_update は毎周期呼ぶ */
    if (touch_ok && touch_read(&smp)) {
        if (smp.pressed) {
            app_debug_touch(smp.x, smp.y, smp.points);
        } else {
            g_app_dbg.raw_points = 0u;
        }
        real = &smp;
    }
#if APP_BRIGHT   /* 8b: 目標 0% のとき最初のタッチは起こすだけ(離しは 3 標本連続で確定)。更新要求・画面の切り替えにしない(標本なし = 状態を変えない) */
    if ((real != NULL) && !bright_filter(&s_br, real->pressed, now_ms)) {
        real = NULL;
    }
#endif
#if APP_STK_PREVIEW
    ui_set_view(&s_ui, &ui_preview_view[(now / APP_PREVIEW_TICKS) % UI_PREVIEW_N]);   /* 8 つの決まった状態を 3 秒ごとに */
#elif APP_CLK_PREVIEW == 1
    {   /* 株価(S1)↔ 時計・天気(C0〜C11 を順に)を 3 秒ごとに。偶数番 = 株価、奇数番 = 時計・天気 C((番 - 1) / 2 mod 12)。画面は tick で決める */
        static uint32_t n_last;
        uint32_t n = now / APP_PREVIEW_TICKS;

        ui_set_view(&s_ui, &s_clk_stock);
        ui_set_clk(&s_ui, &clk_preview_view[(n / 2u) % CLK_PREVIEW_N]);
        if (n != n_last) {
            n_last = n;
            ui_set_screen(&s_ui, (uint8_t)(n & 1u), now_ms);
        }
    }
#elif APP_CLK_PREVIEW == 2
    ui_set_view(&s_ui, &s_clk_stock);                     /* 固定の値(C0 = 09:41 晴れ 18°)を、本物の切り替え(ui_screen_step)で */
    ui_set_clk(&s_ui, &clk_preview_view[0]);
#elif APP_WX_PRODUCT
    stk_ui(&s_view, now_ms);     /* 3 銘柄の値・市場の状態・Wi-Fi の状態・時計・更新時刻(設計 §3.9・§4.4) */
    ui_set_view(&s_ui, &s_view);
    clk_ui(&s_cview, now_ms);    /* 時刻・日付・天気(設計 §13.8)。時刻が未同期の間は clock_min = 0xFFFF で、ui_screen_step が時計・天気画面へ切り替えない */
    ui_set_clk(&s_ui, &s_cview);
#endif
#if APP_BRIGHT   /* 8b: 時間帯の判定(株価の時計 clock_min。取得のないビルドは未同期 = 昼の値)。取得・描画・画面の切り替えは止めない */
#if APP_WX_PRODUCT
    s_br_clk = s_view.clock_min;
#endif
    bright_apply(bright_update(&s_br, now_ms, s_br_clk), now_ms);
#endif
    ui_update(&s_ui, real, now_ms);
#if (!APP_STK_PREVIEW) && (APP_CLK_PREVIEW != 1)
    ui_screen_step(&s_ui, now_ms);   /* 株価 10 秒 ↔ 時計・天気 5 秒。時刻が分かるまで(cview が未同期の間)は株価のまま */
#endif
    g_app_dbg.scr = s_ui.screen;     /* [hb] の scr(製品では 0 = 株価、1 = 時計・天気) */
    while (ui_event_pop(&s_ui, &ev)) {
        log_event(&ev);
#if APP_BRIGHT
        adj_event(&ev, now_ms);      /* 長押し = 調整画面、調整画面の押下 */
#endif
#if APP_WX_PRODUCT
        if (ev.type == (uint8_t)UI_EV_TAP) {
            (void)wx_request((ev.src == (uint8_t)UI_SRC_TOUCH) ? WX_SRC_TOUCH : WX_SRC_UART, now_ms);   /* タップ = 更新 */
        }
#endif
    }
#if APP_BRIGHT
    adj_view_step();
#endif
    if (applog_due(now, *last_uf, APP_HB_TICKS) != 0) {
        *last_uf = now;
        g_app_dbg.uf += lcd_underflow_poll();
    }
}

/* 描画: 表示キーが変わり、前回の入れ替えが済んでいれば、裏面に全画面を描いて入れ替えを依頼する */
static void draw_step(void)
{
    uint8_t pal;

    if (!s_draw_ok || s_flip_pending || !ui_view_changed(&s_ui)) {
        return;
    }
    pal = ui_pal_id(&s_ui);
    ui_render(&s_ui, lcd_fb(s_back));
    /* パレットが変わるときだけ lcd_flip_pal(NoReflect は 1 回)。同じなら今までどおり(§13.2 の 4) */
    switch ((pal != s_pal_shown) ? lcd_flip_pal(s_back, ui_pal_ptr(pal)) : lcd_flip(s_back)) {
    case LCD_FLIP_OK:
        s_flip_pending = true;
        s_pal_next = pal;
        ui_view_mark(&s_ui);
        log_scr(pal);
        break;
    case LCD_FLIP_FAIL:
        s_draw_ok = false;       /* 致命: 描画を止める(表示は直前の絵のまま)。APP_ERR_LCD_FLIP は lcd_flip が記録 */
        break;
    default:
        break;                   /* BUSY: 次の周回でもう一度 */
    }
}

#if APP_PERF_BENCH
/* 描画の所要時間(design-uart.md §10.5)。裏面だけに描くので表示は乱れない。10msカウンタの差から 1回あたり µs を出す */
static uint32_t bench_us(void (*fn)(void))
{
    uint32_t t0 = s_tick;
    uint32_t i;

    for (i = 0u; i < APP_PERF_N; i++) {
        fn();
    }
    return (s_tick - t0) * (NAV_SAMPLE_MS * 1000u) / APP_PERF_N;
}

static void bench_copy(void)   { gfx_blit8(lcd_fb(s_back), ui_strip[0][0], UI_W, 0, 0, UI_W, UI_ROW_H, 0, ui_row_y0[0]); }
static void bench_render(void) { ui_render(&s_ui, lcd_fb(s_back)); }

static void log_perf(void)
{
    uint32_t copy_us, home_us;

    copy_us = bench_us(bench_copy);      /* 行の帯 1 枚(480x74)のコピー */
    home_us = bench_us(bench_render);    /* 全画面の描き直し */
    emit(applog_fmt_perf(s_line, sizeof(s_line), APP_PERF_N, copy_us, home_us, 0u));   /* slide は無い(0。書式は変えない) */
}
#endif

void app_main(void)
{
    uint32_t     cmt_ch;
    uint32_t     last = 0u;
    uint32_t     last_hb = 0u;
    uint32_t     last_uf = 0u;
    uint32_t     now;
    bool         touch_ok;

    app_debug_init();
    app_log_init();
    emit(applog_fmt_boot(s_line, sizeof(s_line), __DATE__ " " __TIME__,
                         (uint8_t)APP_LOG_SCI_CH, (uint32_t)APP_LOG_BAUD));
#if APP_WIFI_TEST
    wifi_test_main();            /* 戻らない。LCD・タッチ・製品 UI は動かさない */
#endif

    /* 面0に起動中の画面を描いてから GLCDC を起動する(RAM2 は起動前に書ける) */
    ui_init(&s_ui, 0u);
#if APP_STK_PREVIEW
    ui_set_view(&s_ui, &ui_preview_view[0]);
#elif APP_CLK_PREVIEW
    ui_set_view(&s_ui, &s_clk_stock);
#endif
    ui_render(&s_ui, lcd_fb(0u));
    ui_view_mark(&s_ui);
    s_back = 1u;

    s_draw_ok = lcd_init();      /* 失敗しても続行(原因は g_app_dbg.err_code) */
    if (s_draw_ok) {
        (void)lcd_underflow_poll();  /* 結果は捨てる: 表示開始時の1回は GLCDC の初回検出(実機8回で再現)。uf に数えない */
    }
#if APP_BRIGHT
    s_bl_ok = s_draw_ok && lcd_bl_start();   /* 失敗(lcd_init の失敗・PWM の計算の失敗)のときは lcd_bl_set を呼ばない(後者は GPIO の High のまま点灯) */
#endif
    log_init("lcd", s_draw_ok);
    touch_ok = touch_init();     /* 失敗時はタッチ無効のまま(ui_update は標本なしで動かす) */
    log_init("touch", touch_ok);

    if (!R_CMT_CreatePeriodic(APP_TICK_HZ, tick_callback, &cmt_ch)) {
        app_debug_set_err(APP_ERR_TIMER, 0u);
        log_init("timer", false);
        log_err(APP_ERR_TIMER, 0u);
        for (;;) {
            /* タイマが無いと周期が作れない。止まるが、上の行を出し切るため送信は進める */
            app_log_poll();
        }
    }
    log_init("timer", true);
    log_init("loop", true);
#if APP_PERF_BENCH
    if (s_draw_ok) {
        log_perf();
    }
#endif
#if APP_WX_PRODUCT
    wx_init(s_tick * NAV_SAMPLE_MS);   /* [init] ×4 と [perf] の後。3 秒後に接続を始める(wifi_secret.h が無ければ OFF) */
#endif
#if APP_BRIGHT
    bright_init(&s_br);          /* 100% のまま(lcd_init が点けた)。起動直後に [bl] を 1 行 */
    log_bl((uint8_t)BRIGHT_C_BOOT);
#endif

    for (;;) {
        app_log_poll();          /* 送信キューを進める(非ブロッキング。毎周回) */

        if (s_flip_pending && !lcd_flip_busy()) {   /* 入れ替わった: 前面 = 今まで裏面だった方 */
            s_flip_pending = false;
            s_back ^= 1u;
            s_pal_shown = s_pal_next;
            g_app_dbg.frames++;
        }
        now = s_tick;
        if (now != last) {       /* 10ms の刻みでなければタッチ・UART は進めない */
            last = now;
            tick_step(now, &last_hb, &last_uf, touch_ok);
        }
#if APP_WX_PRODUCT
        wx_poll(now * NAV_SAMPLE_MS);   /* 受信の汲み上げと取得の予定表(毎周回。ブロックしない) */
#endif
        draw_step();
    }
}
