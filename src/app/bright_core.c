/* bright_core.c - 時間帯の自動輝度・なめらかな変化・起こし・b の強制(docs/design.md §15)。APP_BRIGHT = 0 では中身が消える */
#include <stddef.h>
#include "bright_core.h"

#if APP_BRIGHT

#define PEND_NONE  (0xFFu)

static const uint8_t k_val_default[4] = { (uint8_t)APP_BRIGHT_V_MORN, (uint8_t)APP_BRIGHT_V_DAY, (uint8_t)APP_BRIGHT_V_EVE, (uint8_t)APP_BRIGHT_V_NIGHT };
static const uint8_t k_force_pct[6]   = { 0u, 0u, 5u, 20u, 50u, 100u };      /* force = 1〜5 の値(0 番は使わない) */
static const char *const k_cause[9]   = { "boot", "slot", "touch", "timeout", "uart", "state", "adj", "prev", "reach" };
static const char *const k_slot[5]    = { "morn", "day", "eve", "night", "none" };

uint8_t bright_slot(uint16_t clock_min)
{
    if (clock_min > 1439u) {
        return (uint8_t)BR_SLOT_NONE;
    }
    if ((clock_min >= (uint16_t)APP_BRIGHT_T_MORN) && (clock_min < (uint16_t)APP_BRIGHT_T_DAY)) {
        return (uint8_t)BR_SLOT_MORN;
    }
    if ((clock_min >= (uint16_t)APP_BRIGHT_T_DAY) && (clock_min < (uint16_t)APP_BRIGHT_T_EVE)) {
        return (uint8_t)BR_SLOT_DAY;
    }
    if ((clock_min >= (uint16_t)APP_BRIGHT_T_EVE) && (clock_min < (uint16_t)APP_BRIGHT_T_NIGHT)) {
        return (uint8_t)BR_SLOT_EVE;
    }
    return (uint8_t)BR_SLOT_NIGHT;       /* m >= T_NIGHT または m < T_MORN */
}

uint8_t bright_clamp(uint8_t slot, uint8_t pct)
{
    unsigned v = ((unsigned)pct + 2u) / 5u * 5u;         /* 最も近い 5 の倍数 */

    if (v > 100u) {
        v = 100u;
    }
    if ((v < (unsigned)BRIGHT_MIN_PCT) && (slot != (uint8_t)BR_SLOT_NIGHT)) {
        v = (unsigned)BRIGHT_MIN_PCT;                    /* 朝・昼・夕は 0 にしない(夜だけ 0 = 消灯) */
    }
    return (uint8_t)v;
}

void bright_init(bright_t *b)
{
    uint8_t i;

    for (i = 0u; i < 4u; i++) {
        b->val[i] = bright_clamp(i, k_val_default[i]);
    }
    b->cur     = 100u;
    b->target  = 100u;
    b->base    = 100u;
    b->cause   = (uint8_t)BRIGHT_C_BOOT;
    b->slot    = (uint8_t)BR_SLOT_NONE;
    b->force   = 0u;
    b->pend    = PEND_NONE;
    b->ramp    = 0u;
    b->awake   = 0u;
    b->swallow = 0u;
    b->rel_cnt = 0u;
    b->t_wake  = 0u;
    b->t_slew  = 0u;
}

/* cur を want へ 1 段(1%。0 と 5 の間は 1 段で飛ぶ) */
static uint8_t slew_step(uint8_t cur, uint8_t want)
{
    if (cur < want) {
        return (cur == 0u) ? (uint8_t)BRIGHT_MIN_PCT : (uint8_t)(cur + 1u);
    }
    return (cur <= (uint8_t)BRIGHT_MIN_PCT) ? 0u : (uint8_t)(cur - 1u);
}

uint8_t bright_update(bright_t *b, uint32_t now_ms, uint16_t clock_min)
{
    uint8_t pend = b->pend;
    uint8_t slot = bright_slot(clock_min);
    uint8_t base, want, chg = 0u;
    bool    fast;

    b->pend = PEND_NONE;
    if ((b->awake != 0u) && ((uint32_t)(now_ms - b->t_wake) >= (uint32_t)APP_BRIGHT_WAKE_MS)) {
        b->awake = 0u;
        if (pend == PEND_NONE) {
            pend = (uint8_t)BRIGHT_C_TIMEOUT;
        }
    }
    b->slot = slot;
    base    = (b->force != 0u) ? k_force_pct[b->force] : b->val[(slot == (uint8_t)BR_SLOT_NONE) ? (uint8_t)BR_SLOT_DAY : slot];
    b->base = base;
    if (base != 0u) {
        b->awake = 0u;           /* 起こす必要がなくなった(時間帯が変わった・値が上がった)。同じ tick の起こしも取り消す(cur を飛ばさず、なめらかに) */
        if (pend == (uint8_t)BRIGHT_C_TOUCH) {
            pend = PEND_NONE;
        }
    }
    want = (b->awake != 0u) ? (uint8_t)APP_BRIGHT_WAKE_PCT : base;
    fast = (pend == (uint8_t)BRIGHT_C_TOUCH) || (pend == (uint8_t)BRIGHT_C_UART);

    if ((want != b->target) || (pend == (uint8_t)BRIGHT_C_UART)) {      /* b は値が同じでも 1 行出す(試験で 1 回 = 1 行にするため) */
        b->target = want;
        b->cause  = (pend == PEND_NONE) ? (uint8_t)BRIGHT_C_SLOT : pend;
        chg |= BR_CHG_TARGET;
    }
    if (b->cur == want) {
        b->ramp = 0u;
    } else if (fast) {
        b->cur  = want;
        b->ramp = 0u;
        chg |= BR_CHG_CUR;
    } else if (b->ramp == 0u) {
        b->ramp   = 1u;
        b->t_slew = now_ms;
    } else if ((uint32_t)(now_ms - b->t_slew) >= (uint32_t)APP_BRIGHT_SLEW_MS) {
        b->cur    = slew_step(b->cur, want);
        b->t_slew = now_ms;
        chg |= BR_CHG_CUR;
        if (b->cur == want) {
            b->ramp = 0u;
            chg |= BR_CHG_REACH;
        }
    } else {
        /* 次の 1 段まで待つ */
    }
    return chg;
}

bool bright_filter(bright_t *b, bool pressed, uint32_t now_ms)
{
    if (b->swallow != 0u) {
        if (pressed) {
            b->rel_cnt = 0u;
            if (b->awake != 0u) {
                b->t_wake = now_ms;                  /* 触っている間は戻り始めない */
            }
            return false;
        }
        b->rel_cnt++;
        if (b->rel_cnt >= (uint8_t)BRIGHT_REL_N) {
            b->swallow = 0u;
            b->rel_cnt = 0u;
            return true;                             /* 離しが確定。この標本(押下なし)は渡してよい */
        }
        return false;
    }
    if (!pressed) {
        return true;
    }
    if (b->awake != 0u) {
        b->t_wake = now_ms;                          /* 起こしている間の押下は普通(30 秒が延びる) */
        return true;
    }
    if (b->base == 0u) {                             /* 完全消灯中の最初の押下: 起こすだけ */
        b->awake   = 1u;
        b->swallow = 1u;
        b->rel_cnt = 0u;
        b->t_wake  = now_ms;
        b->pend    = (uint8_t)BRIGHT_C_TOUCH;
        return false;
    }
    return true;
}

void bright_force_next(bright_t *b)
{
    b->force = (uint8_t)((b->force + 1u) % 6u);
    b->pend  = (uint8_t)BRIGHT_C_UART;
}

bool bright_calc_pwm(uint32_t pclka_hz, uint32_t freq_hz, uint8_t duty_pct, bright_pwm_t *out)
{
    uint32_t period;
    uint32_t cmp;

    if ((out == NULL) || (pclka_hz == 0u) || (freq_hz == 0u)) {
        return false;
    }
    period = (pclka_hz + (freq_hz / 2u)) / freq_hz;
    if (period < 2u) {
        period = 2u;
    }
    out->period_ticks   = period;
    out->gtpr           = period - 1u;
    out->actual_freq_hz = (pclka_hz + (period / 2u)) / period;

    if (duty_pct == 0u) {
        out->obdty           = 2u;                   /* 0% = Low 固定 */
        out->gtccrb          = 0u;
        out->actual_permille = 0u;
    } else if (duty_pct >= 100u) {
        out->obdty           = 3u;                   /* 100% = High 固定 */
        out->gtccrb          = out->gtpr;
        out->actual_permille = 1000u;
    } else {
        out->obdty = 0u;                             /* コンペアマッチ */
        cmp = (uint32_t)((((uint64_t)period * (uint64_t)duty_pct) + 50u) / 100u);
        if (cmp == 0u) {
            cmp = 1u;
        }
        if (cmp >= period) {
            cmp = period - 1u;
        }
        out->gtccrb          = cmp;
        out->actual_permille = (uint16_t)((((uint64_t)cmp * 1000u) + (period / 2u)) / period);
    }
    return true;
}

const char *bright_mode_name(uint8_t pct)
{
    return (pct == 0u) ? "off" : ((pct >= 100u) ? "on" : "dim");
}

const char *bright_cause_name(uint8_t cause)
{
    return (cause < 9u) ? k_cause[cause] : "?";
}

const char *bright_slot_name(uint8_t slot)
{
    return (slot < 5u) ? k_slot[slot] : "?";
}

#endif /* APP_BRIGHT */
