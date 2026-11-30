/* bl_pwm.c - バックライトの HW PWM(docs/design.md §15.2)。GPTW1 / GTIOC1B → P67。APP_BRIGHT = 0 では中身が消える
 * 移植元: D:\workspace\rx72n\rx72n_lcd_lighting\src\app\bl_pwm.c の apply_hw_pwm / pin_to_gtw1 / pin_to_gpio / bl_read_hw_status(実機で確認済み) */
#include <stddef.h>
#include "platform.h"
#include "app_debug.h"
#include "bright_core.h"
#include "bl_pwm.h"

#if APP_BRIGHT

#define BL_FREQ_HZ    (20000u)             /* PWM の周波数(固定) */
#define BL_PCLKA_HZ   ((uint32_t)BSP_PCLKA_HZ)

static bool s_run;                         /* bl_start が済んだ */

/* P67 を GPIO の出力に戻す。フェイルセーフは high = true(PODR → PDR → PMR → PFS の順) */
static void pin_to_gpio(bool high)
{
    PORT6.PODR.BIT.B7 = high ? 1u : 0u;
    PORT6.PDR.BIT.B7  = 1u;
    PORT6.PMR.BIT.B7  = 0u;
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
    MPC.P67PFS.BYTE   = 0x00u;
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);
}

static void pin_to_gtw1(void)
{
    PORT6.PMR.BIT.B7 = 0u;
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_MPC);
    MPC.P67PFS.BYTE  = 0x1Eu;              /* GTIOC1B(HW マニュアル 表 23.11) */
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_MPC);
    PORT6.PMR.BIT.B7 = 1u;
}

/* フェイルセーフ: GPTW1 を止めて P67 を GPIO の High(点灯)に戻し、記録する。常に false */
static bool fail_safe(void)
{
    if (s_run) {
        GPTW1.GTCR.BIT.CST  = 0u;
        GPTW1.GTIOR.BIT.OBE = 0u;
    }
    s_run = false;
    pin_to_gpio(true);
    app_debug_set_err(APP_ERR_LCD_BL, 0u);
    return false;
}

static uint8_t norm_duty(uint8_t d)
{
    if (d == 0u) {
        return 0u;
    }
    return (d < (uint8_t)BRIGHT_MIN_PCT) ? (uint8_t)BRIGHT_MIN_PCT : ((d > 100u) ? 100u : d);
}

bool bl_start(uint8_t duty_pct)
{
    bright_pwm_t p;

    if (!bright_calc_pwm(BL_PCLKA_HZ, BL_FREQ_HZ, norm_duty(duty_pct), &p)) {
        return fail_safe();
    }
    R_BSP_RegisterProtectDisable(BSP_REG_PROTECT_LPC_CGC_SWR);
    MSTP(GPTW1) = 0u;
    R_BSP_RegisterProtectEnable(BSP_REG_PROTECT_LPC_CGC_SWR);

    GPTW1.GTWP.LONG     = 0x0000A500UL;    /* 書き込み保護解除 */
    GPTW1.GTCR.BIT.CST  = 0u;              /* カウント停止 */
    GPTW1.GTCR.LONG     = 0x00000000UL;    /* のこぎり波 PWM、PCLKA / 1 */
    GPTW1.GTUDDTYC.LONG = 0x00000003UL;
    GPTW1.GTUDDTYC.LONG = 0x00000001UL;    /* アップカウント */

    GPTW1.GTPR          = p.gtpr;
    GPTW1.GTPBR         = p.gtpr;
    GPTW1.GTCNT         = 0UL;
    GPTW1.GTBER.LONG    = (1UL << 18) | (1UL << 20);   /* CCRB・PR = シングルバッファ */
    GPTW1.GTCCRB        = p.gtccrb;
    GPTW1.GTCCRE        = p.gtccrb;

    GPTW1.GTIOR.LONG        = 0UL;
    GPTW1.GTIOR.BIT.GTIOB   = 0x19u;       /* 11001b: 初期 High・周期終わり High・コンペアマッチ Low */
    GPTW1.GTIOR.BIT.OBDFLT  = 0u;
    GPTW1.GTIOR.BIT.OBHLD   = 0u;
    GPTW1.GTIOR.BIT.OBE     = 1u;

    /* 開始の周期から 0% / 100% を強制反映し、開始後すぐ OBDTYF を 0 に戻す */
    GPTW1.GTUDDTYC.LONG = 0x00000001UL | (1UL << 26) | ((uint32_t)p.obdty << 24);
    pin_to_gtw1();
    GPTW1.GTCR.BIT.CST        = 1u;
    GPTW1.GTUDDTYC.BIT.OBDTYF = 0u;

    s_run = true;
    return true;
}

bool bl_set_duty(uint8_t duty_pct)
{
    bright_pwm_t p;

    if (!s_run) {
        return false;
    }
    if (!bright_calc_pwm(BL_PCLKA_HZ, BL_FREQ_HZ, norm_duty(duty_pct), &p)) {
        return fail_safe();
    }
    GPTW1.GTCCRE             = p.gtccrb;
    GPTW1.GTUDDTYC.BIT.OBDTY = p.obdty;
    return true;
}

void bl_read_hw_status(applog_hw_t *hw)
{
    if (hw == NULL) {
        return;
    }
    hw->pmr    = (uint8_t)PORT6.PMR.BIT.B7;
    hw->pdr    = (uint8_t)PORT6.PDR.BIT.B7;
    hw->podr   = (uint8_t)PORT6.PODR.BIT.B7;
    hw->pidr   = (uint8_t)PORT6.PIDR.BIT.B7;
    hw->p67pfs = (uint8_t)MPC.P67PFS.BYTE;
    hw->mstpa7 = (uint8_t)SYSTEM.MSTPCRA.BIT.MSTPA7;
    if (hw->mstpa7 == 0u) {
        hw->gtcr   = GPTW1.GTCR.LONG;
        hw->gtior  = GPTW1.GTIOR.LONG;
        hw->gtpr   = GPTW1.GTPR;
        hw->gtccrb = GPTW1.GTCCRB;
        hw->gtcnt  = GPTW1.GTCNT;
    } else {
        hw->gtcr   = 0u;
        hw->gtior  = 0u;
        hw->gtpr   = 0u;
        hw->gtccrb = 0u;
        hw->gtcnt  = 0u;
    }
}

#endif /* APP_BRIGHT */
