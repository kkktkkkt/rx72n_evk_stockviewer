# [Phase 8b の U-B2・G-B1。B1-product のシンボルで、GPTW1・PORT6・MPC.P67PFS・s_br を読む] 前提: サーバー起動済み。gdb-run に -NoElfArg -Mi -NonStop(-SerialSec なし。#uart が COM7 を使う)。読み取りのみ(レジスタは書かない)。
# 接続でリセット → 走らせる(20 秒。起動 → 同期)→ 止めて読む(A)→ 走らせて #uart b を 6 回(0 → 5 → 20 → 50 → 100 → 自動)、各回 2 秒後に止めて読む。
# 終了状態: 停止(接続を切るとき)。rfp-cli -sig -run で走らせ直す。
-gdb-set confirm off
-interpreter-exec console "file D:/workspace/rx72n/rx72n_stockview/jobs/artifacts/B1-product.elf"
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
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-exec-continue --thread 1
#sleep 1
#uart b
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_FORCE0\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-exec-continue --thread 1
#sleep 1
#uart b
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_FORCE5\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-exec-continue --thread 1
#sleep 1
#uart b
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_FORCE20\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-exec-continue --thread 1
#sleep 1
#uart b
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_FORCE50\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-exec-continue --thread 1
#sleep 1
#uart b
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_FORCE100\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-exec-continue --thread 1
#sleep 1
#uart b
#sleep 2
-exec-interrupt --all
#waitnew \*stopped 8
-interpreter-exec console "echo ==== MARK_B_AUTO\n"
-interpreter-exec console "print g_app_dbg.tick"
-interpreter-exec console "print s_br"
-interpreter-exec console "print s_bl_ok"
-interpreter-exec console "echo GPTW1 GTCR/GTUDDTYC/GTIOR:\n"
-interpreter-exec console "x/3xw 0xC212C"
-interpreter-exec console "echo GTST:\n"
-interpreter-exec console "x/1xw 0xC213C"
-interpreter-exec console "echo GTBER:\n"
-interpreter-exec console "x/1xw 0xC2140"
-interpreter-exec console "echo GTCNT(1st):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo GTCCRA/GTCCRB/GTCCRC/GTCCRE/GTCCRD/GTCCRF/GTPR/GTPBR:\n"
-interpreter-exec console "x/8xw 0xC214C"
-interpreter-exec console "echo GTCNT(2nd):\n"
-interpreter-exec console "x/1xw 0xC2148"
-interpreter-exec console "echo PORT6 PDR/PODR/PIDR/PMR:\n"
-interpreter-exec console "x/1xb 0x8C006"
-interpreter-exec console "x/1xb 0x8C026"
-interpreter-exec console "x/1xb 0x8C046"
-interpreter-exec console "x/1xb 0x8C066"
-interpreter-exec console "echo P67PFS:\n"
-interpreter-exec console "x/1xb 0x8C177"
-interpreter-exec console "echo MSTPCRA:\n"
-interpreter-exec console "x/1xw 0x80010"
-interpreter-exec console "echo ==== MARK_END\n"
-gdb-exit
