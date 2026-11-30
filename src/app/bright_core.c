/* bright_core.c - 時間帯の自動輝度・なめらかな変化・起こし・b の強制・輝度調整画面の論理(docs/design.md §15)。APP_BRIGHT = 0 では中身が消える */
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
    b->adj     = 0u;
    b->sel     = (uint8_t)BR_SLOT_DAY;
    b->preview = 0u;
    b->fast    = 0u;
    b->t_wake  = 0u;
    b->t_slew  = 0u;
    b->t_adj   = 0u;
    b->t_prev  = 0u;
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
    uint8_t base, want, row, chg = 0u;
    bool    fast = (b->fast != 0u);

    b->pend = PEND_NONE;
    b->fast = 0u;
    if (b->adj != 0u) {
        if ((b->preview != 0u) && ((uint32_t)(now_ms - b->t_prev) >= (uint32_t)APP_ADJ_PREVIEW_MS)) {
            b->preview = 0u;                     /* 確認の 5 秒が過ぎた: 選択行の値(最低 20%)へ即時 */
            pend = (uint8_t)BRIGHT_C_PREV;
            fast = true;
        }
        if ((uint32_t)(now_ms - b->t_adj) >= (uint32_t)APP_ADJ_IDLE_MS) {
            b->adj     = 0u;                     /* 操作なし 30 秒: 閉じる(呼び出し側が画面を戻す)。時間帯の値へはなめらかに */
            b->preview = 0u;
            pend = (uint8_t)BRIGHT_C_ADJ;
            fast = false;
            chg |= BR_CHG_ADJ_END;
        }
    }
    if ((b->awake != 0u) && ((uint32_t)(now_ms - b->t_wake) >= (uint32_t)APP_BRIGHT_WAKE_MS)) {
        b->awake = 0u;
        if (pend == PEND_NONE) {
            pend = (uint8_t)BRIGHT_C_TIMEOUT;
        }
    }
    b->slot = slot;
    row = (slot == (uint8_t)BR_SLOT_NONE) ? (uint8_t)BR_SLOT_DAY : slot;
    if (b->force != 0u) {
        base = k_force_pct[b->force];
    } else if (b->adj != 0u) {                   /* 調整中: 選択行の値。プレビュー中でなければ最低 20% */
        base = b->val[b->sel];
        if ((b->preview == 0u) && (base < (uint8_t)APP_BRIGHT_ADJ_MIN_PCT)) {
            base = (uint8_t)APP_BRIGHT_ADJ_MIN_PCT;
        }
    } else {
        base = b->val[row];
    }
    b->base = base;
    if (base != 0u) {
        b->awake = 0u;           /* 起こす必要がなくなった(時間帯が変わった・値が上がった)。同じ tick の起こしも取り消す(cur を飛ばさず、なめらかに) */
        if (pend == (uint8_t)BRIGHT_C_TOUCH) {
            pend = PEND_NONE;
        }
    }
    want = (b->awake != 0u) ? (uint8_t)APP_BRIGHT_WAKE_PCT : base;
    if ((pend == (uint8_t)BRIGHT_C_TOUCH) || (pend == (uint8_t)BRIGHT_C_UART)) {
        fast = true;
    }

    if ((want != b->target) || (pend == (uint8_t)BRIGHT_C_UART) || (pend == (uint8_t)BRIGHT_C_ADJ) || (pend == (uint8_t)BRIGHT_C_PREV)) {   /* b・調整の操作は値が同じでも 1 行出す(試験で 1 回 = 1 行にするため) */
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
        if ((b->adj != 0u) && (b->preview != 0u)) {  /* 調整画面で 0% を確認している間: プレビューを終えるだけ(最低 20% へ即時。起こしの 30% にはしない) */
            b->preview = 0u;
            b->fast    = 1u;
            b->pend    = (uint8_t)BRIGHT_C_PREV;
        } else {
            b->awake  = 1u;
            b->t_wake = now_ms;
            b->pend   = (uint8_t)BRIGHT_C_TOUCH;
        }
        b->swallow = 1u;
        b->rel_cnt = 0u;
        return false;
    }
    return true;
}

void bright_force_next(bright_t *b)
{
    b->force = (uint8_t)((b->force + 1u) % 6u);
    b->pend  = (uint8_t)BRIGHT_C_UART;
}

void bright_adj_enter(bright_t *b, uint32_t now_ms)
{
    if (b->adj != 0u) {
        return;
    }
    b->adj     = 1u;
    b->preview = 0u;
    b->sel     = (b->slot < (uint8_t)BR_SLOT_NONE) ? b->slot : (uint8_t)BR_SLOT_DAY;
    b->t_adj   = now_ms;
    b->pend    = (uint8_t)BRIGHT_C_ADJ;
    b->fast    = 1u;
}

void bright_adj_leave(bright_t *b, uint32_t now_ms)
{
    (void)now_ms;
    if (b->adj == 0u) {
        return;
    }
    b->adj     = 0u;
    b->preview = 0u;
    b->pend    = (uint8_t)BRIGHT_C_ADJ;
    b->fast    = 0u;                                  /* 戻るときはなめらか */
}

uint8_t bright_adj_press(bright_t *b, uint8_t btn, uint32_t now_ms)
{
    uint8_t ev = (uint8_t)ADJ_EV_NONE;
    uint8_t row, v, nv;
    bool    plus;

    if (b->adj == 0u) {
        return (uint8_t)ADJ_EV_NONE;
    }
    b->t_adj = now_ms;                                /* 操作のたびに 30 秒を数え直す(余白の押下も) */
    if (btn == (uint8_t)ADJ_BTN_BACK) {
        bright_adj_leave(b, now_ms);
        return (uint8_t)ADJ_EV_CLOSE;
    }
    if (btn == (uint8_t)ADJ_BTN_OK) {
        b->preview = 1u;
        b->t_prev  = now_ms;
        b->pend    = (uint8_t)BRIGHT_C_PREV;
        b->fast    = 1u;
        return (uint8_t)ADJ_EV_PREVIEW;
    }
    if (btn < (uint8_t)ADJ_BTN_OK) {                  /* 0〜7 = 行の「−」「+」。押した行を選択行にする */
        plus = (btn >= (uint8_t)ADJ_BTN_PLUS0);
        row  = (uint8_t)(btn & 3u);
        v    = b->val[row];
        if (plus) {
            nv = bright_clamp(row, (uint8_t)(v + 5u));
        } else {
            nv = (v >= 5u) ? bright_clamp(row, (uint8_t)(v - 5u)) : v;
        }
        if (nv != v) {
            ev = plus ? (uint8_t)ADJ_EV_PLUS : (uint8_t)ADJ_EV_MINUS;
        } else if (row != b->sel) {
            ev = (uint8_t)ADJ_EV_SELECT;
        } else {
            /* クランプで変わらない */
        }
        b->val[row] = nv;
        b->sel      = row;
    } else if ((btn >= (uint8_t)ADJ_BTN_LABEL0) && (btn < (uint8_t)(ADJ_BTN_LABEL0 + 4))) {   /* 行のラベル: 選ぶだけ */
        row = (uint8_t)(btn - (uint8_t)ADJ_BTN_LABEL0);
        if (row != b->sel) {
            b->sel = row;
            ev = (uint8_t)ADJ_EV_SELECT;
        }
    } else {
        /* 余白・範囲外 */
    }
    if (ev != (uint8_t)ADJ_EV_NONE) {
        b->pend = (uint8_t)BRIGHT_C_ADJ;
        b->fast = 1u;
    }
    return ev;
}

uint8_t bright_adj_next(bright_t *b, uint32_t now_ms)
{
    if (b->adj == 0u) {
        return (uint8_t)ADJ_EV_NONE;
    }
    b->sel   = (uint8_t)((b->sel + 1u) & 3u);
    b->t_adj = now_ms;
    b->pend  = (uint8_t)BRIGHT_C_ADJ;
    b->fast  = 1u;
    return (uint8_t)ADJ_EV_SELECT;
}

void bright_adj_view(const bright_t *b, adj_view_t *out)
{
    uint8_t i;

    for (i = 0u; i < 4u; i++) {
        out->v[i] = b->val[i];
    }
    out->cur     = b->slot;                           /* 0〜3 = 今の時間帯、4 = 未同期 */
    out->sel     = b->sel;
    out->pressed = 255u;
    out->preview = b->preview;
}

const char *bright_adj_ev_name(uint8_t ev)
{
    static const char *const k_ev[9] = { "?", "enter", "close", "timeout", "minus", "plus", "select", "preview", "state" };

    return (ev < 9u) ? k_ev[ev] : "?";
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
