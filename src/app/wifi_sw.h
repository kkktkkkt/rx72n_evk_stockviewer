/* wifi_sw.h - ビルドスイッチ(docs/design.md §7.4)。標準Cのみ(FIT を include しない)。
 * 切り替えは、下の既定値を書き換えるか -D<名前>=<値>。コミットする値は下の既定のまま(APP_WIFI_TEST・APP_STK_PREVIEW・APP_CLK_PREVIEW・APP_STK_FAULT = 0)。
 * wifi_core.c / wx_core.c / wifi_at.c は APP_WIFI_ON(= APP_WIFI_TEST か APP_WX)が 0 の時は中身が消える(リンクに --gc-sections が無いため、消さないと ROM に残る)。 */
#ifndef WIFI_SW_H
#define WIFI_SW_H

/* 1 = ネットワークなしで、8 つの決まった状態(ui_preview.c = docs/design.md §3.12)を 3 秒ごとに LCD へ出す(実機の目視用)。
 * ui_assets.h(生成物)がこのヘッダーを include するので、必ず ui_assets.h より先に定義される。 */
#ifndef APP_STK_PREVIEW
#define APP_STK_PREVIEW      (0)
#endif

/* 1 = ネットワークなしで、株価画面と時計・天気画面を 3 秒ごとに交互に出す(時計・天気は 12 状態 C0〜C11 を順に。毎回パレットが入れ替わる。実機の色化け・ちらつきの目視用 = V-C1・G-C)。
 * 2 = ネットワークなしで、固定の時刻・天気・気温を、本物の切り替え(株価 10 秒 / 時計・天気 5 秒。ui_screen_step)で出す。
 * clk_assets.h(生成物)がこのヘッダーを include するので、必ず clk_assets.h より先に定義される。APP_STK_PREVIEW とは同時に 1 以上にできない。 */
#ifndef APP_CLK_PREVIEW
#define APP_CLK_PREVIEW      (0)
#endif
#if ((APP_CLK_PREVIEW) < 0) || ((APP_CLK_PREVIEW) > 2)
#error "APP_CLK_PREVIEW must be 0..2"
#endif
#if (APP_STK_PREVIEW) && (APP_CLK_PREVIEW)
#error "APP_STK_PREVIEW and APP_CLK_PREVIEW are exclusive"
#endif

/* 1 = Wi-Fi / TLS の検証専用モード(LCD・タッチは動かさない。Phase 0 で使った) */
#ifndef APP_WIFI_TEST
#define APP_WIFI_TEST        (0)
#endif

/* 1 = 製品に株価の取得を組み込む(既定)。0 = ESP32 に触れず、オフライン表示のまま。
 * wifi_secret.h が無い・SCI1 を開けない時は、1 でも OFF(wifi_at.c)。プレビュー(ネットワークなし)の既定は 0 */
#ifndef APP_WX
#if (APP_STK_PREVIEW) || (APP_CLK_PREVIEW)
#define APP_WX               (0)
#else
#define APP_WX               (1)
#endif
#endif
#define APP_WIFI_ON          ((APP_WIFI_TEST) || (APP_WX))
/* 製品(LCD・タッチが動く通常の起動)に取得を組み込む = APP_WX = 1 かつ APP_WIFI_TEST = 0。専用モードが優先 */
#define APP_WX_PRODUCT       ((APP_WX) && !(APP_WIFI_TEST))

/* 1 = 取得の周期の最初に天気(取得 ID 3。Open-Meteo)を含める(docs/design.md §13.6。天気 → 6723.T → ^N225 → ^GSPC の 4 回)。既定 1(Phase 6d。wifi_at.c が天気を扱う)。
 * 0 = 株価 3 銘柄だけ(Phase 5 と同じ。株価だけの予定表の試験用)。 */
#ifndef APP_WX_WEATHER
#define APP_WX_WEATHER       (1)
#endif
#if ((APP_WX_WEATHER) != 0) && ((APP_WX_WEATHER) != 1)
#error "APP_WX_WEATHER must be 0 or 1"
#endif

/* n(1〜3)= 銘柄 n-1 の要求のパスを壊す。4 = 天気の要求のパスを壊す(どれも 404 を返させて err=4 を起こす。失敗の試験用 = 受入 U-6・U-C7)。0 = 壊さない。製品は 0 */
#ifndef APP_STK_FAULT
#define APP_STK_FAULT        (0)
#endif
#if ((APP_STK_FAULT) < 0) || ((APP_STK_FAULT) > 4)
#error "APP_STK_FAULT must be 0..4"
#endif

/* n(1〜9)= 最初の n 回の接続(WIFI_RANGE_CONNECT の join。再接続の 1 周期 = 1 回。join のやり直しは数えない)だけ、下のダミーの SSID・パスワードで
 * AT+CWJAP する(必ず失敗する)。n + 1 回目からは本物。オフライン表示と再接続を実機で試す用(使い方: docs/implementation-notes.md)。0 = 使わない(コードも消える)。製品は 0 */
#ifndef APP_STK_BADAP
#define APP_STK_BADAP        (0)
#endif
#if ((APP_STK_BADAP) < 0) || ((APP_STK_BADAP) > 9)
#error "APP_STK_BADAP must be 0..9"
#endif
#define APP_STK_BADAP_SSID   "stk-badap-no-such-ap"
#define APP_STK_BADAP_PASS   "stk-badap-no-such-pw"

/* 1 = 起動 2 秒後に UART コマンド d と同じ(全部)を 1 回だけ実行する(APP_WIFI_TEST = 1 の試験用) */
#ifndef APP_WIFI_AUTOSTART
#define APP_WIFI_AUTOSTART   (0)
#endif

/* 1 = 時間帯でバックライトの輝度を自動で変える(docs/design.md §15。Phase 8b。朝 70% / 昼 100% / 夕 45% / 夜 5%。HW PWM = GPTW1。bl_pwm.c・bright_core.c)。
 * 0 = 今までと同じ(P67 は lcd_init の GPIO の High のまま。bl_pwm.c・bright_core.c の中身も消える)。
 * 時間帯・値・秒数は bright_core.h(-DAPP_BRIGHT_T_NIGHT= などで変えられる)。時刻が未同期(プレビュー・オフライン起動)の間は昼の値 */
#ifndef APP_BRIGHT
#define APP_BRIGHT           (1)
#endif
#if ((APP_BRIGHT) != 0) && ((APP_BRIGHT) != 1)
#error "APP_BRIGHT must be 0 or 1"
#endif

/* ESP32 の AT 用 UART(SCI1)のボーレート。ESP-AT の既定は 115200 */
#ifndef WIFI_BAUD
#define WIFI_BAUD            (115200u)
#endif

#endif /* WIFI_SW_H */
