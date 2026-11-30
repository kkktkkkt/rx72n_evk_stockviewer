/* test_bright_core.c - src/app/bright_core.c の単体試験(docs/design.md §15.10 H-B1・H-B2・H-B3。Phase 8b)。標準 C のみ。
 *   時間帯の判定(境界・日またぎ・未同期)、PWM の計算、輝度の方針(目標・なめらかな変化・即時・起こし・離しの 3 標本・30 秒の境界・32bit の巻き戻り・b の巡回・クランプ)、乱数走行。
 *   Phase 7a の test_night_core.c(H-N1・H-N2)を置き換える。 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bright_core.h"
#include "test_framework.h"

static bright_t b;

static void fresh(void) { bright_init(&b); }

/* 10ms を n 回: 毎回 bright_update を呼び、cur の変化の回数・REACH の回数・TARGET の回数を数える。clk は固定 */
static unsigned g_chg_cur, g_chg_reach, g_chg_target;
static uint32_t g_t;                                  /* 今の now_ms */
static void run_ms(uint32_t ms, uint16_t clk)
{
    uint32_t end = g_t + ms;

    while (g_t < end) {
        uint8_t c;

        g_t += 10u;
        c = bright_update(&b, g_t, clk);
        if ((c & BR_CHG_CUR) != 0u) { g_chg_cur++; }
        if ((c & BR_CHG_REACH) != 0u) { g_chg_reach++; }
        if ((c & BR_CHG_TARGET) != 0u) { g_chg_target++; }
    }
}
static void zero_counts(void) { g_chg_cur = g_chg_reach = g_chg_target = 0u; }

int main(void)
{
    bright_pwm_t p;
    uint32_t t, t0;
    uint8_t c;
    unsigned i, viol_swallow = 0u, viol_cur = 0u;

    TEST("H-B1 時間帯: 既定の定数と、境界(06:59/07:00、08:59/09:00、16:59/17:00、21:59/22:00)・日またぎ・未同期");
    CHECK_EQ(APP_BRIGHT_T_MORN, 420); CHECK_EQ(APP_BRIGHT_T_DAY, 540); CHECK_EQ(APP_BRIGHT_T_EVE, 1020); CHECK_EQ(APP_BRIGHT_T_NIGHT, 1320);
    CHECK_EQ(bright_slot(419u), BR_SLOT_NIGHT);  CHECK_EQ(bright_slot(420u), BR_SLOT_MORN);
    CHECK_EQ(bright_slot(539u), BR_SLOT_MORN);   CHECK_EQ(bright_slot(540u), BR_SLOT_DAY);
    CHECK_EQ(bright_slot(1019u), BR_SLOT_DAY);   CHECK_EQ(bright_slot(1020u), BR_SLOT_EVE);
    CHECK_EQ(bright_slot(1319u), BR_SLOT_EVE);   CHECK_EQ(bright_slot(1320u), BR_SLOT_NIGHT);
    CHECK_EQ(bright_slot(0u), BR_SLOT_NIGHT);    CHECK_EQ(bright_slot(360u), BR_SLOT_NIGHT);   CHECK_EQ(bright_slot(1439u), BR_SLOT_NIGHT);
    CHECK_EQ(bright_slot(1440u), BR_SLOT_NONE);  CHECK_EQ(bright_slot(0xFFFEu), BR_SLOT_NONE); CHECK_EQ(bright_slot(0xFFFFu), BR_SLOT_NONE);
    for (i = 0u; i < 1440u; i++) {                      /* 全分: 4 つの時間帯が順に並ぶ(夜 → 朝 → 昼 → 夕 → 夜) */
        uint8_t want = (i < 420u) ? BR_SLOT_NIGHT : (i < 540u) ? BR_SLOT_MORN : (i < 1020u) ? BR_SLOT_DAY : (i < 1320u) ? BR_SLOT_EVE : BR_SLOT_NIGHT;
        if (bright_slot((uint16_t)i) != want) { CHECK_EQ(i, 99999); break; }
    }
    CHECK_EQ(strcmp(bright_slot_name(BR_SLOT_MORN), "morn"), 0); CHECK_EQ(strcmp(bright_slot_name(BR_SLOT_NIGHT), "night"), 0);
    CHECK_EQ(strcmp(bright_slot_name(BR_SLOT_NONE), "none"), 0); CHECK_EQ(strcmp(bright_cause_name(BRIGHT_C_REACH), "reach"), 0);
    CHECK_EQ(strcmp(bright_cause_name(BRIGHT_C_BOOT), "boot"), 0);
    CHECK_EQ(strcmp(bright_mode_name(0u), "off"), 0); CHECK_EQ(strcmp(bright_mode_name(5u), "dim"), 0); CHECK_EQ(strcmp(bright_mode_name(100u), "on"), 0);

    TEST("H-B2 PWM の計算(PCLKA = 120MHz): 20kHz → period 6000・gtpr 5999。0% → obdty 2・gtccrb 0、100% 以上 → obdty 3・gtccrb 5999、5/20/45/50/70% → 300/1200/2700/3000/4200、1% → 60");
    CHECK(bright_calc_pwm(120000000u, 20000u, 0u, &p));
    CHECK_EQ(p.period_ticks, 6000); CHECK_EQ(p.gtpr, 5999); CHECK_EQ(p.obdty, 2); CHECK_EQ(p.gtccrb, 0); CHECK_EQ(p.actual_permille, 0); CHECK_EQ(p.actual_freq_hz, 20000);
    CHECK(bright_calc_pwm(120000000u, 20000u, 100u, &p));
    CHECK_EQ(p.obdty, 3); CHECK_EQ(p.gtccrb, 5999); CHECK_EQ(p.actual_permille, 1000);
    CHECK(bright_calc_pwm(120000000u, 20000u, 255u, &p));
    CHECK_EQ(p.obdty, 3); CHECK_EQ(p.gtccrb, 5999);
    CHECK(bright_calc_pwm(120000000u, 20000u, 5u, &p));  CHECK_EQ(p.obdty, 0); CHECK_EQ(p.gtccrb, 300);  CHECK_EQ(p.actual_permille, 50);
    CHECK(bright_calc_pwm(120000000u, 20000u, 20u, &p)); CHECK_EQ(p.gtccrb, 1200);
    CHECK(bright_calc_pwm(120000000u, 20000u, 45u, &p)); CHECK_EQ(p.gtccrb, 2700); CHECK_EQ(p.actual_permille, 450);
    CHECK(bright_calc_pwm(120000000u, 20000u, 50u, &p)); CHECK_EQ(p.gtccrb, 3000);
    CHECK(bright_calc_pwm(120000000u, 20000u, 70u, &p)); CHECK_EQ(p.gtccrb, 4200);
    CHECK(bright_calc_pwm(120000000u, 20000u, 1u, &p));  CHECK_EQ(p.gtccrb, 60);
    CHECK(bright_calc_pwm(120000000u, 20000u, 99u, &p)); CHECK_EQ(p.gtccrb, 5940);
    CHECK(bright_calc_pwm(120000000u, 32000u, 50u, &p)); CHECK_EQ(p.period_ticks, 3750); CHECK_EQ(p.gtpr, 3749); CHECK_EQ(p.gtccrb, 1875);
    CHECK(bright_calc_pwm(120000000u, 7u, 50u, &p));     CHECK_EQ(p.period_ticks, 17142857u);      /* 周波数の丸め: 120M / 7 = 17142857.14 */
    CHECK_EQ(p.actual_freq_hz, 7);
    CHECK(bright_calc_pwm(120000000u, 70000000u, 50u, &p)); CHECK_EQ(p.period_ticks, 2); CHECK_EQ(p.gtpr, 1);   /* period < 2 は 2 */
    CHECK(bright_calc_pwm(120000000u, 59999000u, 1u, &p));  CHECK(p.gtccrb >= 1u); CHECK(p.gtccrb < p.period_ticks);
    CHECK(!bright_calc_pwm(120000000u, 20000u, 50u, NULL));
    CHECK(!bright_calc_pwm(0u, 20000u, 50u, &p));
    CHECK(!bright_calc_pwm(120000000u, 0u, 50u, &p));
    CHECK(bright_calc_pwm(120000000u, 20000u, 5u, &p));                                  /* 5% のオン幅 ≧ 1.5µs(IC の最小オン時間の資料値) */
    CHECK_EQ(p.gtccrb * 1000u / 120u, 2500);                                              /* 300 カウント / 120MHz = 2500ns(≧ 1500ns) */
    CHECK(p.gtccrb * 1000u / 120u >= 1500u);

    TEST("H-B3 ① 目標: 各時間帯の target = 既定値(朝 70・昼 100・夕 45・夜 5)。未同期 = 昼の値(昼の設定値を変えると未同期の値も変わる)");
    {
        static const struct { uint16_t clk; uint8_t slot, pct; } k[] = {
            { 419u, BR_SLOT_NIGHT, 5u }, { 420u, BR_SLOT_MORN, 70u }, { 539u, BR_SLOT_MORN, 70u }, { 540u, BR_SLOT_DAY, 100u },
            { 1019u, BR_SLOT_DAY, 100u }, { 1020u, BR_SLOT_EVE, 45u }, { 1319u, BR_SLOT_EVE, 45u }, { 1320u, BR_SLOT_NIGHT, 5u },
            { 0u, BR_SLOT_NIGHT, 5u }, { 1439u, BR_SLOT_NIGHT, 5u }, { 0xFFFFu, BR_SLOT_NONE, 100u }, { 1440u, BR_SLOT_NONE, 100u },
        };
        for (i = 0u; i < sizeof k / sizeof k[0]; i++) {
            fresh();
            (void)bright_update(&b, 10u, k[i].clk);
            CHECK_EQ(b.slot, k[i].slot); CHECK_EQ(b.target, k[i].pct);
        }
        fresh();
        CHECK_EQ(b.val[0], 70); CHECK_EQ(b.val[1], 100); CHECK_EQ(b.val[2], 45); CHECK_EQ(b.val[3], 5);
        CHECK_EQ(b.cur, 100); CHECK_EQ(b.target, 100); CHECK_EQ(b.cause, BRIGHT_C_BOOT); CHECK_EQ(b.slot, BR_SLOT_NONE);
        b.val[BR_SLOT_DAY] = 60u;
        c = bright_update(&b, 10u, 0xFFFFu);
        CHECK_EQ(b.target, 60); CHECK((c & BR_CHG_TARGET) != 0u); CHECK_EQ(b.cause, BRIGHT_C_SLOT);
        fresh();
        c = bright_update(&b, 10u, 700u);                                            /* 起動直後に昼で同期: 100 → 100 は変化なし(行も出ない) */
        CHECK_EQ(c, 0); CHECK_EQ(b.cause, BRIGHT_C_BOOT);
    }

    TEST("H-B3 ② なめらかな変化: 200ms ごとに 1%、100 → 5 は 19 秒(95 段)で REACH が 1 回、途中で 1〜4% を通らない。1 段目は変化から 200ms 後");
    fresh(); g_t = 0u; zero_counts();
    c = bright_update(&b, 10u, 1380u); g_t = 10u;                                    /* 夜(5%)で同期。変化 = now 10 */
    CHECK((c & BR_CHG_TARGET) != 0u); CHECK_EQ(b.target, 5); CHECK_EQ(b.cur, 100); CHECK_EQ(b.cause, BRIGHT_C_SLOT);
    run_ms(190u, 1380u);                                                              /* now = 200: 変化から 190ms */
    CHECK_EQ(b.cur, 100);
    run_ms(10u, 1380u);                                                               /* now = 210 = 変化 + 200ms */
    CHECK_EQ(b.cur, 99); CHECK_EQ(g_chg_cur, 1);
    fresh(); g_t = 0u; zero_counts();                                                  /* 厳密な時刻: 変化 = now 10、REACH = 10 + 95 x 200 = 19010 */
    (void)bright_update(&b, 10u, 1380u); g_t = 10u;
    run_ms(19000u - 10u, 1380u);                                                      /* now = 19000 */
    CHECK_EQ(b.cur, 6); CHECK_EQ(g_chg_reach, 0);
    run_ms(10u, 1380u);                                                               /* now = 19010 */
    CHECK_EQ(b.cur, 5); CHECK_EQ(g_chg_reach, 1); CHECK_EQ(g_chg_cur, 95);
    run_ms(5000u, 1380u);
    CHECK_EQ(g_chg_reach, 1); CHECK_EQ(g_chg_cur, 95); CHECK_EQ(b.cur, 5);           /* 着いたあと変化なし */
    {   /* 全工程で cur が 1〜4 にならない・1 ずつ減る(再実行) */
        uint8_t prev;
        fresh(); g_t = 0u;
        (void)bright_update(&b, 10u, 1380u); g_t = 10u; prev = b.cur;
        for (i = 0u; i < 2500u; i++) {
            g_t += 10u; (void)bright_update(&b, g_t, 1380u);
            if ((b.cur >= 1u) && (b.cur <= 4u)) { viol_cur++; }
            if ((prev - b.cur != 0) && (prev - b.cur != 1)) { viol_cur++; }
            prev = b.cur;
        }
        CHECK_EQ(viol_cur, 0);
    }
    TEST("H-B3 ② 5 → 0 と 0 → 5 は 1 段(200ms)。上がるときも 1%/200ms(5 → 100 は 19 秒)。REACH は 1 回ずつ");
    fresh(); g_t = 0u; zero_counts(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 5u; b.target = 5u;
    (void)bright_update(&b, 10u, 1380u); g_t = 10u;
    CHECK_EQ(b.target, 0); CHECK_EQ(b.cur, 5);
    run_ms(190u, 1380u); CHECK_EQ(b.cur, 5);
    run_ms(10u, 1380u);  CHECK_EQ(b.cur, 0); CHECK_EQ(g_chg_reach, 1);
    zero_counts();
    b.val[BR_SLOT_NIGHT] = 5u; (void)bright_update(&b, g_t + 10u, 1380u); g_t += 10u;
    run_ms(190u, 1380u); CHECK_EQ(b.cur, 0);
    run_ms(10u, 1380u);  CHECK_EQ(b.cur, 5); CHECK_EQ(g_chg_reach, 1);
    fresh(); g_t = 0u; zero_counts(); b.cur = 5u; b.target = 5u;                      /* 夜(5)から昼(100)へ: 95 段 */
    (void)bright_update(&b, 10u, 700u); g_t = 10u;
    run_ms(95u * 200u, 700u);
    CHECK_EQ(b.cur, 100); CHECK_EQ(g_chg_reach, 1); CHECK_EQ(g_chg_cur, 95);
    TEST("H-B3 ② 途中で目標が変わっても止まらず、逆向きに続く(1%/200ms)。着いたときだけ REACH");
    fresh(); g_t = 0u; zero_counts();
    (void)bright_update(&b, 10u, 1380u); g_t = 10u;
    run_ms(2000u, 1380u);                                                             /* 100 → 90 */
    CHECK_EQ(b.cur, 90);
    (void)bright_update(&b, g_t + 10u, 700u); g_t += 10u;                             /* 昼(100)に戻る */
    CHECK_EQ(b.target, 100); CHECK_EQ(b.cur, 90);
    run_ms(2000u, 700u);
    CHECK_EQ(b.cur, 100); CHECK_EQ(g_chg_reach, 1);

    TEST("H-B3 ③ 即時: b(強制)と起こしは、同じ bright_update の中で cur = target。なめらかな変化は止まる(REACH なし)");
    fresh(); g_t = 0u;
    (void)bright_update(&b, 10u, 1380u);                                              /* 夜: ramp 開始 */
    (void)bright_update(&b, 400u, 1380u);
    CHECK(b.cur < 100u);
    bright_force_next(&b);                                                            /* 強制 0% */
    c = bright_update(&b, 410u, 1380u);
    CHECK_EQ(c, BR_CHG_TARGET | BR_CHG_CUR); CHECK_EQ(b.cur, 0); CHECK_EQ(b.target, 0); CHECK_EQ(b.cause, BRIGHT_C_UART); CHECK_EQ(b.ramp, 0);
    c = bright_update(&b, 420u, 1380u);
    CHECK_EQ(c, 0);

    TEST("H-B3 ⑥ b の巡回: 自動 → 0 → 5 → 20 → 50 → 100 → 自動。強制中は時間帯を見ない。b を押すたびに BR_CHG_TARGET(cause = uart)。cur は即時");
    fresh(); g_t = 0u;
    (void)bright_update(&b, 10u, 700u);                                               /* 昼・自動 */
    {
        static const uint8_t seq[] = { 0u, 5u, 20u, 50u, 100u, 100u };                /* 6 回目 = 自動(昼 = 100) */
        for (i = 0u; i < 6u; i++) {
            bright_force_next(&b);
            c = bright_update(&b, 20u + i * 10u, 700u);
            CHECK((c & BR_CHG_TARGET) != 0u); CHECK_EQ(b.target, seq[i]); CHECK_EQ(b.cur, seq[i]); CHECK_EQ(b.cause, BRIGHT_C_UART);
            CHECK_EQ(b.force, (i + 1u) % 6u);
        }
        CHECK_EQ(b.force, 0);
    }
    bright_force_next(&b);                                                            /* 強制 0%: 夜の窓でも昼でも 0 */
    (void)bright_update(&b, 100u, 1380u); CHECK_EQ(b.target, 0);
    (void)bright_update(&b, 110u, 700u);  CHECK_EQ(b.target, 0);
    (void)bright_update(&b, 120u, 0xFFFFu); CHECK_EQ(b.target, 0);
    bright_force_next(&b); (void)bright_update(&b, 130u, 700u);                       /* 5 */
    CHECK_EQ(b.target, 5); CHECK_EQ(b.cur, 5);
    bright_force_next(&b); bright_force_next(&b); bright_force_next(&b); bright_force_next(&b);   /* 100 → 自動 まで進める(update なし) */
    c = bright_update(&b, 140u, 1380u);                                               /* b を連打しても、次の update は 1 回だけ。自動 = 夜(5) */
    CHECK_EQ(b.force, 0); CHECK_EQ(b.target, 5);

    TEST("H-B3 ④ 32bit の now_ms の巻き戻りをまたいでも、なめらかな変化の 200ms と起こしの 30 秒は同じ");
    fresh();
    t = 0xFFFFFFFFu - 1000u;
    g_t = t; zero_counts();
    (void)bright_update(&b, t, 1380u);                                                /* ramp 開始 */
    for (i = 1u; i <= 50u; i++) { (void)bright_update(&b, t + i * 10u, 1380u); }      /* 500ms(巻き戻りをまたぐ) */
    CHECK_EQ(b.cur, 98);                                                              /* 200 ms と 400ms で 2 段 */
    fresh(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 0u; b.target = 0u;
    (void)bright_update(&b, 0xFFFFFFFFu - 100000u, 1380u);
    t = 0xFFFFFFFFu - 10000u;
    CHECK(!bright_filter(&b, true, t));
    c = bright_update(&b, t, 1380u);
    CHECK_EQ(b.cur, 30);
    c = bright_update(&b, t + 29999u, 1380u); CHECK_EQ(c & BR_CHG_TARGET, 0); CHECK_EQ(b.target, 30);
    c = bright_update(&b, t + 30000u, 1380u); CHECK((c & BR_CHG_TARGET) != 0u); CHECK_EQ(b.target, 0); CHECK_EQ(b.cause, BRIGHT_C_TIMEOUT);

    TEST("H-B3 ⑤ 起こし(target = 0 のときだけ): 最初の押下は false、cur = 30・cause = touch が同じ update で即時。5% 以上では常に true");
    fresh(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 0u; b.target = 0u;
    (void)bright_update(&b, 10u, 1380u);
    CHECK_EQ(b.base, 0); CHECK_EQ(b.target, 0);
    CHECK(bright_filter(&b, false, 100u));                                            /* 押下なしの標本は渡す */
    CHECK(!bright_filter(&b, true, 1000u));
    c = bright_update(&b, 1000u, 1380u);
    CHECK_EQ(c, BR_CHG_TARGET | BR_CHG_CUR); CHECK_EQ(b.cur, 30); CHECK_EQ(b.target, 30); CHECK_EQ(b.cause, BRIGHT_C_TOUCH);
    CHECK(!bright_filter(&b, true, 1010u));                                           /* 押している間 */
    CHECK(!bright_filter(&b, true, 1020u));
    CHECK(!bright_update(&b, 1020u, 1380u));
    CHECK(!bright_filter(&b, false, 1030u));                                          /* 離しの 1 標本目: まだ false */
    CHECK(!bright_filter(&b, false, 1040u));                                          /* 2 標本目: まだ false */
    CHECK(bright_filter(&b, false, 1050u));                                           /* 3 標本目で true(離しの確定) */
    CHECK(bright_filter(&b, true, 1500u));                                            /* 次の押下は起きているので普通(30 秒が延びる) */
    CHECK(bright_filter(&b, true, 1510u));
    CHECK(bright_filter(&b, false, 1520u));
    CHECK_EQ(b.t_wake, 1510);
    c = bright_update(&b, 1510u + 29999u, 1380u); CHECK_EQ(c, 0); CHECK_EQ(b.target, 30); CHECK_EQ(b.cur, 30);
    c = bright_update(&b, 1510u + 30000u, 1380u); CHECK_EQ(c, BR_CHG_TARGET); CHECK_EQ(b.target, 0); CHECK_EQ(b.cause, BRIGHT_C_TIMEOUT); CHECK_EQ(b.cur, 30);   /* 戻り始める。cur は 30 のまま(なめらか) */
    c = bright_update(&b, 1510u + 30000u + 200u, 1380u); CHECK_EQ(b.cur, 29);
    CHECK(!bright_filter(&b, true, 40000u));                                          /* 目標 0% に戻った直後の押下はまた飲み込まれる */
    c = bright_update(&b, 40000u, 1380u); CHECK_EQ(b.cur, 30); CHECK_EQ(b.cause, BRIGHT_C_TOUCH);
    CHECK_EQ(b.ramp, 0);
    fresh();                                                                          /* 5% 以上: 起こさない。押下は常に渡す */
    (void)bright_update(&b, 10u, 1380u);                                              /* 夜(5%) */
    for (i = 0u; i < 20u; i++) { CHECK(bright_filter(&b, true, 1000u + i * 10u)); CHECK(bright_filter(&b, false, 1005u + i * 10u)); }
    CHECK_EQ(b.awake, 0); CHECK_EQ(b.swallow, 0);

    TEST("H-B3 ⑤ S-N1: 起こした押下の途中で押下なしの標本が 1〜2 個挟まっても false が続く(続きの押下も false)。3 個続いて初めて true");
    fresh(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 0u; b.target = 0u;
    (void)bright_update(&b, 10u, 1380u);
    CHECK(!bright_filter(&b, true, 1000u)); (void)bright_update(&b, 1000u, 1380u);
    CHECK(!bright_filter(&b, false, 1010u)); CHECK(!bright_filter(&b, false, 1020u));        /* 2 個 */
    CHECK(!bright_filter(&b, true, 1030u));                                                  /* 続きの押下 = まだ飲み込む */
    CHECK(!bright_filter(&b, false, 1040u)); CHECK(!bright_filter(&b, false, 1050u));
    CHECK(!bright_filter(&b, true, 1060u));
    CHECK(!bright_filter(&b, false, 1070u)); CHECK(!bright_filter(&b, false, 1080u));
    CHECK(bright_filter(&b, false, 1090u));                                                  /* 3 個目 */
    CHECK(bright_filter(&b, true, 1100u));                                                   /* その次の押下は普通 */
    TEST("H-B3 ⑤ 標本なし(bright_filter を呼ばない周期)は数えない: 離しの 2 標本の間に update が何回入っても、3 標本目まで false");
    fresh(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 0u; b.target = 0u;
    (void)bright_update(&b, 10u, 1380u);
    CHECK(!bright_filter(&b, true, 1000u));
    CHECK(!bright_filter(&b, false, 1010u)); CHECK(!bright_filter(&b, false, 1020u));
    for (i = 0u; i < 50u; i++) { (void)bright_update(&b, 1030u + i * 10u, 1380u); }
    CHECK(b.swallow == 1u);
    CHECK(bright_filter(&b, false, 2000u));
    TEST("H-B3 ⑤ 起こした指を 30 秒を超えて触れ続けても戻り始めない(押下のたびに延びる)。離した後 30 秒で戻る");
    fresh(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 0u; b.target = 0u;
    (void)bright_update(&b, 10u, 1380u);
    t0 = 100000u;
    CHECK(!bright_filter(&b, true, t0)); (void)bright_update(&b, t0, 1380u);
    for (t = t0 + 1000u; t < t0 + 120000u; t += 1000u) { (void)bright_filter(&b, true, t); (void)bright_update(&b, t, 1380u); }
    CHECK_EQ(b.target, 30);
    (void)bright_filter(&b, false, t0 + 120000u);
    c = bright_update(&b, t0 + 119000u + 29999u, 1380u); CHECK_EQ(c & BR_CHG_TARGET, 0);
    c = bright_update(&b, t0 + 119000u + 30000u, 1380u); CHECK((c & BR_CHG_TARGET) != 0u); CHECK_EQ(b.cause, BRIGHT_C_TIMEOUT);
    TEST("H-B3 ⑤ 起こしている間に値が上がる(窓が終わる)と起こしは終わり、targetは新しい値へ(cause = slot)。押下は離すまで飲み込む");
    fresh(); b.val[BR_SLOT_NIGHT] = 0u; b.cur = 0u; b.target = 0u;
    (void)bright_update(&b, 10u, 1380u);
    CHECK(!bright_filter(&b, true, 1000u)); (void)bright_update(&b, 1000u, 1380u);
    c = bright_update(&b, 2000u, 420u);                                                       /* 07:00 = 朝(70) */
    CHECK_EQ(b.awake, 0); CHECK_EQ(b.target, 70); CHECK_EQ(b.cause, BRIGHT_C_SLOT); CHECK_EQ(b.cur, 30);
    CHECK(!bright_filter(&b, true, 2010u));
    CHECK(!bright_filter(&b, false, 2020u)); CHECK(!bright_filter(&b, false, 2030u)); CHECK(bright_filter(&b, false, 2040u));
    TEST("H-B3 b の 0% でも同じ規則(起こす)。b の 5% 以上は起こさない");
    fresh(); (void)bright_update(&b, 10u, 700u);
    bright_force_next(&b); (void)bright_update(&b, 20u, 700u);                                 /* 0% */
    CHECK(!bright_filter(&b, true, 100u)); (void)bright_update(&b, 100u, 700u);
    CHECK_EQ(b.cur, 30); CHECK_EQ(b.cause, BRIGHT_C_TOUCH);
    fresh(); (void)bright_update(&b, 10u, 700u);
    bright_force_next(&b); bright_force_next(&b); (void)bright_update(&b, 20u, 700u);          /* 5% */
    CHECK(bright_filter(&b, true, 100u));

    TEST("H-B3 ⑦ 値のクランプ(bright_clamp): 朝・昼・夕は 5〜100、夜は 0〜100、5 刻み");
    CHECK_EQ(bright_clamp(BR_SLOT_DAY, 0u), 5);  CHECK_EQ(bright_clamp(BR_SLOT_MORN, 1u), 5); CHECK_EQ(bright_clamp(BR_SLOT_EVE, 4u), 5);
    CHECK_EQ(bright_clamp(BR_SLOT_NIGHT, 0u), 0); CHECK_EQ(bright_clamp(BR_SLOT_NIGHT, 2u), 0); CHECK_EQ(bright_clamp(BR_SLOT_NIGHT, 3u), 5);
    CHECK_EQ(bright_clamp(BR_SLOT_DAY, 100u), 100); CHECK_EQ(bright_clamp(BR_SLOT_DAY, 101u), 100); CHECK_EQ(bright_clamp(BR_SLOT_DAY, 255u), 100);
    CHECK_EQ(bright_clamp(BR_SLOT_DAY, 47u), 45); CHECK_EQ(bright_clamp(BR_SLOT_DAY, 48u), 50); CHECK_EQ(bright_clamp(BR_SLOT_DAY, 45u), 45);
    for (i = 0u; i < 256u; i++) {
        uint8_t v = bright_clamp(BR_SLOT_DAY, (uint8_t)i), n = bright_clamp(BR_SLOT_NIGHT, (uint8_t)i);
        if ((v < 5u) || (v > 100u) || ((v % 5u) != 0u) || (n > 100u) || ((n % 5u) != 0u)) { CHECK_EQ(i, 99999); break; }
    }

    TEST("H-B3 ⑧ 乱数走行(時刻・押下・値・b・時間): cur は 0 か 5〜100、target は 0 か 5〜100、5% 以上のとき(飲み込み中でない限り)押下は渡る、状態が壊れない");
    srand(12345);
    fresh();
    {
        uint32_t now = 0xFFFF0000u;
        uint16_t clk = 0u;
        bool pressed = false;

        for (i = 0u; i < 600000u; i++) {
            unsigned r = (unsigned)rand();
            bool pass, expect_pass_forced;

            now += (r % 7u == 0u) ? (uint32_t)(rand() % 20000) : 10u;
            if (r % 97u == 0u) { clk = (uint16_t)(rand() % 1500); if (clk >= 1440u) { clk = 0xFFFFu; } }
            if (r % 53u == 0u) { pressed = !pressed; }
            if (r % 1009u == 0u) { bright_force_next(&b); }
            if (r % 4001u == 0u) { b.val[r % 3u] = bright_clamp((uint8_t)(r % 3u), (uint8_t)(rand() % 256)); b.val[3] = bright_clamp(BR_SLOT_NIGHT, (uint8_t)(rand() % 256)); }
            expect_pass_forced = (b.swallow == 0u) && (b.awake == 0u) && (b.base != 0u);    /* 飲み込み中でなく、起こす条件でもない */
            if ((r & 3u) != 0u) {                                                           /* 標本なしの周期(約 1/4)は filter を呼ばない */
                pass = bright_filter(&b, pressed, now);
                if (expect_pass_forced && !pass) { viol_swallow++; }
                if ((b.swallow != 0u) && pass && pressed) { viol_swallow++; }
            }
            (void)bright_update(&b, now, clk);
            if (!((b.cur == 0u) || ((b.cur >= 5u) && (b.cur <= 100u)))) { viol_cur++; }
            if (!((b.target == 0u) || ((b.target >= 5u) && (b.target <= 100u)))) { viol_cur++; }
            if ((b.awake != 0u) && (b.target != (uint8_t)APP_BRIGHT_WAKE_PCT)) { viol_cur++; }
            if (b.slot > (uint8_t)BR_SLOT_NONE) { viol_cur++; }
        }
        CHECK_EQ(viol_swallow, 0);
        CHECK_EQ(viol_cur, 0);
    }

    TEST_REPORT("test_bright_core");
}
