/* test_bright_adj.c - 8c の輝度調整の論理(docs/design.md §15.5・§15.6・§15.10 H-B4)。bright_core.c だけをリンクする(標準 C)。
 *   入る(sel = 今の時間帯・未同期は昼)・「−」「+」で ±5%・クランプ(朝昼夕 5〜100、夜 0〜100)・押した行が選択行・ラベルで選択・確認のプレビュー 5,000ms・操作なし 30,000ms で閉じる・戻る
 *   調整中の目標 = max(選択行の値, 20)、プレビュー中は選択行の値(0 も)。操作・入りはなめらかにせず即時、戻るときだけなめらか
 *   夜 0% のプレビュー中のタッチはプレビューを終えるだけ(起こさない)。設定値は閉じても残り、bright_init で既定値に戻る
 *   UART の n(選択行を次へ)・+・-。32bit の now の巻き戻り。bright_t の既存の動き(時間帯・起こし)は test_bright_core.c が受け持つ。 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "bright_core.h"
#include "test_framework.h"

#define NOON   (720u)      /* 昼 */
#define NIGHT  (1380u)     /* 夜 */
#define MORN   (480u)      /* 朝 */

/* tick 刻み(10ms)で now を進めて bright_update を呼ぶ。戻り値 = 全 tick の OR */
static uint8_t run_ms(bright_t *b, uint32_t *now, uint32_t ms, uint16_t clk)
{
    uint8_t chg = 0u;
    uint32_t end = *now + ms;

    while (*now != end) {
        *now += 10u;
        chg |= bright_update(b, *now, clk);
    }
    return chg;
}

/* 1 回の bright_update(now は変えず、同じ now で呼ぶ) */
static uint8_t upd(bright_t *b, uint32_t now, uint16_t clk) { return bright_update(b, now, clk); }

int main(void)
{
    bright_t b;
    adj_view_t v;
    uint32_t now;
    uint8_t chg, r;
    unsigned i;

    TEST("入る: sel = 今の時間帯(未同期は昼)。目標 = max(選択行の値, 20) に cur も即時(フェードなし)。[bl] cause=adj(BR_CHG_TARGET)");
    bright_init(&b);
    now = 0u;
    chg = upd(&b, now, NOON);                                /* 昼の 100%(起動直後の 100 のまま) */
    CHECK_EQ(b.slot, BR_SLOT_DAY);
    bright_adj_enter(&b, now);
    chg = upd(&b, now + 10u, NOON);
    CHECK(b.adj); CHECK_EQ(b.sel, BR_SLOT_DAY);
    CHECK((chg & BR_CHG_TARGET) != 0u); CHECK_EQ(b.cause, BRIGHT_C_ADJ); CHECK_EQ(b.target, 100); CHECK_EQ(b.cur, 100);
    bright_init(&b);
    chg = upd(&b, 10u, NIGHT);                               /* 夜(5%)。cur は 100 から滑らかに下がり始める */
    bright_adj_enter(&b, 10u);
    chg = upd(&b, 20u, NIGHT);
    CHECK_EQ(b.sel, BR_SLOT_NIGHT);
    CHECK_EQ(b.target, APP_BRIGHT_ADJ_MIN_PCT);              /* 夜の値 5% でも調整中は最低 20% */
    CHECK_EQ(b.cur, APP_BRIGHT_ADJ_MIN_PCT);                 /* 即時 */
    CHECK((chg & BR_CHG_CUR) != 0u); CHECK((chg & BR_CHG_TARGET) != 0u); CHECK_EQ(b.cause, BRIGHT_C_ADJ);
    bright_init(&b);
    chg = upd(&b, 10u, 0xFFFFu);                             /* 未同期 */
    CHECK_EQ(b.slot, BR_SLOT_NONE);
    bright_adj_enter(&b, 10u);
    chg = upd(&b, 20u, 0xFFFFu);
    CHECK_EQ(b.sel, BR_SLOT_DAY);                            /* 未同期は昼 */
    bright_adj_view(&b, &v);
    CHECK_EQ(v.cur, 4); CHECK_EQ(v.sel, 1); CHECK_EQ(v.pressed, 255); CHECK_EQ(v.preview, 0);
    CHECK_EQ(v.v[0], 70); CHECK_EQ(v.v[1], 100); CHECK_EQ(v.v[2], 45); CHECK_EQ(v.v[3], 5);

    TEST("入る: すでに調整中なら何もしない(sel・t_adj を変えない)。調整中でなければ press / next は何も変えない");
    bright_init(&b);
    upd(&b, 10u, NOON);
    bright_adj_enter(&b, 100u);
    bright_adj_press(&b, ADJ_BTN_LABEL0 + 2, 200u);          /* 夕を選ぶ */
    bright_adj_enter(&b, 300u);
    CHECK_EQ(b.sel, 2); CHECK_EQ(b.t_adj, 200u);
    bright_init(&b);
    upd(&b, 10u, NOON);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_PLUS0, 20u), ADJ_EV_NONE);
    CHECK_EQ(bright_adj_next(&b, 20u), ADJ_EV_NONE);
    CHECK_EQ(b.val[0], 70);
    chg = upd(&b, 30u, NOON);
    CHECK_EQ(b.cause, BRIGHT_C_BOOT);                        /* 何も起きていない */

    TEST("「−」「+」: ±5%・押した行が選択行・クランプ(朝昼夕は 5〜100、夜は 0〜100)・戻り値 MINUS / PLUS / SELECT / NONE");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    upd(&b, now += 10u, NOON);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_MINUS0 + 0, now), ADJ_EV_MINUS);       /* 朝 70 → 65(選択は昼から朝へ) */
    CHECK_EQ(b.val[0], 65); CHECK_EQ(b.sel, 0);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_PLUS0 + 0, now), ADJ_EV_PLUS);         /* 70 */
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_PLUS0 + 1, now), ADJ_EV_SELECT);       /* 昼 100 は上限: 値は変わらない。行の選択だけ変わるので SELECT */
    CHECK_EQ(b.sel, 1);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_PLUS0 + 1, now), ADJ_EV_NONE);         /* 同じ行を押してもう変わらない: NONE(SELECT でもない) */
    for (i = 0u; i < 30u; i++) { bright_adj_press(&b, ADJ_BTN_MINUS0 + 2, now); }            /* 夕を連打 → 下限 5 */
    CHECK_EQ(b.val[2], 5); CHECK_EQ(b.sel, 2);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_MINUS0 + 2, now), ADJ_EV_NONE);        /* 5 は朝昼夕の下限 */
    CHECK_EQ(b.val[2], 5);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now), ADJ_EV_MINUS);       /* 夜 5 → 0(夜だけ 0) */
    CHECK_EQ(b.val[3], 0); CHECK_EQ(b.sel, 3);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now), ADJ_EV_NONE);        /* 0 は下限 */
    CHECK_EQ(b.val[3], 0);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_PLUS0 + 3, now), ADJ_EV_PLUS);         /* 夜 0 → 5(1〜4 を通らない) */
    CHECK_EQ(b.val[3], 5);
    for (i = 0u; i < 30u; i++) { bright_adj_press(&b, ADJ_BTN_PLUS0 + 0, now); }
    CHECK_EQ(b.val[0], 100);
    for (i = 0u; i < 30u; i++) { bright_adj_press(&b, ADJ_BTN_PLUS0 + 3, now); }
    CHECK_EQ(b.val[3], 100);
    for (i = 0u; i < 4u; i++) { CHECK_EQ(b.val[i] % 5, 0); }
    for (i = 0u; i < 100u; i++) { bright_adj_press(&b, (uint8_t)(ADJ_BTN_MINUS0 + (i & 3u)), now); }
    CHECK_EQ(b.val[0], 5); CHECK_EQ(b.val[1], 5); CHECK_EQ(b.val[2], 5); CHECK_EQ(b.val[3], 0);   /* 全部最小 */
    CHECK_EQ(bright_clamp(0u, 2u), 5); CHECK_EQ(bright_clamp(3u, 2u), 0); CHECK_EQ(bright_clamp(3u, 3u), 5); CHECK_EQ(bright_clamp(1u, 255u), 100);

    TEST("ラベルで行を選ぶ(値は変えない)・同じ行の再選択は NONE・範囲外のボタン番号と余白(255)は NONE。どれも操作として 30 秒を数え直す");
    bright_init(&b);
    now = 1000u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_LABEL0 + 3, now + 500u), ADJ_EV_SELECT);
    CHECK_EQ(b.sel, 3); CHECK_EQ(b.val[3], 5);
    CHECK_EQ(b.t_adj, now + 500u);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_LABEL0 + 3, now + 600u), ADJ_EV_NONE);
    CHECK_EQ(b.t_adj, now + 600u);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_NONE, now + 700u), ADJ_EV_NONE);
    CHECK_EQ(b.t_adj, now + 700u);                           /* 余白の押下も操作 */
    CHECK_EQ(bright_adj_press(&b, 14u, now + 800u), ADJ_EV_NONE);
    CHECK_EQ(bright_adj_press(&b, 200u, now + 900u), ADJ_EV_NONE);
    CHECK_EQ(b.sel, 3);

    TEST("調整中の目標 = max(選択行の値, 20): 選択行を変えると即時に変わる(cause=adj)。値 5% の行は 20%、60% の行は 60%");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    chg = upd(&b, now += 10u, NOON);
    bright_adj_press(&b, ADJ_BTN_LABEL0 + 3, now);           /* 夜 5% */
    chg = upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 20); CHECK_EQ(b.cur, 20); CHECK((chg & BR_CHG_CUR) != 0u); CHECK_EQ(b.cause, BRIGHT_C_ADJ);
    bright_adj_press(&b, ADJ_BTN_LABEL0 + 0, now);           /* 朝 70% */
    chg = upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 70); CHECK_EQ(b.cur, 70);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 0, now);           /* 65% */
    chg = upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 65); CHECK_EQ(b.cur, 65); CHECK((chg & BR_CHG_TARGET) != 0u);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now);           /* 夜 5 → 0。調整中の目標は 20 */
    chg = upd(&b, now += 10u, NOON);
    CHECK_EQ(b.val[3], 0); CHECK_EQ(b.target, 20); CHECK_EQ(b.cur, 20);
    chg = upd(&b, now += 10u, NOON);
    CHECK_EQ(chg, 0);                                        /* 操作がなければ何も起きない */
    bright_adj_press(&b, ADJ_BTN_PLUS0 + 3, now);            /* 5 に戻す */
    chg = upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 20);
    CHECK((chg & BR_CHG_TARGET) != 0u);                      /* 目標が同じでも操作は 1 行(cause=adj) */
    CHECK_EQ(b.cause, BRIGHT_C_ADJ);

    TEST("確認(プレビュー): 選択行の実際の値(夜 0% も)。4,999ms はプレビュー中、5,000ms で終わり max(値, 20) へ即時(cause=prev)。確認の再押しは 5 秒を数え直す");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now);           /* 夜 5 → 0 */
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 20);
    CHECK_EQ(bright_adj_press(&b, ADJ_BTN_OK, now), ADJ_EV_PREVIEW);
    chg = upd(&b, now += 10u, NOON);
    CHECK(b.preview); CHECK_EQ(b.target, 0); CHECK_EQ(b.cur, 0); CHECK_EQ(b.cause, BRIGHT_C_PREV); CHECK((chg & BR_CHG_CUR) != 0u);
    bright_adj_view(&b, &v);
    CHECK_EQ(v.preview, 1);
    {
        uint32_t t0 = now - 10u;                              /* 確認を押した時刻 */
        now = t0;
        chg = run_ms(&b, &now, 4990u, NOON);                  /* t0 + 4,990 */
        CHECK(b.preview); CHECK_EQ(b.target, 0);
        chg = upd(&b, t0 + 4999u, NOON);
        CHECK(b.preview); CHECK_EQ(b.target, 0);              /* 4,999ms はまだ */
        chg = upd(&b, t0 + 5000u, NOON);
        CHECK(!b.preview); CHECK_EQ(b.target, 20); CHECK_EQ(b.cur, 20);
        CHECK((chg & BR_CHG_TARGET) != 0u); CHECK_EQ(b.cause, BRIGHT_C_PREV); CHECK((chg & BR_CHG_CUR) != 0u);
        bright_adj_press(&b, ADJ_BTN_OK, t0 + 5100u);        /* もう一度 */
        upd(&b, t0 + 5110u, NOON);
        CHECK(b.preview);
        bright_adj_press(&b, ADJ_BTN_OK, t0 + 8000u);        /* 途中で再押し: 5 秒を数え直す */
        upd(&b, t0 + 8010u, NOON);
        upd(&b, t0 + 12999u, NOON);
        CHECK(b.preview);
        upd(&b, t0 + 13000u, NOON);
        CHECK(!b.preview); CHECK_EQ(b.target, 20);
    }

    TEST("プレビュー中に値を変えると、その値がすぐ目標(夜 0 → 5 → 20 など)。プレビューの値が 100% の行は 100%");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    bright_adj_press(&b, ADJ_BTN_PLUS0 + 1, now);            /* 昼(100 のまま。選択 = 昼) */
    bright_adj_press(&b, ADJ_BTN_OK, now);
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 100);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 1, now);
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 95); CHECK_EQ(b.cur, 95); CHECK(b.preview);

    TEST("夜 0% のプレビュー中のタッチは、プレビューを終えるだけ(最低 20% へ即時。起こしの 30% にしない)。押下は渡さず、離しが 3 標本続いて渡す");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now);           /* 夜 0 */
    bright_adj_press(&b, ADJ_BTN_OK, now);
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 0); CHECK_EQ(b.base, 0);
    CHECK(!bright_filter(&b, true, now));                    /* 最初の押下は渡さない */
    chg = upd(&b, now += 10u, NOON);
    CHECK(!b.preview); CHECK(!b.awake); CHECK_EQ(b.target, 20); CHECK_EQ(b.cur, 20); CHECK_EQ(b.cause, BRIGHT_C_PREV);
    CHECK(!bright_filter(&b, true, now += 10u));             /* 押し続けている間も渡さない */
    CHECK(!bright_filter(&b, false, now += 10u));            /* 離し 1 */
    CHECK(!bright_filter(&b, true, now += 10u));             /* 途切れ(離し 1 → 押下)でリセット */
    CHECK(!bright_filter(&b, false, now += 10u));
    CHECK(!bright_filter(&b, false, now += 10u));
    CHECK(bright_filter(&b, false, now += 10u));             /* 離し 3 つ目で渡す */
    CHECK(bright_filter(&b, true, now += 10u));              /* 次の押下は普通(目標 20 なので起こさない) */
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 20);

    TEST("調整中でも、強制の 0%(b)のときは普通に起こす(プレビュー中でなければ 30%)。プレビュー中でない 0% の押下は飲み込まない(目標 20%)");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now);           /* 夜 0(プレビューなし) */
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 20); CHECK_EQ(b.base, 20);
    CHECK(bright_filter(&b, true, now += 10u));              /* 目標 20% なので起こさない */

    TEST("操作がなければ APP_ADJ_IDLE_MS(30,000ms)ちょうどで閉じる(BR_CHG_ADJ_END)。29,990ms は開いたまま。操作のたびに延びる");
    bright_init(&b);
    now = 5000u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    upd(&b, now += 10u, NOON);
    {
        uint32_t t0 = 5000u;                                  /* 入った時刻 */
        chg = run_ms(&b, &now, (t0 + 29990u) - now, NOON);   /* t0 + 29,990 */
        CHECK(b.adj); CHECK_EQ((chg & BR_CHG_ADJ_END), 0);
        bright_adj_press(&b, ADJ_BTN_PLUS0 + 0, t0 + 29995u);   /* 操作: 30 秒を数え直す */
        chg = run_ms(&b, &now, 10u, NOON);                   /* t0 + 30,000 */
        CHECK(b.adj); CHECK_EQ((chg & BR_CHG_ADJ_END), 0);
        chg = upd(&b, t0 + 29995u + 29999u, NOON);
        CHECK(b.adj); CHECK_EQ((chg & BR_CHG_ADJ_END), 0);   /* 29,999ms */
        chg = upd(&b, t0 + 29995u + 30000u, NOON);           /* 30,000ms ちょうど */
        CHECK(!b.adj); CHECK((chg & BR_CHG_ADJ_END) != 0u);
        CHECK((chg & BR_CHG_TARGET) != 0u); CHECK_EQ(b.cause, BRIGHT_C_ADJ);
        chg = upd(&b, t0 + 29995u + 30010u, NOON);
        CHECK_EQ((chg & BR_CHG_ADJ_END), 0);                 /* 閉じたあと何度も出ない */
    }

    TEST("閉じる(時間切れ・戻る): 設定値は残る。目標は時間帯の値へ戻り、cur は 1%/200ms でなめらかに(即時ではない)。選択・プレビューは消える");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now);           /* 夜 0 */
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 0, now);           /* 朝 65 */
    bright_adj_press(&b, ADJ_BTN_OK, now);                   /* 朝 65% をプレビュー */
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.cur, 65);
    r = bright_adj_press(&b, ADJ_BTN_BACK, now + 10u);
    CHECK_EQ(r, ADJ_EV_CLOSE);
    CHECK(!b.adj); CHECK(!b.preview);
    now += 20u;
    chg = upd(&b, now, NOON);                                /* 昼の 100% が目標。cur 65 から即時には上がらない */
    CHECK_EQ(b.target, 100); CHECK_EQ(b.cause, BRIGHT_C_ADJ); CHECK((chg & BR_CHG_TARGET) != 0u);
    CHECK_EQ(b.cur, 65); CHECK_EQ((chg & BR_CHG_CUR), 0);
    chg = run_ms(&b, &now, 200u, NOON);
    CHECK_EQ(b.cur, 66);
    chg = run_ms(&b, &now, 200u * 34u, NOON);
    CHECK_EQ(b.cur, 100); CHECK((chg & BR_CHG_REACH) != 0u);
    CHECK_EQ(b.val[0], 65); CHECK_EQ(b.val[3], 0);           /* 設定値は残る */
    bright_init(&b);                                         /* 初期化で既定値(70 / 100 / 45 / 5) */
    CHECK_EQ(b.val[0], 70); CHECK_EQ(b.val[1], 100); CHECK_EQ(b.val[2], 45); CHECK_EQ(b.val[3], 5);
    CHECK(!b.adj); CHECK(!b.preview);

    TEST("調整した値は、その時間帯になったときに効く(夜を 30% にして夜になると目標 30%。朝を 40% にして朝で 40%)");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    for (i = 0u; i < 5u; i++) { bright_adj_press(&b, ADJ_BTN_PLUS0 + 3, now); }   /* 夜 5 → 30 */
    for (i = 0u; i < 6u; i++) { bright_adj_press(&b, ADJ_BTN_MINUS0 + 0, now); }  /* 朝 70 → 40 */
    bright_adj_press(&b, ADJ_BTN_BACK, now);
    upd(&b, now += 10u, NOON);
    upd(&b, now += 10u, NIGHT);
    CHECK_EQ(b.target, 30);
    upd(&b, now += 10u, MORN);
    CHECK_EQ(b.target, 40);

    TEST("調整中は時間帯が変わっても目標が変わらない(選択行の値のまま)。閉じた後で時間帯の値になる");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    upd(&b, now += 10u, NOON);
    CHECK_EQ(b.target, 100);
    chg = upd(&b, now += 10u, NIGHT);                        /* 夜になった */
    CHECK_EQ(b.slot, BR_SLOT_NIGHT); CHECK_EQ(b.target, 100); CHECK_EQ(b.sel, 1);
    bright_adj_view(&b, &v);
    CHECK_EQ(v.cur, 3); CHECK_EQ(v.sel, 1);                  /* 今の時間帯の表示は夜に変わる(選択は昼のまま) */

    TEST("UART の n(選択行を次へ。夜の次は朝)・+・-(選択行の値): bright_adj_next / bright_adj_press");
    bright_init(&b);
    now = 100u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    CHECK_EQ(bright_adj_next(&b, now + 10u), ADJ_EV_SELECT); CHECK_EQ(b.sel, 2);
    CHECK_EQ(bright_adj_next(&b, now + 20u), ADJ_EV_SELECT); CHECK_EQ(b.sel, 3);
    CHECK_EQ(bright_adj_next(&b, now + 30u), ADJ_EV_SELECT); CHECK_EQ(b.sel, 0);
    CHECK_EQ(b.t_adj, now + 30u);
    CHECK_EQ(bright_adj_press(&b, (uint8_t)(ADJ_BTN_MINUS0 + b.sel), now + 40u), ADJ_EV_MINUS); CHECK_EQ(b.val[0], 65);
    CHECK_EQ(bright_adj_press(&b, (uint8_t)(ADJ_BTN_PLUS0 + b.sel), now + 50u), ADJ_EV_PLUS); CHECK_EQ(b.val[0], 70);
    chg = upd(&b, now + 60u, NOON);
    CHECK_EQ(b.target, 70); CHECK_EQ(b.cur, 70);

    TEST("イベント名: bright_adj_ev_name");
    CHECK(strcmp(bright_adj_ev_name(ADJ_EV_ENTER), "enter") == 0); CHECK(strcmp(bright_adj_ev_name(ADJ_EV_CLOSE), "close") == 0);
    CHECK(strcmp(bright_adj_ev_name(ADJ_EV_TIMEOUT), "timeout") == 0); CHECK(strcmp(bright_adj_ev_name(ADJ_EV_MINUS), "minus") == 0);
    CHECK(strcmp(bright_adj_ev_name(ADJ_EV_PLUS), "plus") == 0); CHECK(strcmp(bright_adj_ev_name(ADJ_EV_SELECT), "select") == 0);
    CHECK(strcmp(bright_adj_ev_name(ADJ_EV_PREVIEW), "preview") == 0); CHECK(strcmp(bright_adj_ev_name(ADJ_EV_STATE), "state") == 0);
    CHECK(strcmp(bright_adj_ev_name(ADJ_EV_NONE), "?") == 0); CHECK(strcmp(bright_adj_ev_name(200u), "?") == 0);

    TEST("32bit の now の巻き戻りをまたいでも同じ: 30,000ms の時間切れ・プレビューの 5,000ms");
    bright_init(&b);
    now = 0xFFFFFFFFu - 12000u;                              /* 入って 12 秒後に巻き戻る */
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    {
        uint32_t t0 = now;
        chg = upd(&b, t0 + 29990u, NOON);
        CHECK(b.adj);
        chg = upd(&b, t0 + 29999u, NOON);
        CHECK(b.adj); CHECK((t0 + 29999u) < t0);             /* 巻き戻っている */
        chg = upd(&b, t0 + 30000u, NOON);
        CHECK(!b.adj); CHECK((chg & BR_CHG_ADJ_END) != 0u);
    }
    bright_init(&b);
    now = 0xFFFFFFFFu - 2000u;
    upd(&b, now, NOON);
    bright_adj_enter(&b, now);
    bright_adj_press(&b, ADJ_BTN_MINUS0 + 3, now + 10u);     /* 夜 0 */
    bright_adj_press(&b, ADJ_BTN_OK, now + 20u);
    upd(&b, now + 30u, NOON);
    CHECK(b.preview);
    upd(&b, now + 20u + 4999u, NOON);
    CHECK(b.preview);
    upd(&b, now + 20u + 5000u, NOON);
    CHECK(!b.preview);

    TEST("調整画面を開く前の bright の動き(なめらかな変化・起こし)に影響しない: 調整しない限り BR_CHG_ADJ_END は出ない");
    bright_init(&b);
    chg = 0u;
    now = 0u;
    for (i = 0u; i < 4000u; i++) { chg |= upd(&b, now += 10u, (i < 2000u) ? NOON : NIGHT); }
    CHECK_EQ((chg & BR_CHG_ADJ_END), 0);
    CHECK(!b.adj);

    TEST_REPORT("test_bright_adj");
}
