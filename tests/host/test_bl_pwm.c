/* test_bl_pwm.c - src/app/bl_pwm.c(バックライトの HW PWM。docs/design.md §15.2・H-B8。Phase 8b)のホスト検証。
 *   実 FIT ヘッダ(iodefine.h の実際の構造体)を使い、レジスタ(GPTW1・PORT6・MPC・SYSTEM)だけを偽の変数に差し替えて bl_pwm.c をそのまま #include する。
 *   見るもの: ① bl_start(100) の最終レジスタ値(輝度実験の実機の値: GTCR 1・GTIOR 0x01190000・GTPR 5999・GTUDDTYC 0x03000001・P67PFS 0x1E・MSTPA7 0・PMR 1)
 *     と、書込み順(保護解除の窓の中での、レジスタの中身で見る)② bl_set_duty は GTCCRE と OBDTY だけを書く(CST・GTPR・ピン・モジュールストップに触れない)
 *     ③ 0% = OBDTY 2、100% = 3 ④ 1〜4 → 5、101 以上 → 100 ⑤ 計算の失敗 → PODR → PDR → PMR → PFS の順で GPIO の High に戻り APP_ERR_LCD_BL ⑥ bl_read_hw_status。
 *   試験できないのは、実機のレジスタの副作用(書込み保護・GPTW1 の周辺クロック)と、実際の波形。 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include "test_framework.h"

#include "platform.h"
static struct st_gptw   g_gptw;
static struct st_port6  g_port6;
static struct st_mpc    g_mpc;
static struct st_system g_sys;
#undef GPTW1
#define GPTW1 g_gptw
#undef PORT6
#define PORT6 g_port6
#undef MPC
#define MPC g_mpc
#undef SYSTEM
#define SYSTEM g_sys
static uint32_t g_pclka = 120000000u;               /* bl_pwm.c の BL_PCLKA_HZ を実行時の値にして、計算の失敗を起こせるようにする */
#undef BSP_PCLKA_HZ
#define BSP_PCLKA_HZ g_pclka
#include "../../src/app/bl_pwm.c"

/* ---- 偽物: 保護の解除・再開(窓の中でのレジスタの中身を記録する)と記録 ---- */
typedef struct { uint8_t pmr, pfs, podr, pdr, mstpa7, cst, obe; uint32_t gtpr, gtccrb, gtcnt, gtuddtyc; } snap_t;
static snap_t   g_snap[8];
static int      g_snap_kind[8];                     /* 1 = MPC の解除 / 2 = MPC の再開 / 3 = LPC_CGC_SWR の解除 / 4 = 再開 */
static unsigned g_nsnap;
static uint32_t g_err_code, g_err_detail;

static void take(int kind)
{
    snap_t *s;
    if (g_nsnap >= 8u) { return; }
    s = &g_snap[g_nsnap]; g_snap_kind[g_nsnap] = kind; g_nsnap++;
    s->pmr = (uint8_t)g_port6.PMR.BIT.B7; s->pfs = (uint8_t)g_mpc.P67PFS.BYTE; s->podr = (uint8_t)g_port6.PODR.BIT.B7; s->pdr = (uint8_t)g_port6.PDR.BIT.B7;
    s->mstpa7 = (uint8_t)g_sys.MSTPCRA.BIT.MSTPA7; s->cst = (uint8_t)g_gptw.GTCR.BIT.CST; s->obe = (uint8_t)g_gptw.GTIOR.BIT.OBE;
    s->gtpr = g_gptw.GTPR; s->gtccrb = g_gptw.GTCCRB; s->gtcnt = g_gptw.GTCNT; s->gtuddtyc = g_gptw.GTUDDTYC.LONG;
}
void R_BSP_RegisterProtectDisable(bsp_reg_protect_t r) { take((r == BSP_REG_PROTECT_MPC) ? 1 : 3); }
void R_BSP_RegisterProtectEnable(bsp_reg_protect_t r)  { take((r == BSP_REG_PROTECT_MPC) ? 2 : 4); }
void app_debug_set_err(uint32_t code, uint32_t detail) { g_err_code = code; g_err_detail = detail; }

static void reset_all(void)
{
    memset(&g_gptw, 0, sizeof g_gptw); memset(&g_port6, 0, sizeof g_port6); memset(&g_mpc, 0, sizeof g_mpc); memset(&g_sys, 0, sizeof g_sys);
    g_sys.MSTPCRA.BIT.MSTPA7 = 1u;                  /* リセット後: GPTW はモジュールストップ */
    g_port6.PODR.BIT.B7 = 1u; g_port6.PDR.BIT.B7 = 1u;   /* lcd_init が点けた状態(GPIO の High 出力) */
    g_nsnap = 0u; g_err_code = 0u; g_err_detail = 0u; g_pclka = 120000000u;
    s_run = false;
}

/* bl_set_duty の前後で、GPTW1.GTCCRE と GTUDDTYC.OBDTY のほかは 1 バイトも変わっていない */
static bool only_duty_regs_changed(const struct st_gptw *g0, const struct st_port6 *p0, const struct st_mpc *m0, const struct st_system *s0)
{
    struct st_gptw g1 = g_gptw;
    g1.GTCCRE = g0->GTCCRE;
    g1.GTUDDTYC.BIT.OBDTY = g0->GTUDDTYC.BIT.OBDTY;
    return (memcmp(&g1, g0, sizeof g1) == 0) && (memcmp(&g_port6, p0, sizeof g_port6) == 0) && (memcmp(&g_mpc, m0, sizeof g_mpc) == 0) && (memcmp(&g_sys, s0, sizeof g_sys) == 0);
}

int main(void)
{
    struct st_gptw g0; struct st_port6 p0; struct st_mpc m0; struct st_system s0;
    applog_hw_t hw;
    unsigned i;
    static const struct { uint8_t in, obdty; uint32_t ccr; } k[] = {
        { 0u, 2u, 0u }, { 1u, 0u, 300u }, { 4u, 0u, 300u }, { 5u, 0u, 300u }, { 6u, 0u, 360u }, { 20u, 0u, 1200u }, { 45u, 0u, 2700u }, { 50u, 0u, 3000u },
        { 70u, 0u, 4200u }, { 99u, 0u, 5940u }, { 100u, 3u, 5999u }, { 101u, 3u, 5999u }, { 255u, 3u, 5999u },
    };

    TEST("H-B8 ① bl_start(100): 最終のレジスタ値(輝度実験の実機の値と同じ)");
    reset_all();
    CHECK_EQ(bl_start(100u), true);
    CHECK_EQ(g_sys.MSTPCRA.BIT.MSTPA7, 0);                   /* モジュールストップ解除 */
    CHECK_EQ(g_gptw.GTWP.LONG, 0xA500);                      /* 書込み保護解除 */
    CHECK_EQ(g_gptw.GTCR.LONG, 0x00000001);                  /* CST = 1、のこぎり波、分周なし */
    CHECK_EQ(g_gptw.GTIOR.LONG, 0x01190000);                 /* GTIOB = 0x19・OBE = 1(G-1: gtior=0x01190000) */
    CHECK_EQ(g_gptw.GTPR, 5999); CHECK_EQ(g_gptw.GTPBR, 5999);
    CHECK_EQ(g_gptw.GTCCRB, 5999); CHECK_EQ(g_gptw.GTCCRE, 5999);
    CHECK_EQ(g_gptw.GTBER.LONG, (1u << 18) | (1u << 20));    /* CCRB・PR = シングルバッファ */
    CHECK_EQ(g_gptw.GTUDDTYC.LONG, 0x03000001);              /* OBDTY = 3(100% 固定)、OBDTYF は 0 に戻っている */
    CHECK_EQ(g_port6.PMR.BIT.B7, 1);                         /* 周辺機能に切り替わった */
    CHECK_EQ(g_mpc.P67PFS.BYTE, 0x1E);                       /* GTIOC1B */
    CHECK_EQ(g_port6.PDR.BIT.B7, 1);
    CHECK_EQ(g_err_code, 0);

    TEST("H-B8 ① 書込み順(保護解除の窓の中の記録): MSTP は CST = 0 のまま解除 → 窓の中 P67PFS は PMR = 0 のときに書く → 窓を閉じた時点で PFS = 0x1E・PMR はまだ 0 → CST = 1 は最後(PMR = 1 の後)");
    CHECK_EQ(g_nsnap, 4);
    CHECK(g_snap_kind[0] == 3 && g_snap_kind[1] == 4 && g_snap_kind[2] == 1 && g_snap_kind[3] == 2);
    CHECK_EQ(g_snap[0].mstpa7, 1);                           /* 解除の時点では GPTW は止まっている(まだ書いていない)*/
    CHECK_EQ(g_snap[1].mstpa7, 0);                           /* 再開の前に MSTPA7 = 0 を書いた */
    CHECK_EQ(g_snap[2].pmr, 0);                              /* PFS を書く前に PMR = 0 */
    CHECK_EQ(g_snap[2].pfs, 0);                              /* 解除の時点では PFS はまだ 0 */
    CHECK_EQ(g_snap[2].cst, 0);                              /* ピンを切り替える時点では GPTW1 は止まっている */
    CHECK_EQ(g_snap[2].gtpr, 5999); CHECK_EQ(g_snap[2].gtccrb, 5999); CHECK_EQ(g_snap[2].obe, 1);   /* 周期・デューティ・出力の許可は設定済み */
    CHECK_EQ((g_snap[2].gtuddtyc >> 24) & 3u, 3); CHECK_EQ((g_snap[2].gtuddtyc >> 26) & 1u, 1);     /* 開始の周期から 100% を強制反映(OBDTYF = 1)*/
    CHECK_EQ(g_snap[3].pfs, 0x1E); CHECK_EQ(g_snap[3].pmr, 0); CHECK_EQ(g_snap[3].cst, 0);          /* 窓を閉じた時点: PFS = 0x1E・PMR = 0・CST = 0 */
    CHECK_EQ(g_snap[3].podr, 1);                             /* ピンを切り替えるまで PODR は点灯の値のまま */

    TEST("H-B8 ① PMR が 1 のまま呼ばれても、P67PFS を書く前に PMR = 0 にする(PMR = 1 のまま PFS を書かない)");
    reset_all();
    g_port6.PMR.BIT.B7 = 1u;
    CHECK(bl_start(100u));
    CHECK_EQ(g_snap[2].pmr, 0); CHECK_EQ(g_snap[3].pmr, 0); CHECK_EQ(g_port6.PMR.BIT.B7, 1);

    TEST("H-B8 ② bl_set_duty は GTCCRE と OBDTY だけを書く(CST・GTPR・ピン・MPC・モジュールストップに触れない = 保護の解除も呼ばない)。表の全値");
    for (i = 0u; i < sizeof k / sizeof k[0]; i++) {
        reset_all();
        (void)bl_start(100u);
        g0 = g_gptw; p0 = g_port6; m0 = g_mpc; s0 = g_sys; g_nsnap = 0u;
        CHECK_EQ(bl_set_duty(k[i].in), true);
        CHECK_EQ(g_gptw.GTUDDTYC.BIT.OBDTY, k[i].obdty);
        CHECK_EQ(g_gptw.GTCCRE, k[i].ccr);
        CHECK(only_duty_regs_changed(&g0, &p0, &m0, &s0));
        CHECK_EQ(g_nsnap, 0);                                 /* 保護の解除・再開を呼ばない */
        CHECK_EQ(g_gptw.GTCR.BIT.CST, 1); CHECK_EQ(g_gptw.GTPR, 5999);
    }
    TEST("H-B8 ③④ 0% = OBDTY 2・GTUDDTYC 0x02000001(実機 G-4)、100% = 3・0x03000001、5% = 0・GTCCRE 300(実機 G-3 と同じ計算)。1〜4 は 5 にそろい、101 以上は 100");
    reset_all(); (void)bl_start(100u);
    CHECK(bl_set_duty(0u));   CHECK_EQ(g_gptw.GTUDDTYC.LONG, 0x02000001); CHECK_EQ(g_gptw.GTCCRE, 0);
    CHECK(bl_set_duty(100u)); CHECK_EQ(g_gptw.GTUDDTYC.LONG, 0x03000001); CHECK_EQ(g_gptw.GTCCRE, 5999);
    CHECK(bl_set_duty(5u));   CHECK_EQ(g_gptw.GTUDDTYC.LONG, 0x00000001); CHECK_EQ(g_gptw.GTCCRE, 300);
    for (i = 1u; i <= 4u; i++) { CHECK(bl_set_duty((uint8_t)i)); CHECK_EQ(g_gptw.GTCCRE, 300); CHECK_EQ(g_gptw.GTUDDTYC.BIT.OBDTY, 0); }
    TEST("H-B8 bl_start(0) / bl_start(5)(0% や 5% で始めても同じ設定): 開始時の OBDTY = 2 / 0、GTCCRB = 0 / 300");
    reset_all(); CHECK(bl_start(0u));  CHECK_EQ(g_gptw.GTUDDTYC.LONG, 0x02000001); CHECK_EQ(g_gptw.GTCCRB, 0); CHECK_EQ(g_gptw.GTCR.BIT.CST, 1);
    reset_all(); CHECK(bl_start(2u));  CHECK_EQ(g_gptw.GTCCRB, 300); CHECK_EQ(g_gptw.GTUDDTYC.BIT.OBDTY, 0);

    TEST("H-B8 bl_start の前の bl_set_duty は false で何も書かない");
    reset_all();
    g0 = g_gptw; p0 = g_port6; m0 = g_mpc; s0 = g_sys;
    CHECK(!bl_set_duty(50u));
    CHECK(memcmp(&g0, &g_gptw, sizeof g0) == 0 && memcmp(&p0, &g_port6, sizeof p0) == 0 && memcmp(&m0, &g_mpc, sizeof m0) == 0 && memcmp(&s0, &g_sys, sizeof s0) == 0);
    CHECK_EQ(g_err_code, 0);

    TEST("H-B8 ⑤ 計算の失敗(bl_start): GPIO の High に戻る(PODR = 1・PDR = 1・PMR = 0・P67PFS = 0 の順。PFS は最後)、false、APP_ERR_LCD_BL を記録。GPTW1 は触っていない");
    reset_all();
    g_pclka = 0u;
    CHECK(!bl_start(100u));
    CHECK_EQ(g_port6.PODR.BIT.B7, 1); CHECK_EQ(g_port6.PDR.BIT.B7, 1); CHECK_EQ(g_port6.PMR.BIT.B7, 0); CHECK_EQ(g_mpc.P67PFS.BYTE, 0);
    CHECK_EQ(g_err_code, APP_ERR_LCD_BL); CHECK_EQ(g_err_detail, 0);
    CHECK_EQ(g_sys.MSTPCRA.BIT.MSTPA7, 1); CHECK_EQ(g_gptw.GTCR.LONG, 0);
    CHECK(!bl_set_duty(50u));                               /* 失敗した後は何も動かさない */

    TEST("H-B8 ⑤ 計算の失敗(bl_set_duty。PWM が動いている最中): GPTW1 を止め(CST = 0・OBE = 0)、GPIO の High に戻る。窓の中で PODR → PDR → PMR が先、PFS は窓の中の最後");
    reset_all();
    CHECK(bl_start(50u));
    g_nsnap = 0u; g_pclka = 0u;
    CHECK(!bl_set_duty(20u));
    CHECK_EQ(g_gptw.GTCR.BIT.CST, 0); CHECK_EQ(g_gptw.GTIOR.BIT.OBE, 0);
    CHECK_EQ(g_port6.PODR.BIT.B7, 1); CHECK_EQ(g_port6.PDR.BIT.B7, 1); CHECK_EQ(g_port6.PMR.BIT.B7, 0); CHECK_EQ(g_mpc.P67PFS.BYTE, 0);
    CHECK_EQ(g_err_code, APP_ERR_LCD_BL);
    CHECK_EQ(g_nsnap, 2);
    CHECK_EQ(g_snap[0].podr, 1); CHECK_EQ(g_snap[0].pdr, 1); CHECK_EQ(g_snap[0].pmr, 0); CHECK_EQ(g_snap[0].pfs, 0x1E);   /* 解除の時点で PODR・PDR・PMR は済み、PFS はまだ */
    CHECK_EQ(g_snap[1].pfs, 0);
    CHECK(!bl_set_duty(20u));                               /* 失敗した後は動かさない */

    TEST("H-B8 ⑥ bl_read_hw_status: P67 とレジスタの値([hw] の元)。GPTW が止まっている(MSTPA7 = 1)ときの GPTW1 の値は 0。NULL は何もしない");
    reset_all();
    memset(&hw, 0xEE, sizeof hw);
    bl_read_hw_status(&hw);
    CHECK_EQ(hw.mstpa7, 1); CHECK_EQ(hw.pmr, 0); CHECK_EQ(hw.pdr, 1); CHECK_EQ(hw.podr, 1); CHECK_EQ(hw.p67pfs, 0);
    CHECK_EQ(hw.gtcr, 0); CHECK_EQ(hw.gtior, 0); CHECK_EQ(hw.gtpr, 0); CHECK_EQ(hw.gtccrb, 0); CHECK_EQ(hw.gtcnt, 0);
    g_gptw.GTPR = 77u;                                        /* 止まっている間は GPTW1 のレジスタを読まない(実機ではバスエラー回避) */
    bl_read_hw_status(&hw); CHECK_EQ(hw.gtpr, 0);
    (void)bl_start(100u);
    g_gptw.GTCNT = 1234u;
    bl_read_hw_status(&hw);
    CHECK_EQ(hw.mstpa7, 0); CHECK_EQ(hw.pmr, 1); CHECK_EQ(hw.pdr, 1); CHECK_EQ(hw.p67pfs, 0x1E);
    CHECK_EQ(hw.gtcr, 1); CHECK_EQ(hw.gtior, 0x01190000); CHECK_EQ(hw.gtpr, 5999); CHECK_EQ(hw.gtccrb, 5999); CHECK_EQ(hw.gtcnt, 1234);
    bl_read_hw_status(NULL);
    {   /* [hw] の行に整形できる(0/1 の範囲・16 進の桁) */
        char b[APPLOG_LINE_MAX];
        CHECK(applog_fmt_hw(b, sizeof b, &hw) > 0u);
        CHECK(strstr(b, "pmr=1 pdr=1") != NULL); CHECK(strstr(b, "pfs=0x1e mstpa7=0 gtcr=0x00000001 gtior=0x01190000 gtpr=5999 gtccrb=5999 gtcnt=1234") != NULL);
    }

    TEST_REPORT("test_bl_pwm");
}
