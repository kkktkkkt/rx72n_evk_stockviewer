# 実装メモ(コーディング担当)

最終更新: 2026-11-27。状態: **Phase 0(TLS の実機検証用の最小の変更)・Phase 1(表示)・Phase 2(数値と解析)・Phase 3(取得と予定表)・Phase 4(結合)を実装済み。Phase 5(実機の試験)は未着手。** 実機ではビルドも実行もしていない(ホスト試験と、RX 用 GCC での単体のコンパイルだけ)。

## Phase 4(結合): 実装したこと

| ファイル | 内容 |
|---|---|
| `src/app/app_main.c` | `stk_ui()` の値を `ui_set_view` → `ui_render` へ(10ms ごと。変わった時だけ裏面に描いて入れ替え)。`view_from_wx`・`ui_wx_t`・`wx_ui` の暫定の経路を削除。`APP_CLUT8_TEST` の分岐を削除。タップ = `[ev] btn=tap src=<touch\|uart>`(`applog_fmt_ev_tap`)+ `wx_request(src)`。`APP_STK_PREVIEW` は今までどおり(取得より優先)。`APP_WX = 0` は `ui_init` の値(起動中・オフライン)のまま |
| `src/app/wifi_sw.h` | **`APP_WX` の既定を 1**(ただし `APP_STK_PREVIEW = 1` のときの既定は 0 = ネットワークなし。明示すれば上書きできる)。`APP_STK_FAULT`(0〜3。範囲外は `#error`)を追加。`clut8_sw.h` の include と `APP_CLUT8_TEST` の #error を削除。`wifi_secret.h` が無い・SCI1 を開けないときの OFF は `wifi_at.c` のまま(変更なし) |
| `src/app/wx_core.c` | `APP_STK_FAULT = n`(1〜3): 銘柄 n−1 の要求だけ、銘柄コードの後ろに `ZZ`(存在しない銘柄 → Yahoo の 404 を期待。**実機・Yahoo では未確認**)。0 のとき要求は今までと同じ(144 / 145 / 145)。`wx_fmt_ok` の `snprintf` を 2 回に分けた(下) |
| `src/app/wifi_at.h/.c` | `wx_ui` を削除(`ui_logic.h` の include も不要に) |
| `src/app/ui_logic.h` | `ui_wx_t`・`UI_NET_*` を削除(`ui_logic.c` は 104 行。§6.2 のとおり、タップ検出と表示キーだけ) |
| `src/app/app_logfmt.h/.c` | `applog_fmt_ev_tap`(`[ev] btn=tap src=<src>`)を追加。旧 UI の `applog_fmt_ev` `_ev_scr` `_ev_btn` `_ev_set` `_ev_done` `_ev_demo`・`applog_fmt_ui`・`applog_ui_t` を削除。`APPLOG_CMD_PLUS` `_MINUS`(`+` `-`)を削除(無視する文字になる)。**`[help]` を `s=state x=update ?=help` に変更**(製品では `n p d + -` が効かないため) |
| `src/app/nav_logic.h` | `nav_sample_t` と `NAV_SAMPLE_MS` だけ。`nav_logic.c` を削除 |
| `src/app/lcd_panel.c`、`board_pins.h` | `APP_CLUT8_TEST` の分岐・`clut8_sw.h` の include を削除 |
| 削除 | `src/app/clut8_pat.c/.h`・`clut8_test.c/.h`・`clut8_sw.h`・`nav_logic.c`、`tools/gen_ui_assets.py`・`fb2png.py`・`wx_compare_p2b.py`・`wx_mock.py`・`clut8_ref.c`、`tools/assets/bath/`(旧 UI の生成物・プレビュー)、`tests/host/test_nav.c`・`test_nav_step.c`・`test_clut8_cfg.c`・`test_clut8_pat.c`・`judge_ut1.py` |
| 試験 | `test_ui_tap.c`(H-12。S2)、`test_app_main.c`(結合。S34。5 通りのビルド)、`test_stk_fault.c`(S35)、S36(変異試験 4 件)、S37(旧 UI の残骸なし)。`test_logfmt.c`・`test_touch_decode.c`・`test_wifi_at.c`・`run.sh` を更新(S18 = CLUT8 を削除、S7 に H-13 のスイッチの組み合わせを追加) |

### スタック警告(`wx_fmt_ok`)

`wx_core.c` の `wx_fmt_ok`(`-Wstack-usage=100` に対して 116 バイト)は、15 個の引数を 1 回の `snprintf` に渡していたため(RX は 5 個目以降の引数をスタックに積む)。**2 回の `snprintf` に分けて 88 バイトにした。** RX 用 GCC 14.2(`HardwareDebug` と同じ `-Og -misa=v3 -mlittle-endian-data -std=gnu99 -Wstack-usage=100`)で `src/app/*.c` の全部を、既定 / `APP_WX=0` / `APP_STK_PREVIEW=1` / `APP_WIFI_TEST=1` / `APP_STK_FAULT=2` の 5 通りで 1 ファイルずつ `-c` でコンパイルして確かめた(警告 0、最大は `wx_fmt_ok` と `gfx_a8` の 88)。ヘッドレスビルド(リンク・ROM / RAM のサイズ)は行っていない。

### 設計から外れた点・判断が要る点

1. **`APP_STK_PREVIEW = 1` のときの `APP_WX` の既定は 0**(設計 §7.4 は `APP_WX` の既定 1、プレビューは「ネットワークなし」。既定 1 のままだとプレビューのビルドが Wi-Fi に接続してしまうため)。`-DAPP_WX=1` で明示すれば両方動く(S7 で確認)。
2. **`[help]` の文面を変えた**(設計 §7.3 は `x` `s` `?` だけとしているが、`[help]` の文面は規定なし)。
3. **`n` `p` `d` は `applog_cmd_parse` に残した**(専用モード `APP_WIFI_TEST` の `wifi_at.c` が使うため)。製品の `app_main.c` は `x` `s` `?` だけ処理し、ほかは無視する(試験 S34)。`+` `-` だけを削除した。
4. **`APP_STK_FAULT` の壊し方**: 銘柄コードの後ろに `ZZ`(`%5EN225ZZ` など)。Yahoo が 404 を返すかは未確認(U-6 の最初に見る)。返さなければ、`wx_build_request_t` の 1 行を直す。
5. **`tools/img2c.py`・`tools/prepare_slide.py` とその試験(S5)は残した**(旧ギャラリー用だが、設計 §7.1 の削除の一覧に無く、旧 UI 専用とは言い切れない。不要なら削除)。`tools/c8png.py` は `png` `cmp` `cmpface` `sheet` で使うので残した。`tools/gdb/` の旧 UI 用スクリプト(`mi-demo-fb*` `mi-press-fb*` `mi-slide-fb-c8` ほか)は、デバッグ担当の持ち物として触っていない(`fb2png.py` を参照するコメントが残る)。`tests/host/last-run.log` は旧 UI 時代の古い実行ログ(`run.sh` は書かない)。
6. 製品で押下中の 2 点目(押下確定後に 2 点目が触れた場合)は、`ui_update` が無視せず、そのままタップとして扱う(設計 §6.1 は押下の開始時の 2 点以上だけを無視と読んだ)。変更していない。

### Phase 5 に残したこと

- **`HardwareDebug` のビルド生成物(`subdir.mk` など)が、削除したファイル(`clut8_*.c` `nav_logic.c`)を参照したまま**。ビルドの前に e² studio / ヘッドレスのプロジェクト更新(refresh)で makefile を作り直す(ビルド担当)。`stk_core.c` `wx_core.c` などの追加分も同じ。
- RX 用 GCC のリンク・ROM / RAM(P-1〜P-4)。実機の U-1〜U-10・G-1・G-2・V-1〜V-4。`APP_STK_FAULT = 2` の U-6(404 になること)。`[help]` の文面変更に合わせた判定スクリプト(あれば)。


## Phase 0: 変更したファイル(`docs/design.md` §5.5.2 の 0-1〜0-6)

| ファイル | 変更 |
|---|---|
| `src/app/wx_core.h` / `.c` | `WX_BUF_SIZE` 1536 → 3072(0-3)。`wx_target_t`(`METEO` 既定 / `YAHOO_TCP` / `YAHOO_SSL` / `GOOGLE_SSL` / `YAHOO_SSL_NOAUTH`)、`wx_build_cipstart`、`wx_target_ssl` を追加。`wx_build_request(buf, size, target, sym)` に変更(0-2)。`wx_result_t` に `len`。`wx_fmt_fail` に `len=<n>` を追加し、`err` を 1〜9 に(0-5)。`WX_RANGE_STR` `WX_UA` を追加 |
| `src/app/wifi_core.h` / `.c` | `AT+CIPSTART` を実行時に組み立て(0-1)。`wifi_core_set_target`。SSL の `wx_tcp` は 20,000ms、`wx_recv` は 15,000ms。取得中の `ready` で `err=9`(0-4)。応答が溢れても `http` と `Date:` は拾う(`err=7` のまま)。新しい step `wx_sslconf`(`z` のときだけ。`AT+CIPSSLCCONF=0,0,0`、`OK` でも `ERROR` でも先へ) |
| `src/app/wifi_at.c` | 専用モードの UART コマンド `t` `y` `g` `z`(0-6)。`x` は最後に選んだ対象でもう一度(何も選んでいなければ今までどおり天気) |
| `tests/host/test_wifi_core.c` `test_wx_core.c` `test_wifi_at.c` `test_wx_indep.c` | 新しい関数の試験を追加(P0-1〜P0-7、P0-A〜P0-C、F6)。呼び出しの更新(`wx_build_request`)、バッファ 3072・`WIFI_STEP_END` = 21・`wx_recv` 15 秒への追従 |

0-7(`tools/job-runner.ps1` の `tx` 許可リストに `t` `y` `g` `z`)は **デバッグ担当の作業**。まだ。

## 既定のビルドへの影響

(Phase 0 当時の記述。**Phase 4 で `APP_WX` の既定は 1 になった**。「消える」のは `APP_WX = 0` かつ `APP_WIFI_TEST = 0` のとき。)

`APP_WIFI_TEST = 0` かつ `APP_WX = 0`(既定)では、`wifi_core.c` `wx_core.c` `wifi_at.c` は中身が消える。**ROM・RAM・動作の差は 0**(ホスト試験 S22・S23 が「シンボルが残らない」を確認)。`wifi_sw.h`・`app_main.c` は変えていない。

`APP_WX = 1`(天気の製品版。既定は 0)では、`.bss` が +1,536 バイト(バッファ)、天気の `[wx] res=fail` に `len=` が付く。

## Phase 0 用のビルドに切り替える方法

ヘッドレスビルドに `-D` を渡す口が無いので、`src/app/wifi_sw.h` の既定値を書き換える(複製元の運用と同じ。**ビルドの後に必ず 0 へ戻す。コミットする値は 0**)。

| マクロ | 既定 | Phase 0 |
|---|---|---|
| `APP_WIFI_TEST` | `(0)` | `(1)`(LCD・タッチは動かさない。Wi-Fi の専用ループ) |
| `APP_WIFI_AUTOSTART` | `(0)` | `(1)`(起動 2 秒後に `d` を 1 回) |

`APP_WX` は 0 のまま。`wifi_secret.h` が要る(開かない)。

## 専用モードの UART コマンド(Phase 0)

| 文字 | 対象 | 備考 |
|---|---|---|
| `d` `n` `p` | 接続の試験 | 今までどおり |
| `t` | Yahoo 平文(TCP 80)。要求は ^N225 | 対照 1。期待 `http=301` |
| `y` | Yahoo SSL(443)。同じ要求 | 本番。期待 `http=200` かつ `len` 1,700〜2,100 |
| `g` | Google SSL(443)、`GET /` | 対照 2。`len` は 3,072 で頭打ち(`err=7` でもよい) |
| `z` | `y` の前に `AT+CIPSSLCCONF=0,0,0` | `y` が失敗したときだけ。**設定は ESP32 の NVS に残る**(認証なしだけ。秘密ではない) |
| `x` | 最後に選んだ対象でもう一度 | 何も選んでいなければ天気 |
| `s` `?` | 状態・ヘルプ | 今までどおり。ヘルプの文面は変えていない |

実行中(`d` の最中や取得中)の `t` `y` `g` `z` `x` は無視。

## ログ

`[wx] res=fail src=<src> err=<1..9> http=<n> ms=<n> len=<n>`。`err=9` = 取得中に `ready`(ESP32 が再起動)。`len` = バッファに溜めたバイト数(最大 3,072。本文は出さない)。`[wifi] step=wx_sslconf ...` が `z` のときだけ出る。

## Phase 3(取得と予定表): 実装したこと

| ファイル | 内容 |
|---|---|
| `src/app/wx_core.h/.c` | 天気を全部削除(`wx_parse_weather`・`wx_kind_*`・`WX_KIND_*`・`wx_view_t`・`WX_REQ_LEN`・`wx_result_t` の `wmo` `kind` `temp_x10` `obs`)。`wx_build_request(buf, size, sym)`(製品。Yahoo の SSL。144 / 145 / 145)と `wx_build_request_t(buf, size, target, sym)`。`wx_target_t` は `YAHOO_SSL`(= 0。製品)と、`APP_WIFI_TEST` の `YAHOO_TCP` `GOOGLE_SSL` `YAHOO_SSL_NOAUTH`。`WX_SRC_RETRY` を追加。ログ行を `[stk]` に(`wx_fmt_ok` / `fail` / `cycle` / `req` / `net` / `sym`。§7.5)。予定表 `wx_sched_*` を 3 銘柄に(下) |
| `src/app/wifi_core.h/.c` | `wifi_core_set_symbol`(銘柄ごとに `WIFI_RANGE_WX` を 1 回)。結果に `sym`。`wx_parse_http` に切り替え(溢れた応答は `err=7`)。`quiet` は `res=start` に加えて **`res=ok` も出さない**(失敗・時間切れ・skip・`result=` は出す)。`z` の step は製品の範囲に入れない(`MASK_WX_SSLCONF` は `APP_WIFI_TEST` のみ。step 番号は変えない) |
| `src/app/wifi_at.c/.h` | 銘柄ごとの最後の成功(`stk_slot_t s_slot[3]`)と更新時刻を保持。`wx_report`(成功時に `stk_calc`・`stk_market` で記録)、`[stk] res=` / `cycle=` / `net=`(`net` / `busy` が変わった時)/ `sym=` ×3(`s` の時)。**`stk_ui(stk_view_t *, now_ms)`**(= `stk_view_make`)を追加。専用モードは `t y g z x`(銘柄は ^N225)のまま `[stk]` を出す |
| `src/app/stk_core.h/.c` | `stk_slot_t`、`stk_view_make`(設計 §7.1 の組み立て)、`STK_STALE_S` = 1,800 |
| `tests/host/` | `test_wx_core.c`(要求・書式 R-STK-*・予定表 H-6 を作り直し)、`test_wifi_core.c`(応答を Yahoo ふうに。銘柄・err=9・タイムアウト・CLOSED の途切れ・quiet。専用モードと製品の 2 通りで実行)、`test_wifi_at.c`(偽の ESP32 が銘柄ごとの応答。製品の 3 銘柄の周期・失敗分のやり直し・全部失敗の再接続)、`test_wx_indep.c`(予定表の乱数走行を 3 銘柄用のモデルに)、`test_stk_core.c`(`stk_view_make`)、`tests/stubs/fake_sci.h`(受信バッファを読み切ったら先頭に戻す。長い走行用)、`run.sh`(S22・S24 を 2 通りに、S33 = 変異試験を追加) |

### 予定表の決め(設計 §5.7 を実装した形)

- 1 周期 = 銘柄 0 → 1 → 2 を `wx_sched_poll` が 1 つずつ `WX_ACT_FETCH`(`wx_sched_sym` で銘柄)で返し、`wx_sched_done` を銘柄ごとに受ける。周期の開始 = 最初の銘柄の `poll`。定期 = 開始から 600,000ms、更新要求の最小間隔 5,000ms も開始から。
- 失敗した銘柄だけを 20 秒後(`WX_RETRY_MS`)に `src=retry` で、周期あたり最大 2 回(`WX_RETRY_MAX`)。やり直しの間も `net` は `on`。周期の記録(`wx_sched_cycle`: `n` `ok` `fail` `ms`)は、やり直しまで含めた周期の終わりに 1 回(`[stk] cycle=`)。
- 429: 周期を打ち切り(取っていない銘柄は失敗扱い)、300 秒後に周期を最初から(`src=timer`)。待ちの間の更新要求は `req=ignored`。
- 全部失敗: やり直しの後も 3 銘柄とも失敗**で、すべて応答なし(`http=0`)** なら、`net=err` にして接続からやり直す(接続の失敗は 60 → 120 → 300 秒。待ち中の更新要求は直ちに再接続)。応答がある失敗(403・404 など)が混じる時は再接続せず、次の定期の周期まで待つ(10 分の間隔を守るため)。
- `net`: 接続の試行中は、失敗の後(`err`)ならそのまま `err`(オフライン表示を `conn` にちらつかせない)。起動直後だけ `conn`。

### 設計から外れた点・判断が要る点(設計役の確認が要る)

1. **全部失敗の再接続の条件**: 設計 §5.7 は「3 銘柄すべてが失敗(`err` 1〜3 または 9)」。`wx_sched_done` が受けるのは `ok` と `http` だけなので、「すべて `http=0`」で近似した(上のとおり。`err=3` でも状態行が読めていれば `http≠0` で、再接続しない)。
2. **`quiet` が `res=ok` も止める**: 設計 §5.9 のとおりに、接続の step も含めて全部。設計 §8.3 U-1 の「`[wifi]` の `join` ok」は見えなくなる(`[wifi] result=pass` と `[stk] net=` で代える)。
3. **接続の失敗の `[stk] res=fail`**: `err=8` の行の `sym` は 0(銘柄がない。R-STK-FAIL が `sym=[0-2]` のため)。
4. **更新要求の返値**: 失敗分のやり直しの待ち = `req=busy`、429 の待ち = `req=ignored`(設計に規定なし)。
5. **`wx_ui` と `ui_wx_t` を残した**(`net` `busy` `clock_min` `upd_min` だけ。`app_main.c` が使うため。Phase 4 で `app_main` が `stk_ui` に切り替えたら、`ui_logic.h` の `ui_wx_t` と一緒に消す)。`app_main.c` / `ui_logic.*` / `wifi_sw.h` は変えていない。
6. `stk_view_make` を `stk_core` に置いた(設計 §7.1)。`row.stale` / `stale_all` は「1,800 秒以上」(以前の `>` ではなく設計の「以上」)。

### Phase 4 に残したこと(→ 上の「Phase 4(結合)」で実装済み)

`app_main.c` の `stk_ui` への切り替え、`[ev] btn=tap src=...`、`APP_STK_FAULT`、`APP_WX = 1` の既定、`ui_logic` の縮小、旧 UI のファイルの削除。`docs/design-uart.md` §13(`[wx]`)は旧のまま(設計 §7.5 が優先)。

### 確かめていないこと

RX 用 GCC でのビルド(`-Wstack-usage=100` を含む)。S12(ASan / UBSan)は libasan が無く SKIP。実機での実行(ESP32 の再起動後の再接続・SSL の分割受信の粒度など)。

## Phase 2(数値と解析): 実装したこと

| ファイル | 内容 |
|---|---|
| `src/app/stk_core.h/.c`(新規。標準 C。float なし) | `stk_calc`(×100 の整数 → 前日比・騰落率(0.01% 単位。四捨五入は絶対値の 0.5 を遠い方へ。int64 の割り算 1 か所)・`dir`)、`stk_fmt_price` / `stk_fmt_pct` / `stk_fmt_amt`(カンマ区切り・小数 2 桁・▲ ▼ − の記号 `\x01` `\x02` `\x03`)、`stk_row_kind`、`stk_market`(取引中 / 終値 / 不明。§5.4)。型と定数(`stk_view_t` など)は Phase 1 のまま |
| `src/app/ui_render.c` | 暫定の `fmt_*` を削除し、`stk_fmt_*` を呼ぶ。**描画は 1 画素も変わらない**(`test_ui_stock` の 24 状態の CRC と、C / Python の 0 バイト差が合格) |
| `src/app/wx_core.h/.c` | `wx_parse_http` を Yahoo の chart API(`range=2d`)用に書き換え(§5.2。価格・前日の終値・`mtime`・`rs`・`re`・currency・HTTP の状態・`Date:` を整数で。本文は結果に残さない)。`wx_result_t` に `sym`・`has_bar_prev`・`cur`(`wx_cur_t`)・`price_x100`・`prev_x100`・`mtime`・`rs`・`re` を追加。旧 `wx_parse_http` は **`wx_parse_weather`** に改名して残した(下の「設計から外れた点」の 1) |
| `src/app/wifi_core.c` | 呼び出し 2 行だけ `wx_parse_weather` に変更(動作は今までどおり。Phase 3 で `wx_parse_http` へ切り替える) |
| `tests/host/test_stk_core.c`、`test_wx_stock.c`(新規)、`run.sh`(S29・S30、既存の link 行に `stk_core.c`) | H-1・H-2・H-5(S29)、H-3・H-4(S30) |
| `tests/host/data/yahoo_{6723T,N225,GSPC}_{2d,1d}.http`(新規。6 つ) | 2026-11-27 13:03〜13:05 JST に PC から `curl --http1.0`(`User-Agent: rx72n-stockview/1`)で取った実応答。状態行・`date`・`content-type`・本文だけ(それ以外のヘッダーは捨てた)。S30 がヘッダーの内容を検査する |
| `test_wx_core.c`、`test_wx_indep.c` | 天気の解析の試験は `wx_parse_weather` の呼び出しに名前だけ変更 |

### 公開関数(stk_core.h)

| 関数 | 内容 |
|---|---|
| `bool stk_calc(price_x100, prev_x100, stk_calc_t *out)` | 価格・前日の終値は 1〜99,999,999。`|pct_bp| ≦ 99,999`。外れたら false で `out` は 0・`STK_FLAT` |
| `size_t stk_fmt_price(buf, size, price_x100, uint8_t kind)` | 円は整数円(0.5 円は切り上げ)、指数は小数 2 桁 |
| `size_t stk_fmt_pct(buf, size, pct_bp, uint8_t dir)` | `+2.31%`、`\x03` + `0.25%`、変化なしは `0.00%`。符号は `dir` で決める |
| `size_t stk_fmt_amt(buf, size, diff_x100, uint8_t kind)` | `\x01` / `\x02` + 数字。0 は矢印なしの `0` / `0.00` |
| `uint8_t stk_row_kind(uint8_t row)` | 行 0 = `STK_KIND_YEN`、それ以外 = `STK_KIND_INDEX` |
| `uint8_t stk_market(const stk_sym_t *sym, bool synced, now_jst, mtime, rs, re)` | 未同期 = `STK_MKT_NONE`。32bit の差で比べる(下の「Phase 2 の修正」の規則) |

整形の失敗(範囲外・size 不足・kind / dir が不正)は 0 を返して `buf[0] = '\0'`。

### 設計から外れた点・設計に無い判断(設計役の確認が要る)

1. **旧天気の解析を `wx_parse_weather` として残した**。設計 §5.9 は `wx_result_t` の天気の項目と天気の解析を削除するが、`wifi_core.c` の `wx_publish`・`wifi_at.c`・`wx_fmt_ok`・`wx_fmt_state` と、それらの試験(`test_wifi_core.c`・`test_wifi_at.c`)がまだ天気の結果を使うため、Phase 3 の前に消すと既存の試験と `APP_WX = 1`(天気の製品版)が壊れる。**Phase 3 で `wifi_core` を `wx_parse_http` に切り替えるときに、`wx_parse_weather`・`wmo` `kind` `temp_x10` `obs`・`WX_KIND_*`・`wx_fmt_ok` の天気項目を削除する**。
2. **`stk_market` の引数に `synced` を足した**(設計 §5.4・H-5 の「時計が未同期 → NONE」を表す手段が無かったため)。now_jst はソフト時計の JST の通算秒。
3. **`stk_fmt_pct` / `stk_fmt_amt` の `dir`・`kind` は `uint8_t`**(設計 §4.3 は `int8_t`。`-Wconversion` で警告になるため)。`stk_fmt_amt` は `dir` を取らず、`diff_x100` の符号から ▲ ▼ を決める(設計どおり)。
4. **`STK_FRESH_S`(7,200 に改訂)を `stk_core.h` に置いた**(設計 §5.9 は `WX_FRESH_S` を `wx_core.h` に追加するとしているが、`stk_core` が `wx_core` に依存しないようにするため)。`WX_FRESH_S` は作っていない。
5. **`wx_parse_http` が `stk_core.c` の `stk_calc` を呼ぶ**(段 7 の範囲検査を 1 か所にするため)。`wx_core.c` を link する試験は `stk_core.c` も link する(`run.sh` を直した)。RX 側は e² studio が `src/app/*.c` を拾うので、**新しい `stk_core.c` を `HardwareDebug` の makefile へ反映するため、プロジェクトの更新(refresh)が要る**(ビルド担当)。
6. **`currency` は必須にしない**(設計 §5.2 の段 4 のキー一覧に無いため)。無い・3 文字でない = `WX_CUR_NONE`、成功のまま。`cur` は今は表示に使わない(Phase 3 以降で銘柄の種類との照合に使える)。
7. **close 配列は最大 5 要素ではなく、`]` までの全要素を読んで「最後から 2 番目」を取る**(設計は「最大 5 要素まで」)。`]` が無い(途切れ)・読めない要素・末尾のカンマは「直前の足なし」(= `chartPreviousClose`)。バッファ 3,072 の範囲に収まるので、作業量は変わらない。
8. **同じキーが 2 回あれば最初の出現を使う**(設計に規定なし。`meta` は本文の先頭にある)。`regularMarketPrice`・`chartPreviousClose`・`regularMarketTime`・`regular` の `start` `end` は**どれか 1 つ欠けても `err = 5`**(直前の足があっても `chartPreviousClose` が無ければ失敗。設計 §5.2 段 4 のとおり)。
9. **直前の足が範囲外(0 など)のときは `err = 6`**(`chartPreviousClose` へ倒さない。設計 §5.2 段 5〜7 のとおり)。
10. §5.2 段 8(バッファ超過 = 常に err 7)は Phase 3 の wifi_core の仕事として手を付けていない(wifi_core は今も旧の天気の解析を呼び、溢れたら err 7 にする)。wx_parse_http 単独では、全長より短い応答はどの長さでも成功にならない(下の「Phase 2 の修正」)。

### 実応答から分かったこと(設計 §2.1 の F10 との差)

- 2026-11-27 13:03 JST の取得では、**`^N225` の `range=2d` も足が 2 本**(設計 F10 では 1 本)。ただし `1d` では 1 本なので、`has_bar_prev = 0` の経路は 1d の 3 応答で試験している。
- **`^GSPC` の `range=2d`**: `chartPreviousClose` = 7,237.17 だが、直前の足 = 7,201.09(`fulldayChange` −18.31 と一致)。設計 §5.3 の (b) を実応答で確認した(前日比 −25 = −0.25%、Yahoo の −0.254% と一致)。`1d` の `chartPreviousClose` は 7,201.09。
- 日本株・日経平均の `regularMarketTime` は `Date:` より 約 15 分(901〜902 秒)前 → `stk_market` は「取引中」(取引時間帯の中で、遅れ ≦ 7,200)。

### 確かめていないこと

- RX 用 GCC でのビルド(`-Wstack-usage=100` を含む)。ホストの `-fstack-usage` は `wx_parse_http` が x86 で 176 バイト(旧 `wx_parse_http` = 今の `wx_parse_weather` は 144)。RX の値は別なので、ビルド担当の結果を見る。
- S12(ASan / UBSan)はこの環境では libasan が無く SKIP。代わりに `test_wx_stock` が禁止ページ(あらゆる長さに切る + 変異ファズ 60,000 回)で範囲外の読み出しを検出する。S12 の対象には `test_stk_core`・`test_wx_stock` も足してある(libasan のある環境で実行される)。
- 実機での実行(Phase 5)。

## Phase 2 の修正(テスト担当 S32 の指摘 → 設計の改訂 → 実装を合わせた)

| 変更 | 内容 |
|---|---|
| `wx_parse_http`(§5.2 段 3・3b) | 空行(CRLF CRLF)が無ければ `err = 3`。本文の最初の空白でない文字が `{` でなければ `err = 5`。`stk_json_complete`(入れ子の深さが 0 に戻り、その後が空白だけ)が偽なら `err = 3`。**どの長さで切れた応答も成功にならない**(全長だけが成功)。`close` が 1 本で閉じている応答は成功(`has_bar_prev = 0`)。LF だけの応答は空行なしで `err = 3`(以前は成功にしていた)。`stk_json_complete` は `wx_core.h` に公開(ホスト試験のため) |
| `stk_calc` / `stk_fmt_pct` / `stk_fmt_amt`(§4.2・§4.3) | `dir` は丸めた `pct_bp` の符号(0 → `STK_FLAT`)。`stk_fmt_pct(buf, size, pct_bp)`(`dir` 引数を廃止。0 は `0.00%`)、`stk_fmt_amt(buf, size, diff, kind, dir)`(矢印は `dir` が上昇・下落で丸めた金額 ≠ 0 のときだけ。変化なしでも金額はそのまま、例: `0.50`)。`ui_row_dir` も `pct_bp` の符号 |
| `stk_market`(§5.4) | `stk_market(const stk_sym_t *sym, bool synced, now_jst, mtime, rs, re)`。取引時間帯の中で、昼休み(`stk_sym_t.lunch_s / lunch_e`。6723.T と ^N225 = 11:30〜12:30、^GSPC = なし)でなく、`data_ok`(`mtime ≧ rs` かつ遅れ ≦ 7,200 秒)または `open_grace`(`mtime < rs` かつ `now − rs ≦ 1,800`)なら取引中。`stk_sym(row)` の銘柄表を追加。定数 `STK_FRESH_S` = 7200、`STK_OPEN_GRACE_S` = 1800(`wx_core.h` に `WX_FRESH_S` `WX_OPEN_GRACE_S` として別名) |
| `ui_render.c` | `fmt_hhmm`: 1440〜65534 も `--:--`(`clock_min` / `upd_min`) |
| `tools/gen_stock_assets.py` | `row_dir` = `bp` の符号、`fmt_pct(bp)`、`fmt_amt(diff, dir, yen)`、`hhmm` を C と同じ規則に(S0〜S7 のプレビュー PNG は変わらない。S28 合格)。`diff ≠ 0`・`bp = 0` と `bp ≠ 0` で円の金額 0 の状態を作って C(`fb_hostrender`)と Python の出力を比べ、0 バイト差を確認した(一時の状態ファイル。リポジトリには入れていない) |
| 試験 | `test_stk_core.c`・`test_wx_stock.c`・`test_ui_stock.c`・`test_stk_indep.c` を新しい規則に更新。`test_ui_stock` の 24 状態の CRC は **状態 17(円の diff +1、bp 0)だけが変わった**(赤 `+0.00%` `▲` → 灰 `0.00%`・金額 `0`。意図どおり)。`test_stk_indep` の SUSPECT(S32)は 0 になり、試験を通常の S31 へ格上げ(S32 は廃止) |

設計に無い判断: `stk_market` の `synced` 引数(設計の署名 `stk_market(sym, now_jst, mtime, rs, re)` には未同期の表し方が無い。H-5 の「時計未同期 → NONE」のため、`sym` の次に足した)。

## 設計から外れた点・設計役への差し戻し(Phase 0)

1. **`wx_build_request` の引数**: 設計 0-2 は `(buf, size, sym)`。Phase 0 は接続先が要るので `(buf, size, target, sym)`。Phase 3 で `target` を外す。
2. **step の追加**: `z` のために `WIFI_STEP_WX_SSLCONF` を `wx_close` と `wx_tcp` の間(17)に入れた。`wx_tcp` / `wx_send` / `wx_recv` の `[hb] scr` が 17/18/19 → 18/19/20 に、`WIFI_STEP_END` が 20 → 21 になる。**`docs/design-uart.md` の `scr` の範囲(0〜19)の更新が要る**。
3. **`ready` の扱い**: 設計 0-4 は「受信中」。**`wx_tcp`(ハンドシェイク中の再起動)・`wx_send` でも `err=9`** にした(SSL のメモリ不足は接続中に起きやすいため)。
4. **溢れた応答**: 設計 §5.2 の段 8(溢れてもキーがそろえば成功)は Phase 3。Phase 0 は `g` の判定に `http` が要るので、溢れたときも `wx_parse_http` を呼んで `http` と `Date:` を拾う(結果は `err=7` のまま)。
5. **設計 §5.5.4 の T-0**: `t` の期待を「`err=5 http=301`」としているが、`wx_parse_http` は 200 以外で `err=4`(設計 §5.2 も `err=4`)。**判定は `http=301`(`err=4`)で行う**ものとして、設計書の直しを依頼。
6. **`docs/design-uart.md` §13 の `R-WX-FAIL`**(`err=([1-8])`、末尾 `ms=(\d+)`)は、`err` 1〜9 と末尾の `len=(\d+)` に直す必要がある(判定スクリプト用)。
7. `AT+CIPSSLCCONF=0,0,0` の書式は AT 1.1.3.0 で**未確認**(設計どおりに送る。`ERROR` でも先へ進む)。

## Phase 1(表示): 実装したこと

| ファイル | 内容 |
|---|---|
| `tools/gen_stock_assets.py` | 帯・グリフ・shape・ramp・パレット・Wi-Fi アイコンの生成、`--check`(H-9)、プレビュー PNG、`--emit-c8`、`--emit-c`(C の生成物) |
| `src/app/ui_assets.h` `ui_layout.c` `ui_gfx_data.c` `ui_strips.c` `ui_preview.c` | **生成物。手で編集しない**(`python tools/gen_stock_assets.py --emit-c`)。旧 UI の `ui_bg_*.c` 7 本は削除 |
| `src/app/stk_core.h` | `stk_view_t` の型と定数だけ(計算は Phase 2) |
| `src/app/ui_render.c/.h` | 設計 §3.13 の描画。**数値の整形(`fmt_*`)は暫定で `ui_render.c` の中**(Phase 2 で `stk_core` の `stk_fmt_*` へ) |
| `src/app/ui_logic.c/.h` | タップ検出と表示キーだけに縮小(§6.2)。旧 `ui_wx_t` は Phase 3 まで暫定で残す(`wifi_at.c` の `wx_ui` が使う) |
| `src/app/app_main.c` | 暫定の最小変更。Wi-Fi・時計だけ `stk_view_t` に写す。タップ = `wx_request` |
| `tools/fb_hostrender.c`、`tools/c8png.py`(`sheet`) | ホスト描画(§7.7) |
| `tests/host/test_ui_stock.c`、`run.sh`(S14・S28) | H-8、H-9、H-12 の一部 |

## プレビュー構成(8 状態を 3 秒ごとに LCD へ出す)でビルドする

ヘッドレスビルドに `-D` を渡す口が無いので、**手書きの `src/app/wifi_sw.h` の 1 行を書き換える**(コミットする値は `(0)`)。

```c
#define APP_STK_PREVIEW      (1)     /* wifi_sw.h。既定は (0) */
```

`ui_assets.h`(生成物)は先頭で `wifi_sw.h` を include するので、二重定義にならず、必ず先に定義される。ホストでは `-DAPP_STK_PREVIEW=1` でも切り替えられる(`#ifndef`)。
`APP_STK_PREVIEW = 1` のとき `ui_preview.c` の 8 状態(S0〜S7。元は `tests/host/data/states/`)が `app_main` で 3 秒ごとに切り替わる。ネットワークは使わない(`APP_WX = 0` のままでよい)。
`APP_STK_PREVIEW = 0` では `ui_preview.c` の中身は消える(型の宣言 1 行だけ)。

## 残作業(Phase 1 で意図して残したもの)

Phase 4 で全部実施(旧 UI のファイルの削除、`ui_wx_t` と `wx_ui` の廃止、`[ev] btn=tap src=...`、`app_main` の結合)。`[perf]` の `slide` は 0 のまま(書式は変えない)。

## 未実装(Phase 1 以降)

Phase 5(実機の試験)だけ。

## Phase 5 の所見による修正(2026-11-27)

| ファイル | 内容 |
|---|---|
| `src/app/wifi_core.c` | `emit_val` が `quiet` のとき何も出さない。製品(`wifi_core_set_quiet(true)`)は `[wifiv]` を 1 行も出さない(`key=ip` の IP アドレスなど。設計 §7.5・§7.8)。専用モード(`APP_WIFI_TEST`。quiet にしない)は従来どおり出す |
| `src/app/wx_core.h/.c` | `WX_CLOCK_BACK_MAX_S`(30)を追加。`wx_clock_sync` は、同期済みで、新しい `Date:` が**同じ瞬間の今の時計**(`first_ms - WX_SYNC_BIAS_MS` での時刻)より 1〜30 秒遅いとき採用しない(設計 §5.9、F6-3)。ちょうど 30 秒は棄却、31 秒は採用。未同期・進み・同じ値は採用。差は uint32 で比べるので 32bit の巻き戻りでも正しい |
| `tests/host/test_wx_core.c` | `t_clock_back`(H-6b。境界 0・1・29・30・31・100 秒、進み、初回、32bit の巻き戻り、棄却後も時計が進む、日付の変わり目) |
| `tests/host/test_wifi_core.c` `test_wifi_at.c` | quiet では `[wifiv]` が出ない・非 quiet では出る(H-X5-14)。P2 は `[wifiv]` 0 行。P4 の偽サーバーは、`a` のあとの `Date:` を実時間どおり進める(以前は固定で、新しい規則だと 30 秒以内の遅れとして棄却されるため。本物の Yahoo の挙動に近づけた) |

H-6⑥(更新要求の返値)の試験の期待値は、設計どおり(取得中・やり直し待ち = `busy`、周期の開始から 5 秒未満・429 待ち = `ignored`)で既に合っていたため、変更していない。

### `APP_STK_BADAP`(実機でオフライン表示と再接続を試す。試験専用)

- 切り替え: `src/app/wifi_sw.h` の `#define APP_STK_BADAP (0)` の 0 を n(1〜9)にするか、`-DAPP_STK_BADAP=n`。範囲外は `#error`。コミットする値は 0。0 のときは `wifi_core.c` のコードも文字列も消える(ホスト試験 S22 が `wifi_core.o` にダミーの文字列が無いことを確認)。`wifi_core_t` に 2 バイト(`badap_n`、`badap_on`)が増える(常に存在。RAM のみ)。
- 動作: **最初の n 回の接続だけ**、`wifi_sw.h` に固定のダミー(`APP_STK_BADAP_SSID` / `APP_STK_BADAP_PASS`。存在しない AP と誤ったパスワード)で `AT+CWJAP` する。n + 1 回目から本物の `WIFI_SSID` / `WIFI_PASS`。ダミーも本物もログに出ない。
- **1 回の数え方**: `wifi_core` が `join` の step に入るたびに 1 回(= `WIFI_RANGE_CONNECT` の実行 1 回 = `wx_sched` の再接続 1 周期)。同じ実行の中での `join` のやり直し(タイムアウト・接続失敗の `try=2`)は数えず、ダミーのまま。範囲 `ALL` など `join` を含む実行も 1 回。
- 実機での使い方(`APP_STK_BADAP = 2` の例): ビルドして書き込み、UART(COM7)を見る。期待するログ: 起動 3 秒後に `[wifi] step=join res=fail try=1 ms=… code=…`(接続失敗は `code=4` かタイムアウト `1`、パスワード違いは `2`)→ やり直しでも失敗 → `[wifi] result=fail stage=join` → `[stk] res=fail sym=0 src=boot err=8` → `[stk] net=err`(LCD はオフライン表示)。約 60 秒後に 2 回目の接続(ダミー。同じ失敗)→ さらに約 120 秒後の 3 回目から本物で接続 → `[stk] net=on` と `[stk] res=ok`(3 銘柄)。再接続の間隔は設計 §5.7 の 60 / 120 / 300 秒(更新要求 `x` / `t` で待ちを飛ばして直ちに再接続もできる。その場合も 1 回に数える)。**実機では未実行**。

## Phase 6b(時計・天気画面の描画と、株価画面との切り替え。ネットワークなし): 実装したこと

実機・ヘッドレスビルドは動かしていない(コーディング担当の範囲外)。ホスト試験(`bash tests/host/run.sh`)と、RX 用 GCC 14.2 の単独のコンパイル(`-c`。`-Wstack-usage=100 -Wall -Wextra`)で、警告なしを確認した。**実機の色化け・ちらつき(R14)は未確認 = ビルド担当 → デバッグ担当 → ユーザーの V-C1 へ**。

### ファイル

| 区分 | ファイル | 内容 |
|---|---|---|
| 生成(新規) | `tools/gen_clock_assets.py` に `--emit-c` / `--out-dir`(既定 `src/app`)を追加 → `src/app/clk_assets.h` `clk_data.c` `clk_preview.c` | 1 行目に生成元とフォントの sha256。手で編集しない。`gen_stock_assets.py` は無変更(`--check` の sha256 は Phase 5 の `205b6010…` のまま) |
| 新規 | `src/app/clk_core.h/.c` | 天気の種類 `CLK_SUN`〜`CLK_UNKNOWN`、`clk_view_t`(8 バイト)、`clk_slot_t`、`clk_date_t`、`clk_kind_of`、`clk_kind_name`、`clk_temp_int`、`clk_view_make`、`clk_view_kind`(inline)、字番号の並び `clk_seq_time` / `clk_seq_date` / `clk_seq_temp`。標準 C のみ |
| 新規 | `src/app/ui_clock.c` | `ui_render_clock(const clk_view_t *, uint8_t *fb)`(設計 §13.4 の描画の順。座標・字の並びは生成物の定数だけ) |
| 変更 | `src/app/gfx.h/.c` | `gfx_blit8_key`(透明色を飛ばして重ねる)を追加。既存の関数は無変更 |
| 変更 | `src/app/ui_render.h/.c` | `ui_render` の先頭に時計・天気画面の分岐 1 か所。`ui_pal_ptr(id)`(0 = `ui_pal`、1〜8 = `clk_pal[id-1]`)。株価の描画コードは無変更 |
| 変更 | `src/app/ui_logic.h/.c` | `UI_SCR_STOCK/CLOCK`、`APP_DWELL_STOCK_MS`(10,000)/ `APP_DWELL_CLOCK_MS`(5,000)(`#ifndef`。-D で上書き可)、`ui_t` に `screen` `drawn_screen` `t_scr` `now` `cview` `cdrawn`、`ui_set_clk` `ui_screen_step` `ui_set_screen` `ui_pal_id`。タップは `ev_push` の 1 か所で株価へ戻す。表示キーは画面ごと |
| 変更 | `src/app/lcd_panel.h/.c` | `lcd_flip_pal(i, pal)`(`R_GLCDC_ClutUpdate_NoReflect` を 1 回 → 成功なら続けて `R_GLCDC_BufferChange`。1 つの関数に閉じる)。`lcd_build_cfg` `lcd_init` `lcd_flip` は無変更 |
| 変更 | `src/app/app_debug.h` | `APP_ERR_LCD_CLUT`(= 11) |
| 変更 | `src/app/app_logfmt.h/.c` | `applog_fmt_scr`(`[scr] to=… pal=… clk=… kind=… temp=… tick=…`) |
| 変更 | `src/app/app_main.c` | `draw_step`: パレットが今表示中と違うときだけ `lcd_flip_pal`、同じなら `lcd_flip`。受け付けたら `[scr]` を 1 行。完了で `s_pal_shown = s_pal_next`。`tick_step`: `ui_screen_step`(プレビュー 1 と `APP_STK_PREVIEW` では呼ばない)、`g_app_dbg.scr = s_ui.screen` |
| 変更 | `src/app/wifi_sw.h` | `APP_CLK_PREVIEW`(0〜2。既定 0)。`APP_STK_PREVIEW` と同時に 1 以上は `#error`。1 以上の `APP_WX` の既定は 0 |
| 変更 | `tools/fb_hostrender.c` `tools/c8png.py` | 状態ファイルに `scr` と `clk.*`、`--pal` は画面のパレット(`ui_pal_ptr(ui_pal_id)`)、`c8png.py sheet … C` で C0〜C11 を 3 列 x 4 行 |
| 試験 | `tests/host/test_clk_core.c`(H-C1)`test_ui_screen.c`(H-C6)`test_ui_clock.c`(H-C7)、`test_gfx.c`(`gfx_blit8_key`)、`test_lcd_panel.c`(H-C9)、`test_logfmt.c`(H-C5 の `[scr]`)、`test_app_main.c`(3 つの新しいビルドの種類)、`run.sh` の S39〜S42 | 下の表 |

### `APP_CLK_PREVIEW`(ネットワークなし。実機の目視・gdb 用)

| 値 | 動き |
|---|---|
| 1 | **設計どおり**(§13.2・§13.3): 300 tick(3 秒)ごとに 偶数番 = 株価(状態 S1 と同じ固定の値)、奇数番 = 時計・天気 C(番 / 2 mod 12)。画面は tick で決める(タップしても次の周期で元に戻る)。毎回パレットが入れ替わる(V-C1・G-C) |
| 2 | **依頼文の「固定の時刻・天気・気温を 10 秒 / 5 秒」**: 固定の値(C0 = 09:41 晴れ 18°)を、本物の `ui_screen_step`(株価 10 秒 / 時計・天気 5 秒)で出す。タップは株価へ戻す |

`APP_STK_PREVIEW`(株価 8 状態を 3 秒ごと)とは同時に使えない(`#error`)。株価の固定の値は `app_main.c` の `s_clk_stock`(`ui_preview_view` は `APP_STK_PREVIEW = 1` でしか作られないため)。

### 設計から外れた点・判断が要る点(設計役の確認が要る)

1. **`APP_CLK_PREVIEW` の 1 と 2**: 設計は 3 秒ごと(1)だけ。依頼文は 10 秒 / 5 秒の固定値(2)。両方入れた。どちらかに絞るなら設計役が決める。
2. **`clk_wday_g20[7]`(`clk_data.c` の配列)を作らず、`clk_assets.h` のマクロ `CLK_WDAY_G20` にした**: 字番号の並びを作る `clk_core.c` を、生成データにリンクせずホストで試験できるようにするため。`clk_corner_x/y` は設計の「`CLK_CORNER_X/Y[4]`(ヘッダーの定数)」を `clk_data.c` の `const int16_t clk_corner_x[4]` `clk_corner_y[4]` にした。
3. **`applog_fmt_scr` の種類の名前の表を `app_logfmt.c` にも持つ**(`clk_kind_name` と同じ 8 つ)。`app_logfmt.c` を標準 C だけで自己完結させ、S8 などのリンクを変えないため。`test_clk_core.c` と `test_logfmt.c` が同じ名前を別々に固定する。
4. **`[scr]` は、既定のビルドでも出る**(株価画面の描き直しのたびに `[scr] to=stock pal=0 clk=none kind=none temp=none tick=…`)。設計 §13.9(受け付けるたびに 1 行)のとおり。Phase 5 の判定スクリプトの行の正規表現に当てはまらない行が増える(`[hb]` `[stk]` など既存の書式は変えていない)。
5. **既定のビルド(`APP_CLK_PREVIEW = 0`)で時計・天気画面へは切り替わらない**(`cview` は未同期のまま = `ui_screen_step` が待つ。6d で `clk_ui` → `ui_set_clk` をつなぐまで)。実機の既定の動作は変わらない。`g_app_dbg.scr` と `[hb] scr=` は 0 のまま。
6. `ui_tap_inject`(UART の `x`)は、直前の `ui_update` の時刻を `t_scr` にする(設計 §13.3 の「`ui->now`」)。`uart_command` が `ui_update` より前に呼ばれるので、10ms 古い。次の `to=clock` までは `x` の tick から 999(U-C6 の 1,000 ± 3 に収まる)。
7. `clk_core.h` に `CLK_CLOCK_NONE`(0xFFFF)`CLK_MINUTES_MAX`(1439)を持つ(`stk_core.h` の同じ値と、`test_clk_core.c` で一致を確認)。

### 試験(ホスト。実機ではない)

| 項目 | 試験 |
|---|---|
| H-C1 | `test_clk_core.c`(S39)。`-DCLK_WX_STALE_S=120` でも通る |
| H-C5(`[scr]`)| `test_logfmt.c`(S8)。全組み合わせで R-SCR に一致・小バッファ・引数不正 |
| H-C6 | `test_ui_screen.c`(S40)。⑧(`-DAPP_STK_PREVIEW` / `APP_CLK_PREVIEW` の `-fsyntax-only` と `#error`)は S7・S22 |
| H-C7 | `test_ui_clock.c`(S41)。⑤ の C と Python の全画素一致は S41 の `cmp`(C0〜C11 とも 139,264 バイトが 0 バイト差。パレット 1,024 バイトも同じ) |
| H-C9 | `test_lcd_panel.c`(S6)。(i)〜(vi) |
| H-C10 | S1(`ui_clock` `clk_core` を追加)・S6・S7・S14・S28・S34・S35・S36・S37 が合格のまま。S38 は株価の sha256 が Phase 5 の値のままであることも見る |
| 結合 | S34: `APP_CLK_PREVIEW = 1`(24 回の入れ替えの面の中身・パレット・`[scr]` の tick)、`= 2`(本物の切り替えとタップ)、`-DAPP_WX=0 -DT_CLK_INJECT`(時計・天気の値を注入。分だけ変わると同じパレット = `lcd_flip`)。S34 の既定の製品は `[scr]` が株価だけで `lcd_flip_pal` を呼ばない |
| 変異 | S42: 株価の表示時間 10 → 9 秒、判定の `>=` → `>`、時刻未同期でも切り替える、タップで戻さない、`ClutUpdate_NoReflect` → 反映つき、`s_pal_shown` を更新しない、同じパレットでも `lcd_flip_pal`、気温の x を 1 画素ずらす(CRC と Python との 0 バイト差) |

### ROM・スタック(RX 用 GCC 14.2、`-Og`、単独の `-c`。リンクはしていない)

- `.text` の増分(`app_main` `app_logfmt` `gfx` `lcd_panel` `ui_logic` `ui_render` + `clk_core` `ui_clock`): 6,898 → 9,840 = **+2,942 バイト**。`.rodata` 相当(`clk_data.o`): **135,773 バイト**(`gen_clock_assets.py --check` の 135,602 + 字の表など)。合計 **約 138,700 バイト**(設計の見積 約 143,000 より少ない)。`.bss`: +30 バイト(`ui_t` と `s_pal_*`)。
- `-Wstack-usage=100` の警告なし。最大は `draw_seq` の 80、`gfx_blit8_key` 72、`applog_fmt_scr` 68。

### 6c・6d に残したこと

- 天気の取得は 6c で実装(下の「Phase 6c」)。`wifi_at.c` の天気は 6d。
- 6d: `clk_ui(&s_cview, now_ms)` と `ui_set_clk(&s_ui, &s_cview)` を `tick_step` へ(いまは `APP_CLK_PREVIEW` だけが値を渡す)。
- ビルド担当: `HardwareDebug` の makefile へ新しい `.c`(`clk_core.c` `ui_clock.c` `clk_data.c` `clk_preview.c`)の反映。

## Phase 6c(天気の取得。ホストのみ。実機・ビルドは 6d): 実装したこと

**要点**: 天気(取得 ID 3)の解析・要求・接続先・予定表・`[wx]` ログ・`APP_STK_FAULT = 4` を入れた。**`wifi_at.c` と `app_main.c` は触っていない**。既定のビルドの動きは Phase 5 と同じ(下の `APP_WX_WEATHER`)。実機では未確認。

### 変更したファイル
| ファイル | 内容 |
|---|---|
| `src/app/wifi_sw.h` | **`APP_WX_WEATHER`(0 / 1。6c の既定は 0)**を追加。`APP_STK_FAULT` の範囲を 0〜4 に |
| `src/app/wx_core.h` / `.c` | `WX_WEATHER`(3)`WX_NFETCH`(4)`WX_FETCH_ALL`(0x0F)`WX_METEO_HOST` `WX_METEO_SSL`。`wx_result_t` に `temp_x10` `obs` `wmo` `kind`。`WX_TGT_METEO_TCP`。`wx_build_request(sym = 3)` = 195 バイト。`wx_parse_weather`。`wx_fmt_wx_ok` `wx_fmt_wx_fail` `wx_fmt_wx_state`(`wx_wlog_t`)。予定表(`k_order`)。`wx_core.h` が `clk_core.h` を include するので、`wx_core.c` をリンクするときは **`clk_core.c` も要る** |
| `src/app/wifi_core.h` / `.c` | `wifi_core_set_symbol` が 0〜3 を受け付ける。**sym = 3 のとき接続先は常に `METEO_TCP`、解析は `wx_parse_weather`**(`eff_target` `parse_resp`)。失敗した結果の `kind` は `CLK_UNKNOWN` |
| `tests/host/` | `test_wx_weather.c`(新規)、`test_wifi_core.c`(`t_wx_weather`)、`test_wx_indep.c`(予定表のモデルを `APP_WX_WEATHER` 対応に)、`test_stk_fault.c`、`test_wx_core.c`(2 か所の期待)、`run.sh`(S22・S24・S27・S33・S35・S36 のリンクに `clk_core.c`、S27 に天気版、**S43 を新設**)、`data/openmeteo_tokyo_1.http` `_2.http`(PC から 1 回ずつ取った実応答) |

### `APP_WX_WEATHER`(設計にない 1 定数。判断が要る)
- 設計 §13.6 どおりに予定表へ天気を入れると、`wifi_at.c`(6d で直す)が天気の結果を株価として扱い、**既定のビルドが壊れる**(`wx_fmt_ok` が sym 3 を拒否 → drop、天気のやり直しが毎周期)。
- そこで `wx_sched` の周期に天気を入れるかを `APP_WX_WEATHER` で切り替える。**6c の既定は 0 = 株価 3 銘柄だけ(Phase 5 と同じ)**。1 のとき設計どおり 3 → 0 → 1 → 2。
- **6d で `wifi_sw.h` の既定を 1 にする**(`wifi_at.c` の天気の分岐と同時に)。

### 後退案(HTTPS)
`-DWX_METEO_SSL=1` で `AT+CIPSTART="SSL","api.open-meteo.com",443`(SSL のタイムアウト 20 秒)。要求は同じ文字列。既定 0 = TCP 80。ホスト試験は 0 / 1 の両方。

### 設計から外れた点・判断が要る点
1. **`APP_WX_WEATHER`**(上)。
2. **`wx_fmt_wx_state` の引数**: 設計(design-uart §14.4)は `(buf, size, &slot, now_ms)` だが、`clk_slot_t` に `wmo` が無く `[wx] have=` の `wmo=` を作れない。**`wx_wlog_t { have, wmo, kind, temp_x10, age_s }` を渡す形**にした(`wx_symlog_t` と同じ流儀)。6d の `wifi_at.c` は `wmo` も保持する。
3. **`wx_fmt_wx_ok` に `closed` の引数を付けない**(`r->closed` がある)。
4. 天気の気温は小数 2 桁目で四捨五入(`12.95` → 130)。`current` は最初の `"current":` の `{ }` の中だけを読む。**重複する `"current":` は最初を使う**。値の `:` の後ろの空白は読まない(株価の解析と同じ。Open-Meteo は詰めて出す)。
5. 天気の `obs`(`current.time` の HHMM)が `00:00` のときと「無い」ときはどちらも 0(区別しない)。
6. 実応答の `Connection:` と `X-RateLimit-*` は保存していない(状態行・`Date`・`Content-Type`・本文だけ)。

### 6d に残したこと
- `wifi_sw.h` の `APP_WX_WEATHER` の既定を 1 に。
- `wifi_at.c`: `wx_report` の天気の分岐(`r->sym == WX_WEATHER`)、`s_wslot`(`clk_slot_t`)と `wmo`、`[wx] res=` の行、`s` の `[wx] have=`(`wx_wlog_t`)、`clk_ui`。**天気の結果を `slot_record` / `wx_fmt_ok` に渡さない**。
- `test_wifi_at.c` の偽の ESP32 が天気の応答も返すように(6c では `wifi_at.c` を動かさないので未着手)。
- `app_main.c`: `clk_ui` → `ui_set_clk`。

### 試験(ホスト)
S22(`test_wifi_core` の `t_wx_weather` = H-C4。専用 / 製品 / `WX_METEO_SSL = 1`)・S24・S27(天気版)・S35(`APP_STK_FAULT = 0〜4`、5 は `#error`)・S43(`test_wx_weather` = H-C2・H-C3・H-C5。変異 6 か所)。RX 用 GCC 14.2(`-Og -Wstack-usage=100`)で `wx_core.c` `wifi_core.c` `clk_core.c` を単独 `-c`: 警告なし(最大スタック `wx_fmt_wx_ok` 60)。

## Phase 7a: 夜間のバックライト消灯(docs/design.md §14。2026-11-28。ホスト試験のみ。実機・ビルド未実施)

| ファイル | 内容 |
|---|---|
| `src/app/night_core.h/.c`(新規。標準 C) | `night_in_window` / `night_init` / `night_update`(10ms ごと。mode が変わったら true)/ `night_filter`(消灯中の最初のタッチを渡さない)/ `night_force_next`(UART `b`)/ `night_level`(0 か 20)/ 名前。`APP_NIGHT = 0` で中身が消える。窓・秒数は `APP_NIGHT_START_MIN`(1380)・`APP_NIGHT_END_MIN`(360)・`APP_NIGHT_WAKE_MS`(30000) |
| `src/app/lcd_panel.c/.h` | `lcd_bl_set(level)`(0 = P67 を消灯の値、1 以上 = 点灯の値)と `LCD_BL_STEPS`(20)。`lcd_init` の順序は変えていない |
| `src/app/app_logfmt.c/.h` | `applog_fmt_bl`(`[bl] mode= cause= pct= clk= tick=`)と `'b'` → `APPLOG_CMD_BL` |
| `src/app/wifi_sw.h` | `APP_NIGHT`(既定 1。0 / 1 以外は `#error`) |
| `src/app/app_main.c`(`#if APP_NIGHT` で囲んだ 7a の追加だけ) | `tick_step`: タッチの標本を `night_filter` に通し(false なら `real = NULL`)、`night_update`(時計は製品のとき `s_view.clock_min`、それ以外は未同期)で mode が変われば `lcd_bl_set` と `[bl]`。UART `b` = `night_force_next`、`s` = `[bl] cause=state`。起動直後(`wx_init` の後)に `[bl] mode=on cause=boot`。`lcd_init` 失敗時は `lcd_bl_set` を呼ばない |

設計との違い・判断:
1. `night_init` は引数なし(設計は `night_level` を取る)。7b(暗く)用の `level`・`NIGHT_DIM` の動作は入れていない(列挙と名前だけ残した)。`night_force_next` は戻り値なし(`cause = uart` は次の `night_update` が決める)。
2. 離した標本(`pressed = false`)は、飲み込み中でも `ui_update` へ渡す(押下が渡っていないので何も起きない)。飲み込みは最初の「離した」標本で終わる(ちらつきで 1 標本だけ離れると、次の押下が普通の押下になる可能性。`touch_decode` の判定は未確認)。
3. `[bl]` の `pct` は 0 / 100 の 2 値(7a)。
4. `tools/job-runner.ps1` などの `tx` の許可文字に `b` が無い(デバッグ担当の作業)。

試験: S44(`test_night_core` = H-N1・H-N2、窓を変えた -D、変異 5 + app_main 1)、S34(`night` = T_NIGHT の結合、`night0` = `APP_NIGHT=0`)、S6(`test_bl_set` = H-N4)、S8(H-N5)、S7(`APP_NIGHT` 0 / 1 の構文)。

## Phase 6d(結合: 時刻・天気・気温の実データを時計・天気画面へ。docs/design.md §13.11 の 6d。2026-11-28。ホスト試験のみ。実機・ビルド未実施)

**要点**: `wifi_at.c` が天気の結果を保持し、`clk_ui()` が時計・天気画面の表示値を作り、`app_main` の `tick_step` が `ui_set_clk` へ渡す。**`APP_WX_WEATHER` の既定を 1** にした(周期 = 天気 → 6723.T → ^N225 → ^GSPC の 4 回)。自動切り替え(株価 10 秒 / 時計・天気 5 秒)は `ui_screen_step` が既に持っていて、`cview` に時刻が入った時点から効く(時刻が未同期の間は切り替わらない)。

| ファイル | 内容 |
|---|---|
| `src/app/wifi_sw.h` | `APP_WX_WEATHER` の既定 0 → **1** |
| `src/app/wifi_at.c` | `s_wslot`(`clk_slot_t`)・`s_wmo`。`wx_report`: `r->sym == WX_WEATHER` なら成功で保持 + `[wx] res=ok`(`wx_fmt_wx_ok`)、失敗で `[wx] res=fail`(`wx_fmt_wx_fail`)。**株価の保持(`slot_record`)・`[stk]` には渡さない**。`wx_log_state`(UART `s`): 株価の行の後に `[wx] have=...`(`wx_wlog_t`)。`clk_ui(out, now_ms)`: ソフト時計の分・日付(`wx_date_fields`)+ `s_wslot` → `clk_view_make`(未同期は `clock_min = 0xFFFF`・日付なし、60 分以上更新なしは `have = 0` = 「不明」)。`wx_init` で `s_wslot` を消す |
| `src/app/wifi_at.h` | `clk_ui` の宣言、`wx_log_state` のコメント |
| `src/app/app_main.c` | `s_cview`。`tick_step`(製品): `stk_ui` → `ui_set_view` の次に `clk_ui(&s_cview, now_ms)` → `ui_set_clk`。先頭コメント。夜間消灯(`#if APP_NIGHT`)・プレビュー分岐は変更なし |
| `tests/host/test_wifi_at.c` | 偽の ESP32 が天気(平文 80。`HTTP/1.1 200`・`Date:`・`current_units` の後に `current`。本文に `BODY_SENTINEL`)と天気の 404(`w` / `v` コマンド)を返す。P2〜P4・P6・P9・P10 の期待を 4 回の周期に直し、`[wx]` 行・`clk_ui` の値(時刻と天気が株価より前にそろう・日付・曜日)を追加。**新規 P6c(天気だけの失敗: 株価・partial・net に出ない、やり直し、直れば ok)・P6d(60 分で不明。`y` コマンド)**。`check_lines_clean` に `[wx]` と天気の本文の語(`"current"` `latitude` `generationtime` `temperature_2m` `weather_code` `open-meteo`)の混入検査 |
| `tests/host/test_app_main.c` | `clk_ui` の偽物(既定 = 時刻未同期)。既定の製品は 700 tick でも切り替わらず `clk_ui` が毎 tick 呼ばれること。**新規 `T_CLK_PRODUCT`(S34 の `clkprod`)**: 時刻未同期の間は 10 秒を過ぎても切り替えない → 分かった tick で `[scr] to=clock pal=1` → 5 秒で株価 → 10 秒で戻る・株価画面のタップで切り替えタイマが最初から・時計・天気画面のタップで株価へ戻し更新要求・天気なしは `pal=8 kind=none temp=none`・時刻が使えなくなれば出ない |
| `tests/host/run.sh` | 株価だけの予定表の試験(S24 `test_wx_core`、S27 の既定版 `test_wx_indep`、S33・S36 の変異の土台)に `-DAPP_WX_WEATHER=0` を付けた(H-1〜H-6 を従来の期待のまま残す。天気つきは S43・S27 の `-DAPP_WX_WEATHER=1`・S26・S45)。S43: 既定 = 1 の確認、`app_main.c` / `wifi_at.c` の構文を 0 / 1 の両方で。S34 に `clkprod`。**S45 新設**(下) |

### 設計から外れた点・判断が要る点

1. **`[wx] have=` の行は、製品の `wx_log_state`(UART `s`)にだけ足した**(専用モード `APP_WIFI_TEST` の `s` には出ない。専用モードは天気を取らない)。
2. 天気の取得の接続失敗(`wx_sched_done` に `ok = false`、`[stk] res=fail sym=0 err=8`)は、従来どおり株価の行(`sym=0`)のまま。接続の失敗は取得の種類に依らないので変えていない。
3. `s_cview` は `static`(設計の書き方どおり)。`clk_view_t` は 8 バイトなので `.bss` は +8。
4. 夜間消灯中のタップは `night_filter` が標本を捨てる(7a)ので、時計・天気画面でも「起こすだけ」で更新要求・株価画面への復帰にならない。**時計・天気画面 + 消灯の組み合わせの結合試験は書いていない**(T_NIGHT は時刻未同期の `clk_ui` で株価画面のまま)。論理上は同じ経路(`real = NULL`)。
5. 6c の判断(`APP_WX_WEATHER`)は設計どおり 6d で既定 1 にした。0 にすると Phase 5 と同じ株価だけの周期に戻る(`wifi_at.c` は 0 でも構文が通る = S43)。

### 試験(ホスト)

全体 `bash tests/host/run.sh`: **PASS 33 / FAIL 0 / SKIP 1**(SKIP = S12。この環境に libasan / libubsan が無い。従来どおり)。S14(株価画面の CRC)・S28(全画素)・S38(sha256)・S44(夜間消灯)は合格のまま。

| 試験 | 内容 |
|---|---|
| S26 | `test_wifi_at` の製品版(秘密あり 500 checks / なし 25)。天気つきの周期・`[wx]` 行・`clk_ui` |
| S34 `clkprod` | 結合(36 checks)。既定の製品は 63 checks |
| S45(新設) | 無変更の複製で 2 試験が通ることを確かめたうえで、変異 6 か所を検出: 天気の成功を保持しない / 天気の失敗を株価の書式へ流す / `clk_ui` が日を渡さない / **天気だけの失敗が株価の partial(フッター)に出る**(`wx_sched_failed_mask` と `stk_view_make` の 3 ビット絞りの 2 か所は二重の防御なので、両方を外して初めて出る)/ `clk_ui` の値を `ui_set_clk` に渡さない / **時刻未同期でも時計・天気画面へ切り替える**(`ui_logic.c`) |

### RX 用 GCC 14.2(`-Og -Wstack-usage=100`、単独の `-c`。リンクはしていない。`wifi_secret.h` はダミー定義で読まず)

`wifi_at.c` `app_main.c` `wx_core.c` `wifi_core.c` `clk_core.c` `ui_logic.c` `ui_render.c` `stk_core.c`: **警告なし**(`-Wall -Wextra` も)。スタック: `wx_report` 28、`wx_log_state` 32、`clk_ui` 44、`act_end` 76(既存)、`tick_step` 36、`wx_fmt_ok` 88(既存)。text: `wifi_at.o` 2,319(`-Og`)・`app_main.o` 2,212。

### 実機の試験(デバッグ担当)で見てほしいこと

U-C1(`[wx] res=ok src=boot` が `[stk] res=ok sym=0` より前・10〜12 秒後に最初の `[scr] to=clock`)、U-C2(天気の値の照合)、U-C3(`[scr]` の間隔 500 ± 3 / 1,000 ± 3・`uf`)、U-C4(周期が 600 秒で、天気 + 株価 3 つが 10 周期連続 ok。**平文 TCP と SSL の混在でも ESP32 のメモリが解放されるか = R20**)、U-C5(分の変わり目。**天気の `Date:` で最初に時計を合わせるので、PC との差を見る = R16**)、U-C6(タップ)、U-C7(`APP_STK_FAULT = 4`)、U-C8(`APP_STK_BADAP = 2`)、V-C2・V-C3。`[scr]` の行数が増える(株価画面の描き直しのたびに出る。分の変わり目で時計・天気画面も出る)ので、判定スクリプトの正規表現と `drop`(行キュー 8 行)に注意。

## Phase 8b: HW PWM と時間帯の自動輝度(調整画面なし)(docs/design.md §15.11 の 8b。2026-11-30。ホスト試験と RX 用 GCC の単独 `-c` のみ。ヘッドレスビルド・実機は未実施)

Phase 7a の `night_core`(夜の完全消灯)を置き換えた。長押し・調整画面・`ui_logic` の拡張・`UI_SCR_ADJ`・`gen_adjust_assets.py --emit-c`・UART の `a` `n` `+` `-` は 8c(手を付けていない)。

| ファイル | 内容 |
|---|---|
| `src/app/bl_pwm.h/.c`(新規。ハード依存) | 輝度実験(`rx72n_lcd_lighting`)の `apply_hw_pwm` / `pin_to_gtw1` / `pin_to_gpio` / `bl_read_hw_status` を HW PWM だけに縮めて移植。`bl_start(duty)`(GPTW1 を 20kHz で設定して開始、`P67PFS = 0x1E`)、`bl_set_duty(duty)`(`GTCCRE` と `OBDTY` だけ。1〜4 → 5、101 以上 → 100)、`bl_read_hw_status`。計算の失敗は GPIO の High(PODR → PDR → PMR → PFS の順)に戻して `APP_ERR_LCD_BL`。PCLKA は BSP の `BSP_PCLKA_HZ`(120MHz)。`MPC` / `MSTP(GPTW1)` をレジスタで直接設定(SC の変更なし・割り込みなし) |
| `src/app/bright_core.h/.c`(新規。標準 C) | `bright_slot`(07:00 朝 / 09:00 昼 / 17:00 夕 / 22:00 夜。未同期 = NONE)、`bright_init`、`bright_update`(10ms ごと。戻り値のビット `BR_CHG_TARGET` / `BR_CHG_CUR` / `BR_CHG_REACH`。1%/200ms のなめらかな変化、0 ↔ 5 は 1 段)、`bright_filter`(目標 0% のときだけ起こす = 30% に即時・30 秒。起こした押下の離しは押下なしの標本が連続 3 つ)、`bright_force_next`(`b`: 自動 → 0 → 5 → 20 → 50 → 100 → 自動)、`bright_clamp`、`bright_calc_pwm`(`lighting_calc_hw_pwm` の移植)、名前の関数。`APP_BRIGHT = 0` で中身が消える |
| `src/app/lcd_panel.c/.h` | `lcd_bl_start()`(= `bl_start(100)`)と `lcd_bl_set(pct)`(= `bl_set_duty`)。`LCD_BL_STEPS` は廃止。`lcd_init` の順序・値は変えていない |
| `src/app/app_logfmt.c/.h` | `applog_fmt_bl` を 8b の書式に変更(`[bl] mode cause pct cur slot clk tick`)。`applog_hw_t` と `applog_fmt_hw`(`[hw] P67 ...`)を追加。`'b'` はそのまま |
| `src/app/app_debug.h` | `APP_ERR_LCD_BL`(12) |
| `src/app/wifi_sw.h` | `APP_NIGHT` を `APP_BRIGHT`(既定 1。0 / 1 以外は `#error`)に |
| `src/app/app_main.c`(`#if APP_BRIGHT`) | 起動: `lcd_init` の成功の後に `lcd_bl_start()`(失敗なら `s_bl_ok = false` で `lcd_bl_set` を呼ばない。`lcd_init` が失敗したときも呼ばない)→ 起動直後に `[bl] cause=boot`。`tick_step`: `bright_filter`(false なら `real = NULL`)→ `bright_update`(時計は製品のとき `s_view.clock_min`、それ以外は未同期 = 昼の値)→ `bright_apply`(cur が変われば `lcd_bl_set`、目標が変われば `[bl]`、着いたら `[bl] cause=reach`)。UART `b` = `bright_force_next`、`s` = `[bl] cause=state` + `[hw]` |
| 削除 | `night_core.h/.c`、`tests/host/test_night_core.c` |

設計との違い・判断:
1. `bl_init` は作っていない(設計 §15.2 の関数表に無い。P67 の GPIO の安全な初期化は `lcd_init` が今までどおり行う)。起動時の PWM への切り替えは `lcd_bl_start()` を `app_main` から 1 回呼ぶ(設計の「`lcd_bl_set` を呼ぶのは 1 か所」に `lcd_bl_start` を足した)。
2. 時間帯の境界の「60 の倍数」の `#error` は 8b では入れていない(昇順と 1440 未満だけ)。設計 U-B3 は境界を今の時刻の前後の分に置く試験ビルドを想定しており、60 の倍数の検査と両立しない。時間帯の目安の文字(8c)を作るときに、検査を入れる方法(試験用の迂回の定義)を決める必要がある。
3. `b` は、押したときの目標が前と同じでも `[bl] cause=uart` を必ず 1 行出す(設計 §15.9 は「目標が変わるたび」。昼に `b` で 100% にしても行が出ないと、試験で 1 回押した結果が見えないため)。
4. 起こした tick に時間帯が変わって目標が 0 でなくなった場合、起こしを取り消して cur を飛ばさず、なめらかに変化させる(独立試験 `test_p37_indep` の F1 で見つかった境界)。
5. `[bl] pct` は目標。起こし中は 30(`mode=dim`)。`bright_clamp` は最も近い 5 の倍数に丸める(朝・昼・夕は 5 未満を 5 に)。調整画面(8c)で使う。
6. ホストでは `bl_pwm.c` のレジスタを偽の変数に差し替えて実行できる(S50)。書込み順は保護の解除・再開の窓の中のレジスタの中身で見ており、窓の外の個々の書込みの前後関係(`GTUDDTYC` → `GTPR` など)は見えない。

試験(`bash tests/host/run.sh`): S44(`test_bright_core` = H-B1〜H-B3、`#error`、-D の変更、変異 9 + app_main 1)、S34(`bright5` / `bright0` / `brightoff`)、S6(`lcd_bl_start` / `lcd_bl_set`)、S7(`APP_BRIGHT` 0 / 1 の構文)、S8(H-B9 の `[bl]` `[hw]`)、S46(輝度の性質の乱数走行・時間帯の全探索・S-N1)、S47(夜 0% x 時計・天気画面)、S48(S-N1 = Phase 7a の SUSPECT を通常の試験に格上げ。離しの標本数 1・2 の変異を検出)、S50(新設。`bl_pwm.c` = H-B8。変異 4)。

RX 用 GCC 14.2(`-Og -Wstack-usage=100 -Wall -Wextra`、単独 `-c`): `bl_pwm.c` `bright_core.c` `lcd_panel.c` `app_main.c` `app_logfmt.c` は警告なし(`APP_BRIGHT` 0 / 1、`APP_STK_PREVIEW=1`・`APP_CLK_PREVIEW=1`・`APP_WX=0`・`APP_WIFI_TEST=1`・`APP_BRIGHT_V_NIGHT=0` でも)。スタック: `applog_fmt_bl` 96(上限 100 の近く)、`applog_fmt_hw` 72、`bl_start` 44、`app_main` 40。ROM(`.o` の text): `bl_pwm` 579、`bright_core` 1,148、`app_main` +88、`app_logfmt` +468、`night_core` −523(約 +1.8KB)。RAM(`.bss`): `app_main` +12・`bl_pwm` +1。`APP_BRIGHT = 0` では `bl_pwm.o` `bright_core.o` が 0 バイト。

ビルド担当へ: `HardwareDebug` の makefile(`subdir.mk` ほか)に `bl_pwm.c` `bright_core.c` を足し、`night_core.c` を外す(e² studio のプロジェクトの更新)。デバッグ担当へ: U-B1・U-B2・U-B3・U-B8・U-B9・G-B1・V-B1(設計 §15.10)。`tools/gdb/mi-n7-b*.gdb` は `s_night` を読むので `s_br` に直す。`tx` の許可文字は 8b では `b` `s` で足りる(`a` は 8c)。

## Phase 8c: 長押しと輝度調整画面(docs/design.md §15.11 の 8c。2026-11-30。ホスト試験と RX 用 GCC の単独 `-c` のみ。ヘッドレスビルド・実機は未実施)

長押し(1.2 秒)でどの画面からでも輝度調整画面(第 3 の画面 `UI_SCR_ADJ` = 2)へ入る。4 つの時間帯の「−」「+」・数値・バー・確認・戻る。設定値は RAM のみ(電源の入れ直しで既定値)。見た目は 8a で承認済みのまま(**変えたのは時間帯の目安の文字だけ**: 朝 `7〜9時`・昼 `9〜17時`・夕 `17〜22時`・夜 `22〜7時`。旧プレビューとの画素差は、各行の目安の矩形の中だけ = 8 状態とも 450 画素。それ以外は 0)。

| ファイル | 内容 |
|---|---|
| `tools/gen_adjust_assets.py` | 時間帯の定数を 420 / 540 / 1020 / 1320 に(`bright_core.h` の既定と同じ)。`--emit-c`(`adj_assets.h` `adj_data.c`)を追加。ramp は 33 段に展開(`gfx_a8_ramp` 用。Python の丸めと同じ)。当たり判定の表(`ADJ_HIT_TABLE`・番号 `ADJ_BTN_*`)も生成する。`gen_stock_assets.py` `gen_clock_assets.py` は変えていない(`--check` の sha256 は不変) |
| `src/app/adj_assets.h` `adj_data.c`(新規。生成物) | F20 の字 25 字、角の A8(外 8 x 8 x 4・内 6 x 6 x 4)、ramp 19 本 x 33、パレット 256(`adj_pal`、使う添字 196)、座標・色の添字・当たり判定の表。`APP_BRIGHT = 0` では `adj_data.c` が空 |
| `src/app/ui_adj.c`(新規) | `ui_render_adj(const adj_view_t *, fb)`。Python の `render()` と同じ順序で全画素を書く。F30 は株価の `ui_glyphs[UI_FONT_30]` を使う。時間帯の目安は `APP_BRIGHT_T_*` の時から作る(60 の倍数でなければ `#error`。`-DAPP_BRIGHT_T_ANY_MIN=1` で迂回) |
| `src/app/ui_render.c` `ui_render.h` | `ui_render` の先頭に調整画面の分岐。`ui_pal_ptr(9)` = `adj_pal`。`ui_render_adj` の宣言 |
| `src/app/ui_logic.h` `ui_logic.c` | `UI_SCR_ADJ`。`ui_ev_t` に `x` `y`、`UI_EV_LONG` `UI_EV_PRESS` `UI_EV_REPEAT`。固着ガード(`armed` / `arm_cnt`。`UI_ARM_N` = 3)、長押し(`APP_ADJ_HOLD_MS` = 1200)、調整画面の PRESS / REPEAT(500ms 後から 200ms ごと。− / + のボタンだけ。別のボタンへ動いたら止まる。合計 3 秒 = 押下を無視する 3,000ms の上限で止まる)、座標が範囲外・2 点以上は押下にしない、調整画面ではタップ・UART の x を捨てる、`ui_screen_step` は調整画面の間は何もしない、`ui_set_adj`、`ui_touch_down`、パレット番号 9 |
| `src/app/bright_core.h` `bright_core.c` | `adj_view_t`、`adj_ev_t`、`bright_adj_enter` / `leave` / `press` / `next` / `view` / `ev_name`、`bright_adj_hit`(**ヘッダーの `static inline`**。`ADJ_HIT_TABLE` を使う)。`bright_t` に `adj` `sel` `preview` `fast` `t_adj` `t_prev`。`bright_update` に操作なし 30,000ms の時間切れ(`BR_CHG_ADJ_END`)とプレビュー 5,000ms の終わり。調整中の目標 = max(選択行の値, 20)、プレビュー中は選択行の値(0 も)。入り・操作・プレビューの始終は即時、戻る・時間切れだけなめらか。`bright_filter`: 調整画面で 0% を確認している間のタッチは、プレビューを終えるだけ(起こしの 30% にしない。離しは 3 標本) |
| `src/app/app_logfmt.h` `app_logfmt.c` | `applog_fmt_scr_adj`(`[scr] to=adj pal=9`)、`applog_fmt_adj`(`[adj]`)。`APPLOG_CMD_ADJ`(`a`)・`APPLOG_CMD_UP`(`+`)・`APPLOG_CMD_DOWN`(`-`)。`n` は従来の `APPLOG_CMD_NEXT`。`applog_fmt_scr` は変えていない(pal 0〜8) |
| `src/app/app_main.c`(`#if APP_BRIGHT`) | `UI_EV_LONG` → `adj_open`(`bright_adj_enter` + `ui_set_screen(UI_SCR_ADJ)` + `[adj] ev=enter`)。`PRESS` / `REPEAT` → `bright_adj_hit` → `bright_adj_press` → `[adj]`(「戻る」は `adj_close` で株価画面へ + `[adj] ev=close`)。`BR_CHG_ADJ_END` → `adj_close` + `[adj] ev=timeout`。毎 tick `adj_view_step`(`bright_adj_view` + 押している間のボタン → `ui_set_adj`)。`[scr]` は調整画面のとき `applog_fmt_scr_adj`。UART `a`(開く / 閉じる)・`n`(選択行を次へ)・`+` `-`(選択行 ±5%。調整画面の間だけ効く)。`s` は `[bl]` の次に `[adj] ev=state`。タップだけが `wx_request` になる(LONG / PRESS / REPEAT は更新要求にしない) |
| `tools/fb_hostrender.c` `c8png.py` | 状態ファイルの `adj.*` キー。`sheet` に `A`(A0〜A7)を渡せる(説明だけ) |
| `tests/host/` | 新規: `test_ui_adj_touch.c`(H-B5)、`test_bright_adj.c`(H-B4)、`test_ui_adj.c`(H-B6)、`test_app_main.c` に `T_ADJ` / `T_ADJ_STUCK`(S34 の `adj` `adjstuck`)。`run.sh` に S51(タッチ。変異 10)・S52(調整の論理。変異 9)・S53(C の生成物・描画・Python との全画素一致。変異 4)。既存の試験の更新: 固着ガードの前置き(`test_ui_tap` `test_touch_decode` `test_ui_stock` `test_ui_screen`)、押下 3,000ms の上限の試験を 1,200ms の長押しの規則に書き換え、`ui_set_screen` の範囲外は 3、`applog_cmd_parse` の `+` `-` `a` |

設計との違い・判断が要る点:
1. **`bright_adj_hit` は `bright_core.h` の `static inline`**(設計は `bright_core` の関数)。`ui_logic.c`(押下の場所の追跡)も使うため。`ui_logic` を使う全試験に `bright_core.c` をリンクしなくて済む。表は生成物(`adj_assets.h`)から。
2. **押下 3,000ms 超 = タップにしない、の試験は 1,200ms の長押しに置き換わった**(設計 H-B5 ⑧ は「既存のタップ検出が変わらない」)。1,200ms 以上の押下は LONG なので、タップになるのは 1,190ms まで。3,000ms の上限の規則は残してあり、調整画面の REPEAT を止める。
3. **座標が範囲外(x ≥ 480 か y ≥ 272)の標本は「押されていない標本」として扱う**(離しの標本)。固着ガードの数え方だけは `pressed` を見る(範囲外の標本は離しにしない)。旧試験「座標は使わない(65535 でもタップ)」は範囲外をタップにしない形に直した。
4. **「戻る」で閉じた後の離しはタップにしない**(`press_adj`)。設計に無い。無いと、戻るを押して離すたびに株価の更新要求(`wx_request`)が出る(統合試験で見つかった)。
5. REPEAT の合計 3 秒は、別の定数にせず、押下を無視する 3,000ms の上限(`UI_TAP_HOLD_MAX_MS`)に任せた(2,900ms の次の 3,100ms が上限の外なので、別の条件にすると観測できない = 同値の変異になる)。REPEAT は − / + のボタンだけ(確認・戻る・ラベル・余白は PRESS だけ)。
6. **時間帯の 60 の倍数の `#error` は `ui_adj.c`**。窓の試験ビルド(U-B3。分単位の境界)は **`-DAPP_BRIGHT_T_ANY_MIN=1`** を付ける(目安の文字は切り捨ての時になるだけ)。`bright_core.h` は昇順だけ見る(S44 の 421 は通るまま)。
7. `[bl]` は、調整の操作(`cause=adj`)と確認(`cause=prev`)でも、目標が同じでも 1 行出す(`b` と同じ。調整中の 1 回の操作 = 1 行にするため)。`[scr] to=adj` は調整画面を描き直すたびに 1 行(株価・時計と同じ規則)なので、押し続けの 5 回/秒で `[adj]` `[bl]` `[scr]` の 3 行 x 5 = 15 行/秒になる(行キュー 8 行。`drop` を U-B4 で見る)。
8. `bright_adj_leave(b, now_ms)` の `now_ms` は使っていない(設計の署名のまま)。`bright_adj_press` は操作として余白の押下(`ADJ_BTN_NONE`)も 30 秒を数え直す。
9. 調整画面の押下表示は `ui_touch_down`(直前の標本が押下)と、押下確定のボタン番号(`s_adj_btn`)で作る。離しの 3 標本の確定を待たず、最初の離しの標本で戻る。

試験(`bash tests/host/run.sh` 全体 = PASS 41 / FAIL 0 / SKIP 1〔S12 = この環境に libasan が無い。8c 以前から〕/ SUSPECT 0)。H-B4 = S52、H-B5 = S51、H-B6 = S53(C と Python の全画素一致 A0〜A7 = 0 バイト差。8 状態の CRC-32 は `test_ui_adj.c` の `GOLDEN`)、H-B7 の C の部分 = S53、H-B9 の `[adj]` `[scr] to=adj` `a` `n` `+` `-` = S8、結合(U-B4・U-B6・U-B7 のホスト版)= S34 の `adj` `adjstuck`。S49 のプレビュー PNG は目安の文字を直して再生成した。

RX 用 GCC 14.2(`-Og -Wstack-usage=100 -Wall -Wextra`、単独 `-c`。`APP_BRIGHT` 0 / 1): `ui_logic.c` `ui_adj.c` `adj_data.c` `bright_core.c` `ui_render.c` `app_logfmt.c` `app_main.c` は警告なし。スタック(増えた関数): `draw_seq` 80、`applog_fmt_adj` 80、`corner4` 76、`draw_button` 60(`applog_fmt_bl` 96 は 8b から)。ROM(`.o` の text。8b の HEAD との差): `adj_data` 9,331(新規)、`ui_adj` 1,587(新規)、`ui_logic` +693、`bright_core` +643、`app_main` +887、`app_logfmt` +492、`ui_render` +40 = 約 +13,700 バイト(設計の見積 約 +16,000 に 8b の分を含む)。RAM(`.bss`): `app_main` +68(`ui_t` が `ui_ev_t` の x y・調整画面の表示値 2 つ・固着ガードなどで増えた)、`.data` +1(`s_adj_btn`)。`APP_BRIGHT = 0` では `adj_data.o` `ui_adj.o` `bright_core.o` が 0 バイト、`ui_logic.o` は +693(調整画面の分岐は残る)。割り込みの追加なし。

ビルド担当へ: `HardwareDebug` の makefile(`subdir.mk` ほか)に **`ui_adj.c` `adj_data.c`** を足す(e² studio のプロジェクトの更新)。
デバッグ担当へ: `tools/job-runner.ps1` ほかの `tx` の許可文字に **`a`** を足す(`b` `n` `+` `-` `s` は既にある)。U-B4(`a` `n` `+` `-`、`[adj]`・`[scr] to=adj pal=9`・`[bl] cause=adj`、30 秒で `ev=timeout`、調整中に `to=clock` が出ない)・U-B6(長押し。固着は LCD に物を当てて起動)・U-B7(調整中の `x` を無視)・G-B1・V-B2。U-B3 の窓の試験ビルドは `-DAPP_BRIGHT_T_ANY_MIN=1` を付ける。調整中の `[scr]` `[adj]` `[bl]` の行数(押し続けで 15 行/秒)と `drop` を見る。
