# ビルド・デバッグ手順(LLM向け)

最終更新: 2026-11-30

## 0. 状態(重要)

| 項目 | 状態 |
|---|---|
| `tools/build.ps1 -Mode Headless -Clean` | **実行済み・動作確認済み**(2026-11-27〜、末尾の実行ログ)。**ジョブランナー経由の `build` は、ELF の確認が最後の段の完了前に走り、「ELFが見つからない」と誤報することがある。直接実行の結果を採用する** |
| `tools/find-tools.ps1` / `tools/debug.ps1` | 複製元から引き継いだもの。株価ガジェットでは書込みに `rfp-cli`、確認に `tools/serial-read.ps1`・`tools/gdb-run.ps1` を使った(`docs/cli-debug.md`) |

以下の「使い方」は、複製元の `rx72n_gcc` 時点の記述で、フォルダ名だけを直したもの。実際の手順と結果は、末尾の実行ログと `docs/cli-debug.md` を正とする。

## 1. 使い方(PowerShell、ユーザーPCで実行)

```powershell
cd D:\workspace\rx72n\rx72n_stockview
.\tools\find-tools.ps1                 # 必要なexeの場所を探して表示
.\tools\build.ps1 -Mode Headless       # e² studio をヘッドレスで起動してビルド(e² studio を閉じてから)
.\tools\build.ps1 -Mode Make           # 生成済みMakefileを使う。事前に e² studio で1回ビルドしておく
.\tools\debug.ps1                      # E2 Lite で書込み+実行(GDBバッチ)
```

## 2. ビルドの仕組み

| 項目 | 値 |
|---|---|
| ビルド構成 | `HardwareDebug`(出力先 `D:\workspace\rx72n\rx72n_gcc\HardwareDebug`) |
| 成果物 | `HardwareDebug\rx72n_gcc.elf` |
| ヘッドレスの本体 | `e2studioc.exe -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild -data <ワークスペース> -build rx72n_gcc/HardwareDebug` |
| 制約 | 同じワークスペースを開いた e² studio が起動中だとロックで失敗する可能性が高い |
| GUIでの代替 | e² studio のプロジェクトを選び `Ctrl+B`、または金槌アイコン |

## 3. デバッグの仕組み(`rx72n_gcc HardwareDebug.launch` の実設定)

| 項目 | 値 |
|---|---|
| サーバ | `${renesas.support.targetLoc:rx-debug}\e2-server-gdb`(e² studio が持つ支援フォルダ内) |
| サーバ引数 | `.launch` の `com.renesas.cdt.core.serverParam`(`-g E2LITE -t R5F572NN -uConnectionTimeout= 30 -uClockSrcHoco= 1 -uAllowClockSourceInternal= 1 -uUseFine= 1 -uJTagClockFreq= "6.00" ...`) |
| GDB | `rx-elf-gdb -rx-force-isa=v3 -rx-force-double-fpu` |
| 接続先 | `localhost`(ポートは `.launch` に明示なし。既定 `61234` と想定 → **未確認**) |
| 初期コマンド | `monitor set_internal_mem_overwrite 0-645` / `monitor force_rtos_off` |
| 停止位置 | `main` |
| 接続方式 | E2 Lite、FINE=0(JTAG)、JTAGクロック 6.00MHz、供給電圧 3.3V |

`tools/debug.ps1` は `.launch` を毎回読み込んでサーバ引数を取り出すので、e² studio 側で設定を変えても追従する。

## 4. 実行記録(ここに追記する)

| 日付 | コマンド | 結果 | 備考(実際のパス、直した点) |
|---|---|---|---|
| 2026-11-19 22:08 | e² studio GUI: ビルド → デバッグ構成 `rx72n_gcc HardwareDebug` を実行(ユーザー実施) | **E2 Liteでの接続に成功**(ユーザー申告) | DIPスイッチは現状のままで接続できた(位置は不明のまま)。既存の `.launch` のままで接続できたので、JTAG/FINEの食い違いは現状では問題なし。`main` で停止したかなど詳細は未報告 |
| (未実行) | `tools/find-tools.ps1` / `tools/build.ps1` / `tools/debug.ps1` | | 引き続き未検証 |

## 5. うまくいかないとき

| 症状 | 確認すること |
|---|---|
| `find-tools.ps1` で exe が見つからない | e² studio のインストール先(`D:\Renesas\e2stuido`)と、`C:\Users\<user>\.eclipse\com.renesas.platform_download` を探索対象に追加 |
| ヘッドレスビルドが即終了 | e² studio を閉じる。それでも駄目なら `-data` に別ワークスペースを指定し `-import` でプロジェクトを取り込む |
| `make` が見つからない | e² studio 付属の `make.exe` を `find-tools.ps1` の結果から指定 |
| GDBが接続できない | ポート番号を `e2-server-gdb` の出力で確認し `-Port` で指定。E2 Liteの接続(USB)と他のデバッガ起動中でないかを確認 |

## 追記: 2026-11-19 22:48 CLI経由(job-runner)での実行記録

| 日時 | 操作 | 結果 | 備考 |
|---|---|---|---|
| 22:33 | `ping` / `find-tools` | 成功 | e2-server-gdb と rx-elf-gdb の本物は `C:\Users\kkktk\.eclipse\com.renesas.platform_1953403423\DebugComp\RX\`。GCCは `D:\Renesas\GNURX\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\`(フォルダ名は `fo_` が実在)。make は e² studio 付属 `...\mk\make.exe` |
| 22:34 | `build` Headless | 失敗 | e² studio 起動中のロック。起動中は不可 |
| 22:35 | `build` Headless | 失敗(`r_qe_display_rx` が QE_DISPLAY_CONFIGURATION 未定義でコンパイル不可) | QE for Display を使わないなら、SCでコンポーネントを削除する |
| 22:35〜22:44 | 同上 | ランナーが停止 | `e2studioc` がビルド後に終了しない → `build.ps1` に「結果が出て15秒後に強制終了」を追加 |
| 22:47 | `build` Headless(r_qe_display_rx 削除後) | **成功: 0 errors, 0 warnings**(64秒)。`rx72n_gcc.elf` 1,839,068バイト | `.text` 0x8408、`.rodata` 0xbf924(画像3枚はROM)、`.bss` 0x11e8。RAM2 は未使用(フレームバッファは実行時に割当) |
| | 直した点 | | `build.ps1`: `$ErrorActionPreference='Continue'`(exeのstderr警告で止まっていた)、ヘッドレス終了待ちの時間制限。`job-runner.ps1`: 引数は配列ではなくハッシュテーブルで渡す |

## 追記: 2026-11-19 23:2x CLI経由のデバッグ実行記録(job-runner)

| 日時 | 操作 | 結果 | 備考 |
|---|---|---|---|
| 22:56 | `server-start` | 成功 | ポートは**毎回変わる**(61234ではない)。サーバログの `GDB: <port>` を読む |
| 22:57〜23:03 | `gdb`(接続) | 失敗を3段階で修正 | ①0xC0000135 → python3.dll の場所をPATHへ ②引数の空白 ③all-stop で `Could not read registers` → `nonstop:true`。詳細は `docs/cli-debug.md` §7 |
| 23:06 | `gdb` + `nonstop:true`: `load` | **書込み完了**(819,828バイト、64KB/s)。照合は不可(`compare-sections` 失敗) | `monitor set_internal_mem_overwrite 0-645`、`monitor force_rtos_off` を先に実行 |
| 23:07〜23:13 | `server-start` | E2 Lite 初期化失敗 → ユーザーがUSB抜き差し → 復旧 | 原因未確定 |
| 23:14 | `gdb`: MSTPCRC・RAM2 読出し | MSTPCRC=0xffff0000(bit2=0)、RAM2 読み書きOK | プログラム未実行時の値 |
| 23:1x | `gdb`: `monitor reset` | 受理。**走らない**(tick 変化なし) | `continue -a` が必要(未試験) |
| 23:12 | `serial` COM7 | 0バイト(ログ無効で正常) | |

## 追記: 2026-11-20 20:15〜20:18 (JST) UARTログ機能(app_logfmt 新規ほか)のビルド(ビルド担当)

| 時刻(JST) | コマンド(`tools/submit-job.sh`) | 結果 | 備考 |
|---|---|---|---|
| 20:15:33 | `build '{"mode":"Make"}'` | 失敗(exit 1, 0秒) | `make` が PATH に無い。Make モードは `makeExe` と `toolchainBin` が必須(下記) |
| 20:15:54 | `build '{"mode":"Make","makeExe":"D:\\Renesas\\e2stuido\\eclipse\\plugins\\com.renesas.ide.exttools.gnumake.win32.x86_64_4.3.1.v20240909-0854\\mk\\make.exe","toolchainBin":"D:\\Renesas\\GNURX\\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\\rx-elf\\rx-elf\\bin"}'` | **リンク失敗**(6秒) | app_main.c / app_debug.c は**コンパイル成功**。リンクで `applog_fmt_state` `applog_fmt_img` `applog_cmd_parse` `applog_step_index` `applog_fmt_boot` `applog_hb_due` が未定義。原因: 既存の `HardwareDebug/src/app/subdir.mk` と `sources.mk` に `app_logfmt.c` が無い(Make モードは生成済み Makefile をそのまま使い、再生成しない)。失敗したリンクで古い `rx72n_gcc.elf` が消えた(.mot は古いまま残った) |
| 20:17:13 | `build '{"mode":"Headless"}'` | **成功**(70秒、exit 0、`Build Finished. 0 errors, 0 warnings`) | ヘッドレスは Makefile を再生成し、`subdir.mk` に `app_logfmt.c/.lst/.d/.o` が載った。この回は前回の Make で作った app_main/app_debug の .o が再利用されたため、警告は表示されなかった |
| 20:18:03 | `build '{"mode":"Headless","clean":true}'`(警告の全数確認) | **成功**(24秒、exit 0、`0 errors, 6 warnings`) | 全ファイル再コンパイル。以下が最終成果物 |

### 成果物(クリーンビルド 20:18:00 JST = 11:18:00 UTC)
| 項目 | 値 |
|---|---|
| `HardwareDebug/rx72n_gcc.elf` | 1,879,452 バイト、更新 2026-11-20 20:18:00 JST(前回 1,839,068 バイト → +40,384) |
| `HardwareDebug/rx72n_gcc.mot` | 2,527,822 バイト、更新 2026-11-20 20:18:00 JST(前回 2,459,662 バイト → +68,160) |
| `rx-elf-size`(berkeley) | text 839,680 / data 2,876 / bss 10,816 / dec 853,372 |
| `app_logfmt` | `./src/app/app_logfmt.o` が `rx72n_gcc.map` に載り、`.text` に配置(例 0xffc07ab8〜)。newlib の `snprintf` がリンクされた(`vsnprintf` は app_debug が以前から使用) |

### 警告(6件、すべて `-Wstack-usage=100`。`.cproject` の「Warn if stack size exceeds the limit」= 100)
| 区分 | ファイル:行 | メッセージ |
|---|---|---|
| 新規(今回のコード) | `src/app/app_main.c:29` `log_state` | stack usage is 148 bytes |
| 新規 | `src/app/app_main.c:50` `log_img` | stack usage is 124 bytes |
| 新規 | `src/app/app_main.c:86` `app_main` | stack usage is 176 bytes |
| 新規 | `src/app/app_debug.c:145` `app_log_printf` | stack usage is 132 bytes |
| smc_gen(今回のコードではない) | `src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait` | stack usage computation not supported for this target |
| smc_gen | `src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode` | 同上 |

- smc_gen の2件が 2026-11-19 22:47 の「0 warnings」の時にも出ていたかは不明(その時のログは残っていない。`-Wstack-usage=100` が `.cproject` に入ったのは同日 13:46 UTC)。
- `app_logfmt.c` 自体の警告・エラーは無し。`app_logfmt` の関数は 100 バイト以内。
- e² studio は閉じている状態だった(ヘッドレスがロックされずに成功したことで確認)。
- 教訓: **新しい .c を `src/` に足したら、Make モードではなく必ず Headless を使う**(Make は Makefile を再生成しない)。Make モードの実行には `makeExe` / `toolchainBin` の指定が必要。ヘッドレス実行のログ末尾の `Managed Build system manifest file error: ... llvm ...` が出るが、ビルドは成功している(影響なしと見ている。原因は未調査)。

## 追記: 2026-11-20 20:45〜20:47 (JST) UART実装の全面改訂(app_logq 新規、nav_step 追加)のビルド(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 20:45:37 | `ls jobs/inbox`(投入前) | 空 | デバッグ側のジョブなし |
| 20:45:58 | `build '{"mode":"Headless"}'` | **成功**(22秒、exit 0、0 errors, 0 warnings) | 再生成された Makefile に `app_logq.c` が載り、app_logq/app_logfmt/app_debug/app_main/nav_logic ほかを再コンパイル。再コンパイルした app 系ファイルは警告なし |
| 20:46:46 | `build '{"mode":"Headless","clean":true}'` | **成功**(exit 0、0 errors, 2 warnings) | 全再コンパイルでの警告全数確認。警告2件は smc_gen の "stack usage computation not supported for this target"(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)のみ |
| 20:47 | `ls jobs/inbox`(終了後) | 空 | |

### 成果物(クリーンビルド 20:46:58 JST = 11:46:58 UTC)
| 項目 | 値 | 前回(20:18) |
|---|---|---|
| `rx72n_gcc.elf` | 1,896,388 バイト | 1,879,452(+16,936) |
| `rx72n_gcc.mot` | 2,533,766 バイト | 2,527,822(+5,944) |
| text / data / bss | 841,660 / 2,876 / 12,224 | 839,680 / 2,876 / 10,816(text +1,980、bss +1,408) |
| `app_logq.o` | map に載っている(`.text` 0xffc07fa8 付近) | — |

- 前回の `-Wstack-usage=100` 新規4件(app_main.c の log_state / log_img / app_main、app_debug.c の app_log_printf)は**解消**(RX での実コンパイルで警告なし)。app_logfmt / app_logq にも警告なし。

## 追記: 2026-11-20 RFP(Renesas Flash Programmer)での書込み・走行

| 操作 | 結果 | 備考 |
|---|---|---|
| `rfp write`(`-d RX72x -t e2l -if fine -auth id FF…(32桁) -noquery -noprogress -a -run <mot>`) | 合格(約65秒、消去+書込み+ベリファイ、書込み後に走行) | gdb の continue では走らなかったが、RFP の `-run` で走る。詳細は `docs/cli-debug.md` §10 |
| `rfp reset-run`(`-sig -run`) | 合格(約3秒) | gdb 接続で止めた CPU を走らせ直す |
| `serial` COM7 | `[hb] tick=…` 受信(毎秒 +100) | UART の仕様は `docs/design-uart.md` |

## 追記: 2026-11-20 22:52〜22:53 (JST) 画像4枚目(img_03.c 新規追加)のビルド(ビルド担当)

| 時刻(JST) | コマンド(`jobs/inbox` 経由) | 結果 | 備考 |
|---|---|---|---|
| 22:52:29 | 前提確認(`Get-Process` / `runner.alive` / `jobs/inbox`) | OK | e2studio / rfp-cli / e2-server-gdb / rx-elf-gdb 未起動、`runner.alive` 1.2秒前、`inbox` 空 |
| 22:52:54 | `build '{"mode":"Headless"}'` (ジョブ `225254-build`) | **成功**(40秒、exit 0、`0 errors, 2 warnings`) | Makefile 再生成により `smc_gen/` と `src/app/` 全ファイル(`img_03.c` / `images.c` / `app_main.c` 等)をコンパイル・リンク |
| 22:53:49 | `ls jobs/inbox`(終了後) | 空 | |

### 成果物(Headlessビルド 22:53:18 JST)
| 項目 | 値 | 前回(20:46) |
|---|---|---|
| `HardwareDebug/rx72n_gcc.elf` | 2,159,268 バイト (2026-11-20 22:53:18 JST) | 1,896,388 (+262,880) |
| `HardwareDebug/rx72n_gcc.mot` | 3,317,134 バイト (2026-11-20 22:53:18 JST) | 2,533,766 (+783,368) |
| `rx-elf-size` (text / data / bss / dec) | 1,102,784 / 2,876 / 12,224 / 1,117,884 | 841,660 / 2,876 / 12,224 (text +261,124) |
| `g_images` / `g_img_03` (`rx72n_gcc.map`) | `.rodata.g_images` `0xffc0e2d4` (0x10B)、`.rodata.g_img_03` `0xffccd6e4` (0x3fc00B = 261,120B) いずれも ROM 領域 | — |
| RAM2 (`0x00800000`) | 出力セクション配置なし | — |

- 警告は2件のみで、新規の警告・エラーは無し(`src/app/` は 0 warnings)。2件はいずれも既知の `smc_gen` の `-Wstack-usage=100` 非対応警告(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)。


## 追記: 2026-11-21 11:45〜11:47 (JST) 製品デモ v2 P1(RGB565、新規 .c 16個、images.c/img_00..03.c 削除)のビルド(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 11:45:08 | 前提確認(`Get-Process e2studio,e2studioc,make`) | OK | 該当プロセスなし。直前の ELF/MOT は 2026-11-20 22:53:18(2,159,268 / 3,317,134 バイト) |
| 11:45:08 | Windows 直接: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400`(ログ保存) | **成功**(スクリプト全体 111秒、`Build Finished` 11:46:55、ビルド本体 4.6秒、exit 0、`0 errors, 0 warnings`) | **clean は不要だった**。Makefile が再生成され、`gfx.c` `ui_logic.c` `ui_render.c` `ui_layout.c` `ui_gfx_data.c` `ui_bg_*.c`(7) と `app_*.c` `lcd_panel.c` `touch_ft5x.c` の計18ファイルをコンパイル。削除済みの images.h 等を参照する `No rule to make target` は出なかった(古い .d は Makefile 再生成で消えた)。ログ末尾の llvm の manifest エラーは従来どおり(影響なし) |

### 成果物(Headlessビルド 11:46:55 JST)
| 項目 | 値 | 前回(11-20 22:53) |
|---|---|---|
| `HardwareDebug/rx72n_gcc.elf` | 3,261,128 バイト | 2,159,268(+1,101,860。デバッグ情報を含む) |
| `HardwareDebug/rx72n_gcc.mot` | 6,319,566 バイト | 3,317,134 |
| `rx-elf-size`(berkeley) text / data / bss / dec | 2,103,592 / 2,876 / 12,992 / 2,119,460 | 1,102,784 / 2,876 / 12,224 / 1,117,884 |
| ROM 使用(text + data 初期値) | 約 2,106,468 バイト = 4MB の約 50.2%(基準 ≤ 2.4MB を満たす) | 約 1.1MB |
| `.bss` の増分 | +768 バイト(基準 ≤ 1KB を満たす)。`app_debug.s_q`(行キュー)0x818、`app_main.s_ui` 0xa0 ほか。`.bss` 全体の内訳は ELF のセクション `.bss` 0x1dc0(スタック領域 `.r_bsp_*` 別) | — |
| `.data` | 変化なし(2,876)。新規 .c のデータは全て `.rodata`(ROM) | — |

- 背景7枚: `.rodata.ui_bg_*` が各 0x3fc00(261,120 バイト)、`0xffc102d4`〜`0xffdce6d4`。`ui_gfx_data` の数字・形・バー・タグも `.rodata`(ROM、`0xffdce6d4`〜`0xffe015db`)。`.rodata` 合計 0x1f2224(2,040,356)、`ffc0fa50`〜`ffe01c74`。いずれも ROM 領域。
- **RAM2(`0x00800000`、512KB、フレームバッファ用)に出力セクションなし**: `rx-elf-objdump -h`(セクション表に 0x008xxxxx の VMA/LMA が無い。最大の RAM 側は `.bss` 0x740 + 0x1dc0 と `.r_bsp_ustack` 0x2a00+0x1000)と `rx72n_gcc.map`(0x008xxxxx の配置行は `RAM2 0x00800000 0x00080000` のメモリ定義のみ)で確認。`lcd_panel.c` の面0/面1(`LCD_FB0/FB1_ADDR`)は固定番地のまま、リンカは触らない。

### 警告
- **0件**(`Build Finished. 0 errors, 0 warnings`)。新規 .c(`gfx.c`、`ui_logic.c`、`ui_render.c`、`ui_layout.c`、`ui_gfx_data.c`、`ui_bg_*.c`)と変更した `app_main.c` `app_debug.c` `app_logfmt.c` `lcd_panel.c` は `-Wstack-usage=100` を含め警告なし。
- 今回は増分ビルド(smc_gen は再コンパイルされない)なので、既知の smc_gen の2件(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode` の stack usage 非対応)は出ていない。clean ビルドでの全数確認は行っていない。
- 書込み・実機操作は未実施(E2 Lite が PC から見えていない)。

## 追記: 2026-11-21 13:51〜13:52 (JST) 製品デモ v2 P1 の修正後の再ビルド(`ui_logic.c` D1〜D3、`app_main.c` 起動時 uf 1回を捨てる)(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 13:51:04 | 前提確認(`Get-Process e2studio,e2studioc,make`)後、`powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400` | **成功**(スクリプト全体 93秒、`Build Finished` 13:52:33、ビルド本体 4.1秒、exit 0、`0 errors, 0 warnings`) | 該当プロセスなしで開始、終了後も残留なし。コンパイルされたのは `ui_logic.c` と `app_main.c` の2ファイルのみ。clean は不要 |

| 項目 | 今回(13:52:32) | 前回(11:46:55) |
|---|---|---|
| `rx72n_gcc.elf` | 3,261,320 バイト | 3,261,128(+192) |
| `rx72n_gcc.mot` | 6,319,710 バイト(13:52:33) | 6,319,566(+144) |
| text / data / bss | 2,103,640 / 2,876 / 12,992 | 2,103,592 / 2,876 / 12,992(text +48、data・bss 変化なし) |

- 警告 0件(新規なし)。RAM2(`0x00800000` 台)に出力セクションなし(`rx-elf-objdump -h` で VMA が 0x008xxxxx のセクションは 0 個。`.text` 0xf680、`.rodata` 0x1f2224 は ROM)。
- 書込み・実機操作は未実施。

## 追記: 2026-11-21 22:29〜22:33 (JST) CLUT8 実験(`APP_CLUT8_TEST`、新規 .c `clut8_pat.c` `clut8_test.c`)のビルド(ビルド担当、ブランチ feat/clut8-rom)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 22:29:55 | 前提確認(`Get-Process e2studio,e2studioc,make,rfp-cli,e2-server-gdb,rx-elf-gdb`)。`src\app\clut8_sw.h` の `APP_CLUT8_TEST` を **1** に変更 | OK(該当プロセスなし) | 直前の ELF/MOT は 13:52(3,261,320 / 6,319,710 バイト) |
| 22:29:55〜22:31:29 | **実験版(1)**: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400` | **成功**(スクリプト全体 95秒、`Build Finished` 22:31:29、ビルド本体 7.1秒、exit 0、`0 errors, 0 warnings`) | Makefile 再生成。コンパイルされたのは `src/app/` の20ファイル(新規 `clut8_pat.c` `clut8_test.c` を含む)。clean 不要 |
| 22:31:47〜22:33:05 | `clut8_sw.h` を **0** に戻して**製品版(0)**: 同コマンド | **成功**(77秒、`Build Finished` 22:33:05、ビルド本体 4.2秒、exit 0、`0 errors, 0 warnings`) | コンパイルは `clut8_pat.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c`(`board_pins.h` を include)`app_main.c` の5ファイル |

### 成果物
| 項目 | 実験版(1)(22:31:28) | 製品版(0)(22:33:05) | 前回 P1(13:52) |
|---|---|---|---|
| `rx72n_gcc.elf` | 3,312,844 バイト | 3,261,964 バイト | 3,261,320 |
| `rx72n_gcc.mot` | 6,331,654 バイト | 6,319,710 バイト | 6,319,710 |
| `rx-elf-size` text / data / bss | 2,107,616 / 2,880 / 16,444 | **2,103,640 / 2,876 / 12,992** | 2,103,640 / 2,876 / 12,992 |

- **製品版(0)の text/data/bss は P1 最終ビルドと一致**。`.mot` のサイズも P1 と同じ(6,319,710)。`.text` 0xf680、`.rodata` 0x1f2224、`.bss` 0x1dc0 も P1 と同じ。`clut8_pat.o` と `clut8_test.o` は 0 の時 text/data/bss とも 0 バイト。
- 実験版(1)との差: text +3,976、data +4、bss +3,452(`clut8_test` のパレット等。`g_c8_mde` は `.bss` に配置)。ELF のサイズ差はデバッグ情報。
- **RAM2(`0x00800000`、512KB)に出力セクションなし**(両ビルドとも): `rx-elf-objdump -h` で VMA が 0x008xxxxx のセクションは 0 個、`rx72n_gcc.map` に 0x008xxxxx の配置行なし。面A/B(`LCD_C8_FB_A_ADDR` = 0x00800000、`LCD_C8_FB_B_ADDR` = 0x00822000)は実験コードが固定番地で使う(リンカは触らない)。実験版(1)の `.text` 0x104e8、`.rodata` 0x1f2344、`.bss` 0x2b3c は ROM / 内蔵RAM側。
- 警告・エラー: 両ビルドとも **0件**(新規 .c `clut8_pat.c` `clut8_test.c` 由来も 0)。増分ビルドなので smc_gen の既知2件(stack usage)は出ていない。ログ末尾の llvm manifest エラーは従来どおり(影響なし)。
- 注意: ヘッドレスビルドは `.settings/com.renesas.smc.generationsetting.properties` と `.settings/com.renesas.smc.tools.swcomponent.fit.properties` のタイムスタンプ行だけを書き換える(`git status` で M になる。内容の変化なし)。
- **退避した成果物**(`jobs/` は git 管理外): 実験版 = `jobs\c8build\clut8exp\`(`rx72n_gcc.elf` `.mot` `.map`)、製品版 = `jobs\c8build\product\`(同3点)。ビルドログ = `jobs\c8build\build1.log`(実験)、`build0.log`(製品)。`HardwareDebug\` の現在の中身は製品版(0)。
- 最後の `clut8_sw.h` の `APP_CLUT8_TEST` = **0**(`git status` では未追跡の新規ファイル)。書込み・実機操作は未実施。

## 追記: 2026-11-22 10:04〜10:07 (JST) P2b(製品 UI の CLUT8 化。背景・ui_gfx_data・ui_layout の入れ替え、gfx/ui_render/lcd_panel/app_main の変更)のビルド(ビルド担当、ブランチ feat/clut8-rom)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 10:04:54 | 前提確認(e2studio / e2studioc のプロセス無し)、`src\app\clut8_sw.h` の `APP_CLUT8_TEST` = **0** を確認(変更なし) | OK | 直前の ELF/MOT は 2026-11-21 23:31(3,261,964 / 6,319,710 バイト、P1 + 実験コード 0) |
| 10:04:54〜10:06:29 | Windows 直接: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400`(ログ = `jobs\c8build\p2b\build.log`) | **成功**(スクリプト全体 97秒、`Build Finished` 10:06:29、ビルド本体 4.9秒、exit 0、`0 errors, 0 warnings`) | Makefile 再生成。コンパイルされたのは `src/app/` の16ファイル(`gfx.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c` `ui_bg_*.c`(7) `app_main.c` `ui_layout.c` `ui_render.c` `ui_logic.c` `ui_gfx_data.c`)。新規 .c なし。clean 不要。ログ末尾の llvm manifest エラーは従来どおり(影響なし) |

### 成果物(Headlessビルド 10:06:29 JST)
| 項目 | P2b(今回) | P1 最終(13:52、11-21) |
|---|---|---|
| `rx72n_gcc.elf` | 2,334,708 バイト | 3,261,964(23:31 の製品版 0 も同じ) |
| `rx72n_gcc.mot` | 3,513,430 バイト | 6,319,710 |
| `rx-elf-size`(berkeley) text / data / bss / dec | **1,168,212 / 2,876 / 12,992 / 1,184,080** | 2,103,640 / 2,876 / 12,992 |
| ROM(text + data) | **1,171,088**(見込み 約 1,171,000 とほぼ一致) | 2,106,516 |

### 確認基準との比較
| 基準 | 結果 |
|---|---|
| text + data ≤ 1,200,000 | **満たす**(1,171,088、余裕 28,912) |
| P1(2,106,516)から 900,000 以上減 | **満たす**(−935,428) |
| `.bss` の増加 ≤ 64 | **満たす**(増加 0。12,992 のまま) |

- セクション(`rx-elf-objdump -h`): `.text` 0xf8c8(P1 は 0xf680、+584)、`.rodata` 0x10d9d8(1,104,344。P1 は 0x1f2224)、`.data` 0x73c(変化なし)、`.bss` 0x1dc0(変化なし)。`ui_bgi_home` は `.rodata` の `0xffc5014c`(ROM)。
- **RAM2(`0x00800000`、512KB)に出力セクションなし**: `rx-elf-objdump -h` で VMA/LMA が 0x008xxxxx のセクションは 0 個。`rx72n_gcc.map` の 0x008xxxxx は `RAM2 0x00800000 0x00080000` のメモリ定義の行のみ。8bpp の面(面0 `0x00800000`、面1 `0x00822000`、各 139,264 バイト)は固定番地で、リンカは触らない。
- 警告・エラー: **0件**(P2b で変更・再生成した全ファイル、`-Wstack-usage=100` を含む)。増分ビルドのため smc_gen の既知2件(stack usage 非対応)は出ていない(clean ビルドでの全数確認は未実施)。
- `.settings/com.renesas.smc.generationsetting.properties` と `com.renesas.smc.tools.swcomponent.fit.properties` のタイムスタンプ行(`#Sun Nov 22 10:06:20 JST 2026`)をビルドが書き換えた(内容の変化なし。既に git 上 M)。
- **退避した成果物**(`jobs/` は git 管理外): `jobs\c8build\p2b\`(`rx72n_gcc.elf` `.mot` `.map` `build.log`)。`HardwareDebug\` の現在の中身も P2b。書込み・実機操作は未実施。

## 追記: 2026-11-25 10:52〜10:53 (JST) Wi-Fi 試作(`APP_WIFI_TEST`、新規 .c `wifi_at.c` `wifi_core.c`、SC 再生成後の初ビルド)のビルド(ビルド担当、ブランチ feat/clut8-rom)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 10:52:02 | 前提確認(e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し)。`src\app\wifi_sw.h` の `APP_WIFI_TEST` を 0 → **1** に変更(`wifi_secret.h` は存在。開いていない) | OK | 直前の ELF/MOT は 2026-11-22 10:06(P2b、2,334,708 / 3,513,430 バイト) |
| 10:52:02〜10:53:15 | **試作版(1)**: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400`(ログ = `jobs\wifibuild\test\build.log`) | **成功**(スクリプト全体 73秒、`Build Finished` 10:53:12、ビルド本体 3.6秒、exit 0、`0 errors, 0 warnings`) | Makefile 再生成。コンパイルは14ファイル: smc_gen の7(`r_sci_rx.c` `r_sci_rx_dmaca.c` `r_sci_rx_dtc.c` `r_sci_rx72n.c` `r_sci_rx72n_data.c` `r_sci_rx_pinset.c` `Pin.c`)+ app の7(新規 `wifi_at.c` `wifi_core.c`、`app_main.c` `app_debug.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c`)。clean ではない |
| 10:53:30〜10:53:55 | `wifi_sw.h` を **0** に戻して**製品版(0)**: 同コマンド(ログ = `jobs\wifibuild\product\build.log`) | **成功**(25秒、`Build Finished` 10:53:50、ビルド本体 1.2秒、exit 0、`0 errors, 0 warnings`) | コンパイルは `wifi_at.c` `wifi_core.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c` `app_main.c` の6ファイル(`wifi_sw.h` を include するもの) |

### 成果物
| 項目 | 試作版(1)(10:53:12) | 製品版(0)(10:53:50) | P2b 最終(2026-11-22 10:06) |
|---|---|---|---|
| `rx72n_gcc.elf` | 2,386,572 バイト | 2,335,076 | 2,334,708 |
| `rx72n_gcc.mot` | 3,529,526 バイト | 3,513,382 | 3,513,430 |
| `rx-elf-size` text / data / bss | 1,173,580 / 2,876 / 19,264 | **1,168,196 / 2,876 / 18,368** | 1,168,212 / 2,876 / 12,992 |

- **製品版(0)と P2b の差の内訳**: text −16(SC 再生成の影響と推定。`.text` 0xf8b8 vs 0xf8c8。`.rodata` は 0x10d9d8 で完全に一致、`.data` 0x73c も同じ)、data 0、**bss +5,376**(`.bss` 0x1dc0→0x32c0。SCI1 のバッファ `SCI_CFG_CH1_TX_BUFSIZ` 2048 / `RX_BUFSIZ` 3500 が入った SC 再生成の効果。見込みの約 5.4KB と一致)。**`wifi_at.o` `wifi_core.o` は製品版(0)で text/data/bss とも 0 バイト**。つまり Wi-Fi 試作のコードによる ROM・RAM の差は 0。
- 試作版(1)と製品版(0)の差: text +5,384(`wifi_at.o` 1,156 + `wifi_core.o` 4,242 + `app_main.c` の呼び出しなど)、bss +896(`wifi_at.o` の bss 926 が主)。試作版(1)の `.text` 0x10a08、`.rodata` 0x10dd90、`.bss` 0x3640。
- **RAM2(`0x00800000`、512KB)に出力セクションなし**(両ビルドとも): `rx-elf-objdump -h` で VMA/LMA が 0x008xxxxx のセクションは 0 個。`rx72n_gcc.map` の 0x008xxxxx は `RAM2 0x00800000 0x00080000` のメモリ定義の行のみ(製品版で確認、試作版は objdump のみ)。
- 警告・エラー: 両ビルドとも **0件**。今回の変更由来(`wifi_at.c` `wifi_core.c` `app_main.c` 等)も、**SC 再生成由来の smc_gen 7ファイル(試作版ビルドで再コンパイル)も 0件**(`-Wstack-usage=100` を含む)。clean ビルドではないので、再コンパイルされていない smc_gen のファイルの警告は未確認。ログ末尾の llvm manifest エラーは従来どおり(影響なし)。
- **秘密の確認**: 両ビルドログに `wifi_secret` の文字列も include の内容も出ていない(`Building file:` の行だけ。ヘッドレスのログに `wifi_secret` は 0 件)。値の grep は未実施(していない)。**試作版(1)の ELF・MOT・map には `wifi_secret.h` の SSID・パスワードが平文で入っている**(設計 §21.5)。他人に渡さない・`jobs\` の外に出さない。製品版(0)には入らない(`wifi_at.o` が空)。
- `.settings/com.renesas.smc.generationsetting.properties` と `com.renesas.smc.tools.swcomponent.fit.properties` のタイムスタンプ行(`#Wed Nov 25 10:53:46 JST 2026`)をビルドが書き換えた(内容の変化なし。既に git 上 M)。
- **退避した成果物**(`jobs/` は git 管理外): 試作版 = `jobs\wifibuild\test\`(`rx72n_gcc.elf` `.mot` `.map` `build.log`)、製品版 = `jobs\wifibuild\product\`(同4点)。`HardwareDebug\` の現在の中身は製品版(0)。
- 最後の `wifi_sw.h` の `APP_WIFI_TEST` = **0**。書込み・実機操作は未実施。

## 追記 2026-11-25 12:55〜12:56 (JST) Wi-Fi 試作 AT 1.1.3.0 向け修正版のビルド(試作版(1)→製品版(0)、ブランチ feat/clut8-rom)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 12:55:27 | 前提確認: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`wifi_sw.h` の `APP_WIFI_TEST` を 0 → 1 に変更 | OK | `wifi_secret.h` は開かず、内容は確認していない |
| 12:55:27〜12:55:29 | Windows 直接: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400`(ログ = `jobs\wifibuild\test\build.log`) | **成功**(exit 0、`Build Finished` 12:55:29、0 errors, 0 warnings、所要 24.6 秒) | 再コンパイルは `wifi_at.c` `wifi_core.c` `app_main.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c` の 6 ファイル。smc_gen は再コンパイルされていない |
| 12:56:00 | `wifi_sw.h` の `APP_WIFI_TEST` を 1 → 0 に戻す | OK | |
| 12:56:00〜12:56:15 | 同上の build.ps1 Headless(ログ = `jobs\wifibuild\product\build.log`) | **成功**(exit 0、`Build Finished` 12:56:15、0 errors, 0 warnings、所要 24.6 秒) | 再コンパイルは `wifi_at.c` `wifi_core.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c` `app_main.c` の 6 ファイル |

### 成果物
| 項目 | 試作版(1)(12:55:29) | 製品版(0)(12:56:15) | 前回の製品版(2026-11-25 10:53:50) |
|---|---|---|---|
| `rx72n_gcc.elf` | 2,402,184 バイト | 2,335,076 バイト | 2,335,076 |
| `rx72n_gcc.mot` | 3,534,446 バイト | 3,513,382 バイト | 3,513,382 |
| `rx-elf-size` text / data / bss | 1,175,216 / 2,876 / 19,264 | **1,168,196 / 2,876 / 18,368** | 1,168,196 / 2,876 / 18,368 |

- 製品版は前回と**完全一致**(text / data / bss とも)。`wifi_at.o` と `wifi_core.o` の text / data / bss は製品版で 0(`rx-elf-size` で確認)。
- 試作版の `wifi_at.o` は text 1,147 / bss 938、`wifi_core.o` は text 5,887 / bss 0。
- RAM2(`0x00800000` 台)に出力セクションは無い(`rx-elf-objdump -h` で VMA が `0x008xxxxx` のセクションは試作版・製品版とも 0 個。RAM2 はリンカスクリプトのメモリ定義のみ)。

### 警告・エラー
- 両ビルドとも **0 件**(`0 errors, 0 warnings`)。`-Wstack-usage=100` の警告も出ていない。
- smc_gen は今回再コンパイルされていないため、既知の smc_gen の stack usage 警告 2 件(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)は今回のログでは確認していない(clean ビルドは未実施)。
- ログ末尾の llvm manifest エラー(`Managed Build system manifest file error: ... llvm ...`)は従来どおり。ビルド結果には影響なし。

### 秘密情報の確認
- ビルドログ(`build.log` `headless_stdout.log`)に `wifi_secret` の文字列は無い(`Building file:` 行のみ)。ログの中身は SSID・パスワードの値を含まない。
- **試作版(1)の `rx72n_gcc.elf` `.mot` `.map` には `wifi_secret.h` の SSID・パスワードが平文で入っている可能性がある**(設計 §21.5 のとおり)。`jobs\wifibuild\test\` は git 管理外だが、外部へ渡さないこと。製品版(0)の成果物には入っていない(`wifi_at.o` `wifi_core.o` が空)。値の grep は未実施。

### 退避した成果物
- 試作版 = `D:\workspace\rx72n\rx72n_gcc\jobs\wifibuild\test\`(`rx72n_gcc.elf` `rx72n_gcc.mot` `rx72n_gcc.map` `build.log` `headless_stdout.log`)
- 製品版 = `D:\workspace\rx72n\rx72n_gcc\jobs\wifibuild\product\`(同上)
- `HardwareDebug\` の現在の中身は製品版(0)。

### 注意
- `.settings/com.renesas.smc.generationsetting.properties` と `com.renesas.smc.tools.swcomponent.fit.properties` のタイムスタンプ行をビルドが書き換えた(内容は変化なし。既に git 上 M)。
- 書込み・実機操作・COM ポート・rfp-cli・gdb は未実施。
- 最後の `wifi_sw.h` の `APP_WIFI_TEST` = **0**。`APP_WIFI_AUTOSTART` は 0 のまま。

## 追記: 2026-11-25 14:10〜14:12 (JST) 天気・気温取得 第1段階(新規 `wx_core.c` `wx_core.h`、変更 `wifi_core.c` `wifi_at.c` `wifi_sw.h`)のビルド(ビルド担当、ブランチ feat/wifi-at-prototype の作業ツリー)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 14:10 | 前提確認(e2studio / e2studioc のプロセス無し)。`src\app\wifi_sw.h` の `APP_WIFI_TEST` 0 → 1 | OK | `wifi_secret.h` は開いていない・内容は確認していない |
| 14:10〜14:11:03 | Windows 直接: `powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Mode Headless -TimeoutSec 400`(ログ = `jobs\wxbuild\test\build.log`) | **成功**(スクリプト 27秒、`Build Finished` 14:11:03、exit 0、`0 errors, 0 warnings`) | Makefile 再生成。再コンパイルは `wx_core.c` `wifi_core.c` `wifi_at.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c` `app_main.c` の7ファイル。clean ではない |
| 14:11:17〜14:11:44 | `wifi_sw.h` の `APP_WIFI_TEST` 1 → 0 に戻して同コマンド(ログ = `jobs\wxbuild\product\build.log`) | **成功**(`Build Finished` 14:11:44、exit 0、`0 errors, 0 warnings`) | 再コンパイルは上と同じ7ファイル |

### 成果物
| 項目 | 試作版(1)(14:11:03) | 製品版(0)(14:11:44) | 前回の製品版(2026-11-25 12:56) |
|---|---|---|---|
| `rx72n_gcc.elf` | 2,463,288 バイト | 2,335,388 バイト | 2,335,076 |
| `rx72n_gcc.mot` | 3,556,734 バイト | **3,513,382 バイト** | 3,513,382 |
| `rx-elf-size` text / data / bss | 1,182,648 / 2,876 / 20,928 | **1,168,196 / 2,876 / 18,368** | 1,168,196 / 2,876 / 18,368 |

- 製品版(0)の text / data / bss と `.mot` のサイズは前回と**完全一致**。`.elf` だけ +312 バイト(ロードされない部分の差。原因は未確認。text / data / bss と `.mot` が変わっていないので、ROM・RAM への影響は無い)。
- `wx_core.o` `wifi_core.o` `wifi_at.o` の製品版(0)の text / data / bss は**すべて 0**(`rx-elf-size` で確認)。
- 試作版(1)の各オブジェクト: `wx_core.o` text 5,221 / data 0 / bss 0、`wifi_core.o` text 7,759 / data 0 / bss 0、`wifi_at.o` text 1,531 / data 0 / bss 2,555。
- RAM2(`0x00800000` 台)に出力セクションは無い(両ビルドとも `rx-elf-objdump -h` で VMA が 0x008xxxxx のセクションは 0 個)。

### 警告・エラー
- 両ビルドとも **0 件**(`0 errors, 0 warnings`)。`-Wstack-usage=100` の警告も出ていない。
- smc_gen は再コンパイルされていないため、既知の smc_gen の stack usage 警告 2 件は今回のログでは未確認(clean ビルドは未実施)。
- ログ末尾の llvm manifest エラーは従来どおり。ビルド結果には影響なし。

### 秘密情報の確認
- 試作版(1)の `rx72n_gcc.elf` `.mot` `.map` には `wifi_secret.h` の SSID・パスワードが平文で入っている可能性がある(設計 §21.5)。値の grep は未実施(していない)。`jobs\wxbuild\test\` は git 管理外だが、外部へ渡さないこと。
- 製品版(0)の成果物には入っていない(`wifi_at.o` `wifi_core.o` `wx_core.o` が空)。

### 退避した成果物
- 試作版 = `D:\workspace\rx72n\rx72n_gcc\jobs\wxbuild\test\`(`rx72n_gcc.elf` `rx72n_gcc.mot` `rx72n_gcc.map` `build.log`)
- 製品版 = `D:\workspace\rx72n\rx72n_gcc\jobs\wxbuild\product\`(同上)
- `HardwareDebug\` の現在の中身は製品版(0)。

### 注意
- `.settings/com.renesas.smc.generationsetting.properties` と `com.renesas.smc.tools.swcomponent.fit.properties` のタイムスタンプ行をビルドが書き換えた可能性がある(内容は変化なし。既に git 上 M)。
- 書込み・実機操作・COM ポート・rfp-cli・gdb は未実施。
- 最後の `wifi_sw.h` の `APP_WIFI_TEST` = **0**。`APP_WX` と `APP_WIFI_AUTOSTART` は 0 のまま(変更していない)。
## 追記: 2026-11-25 18:10〜18:12 (JST) 天気・時刻同期を含む製品版のビルド(ビルド担当、ブランチ feat/wifi-at-prototype)

前提: e2studio / e2studioc のプロセス無し。`src\app\wifi_sw.h` の `APP_WX` を 0 → 1 → 0 に切り替えた(`APP_WIFI_TEST` と `APP_WIFI_AUTOSTART` は 0 のまま。最後は `APP_WX` = 0)。`wifi_secret.h` は開いていない・内容を出力していない。成果物(ELF/MOT/MAP)に SSID・パスワードが入りうるため、`jobs\wxbuild\` の外へは出していない。

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 18:10:51〜18:11:46 | `tools\build.ps1 -Mode Headless -TimeoutSec 400`(`APP_WX` = 1) | **成功**(Build Finished. 0 errors, 0 warnings。exit 0) | `rx-elf-size`: text 1,197,408 / data 2,876 / bss 20,928。ROM(text + data)= **1,200,284**(基準 ≤ 1,250,000 を満たす。見積 約 1,201,000 と一致) |
| 18:12:03〜18:12:32 | 同上(`APP_WX` = 0 に戻して再ビルド) | **成功**(0 errors, 0 warnings。exit 0) | text 1,182,612 / data 2,876 / bss 18,368。ROM = 1,185,488 |

### サイズと基準との比較

| 項目 | 結果 |
|---|---|
| 製品版(`APP_WX` = 1)の text + data ≤ 1,250,000 | 満たす(1,200,284、余裕 49,716) |
| `.bss` の増加(対 `APP_WX` = 0 の 18,368) | +2,560(見積 約 +2.6KB と一致) |
| 従来版(`APP_WX` = 0)と前回 P2b+Wi-Fi 記録(text 1,168,196)との差 | text +14,416(見積の +約 18,000 より小さい。UI の差分は計測値の通り。要因は未分解) |
| `wifi_at.o` / `wifi_core.o` / `wx_core.o`(`APP_WX` = 1) | text / data / bss = 1,680 / 0 / 2,534、7,791 / 0 / 0、5,221 / 0 / 0 |
| `app_main.o`(`APP_WX` = 1) | text / data / bss = 2,590 / 0 / 567 |
| `wifi_at.o` / `wifi_core.o` / `wx_core.o`(`APP_WX` = 0) | 全て 0 / 0 / 0 |

### 警告・エラー

- 両ビルドとも **0 errors, 0 warnings**(`-Wstack-usage=100` の警告も出ていない)。
- 毎回出る `Managed Build system manifest file error: ... llvm ... includeFileDir.cpp` は前回までと同じ既知のマニフェストメッセージで、ビルド結果には影響しない。

### RAM2(0x00800000 台)

- `rx-elf-objdump -h`: VMA が 0x008xxxxx の出力セクションは **0 個**(両ビルドとも)。
- `rx72n_gcc.map` の 0x008xxxxx は `RAM2 0x00800000 0x00080000` のメモリ定義の行のみ。

### 成果物(`jobs` は git 管理外。SSID・パスワードを含みうるので外へ出さない)

- 製品版(`APP_WX` = 1): `D:\workspace\rx72n\rx72n_gcc\jobs\wxbuild\prod_wx\`(`rx72n_gcc.elf` 2,492,756 バイト、`rx72n_gcc.mot` 3,601,006 バイト、`rx72n_gcc.map`、`build.log`(要約版))
- 従来版(`APP_WX` = 0): `D:\workspace\rx72n\rx72n_gcc\jobs\wxbuild\prod_base\`(`rx72n_gcc.elf` 2,356,604 バイト、`rx72n_gcc.mot` 3,556,630 バイト、`rx72n_gcc.map`、`build.log`(要約版))
- `HardwareDebug\` の中身は従来版(`APP_WX` = 0)。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。

## 追記: 2026-11-27 09:58〜10:01 (JST) 新プロジェクト rx72n_stockview の初ビルド(ビルド担当)

### 前提と取り込み(新プロジェクト特有の手順)
| 時刻(JST) | 操作 | 結果 | 備考 |
|---|---|---|---|
| 09:58 | 前提確認(e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し) | OK | `jobs\` は無かった |
| 09:58 | `tools\start-runner.cmd` を最小化で起動(`cmd /c`) | 成功 | `jobs\runner.alive` 更新を確認。ランナーは起動したまま |
| 09:58〜09:59(時刻未記録) | 取り込み: `e2studioc.exe -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild -data D:\workspace\rx72n -import D:\workspace\rx72n\rx72n_stockview`(ログ = `rx72n_stockview\jobs\import-headless.log`) | 成功 | ログに「'rx72n_stockview' をオープンしています」。ビルドは走らず、150秒以内にプロセスは終了した(終了コードは PowerShell 側で取れず空。登録フォルダの作成で成功を確認) |

- **取り込みが必要だった理由**: `D:\workspace\rx72n\.metadata\.plugins\org.eclipse.core.resources\.projects\` に登録されていたのは `rx72n_gcc` だけだった。未登録のプロジェクトは `-build` が通らない。取り込みは追加のみで、`rx72n_gcc` の登録は残っている(取り込み後も `.projects\rx72n_gcc` が存在することを確認)。
- 取り込み後、`.projects\rx72n_stockview` が作られた。
- **名前**: `tools/build.ps1`(`$Project` 既定値 `rx72n_stockview`)、`tools/job-runner.ps1`(`$Project` 既定値 `D:\workspace\rx72n\rx72n_stockview`)、`tools/submit-job.sh` はいずれも新プロジェクト名で動く。`rx72n_gcc` を指す箇所はスクリプトに無い(`.cproject` の `src/rx72n_gcc.o` はソースファイル名で、仕様どおり)。
- **取り込み直後の初回ビルドの注意**: 取り込み直後のヘッドレスは先に「クリーンのみのビルド」を走らせ、`make -r clean` が `No rule to make target 'clean'` で失敗して `1 errors` を出す。その後の `all` ビルドは成功し、最終の結果は `0 errors`。2回目以降は出ない(ただし、ここで出た 1 errors は最終結果ではない)。

### ビルド(ジョブランナー経由、`tools/submit-job.sh build '{"mode":"Headless"}' 400`)
| 時刻(JST) | 構成 | 結果 | 備考 |
|---|---|---|---|
| 09:59:39〜10:00:14 | 既定(`APP_WIFI_TEST` = 0、`APP_WIFI_AUTOSTART` = 0、`APP_WX` = 0) | **成功**(exit 0、34秒) | `Build Finished. 0 errors, 2 warnings`。警告は既知の smc_gen の stack usage 非対応2件(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)。clean 相当の全再コンパイル(新規の取り込み) |
| 10:00:24〜10:00:48 | 試験(`APP_WIFI_TEST` = 1、`APP_WIFI_AUTOSTART` = 1) | **成功**(exit 0、22秒) | `Build Finished. 0 errors, 0 warnings`。再コンパイルは7ファイル(`clut8_test.c` `lcd_panel.c` `touch_ft5x.c` `app_main.c` `wifi_at.c` `wx_core.c` `wifi_core.c`)。smc_gen は増分で再コンパイルなし |
| 10:00:48 | `src\app\wifi_sw.h` の 2 値を (0) に戻す | 確認済み | `git diff -- src/app/wifi_sw.h` が 0 行(コミットされる値は 0)。`APP_WX` は 0 のまま |

### 成果物
| 項目 | 既定(10:00:11) | 試験(10:00:45、現在の `HardwareDebug` の中身) |
|---|---|---|
| `rx72n_stockview.elf` | 2,357,128 バイト | 2,496,516 バイト |
| `rx72n_stockview.mot` | 3,556,642 バイト | 3,603,354 バイト |
| `rx-elf-size` text / data / bss | 1,182,612 / 2,876 / 18,368 | 1,198,184 / 2,876 / 22,592 |
| ROM(text + data) | 1,185,488 | 1,201,060 |
| 構成の証拠 | `_wifi_test_main` 0 件 | `_wifi_test_main` 1 件(`ffc0b518 T`) |

- 既定の `text / data / bss` は、2026-11-25 の `APP_WX` = 0 の製品版の記録(1,182,612 / 2,876 / 18,368)と一致。
- 証拠の確認は `rx-elf-nm.exe`(`D:\Renesas\GNURX\GCC_for_Renesas_RX 8.3.0.202411-GNURX-ELF\rx-elf\rx-elf\bin\` にあるもの。プロジェクトのツールチェーン 14.2 は `jobs/tools.json` に未登録。シンボルを読むだけのため使用)。既定の ELF のコピーは確認後に削除した。
- RAM2(`0x00800000` 台)の出力セクションは未確認(この手順では `objdump` を実行していない)。

### 秘密情報
- 試験の ELF・MOT には `wifi_secret.h` の SSID・パスワードが平文で入っている想定(設計 §21.5)。値の確認はしていない(`wifi_secret.h` は開いていない)。ビルドログ本文に SSID・パスワードらしい値は見えなかった(目視のみ。grep は未実施)。
- `HardwareDebug\` の中身は試験版(`APP_WIFI_TEST` = 1)のまま。外へ渡さないこと。

### 注意
- ヘッドレスビルドが `.settings/com.renesas.smc.generationsetting.properties`、`.settings/com.renesas.smc.tools.swcomponent.fit.properties` のタイムスタンプ行を書き換えた(内容の変化なし)。`.settings/language.settings.xml` も `git status` で M になった(ビルドが書いたもの。内容の確認は未実施)。
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。ランナーは起動したまま。

## 追記: 2026-11-27 10:52 (JST) 表示 Phase 1(株価画面の描画。旧 UI 削除後)のビルド(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 10:52:02 | 前提確認(e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し)。`jobs\runner.alive` 10:52:13(新しい)。`src\app\wifi_sw.h` `clut8_sw.h` の既定値を確認(変更なし、すべて 0) | OK | `wifi_secret.h` は開いていない |
| 10:52:22〜10:52:47 | `tools/submit-job.sh build '{"mode":"Headless"}' 400`(ジョブ `105223-build`、exit 0、ジョブ時間 24 秒) | **成功**(`Build Finished. 0 errors, 0 warnings`) | 増分ビルド。再コンパイルは 13 ファイル(`ui_gfx_data.c` `ui_layout.c` `ui_preview.c` `ui_logic.c` `ui_render.c` `ui_strips.c` `lcd_panel.c` `touch_ft5x.c` `app_main.c` `clut8_test.c` `wifi_at.c` `wifi_core.c` `wx_core.c`)。Makefile は再生成され、`No rule to make target` は出ていない。smc_gen は再コンパイルなし |

### 成果物(10:52:43)
| 項目 | 今回(既定) | 前回の既定(2026-11-27 10:00) |
|---|---|---|
| `HardwareDebug\rx72n_stockview.elf` | 1,607,416 バイト(10:52:43) | 2,357,128 |
| `HardwareDebug\rx72n_stockview.mot` | 1,448,106 バイト(10:52:43) | 3,556,642 |
| `rx-elf-size` text / data / bss | **479,768 / 2,876 / 18,368** | 1,182,612 / 2,876 / 18,368 |
| ROM(text + data) | 482,644 | 1,185,488 |

- text は約 703 KB 減。`rx-elf-objdump -h` で `.rodata` が 0x6658c(約 418 KB)。前回は 0x10d9d8 で、旧デモの画像データが消えた分と見込む(内訳の厳密な分解は未実施)。`.data` 2,876、`.bss` 18,368 は前回と同じ。
- RAM2(`0x00800000` 台)の出力セクションは **0 個**(`rx-elf-objdump -h`)。
- 警告: 今回の増分ビルドは **0 件**。`-Wstack-usage=100` の警告も出ていない。前回の 10:00 の clean 相当ビルドで出た smc_gen の 2 件(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`、いずれも "stack usage computation not supported for this target")は、今回は再コンパイルされていないため未確認。
- 注意: `.settings/...` のタイムスタンプ行をビルドが書き換えた可能性がある(内容の変化なし)。ログ末尾の llvm manifest エラーは従来どおり(影響なし)。

### シンボル確認(`rx-elf-nm`、14.2.0.202607 のもの)
- `_ui_render`(`T`)、`_ui_init` `_ui_update` `_ui_set_view` などの `ui_*`、`_gfx_*`、`_lcd_*`、`_app_main` は入っている。
- **旧 UI の関数が残っている**: `_nav_init` `_nav_update` `_nav_step` `_nav_index` `_nav_move` `_nav_act`(計 6 シンボル)。原因は `src/app/nav_logic.c` が `subdir.mk` に載ったままで、`src/app/app_main.c:13` が `nav_logic.h` を include していること(`app_main.c:194` の `nav_sample_t` も使用)。**コーディング担当への差し戻し**: 旧 UI の残り(`nav_logic.c/.h`、`touch_decode.h` `touch_ft5x.h` `ui_logic.h` からの参照、`tests/host/test_nav*.c`)を整理する必要がある。
- `_wifi_` `_wx_` `_clut8_` のシンボルは 0 件(既定構成どおり)。

### プレビュー構成(`APP_STK_PREVIEW`)のビルド: **未実施**
- 切り替えの場所: `src/app/ui_assets.h`(生成物。先頭に「手で編集しない」。`#ifndef APP_STK_PREVIEW` で既定 `(0)`)。生成元は `tools/gen_stock_assets.py` の 861 行付近(`t += "#ifndef APP_STK_PREVIEW ..."`)。
- `wifi_sw.h` のような手書きヘッダーの切り替え口は無い。ヘッドレスビルドは `-D` を渡せないため、手で `ui_assets.h` を書き換える方法は取らなかった(builder の禁止事項)。
- 必要な作業(設計役またはコーディング担当へ): (a) `tools/gen_stock_assets.py` の既定値を切り替えられる形にする(例: 環境変数や専用の手書き設定ヘッダー)、または (b) プレビュー用のビルド設定を用意する。その後、生成し直してからプレビュー構成でビルドする。

### 退避・後始末
- 切り替えた値は無し(`wifi_sw.h` `clut8_sw.h` は未変更)。`HardwareDebug\` の中身は既定構成の ELF/MOT。
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。ランナーは起動したまま。

## 追記: 2026-11-27 12:54〜12:56 (JST) プレビュー構成(`APP_STK_PREVIEW` = 1)のビルド(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 12:54:45 | 前提確認(e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し)。`jobs\runner.alive` 12:54:45(新しい) | OK | `wifi_secret.h` は開いていない |
| 12:54:51 | `src\app\wifi_sw.h` の `APP_STK_PREVIEW` を (0) → (1) | OK | この 1 行だけ変更 |
| 12:54:51〜12:56:07 | `tools/submit-job.sh build '{"mode":"Headless"}' 400`(ジョブ `125451-build`、exit 0、ジョブ時間 74 秒、経過 1 分 17 秒) | **成功**(`Build Finished. 0 errors, 0 warnings`、12:56:04) | Makefile 再生成。再コンパイルは 12 ファイル(`ui_layout.c` `ui_preview.c` `wifi_at.c` `wx_core.c` `wifi_core.c` `ui_gfx_data.c` `ui_render.c` `clut8_test.c` `lcd_panel.c` `touch_ft5x.c` `app_main.c` `ui_strips.c`)。smc_gen は再コンパイルなし。ログ末尾の llvm manifest エラーは従来どおり(影響なし) |
| 12:56:0x | `src\app\wifi_sw.h` の `APP_STK_PREVIEW` を (1) → (0) に戻す | 確認済み | 値は (0)。下の「注意」を参照 |

### 成果物(プレビュー構成、12:56:04)
| 項目 | 値 |
|---|---|
| `HardwareDebug\rx72n_stockview.elf` | 1,608,788 バイト、更新 2026-11-27 12:56:04 |
| `HardwareDebug\rx72n_stockview.mot` | 1,449,658 バイト、更新 2026-11-27 12:56:04 |
| `rx-elf-size` text / data / bss / dec | 480,288 / 2,876 / 18,368 / 501,532 |
| ROM(text + data) | 483,164 |

- 既定構成の直近記録(10:52、`HardwareDebug` の既定値)と比べ、text は +720 バイト(プレビューの `ui_preview.c` 分)。`.data` `.bss` は同じ。
- RAM2(`0x00800000` 台)の出力セクションは未確認(この手順では `objdump` を実行していない)。

### プレビュー構成の証拠(`rx-elf-nm`、`D:\Renesas\GNURX\GCC_for_Renesas_RX 8.3.0.202411-GNURX-ELF\rx-elf\rx-elf\bin\`)
- `_ui_preview_view`(`R`、`ffc14480`)が入っている。既定構成では `ui_preview.c` の中身が消えるため、プレビュー構成の目印として確認。

### 警告・エラー
- **0 件**(`0 errors, 0 warnings`)。`-Wstack-usage=100` の警告も出ていない。増分ビルドのため、smc_gen の既知 2 件(stack usage 非対応)は今回は未確認。

### 注意
- `git diff -- src/app/wifi_sw.h` は 0 行になっていない(6 行の追加)。これは `APP_STK_PREVIEW` の定義ブロック(`#ifndef` から `#endif` まで)が、今回の作業前から作業ツリーに未コミットで入っていたため。今回の変更(`(0)` → `(1)` → `(0)`)は差分に残っていない(値は HEAD と同じ `(0)` で、ブロックの内容は変えていない)。コミット前に、コーディング担当か設計担当がこのブロックを含めるか確認すること。
- 成果物の ELF・MOT はプレビュー構成のまま残した(再ビルドしていない)。`HardwareDebug\` の中身はプレビュー構成。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。ランナーは起動したまま。
- `_nav_init` などの旧 UI のシンボルが ELF に残っている(前回 10:52 の記録と同じ。`nav_logic.c` の整理が未了)。
- `.settings/...` のタイムスタンプ行をビルドが書き換えた可能性がある(内容の変化なし)。

## 追記: 2026-11-27 13:21〜13:22 (JST) Phase 2 の既定構成ビルド(新規 `stk_core.c` の取り込み確認)(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 13:21:12 | 前提確認(`jobs\runner.alive` 13:21:12 で新しい。e2studio のプロセス無し) | OK | `wifi_secret.h` は開いていない |
| 13:21:20 | `src\app\wifi_sw.h` の `APP_STK_PREVIEW` が `(0)` であることを確認(書換えなし) | OK | 既定構成 |
| 13:21:28〜13:21:57 | `tools/submit-job.sh build '{"mode":"Headless"}' 400`(ジョブ `132128-build`、exit 0、ジョブ時間 28 秒、経過 29 秒) | **成功**(`Build Finished. 0 errors, 0 warnings.`、13:21:51) | ヘッドレスビルドで Makefile が再生成された(`HardwareDebug\makefile` と `src\app\subdir.mk` が 13:21:48)。`Building file: ../src/app/stk_core.c` を含む 14 ファイルを再コンパイル。smc_gen は再コンパイルなし |

### 新規 `stk_core.c` の取り込み(結論: 手動の refresh は不要)
- ヘッドレスビルド(`e2studioc -build`)が `src\app\` を走査し、`subdir.mk` と `makefile` に `stk_core.c` / `stk_core.o` / `stk_core.d` を自動で加えた。`.cproject` の編集は不要だった。
- 前回の 12:56 のプレビュー構成ビルドは、このファイルを取り込んでいなかった(`HardwareDebug\src\app\stk_core.o` が無かった)。今回の Headless ビルドで初めて取り込まれた。
- 旧プロジェクト `rx72n_gcc` のワークスペース登録は触っていない。
- 注意: `.settings\*.properties` と `.settings\language.settings.xml` が、ビルドの後に変わっている(git の作業ツリーで `M`)。内容の変化かどうかは未確認(コミット前に差分を見ること)。

### 成果物(既定構成、13:21:51)
| 項目 | 値 |
|---|---|
| `HardwareDebug\rx72n_stockview.elf` | 1,614,180 バイト、更新 2026-11-27 13:21:51 |
| `HardwareDebug\rx72n_stockview.mot` | 1,452,826 バイト、更新 2026-11-27 13:21:51 |
| `HardwareDebug\rx72n_stockview.map` | 293,940 バイト、更新 2026-11-27 13:21:51 |
| `rx-elf-size` text / data / bss / dec | 481,344 / 2,876 / 18,368 / 502,588 |

- 10:52 の既定構成の直近記録(text 479,768 / data 2,876 / bss 18,368)との差: text **+1,576**、data 0、bss 0。
- 12:56 のプレビュー構成(text 480,288)との差: text **+1,056**(`ui_preview.c` が消え、`stk_core.c` が入ったため)。

### シンボル確認(`rx-elf-nm`、14.2.0.202607 のもの。`D:\Renesas\GNURX\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\rx-elf\rx-elf\bin\`)
- `_stk_calc`(T、`ffc09428`)、`_stk_fmt_price`(T、`ffc094c8`)、`_stk_fmt_pct`(T、`ffc09538`)、`_stk_fmt_amt`(T、`ffc095b8`)、`_stk_row_kind`(T、`ffc094c0`)、`_stk_market`(T、`ffc09670`)。計 6 シンボル。
- `map` に `./src/app/stk_core.o` のセクションが入っている(`.text.*` の配置を確認)。
- `_wx_` `_wifi_` のシンボルは既定構成では ELF に出ていない(従来どおり。`wifi_sw.h` の既定 (0) のため)。

### 警告・エラー
- **0 件**(`0 errors, 0 warnings`)。`-Wstack-usage` の警告は出ていない。
- 既知の 2 件(smc_gen の `r_bsp_common.c:105`・`r_rx_intrinsic_functions.c:347`、stack usage 非対応)は今回は再コンパイルされていないため、未確認。
- ログ末尾の `Managed Build system manifest file error: ... llvm ...` は従来どおり(影響なし)。

### 退避・後始末
- 変更したファイルは無し(`wifi_sw.h` `ui_assets.h` などの製品コードは触っていない)。
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。ランナーは起動したまま。

## 追記: 2026-11-27 17:54〜17:56 (JST) Phase 3(取得と予定表)のコンパイル確認。既定 → `APP_WX` = 1 → 既定(ビルド担当)

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 17:54:06 | 前提確認: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` 17:54:02(新しい)、`jobs/inbox` 空。`wifi_sw.h` の `APP_WX` = (0)、`git diff -- src/app/wifi_sw.h` 0 行 | OK | `wifi_secret.h` は開いていない・内容を出していない |
| 17:54:10〜17:55:26 | 既定構成(`APP_WX` = 0)。`tools/submit-job.sh build '{"mode":"Headless"}' 400`(ジョブ `175410-build`、exit 0、74 秒) | **成功**(`Build Finished. 0 errors, 0 warnings`) | 再コンパイル 7 ファイル(`wifi_at.c` `wx_core.c` `wifi_core.c` `ui_render.c` `ui_logic.c` `stk_core.c` `app_main.c`)。smc_gen は再コンパイルなし。clean ではない |
| 17:55:34〜17:56:00 | `wifi_sw.h` の `APP_WX` (0) → (1)(手で書いた 1 行だけ)→ 同コマンド(ジョブ `175535-build`、exit 0、24 秒) | **成功**(`Build Finished. 0 errors, 1 warnings`) | **警告 1 件**: `src/app/wx_core.c:675` `wx_fmt_ok` の stack usage が **116 バイト**(`-Wstack-usage=100` の超過)。Phase 3 のファイルのエラーは 0。`wifi_at.c` `wifi_core.c` `stk_core.c` `app_main.c` に警告・エラーなし。Phase 4 の結合前でも全体はリンクできた |
| 17:56:08〜17:56:33 | `wifi_sw.h` の `APP_WX` (1) → (0) に戻す → 同コマンド(ジョブ `175608-build`、exit 0、24 秒) | **成功**(`Build Finished. 0 errors, 0 warnings`) | 戻した後の `git diff -- src/app/wifi_sw.h` は 0 行。`git` の「LF will be replaced by CRLF」の注意は出たが、差分は無い |

### 成果物と構成の比較
| 項目 | 既定(17:55、1 回目) | `APP_WX` = 1(17:55:57) | 既定(17:56、最終成果物) | 前回の既定(13:21) |
|---|---|---|---|---|
| `rx72n_stockview.elf` | 1,617,840 バイト | 1,775,228 バイト | **1,617,840 バイト**(17:56:28) | 1,614,180 バイト |
| `rx72n_stockview.mot` | 1,453,842 バイト | 未記録(成果物は既定で上書き) | **1,453,842 バイト**(17:56:28) | 1,452,826 バイト |
| `rx-elf-size` text / data / bss | 481,684 / 2,876 / 18,368 | 498,480 / 2,876 / 22,592 | **481,684 / 2,876 / 18,368** | 481,344 / 2,876 / 18,368 |
| ROM(text + data) | 484,560 | 501,356 | 484,560 | 484,220 |

- 既定の差(前回 13:21 との比): text **+340**、data 0、bss 0。ELF +3,660、MOT +1,016。既定を 2 回ビルドし、値は一致した(再現性あり)。
- `APP_WX` = 1 と既定の差: text +16,796、bss +4,224(`wifi_at` / `wx_core` / `wifi_core` / `stk_core` の追加)。`.data` は変化なし。
- RAM2(`0x00800000` 台)の出力セクションは既定の ELF で **0 個**(`rx-elf-objdump -h` の VMA/LMA で確認)。

### 警告の内訳
- 既定(2 回とも): 0 件。`-Wstack-usage=100` の警告も出ていない。増分ビルドのため、smc_gen の既知 2 件(`r_bsp_common.c:105` `delay_wait`、`r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)は今回は未確認。
- `APP_WX` = 1: `src/app/wx_core.c:675` `wx_fmt_ok` が stack usage 116 バイト(**要対応。Phase 3 のコードのため、コーディング担当へ差し戻し候補**)。エラーは無し。
- ログ末尾の llvm の manifest メッセージは従来どおり(影響なし)。

### 注意
- 最終成果物(`HardwareDebug\`)は既定構成(`APP_WX` = 0)。`APP_WX` = 1 の ELF は上書きで残していない。`APP_WX` = 1 の成果物には、Wi-Fi の設定が入りうるので、残すなら `jobs\` 以下へ退避すること(今回は退避していない)。
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。ランナーは起動したまま。

## 追記: 2026-11-27 18:18〜18:19 (JST) Phase 4(結合)後の既定構成ビルド(ビルド担当)

前提: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` 18:18:04(新しい)、`jobs/inbox` 空。`src/app/wifi_sw.h` は未変更(`APP_WX` = (1) の既定、`APP_STK_PREVIEW` = (0)、`APP_WIFI_TEST` = (0)、`APP_WIFI_AUTOSTART` = (0))。`wifi_secret.h` は開いていない。

| 時刻(JST) | コマンド(`tools/submit-job.sh`) | 結果 | 備考 |
|---|---|---|---|
| 18:18:09〜18:18:34 | `build '{"mode":"Headless"}' 400`(ジョブ `181809-build`、exit 0、24 秒) | **成功**(`Build Finished. 0 errors, 0 warnings`) | **makefile は自動で再生成された**(`HardwareDebug/makefile` と `src/app/subdir.mk` が 18:18:28)。手動の refresh・`-import` のやり直し・生成ファイルの削除は不要だった。`subdir.mk` に `clut8_*` `nav_logic` の参照は無い。再コンパイルは 16 ファイル(`touch_decode` `app_logq` `app_logfmt` `ui_preview` `ui_gfx_data` `ui_layout` `app_debug` `ui_logic` `ui_render` `lcd_panel` `app_main` `touch_ft5x` `wifi_at` `wx_core` `wifi_core` `ui_strips`)。`stk_core.c` は前回(17:55)から変更なしのため再コンパイルされず |
| 18:19:17〜18:19:43 | `build '{"mode":"Headless","clean":true}' 400`(ジョブ、exit 0、28 秒) | **成功**(`0 errors, 2 warnings`) | 全数確認。警告 2 件はいずれも既知の smc_gen(`-Wstack-usage=100` 非対応): `src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`。`src/app/` の警告は 0 件(`wx_fmt_ok` の 116 バイト警告は解消済み) |

### 成果物(clean ビルド 18:19:43 JST、増分の 18:18:31 と同一)
| 項目 | 値 | 前回の既定(2026-11-27 17:56、`APP_WX` = 0) | 前回の `APP_WX` = 1(17:55) |
|---|---|---|---|
| `HardwareDebug\rx72n_stockview.elf` | 1,759,408 バイト(18:19:43) | 1,617,840 | 1,775,228 |
| `HardwareDebug\rx72n_stockview.mot` | 1,499,330 バイト(18:19:43) | 1,453,842 | 未記録 |
| `rx-elf-size` text / data / bss | **496,844 / 2,876 / 22,592** | 481,684 / 2,876 / 18,368 | 498,480 / 2,876 / 22,592 |
| ROM(text + data) | 499,720 | 484,560 | 501,356 |

- 前回の既定(`APP_WX` = 0)との差: text **+15,160**、data 0、bss **+4,224**(`wifi_at` `wx_core` `wifi_core` `stk_core` の追加分)。
- 前回の `APP_WX` = 1 との差: text **−1,636**、bss 0。Phase 4 の変更(旧 UI の削除、`ui_logic` の縮小など)による差と見込むが、内訳は未分解。
- ROM 使用量は 499,720 バイト(4MB の約 12%)。

### 旧 UI のシンボルと新モジュールの確認(`rx-elf-nm`、`D:\Renesas\GNURX\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\rx-elf\rx-elf\bin\`)
- `_nav_` `_clut8_` で始まるシンボル: **0 件**(9,542 シンボル中)。
- 入っているもの: `_stk_calc` `_stk_fmt_price` `_stk_fmt_pct` `_stk_fmt_amt` `_stk_row_kind` `_stk_market` `_stk_view_make` `_stk_ui`(T)、`_ui_render`、`_wx_` 39 件、`_wifi_` 26 件(`_wifi_core_init` `_wifi_core_poll` など)、`_wx_sched` 10 件。
- 前回 10:52 にあった `_nav_init` `_nav_step` など 6 件は消えた(`nav_logic.c` の削除が反映された)。
- `rx72n_stockview.map` に `nav_logic` `clut8` の配置は無し。

### 生成物の残り(参考)
- `HardwareDebug/src/app/` に `clut8_pat.*` `clut8_test.*` `nav_logic.*`(`.d` `.o` `.o.in`)と、`HardwareDebug/*.lst` の一部が残っている。どの makefile からも参照されず、リンクにも入っていない(`map` に無い)ため無害。`HardwareDebug` は `.gitignore` 済みのため、今回は削除していない。
- RAM2(`0x00800000` 台)の出力セクションは未確認(この手順では `objdump` を実行していない)。

### 秘密情報
- `APP_WX` = 1 の既定の ELF・MOT には、`wifi_secret.h` の Wi-Fi 設定(SSID・パスワード)が入りうる(設計 §21.5)。値の確認はしていない(`wifi_secret.h` は開いていない)。**`HardwareDebug\` の成果物は外へ渡さない。**

### 注意
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。`wifi_sw.h` は未変更。ランナーは起動したまま。

## 追記: 2026-11-27 19:36〜19:39 (JST) 3 構成のビルド(A 製品 / B `APP_STK_FAULT`=2 / C `APP_STK_BADAP`=2)とA の再ビルド(ビルド担当)

前提: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` 19:36:27(新しい)。`jobs/inbox` 空。`wifi_secret.h` は開いていない・内容を出していない。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。

| 時刻(JST) | コマンド(`tools/submit-job.sh`) | 結果 | 備考 |
|---|---|---|---|
| 19:36:38〜19:37:04 | A: `build '{"mode":"Headless"}' 400`(ジョブ `193638-build`、exit 0、24 秒) | 成功(0 errors, 0 warnings) | 増分。11 ファイル再コンパイル。確認用に clean へ |
| 19:37:21〜19:37:38 | A: `build '{"mode":"Headless","clean":true}' 400`(exit 0、26 秒) | **成功**(0 errors, **2 warnings**) | 警告は既知の smc_gen 2 件(下) |
| 19:38:04〜19:38:18 | B: `wifi_sw.h` の `APP_STK_FAULT` (0) → (2) の 1 行だけ → clean ヘッドレス(exit 0、26 秒)→ (0) に戻す(戻したことを grep で確認) | 成功(0 errors, 2 warnings) | `git diff` の値は (0) に戻っている |
| 19:38:42〜19:38:57 | C: `wifi_sw.h` の `APP_STK_BADAP` (0) → (2) の 1 行だけ → clean ヘッドレス(exit 0、26 秒)→ (0) に戻す(同上) | 成功(0 errors, 2 warnings) | 同上 |
| 19:39:16〜19:39:31 | A: clean ヘッドレス(再ビルド。exit 0、26 秒)。`HardwareDebug` を製品版に戻す | 成功(0 errors, 2 warnings) | 最終の `HardwareDebug` は製品版 |

### 成果物(`jobs\artifacts\`。git 管理外。Wi-Fi の設定が入りうるので外へ出さない)
| 構成 | ファイル | ELF(バイト) | MOT(バイト) | text / data / bss | ROM(text+data) | 前回の製品(18:19)との差 |
|---|---|---|---|---|---|---|
| A 製品 | `A-product.mot` `A-product.elf` `A-product.map` | 1,759,804 | 1,499,442 | 496,884 / 2,876 / 22,592 | 499,760 | text +40、data 0、bss 0 |
| B 障害模擬(`APP_STK_FAULT`=2) | `B-fault2.mot` `B-fault2.elf` `B-fault2.map` | 1,759,936 | 1,499,514 | 496,904 / 2,876 / 22,592 | 499,780 | A との差: text +20、MOT +72 |
| C 接続失敗模擬(`APP_STK_BADAP`=2) | `C-badap2.mot` `C-badap2.elf` `C-badap2.map` | 1,759,980 | 1,499,810 | 497,004 / 2,876 / 22,592 | 499,880 | A との差: text +120、MOT +368 |
| ビルドログ(jobs/outbox/) | A 増分 `193638-build.log`、A clean `193711-build.log`、B `193753-build.log`、C `193832-build.log`、A 再ビルド `193905-build.log`。jobs/artifacts/ の `B-build.log` `C-build.log` `A2-build.log` は同じ内容の写し | | | | | |

- 前回の製品(18:19)との差の内訳(推定): `wifi_core.c` と `wx_core.c` が 19:33 に変更された(この作業ツリーの変更。内容は未確認)。その分の text +40 と見る。data・bss は変化なし。

### 構成の証拠
- **B**: `wx_core.o` の `.text` が 0x68 → 0x78(+16 バイト)、`wx_build_request` の配置が 0xffc0c530 → 0xffc0c540 に変わった(`A-product.map` と `B-fault2.map` の比較)。`wx_build_request` の中に `"ZZ"` を入れる分岐が増えた。RX の ELF で `"ZZ"` の出現は A 2 件 / B 3 件(`grep -a`)。
- **C**: `"stk-badap-no-such-ap"`(ダミーの SSID)の文字列が C の ELF に 1 件(A と B は 0 件)。`_wifi_` `_wx_` の関数シンボル数は A・B・C とも 26 / 37 で同じ(`rx-elf-nm`)。
- **A**: `"stk-badap-no-such-ap"` 0 件。`APP_STK_*` の効果は見えない(既定 0)。

### 再ビルドの確認(手順 5)
- `git diff -- src/app/wifi_sw.h` は **0 行になっていない**(22 行)。理由: `APP_STK_BADAP` のブロック(11 行の追加、`#ifndef` から `#endif` と `APP_STK_BADAP_SSID` `APP_STK_BADAP_PASS`)が未コミットで作業ツリーに入っているため(コーディング担当の変更)。3 つのスイッチの**値**は HEAD と同じ(`APP_STK_PREVIEW` `APP_WIFI_TEST` `APP_WIFI_AUTOSTART` `APP_STK_FAULT` `APP_STK_BADAP` は (0)、`APP_WX` の既定は (1))。B・C の作業で書き換えた行は、どちらも (0) に戻した。
- 最終の A(19:39)の `.mot` は `jobs\artifacts\A-product.mot`(19:37)と**同じではない**: サイズは同じ(1,499,442)で、違うのは 5 バイトだけ。`app_main.c:277` の `applog_fmt_boot(... __DATE__ " " __TIME__ ...)` の時刻文字列(`19:37:34` と `19:39:29`)。ロジック・サイズの差は無い。SHA-256 は `A-product.mot` = 36a29754…(19:37)、最終 `HardwareDebug\rx72n_stockview.mot` = a1123897…(19:39)。`A-product.*` は 19:37 の製品版のまま残した。

### 警告・エラー
- A・B・C・A2 とも **0 errors**。
- 警告は毎回 2 件のみで、どちらも既知の smc_gen の `-Wstack-usage=100` 非対応(`src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)。`src/app/` の警告は 0 件(`-Wstack-usage` を含む)。
- ログ末尾の llvm manifest メッセージは従来どおり(影響なし)。

### 秘密情報
- 構成 A(APP_WX = 1)の ELF・MOT・MAP には、`wifi_secret.h` の Wi-Fi の SSID・パスワードが入りうる(設計 §21.5)。値は確認していない(`wifi_secret.h` は開いていない)。`jobs\artifacts\` の外へ出さないこと。B・C も同じ。
- 構成 C の ELF にはダミーの SSID・パスワード(`APP_STK_BADAP_*`)が入る。

### 注意
- `HardwareDebug\` の中身は製品版(A、19:39)。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。ランナーは起動したまま。
- `.settings/*.properties` のタイムスタンプ行をビルドが書き換えた可能性がある(内容の変化は未確認)。

## 追記: 2026-11-27 23:45〜23:49 (JST) 時計・天気画面(Phase 6b)の構成 A / P1 / A 再ビルド(ビルド担当)

前提: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` 23:45:22(新しい)。`jobs/inbox` 空。`wifi_secret.h` は開いていない・内容を出していない。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。

| 時刻(JST) | コマンド(`tools/submit-job.sh`) | 結果 | 備考 |
|---|---|---|---|
| 23:45:30〜23:46:50 | A: `build '{"mode":"Headless","clean":true}' 400`(ジョブ `234526-build`) | exit 0 だが、ログが途中で切れ、`ELFが見つからない` と出た(ランナー/スクリプトの確認タイミングの問題と見る。実際は 23:46:54 にリンク完了、ELF・MOT・MAP を確認) | ログ `jobs/outbox/234526-build.log` は不完全。**同じ条件で再実行して正常終了を確認**(下の 234718) |
| 23:47:27〜23:47:45 | A(同じ条件の再実行。ジョブ `234718-build`、exit 0、26 秒) | **成功**(`Build Finished. 0 errors, 2 warnings`) | 正常終了。`clk_core.c` `clk_data.c` `clk_preview.c` `ui_clock.c` を含む 74 ファイルを再コンパイル(clean)。Makefile はヘッドレスで自動再生成された(手動の手順は不要) |
| 23:48:09〜23:48:27 | **P1**: `src/app/wifi_sw.h` の `APP_CLK_PREVIEW` を (0) → (1) の 1 行だけ → `build '{"mode":"Headless","clean":true}' 400`(ジョブ `234800-build`、exit 0、26 秒) | **成功**(`0 errors, 2 warnings`) | 警告は既知の smc_gen 2 件のみ。`APP_WX` は既定で 0 になる(`APP_CLK_PREVIEW` 非 0 のため) |
| 23:48:27 | **P1 の値を (1) → (0) に戻す**(Edit で 1 行) | OK | `grep` で `APP_CLK_PREVIEW` = (0) を確認 |
| 23:48:48〜23:49:05 | A 最終: `build '{"mode":"Headless","clean":true}' 400`(ジョブ `234838-build`、exit 0、26 秒) | **成功**(`0 errors, 2 warnings`) | `HardwareDebug` は製品版に戻した |

### 成果物(`jobs\artifacts\`。git 管理外)
| 構成 | ファイル | ELF(バイト) | MOT(バイト) | text / data / bss | ROM(text+data) |
|---|---|---|---|---|---|
| A 製品(`APP_CLK_PREVIEW`=0、`APP_WX`=1 の既定) | `A2-product.elf` `A2-product.mot` `A2-product.map` | 1,932,040 | 1,915,442 | **635,548 / 2,876 / 22,592** | 638,424 |
| P1 時計プレビュー(`APP_CLK_PREVIEW`=1、`APP_WX`=0) | `P1-clk1.elf` `P1-clk1.mot` `P1-clk1.map` | 1,777,184 | 1,866,010 | **619,072 / 2,876 / 18,368** | 621,948 |
| A 最終(`HardwareDebug` の中身。ELF のサイズは A2 と同じ) | `HardwareDebug\rx72n_stockview.elf` `.mot` | 1,932,040 | 1,915,442 | 635,548 / 2,876 / 22,592 | 638,424 |

- 前回の製品(2026-11-27 19:39、Phase 4 まで、clk なし)との差: text **+138,664**、bss 0、data 0。内訳は `clk_data.o` の text 135,773 バイト(画像などの定数データ。`.rodata` 相当で ROM のみ)と `clk_core.o` 878、`ui_clock.o` 689 ほか。**`clk_data.c` は `APP_CLK_PREVIEW` = 0 でも中身が消えず、製品の ROM に入る**(ROM 使用量 638,424 バイト = 4MB の約 15.9%)。これを製品に入れたくなければ、コーディング担当へ差し戻しが必要(設計の確認事項)。
- P1 と A の差: text +16,476(`wifi_at` `wifi_core` `wx_core` が P1 では 0 バイトになる分)、bss +4,224(同)。

### 構成の証拠(`rx-elf-nm` / `rx-elf-size`)
- 製品 A: `clk_` で始まるシンボル(`_clk_pal` `_clk_icon` `_clk_glyph_pool` `_clk_kind_of` など)が 34 件ある(clk_core と clk_data が入っている)。`clk_preview` のシンボルは **0 件**(`clk_preview.o` は 0 バイト)。
- P1: `clk_preview` のシンボルが **1 件**。`clk_preview.o` は text 96 バイト。`clk_core.o` 878、`clk_data.o` 135,773、`ui_clock.o` 689 は A と同じ。`wx_core.o` `wifi_core.o` `wifi_at.o` は 0 バイト。
- RAM2(`0x00800000` 台)の出力セクションは確認していない(この手順では `objdump` を実行していない)。

### 警告・エラー
- 全ビルド(A ×3、P1 ×1)とも **0 errors**。警告は毎回 2 件のみで、既知の smc_gen の `-Wstack-usage=100` 非対応(`src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`)。`src/app/` の警告は 0 件(clean ビルドで全数確認)。
- ログ末尾の llvm の manifest メッセージは従来どおり(影響なし)。

### 注意
- `wifi_sw.h` の `APP_CLK_PREVIEW` は (0) に戻した。`git diff -- src/app/wifi_sw.h` に `APP_CLK_PREVIEW` の値の変更行は無い(差分は、コーディング担当の未コミットの追加行(定義・`#error`・`APP_WX` の条件)だけ)。
- 最終の `HardwareDebug` は製品版(A、23:49)。
- A の ELF・MOT・MAP には、`APP_WX` = 1 のため `wifi_secret.h` の Wi-Fi 設定が入りうる(設計 §21.5)。`jobs\artifacts\A2-product.*` も同じ。外へ出さないこと。P1 は `APP_WX` = 0 のため入らない。
- 書込み・実機操作は未実施。ランナーは起動したまま。

## 追記: 2026-11-28 04:05〜04:06 (JST) 夜間消灯(Phase 7a)と天気の取得(Phase 6c)を含む既定構成の clean ビルド(ビルド担当)

前提: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` 04:05:43(新しい)。`jobs/inbox` 空。`wifi_sw.h` は未変更(`APP_WX` = (1) の既定、`APP_WX_WEATHER` = (0)、`APP_NIGHT` = (1)、`APP_STK_FAULT`・`APP_STK_BADAP`・`APP_STK_PREVIEW`・`APP_CLK_PREVIEW`・`APP_WIFI_TEST` = (0))。`wifi_secret.h` は開いていない・内容を出していない。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。

| 時刻(JST) | コマンド(`tools/submit-job.sh`) | 結果 | 備考 |
|---|---|---|---|
| 04:05:49〜04:06:17 | `build '{"mode":"Headless","clean":true}' 400`(ジョブ `040549-build`、exit 0、26 秒、全体 29 秒) | **成功**(`Build Finished. 0 errors, 2 warnings`) | makefile は自動で再生成され、`night_core.c` が `src/app/subdir.mk` に取り込まれた(手動の refresh・`-import` のやり直し・生成物の削除は不要)。`night_core.c` を含む 74 ファイルを再コンパイル。ログ末尾の `Managed Build system manifest` の llvm メッセージは従来どおり(影響なし) |

### 警告の内訳
- 2 件とも既知の smc_gen(`-Wstack-usage=100` 非対応の注意): `src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`。
- `src/app/` の警告は **0 件**(`night_core.c`・`lcd_panel.c`・`app_main.c`・`wx_core.c` を含む。`-Wstack-usage` の警告なし)。

### 成果物(`HardwareDebug\rx72n_stockview.elf` / `.mot` / `.map`。`jobs\artifacts\` へコピー)
| 項目 | 値 | 前回の製品(A2、2026-11-27 23:49、Phase 6b) | 差 |
|---|---|---|---|
| `rx72n_stockview.elf` | 1,962,380 バイト | 1,932,040 | +30,340 |
| `rx72n_stockview.mot` | 1,925,962 バイト | 1,915,442 | +10,520 |
| `rx-elf-size` text / data / bss | **639,052 / 2,880 / 22,716** | 635,548 / 2,876 / 22,592 | text +3,504、data +4、bss +124 |
| ROM(text + data) | 641,932 | 638,424 | +3,508 |

- 保存先: `jobs\artifacts\N-product.elf`(1,962,380 バイト)、`N-product.mot`(1,925,962 バイト)、`N-product.map`(323,682 バイト)。
- 注意: `.elf` `.mot` `.map` の中に `APP_WX` = 1 のため Wi-Fi の設定が入りうる(設計 §21.5)。`jobs\artifacts\` の外へ出さない。

### シンボルの確認(`rx-elf-nm` / `rx-elf-size`。`D:\Renesas\GNURX\GCC_for_Renesas_RX 8.3.0.202411-GNURX-ELF\rx-elf\rx-elf\bin\`)
- 夜間消灯(`night_core.c`): `_night_` で始まるシンボル **9 件**(`_night_init` `_night_update` `_night_in_window` `_night_filter` `_night_level` `_night_apply` `_night_force_next` `_night_cause_name` `_night_mode_name`)。`.map` に `LOAD ./src/app/night_core.o` を確認。
- バックライト制御(`lcd_panel.c`): `_lcd_bl_set` **1 件**(T。`ffc09710`)。
- 天気(Phase 6c の `wx_core.c`): `_wx_parse_weather` **1 件**。
- `APP_WX_WEATHER` = (0) のままで、天気の結果を扱う周期には入らない(設計どおり)。

### 注意
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。`wifi_sw.h` は未変更。ランナーは起動したまま。
- ELF のサイズは前回の A2 より 30 KB 大きいが、ROM 使用量は 641,932 バイト(4MB の約 15.3%)。

## 追記: 2026-11-28 09:34〜09:35 (JST) Phase 6d(時刻・天気・気温の結合、`APP_WX_WEATHER` 既定 1、時計・天気と株価の自動切替 既定有効)の既定構成 clean ビルド(ビルド担当)

前提: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` 09:34:50(新しい)。`jobs/inbox` 空。`src/app/wifi_sw.h` は未変更(`APP_WX` の既定 (1)、`APP_WX_WEATHER` = (1)、`APP_NIGHT` = (1)、`APP_STK_PREVIEW`・`APP_CLK_PREVIEW`・`APP_WIFI_TEST`・`APP_WIFI_AUTOSTART`・`APP_STK_FAULT`・`APP_STK_BADAP` = (0))。`wifi_secret.h` は開いていない・内容を出していない。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。製品コードは変更していない。

| 時刻(JST) | コマンド(`tools/submit-job.sh`) | 結果 | 備考 |
|---|---|---|---|
| 09:34:54〜09:35:18 | `build '{"mode":"Headless","clean":true}' 400`(ジョブ `093454-build`、exit 0、26.8 秒) | **成功**(`Build Finished. 0 errors, 2 warnings`) | makefile は自動で再生成。74 ファイルを再コンパイル(clean)。ログ末尾の `Managed Build system manifest` の llvm メッセージは従来どおり(影響なし)。ログ = `jobs/outbox/093454-build.log` |

### 警告の内訳
- 2 件とも既知の smc_gen(`-Wstack-usage=100` 非対応): `src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`。
- `src/app/` の警告・エラーは **0 件**(clean ビルドで全数確認。`wx_core.c`・`wifi_at.c`・`wifi_core.c`・`night_core.c`・`clk_*.c`・`ui_clock.c`・`stk_core.c`・`app_main.c` を含む)。

### 成果物(`HardwareDebug\rx72n_stockview.elf` / `.mot` / `.map`。`jobs\artifacts\` へコピー)
| 項目 | 値 | 前回(2026-11-28 04:05、Phase 7a + 6c) | 差 |
|---|---|---|---|
| `rx72n_stockview.elf` | 1,964,828 バイト | 1,962,380 | +2,448 |
| `rx72n_stockview.mot` | 1,926,970 バイト | 1,925,962 | +1,008 |
| `rx-elf-size` text / data / bss | **639,388 / 2,880 / 22,716** | 639,052 / 2,880 / 22,716 | text +336、data 0、bss 0 |
| ROM(text + data) | 642,268 | 641,932 | +336 |

- 保存先: `jobs\artifacts\N2-product.elf`(1,964,828 バイト)、`N2-product.mot`(1,926,970 バイト)、`N2-product.map`(324,009 バイト)。
- 注意: `APP_WX` = 1 のため、`.elf` `.mot` `.map` に Wi-Fi の設定(SSID・パスワード)が入りうる(設計 §21.5)。`jobs\artifacts\` の外へ出さない。

### シンボルの確認(`rx-elf-nm`。`D:\Renesas\GNURX\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\rx-elf\rx-elf\bin\` の 14.2 のもの)
- `_clk_ui`(T、`ffc0b448`)、`_clk_view_make`(T、`ffc08e28`)、`_ui_screen_step`(T、`ffc0a570`)、`_wx_parse_weather`(T、`ffc0dd40`)が入っている。
- `_night_` で始まるシンボルは 9 件(`_night_init` `_night_update` `_night_filter` など。`_night_apply` は `t`)。
- 既定値: `APP_WX_WEATHER` = (1)、`APP_NIGHT` = (1)(`src/app/wifi_sw.h` の 47 行目・80 行目)。

### 注意
- 書込み・実機操作・COM・gdb・rfp-cli は**未実施**。`wifi_sw.h` は未変更。ランナーは起動したまま。
- `.settings/*.properties` のタイムスタンプ行をビルドが書き換えた可能性がある(この回は `git status` で未確認)。

## 追記: 2026-11-30 15:21〜15:25 (JST) Phase 8b(LCD 輝度制御: `bl_pwm.c` `bright_core.c` 新規、`night_core.c` 削除)の既定構成 clean ビルド(ビルド担当)

前提: e2studio / e2studioc / make / rfp-cli / e2-server-gdb / rx-elf-gdb のプロセス無し。`jobs/runner.alive` が 2026-11-29 00:11 で古かったため(ランナー停止)、`tools/job-runner.ps1` を `Start-Process` で起動(`start-runner.cmd` は使っていない。`pause` があるため)。起動後 `runner.alive` が更新された(15:21:50)。別プロセスの `rx72n_gcc` のランナー(PID 8936)は触っていない。`src/app/wifi_sw.h` は未変更(`APP_BRIGHT` = (1)、`APP_WX` = (1)、`APP_WX_WEATHER` = (1)、ほかの試験スイッチ = (0))。`wifi_secret.h` は開いていない・内容を出していない。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。製品コードは変更していない。

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 15:21:50 | ランナー起動(`Start-Process ... tools\job-runner.ps1`) | 成功 | `runner.alive` 更新を確認 |
| 15:22:55〜15:23:21 | `tools/submit-job.sh build '{"mode":"Headless","clean":true}' 400`(ジョブ `152155-build`) | **結果の判定は不正確**(exit 0 だが「ELFが見つからない」。ログが途中まで) | ランナーが `Build Finished`(clean 段)の後の段階で結果を書いた。ELF は 15:23:24 に生成された(3 秒後)。ログに app の `Building file` 行が出ていない。ランナーの結果・ログは全体を反映しないので、以下の判定は次の行で行った |
| 15:24:17〜15:24:42 | `powershell -File tools\build.ps1 -Mode Headless -Clean -TimeoutSec 400`(ログ = `jobs/bl8b/clean-build.log`) | **成功**(exit 0、`Build Finished. 0 errors, 2 warnings`、所要 25 秒) | clean 段(0 errors, 0 warnings)→ all 段。Makefile は自動で再生成され、`subdir.mk` に `bl_pwm.c` `bright_core.c` が入り、`night_core` は無い。再コンパイルは app 24 ファイル・smc_gen 41 ファイル。ログ末尾の llvm manifest エラーは従来どおり(影響なし) |

### 成果物(`HardwareDebug\rx72n_stockview.elf` / `.mot` / `.map`。`jobs\artifacts\` へコピー)
| 項目 | 値 | 前回 N2(2026-11-28 09:35、Phase 6d) | 差 |
|---|---|---|---|
| `rx72n_stockview.elf` | 2,014,084 バイト | 1,964,828 | +49,256(デバッグ情報を含む) |
| `rx72n_stockview.mot` | 1,932,130 バイト | 1,926,970 | +5,160 |
| `rx-elf-size` text / data / bss | **641,104 / 2,880 / 22,716** | 639,388 / 2,880 / 22,716 | text +1,716、data 0、bss 0 |
| ROM(text + data) | 643,984 | 642,268 | +1,716 |

- 上限との比較: ROM +24,000 以内 → **満たす**(+1,716)。`.bss` +128 以内 → **満たす**(0)。
- 保存先: `jobs\artifacts\B1-product.elf`(2,014,084 バイト)、`B1-product.mot`(1,932,130 バイト)、`B1-product.map`(327,024 バイト)。ビルドログ = `jobs\bl8b\clean-build.log`。`jobs/` は git 管理外。ELF/MOT/MAP には Wi-Fi の設定(SSID・パスワード)が入りうるので `jobs\artifacts\` の外へ出さない。

### シンボルの確認(`rx-elf-nm` / `rx-elf-objdump`。`D:\Renesas\GNURX\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\rx-elf\rx-elf\bin\`)
- `bl_` で始まる関数 3 件(`_bl_start` `_bl_set_duty` `_bl_read_hw_status`)、`bright_` で始まるシンボル 11 件(`_bright_init` `_bright_update` `_bright_filter` `_bright_force_next` `_bright_clamp` `_bright_calc_pwm` `_bright_slot` `_bright_apply`(t) ほか)が入っている。
- **`night_` で始まるシンボルは 0 件**。
- `APP_BRIGHT` の既定 = (1)(`src/app/wifi_sw.h` 81 行目)。
- GPTW1: `bl_pwm.o` の逆アセンブルに GPTW1 の番地 `0xC2100` の参照が 4 箇所(`iodefine.h` の定義どおり)。MPC の P67PFS 設定も含まれる。MSTP(GPTW1 = `MSTPCRA.BIT.MSTPA7`)の書込みは、逆アセンブルでは番地を直接確認できず(レジスタ経由の可能性)。**未確認**。
- 各オブジェクト(サイズ = text / data / bss): `bl_pwm.o` 579 / 0 / 1、`bright_core.o` 1,164 / 0 / 0、`app_main.o` 2,300 / 2 / 614、`app_logfmt.o` 3,415 / 0 / 0、`lcd_panel.o` 550 / 0 / 280。

### 警告・エラー
- `0 errors, 2 warnings`(clean 段は 0 件、all 段の 2 件)。2 件とも既知の smc_gen の `-Wstack-usage=100` 非対応: `src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`。
- **`applog_fmt_bl` を含む app 24 ファイルの警告は 0 件**(スタック使用量の警告も無し。上限 100 バイト以内。設計メモの見積は 96 バイト)。`bl_pwm.c` `bright_core.c` `app_logfmt.c` も警告なし。

### 注意(ランナーの結果について)
- 今回の `152155-build` ジョブは、ランナーが `ELFが見つからない` と報告したが、実際は 3 秒後に ELF が生成された。ランナーの結果は all 段の完了を待っていない可能性がある。**当面のビルドは `tools\build.ps1 -Mode Headless` の直接実行でログを取る**(ログが全段そろう)。ランナーの待ち方の修正は別途(デバッグ担当・コーダーへ依頼が要る場合は報告)。
- 書込み・実機操作は未実施。`wifi_sw.h` は未変更。ランナーは起動したまま。

## 追記: 2026-11-30 19:47〜19:49 (JST) Phase 8c(長押しと LCD 輝度調整画面: `ui_adj.c` `adj_data.c` 新規)の既定構成 clean ビルド(ビルド担当)

前提: e2studio / e2studioc / make のプロセス無し。`jobs/runner.alive` は 19:47 と新しい(ランナーは今回使わず、`tools\build.ps1 -Mode Headless` を直接実行)。`src/app/wifi_sw.h` は未変更(`APP_BRIGHT` = (1)(81 行目)、`APP_WX` = (1)、`APP_WX_WEATHER` = (1)、試験スイッチ `APP_STK_FAULT`・`APP_STK_BADAP`・`APP_CLK_PREVIEW`・`APP_STK_PREVIEW`・`APP_WIFI_TEST`・`APP_WIFI_AUTOSTART` = (0))。`wifi_secret.h` は開いていない・内容を出していない。書込み・実機操作・COM・gdb・rfp-cli は**未実施**。製品コードは変更していない。

| 時刻(JST) | コマンド | 結果 | 備考 |
|---|---|---|---|
| 19:47:50〜19:48:17 | `powershell -File tools\build.ps1 -Mode Headless -Clean -TimeoutSec 600`(ログ = `jobs\b2\clean-build.log`、26.7 秒) | exit 0。clean 段は `0 errors, 0 warnings` | all 段は `src/smc_gen` の既知の警告 2 件のみ。ただし all 段の `Build Finished` 行はログに出ない(スクリプトは `ELFが見つからない` の WARNING を出した。ELF は 19:48:23 に生成済みで、スクリプトの確認が ELF の生成より早かったと見られる。**スクリプトの待ち方の誤検知**) |
| 19:48:30 | `make -C HardwareDebug all`(make は `com.renesas.ide.exttools.gnumake...\mk\make.exe`、PATH に 14.2 の bin を前置) | exit 0。再ビルドなし(`rx-elf-size` のみ) | ELF が最新であることを確認(all 段の完了の裏取り) |

### 再生成された makefile
- 再生成された `HardwareDebug\src\app\subdir.mk` に `adj_data.c` `ui_adj.c` が入っている。`adj_data.o` `ui_adj.o` が 19:48 に生成済み。`ui_strips.o` `wifi_at.o` `wx_core.o` も含む。

### 警告・エラー
- `0 errors`。`src/app/` の警告は **0 件**(`-Wstack-usage` の警告も無し)。
- 警告 2 件は既知の smc_gen(`-Wstack-usage=100` 非対応): `src/smc_gen/r_bsp/mcu/all/r_bsp_common.c:105` `delay_wait`、`src/smc_gen/r_bsp/mcu/all/r_rx_intrinsic_functions.c:347` `R_BSP_ChangeToUserMode`。
- 従来どおりの llvm manifest のエラー行(`Managed Build system manifest file error`)は影響なし。

### 成果物(`HardwareDebug\rx72n_stockview.elf` / `.mot` / `.map`。`jobs\artifacts\` へコピー)
| 項目 | 値 | 前回 B1(2026-11-30 15:24、Phase 8b) | 差 |
|---|---|---|---|
| `rx72n_stockview.elf` | 2,067,632 バイト | 2,014,084 | +53,548(デバッグ情報を含む) |
| `rx72n_stockview.mot` | 1,973,098 バイト | 1,932,130 | +40,968 |
| `rx-elf-size` text / data / bss | **654,764 / 2,880 / 22,716** | 641,104 / 2,880 / 22,716 | text **+13,660**、data 0、bss 0 |
| ROM(text + data) | 657,644 | 643,984 | +13,660 |

- 上限との比較: ROM 設計見積 +13.7KB(約 13,700)に対し +13,660 で一致。`.bss` は +0(見積 +68 以内)。
- 保存先: `jobs\artifacts\B2-product.elf`(2,067,632 バイト)、`B2-product.mot`(1,973,098 バイト)、`B2-product.map`(333,665 バイト)。ビルドログ = `jobs\b2\clean-build.log`。make の出力はファイルに残していない(exit 0 と `rx-elf-size` の結果のみ確認)。`jobs/` は git 管理外。ELF/MOT/MAP には Wi-Fi の設定(SSID・パスワード)が入りうるので `jobs\artifacts\` の外へ出さない。

### シンボルの確認(`rx-elf-nm`。`D:\Renesas\GNURX\GCC_fo_ Renesas_RX_14.2.0.202607-GNURX-ELF\rx-elf\rx-elf\bin\`)
- 輝度調整画面の関数は `_bright_adj_*`(`_bright_adj_enter` `_bright_adj_leave` `_bright_adj_press` `_bright_adj_next` `_bright_adj_view` `_bright_adj_ev_name` ほか)と `_adj_*`(`_adj_open` `_adj_close` `_adj_event` `_adj_view_step` `_adj_result` ほか。データは `_adj_pal` `_adj_ramp` `_adj_g20` `_adj_glyph_pool` `_adj_corner_in` `_adj_corner_out`)が入っている。**`ui_adj` を含む名前のシンボルは無い**(`ui_adj.c` の関数は `_adj_` 接頭辞)。
- `night_` で始まるシンボルは **0 件**。
- 輝度(Phase 8b): `_bl_start` `_bl_set_duty` `_bl_read_hw_status`、`_bright_init` `_bright_update` `_bright_filter` `_bright_force_next` `_bright_slot` `_bright_calc_pwm` `_bright_clamp` ほか。
- `APP_BRIGHT` の既定 = (1)(`src/app/wifi_sw.h` 81 行目)。

### 注意
- 書込み・実機操作は未実施。`wifi_sw.h` は未変更。ランナーは起動していない(今回は使わなかった)。
- スクリプトの `ELFが見つからない` の WARNING は誤検知(ELF は生成されていた)。ランナーのジョブ経由の判定と同じ誤りが直接実行でも出る(`build.ps1` の確認の順序の問題。スクリプトの修正は別途)。次回以降も、ELF の更新時刻と `make all` の再確認で裏取りする。
