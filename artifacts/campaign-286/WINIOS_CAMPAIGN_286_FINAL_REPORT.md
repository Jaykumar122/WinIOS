# WINIOS CAMPAIGN 286 — FINAL ENGINEERING REPORT

**Campaign:** 286 (`286.0`–`286.24`)  
**Repository:** `D:\WinISO26\WinIOS\`  
**Branch:** `campaign-191r`  
**Parent Commit (Campaign 285):** `073434129cda3c9dbc5b90286579d5d9a1bee62a`  
**Pinned Upstream:** Apple XNU `xnu-10002.1.13` (`1031c584a5e37aff177559b9f69dbd3c8c3fd30a`, unmodified)  
**Target Profile:** iPhone 15 (`iPhone15,4`, `D37AP`, Apple A16 `T8120`), ARM64e, 16 KiB page granule  
**Compilers:** MSVC C++20 (`/W4 /WX /permissive-`), Zig `0.17.0` / Clang `22.1.8`

---

## 1. Executive Summary

Campaign 286 replaced Campaign 285's bounded wait-queue and `sched_edge` dispatch stubs with genuine unmodified upstream Apple XNU wait-queue (`waitq.o`), runqueue/processor-selection (`sched_dualq.o` + `sched_prim_dualq.o`), and turnstile (`turnstile.o`) objects, achieving end-to-end genuine two-thread blocking, wait-queue insertion, wakeup, runqueue re-insertion, redispatch, and continuation resumption on WinIOS's ARM64e guest CPU engine.

---

## 2. Genuine Upstream XNU Objects & Symbols Integrated

When `XnuRunnerConfig::use_genuine_dualq_and_waitq == true` (while preserving Campaign 285's `false` default):
- `D:\WinISO26\xnu_probe_isolated\gen_build\C286_WAITQ_RUNQ\osfmk_kern_waitq.o` (176,024 B): `__global_eventq`, `_waitq_init`, `_waitq_assert_wait64`, `_waitq_wakeup64_one`, `_waitq_wakeup64_all`, `_waitq_pull_thread_locked` (**Category A `GenuineUpstream`**).
- `D:\WinISO26\xnu_probe_isolated\gen_build\C286_WAITQ_RUNQ\osfmk_kern_sched_prim_dualq.o` (422,536 B): `_assert_wait`, `_clear_wait`, `_thread_block_reason`, `_thread_wakeup_prim`, `_thread_go`, `_thread_setrun`, `_thread_terminate` (**Category A `GenuineUpstream`**).
- `D:\WinISO26\xnu_probe_isolated\gen_build\C283_MIG_AND_DEPS\probes\osfmk_kern_sched_dualq.o`: `_sched_dualq_dispatch` (**Category A `GenuineUpstream`**).
- `D:\WinISO26\xnu_probe_isolated\gen_build\C283_MIG_AND_DEPS\compiled_objs\osfmk_kern_turnstile.o` (**Category A `GenuineUpstream`**).
- Supporting `WinIOSArchitectural` / `TestHarnessStub` bindings in `src/loader/xnu_continuation_scheduler_runner.cpp`: `_recount_snapshot` / `_recount_snapshot_speculative` (`CNTVCT_EL0` monotonic timebase), `_absolutetime_to_nanoseconds`, `_waitq_lck_grp`, `_pset0`, `_processor_array`, `_sched_edge_shared_rsrc_runnable_load`, `_sched_edge_cluster_cumulative_count`, and `_thread_group_uses_immediate_ipi`.

---

## 3. Compiler-Derived ABI Verification (`src/kernel/xnu_thread_task_abi.h`)

Verified against `D:\WinISO26\xnu_probe_isolated\gen_build\C286_WAITQ_RUNQ\c286_offsets.ll`:
- `sizeof(struct thread) == 1328`, `wait_event == 24`, `runq == 32`, `waitq == 40`, `sched_mode == 484`, `sched_pri == 508`, `base_pri == 510`, `last_processor == 648`, `chosen_processor == 656`, `c_switch == 716`, `p_switch == 720`, `ps_switch == 724`.
- `sizeof(struct processor) == 1472`, `runq == 512`, `processor_primary == 1392`.
- `sizeof(struct processor_set) == 16000`, `sched_lock == 256`, `pset_runq == 272`, `node == 15664`, `sizeof(struct pset_node) == 80`.
- `sizeof(struct run_queue) == 816`, `sizeof(struct waitq) == 24`.

---

## 4. Genuine End-to-End Execution & Trace

`stage286_genuine_waitq_runq_lifecycle_tests` (`25` checks, `0` failed) executes and verifies:
1. `THREAD_A_STARTED` -> `__global_eventq` -> `_waitq_init(&g_boot_waitq, WQT_QUEUE, SYNC_POLICY_FIFO)`.
2. `THREAD_A_ASSERT_WAIT` -> `_assert_wait(0x701234, THREAD_UNINT)` -> `waitq.o:_waitq_assert_wait64` (`THREAD_WAITING`, `TH_WAIT|TH_UNINT`, `wait_event=0x701234`).
3. `_thread_setrun(t_b)` -> genuine `choose_processor` + `sched_dualq_processor_enqueue` (`pset0.pset_runq.count=1`).
4. `THREAD_A_BLOCKED` -> `_thread_block_reason(signed_cont_a, kParamA, 0)` -> `_Call_continuation` -> `THREAD_B_DISPATCHED` (`t_b` active, `t_a` `TH_RUN` cleared).
5. `THREAD_B_WAKEUP_THREAD_A` -> `_thread_wakeup_prim(0x701234, FALSE, THREAD_AWAKENED)` -> `waitq.o:_waitq_wakeup64_all` -> `_thread_go` -> `THREAD_A_ENQUEUED` (`t_a` removed from waitq, `TH_RUN` set, `pset0.pset_runq.count=1`).
6. `THREAD_B_BLOCKED` -> `_thread_block_reason(signed_cont_b, 0, 0)` -> `_Call_continuation` -> `THREAD_A_RESUMED_CONTINUATION` -> `THREAD_A_WAIT_COMPLETE` (`TPIDR_EL1 == t_a`, `x0 == kParamA`, `x1 == THREAD_AWAKENED`, `PAN=1`, `SSBS=1`, `DAIF & 0x7 == 0`, `TPIDRRO_EL0 == kTpidrroEl0A`, `FPCR == kFpcrInit`).

---

## 5. Multi-Waiter, DualQ Priority, 2-Core SMP, Replay & Adversarial Suite

`stage286_smp_waitq_runq_adversarial_tests` (`157` checks, `0` failed; combined Campaign 286 total: **182 assertions, 0 failed**):
- Multi-waiter FIFO (`one_thread=TRUE` vs `FALSE`), `THREAD_TIMED_OUT`, `KERN_NOT_WAITING` on empty/unknown events, `_clear_wait(..., THREAD_INTERRUPTED)`.
- DualQ priority ordering (`47 -> 31 -> 10`) via `_thread_setrun` + `_thread_block_reason`.
- 2-core `winios::SMPCluster` cross-core wakeup + GICv3 SGI delivery (`send_sgi(1, 1)` -> `evaluate()` -> `GICR_ICPENDR0` clear) + independent core state.
- 8 MiB RAM + CPU snapshot/restore deterministic replay (bit-identical `final_pc`, `x0`, `sp`, `pc_trace.size()`, `tpidr_el1`, `c_switch`, `runq_count`, `PAN`, `SSBS`, `DAIF`).
- Adversarial forged continuation PAC (`BRAAZ` trap), forged `kstackptr` PAC rejection, `_lck_ticket_lock` / `_lck_ticket_lock_try` / `_lck_ticket_assert_owned` / `_lck_ticket_unlock`, `_thread_terminate(NULL) == 4`, `PAN=0`/`SSBS=0` preservation, and 8-event waitq bucket sweep.

---

## 6. Stage Summary (`286.0`–`286.24`)

- `286.0`: Baseline & protected asset SHA-256 gate — PASS.
- `286.1`–`286.2`: Wave 1 five-agent recon (waitq, dualq/runq, lifecycle, ARM64e/SMP/replay, provenance) — PASS.
- `286.3`: Isolated Zig/Clang compilation & `c286_offsets.ll` ABI probe — PASS.
- `286.4`–`286.10`: `xnu_thread_task_abi.h` offsets + `xnu_continuation_scheduler_runner` genuine `waitq.o`/`turnstile.o`/`sched_dualq.o`/`sched_prim_dualq.o` integration + `CNTVCT_EL0` `recount_snapshot` + 16 KiB identity MMU — PASS.
- `286.11`–`286.16`: End-to-end two-thread block/wakeup/redispatch/continuation + JSONL trace + `pc_trace` cross-TU verification — PASS.
- `286.17`–`286.21`: Multi-waiter FIFO, DualQ priority, 2-core `SMPCluster` + GICv3 SGI, snapshot/replay, and adversarial PAC/PAN/SSBS/ticket-lock suite (`182` total Campaign 286 assertions) — PASS.
- `286.22`: Wave 5 five-agent independent audit (Agents A–E) + `pc_trace`/trace-timing polish — PASS.
- `286.23`: Full unfiltered Debug (`1256 passed, 1 skipped #383, 0 failed`) & RelWithDebInfo (`1256 passed, 1 skipped #383, 0 failed`) CTest (`--parallel 1`) — PASS.
- `286.24`: Final report, SHA-256 manifest, protected-asset verification, and controlled local commit on `campaign-191r` — PASS.

---

## 7. Protected Assets & Cleanliness Verification

- `D:\WinISO26\WinIOS_README.md`: `61F4D078D5071B5AB16093EB5418ED15AFB7ED41CD3C84F080CE44E196EA7FEF` (unchanged)
- `D:\WinISO26\WinIOS\docs\progress.md`: `447E7B5AB74B9331CBE618BEA6561ABA83C4D291DC5CCC16DF1D72023C462212` (unchanged)
- `D:\WinISO26\WinISO26_README.md`: nonexistent (`False`)
- `D:\WinISO26\xnu-10002.1.13\`: clean at `1031c584a5e37aff177559b9f69dbd3c8c3fd30a`
- `D:\WinISO26\Inferno-Research\`: untouched
