/* test_ui_adj_touch.c - 8c のタッチの規則(docs/design.md §15.4・§15.10 H-B5)。ui_logic.c だけをリンクする(標準 C)。
 *   ① 固着ガード: 起動(ui_init)から押されていない標本が連続 3 つ続くまで、押下はタップ・長押し・PRESS のどれも出さない
 *   ② 長押し: 押下確定から HOLD_MS(1,200ms)ちょうどで UI_EV_LONG を 1 回。1,190ms で離せばタップ。長押しのあと離してもタップにならない・繰り返さない
 *   ③ 標本なし(NULL)は状態を変えない / 2 点・範囲外の座標は押下にしない
 *   ④ 調整画面(UI_SCR_ADJ)の中: タップ・長押しは出ない。PRESS が押下確定で 1 回、REPEAT が 500ms 後から 200ms ごと(− / + のボタンだけ)、3,000ms で止まる・離すまで再開しない・別のボタンへ動いたら止まる
 *   ⑤ 調整画面の間は ui_screen_step が何もしない / UART の x(ui_tap_inject)は捨てる / 表示キー・パレット番号
 *   ⑥ 32bit の now の巻き戻り / 既存のタップ検出(押下 2・離し 3)は変わらない
 * 当たり判定(bright_adj_hit)の表はここで設計 §15.5 の数字から独立に書き、全座標で突き合わせる(test_bright_adj.c も使う)。 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "ui_logic.h"
#include "test_framework.h"

#define T10 (NAV_SAMPLE_MS)
#define HOLD_MS (1200u)      /* 長押しの秒数は設計 §15.4 の数字そのもので試験する(ui_logic.h の APP_ADJ_HOLD_MS を変えると失敗する) */

static nav_sample_t DN(uint8_t points, uint16_t x, uint16_t y)
{
    nav_sample_t s;
    memset(&s, 0, sizeof s);
    s.pressed = true; s.points = points; s.x = x; s.y = y;
    return s;
}

static nav_sample_t UP(void)
{
    nav_sample_t s;
    memset(&s, 0, sizeof s);
    return s;
}

static uint32_t feed(ui_t *u, const nav_sample_t *s, unsigned n, uint32_t t)
{
    unsigned i;
    for (i = 0u; i < n; i++) {
        t += T10;
        ui_update(u, s, t);
    }
    return t;
}

static uint32_t arm(ui_t *u, uint32_t t)
{
    nav_sample_t up = UP();
    return feed(u, &up, UI_ARM_N, t);
}

/* ui_init + 固着ガード + 調整画面にして、最後の時刻を返す */
static uint32_t open_adj(ui_t *u, uint32_t t0)
{
    uint32_t t;
    ui_init(u, t0);
    t = arm(u, t0);
    ui_set_screen(u, UI_SCR_ADJ, t);
    return t;
}

/* イベントを全部取り出して、種類ごとの数と、最後の座標を数える */
typedef struct { unsigned tap, lng, press, rep, other; uint16_t x, y; unsigned total; } evc_t;
static evc_t drain(ui_t *u)
{
    evc_t c;
    ui_ev_t ev;
    memset(&c, 0, sizeof c);
    while (ui_event_pop(u, &ev)) {
        c.total++;
        if (ev.type == UI_EV_TAP) { c.tap++; }
        else if (ev.type == UI_EV_LONG) { c.lng++; c.x = ev.x; c.y = ev.y; }
        else if (ev.type == UI_EV_PRESS) { c.press++; c.x = ev.x; c.y = ev.y; }
        else if (ev.type == UI_EV_REPEAT) { c.rep++; c.x = ev.x; c.y = ev.y; }
        else { c.other++; }
    }
    return c;
}

/* 設計 §15.5 の当たり判定(独立の書き方): 戻り値 = 番号。0〜3 = 行の「−」、4〜7 = 行の「+」、8 = 確認、9 = 戻る、10〜13 = 行のラベル、255 = なし */
static uint8_t ref_hit(unsigned x, unsigned y)
{
    unsigned i, y0;

    if (y < 44u) {
        if ((x >= 226u) && (x < 350u)) { return 8u; }
        if ((x >= 350u) && (x < 480u)) { return 9u; }
        return 255u;
    }
    for (i = 0u; i < 4u; i++) {
        y0 = 48u + (56u * i);
        if ((y >= y0) && (y < (y0 + 56u))) {
            if (x < 144u) { return (uint8_t)(10u + i); }
            if ((x >= 144u) && (x < 224u)) { return (uint8_t)i; }
            if ((x >= 316u) && (x < 396u)) { return (uint8_t)(4u + i); }
            return 255u;
        }
    }
    return 255u;
}

int main(void)
{
    ui_t u;
    ui_ev_t ev;
    nav_sample_t d = DN(1u, 100u, 100u), up = UP();
    nav_sample_t dm = DN(1u, 180u, 130u), dp = DN(1u, 350u, 130u), dok = DN(1u, 300u, 20u), dlab = DN(1u, 50u, 70u), dnone = DN(1u, 260u, 130u);
    uint32_t t, td;
    evc_t c;
    unsigned i, n;

    TEST("定数: 長押し 1,200ms・固着ガード 3 標本・リピート 500ms 後から 200ms ごと 3,000ms まで");
    CHECK_EQ(APP_ADJ_HOLD_MS, HOLD_MS); CHECK_EQ(UI_ARM_N, 3); CHECK_EQ(UI_REP_FIRST_MS, 500); CHECK_EQ(UI_REP_MS, 200); CHECK_EQ(UI_TAP_HOLD_MAX_MS, 3000);
    CHECK_EQ(UI_TOUCH_W, 480); CHECK_EQ(UI_TOUCH_H, 272);

    TEST("① 固着ガード: 起動時から押下が続く(固着)→ 離しが 3 標本続くまで、タップ・長押し・PRESS のどれも出ない(10 秒でも)");
    ui_init(&u, 0u);
    t = feed(&u, &d, 1000u, 0u);
    c = drain(&u);
    CHECK_EQ(c.total, 0);
    t = feed(&u, &up, UI_ARM_N - 1u, t);                     /* 離し 2 標本: まだ */
    t = feed(&u, &d, UI_TAP_DOWN_N, t);                      /* 押下が戻る。まだ無視 */
    t = feed(&u, &d, 200u, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);                       /* 離し 3 標本続いた → armed */
    c = drain(&u);
    CHECK_EQ(c.total, 0);                                    /* ガード中の押下はタップにならない */
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    c = drain(&u);
    CHECK_EQ(c.tap, 1); CHECK_EQ(c.total, 1);                /* その後は普通 */

    TEST("① 固着ガード: 標本なし(NULL)は数えない。離し 2 + NULL + 離し 1 で armed(NULL は状態を変えない)。離し 2 だけでは armed でない");
    ui_init(&u, 0u);
    t = feed(&u, &up, 2u, 0u);
    ui_update(&u, NULL, t + 5u);
    t = feed(&u, &d, 2u, t);                                 /* 押下で数がリセット */
    t = feed(&u, &up, 2u, t);
    ui_update(&u, NULL, t + 5u);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);                      /* まだ armed でない(離しは 2 しか続いていない) */
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u).total, 0);
    ui_init(&u, 0u);
    t = feed(&u, &up, 2u, 0u);
    ui_update(&u, NULL, t + 5u);
    t = feed(&u, &up, 1u, t);                                /* 離しは通算 3 つ(NULL を挟んでも続く)→ armed */
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u).tap, 1);

    TEST("① 固着ガード: 2 点以上・範囲外の座標の標本は「押されている」標本としてガードを進めない(離しではない)");
    ui_init(&u, 0u);
    {
        nav_sample_t m2 = DN(2u, 10u, 10u), oob = DN(1u, 9999u, 9999u);
        t = feed(&u, &up, 2u, 0u);
        t = feed(&u, &m2, 1u, t);
        t = feed(&u, &up, 2u, t);
        t = feed(&u, &oob, 1u, t);
        t = feed(&u, &up, 2u, t);
        t = feed(&u, &d, UI_TAP_DOWN_N, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).total, 0);                        /* まだ armed でないので押下は無視 */
    }

    TEST("② 長押し: 押下確定から 1,200ms ちょうどで UI_EV_LONG を 1 回(1,190ms では出ない)。座標は押下確定の標本");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    td = t;                                                  /* 押下確定の時刻 */
    t = feed(&u, &d, (HOLD_MS - T10) / T10, t);      /* td + 1,190ms */
    CHECK_EQ(t - td, HOLD_MS - T10);
    CHECK_EQ(drain(&u).total, 0);
    t = feed(&u, &d, 1u, t);                                 /* td + 1,200ms */
    CHECK_EQ(t - td, HOLD_MS);
    c = drain(&u);
    CHECK_EQ(c.lng, 1); CHECK_EQ(c.total, 1);
    CHECK_EQ(c.x, 100); CHECK_EQ(c.y, 100);
    CHECK_EQ(u.screen, UI_SCR_STOCK);                        /* ui_logic は画面を変えない(app_main が決める) */

    TEST("② 長押しのあと: 押し続けても繰り返さない(10 秒)・離してもタップにならない・次の押下はまた反応する");
    t = feed(&u, &d, 1000u, t);
    CHECK_EQ(drain(&u).total, 0);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u).total, 0);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    c = drain(&u);
    CHECK_EQ(c.tap, 1); CHECK_EQ(c.total, 1);

    TEST("② 1,190ms で離せばタップ 1 回(長押しにならない)。タップは時計・天気画面からも株価へ戻す");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    ui_set_screen(&u, UI_SCR_CLOCK, t);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    t = feed(&u, &d, (HOLD_MS - T10) / T10, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    c = drain(&u);
    CHECK_EQ(c.tap, 1); CHECK_EQ(c.lng, 0); CHECK_EQ(c.total, 1);
    CHECK_EQ(u.screen, UI_SCR_STOCK);

    TEST("② 長押しは時計・天気画面でも出る(どの画面からでも)。押している途中の標本なし(NULL)は時間を進めない");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    ui_set_screen(&u, UI_SCR_CLOCK, t);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    td = t;
    t = feed(&u, &d, (HOLD_MS - T10) / T10 - 1u, t);   /* td + 1,180ms */
    ui_update(&u, NULL, td + HOLD_MS + 500u);        /* 標本なしは now を記録するだけ。長押しを出さない */
    CHECK_EQ(drain(&u).total, 0);
    t = td + HOLD_MS - T10;
    t = feed(&u, &d, 1u, t);                                 /* td + 1,200ms の押下標本 */
    CHECK_EQ(drain(&u).lng, 1);

    TEST("③ 2 点以上・範囲外の座標は押下にならない(離れるまで無視・タップ 0・長押し 0)。範囲内の最後の画素 (479, 271) は押下");
    {
        nav_sample_t m2 = DN(2u, 10u, 10u), oob1 = DN(1u, 480u, 10u), oob2 = DN(1u, 10u, 272u), edge = DN(1u, 479u, 271u);
        ui_init(&u, 0u);
        t = arm(&u, 0u);
        t = feed(&u, &m2, 200u, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        t = feed(&u, &oob1, 200u, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        t = feed(&u, &oob2, 200u, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).total, 0);
        t = feed(&u, &edge, UI_TAP_DOWN_N, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).tap, 1);
        t = feed(&u, &d, 1u, t);                             /* 押下の途中で 2 点目: 無視(押下確定の前) */
        t = feed(&u, &m2, 3u, t);
        t = feed(&u, &d, 200u, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).total, 0);
    }

    TEST("③ 押している途中の範囲外の標本 1 つ = 離しの標本(押下ではない)。押し直せばまた数える(離し 3 つでタップ)");
    {
        nav_sample_t oob = DN(1u, 600u, 10u);
        ui_init(&u, 0u);
        t = arm(&u, 0u);
        t = feed(&u, &d, UI_TAP_DOWN_N, t);
        t = feed(&u, &oob, 1u, t);
        t = feed(&u, &d, 3u, t);                             /* 離しのカウントは戻る */
        CHECK_EQ(drain(&u).total, 0);
        t = feed(&u, &oob, UI_TAP_UP_N, t);                  /* 範囲外が 3 つ続いたら離し確定 */
        CHECK_EQ(drain(&u).tap, 1);
    }

    TEST("④ 調整画面: 押下確定で PRESS 1 回(座標 = その標本)。押している間は出ない・離してもタップにならない・長押しは出ない(2 秒 → PRESS + REPEAT だけ)");
    t = open_adj(&u, 0u);
    t = feed(&u, &dnone, UI_TAP_DOWN_N - 1u, t);
    CHECK_EQ(drain(&u).total, 0);                            /* 押下確定の前 */
    t = feed(&u, &dnone, 1u, t);
    td = t;
    c = drain(&u);
    CHECK_EQ(c.press, 1); CHECK_EQ(c.total, 1); CHECK_EQ(c.x, 260); CHECK_EQ(c.y, 130);
    t = feed(&u, &dnone, 300u, t);                           /* 余白(ボタンの外)を押し続けても何も出ない */
    c = drain(&u);
    CHECK_EQ(c.total, 0);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u).total, 0);
    CHECK_EQ(u.screen, UI_SCR_ADJ);

    TEST("④ REPEAT(「−」「+」): 押下確定の 500ms 後から 200ms ごと(500・700・…・2,900)で 13 回、3,000ms で止まる。座標は PRESS と同じ。離すまで再開しない");
    for (n = 0u; n < 2u; n++) {
        const nav_sample_t *s = (n == 0u) ? &dm : &dp;
        t = feed(&u, &up, 5u, t);
        t = feed(&u, s, UI_TAP_DOWN_N, t);
        td = t;
        c = drain(&u);
        CHECK_EQ(c.press, 1); CHECK_EQ(c.total, 1);
        {
            unsigned got[16], ng = 0u, k;
            ui_ev_t e2;
            for (k = 0u; k < 16u; k++) { got[k] = 0u; }
            for (k = 0u; k < 400u; k++) {                    /* 4 秒押す。REPEAT の時刻(td からの ms)を記録 */
                t = feed(&u, s, 1u, t);
                while (ui_event_pop(&u, &e2)) {
                    CHECK_EQ(e2.type, UI_EV_REPEAT);
                    CHECK_EQ(e2.x, s->x); CHECK_EQ(e2.y, s->y);
                    if (ng < 16u) { got[ng] = t - td; }
                    ng++;
                }
            }
            CHECK_EQ(ng, 13);
            CHECK_EQ(got[0], 500); CHECK_EQ(got[1], 700); CHECK_EQ(got[2], 900); CHECK_EQ(got[12], 2900);
            CHECK(got[0] == UI_REP_FIRST_MS);
        }
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).total, 0);
    }

    TEST("④ REPEAT は「−」「+」だけ: 確認・戻る・ラベル・余白を押し続けても REPEAT は出ない(PRESS は出る)");
    {
        nav_sample_t db = DN(1u, 400u, 20u);
        const nav_sample_t *ss[4];
        ss[0] = &dok; ss[1] = &db; ss[2] = &dlab; ss[3] = &dnone;
        for (i = 0u; i < 4u; i++) {
            t = feed(&u, &up, 5u, t);
            t = feed(&u, ss[i], UI_TAP_DOWN_N, t);
            c = drain(&u);
            CHECK_EQ(c.press, 1);
            t = feed(&u, ss[i], 280u, t);
            c = drain(&u);
            CHECK_EQ(c.total, 0);
            t = feed(&u, &up, UI_TAP_UP_N, t);
            CHECK_EQ(drain(&u).total, 0);
        }
    }

    TEST("④ REPEAT: 押している場所が別のボタンへ動いたら止まる(元のボタンへ戻っても再開しない)。同じボタンの中で動く間は続く");
    t = feed(&u, &up, 5u, t);
    t = feed(&u, &dm, UI_TAP_DOWN_N, t);
    drain(&u);
    t = feed(&u, &dm, 60u, t);                               /* 600ms: REPEAT 1 回(500)は出ている */
    c = drain(&u);
    CHECK_EQ(c.rep, 1);
    {
        nav_sample_t dm2 = DN(1u, 215u, 150u);               /* 同じ「−」の中(144〜224 x 104〜160)で動く */
        t = feed(&u, &dm2, 100u, t);                         /* 1,600ms まで: 700・900・…・1,500 の 5 回 */
        c = drain(&u);
        CHECK_EQ(c.rep, 5);
    }
    t = feed(&u, &dnone, 3u, t);                             /* 余白へ動いた */
    t = feed(&u, &dm, 100u, t);                              /* 元のボタンへ戻っても再開しない */
    c = drain(&u);
    CHECK_EQ(c.total, 0);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u).total, 0);
    t = feed(&u, &dm, UI_TAP_DOWN_N, t);                     /* 離して押し直せば最初から(PRESS + 500ms 後の REPEAT) */
    c = drain(&u);
    CHECK_EQ(c.press, 1);
    t = feed(&u, &dm, 50u, t);
    CHECK_EQ(drain(&u).rep, 1);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    drain(&u);

    TEST("④ 別の行の「−」へ動いたら止まる(「+」→ 隣の行の「+」も)");
    {
        nav_sample_t dm_r2 = DN(1u, 180u, 190u);              /* 行 2 の「−」(y 160〜216) */
        t = feed(&u, &up, 5u, t);
        t = feed(&u, &dm, UI_TAP_DOWN_N, t);
        drain(&u);
        t = feed(&u, &dm_r2, 100u, t);
        CHECK_EQ(drain(&u).rep, 0);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        drain(&u);
    }

    TEST("④ 調整画面でも ui_tap_inject(UART の x)は捨てる(イベントなし・画面は変わらない・t_scr も変わらない)");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    ui_set_screen(&u, UI_SCR_ADJ, 12345u);
    ui_update(&u, NULL, 20000u);
    ui_tap_inject(&u, UI_SRC_UART);
    CHECK(!ui_event_pop(&u, &ev));
    CHECK_EQ(u.screen, UI_SCR_ADJ);
    CHECK_EQ(u.t_scr, 12345u);
    ui_set_screen(&u, UI_SCR_STOCK, 12345u);
    ui_tap_inject(&u, UI_SRC_UART);
    CHECK(ui_event_pop(&u, &ev));
    CHECK_EQ(ev.type, UI_EV_TAP); CHECK_EQ(ev.src, UI_SRC_UART);

    TEST("④ 押下が調整画面の前から続いていても、調整画面でタップは出ない(離した時にタップを捨てる)");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);                      /* 株価画面で押下確定 */
    ui_set_screen(&u, UI_SCR_ADJ, t);                        /* UART の a など */
    t = feed(&u, &up, UI_TAP_UP_N, t);
    c = drain(&u);
    CHECK_EQ(c.tap, 0);
    CHECK_EQ(u.screen, UI_SCR_ADJ);

    TEST("④ 調整画面で押下確定した押下は、画面が株価へ戻っても(「戻る」)、離したときにタップにならない(更新要求にしない)。次の押下は普通のタップ");
    {
        nav_sample_t db = DN(1u, 400u, 20u);
        t = open_adj(&u, 0u);
        t = feed(&u, &db, UI_TAP_DOWN_N, t);
        c = drain(&u);
        CHECK_EQ(c.press, 1);
        ui_set_screen(&u, UI_SCR_STOCK, t);                  /* app_main が「戻る」で株価へ戻す */
        t = feed(&u, &db, 3u, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).total, 0);
        t = feed(&u, &d, UI_TAP_DOWN_N, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u).tap, 1);
    }

    TEST("⑤ 調整画面の間は ui_screen_step が何もしない(t_scr を動かさない。時計が使えても 100 秒でも)。戻すと切り替えが最初から数え直される");
    ui_init(&u, 0u);
    {
        clk_view_t cv;
        memset(&cv, 0, sizeof cv);
        cv.clock_min = 581u; cv.kind = CLK_SUN;
        ui_set_clk(&u, &cv);
    }
    ui_set_screen(&u, UI_SCR_ADJ, 1000u);
    ui_screen_step(&u, 1000u + APP_DWELL_STOCK_MS);
    ui_screen_step(&u, 1000u + 100000u);
    CHECK_EQ(u.screen, UI_SCR_ADJ); CHECK_EQ(u.t_scr, 1000u);
    ui_set_screen(&u, UI_SCR_STOCK, 200000u);
    ui_screen_step(&u, 200000u + APP_DWELL_STOCK_MS - 1u);
    CHECK_EQ(u.screen, UI_SCR_STOCK);
    ui_screen_step(&u, 200000u + APP_DWELL_STOCK_MS);
    CHECK_EQ(u.screen, UI_SCR_CLOCK);

    TEST("⑤ 調整画面の表示キー: ui_pal_id = 9、ui_set_adj の値が変わると再描画、画面が変わると再描画、見えていない画面の値は見ない");
    ui_init(&u, 0u);
    {
        adj_view_t av;
        memset(&av, 0, sizeof av);
        av.v[0] = 70u; av.v[1] = 100u; av.v[2] = 45u; av.v[3] = 5u; av.cur = 1u; av.sel = 1u; av.pressed = 255u;
        ui_view_mark(&u);
        CHECK(!ui_view_changed(&u));
        ui_set_screen(&u, UI_SCR_ADJ, 0u);
        CHECK_EQ(ui_pal_id(&u), 9);
        CHECK(ui_view_changed(&u));                          /* 画面が変わった */
        ui_set_adj(&u, &av);
        ui_view_mark(&u);
        CHECK(!ui_view_changed(&u));
        av.v[2] = 50u;
        ui_set_adj(&u, &av);
        CHECK(ui_view_changed(&u));                          /* 値が変わった */
        ui_view_mark(&u);
        CHECK(!ui_view_changed(&u));
        av.pressed = 4u;
        ui_set_adj(&u, &av);
        CHECK(ui_view_changed(&u));                          /* 押下の表示が変わった */
        ui_view_mark(&u);
        ui_set_adj(&u, NULL);                                /* NULL は何もしない */
        CHECK(!ui_view_changed(&u));
        ui_set_screen(&u, UI_SCR_STOCK, 0u);
        CHECK_EQ(ui_pal_id(&u), 0);
        CHECK(ui_view_changed(&u));
        ui_view_mark(&u);
        av.v[0] = 5u;
        ui_set_adj(&u, &av);                                 /* 見えていない調整画面の値は見ない */
        CHECK(!ui_view_changed(&u));
    }
    CHECK_EQ(UI_SCR_ADJ, 2);

    TEST("⑥ 32bit の now の巻き戻りをまたいでも同じ: 長押し(1,200ms)・PRESS・REPEAT の列");
    ui_init(&u, 0u);
    t = arm(&u, 0xFFFFFFFFu - 600u);                         /* 固着ガードの途中で巻き戻る */
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    td = t;
    t = feed(&u, &d, (HOLD_MS - T10) / T10, t);
    CHECK_EQ(drain(&u).total, 0);
    t = feed(&u, &d, 1u, t);
    CHECK(t < 2000u);                                        /* 巻き戻った */
    CHECK_EQ(drain(&u).lng, 1);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    drain(&u);
    ui_init(&u, 0u);
    t = arm(&u, 0xFFFFFFFFu - 10000u);
    ui_set_screen(&u, UI_SCR_ADJ, t);
    t = feed(&u, &up, 5u, 0xFFFFFFFFu - 200u);               /* 押下確定を巻き戻りの手前に置く */
    t = feed(&u, &dm, UI_TAP_DOWN_N, t);
    CHECK_EQ(drain(&u).press, 1);
    n = 0u;
    for (i = 0u; i < 400u; i++) {
        t = feed(&u, &dm, 1u, t);
        n += drain(&u).rep;
    }
    CHECK(t < 5000u);
    CHECK_EQ(n, 13);

    TEST("⑥ 既存のタップ検出(押下 2・離し 3)が変わらない: 固着ガードの後は、最短(2 + 3)の連続タップ 5 回で 5 回");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    for (i = 0u; i < 5u; i++) {
        t = feed(&u, &d, UI_TAP_DOWN_N, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
    }
    c = drain(&u);
    CHECK_EQ(c.tap, 5); CHECK_EQ(c.total, 5);

    TEST("当たり判定 bright_adj_hit: 全座標(x 0〜539・y 0〜299)で独立の表と一致。14 個の矩形が重ならない・隙間は 255");
    {
        unsigned x, y, bad = 0u, cnt[256];
        memset(cnt, 0, sizeof cnt);
        for (y = 0u; y < 300u; y++) {
            for (x = 0u; x < 540u; x++) {
                uint8_t h = bright_adj_hit((uint16_t)x, (uint16_t)y);
                if (h != ref_hit(x, y)) { bad++; }
                cnt[h]++;
            }
        }
        CHECK_EQ(bad, 0);
        for (i = 0u; i < 14u; i++) { CHECK(cnt[i] > 0u); }
        for (i = 14u; i < 255u; i++) { CHECK_EQ(cnt[i], 0); }
        CHECK_EQ(cnt[8], 124 * 44);                          /* 確認 */
        CHECK_EQ(cnt[9], 130 * 44);                          /* 戻る */
        CHECK_EQ(cnt[0], 80 * 56); CHECK_EQ(cnt[4], 80 * 56); CHECK_EQ(cnt[10], 144 * 56);
        CHECK_EQ(bright_adj_hit(225u, 20u), 255); CHECK_EQ(bright_adj_hit(226u, 0u), 8); CHECK_EQ(bright_adj_hit(349u, 43u), 8);
        CHECK_EQ(bright_adj_hit(350u, 43u), 9); CHECK_EQ(bright_adj_hit(479u, 0u), 9); CHECK_EQ(bright_adj_hit(480u, 0u), 255);
        CHECK_EQ(bright_adj_hit(100u, 44u), 255); CHECK_EQ(bright_adj_hit(100u, 47u), 255); CHECK_EQ(bright_adj_hit(100u, 48u), 10);   /* ヘッダーと行の隙間 */
        CHECK_EQ(bright_adj_hit(143u, 103u), 10); CHECK_EQ(bright_adj_hit(144u, 103u), 0); CHECK_EQ(bright_adj_hit(143u, 104u), 11);       /* 行の高さ 56 の境界 */
        CHECK_EQ(bright_adj_hit(223u, 271u), 3); CHECK_EQ(bright_adj_hit(224u, 271u), 255); CHECK_EQ(bright_adj_hit(316u, 271u), 7);
        CHECK_EQ(bright_adj_hit(395u, 271u), 7); CHECK_EQ(bright_adj_hit(396u, 271u), 255); CHECK_EQ(bright_adj_hit(100u, 272u), 255);
    }

    TEST_REPORT("test_ui_adj_touch");
}
