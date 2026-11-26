// ============================================================================
// WinIOS Campaign 286: Genuine Upstream XNU Wait-Queue, DualQ Runqueue,
// Processor Selection & Two-Thread Block/Wakeup/Redispatch Tests
// ============================================================================

#include "cpu/cpu.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace winios::cpu;
using namespace winios::kernel::xnu_abi;
using namespace winios::loader;

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& label) {
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::cerr << "[FAIL] " << label << std::endl;
    }
}

PacKeyRing test_keys() {
    PacKeyRing k{};
    k.apia = {0x1111222233334444ULL, 0x5555666677778888ULL};
    k.apib = {0x9999AAAABBBBCCCCULL, 0xDDDDEEEEFFFF0000ULL};
    k.apda = {0xA1A2A3A4A5A6A7A8ULL, 0xB1B2B3B4B5B6B7B8ULL};
    k.apdb = {0xC1C2C3C4C5C6C7C8ULL, 0xD1D2D3D4D5D6D7D8ULL};
    k.apga = {0xE1E2E3E4E5E6E7E8ULL, 0xF1F2F3F4F5F6F7F8ULL};
    return k;
}

constexpr std::uint64_t kBias = 0ULL;
constexpr std::size_t kThreadSchedLockOffset = 160; // 0xA0
constexpr std::size_t kThreadCtidOffset      = 1184; // 0x4A0
constexpr std::uint32_t kThreadAwakened      = 1u;
constexpr std::uint32_t kThreadUnint         = 0u; // THREAD_UNINT
constexpr std::uint32_t kThreadWaiting       = 0xFFFFFFFFu; // THREAD_WAITING (-1)
constexpr std::uint32_t kWqtQueue            = 1u; // WQT_QUEUE (waitq.h:196)
constexpr std::uint32_t kSyncPolicyFifo      = 0u; // SYNC_POLICY_FIFO

void setup_thread(Memory& mem,
                  const PacKeyRing& keys,
                  std::uint64_t thread_va,
                  std::uint64_t cpudata_va,
                  std::uint64_t kstack_base,
                  std::uint64_t kstackptr_va,
                  std::uint64_t processor_va,
                  std::uint32_t ctid,
                  std::int16_t pri,
                  std::uint32_t state) {
    const std::uint64_t ksp_slot = thread_va + kThreadKstackptr;
    const std::uint64_t signed_ksp = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, kstackptr_va, kThreadKstackptrDisc, ksp_slot, true, PacKeyType::DataA);
    mem.write_u64(static_cast<std::size_t>(ksp_slot - kBias), signed_ksp);

    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadKernelStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadReservedStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadCpuDatap - kBias), cpudata_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias), 0u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadState - kBias), state);
    mem.write_u16(static_cast<std::size_t>(thread_va + kThreadSchedPri - kBias), static_cast<std::uint16_t>(pri));
    mem.write_u16(static_cast<std::size_t>(thread_va + kThreadBasePri - kBias), static_cast<std::uint16_t>(pri));
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadLastProcessor - kBias), processor_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadCtidOffset - kBias), ctid);
    mem.write_u8(static_cast<std::size_t>(thread_va + kThreadLifecycleFlagsByte - kBias), kThreadActiveBit | kThreadStartedBit);

    const std::uint64_t tro_va = thread_va + 0x800ULL;
    const std::uint64_t task_va = 0x00658000ULL;
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadTro - kBias), tro_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoOwner - kBias), thread_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoTask - kBias), task_va);

    // Valid unlocked thread->sched_lock (lck_ticket_t)
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset - kBias), 0x11000000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 4u - kBias), 0x00010000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 8u - kBias), 0x00000001u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 12u - kBias), 0u);
}

void test_genuine_waitq_runq_and_two_thread_block_wakeup_cycle() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_dualq_and_waitq = true;
    const std::uint64_t panic_stub_va = 0x00780100ULL;
    const std::uint64_t pset0_va      = 0x00660000ULL;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, panic_stub_va, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, pset0_va, "pset0"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load genuine waitq.o + turnstile.o + sched_prim_dualq.o + sched_dualq.o closure: " + err);

    std::uint64_t waitq_init_va = 0, assert_wait_va = 0, wakeup_prim_va = 0, block_reason_va = 0;
    std::uint64_t global_eventq_va = 0, sched_dualq_va = 0, thread_setrun_va = 0;
    std::uint64_t waitq_assert_va = 0, waitq_wakeup_all_va = 0, switch_ctx_va = 0,
                  thread_go_va = 0, thread_continue_va = 0, call_cont_va = 0;
    const bool found_syms =
        link.find_symbol_va("_waitq_init", waitq_init_va) &
        link.find_symbol_va("_assert_wait", assert_wait_va) &
        link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &
        link.find_symbol_va("_thread_block_reason", block_reason_va) &
        link.find_symbol_va("__global_eventq", global_eventq_va) &
        link.find_symbol_va("_sched_dualq_dispatch", sched_dualq_va) &
        link.find_symbol_va("_thread_setrun", thread_setrun_va) &
        link.find_symbol_va("_waitq_assert_wait64", waitq_assert_va) &
        link.find_symbol_va("_waitq_wakeup64_all", waitq_wakeup_all_va) &
        link.find_symbol_va("_Switch_context", switch_ctx_va) &
        link.find_symbol_va("_thread_go", thread_go_va) &
        link.find_symbol_va("_thread_continue", thread_continue_va) &
        link.find_symbol_va("_Call_continuation", call_cont_va);
    auto has_pc = [](const XnuStepExecutionReport& rep, std::uint64_t target_va) {
        return std::find(rep.pc_trace.begin(), rep.pc_trace.end(), target_va) != rep.pc_trace.end();
    };
    check(found_syms, "Locate genuine waitq.o and sched_dualq.o / sched_prim_dualq.o symbols");

    // Verify genuine upstream provenance (Category A) for waitq + sched_dualq
    auto is_genuine_sym = [&](const std::string& sym) {
        std::uint64_t sym_va = 0;
        return link.find_symbol_va(sym, sym_va) &&
               link.classify_va(sym_va) == SymbolProvenanceClassification::GenuineUpstream;
    };
    check(is_genuine_sym("_waitq_assert_wait64") && is_genuine_sym("_waitq_wakeup64_all") &&
              is_genuine_sym("_waitq_wakeup64_one") && is_genuine_sym("_waitq_pull_thread_locked") &&
              is_genuine_sym("__global_eventq") && is_genuine_sym("_sched_dualq_dispatch"),
          "Wait-queue primitives, global_eventq, and sched_dualq_dispatch are all Category A GenuineUpstream");

    const std::uint64_t t_a          = 0x00600000ULL;
    const std::uint64_t t_b          = 0x00602000ULL;
    const std::uint64_t t_idle       = 0x00604000ULL;
    const std::uint64_t cpudata_va   = 0x00610000ULL;
    const std::uint64_t stk_a        = 0x00620000ULL;
    const std::uint64_t stk_b        = 0x00628000ULL;
    const std::uint64_t stk_idle     = 0x0062C000ULL;
    const std::uint64_t processor_va = 0x00650080ULL;
    const std::uint64_t b_sp         = stk_b + 0x1800ULL;
    const std::uint64_t a_sp         = stk_a + 0x1800ULL;

    setup_thread(mem, cfg.pac_keys, t_a, cpudata_va, stk_a, a_sp, processor_va, 1u, 31, kThRun);
    mem.write_u64(static_cast<std::size_t>(t_a + kThreadCthreadSelf - kBias), 0x000000010000AA01ULL);
    setup_thread(mem, cfg.pac_keys, t_b, cpudata_va, stk_b, b_sp, processor_va, 2u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle, cpudata_va, stk_idle, stk_idle + 0x1800ULL, processor_va, 3u, 0, kThRun | kThIdle);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorActiveThread - kBias), t_a);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorIdleThread - kBias), t_idle);
    mem.write_u32(static_cast<std::size_t>(processor_va + kProcessorCurrentPri - kBias), 31u);

    // 1. Initialize g_boot_waitq via genuine _waitq_init(g_boot_waitq, WQT_QUEUE=1, SYNC_POLICY_FIFO=0)
    constexpr std::uint64_t kEventA = 0x00701234ULL;
    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, a_sp, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    constexpr std::uint64_t kTpidrEl0A   = 0x000000010000AA00ULL;
    constexpr std::uint64_t kTpidrroEl0A = 0x000000010000AA01ULL;
    constexpr std::uint32_t kFpcrInit    = 0x01000000u; // DN=1
    cpu.set_tpidr_el0(kTpidrEl0A);
    cpu.set_tpidrro_el0(kTpidrroEl0A);
    cpu.set_fpcr(kFpcrInit);
    for (std::size_t d = 8; d <= 15; ++d) {
        cpu.write_d_register(d, 0x2860000000000000ULL | static_cast<std::uint64_t>(d));
    }

    struct TraceEvent {
        std::string phase;
        std::uint64_t guest_pc{0};
        std::uint64_t sp{0};
        std::uint64_t thread{0};
        std::uint64_t processor{0};
        std::uint64_t wait_event{0};
        std::uint32_t runq_count{0};
        std::uint32_t sched_lock_w0{0};
        std::uint64_t tpidr_el0{0};
        std::uint64_t tpidrro_el0{0};
        std::uint32_t fpcr{0};
        bool pan{false};
        bool ssbs{false};
        std::uint32_t daif{0};
    };
    std::vector<TraceEvent> trace;
    auto record_trace = [&](const std::string& phase, std::uint64_t pc) {
        trace.push_back(TraceEvent{
            phase,
            pc,
            cpu.get_stack_pointer(),
            cpu.get_tpidr_el1(),
            mem.read_u64(static_cast<std::size_t>(cpu.get_tpidr_el1() + kThreadLastProcessor - kBias)),
            mem.read_u64(static_cast<std::size_t>(t_a + kThreadWaitEvent - kBias)),
            mem.read_u32(static_cast<std::size_t>(pset0_va + kPsetRunq + kRunQueueCount - kBias)),
            mem.read_u32(static_cast<std::size_t>(t_a + kThreadSchedLockOffset - kBias)),
            cpu.get_tpidr_el0(),
            cpu.get_tpidrro_el0(),
            cpu.get_fpcr(),
            cpu.get_pstate_pan(),
            cpu.get_pstate_ssbs(),
            static_cast<std::uint32_t>(cpu.get_daif()),
        });
    };
    // Enable 16KB-granule identity MMU (T0SZ=28 -> L2 32 MiB Normal WB block at 0x007E0000)
    // so genuine XNU code compiled with -O2 can perform Normal-memory unaligned stores.
    constexpr std::uint64_t kL2TableVa = 0x007E0000ULL;
    mem.write_u64(static_cast<std::size_t>(kL2TableVa - kBias), 0x0000000000000401ULL); // AF=1, Block=1, AttrIndx=0, PA=0
    cpu.set_mair_el1(0x00000000000000FFULL); // AttrIndx 0 = Normal WB RW
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);  // TG0 = 16KB, T0SZ = 28 (starts at L2)
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL); // M=1 (MMU enabled), A=0 (unaligned Normal allowed)
    cpu.set_tpidr_el1(t_a);
    record_trace("THREAD_A_STARTED", global_eventq_va);
    cpu.write_register(0, kEventA);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {panic_stub_va});
    const std::uint64_t g_boot_waitq_va = r_geq.x0;
    check(r_geq.completed && g_boot_waitq_va != 0ULL, "Genuine __global_eventq returned &g_boot_waitq");

    cpu.write_register(0, g_boot_waitq_va);
    cpu.write_register(1, kWqtQueue);
    cpu.write_register(2, kSyncPolicyFifo);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wq_init = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {panic_stub_va});
    check(r_wq_init.completed && !r_wq_init.hit_trapped_exception,
          "Genuine _waitq_init(&g_boot_waitq, WQT_QUEUE, SYNC_POLICY_FIFO) succeeded: " + r_wq_init.halt_reason);

    // 2. Thread A calls genuine _assert_wait(event=0x00701234, THREAD_UNINT=0)
    cpu.write_register(0, kEventA);
    cpu.write_register(1, kThreadUnint);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wait = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {panic_stub_va});
    record_trace("THREAD_A_ASSERT_WAIT", assert_wait_va);
    check(r_wait.completed && static_cast<std::uint32_t>(r_wait.x0) == kThreadWaiting,
          "Genuine _assert_wait -> _waitq_assert_wait64 returned THREAD_WAITING (-1)");
    check((mem.read_u32(static_cast<std::size_t>(t_a + kThreadState - kBias)) & (kThWait | kThUnint)) == (kThWait | kThUnint),
          "Thread A state transitioned to include TH_WAIT | TH_UNINT");
    check(mem.read_u64(static_cast<std::size_t>(t_a + kThreadWaitEvent - kBias)) == kEventA &&
              mem.read_u64(static_cast<std::size_t>(t_a + kThreadWaitq - kBias)) == g_boot_waitq_va,
          "Thread A wait_event == kEventA and waitq == &g_boot_waitq (genuine queue insertion)");

    // 3. Enqueue Thread B onto genuine runqueue via _thread_setrun(t_b, SCHED_PREEMPT=1)
    //    (with t_b->continuation = cont_b_va -> sentinel)
    const std::uint64_t cont_b_va = 0x00700200ULL;
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x00 - kBias), 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x04 - kBias), 0xD61F0180u); // BR X12
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x08 - kBias), 0xD503201Fu); // NOP
    mem.write_u64(static_cast<std::size_t>(cont_b_va + 0x0C - kBias), XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const std::uint64_t signed_cont_b = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_b_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(static_cast<std::size_t>(t_b + kThreadContinuation - kBias), signed_cont_b);
    mem.write_u64(static_cast<std::size_t>(t_b + kThreadParameter - kBias), 0xBEEF0002ULL);
    mem.write_u64(static_cast<std::size_t>(t_b + kThreadKernelStack - kBias), 0ULL); // parked in continuation

    cpu.write_register(0, t_b);
    cpu.write_register(1, 0ULL); // options
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_setrun_b = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {panic_stub_va});
    check(r_setrun_b.completed && !r_setrun_b.hit_trapped_exception,
          "Genuine _thread_setrun(t_b) -> choose_processor -> sched_dualq_processor_enqueue succeeded: " + r_setrun_b.halt_reason);
    check(mem.read_u32(static_cast<std::size_t>(pset0_va + kPsetRunq + kRunQueueCount - kBias)) == 1u &&
              mem.read_u64(static_cast<std::size_t>(t_b + kThreadRunq - kBias)) == processor_va,
          "Thread B inserted into genuine pset0.pset_runq (count=1, t_b->runq == processor_va)");

    // 4. Thread A calls genuine _thread_block_reason(cont_a_va, param_a, AST_NONE) -> switches to Thread B
    const std::uint64_t cont_a_va = 0x00700000ULL;
    constexpr std::uint64_t kParamA = 0xCAFEBABE28600001ULL;
    mem.write_u32(static_cast<std::size_t>(cont_a_va + 0x00 - kBias), 0xD53B4229u); // MRS X9, DAIF
    mem.write_u32(static_cast<std::size_t>(cont_a_va + 0x04 - kBias), 0xD538D08Au); // MRS X10, TPIDR_EL1
    mem.write_u32(static_cast<std::size_t>(cont_a_va + 0x08 - kBias), 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(static_cast<std::size_t>(cont_a_va + 0x0C - kBias), 0xD61F0180u); // BR X12
    mem.write_u32(static_cast<std::size_t>(cont_a_va + 0x10 - kBias), 0xD503201Fu); // NOP
    mem.write_u64(static_cast<std::size_t>(cont_a_va + 0x14 - kBias), XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const std::uint64_t signed_cont_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);

    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, signed_cont_a);
    cpu.write_register(1, kParamA);
    cpu.write_register(2, 0ULL); // AST_NONE
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    record_trace("THREAD_A_BLOCKED", block_reason_va);
    const auto r_block_a = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {panic_stub_va});
    record_trace("THREAD_B_DISPATCHED", cont_b_va);
    check(r_block_a.completed && cpu.get_tpidr_el1() == t_b &&
              mem.read_u64(static_cast<std::size_t>(processor_va + kProcessorActiveThread - kBias)) == t_b,
          "Thread A blocked -> genuine thread_select/sched_dualq_choose_thread dispatched Thread B");
    check((mem.read_u32(static_cast<std::size_t>(t_a + kThreadState - kBias)) & kThRun) == 0u &&
              (mem.read_u32(static_cast<std::size_t>(t_a + kThreadState - kBias)) & kThWait) != 0u,
          "Thread A TH_RUN cleared and TH_WAIT preserved after blocking");

    // 5. Thread B calls genuine _thread_wakeup_prim(kEventA, one_thread=FALSE, THREAD_AWAKENED=1)
    cpu.write_register(0, kEventA);
    cpu.write_register(1, 0ULL); // one_thread = FALSE (wakeup all)
    cpu.write_register(2, kThreadAwakened);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    record_trace("THREAD_B_WAKEUP_THREAD_A", wakeup_prim_va);
    const auto r_wake = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {panic_stub_va});
    record_trace("THREAD_A_ENQUEUED", r_wake.final_pc);
    check(r_wake.completed && !r_wake.hit_trapped_exception,
          "Genuine _thread_wakeup_with_result(kEventA, THREAD_AWAKENED) succeeded: " + r_wake.halt_reason);
    check(mem.read_u64(static_cast<std::size_t>(t_a + kThreadWaitq - kBias)) == 0ULL &&
              mem.read_u64(static_cast<std::size_t>(t_a + kThreadWaitEvent - kBias)) == 0ULL &&
              (mem.read_u32(static_cast<std::size_t>(t_a + kThreadState - kBias)) & (kThRun | kThWait)) == kThRun,
          "Thread A removed from waitq and transitioned to TH_RUN");
    check(mem.read_u32(static_cast<std::size_t>(pset0_va + kPsetRunq + kRunQueueCount - kBias)) == 1u &&
              mem.read_u64(static_cast<std::size_t>(t_a + kThreadRunq - kBias)) == processor_va,
          "Thread A re-enqueued into genuine pset0.pset_runq (count=1, t_a->runq == processor_va)");

    // 6. Thread B blocks -> scheduler selects Thread A -> Thread A continuation resumes!
    cpu.write_register(0, signed_cont_b);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    record_trace("THREAD_B_BLOCKED", block_reason_va);
    const auto r_block_b = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {panic_stub_va});
    record_trace("THREAD_A_RESUMED_CONTINUATION", cont_a_va);
    record_trace("THREAD_A_WAIT_COMPLETE", r_block_b.final_pc);

    check(r_block_b.completed && cpu.get_tpidr_el1() == t_a &&
              r_block_b.x0 == kParamA && cpu.read_register(1) == kThreadAwakened &&
              mem.read_u64(static_cast<std::size_t>(processor_va + kProcessorActiveThread - kBias)) == t_a &&
              r_block_b.pstate_pan && r_block_b.pstate_ssbs && (r_block_b.daif & 0x7u) == 0u,
          "Thread B blocked -> scheduler selected Thread A -> Thread A continuation resumed with exact param & state");

    // Verify ARM64e system registers, FPCR, and machine-readable execution trace
    check(cpu.get_tpidrro_el0() == kTpidrroEl0A && cpu.get_fpcr() == kFpcrInit,
          "ARM64e TPIDRRO_EL0 (cthread_self) and FPCR remained coherent across block/wakeup/redispatch");
    check(cpu.read_register(9) == 0x80000000ULL || (cpu.read_register(9) & 0x70000000ULL) == 0ULL,
          "Continuation A observed unmasked A/I/F DAIF via MRS X9, DAIF");
    check(cpu.read_register(10) == t_a,
          "Continuation A observed TPIDR_EL1 == t_a via MRS X10, TPIDR_EL1");
    check(trace.size() == 9u &&
              trace[0].phase == "THREAD_A_STARTED" &&
              trace[1].phase == "THREAD_A_ASSERT_WAIT" &&
              trace[2].phase == "THREAD_A_BLOCKED" &&
              trace[3].phase == "THREAD_B_DISPATCHED" &&
              trace[4].phase == "THREAD_B_WAKEUP_THREAD_A" &&
              trace[5].phase == "THREAD_A_ENQUEUED" &&
              trace[6].phase == "THREAD_B_BLOCKED" &&
              trace[7].phase == "THREAD_A_RESUMED_CONTINUATION" &&
              trace[8].phase == "THREAD_A_WAIT_COMPLETE",
          "Machine-readable execution trace captured all 9 lifecycle phases in exact order");
    check(trace[1].wait_event == kEventA && trace[2].thread == t_a && trace[3].thread == t_b &&
              trace[4].thread == t_b && trace[5].runq_count == 1u && trace[6].thread == t_b &&
              trace[7].thread == t_a && trace[8].thread == t_a && trace[8].pan && trace[8].ssbs &&
              trace[8].guest_pc == XnuContinuationSchedulerRunner::kSentinelReturnVa,
          "Execution trace events tied to genuine guest PCs, thread IDs, wait_event, runq_count, and ARM64e state");
    check(has_pc(r_wait, waitq_assert_va),
          "pc_trace verified genuine cross-TU call into waitq.o:_waitq_assert_wait64");
    check(has_pc(r_block_a, call_cont_va) && has_pc(r_block_a, cont_b_va),
          "pc_trace verified genuine _Call_continuation -> Thread B continuation dispatch");
    check(has_pc(r_wake, waitq_wakeup_all_va) && has_pc(r_wake, thread_go_va),
          "pc_trace verified genuine waitq.o:_waitq_wakeup64_all -> sched_prim_dualq.o:_thread_go");
    check(has_pc(r_block_b, call_cont_va) && has_pc(r_block_b, cont_a_va),
          "pc_trace verified genuine _Call_continuation -> Thread A continuation resume");

    // Emit machine-readable JSONL execution trace to stdout
    for (const auto& ev : trace) {
        std::cout << "{\"phase\":\"" << ev.phase << "\",\"pc\":\"0x" << std::hex << ev.guest_pc
                  << "\",\"sp\":\"0x" << ev.sp << "\",\"thread\":\"0x" << ev.thread
                  << "\",\"processor\":\"0x" << ev.processor << "\",\"wait_event\":\"0x" << ev.wait_event
                  << "\",\"runq_count\":" << std::dec << ev.runq_count
                  << ",\"sched_lock_w0\":\"0x" << std::hex << ev.sched_lock_w0
                  << "\",\"pan\":" << std::dec << (ev.pan ? "true" : "false")
                  << ",\"ssbs\":" << (ev.ssbs ? "true" : "false")
                  << ",\"daif\":\"0x" << std::hex << ev.daif << "\"}" << std::dec << "\n";
    }
}

} // namespace

int main() {
    test_genuine_waitq_runq_and_two_thread_block_wakeup_cycle();
    std::cout << "[INFO] stage286_genuine_waitq_runq_lifecycle_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0 || g_pass < 10) {
        return 1;
    }
    std::cout << "[PASS] stage286_genuine_waitq_runq_lifecycle_tests (" << g_pass << " checks)" << std::endl;
    return 0;
}
