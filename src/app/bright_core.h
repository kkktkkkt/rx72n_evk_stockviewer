/* bright_core.h - 時間帯の自動輝度・なめらかな変化・起こし・b の強制(docs/design.md §15。Phase 8b)。標準 C のみ(FIT・platform.h を include しない)。
 * night_core(Phase 7a。夜の完全消灯)を置き換える。APP_BRIGHT = 0 では bright_core.c の中身が消える。
 * 8b は調整画面なし(設定値は既定のまま)。調整画面・長押しは 8c。 */
#ifndef BRIGHT_CORE_H
#define BRIGHT_CORE_H

#include <stdint.h>
#include <stdbool.h>
#include "wifi_sw.h"

/* 時間帯の始まり(分。0 時から)。朝 07:00 / 昼 09:00 / 夕 17:00 / 夜 22:00(夜は日をまたぎ、終わりは T_MORN)。-D で変えられる。
 * 60 の倍数の検査は 8c(調整画面の時間帯の目安の文字)で足す。ここでは昇順だけ見る(窓の試験ビルドで分単位に置くため) */
#ifndef APP_BRIGHT_T_MORN
#define APP_BRIGHT_T_MORN    (420u)
#endif
#ifndef APP_BRIGHT_T_DAY
#define APP_BRIGHT_T_DAY     (540u)
#endif
#ifndef APP_BRIGHT_T_EVE
#define APP_BRIGHT_T_EVE     (1020u)
#endif
#ifndef APP_BRIGHT_T_NIGHT
#define APP_BRIGHT_T_NIGHT   (1320u)
#endif
#if !((APP_BRIGHT_T_MORN) < (APP_BRIGHT_T_DAY) && (APP_BRIGHT_T_DAY) < (APP_BRIGHT_T_EVE) && (APP_BRIGHT_T_EVE) < (APP_BRIGHT_T_NIGHT) && (APP_BRIGHT_T_NIGHT) < 1440)
#error "APP_BRIGHT_T_* must be ascending and < 1440"
#endif

/* 時間帯ごとの既定の輝度(%)。朝・昼・夕は 5〜100、夜は 0〜100、すべて 5 刻み */
#ifndef APP_BRIGHT_V_MORN
#define APP_BRIGHT_V_MORN    (70u)
#endif
#ifndef APP_BRIGHT_V_DAY
#define APP_BRIGHT_V_DAY     (100u)
#endif
#ifndef APP_BRIGHT_V_EVE
#define APP_BRIGHT_V_EVE     (45u)
#endif
#ifndef APP_BRIGHT_V_NIGHT
#define APP_BRIGHT_V_NIGHT   (5u)
#endif

#ifndef APP_BRIGHT_SLEW_MS
#define APP_BRIGHT_SLEW_MS   (200u)      /* なめらかな変化: この間隔ごとに 1% */
#endif
#ifndef APP_BRIGHT_WAKE_MS
#define APP_BRIGHT_WAKE_MS   (30000u)    /* 起こしてから戻り始めるまで */
#endif
#ifndef APP_BRIGHT_WAKE_PCT
#define APP_BRIGHT_WAKE_PCT  (30u)       /* 目標 0% のとき、タッチで点ける明るさ */
#endif
#define BRIGHT_REL_N         (3u)        /* 起こした押下の「離し」の確定 = 押下なしの標本が連続 3 つ(ui_logic の UI_TAP_UP_N と同じ) */
#define BRIGHT_MIN_PCT       (5u)        /* 0 以外の最小(1〜4% は使わない) */

typedef enum { BR_SLOT_MORN = 0, BR_SLOT_DAY, BR_SLOT_EVE, BR_SLOT_NIGHT, BR_SLOT_NONE } bright_slot_t;   /* NONE = 時刻が未同期 */
typedef enum { BRIGHT_C_BOOT = 0, BRIGHT_C_SLOT, BRIGHT_C_TOUCH, BRIGHT_C_TIMEOUT, BRIGHT_C_UART, BRIGHT_C_STATE,
               BRIGHT_C_ADJ, BRIGHT_C_PREV, BRIGHT_C_REACH } bright_cause_t;                               /* ADJ・PREV は 8c で使う */

/* bright_update の戻り値のビット */
#define BR_CHG_TARGET        (0x01u)     /* 目標が変わった、または b を受けた([bl] を出す。cause は b->cause) */
#define BR_CHG_CUR           (0x02u)     /* cur が変わった(lcd_bl_set を呼ぶ) */
#define BR_CHG_REACH         (0x04u)     /* なめらかな変化が終わった([bl] cause=reach) */

typedef struct {
    uint8_t  val[4];     /* 時間帯ごとの設定値(%)。朝・昼・夕 = 5〜100、夜 = 0〜100 */
    uint8_t  cur;        /* 実際に出している明るさ(%)。0 か 5〜100(変化の途中は 1 刻み) */
    uint8_t  target;     /* 目標(%) */
    uint8_t  base;       /* 起こしを除いた目標(強制 or 時間帯の値)。0 のときだけ起こす */
    uint8_t  cause;      /* 最後に target が変わった原因(bright_cause_t) */
    uint8_t  slot;       /* 直近の bright_update の時間帯(bright_slot_t) */
    uint8_t  force;      /* b の強制: 0 自動 / 1〜5 = 0・5・20・50・100% */
    uint8_t  pend;       /* 次の bright_update で target が変わったときの cause(0xFF = なし。即時にする原因: TOUCH・UART) */
    uint8_t  ramp;       /* なめらかな変化の最中 = 1 */
    uint8_t  awake;      /* タッチで起こしている間 1 */
    uint8_t  swallow;    /* 起こした押下の指が離れるまで 1 */
    uint8_t  rel_cnt;    /* swallow 中の、押下なしの標本の連続数 */
    uint32_t t_wake;     /* 最後の押下の now_ms */
    uint32_t t_slew;     /* なめらかな変化の最後の 1 段の now_ms */
} bright_t;

/* GPTW1 の設定値(PWM の計算結果) */
typedef struct {
    uint32_t period_ticks;       /* 1 周期の PCLKA カウント数 */
    uint32_t gtpr;               /* GTPR(= period - 1) */
    uint32_t gtccrb;             /* GTCCRB / GTCCRE */
    uint8_t  obdty;              /* GTUDDTYC.OBDTY: 0 = コンペアマッチ / 2 = 0% 固定 / 3 = 100% 固定 */
    uint32_t actual_freq_hz;
    uint16_t actual_permille;    /* 0〜1000 */
} bright_pwm_t;

/* clock_min が 0〜1439 でなければ BR_SLOT_NONE。境界の分ちょうどは新しい時間帯(07:00 = 朝、09:00 = 昼、17:00 = 夕、22:00 = 夜) */
uint8_t bright_slot(uint16_t clock_min);

/* 設定値の丸め: 最も近い 5 の倍数へ(2 → 0、3 → 5)。朝・昼・夕は 5〜100、夜は 0〜100 */
uint8_t bright_clamp(uint8_t slot, uint8_t pct);

void    bright_init(bright_t *b);                                   /* val = 既定値、cur = target = 100(点灯のまま)、cause = boot */

/* 10ms ごと。clock_min は 1440 以上 = 未同期(昼の値)。戻り値は BR_CHG_* のビット */
uint8_t bright_update(bright_t *b, uint32_t now_ms, uint16_t clock_min);

/* タッチの標本ごと(標本なしの周期は呼ばない)。true = ui_update へ渡す / false = 渡さない(起こした押下。離れるまで)。
 * 離れた = 押下なしの標本が連続 BRIGHT_REL_N 個(1〜2 個では続ける)。起こすのは base = 0 のときだけ */
bool    bright_filter(bright_t *b, bool pressed, uint32_t now_ms);

void    bright_force_next(bright_t *b);                             /* UART b: 自動 → 0 → 5 → 20 → 50 → 100 → 自動 */

/* PCLKA と周波数・デューティから GPTW1 の設定値を計算。NULL・pclka_hz = 0・freq_hz = 0 は false */
bool    bright_calc_pwm(uint32_t pclka_hz, uint32_t freq_hz, uint8_t duty_pct, bright_pwm_t *out);

const char *bright_mode_name(uint8_t pct);                          /* 0 = "off"、100 = "on"、それ以外 "dim" */
const char *bright_cause_name(uint8_t cause);
const char *bright_slot_name(uint8_t slot);                         /* "morn" "day" "eve" "night" "none" */

#endif /* BRIGHT_CORE_H */
