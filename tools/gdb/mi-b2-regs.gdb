# [Phase 8c の U-B6・G-B1。B2-product のシンボルで、GPTW1・s_br・s_ui を読む] 前提: サーバー起動済み。gdb-run に -NoElfArg -Mi -NonStop(-SerialSec なし。#uart が COM7 を使う)。読み取りのみ(レジスタ・変数は書かない)。
# 接続でリセット → 走らせる(20 秒。起動 → 同期)→ 止めて読む(A 自動)→ 走らせて #uart で調整画面に入る・n n n・- を送り、各段で止めて読む。終了前に + で昼を 100% に戻し、a で閉じる。
# 終了状態: 停止(接続を切るとき)。rfp-cli -sig -run で走らせ直す。
-gdb-set confirm off
-interpreter-exec console "file D:/workspace/rx72n/rx72n_stockview/jobs/artifacts/B2-product.elf"
-gdb-set non-stop on
-gdb-set mi-async on
-target-select remote localhost:$PORT
#sleep 2
-interpreter-exec console "monitor enable_stopped_notify_on_connect"
#waitout \*stopped 8
-interpreter-exec console "monitor enable_execute_on_connect"
-exec-continue --thread 1
#sleep 20
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_A_AUTO\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart a
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_ENTER\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart nnn
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_C_DAY100\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart ----------
#sleep 3
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_D_DAY50\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart ------
#sleep 3
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_E_DAY20\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart ---
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_F_DAY5\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart +++++++++++++++++++
#sleep 4
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_G_DAY100\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 1
#uart a
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_H_CLOSE_2S\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-exec-continue --thread 1
#sleep 13
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_I_CLOSE_15S\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_ui"
-interpreter-exec console "echo GTUDDTYC:\n"
-interpreter-exec console "x/1xw 0xC2130"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRB/GTCCRE/GTPR/GTPBR:\n"
-interpreter-exec console "x/1xw 0xC2150"
-interpreter-exec console "x/1xw 0xC2158"
-interpreter-exec console "x/1xw 0xC2164"
-interpreter-exec console "x/1xw 0xC2168"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCR:\n"
-interpreter-exec console "x/1xw 0xC212C"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
