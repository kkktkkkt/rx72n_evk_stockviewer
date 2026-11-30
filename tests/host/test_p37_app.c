/* test_p37_app.c - 完全消灯(Phase 8b では「夜 0%」= -DAPP_BRIGHT_V_NIGHT=0。Phase 7a の夜間消灯を置き換えた)と時計・天気画面(Phase 6)の組み合わせの結合試験(テスト担当。docs/test-report.md の Phase 3〜7 の節)。
 *   test_app_main.c の T_BRIGHT は時刻未同期の clk_ui で株価画面だけ、T_CLK_PRODUCT は輝度なしだった。ここは両方を同時に:
 *   本物の app_main.c・bright_core.c・ui_logic.c・ui_render.c に、偽の LCD・タッチ・UART・clk_ui(時刻が同期した値)を与え、
 *   消灯中のタッチが時計・天気画面でも「起こすだけ」(更新要求なし・画面は戻らない・切り替えタイマに触らない)、起こしている間は普通のタップ、UART の x は消灯中も効く、を確かめる。
 *   偽物の部分(上の約 240 行)は test_app_main.c と同じ。 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <setjmp.h>
#include "test_framework.h"

#pragma GCC diagnostic ignored "-Wunused-variable"      /* ビルドの種類によって使わない補助がある */
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"

#include "platform.h"
#include "r_cmt_rx_if.h"
#include "../../src/app/app_debug.h"
#include "../../src/app/app_logfmt.h"
#include "../../src/app/lcd_panel.h"
#include "../../src/app/touch_ft5x.h"
#include "../../src/app/wifi_at.h"
#include "../../src/app/ui_logic.h"
#include "../../src/app/ui_render.h"
#include "../../src/app/ui_assets.h"
#include "../../src/app/gfx.h"

#define FB_BYTES  ((size_t)GFX_STRIDE * GFX_H)
#define MAX_LINES 512

/* ------------------------------------------------------------ 偽物: ログ・g_app_dbg */
static char     g_lines[MAX_LINES][APPLOG_LINE_MAX];
static unsigned g_nlines;
static unsigned g_drops;
volatile app_dbg_t g_app_dbg;

void app_debug_init(void) { memset((void *)&g_app_dbg, 0, sizeof g_app_dbg); }
void app_debug_set_err(uint32_t code, uint32_t detail) { g_app_dbg.err_code = code; g_app_dbg.err_detail = detail; }
void app_debug_touch(const uint16_t x, const uint16_t y, const uint8_t points) { g_app_dbg.raw_x = x; g_app_dbg.raw_y = y; g_app_dbg.raw_points = points; }
void app_log_init(void) { }
void app_log_line(const char *s, size_t n)
{
    if ((s == NULL) || (n == 0u) || (n >= APPLOG_LINE_MAX) || (g_nlines >= MAX_LINES)) { g_drops++; return; }
    memcpy(g_lines[g_nlines], s, n);
    g_lines[g_nlines][n] = '\0';
    g_nlines++;
}
void app_log_poll(void) { }
uint32_t app_log_drops(void) { return g_drops; }
uint32_t app_log_rx_event(void) { return 0u; }

/* UART 受信文字のスクリプト(tick に達した時に 1 文字。1 tick に 1 文字) */
typedef struct { uint32_t tick; char ch; } cmd_t;
static const cmd_t *g_cmds; static unsigned g_ncmds, g_cmd_i;
static uint32_t g_tick_now;                       /* 偽物が見る「今の tick」(フックが s_tick を写す) */
int app_log_getc(void)
{
    if ((g_cmd_i < g_ncmds) && (g_tick_now >= g_cmds[g_cmd_i].tick)) { return (int)(unsigned char)g_cmds[g_cmd_i++].ch; }
    return -1;
}

/* ------------------------------------------------------------ 偽物: CMT・LCD・タッチ */
static void (*g_cb)(void *);
bool R_CMT_CreatePeriodic(uint32_t frequency_hz, void (*callback)(void *pdata), uint32_t *channel)
{
    CHECK_EQ(frequency_hz, 100);
    g_cb = callback;
    *channel = 0u;
    return true;
}

static uint8_t g_fb[2][FB_BYTES];
static uint8_t g_fb0_at_init[FB_BYTES];           /* lcd_init が呼ばれた時の面 0 */
static unsigned g_n_lcd_init, g_n_touch_init, g_n_touch_read;
static int      g_busy;                           /* 入れ替えの反映待ち(周回数) */
static uint8_t  g_pending, g_front;               /* 受け付けた面 / 今の表示面 */
static unsigned g_flip_n; static uint8_t g_flip_log[64];
static const uint32_t *g_flip_pal_log[512];       /* 受け付けた入れ替えのパレット(lcd_flip = NULL、lcd_flip_pal = 渡された配列) */
static const uint32_t *g_pending_pal, *g_front_pal;   /* 受け付けたパレット(NULL = 変えない)/ 今表示しているパレット */
static unsigned g_n_flip_pal, g_n_pal_same;       /* lcd_flip_pal の回数 / 今表示中と同じパレットでの lcd_flip_pal(§13.2 の 4 の違反) */
#if APP_CLK_PREVIEW
#define SNAP_N (32u)
static uint8_t g_snap[SNAP_N][FB_BYTES];          /* 入れ替えを受け付けた時の面の中身(i 番目の入れ替え = g_snap[i]) */
#define SNAP(i, n) do { if ((n) < SNAP_N) { memcpy(g_snap[(n)], g_fb[(i) & 1u], FB_BYTES); } } while (0)
#else
#define SNAP(i, n) ((void)0)
#endif

bool lcd_init(void)
{
    g_n_lcd_init++;
    g_front_pal = ui_pal;                             /* R_GLCDC_Open が ui_pal を書く(起動時の表示) */
    memcpy(g_fb0_at_init, g_fb[0], FB_BYTES);
#ifdef T_LCD_FAIL
    app_debug_set_err(APP_ERR_LCD_OPEN, 3u);
    return false;
#else
    return true;
#endif
}
uint8_t *lcd_fb(uint8_t i) { return g_fb[i & 1u]; }
lcd_flip_t lcd_flip(uint8_t i)
{
    if (g_busy > 0) { return LCD_FLIP_BUSY; }
    g_busy = 2;
    g_pending = i;
    g_pending_pal = NULL;
    SNAP(i, g_flip_n);
    if (g_flip_n < sizeof g_flip_log) { g_flip_log[g_flip_n] = i; }
    if (g_flip_n < sizeof g_flip_pal_log / sizeof g_flip_pal_log[0]) { g_flip_pal_log[g_flip_n] = NULL; }
    g_flip_n++;
    return LCD_FLIP_OK;
}
lcd_flip_t lcd_flip_pal(uint8_t i, const uint32_t *pal)
{
    if (g_busy > 0) { return LCD_FLIP_BUSY; }
    g_n_flip_pal++;
    if (pal == g_front_pal) { g_n_pal_same++; }
    g_busy = 2;
    g_pending = i;
    g_pending_pal = pal;
    SNAP(i, g_flip_n);
    if (g_flip_n < sizeof g_flip_log) { g_flip_log[g_flip_n] = i; }
    if (g_flip_n < sizeof g_flip_pal_log / sizeof g_flip_pal_log[0]) { g_flip_pal_log[g_flip_n] = pal; }
    g_flip_n++;
    return LCD_FLIP_OK;
}
bool lcd_flip_busy(void) { return g_busy > 0; }
uint32_t lcd_underflow_poll(void) { return 0u; }
static unsigned g_n_bl; static uint8_t g_bl_lv[128];      /* lcd_bl_set の呼び出し(8b) */
bool lcd_bl_start(void) { return true; }
void lcd_bl_set(uint8_t pct) { if (g_n_bl < sizeof g_bl_lv) { g_bl_lv[g_n_bl] = pct; } g_n_bl++; }
void bl_read_hw_status(applog_hw_t *hw) { memset(hw, 0, sizeof *hw); }

static const nav_sample_t *g_touch_script;        /* 1 tick に 1 標本。tick 番号 = 配列の添字 + g_touch_t0 */
static unsigned g_touch_n; static uint32_t g_touch_t0;
bool touch_init(void)
{
    g_n_touch_init++;
#ifdef T_TOUCH_FAIL
    app_debug_set_err(APP_ERR_TOUCH_OPEN, 1u);
    return false;
#else
    return true;
#endif
}
bool touch_read(nav_sample_t *out)
{
    memset(out, 0, sizeof *out);
    g_n_touch_read++;
    if ((g_tick_now >= g_touch_t0) && ((g_tick_now - g_touch_t0) < g_touch_n)) { *out = g_touch_script[g_tick_now - g_touch_t0]; }
    return true;
}

/* ------------------------------------------------------------ 偽物: wifi_at の API(製品のとき) */
static unsigned g_n_wx_init, g_n_wx_poll, g_n_wx_state, g_n_req, g_lines_at_wx_init;
static uint32_t g_wx_poll_ms, g_wx_init_ms, g_ui_ms;
static unsigned g_req_src[16];
static stk_view_t g_stk;                          /* stk_ui が返す表示値(フックが書き換える) */
static clk_view_t g_clk = { .clock_min = 0xFFFFu, .kind = (uint8_t)CLK_UNKNOWN };   /* clk_ui が返す表示値(既定 = 時刻未同期。フックが書き換える) */
static unsigned g_n_clk_ui; static uint32_t g_clk_ui_ms;
#if APP_WX_PRODUCT
void wx_init(uint32_t now_ms) { g_n_wx_init++; g_wx_init_ms = now_ms; g_lines_at_wx_init = g_nlines; }
void wx_poll(uint32_t now_ms) { g_n_wx_poll++; g_wx_poll_ms = now_ms; }
wx_req_t wx_request(wx_src_t src, uint32_t now_ms) { (void)now_ms; if (g_n_req < 16u) { g_req_src[g_n_req] = (unsigned)src; } g_n_req++; return WX_REQ_OK; }
void stk_ui(stk_view_t *out, uint32_t now_ms) { *out = g_stk; g_ui_ms = now_ms; }
void wx_log_state(uint32_t now_ms) { (void)now_ms; g_n_wx_state++; }
void clk_ui(clk_view_t *out, uint32_t now_ms) { *out = g_clk; g_clk_ui_ms = now_ms; g_n_clk_ui++; }
#endif

/* ------------------------------------------------------------ 被試験物 */
static jmp_buf g_jb;
static unsigned g_iter, g_max_iter;
static void loop_hook(void);
#define app_log_poll() (loop_hook(), app_log_poll())
#include "../../src/app/app_main.c"
#undef app_log_poll

static void (*g_on_tick)(uint32_t);               /* 各 tick の頭(タッチ・取得の表示値の更新) */

static void loop_hook(void)
{
    g_iter++;
    if (g_busy > 0) {
        g_busy--;
        if (g_busy == 0) { g_front = g_pending; if (g_pending_pal != NULL) { g_front_pal = g_pending_pal; } }
    }
    if (g_iter > g_max_iter) { longjmp(g_jb, 1); }
    if (g_cb != NULL) {                           /* 1 周回 = 10ms */
        g_cb(NULL);
        g_tick_now = s_tick;
        if (g_on_tick != NULL) { g_on_tick(g_tick_now); }
    }
}

/* ------------------------------------------------------------ 補助 */
static unsigned count_prefix(const char *p)
{
    unsigned i, n = 0u;
    for (i = 0u; i < g_nlines; i++) { if (strncmp(g_lines[i], p, strlen(p)) == 0) { n++; } }
    return n;
}
static int find_line(const char *p, unsigned from)
{
    unsigned i;
    for (i = from; i < g_nlines; i++) { if (strncmp(g_lines[i], p, strlen(p)) == 0) { return (int)i; } }
    return -1;
}

/* view を ui_render した基準(左 480 列だけ比べる) */
static uint8_t g_ref[FB_BYTES];
static void render_ref(const stk_view_t *v)
{
    static ui_t r;
    ui_init(&r, 0u);
    ui_set_view(&r, v);
    memset(g_ref, 0xA5, sizeof g_ref);
    ui_render(&r, g_ref);
}
static bool same_left480(const uint8_t *a, const uint8_t *b)
{
    unsigned y;
    for (y = 0u; y < GFX_H; y++) { if (memcmp(a + ((size_t)y * GFX_STRIDE), b + ((size_t)y * GFX_STRIDE), GFX_W) != 0) { return false; } }
    return true;
}
static bool front_is(const stk_view_t *v) { render_ref(v); return same_left480(g_fb[g_front], g_ref); }

/* i 番目の [scr] 行(0 起点)を探して、期待の前半と tick を調べる。tick は want_tick */
static bool scr_line_is(unsigned idx, bool to_clock, const clk_view_t *c, uint32_t want_tick)
{
    char want[160];
    int at = -1;
    unsigned i, seen = 0u;
    size_t n;
    const char *tk;

    for (i = 0u; i < g_nlines; i++) { if (strncmp(g_lines[i], "[scr] ", 6) == 0) { if (seen == idx) { at = (int)i; break; } seen++; } }
    if (at < 0) { return false; }
    n = applog_fmt_scr(want, sizeof want, to_clock, (uint8_t)(to_clock ? (1u + clk_view_kind(c)) : 0u), c->clock_min, clk_view_kind(c), c->have != 0u, c->temp, want_tick);
    return (n != 0u) && (strcmp(g_lines[at], want) == 0) && ((tk = strstr(g_lines[at], "tick=")) != NULL) && ((uint32_t)strtoul(tk + 5, NULL, 10) == want_tick);
}

static void run(unsigned max_iter)
{
    g_max_iter = max_iter;
    if (setjmp(g_jb) == 0) { app_main(); }
}

static void check_boot_lines(void)
{
    int b = find_line("[boot] fw=", 0), l = find_line("[init] stage=lcd ", 0), t = find_line("[init] stage=touch ", 0);
    int m = find_line("[init] stage=timer ", 0), p = find_line("[init] stage=loop ", 0);

    CHECK(b == 0);
    CHECK(l > b); CHECK(t > l); CHECK(m > t); CHECK(p > m);
    CHECK_EQ(g_n_lcd_init, 1); CHECK_EQ(g_n_touch_init, 1);
#ifdef T_LCD_FAIL
    CHECK(strncmp(g_lines[l], "[init] stage=lcd ok=0 err=1 detail=3", 36) == 0);
#else
    CHECK(strncmp(g_lines[l], "[init] stage=lcd ok=1 err=0 detail=0", 36) == 0);
#endif
#ifdef T_TOUCH_FAIL
    CHECK(strncmp(g_lines[t], "[init] stage=touch ok=0 err=3 detail=1", 38) == 0);
    CHECK_EQ(g_n_touch_read, 0);                  /* 失敗したタッチは読まない */
#else
    CHECK(strncmp(g_lines[t], "[init] stage=touch ok=1 err=0 detail=0", 38) == 0);
#endif
    CHECK(strncmp(g_lines[m], "[init] stage=timer ok=1 ", 24) == 0);
#if APP_PERF_BENCH && !defined(T_LCD_FAIL)
    CHECK(find_line("[perf] n=", p) == p + 1);                              /* [perf] は LCD が使える時だけ */
#endif
}
/* ================================================================ 完全消灯(夜 0%)x 時計・天気画面の結合(製品 + clk_ui の値の注入 + 実物の bright_core・ui_logic) */
#if !(APP_WX_PRODUCT && APP_BRIGHT)
#error "この試験は製品(APP_WX = 1)と APP_BRIGHT = 1 の既定で書いてある"
#endif
#if APP_BRIGHT_V_NIGHT != 0
#error "この試験は -DAPP_BRIGHT_V_NIGHT=0(夜 = 完全消灯)で書いてある"
#endif

typedef struct { unsigned tick; int to_clock; } scr_t;
static unsigned scr_all(scr_t *o, unsigned max)       /* [scr] 行を順に: to と tick */
{
    unsigned i, n = 0u;
    for (i = 0u; i < g_nlines && n < max; i++) {
        const char *l = g_lines[i], *tk;
        if (strncmp(l, "[scr] to=", 9) != 0) { continue; }
        o[n].to_clock = (strncmp(l + 9, "clock", 5) == 0);
        tk = strstr(l, "tick=");
        o[n].tick = (tk != NULL) ? (unsigned)strtoul(tk + 5, NULL, 10) : 0u;
        n++;
    }
    return n;
}

static clk_view_t clk_in(uint16_t m)
{
    clk_view_t c;
    memset(&c, 0, sizeof c);
    c.clock_min = m; c.have = 1u; c.kind = (uint8_t)CLK_SUN; c.temp = 18; c.mon = 11u; c.day = 27u; c.wday = 5u;
    return c;
}

/* 全ログ行に、秘密・応答の本文の語・IP / MAC の形が無い(設計 §7.8・§13.9・U-9・U-C10 の機械検査の一部) */
static unsigned scan_secrets(void)
{
    static const char *const words[] = { "\"current\"", "latitude", "generationtime", "temperature_2m", "weather_code", "open-meteo", "regularMarketPrice", "HTTP/1", "query1", "Date:", "GET /", "+IPD", "ssid", "SSID", "password" };
    unsigned i, k, n = 0u;
    for (i = 0u; i < g_nlines; i++) {
        const char *l = g_lines[i], *p;
        for (k = 0u; k < sizeof words / sizeof words[0]; k++) { if (strstr(l, words[k]) != NULL) { n++; } }
        for (p = l; *p != 0; p++) {
            unsigned a, b, c, d, m[6];
            if ((*p >= '0') && (*p <= '9') && ((p == l) || ((p[-1] != '.') && !((p[-1] >= '0') && (p[-1] <= '9'))))) {
                if (sscanf(p, "%u.%u.%u.%u", &a, &b, &c, &d) == 4) { n++; }
                if (sscanf(p, "%2x:%2x:%2x:%2x:%2x:%2x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) == 6) { n++; }
            }
        }
    }
    return n;
}

static void tick_fn(uint32_t t)
{
    if (t == 2600u) { g_stk.clock_min = 1380u; g_clk = clk_in(1380u); }      /* 23:00 = 夜(0%)に入る(時計・天気画面の最中) */
    if (t == 9000u) { g_stk.clock_min = 420u;  g_clk = clk_in(420u); }       /* 07:00 = 朝(70%)。起こしている最中 */
}

static nav_sample_t g_tp[12100];

int main(void)
{
    static const cmd_t cmds[] = { { 7200u, 'x' } };
    static const unsigned want_tick[17]  = { 1, 1000, 1500, 2500, 3000, 4000, 4104, 5104, 5604, 6604, 7104, 8199, 8699, 9699, 10199, 11199, 11699 };
    stk_view_t v;
    scr_t sc[64], tr[64];
    unsigned i, nsc, ntr = 0u, bad_tr = 0u;

    memset(&v, 0, sizeof v);
    v.net = STK_NET_ON; v.have_any = 1u; v.clock_min = 600u; v.upd_min = 552u;
    v.row[0].have = 1u; v.row[0].price_x100 = 243300; v.row[0].diff_x100 = 5500; v.row[0].pct_bp = 231; v.row[0].mkt = STK_MKT_TRADING;
    g_stk = v;
    g_clk = clk_in(600u);
    for (i = 0u; i < 12100u; i++) { g_tp[i].pressed = false; g_tp[i].points = 0u; g_tp[i].x = 100u; g_tp[i].y = 100u; }
    g_tp[2700].pressed = true; g_tp[2700].points = 1u; g_tp[2701] = g_tp[2700];        /* P1: 消灯中・時計・天気画面の最中 = 起こすだけ */
    g_tp[4100] = g_tp[2700];   g_tp[4101] = g_tp[2700];                                 /* P2: 起こしている間(時計・天気画面)= 普通のタップ */
    g_tp[8300] = g_tp[2700];   g_tp[8301] = g_tp[2700];                                 /* P3: 消灯中・時計・天気画面の最中 = 起こすだけ */
    g_touch_script = g_tp; g_touch_n = 12100u; g_touch_t0 = 0u;
    g_cmds = cmds; g_ncmds = 1u;
    g_on_tick = tick_fn;
    memset(g_fb, 0xCC, sizeof g_fb);

    run(12000u);

    TEST("N-C1 起動: [bl] mode=on cause=boot が 1 行(cur=100 slot=none)。時刻が分かっている昼は消えない。10 秒で最初の時計・天気画面(tick 1000)");
    check_boot_lines();
    CHECK(find_line("[bl] mode=on cause=boot pct=100 cur=100 slot=none clk=none tick=0\r\n", 0) > 0);
    nsc = scr_all(sc, 64u);
    CHECK(nsc >= 17u);
    {   /* 起動直後の最初の描き直し(tick 1。株価の表示値が起動中の値から変わる)の次が、10 秒後の時計・天気画面 */
        unsigned first_clock = 0u;
        for (i = 0u; i < nsc && first_clock == 0u; i++) { if (sc[i].to_clock != 0) { first_clock = sc[i].tick; } }
        CHECK_EQ(first_clock, 1000);
    }

    TEST("N-C2 夜 0% に入る(tick 2600。時計・天気画面の最中): [bl] mode=off cause=slot pct=0 cur=100 clk=2300。cur は 20 tick ごとに 1% 下がる(tick 2620 で 99)。画面の切り替えは止まらない(tick 3000 で株価へ)");
    CHECK(find_line("[bl] mode=off cause=slot pct=0 cur=100 slot=night clk=2300 tick=2600\r\n", 0) > 0);
    CHECK_EQ(g_bl_lv[0], 99); CHECK_EQ(g_bl_lv[3], 96);

    TEST("N-C3 目標 0% の間・時計・天気画面でのタッチ(P1 = tick 2700・2701): 30% で起こす([bl] cause=touch pct=30 cur=30 tick=2700。即時)。[ev] btn=tap も更新要求も出ない。画面は時計・天気のまま(tick 3000 まで)で、株価へ戻らない");
    CHECK(find_line("[bl] mode=dim cause=touch pct=30 cur=30 slot=night clk=2300 tick=2700\r\n", 0) > 0);
    CHECK_EQ(g_bl_lv[4], 30);
    {
        unsigned early = 0u;
        for (i = 0u; i < nsc; i++) { if (sc[i].tick >= 2600u && sc[i].tick < 3000u && !sc[i].to_clock) { early++; } }
        CHECK_EQ(early, 0);                                   /* 2600〜2999 に株価画面(to=stock)の行がない = 早く戻っていない */
    }

    TEST("N-C4 起こしている間(時計・天気画面)のタッチ(P2 = tick 4100・4101): 普通のタップ = [ev] btn=tap src=touch 1 行 + wx_request 1 回 + 株価画面へ(tick 4104)。起こしは P2 の最後の押下 4101 + 3000 = 7101 まで延びる(5701 では戻り始めない)。7101 から 30 → 0 へ(25 段 + 1 段で tick 7621 に cause=reach)");
    CHECK_EQ(count_prefix("[ev] btn=tap src=touch\r\n"), 1);
    CHECK(find_line("[bl] mode=off cause=timeout pct=0 cur=30 slot=night clk=2300 tick=5701\r\n", 0) < 0);
    CHECK(find_line("[bl] mode=off cause=timeout pct=0 cur=30 slot=night clk=2300 tick=7101\r\n", 0) > 0);
    CHECK(find_line("[bl] mode=off cause=reach pct=0 cur=0 slot=night clk=2300 tick=7621\r\n", 0) > 0);
    CHECK_EQ(g_bl_lv[5], 29); CHECK_EQ(g_bl_lv[29], 5); CHECK_EQ(g_bl_lv[30], 0);

    TEST("N-C5 UART の x(tick 7200。目標 0%・株価画面): [ev] btn=tap src=uart + wx_request(src=uart)。起こさない(次の起こしは tick 8300 のタッチ)");
    CHECK_EQ(count_prefix("[ev] btn=tap src=uart\r\n"), 1);
    CHECK_EQ(g_n_req, 2);
    CHECK_EQ(g_req_src[0], WX_SRC_TOUCH);
    CHECK_EQ(g_req_src[1], WX_SRC_UART);
    {   /* [bl] の行を順に並べる: boot・slot 2600・touch 2700・timeout 7101・reach 7621・touch 8300・slot 9000・reach 9800 の 8 行だけ(UART の x で増える行がない) */
        static const char *const want_bl[8] = {
            "[bl] mode=on cause=boot pct=100 cur=100 slot=none clk=none tick=0\r\n",
            "[bl] mode=off cause=slot pct=0 cur=100 slot=night clk=2300 tick=2600\r\n",
            "[bl] mode=dim cause=touch pct=30 cur=30 slot=night clk=2300 tick=2700\r\n",
            "[bl] mode=off cause=timeout pct=0 cur=30 slot=night clk=2300 tick=7101\r\n",
            "[bl] mode=off cause=reach pct=0 cur=0 slot=night clk=2300 tick=7621\r\n",
            "[bl] mode=dim cause=touch pct=30 cur=30 slot=night clk=2300 tick=8300\r\n",
            "[bl] mode=dim cause=slot pct=70 cur=30 slot=morn clk=0700 tick=9000\r\n",
            "[bl] mode=dim cause=reach pct=70 cur=70 slot=morn clk=0700 tick=9800\r\n" };
        unsigned nb = 0u, mism = 0u;
        for (i = 0u; i < g_nlines; i++) {
            if (strncmp(g_lines[i], "[bl] ", 5) == 0) { if (nb < 8u && strcmp(g_lines[i], want_bl[nb]) != 0) { mism++; } nb++; }
        }
        CHECK_EQ(nb, 8);
        CHECK_EQ(mism, 0);
    }

    TEST("N-C6 目標 0% に戻った後・時計・天気画面でのタッチ(P3 = tick 8300): 起こすだけ。[ev] は増えない(touch は 1 のまま)。朝になる(tick 9000)と起こしは終わり、30 → 70% へ 40 段(tick 9800 で到達)");
    CHECK_EQ(count_prefix("[ev] btn=tap src=touch\r\n"), 1);
    CHECK_EQ(count_prefix("[bl] "), 8);
    CHECK_EQ(g_n_bl, 72);                                     /* 4 + 1 + 26 + 1 + 40 */
    CHECK_EQ(g_bl_lv[31], 30); CHECK_EQ(g_bl_lv[32], 31); CHECK_EQ(g_bl_lv[71], 70);

    TEST("N-C7 画面の切り替えの全記録: 消灯中も起こしている間も、タッチの飲み込みは切り替えタイマに触らない。切り替わった tick の列が期待(タップ 4104・UART x 7199 で最初からになる以外は 10 秒 / 5 秒の周期)と一致");
    for (i = 0u; i < nsc; i++) { if (ntr == 0u || tr[ntr - 1u].to_clock != sc[i].to_clock) { tr[ntr++] = sc[i]; } }
    CHECK_EQ(ntr, 17);
    for (i = 0u; i < ntr && i < 17u; i++) {
        if (tr[i].tick != want_tick[i] || tr[i].to_clock != (int)((i & 1u) == 1u)) { bad_tr++; printf("  NG 切り替え %u: tick %u(期待 %u)to_clock %d\n", i, tr[i].tick, want_tick[i], tr[i].to_clock); }
    }
    CHECK_EQ(bad_tr, 0);
    CHECK_EQ(g_drops, 0);
    CHECK_EQ(count_prefix("[err] "), 0);
    CHECK_EQ(g_n_wx_poll, g_iter - 1u);
    CHECK_EQ(scan_secrets(), 0);                          /* 全ログ行に本文の語・IP・MAC の形がない */
    TEST_REPORT("test_p37_app(完全消灯 x 時計・天気画面)");
}
