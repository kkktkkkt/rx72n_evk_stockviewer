/* test_ui_tap.c - H-12 タップ検出(docs/design.md §6.1・§8.1 H-12)。ui_logic.c だけをリンクする(標準 C)。
 *   2 標本で押下確定、3 標本で離し確定 → UI_EV_TAP 1 回。2 点以上は無視。3,000ms を超える押しっぱなしはタップにしない。連続タップ。
 *   タップの検出では座標を使わない(範囲内なら)。標本なし(NULL)は状態を変えない。キューは 8 件で、溢れたら新しい方を捨てて数える。
 *   8c: 固着ガード(離した標本が連続 3 つ続くまで押下を無視)を前提にし、1,200ms 以上の押下は長押し(UI_EV_LONG。test_ui_adj_touch.c で詳しく)でタップにならない。 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "ui_logic.h"
#include "test_framework.h"

#define T10 (NAV_SAMPLE_MS)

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

static unsigned drain(ui_t *u)
{
    ui_ev_t ev;
    unsigned n = 0u;
    while (ui_event_pop(u, &ev)) {
        n++;
    }
    return n;
}

/* ui_init の後の固着ガード(§15.4): 離した標本を UI_ARM_N 個送り、最後の時刻を返す */
static uint32_t arm(ui_t *u, uint32_t t);

/* n 標本を T10 刻みで送り、最後の時刻を返す */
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

int main(void)
{
    ui_t u;
    ui_ev_t ev;
    nav_sample_t d = DN(1u, 100u, 100u);
    nav_sample_t d2 = DN(2u, 10u, 10u);
    nav_sample_t d3 = DN(3u, 10u, 10u);
    nav_sample_t up = UP();
    uint32_t t, td;
    unsigned i;

    TEST("H-12 基本: 押下 2 標本・離し 3 標本で UI_EV_TAP 1 回(離しの確定でイベント)");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    CHECK_EQ(drain(&u), 0);                                  /* 押している間は出ない */
    t = feed(&u, &d, 10u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &up, UI_TAP_UP_N - 1u, t);
    CHECK_EQ(drain(&u), 0);                                  /* 離し 2 標本: まだ */
    t = feed(&u, &up, 1u, t);
    CHECK(ui_event_pop(&u, &ev));
    CHECK_EQ(ev.type, UI_EV_TAP);
    CHECK_EQ(ev.src, UI_SRC_TOUCH);
    CHECK(!ui_event_pop(&u, &ev));
    t = feed(&u, &up, 20u, t);
    CHECK_EQ(drain(&u), 0);                                  /* 離したままでは増えない */

    TEST("H-12 押下確定の前に離れたらタップにならない(1 標本だけ・離れて再び)");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d, UI_TAP_DOWN_N - 1u, t);
    t = feed(&u, &up, 5u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &d, 1u, t);
    t = feed(&u, &up, 1u, t);
    t = feed(&u, &d, 1u, t);                                 /* d u d: 連続 2 標本に届かない */
    t = feed(&u, &up, 5u, t);
    CHECK_EQ(drain(&u), 0);

    TEST("H-12 押している間の途切れ(離し 1〜2 標本)は離しにならない。続けて押せば 1 回のタップ");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d, 5u, t);
    t = feed(&u, &up, UI_TAP_UP_N - 1u, t);                  /* 離し 2 標本 */
    t = feed(&u, &d, 3u, t);                                 /* また触れた: 離しのカウントは戻る */
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &up, UI_TAP_UP_N - 1u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &up, 1u, t);
    CHECK_EQ(drain(&u), 1);                                  /* 3 連続で初めて 1 回 */

    TEST("H-12 2 点以上のタッチは押下にしない(全部離れるまで無視。その後は普通に反応)");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d2, 10u, t);
    t = feed(&u, &up, 5u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &d3, 4u, t);
    t = feed(&u, &up, 5u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &d, UI_TAP_DOWN_N - 1u, t);                 /* 押下確定の前(1 標本)に 2 点目が触れた */
    t = feed(&u, &d2, 3u, t);                                /* → 無視。1 点に戻しても離し切るまで BLOCK のまま */
    t = feed(&u, &d, 3u, t);
    t = feed(&u, &up, 5u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);                      /* 離し切った後の 1 点 */
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u), 1);

    TEST("H-12 押しっぱなしの上限(8c: 1,200ms で長押しになる): 押下確定から 1,190ms 押して離せばタップ 1 回(LONG なし)、1,200ms 押せば LONG 1 回(タップなし)");
    ui_init(&u, 0u);
    t = arm(&u, 1000u);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    td = t;                                                  /* 押下確定の時刻 */
    t = feed(&u, &d, (APP_ADJ_HOLD_MS - T10) / T10, t);      /* 押下の最後の標本が td + 1,190ms */
    CHECK_EQ(t - td, APP_ADJ_HOLD_MS - T10);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK(ui_event_pop(&u, &ev));
    CHECK_EQ(ev.type, UI_EV_TAP);
    CHECK(!ui_event_pop(&u, &ev));
    ui_init(&u, 0u);
    t = arm(&u, 1000u);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    td = t;
    t = feed(&u, &d, APP_ADJ_HOLD_MS / T10, t);              /* 押下の最後の標本が td + 1,200ms */
    CHECK_EQ(t - td, APP_ADJ_HOLD_MS);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK(ui_event_pop(&u, &ev));
    CHECK_EQ(ev.type, UI_EV_LONG);
    CHECK(!ui_event_pop(&u, &ev));                           /* 離してもタップにならない */

    TEST("H-12 長押し(3,000ms 超)は LONG 1 回だけで、タップにせず、離した後はまた反応する");
    ui_init(&u, 0u);
    t = arm(&u, 0u);
    t = feed(&u, &d, 400u, t);                               /* 4 秒 */
    CHECK_EQ(drain(&u), 1);                                  /* LONG 1 回(繰り返さない) */
    t = feed(&u, &up, 5u, t);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &d, UI_TAP_DOWN_N, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK_EQ(drain(&u), 1);

    TEST("H-12 連続タップ: 同じ操作を 5 回で 5 回(押下 2・離し 3 の最短でも)");
    ui_init(&u, 0u);
    t = arm(&u, t);
    for (i = 0u; i < 5u; i++) {
        t = feed(&u, &d, UI_TAP_DOWN_N, t);
        t = feed(&u, &up, UI_TAP_UP_N, t);
    }
    CHECK_EQ(drain(&u), 5);

    TEST("H-12 座標は使わない(画面の四隅でも 1 回)。座標が範囲外(x >= 480 か y >= 272)の標本は押下にしない(8c)");
    {
        nav_sample_t c[5];
        c[0] = DN(1u, 0u, 0u); c[1] = DN(1u, 479u, 0u); c[2] = DN(1u, 0u, 271u); c[3] = DN(1u, 479u, 271u); c[4] = DN(1u, 65535u, 65535u);
        ui_init(&u, 0u);
        t = arm(&u, t);
        for (i = 0u; i < 4u; i++) {
            t = feed(&u, &c[i], UI_TAP_DOWN_N, t);
            t = feed(&u, &up, UI_TAP_UP_N, t);
        }
        CHECK_EQ(drain(&u), 4);
        t = feed(&u, &c[4], 10u, t);                         /* 範囲外の座標(65535, 65535)は押下にならない */
        t = feed(&u, &up, UI_TAP_UP_N, t);
        c[4] = DN(1u, 480u, 100u); t = feed(&u, &c[4], 10u, t);       /* x = 480 */
        c[4] = DN(1u, 100u, 272u); t = feed(&u, &c[4], 10u, t);       /* y = 272 */
        t = feed(&u, &up, UI_TAP_UP_N, t);
        CHECK_EQ(drain(&u), 0);
    }

    TEST("H-12 標本なし(NULL)は状態を変えない: 押下の途中・押している途中・離しの途中に挟んでも結果は同じ");
    ui_init(&u, 0u);
    ui_update(&u, NULL, 10u);
    t = arm(&u, 50u);
    t = feed(&u, &d, 1u, 100u);
    ui_update(&u, NULL, t + 5u);
    t = feed(&u, &d, 1u, t);
    ui_update(&u, NULL, t + 5u);
    t = feed(&u, &up, 2u, t);
    ui_update(&u, NULL, t + 5u);
    CHECK_EQ(drain(&u), 0);
    t = feed(&u, &up, 1u, t);
    CHECK_EQ(drain(&u), 1);

    TEST("H-12 時刻の 32bit の巻き戻りをまたいでも同じ(押下確定の直後に 0xFFFFFFFF → 0)");
    ui_init(&u, 0u);
    t = arm(&u, 0xFFFFFFF0u - (UI_TAP_DOWN_N * T10) - (UI_ARM_N * T10));
    t = feed(&u, &d, UI_TAP_DOWN_N, t);                      /* 押下確定は 0xFFFFFFF0 付近 */
    t = feed(&u, &d, 5u, t);
    t = feed(&u, &up, UI_TAP_UP_N, t);
    CHECK(t < 0x100u);                                       /* 巻き戻った */
    CHECK_EQ(drain(&u), 1);

    TEST("H-12 UART の x(ui_tap_inject)はタップと同じイベント(src = UART)。キューは 8 件で、溢れたら捨てて数える");
    ui_init(&u, 0u);
    ui_tap_inject(&u, UI_SRC_UART);
    CHECK(ui_event_pop(&u, &ev));
    CHECK_EQ(ev.type, UI_EV_TAP);
    CHECK_EQ(ev.src, UI_SRC_UART);
    CHECK(!ui_event_pop(&u, &ev));
    for (i = 0u; i < (UI_EV_Q + 3u); i++) { ui_tap_inject(&u, (i < 4u) ? UI_SRC_UART : UI_SRC_TOUCH); }
    CHECK_EQ(u.ev_lost, 3);
    CHECK_EQ(drain(&u), UI_EV_Q);
    ui_tap_inject(&u, UI_SRC_TOUCH);                         /* 取り出した後はまた入る */
    CHECK_EQ(drain(&u), 1);
    CHECK(!ui_event_pop(&u, NULL));
    CHECK(!ui_event_pop(NULL, &ev));

    TEST_REPORT("test_ui_tap");
}
