/* bl_pwm.h - バックライト(P67 = ISL97634 の PWM/EN)の HW PWM ドライバ(docs/design.md §15.2。Phase 8b)。ハード依存。
 * GPTW1 の GTIOC1B を P67 に出す(MPC.P67PFS = 0x1E)。20kHz 固定。SC の変更・割り込みなし。移植元: rx72n_lcd_lighting の bl_pwm.c(実機確認済み)。
 * APP_BRIGHT = 0 では bl_pwm.c の中身が消える。 */
#ifndef BL_PWM_H
#define BL_PWM_H

#include <stdint.h>
#include <stdbool.h>
#include "app_logfmt.h"

/* 初回: GPTW1 を設定して開始し、P67 を GTIOC1B に切り替える(lcd_init の成功の後に 1 回だけ。点灯のまま引き継ぐため duty_pct = 100)。
 * 計算の失敗は P67 を GPIO の High(点灯)に戻して APP_ERR_LCD_BL を記録し、false */
bool bl_start(uint8_t duty_pct);

/* bl_start の後。GTCCRE と OBDTY だけを書く(次の周期の境界で反映)。0 か 5〜100 にそろえる(1〜4 → 5、101 以上 → 100)。
 * bl_start が済んでいなければ false。計算の失敗は bl_start と同じ */
bool bl_set_duty(uint8_t duty_pct);

/* [hw] 用: P67 と GPTW1 のレジスタの値。GPTW が止まっている(MSTPA7 = 1)ときの GPTW1 の値は 0 */
void bl_read_hw_status(applog_hw_t *hw);

#endif /* BL_PWM_H */
