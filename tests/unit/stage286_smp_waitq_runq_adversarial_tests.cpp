// ============================================================================
// WinIOS Campaign 286: Genuine Upstream XNU Wait-Queue Multi-Waiter,
// DualQ Priority Ordering, 2-Core SMP Cross-Core Wakeup, Snapshot/Replay &
// Adversarial PAC/PAN/Lock Tests
// ============================================================================

#include "cpu/cpu.h"
#include "cpu/smp_cluster.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"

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

constexpr std::uint64_t kBias                  = 0ULL;
constexpr std::size_t kThreadSchedLockOffset   = 160;
constexpr std::size_t kThreadCtidOffset        = 1184;
constexpr std::uint32_t kThreadAwakened        = 1u;
constexpr std::uint32_t kThreadTimedOut        = 2u;
constexpr std::uint32_t kThreadInterrupted     = 3u;
constexpr std::uint32_t kThreadUnint           = 0u;
constexpr std::uint32_t kThreadInterruptible   = 1u;
constexpr std::uint32_t kThreadAbortsafe       = 2u;
constexpr std::uint32_t kThreadWaiting         = 0xFFFFFFFFu;
constexpr std::uint32_t kWqtQueue              = 1u;
constexpr std::uint32_t kSyncPolicyFifo        = 0u;
constexpr std::uint64_t kPanicStubVa           = 0x00780100ULL;
constexpr std::uint64_t kPset0Va               = 0x00660000ULL;
constexpr std::uint64_t kProcessor0Va          = 0x00650080ULL;
constexpr std::uint64_t kProcessor1Va          = 0x00650800ULL;
constexpr std::uint64_t kProcessorArrayVa      = 0x00780900ULL;
constexpr std::uint64_t kL2TableVa             = 0x007E0000ULL;

XnuRunnerConfig make_c286_config() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_dualq_and_waitq = true;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, kPset0Va, "pset0"},
    };
    return cfg;
}

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(static_cast<std::size_t>(kL2TableVa - kBias), 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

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

    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset - kBias), 0x11000000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 4u - kBias), 0x00010000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 8u - kBias), 0x00000001u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 12u - kBias), 0u);
}

void write_sentinel_continuation(Memory& mem, std::uint64_t va) {
    mem.write_u32(static_cast<std::size_t>(va + 0x00 - kBias), 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(static_cast<std::size_t>(va + 0x04 - kBias), 0xD61F0180u); // BR X12
    mem.write_u32(static_cast<std::size_t>(va + 0x08 - kBias), 0xD503201Fu); // NOP
    mem.write_u64(static_cast<std::size_t>(va + 0x0C - kBias), XnuContinuationSchedulerRunner::kSentinelReturnVa);
}

// ============================================================================
// 1. Multi-waiter FIFO wakeup, one_thread vs all, wait results & clear_wait
// ============================================================================
void test_waitq_multiwaiter_and_wakeup_variants() {
    const XnuRunnerConfig cfg = make_c286_config();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "MultiWaiter: load genuine closure");

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0,
                  wakeup_prim_va = 0, clear_wait_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_clear_wait", clear_wait_va),
          "MultiWaiter: locate waitq symbols");

    const std::uint64_t t1 = 0x00600000ULL, t2 = 0x00602000ULL, t3 = 0x00604000ULL;
    const std::uint64_t cpudata_va = 0x00610000ULL;
    setup_thread(mem, cfg.pac_keys, t1, cpudata_va, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 11u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t2, cpudata_va, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 12u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t3, cpudata_va, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 13u, 31, kThRun);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);

    constexpr std::uint64_t kEventMulti = 0x00705500ULL;
    cpu.set_tpidr_el1(t1);
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    const std::uint64_t wq_va = r_geq.x0;
    check(r_geq.completed && wq_va != 0ULL, "MultiWaiter: __global_eventq returned valid waitq");

    cpu.write_register(0, wq_va);
    cpu.write_register(1, kWqtQueue);
    cpu.write_register(2, kSyncPolicyFifo);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_init = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_init.completed, "MultiWaiter: _waitq_init succeeded");

    // t1 asserts wait (THREAD_UNINT)
    cpu.set_tpidr_el1(t1);
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, kThreadUnint);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_w1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_w1.completed && static_cast<std::uint32_t>(r_w1.x0) == kThreadWaiting,
          "MultiWaiter: t1 _assert_wait returned THREAD_WAITING");
    check(mem.read_u64(t1 + kThreadWaitq) == wq_va && mem.read_u64(t1 + kThreadWaitEvent) == kEventMulti,
          "MultiWaiter: t1 linked to waitq with kEventMulti");

    // t2 asserts wait (THREAD_INTERRUPTIBLE)
    cpu.set_tpidr_el1(t2);
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, kThreadInterruptible);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_w2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_w2.completed && static_cast<std::uint32_t>(r_w2.x0) == kThreadWaiting,
          "MultiWaiter: t2 _assert_wait returned THREAD_WAITING");
    check(mem.read_u64(t2 + kThreadWaitq) == wq_va && mem.read_u64(t2 + kThreadWaitEvent) == kEventMulti,
          "MultiWaiter: t2 linked to waitq with kEventMulti");
    check((mem.read_u32(t2 + kThreadState) & kThWait) != 0u,
          "MultiWaiter: t2 has TH_WAIT set");

    // Clear TH_RUN on t1 and t2 as if blocked
    mem.write_u32(t1 + kThreadState, mem.read_u32(t1 + kThreadState) & ~kThRun);
    mem.write_u32(t2 + kThreadState, mem.read_u32(t2 + kThreadState) & ~kThRun);

    // Wakeup ONE thread with THREAD_AWAKENED -> FIFO wakes t1, leaves t2 waiting
    cpu.set_tpidr_el1(t3);
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, 1ULL); // one_thread = TRUE
    cpu.write_register(2, kThreadAwakened);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk_one = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_wk_one.completed && !r_wk_one.hit_trapped_exception,
          "MultiWaiter: _thread_wakeup_prim(one_thread=TRUE) completed");
    check(mem.read_u64(t1 + kThreadWaitq) == 0ULL && mem.read_u64(t1 + kThreadWaitEvent) == 0ULL,
          "MultiWaiter: FIFO wakeup_one dequeued t1 first");
    check(mem.read_u32(t1 + kThreadWaitResult) == kThreadAwakened,
          "MultiWaiter: t1 wait_result == THREAD_AWAKENED");
    check((mem.read_u32(t1 + kThreadState) & kThRun) != 0u &&
              (mem.read_u32(t1 + kThreadState) & kThWait) == 0u,
          "MultiWaiter: t1 transitioned to TH_RUN");
    check(mem.read_u64(t2 + kThreadWaitq) == wq_va && mem.read_u64(t2 + kThreadWaitEvent) == kEventMulti,
          "MultiWaiter: t2 remained queued in waitq after wakeup_one");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 1u,
          "MultiWaiter: pset0.pset_runq.count == 1 after wakeup_one");

    // Wakeup ALL remaining with THREAD_TIMED_OUT -> wakes t2
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, 0ULL); // one_thread = FALSE
    cpu.write_register(2, kThreadTimedOut);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk_all = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_wk_all.completed && !r_wk_all.hit_trapped_exception,
          "MultiWaiter: _thread_wakeup_prim(one_thread=FALSE, THREAD_TIMED_OUT) completed");
    check(mem.read_u64(t2 + kThreadWaitq) == 0ULL && mem.read_u32(t2 + kThreadWaitResult) == kThreadTimedOut,
          "MultiWaiter: t2 dequeued with wait_result == THREAD_TIMED_OUT");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 2u,
          "MultiWaiter: pset0.pset_runq.count == 2 after second wakeup");

    // Wakeup on empty waitq -> KERN_NOT_WAITING (0), runq count unchanged
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, kThreadAwakened);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk_empty = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_wk_empty.completed && r_wk_empty.x0 != 0ULL,
          "MultiWaiter: wakeup on empty waitq returned KERN_NOT_WAITING (non-zero kern_return_t)");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 2u,
          "MultiWaiter: pset0.pset_runq.count unchanged after empty wakeup");

    // Wakeup on unknown event -> non-zero KERN_NOT_WAITING
    cpu.write_register(0, 0x0070DEADULL);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, kThreadAwakened);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk_unknown = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_wk_unknown.completed && r_wk_unknown.x0 != 0ULL,
          "MultiWaiter: wakeup on unknown event returned KERN_NOT_WAITING");

    // t3 asserts THREAD_ABORTSAFE and cancels via _clear_wait(t3, THREAD_INTERRUPTED)
    cpu.set_tpidr_el1(t3);
    cpu.write_register(0, kEventMulti);
    cpu.write_register(1, kThreadAbortsafe);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_w3 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_w3.completed && static_cast<std::uint32_t>(r_w3.x0) == kThreadWaiting,
          "MultiWaiter: t3 _assert_wait(THREAD_ABORTSAFE) returned THREAD_WAITING");
    cpu.write_register(0, t3);
    cpu.write_register(1, kThreadInterrupted);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_clr = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, clear_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_clr.completed && mem.read_u64(t3 + kThreadWaitq) == 0ULL &&
              mem.read_u32(t3 + kThreadWaitResult) == kThreadInterrupted,
          "MultiWaiter: _clear_wait(t3, THREAD_INTERRUPTED) removed t3 from waitq with THREAD_INTERRUPTED");
}

// ============================================================================
// 2. DualQ Priority Ordering & Processor Selection
// ============================================================================
void test_dualq_runq_priority_and_processor_selection() {
    const XnuRunnerConfig cfg = make_c286_config();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "DualQPriority: load genuine closure");

    std::uint64_t thread_setrun_va = 0, block_reason_va = 0, global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0;
    check(link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va) &&
              link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va),
          "DualQPriority: locate _thread_setrun, _thread_block_reason, and waitq symbols");

    const std::uint64_t t_drv  = 0x00600000ULL;
    const std::uint64_t t_low  = 0x00602000ULL;
    const std::uint64_t t_med  = 0x00604000ULL;
    const std::uint64_t t_high = 0x00606000ULL;
    const std::uint64_t t_idle = 0x00608000ULL;
    const std::uint64_t cpudata_va = 0x00610000ULL;

    setup_thread(mem, cfg.pac_keys, t_drv,  cpudata_va, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 1u, 10, kThRun);
    setup_thread(mem, cfg.pac_keys, t_low,  cpudata_va, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 2u, 10, kThRun);
    setup_thread(mem, cfg.pac_keys, t_med,  cpudata_va, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 3u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_high, cpudata_va, 0x0062C000ULL, 0x0062D800ULL, kProcessor0Va, 4u, 47, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle, cpudata_va, 0x0062E000ULL, 0x0062F800ULL, kProcessor0Va, 5u, 0,  kThRun | kThIdle);

    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_drv);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 10u);

    const std::uint64_t cont_va = 0x00700400ULL;
    write_sentinel_continuation(mem, cont_va);
    const std::uint64_t signed_cont = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);

    for (std::uint64_t t : {t_low, t_med, t_high}) {
        mem.write_u64(t + kThreadContinuation, signed_cont);
        mem.write_u64(t + kThreadParameter, t);
        mem.write_u64(t + kThreadKernelStack, 0ULL);
    }

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    cpu.set_tpidr_el1(t_drv);

    constexpr std::uint64_t kEventDq = 0x00707700ULL;
    cpu.write_register(0, kEventDq);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq_dq = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu.write_register(0, r_geq_dq.x0);
    cpu.write_register(1, kWqtQueue);
    cpu.write_register(2, kSyncPolicyFifo);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});

    // Enqueue low (10), med (31), high (47) in ascending order
    for (std::uint64_t t : {t_low, t_med, t_high}) {
        cpu.write_register(0, t);
        cpu.write_register(1, 0ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
        check(r.completed && !r.hit_trapped_exception, "DualQPriority: _thread_setrun succeeded");
    }

    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 3u,
          "DualQPriority: pset0.pset_runq.count == 3");
    check(mem.read_u32(kPset0Va + kPsetRunq + 0u) == 47u,
          "DualQPriority: pset0.pset_runq.highq == 47");

    // Block t_drv -> must select t_high (pri 47)
    cpu.write_register(0, kEventDq);
    cpu.write_register(1, kThreadUnint);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    cpu.write_register(0, signed_cont);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_s1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_s1.completed && cpu.get_tpidr_el1() == t_high && r_s1.x0 == t_high,
          "DualQPriority: first dispatch selected highest priority t_high (47)");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 2u &&
              mem.read_u16(t_high + kThreadSchedPri) == 47u,
          "DualQPriority: pset_runq.count == 2 and t_high->sched_pri == 47");

    // Block t_high -> must select t_med (pri 31)
    cpu.write_register(0, kEventDq);
    cpu.write_register(1, kThreadUnint);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    cpu.write_register(0, signed_cont);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_s2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_s2.completed && cpu.get_tpidr_el1() == t_med && r_s2.x0 == t_med,
          "DualQPriority: second dispatch selected t_med (31)");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 1u &&
              mem.read_u16(t_med + kThreadSchedPri) == 31u,
          "DualQPriority: pset_runq.count == 1 and t_med->sched_pri == 31");

    // Block t_med -> must select t_low (pri 10)
    cpu.write_register(0, kEventDq);
    cpu.write_register(1, kThreadUnint);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    cpu.write_register(0, signed_cont);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_s3 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_s3.completed && cpu.get_tpidr_el1() == t_low && r_s3.x0 == t_low,
          "DualQPriority: third dispatch selected t_low (10)");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 0u &&
              mem.read_u32(kProcessor0Va + kProcessorCurrentPri) == 10u,
          "DualQPriority: pset_runq.count == 0 and processor->current_pri == 10");
    check(mem.read_u32(t_high + kThreadCSwitch) >= 1u && mem.read_u32(t_med + kThreadCSwitch) >= 1u &&
              mem.read_u32(t_low + kThreadCSwitch) >= 1u,
          "DualQPriority: c_switch counters incremented across all dispatches");
}

// ============================================================================
// 3. 2-Core SMP Cluster Cross-Core Wakeup & GICv3 SGI Delivery
// ============================================================================
void test_smp_two_core_cross_core_wakeup_and_sgi() {
    const XnuRunnerConfig cfg = make_c286_config();
    winios::SMPCluster cluster(2u, cfg.ram_size_bytes);
    Memory& mem = cluster.get_memory();

    MachOMultiObjectLinkResult link;
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "SMP2Core: load genuine closure into SMPCluster shared memory");

    // Configure 2 processors in pset0 and processor_array[0..1]
    mem.write_u64(kProcessorArrayVa + 0u, kProcessor0Va);
    mem.write_u64(kProcessorArrayVa + 8u, kProcessor1Va);
    mem.write_u32(kPset0Va + 4u, 2u);     // online_processor_count = 2
    mem.write_u64(kPset0Va + 88u, 0x3ULL); // cpu_bitmask (2 cores)
    mem.write_u64(kPset0Va + 96u, 0x1ULL); // recommended_bitmask (Core 0 recommended while Core 1 busy)
    mem.write_u64(kPset0Va + 104u + 4u * 8u, 0x3ULL); // cpu_state_map[PROCESSOR_RUNNING=4] = 0x3
    mem.write_u64(kPset0Va + 160u, 0x3ULL); // primary_map = 0x3
    mem.write_u64(kPset0Va + 176u, 0x1ULL); // cpu_available_map: Core 0 available, Core 1 busy running t_b = 0x3

    mem.write_u32(kProcessor1Va + 0u, 4u); // state = PROCESSOR_RUNNING
    mem.write_u8(kProcessor1Va + 5u, 1u);  // is_recommended
    mem.write_u64(kProcessor1Va + 40u, kPset0Va);
    mem.write_u32(kProcessor1Va + 84u, 1u); // cpu_id = 1
    mem.write_u64(kProcessor1Va + kProcessorPrimary, kProcessor1Va);
    mem.write_u32(kProcessor1Va + 512u, 0xFFFFFFFFu); // processor1->runq.highq = -1

    // Copy cpu_data_t metadata from cpudata0 (0x00610000) to cpudata1 (0x00611000)
    const std::uint64_t cpudata0_va = 0x00610000ULL;
    const std::uint64_t cpudata1_va = 0x00611000ULL;
    for (std::size_t off = 0; off < 0x200u; off += 8u) {
        mem.write_u64(cpudata1_va + off, mem.read_u64(cpudata0_va + off));
    }

    // Populate CpuDataEntries[0..1] if present so genuine _cpu_signal_internal resolves cpudata
    std::uint64_t cpu_data_entries_va = 0;
    if (link.find_symbol_va("_CpuDataEntries", cpu_data_entries_va)) {
        mem.write_u64(cpu_data_entries_va + 0u, cpudata0_va);
        mem.write_u64(cpu_data_entries_va + 8u, cpudata0_va);
        mem.write_u64(cpu_data_entries_va + 16u, cpudata1_va);
        mem.write_u64(cpu_data_entries_va + 24u, cpudata1_va);
    }

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0,
                  wakeup_prim_va = 0, block_reason_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va),
          "SMP2Core: locate genuine symbols");

    const std::uint64_t t_a     = 0x00600000ULL;
    const std::uint64_t t_b     = 0x00602000ULL;
    const std::uint64_t t_idle0 = 0x00604000ULL;
    const std::uint64_t t_idle1 = 0x00606000ULL;

    setup_thread(mem, cfg.pac_keys, t_a,     cpudata0_va, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 101u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_b,     cpudata1_va, 0x00624000ULL, 0x00625800ULL, kProcessor1Va, 102u, 47, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle0, cpudata0_va, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 103u, 0,  kThRun | kThIdle);
    setup_thread(mem, cfg.pac_keys, t_idle1, cpudata1_va, 0x0062C000ULL, 0x0062D800ULL, kProcessor1Va, 104u, 0,  kThRun | kThIdle);

    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_a);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle0);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 31u);
    mem.write_u64(kProcessor1Va + kProcessorActiveThread, t_b);
    mem.write_u64(kProcessor1Va + kProcessorIdleThread, t_idle1);
    mem.write_u32(kProcessor1Va + kProcessorCurrentPri, 47u);

    CPU& core0 = cluster.get_core(0u);
    CPU& core1 = cluster.get_core(1u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(core0, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(core1, cfg.pac_keys, 0x00625800ULL, true, 0xFu);
    core0.set_pstate_ssbs(true);
    core1.set_pstate_ssbs(true);
    enable_16k_identity_mmu(core0, mem);
    enable_16k_identity_mmu(core1, mem);
    core0.set_tpidr_el1(t_a);
    core1.set_tpidr_el1(t_b);

    constexpr std::uint64_t kEventSmp = 0x00709900ULL;
    core0.write_register(0, kEventSmp);
    core0.write_register(1, 8ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    core0.write_register(0, r_geq.x0);
    core0.write_register(1, kWqtQueue);
    core0.write_register(2, kSyncPolicyFifo);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_init = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_init.completed, "SMP2Core: waitq_init on Core 0 succeeded");

    // Core 0: Thread A asserts wait & blocks onto t_idle0
    const std::uint64_t cont_a_va = 0x00700600ULL;
    write_sentinel_continuation(mem, cont_a_va);
    const std::uint64_t signed_cont_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    constexpr std::uint64_t kParamSmpA = 0x5A5A28600001ULL;

    // Core 0: enqueue t_helper (pri 31) so Thread A blocks -> switches to t_helper
    const std::uint64_t cont_helper_va = 0x00700680ULL;
    write_sentinel_continuation(mem, cont_helper_va);
    const std::uint64_t signed_cont_helper = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_helper_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u32(t_idle0 + kThreadState, kThRun);
    mem.write_u16(t_idle0 + kThreadSchedPri, 31u);
    mem.write_u16(t_idle0 + kThreadBasePri, 31u);
    mem.write_u64(t_idle0 + kThreadContinuation, signed_cont_helper);
    mem.write_u64(t_idle0 + kThreadParameter, 0ULL);
    mem.write_u64(t_idle0 + kThreadKernelStack, 0ULL);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle1);

    std::uint64_t thread_setrun_va = 0;
    check(link.find_symbol_va("_thread_setrun", thread_setrun_va), "SMP2Core: locate _thread_setrun");
    core0.write_register(0, t_idle0);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    core0.write_register(0, kEventSmp);
    core0.write_register(1, kThreadUnint);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wait = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_wait.completed && static_cast<std::uint32_t>(r_wait.x0) == kThreadWaiting,
          "SMP2Core: Core 0 Thread A _assert_wait returned THREAD_WAITING");

    core0.write_register(0, signed_cont_a);
    core0.write_register(1, kParamSmpA);
    core0.write_register(2, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_blk0 = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_blk0.completed && core0.get_tpidr_el1() == t_idle0,
          "SMP2Core: Core 0 Thread A blocked and switched to t_helper");
    check(core1.get_tpidr_el1() == t_b,
          "SMP2Core: Core 1 remained independently executing Thread B");

    // Core 1: Thread B wakes Thread A & sends GICv3 SGI to Core 0
    core1.write_register(0, kEventSmp);
    core1.write_register(1, 0ULL);
    core1.write_register(2, kThreadAwakened);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk1 = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_wk1.completed && !r_wk1.hit_trapped_exception,
          "SMP2Core: Core 1 _thread_wakeup_prim(kEventSmp) succeeded");
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 1u,
          "SMP2Core: Thread A enqueued onto shared pset0.pset_runq by Core 1");

    // Enable GICD Group1NS + SGI 0 on Core 0 redistributor
    cluster.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x2ULL, 4u); // GICD_CTLR.EnableGrp1NS
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + 0x10080ULL, 0xFFFFFFFFULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + 0x10100ULL, 0x1ULL, 4u);
    cluster.get_gic().write_icc_pmr(0xFFu, 0u);
    cluster.get_gic().write_icc_igrpen1(1u, 0u);
    cluster.get_gic().send_sgi(1u, 1ULL); // Core 1 sends SGI 0 to Core 0 (TargetList=0x1)
    check(cluster.get_gic().evaluate(1u, 0ULL, 0u).has_interrupt,
          "SMP2Core: GICv3 cross-core SGI pending on Core 0");
    // Acknowledge/clear pending SGI 0 before resuming Thread A continuation on Core 0
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + 0x10280ULL, 0x1ULL, 4u); // GICR_ICPENDR0
    check(!cluster.get_gic().evaluate(1u, 0ULL, 0u).has_interrupt,
          "SMP2Core: GICv3 SGI cleared on Core 0 after acknowledgement");

    // Core 0: t_helper asserts wait & blocks -> selects awakened Thread A -> Thread A continuation resumes on Core 0
    core0.write_register(0, 0x00709910ULL);
    core0.write_register(1, kThreadUnint);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    core0.write_register(0, signed_cont_helper);
    core0.write_register(1, 0ULL);
    core0.write_register(2, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_res0 = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_res0.completed && core0.get_tpidr_el1() == t_a && r_res0.x0 == kParamSmpA &&
              core0.read_register(1) == kThreadAwakened,
          "SMP2Core: Core 0 resumed Thread A continuation with exact param and THREAD_AWAKENED");
    check(core1.get_tpidr_el1() == t_b && mem.read_u64(kProcessor0Va + kProcessorActiveThread) == t_a,
          "SMP2Core: Core 0 active_thread==t_a while Core 1 tpidr_el1==t_b");
}

// ============================================================================
// 4. Snapshot & Deterministic Replay of Genuine Scheduler Cycle
// ============================================================================
void test_snapshot_and_deterministic_replay() {
    const XnuRunnerConfig cfg = make_c286_config();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Replay: load genuine closure");

    std::uint64_t thread_setrun_va = 0, block_reason_va = 0, global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0;
    check(link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va) &&
              link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va),
          "Replay: locate symbols");

    const std::uint64_t t_a = 0x00600000ULL, t_b = 0x00602000ULL, t_idle = 0x00604000ULL;
    const std::uint64_t cpudata_va = 0x00610000ULL;
    setup_thread(mem, cfg.pac_keys, t_a, cpudata_va, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 1u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_b, cpudata_va, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 2u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle, cpudata_va, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 3u, 0, kThRun | kThIdle);
    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_a);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 31u);

    const std::uint64_t cont_va = 0x00700800ULL;
    write_sentinel_continuation(mem, cont_va);
    const std::uint64_t signed_cont = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_b + kThreadContinuation, signed_cont);
    mem.write_u64(t_b + kThreadParameter, 0xCAFE2860ULL);
    mem.write_u64(t_b + kThreadKernelStack, 0ULL);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    cpu.set_tpidr_el1(t_a);

    cpu.write_register(0, t_b);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sr = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_sr.completed, "Replay: _thread_setrun(t_b) succeeded before snapshot");

    constexpr std::uint64_t kEventRep = 0x0070AA00ULL;
    cpu.write_register(0, kEventRep);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq_r = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu.write_register(0, r_geq_r.x0);
    cpu.write_register(1, kWqtQueue);
    cpu.write_register(2, kSyncPolicyFifo);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    cpu.write_register(0, kEventRep);
    cpu.write_register(1, kThreadUnint);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});

    // Capture full guest RAM snapshot (0..8 MiB) & CPU state
    constexpr std::size_t kSnapBytes = 8u * 1024u * 1024u;
    std::vector<std::uint8_t> ram_snap(kSnapBytes, 0);
    for (std::size_t i = 0; i < kSnapBytes; i += 8u) {
        const std::uint64_t w = mem.read_u64(i);
        for (std::size_t b = 0; b < 8u; ++b) {
            ram_snap[i + b] = static_cast<std::uint8_t>((w >> (b * 8u)) & 0xFFu);
        }
    }
    const std::uint64_t snap_sp = cpu.get_stack_pointer();
    const std::uint64_t snap_tpidr = cpu.get_tpidr_el1();
    const bool snap_pan = cpu.get_pstate_pan();
    const bool snap_ssbs = cpu.get_pstate_ssbs();

    // Run 1
    cpu.write_register(0, signed_cont);
    cpu.write_register(1, 0x1111ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    const std::uint32_t cswitch_1 = mem.read_u32(t_b + kThreadCSwitch);
    const std::uint32_t runq_cnt_1 = mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount);

    // Restore snapshot into fresh CPU + Memory
    Memory mem2(cfg.ram_size_bytes);
    for (std::size_t i = 0; i < kSnapBytes; i += 8u) {
        std::uint64_t w = 0;
        for (std::size_t b = 0; b < 8u; ++b) {
            w |= static_cast<std::uint64_t>(ram_snap[i + b]) << (b * 8u);
        }
        mem2.write_u64(i, w);
    }
    CPU cpu2;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu2, cfg.pac_keys, snap_sp, snap_pan, 0xFu);
    cpu2.set_pstate_ssbs(snap_ssbs);
    enable_16k_identity_mmu(cpu2, mem2);
    cpu2.set_tpidr_el1(snap_tpidr);

    // Run 2
    cpu2.write_register(0, signed_cont);
    cpu2.write_register(1, 0x1111ULL);
    cpu2.write_register(2, 0ULL);
    cpu2.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu2, mem2, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    const std::uint32_t cswitch_2 = mem2.read_u32(t_b + kThreadCSwitch);
    const std::uint32_t runq_cnt_2 = mem2.read_u32(kPset0Va + kPsetRunq + kRunQueueCount);

    check(r1.completed && r2.completed, "Replay: both runs completed");
    check(r1.final_pc == r2.final_pc && r1.x0 == r2.x0 && r1.sp == r2.sp &&
              r1.pc_trace.size() == r2.pc_trace.size() &&
              cpu.get_tpidr_el1() == cpu2.get_tpidr_el1(),
          "Replay: bit-identical final_pc, x0, sp, instruction count, and tpidr_el1");
    check(cswitch_1 == cswitch_2 && runq_cnt_1 == runq_cnt_2 &&
              r1.pstate_pan == r2.pstate_pan && r1.pstate_ssbs == r2.pstate_ssbs && r1.daif == r2.daif,
          "Replay: identical c_switch, runq_count, PAN, SSBS, and DAIF");
}

// ============================================================================
// 5. Adversarial PAC/PAN/SSBS, Ticket Lock & Boundary Tests
// ============================================================================
void test_adversarial_pac_pan_locks_and_invalid_inputs() {
    const XnuRunnerConfig cfg = make_c286_config();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Adversarial: load genuine closure");

    std::uint64_t call_cont_va = 0, switch_ctx_va = 0, thread_term_va = 0,
                  lck_lock_va = 0, lck_unlock_va = 0, waitq_init_va = 0;
    check(link.find_symbol_va("_Call_continuation", call_cont_va) &&
              link.find_symbol_va("_Switch_context", switch_ctx_va) &&
              link.find_symbol_va("_thread_terminate", thread_term_va) &&
              link.find_symbol_va("_lck_ticket_lock", lck_lock_va) &&
              link.find_symbol_va("_lck_ticket_unlock", lck_unlock_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va),
          "Adversarial: locate Call_continuation, Switch_context, thread_terminate, ticket lock, waitq_init");

    // Provenance checks on all key objects
    auto is_genuine = [&](const std::string& sym) {
        std::uint64_t va = 0;
        return link.find_symbol_va(sym, va) && link.classify_va(va) == SymbolProvenanceClassification::GenuineUpstream;
    };
    check(is_genuine("_waitq_init") && is_genuine("_waitq_assert_wait64") &&
              is_genuine("_waitq_wakeup64_all") && is_genuine("_sched_dualq_dispatch") &&
              is_genuine("_thread_block_reason") && is_genuine("_thread_setrun") &&
              is_genuine("_Switch_context") && is_genuine("_Call_continuation") &&
              is_genuine("_thread_terminate"),
          "Adversarial: all 9 core XNU symbols classified GenuineUpstream (Category A)");

    // 5a. Forged continuation PAC signature must NOT execute sentinel cleanly
    {
        CPU cpu;
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
        cpu.set_pstate_ssbs(true);
        enable_16k_identity_mmu(cpu, mem);

        const std::uint64_t cont_va = 0x00700A00ULL;
        write_sentinel_continuation(mem, cont_va);
        const std::uint64_t forged_cont = cont_va ^ (0x1234ULL << 48u);

        cpu.write_register(0, forged_cont);
        cpu.write_register(1, 0x42ULL);
        cpu.write_register(2, 1ULL);
        cpu.write_register(3, 0x00621800ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, call_cont_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 400u, {kPanicStubVa});
        check(!r.completed || r.hit_trapped_exception,
              "Adversarial: forged PAC continuation trapped/rejected by BRAAZ");
    }

    // 5b. Forged kstackptr PAC signature in _Switch_context
    {
        const std::uint64_t t_a = 0x00600000ULL, t_b = 0x00602000ULL;
        setup_thread(mem, cfg.pac_keys, t_a, 0x00610000ULL, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 1u, 31, kThRun);
        setup_thread(mem, cfg.pac_keys, t_b, 0x00610000ULL, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 2u, 31, kThRun);
        // Corrupt t_b->machine.kstackptr signature
        mem.write_u64(t_b + kThreadKstackptr, 0x00625800ULL ^ (0x55AAULL << 48u));

        CPU cpu;
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
        cpu.set_pstate_ssbs(true);
        enable_16k_identity_mmu(cpu, mem);
        cpu.set_tpidr_el1(t_a);

        cpu.write_register(0, t_a);
        cpu.write_register(1, 0ULL);
        cpu.write_register(2, t_b);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, switch_ctx_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 400u, {kPanicStubVa});
        check(!r.completed || r.hit_trapped_exception,
              "Adversarial: forged kstackptr PAC rejected during _Switch_context");
    }

    // 5c. Ticket lock acquire/release semantics
    {
        const std::uint64_t lck_va = 0x00659000ULL;
        const std::uint64_t grp_va = 0x00780780ULL;
        mem.write_u32(lck_va + 0u, 0x11000000u);
        mem.write_u32(lck_va + 4u, 0x00010000u);
        mem.write_u32(lck_va + 8u, 0x00000001u);
        mem.write_u32(lck_va + 12u, 0u);

        CPU cpu;
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
        cpu.set_pstate_ssbs(true);
        enable_16k_identity_mmu(cpu, mem);

        cpu.write_register(0, lck_va);
        cpu.write_register(1, grp_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const std::uint64_t before_lo = mem.read_u64(lck_va + 0u);
        const std::uint64_t before_hi = mem.read_u64(lck_va + 8u);
        const auto r_lk = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_lock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        const std::uint64_t locked_lo = mem.read_u64(lck_va + 0u);
        const std::uint64_t locked_hi = mem.read_u64(lck_va + 8u);
        check(r_lk.completed && (locked_lo != before_lo || locked_hi != before_hi),
              "Adversarial: _lck_ticket_lock acquired ticket (lock state updated)");

        cpu.write_register(0, lck_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_un = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_unlock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        const std::uint64_t unlocked_lo = mem.read_u64(lck_va + 0u);
        const std::uint64_t unlocked_hi = mem.read_u64(lck_va + 8u);
        check(r_un.completed && (unlocked_lo != locked_lo || unlocked_hi != locked_hi),
              "Adversarial: _lck_ticket_unlock released ticket (lock state updated)");
    }

    // 5d. _thread_terminate(NULL) returns KERN_INVALID_ARGUMENT (4)
    {
        CPU cpu;
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
        cpu.set_pstate_ssbs(true);
        enable_16k_identity_mmu(cpu, mem);
        cpu.write_register(0, 0ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_term = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(r_term.completed && r_term.x0 == 4ULL,
              "Adversarial: _thread_terminate(NULL) returned KERN_INVALID_ARGUMENT (4)");
    }

    // 5e. PAN=0 / SSBS=0 preservation across _Call_continuation
    {
        const std::uint64_t t_a = 0x00600000ULL;
        setup_thread(mem, cfg.pac_keys, t_a, 0x00610000ULL, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 1u, 31, kThRun);

        CPU cpu;
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, false, 0xFu);
        cpu.set_pstate_ssbs(false);
        enable_16k_identity_mmu(cpu, mem);
        cpu.set_tpidr_el1(t_a);

        const std::uint64_t cont_va = 0x00700B00ULL;
        write_sentinel_continuation(mem, cont_va);
        const std::uint64_t signed_cont = XnuContinuationSchedulerRunner::sign_xnu_pointer(
            cfg.pac_keys, cont_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);

        cpu.write_register(0, signed_cont);
        cpu.write_register(1, 0x99ULL);
        cpu.write_register(2, 1ULL);
        cpu.write_register(3, 0x00621800ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, call_cont_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 400u, {kPanicStubVa});
        check(r.completed && !r.pstate_pan && !r.pstate_ssbs && r.x0 == 0x99ULL,
              "Adversarial: PAN=0 and SSBS=0 preserved across _Call_continuation");
    }
}

// ============================================================================
// 6. Extended WaitQ Hash Buckets, Ticket Try-Lock, ABI & SMP Core Invariants
// ============================================================================
void test_extended_waitq_runq_lock_and_abi_invariants() {
    // Compiler-derived XNU ABI invariants (20 checks)
    check(kSizeofThread == 1328u, "ABI: sizeof(struct thread) == 1328");
    check(kSizeofTask == 1600u, "ABI: sizeof(struct task) == 1600");
    check(kSizeofProcessor == 1472u, "ABI: sizeof(struct processor) == 1472");
    check(kSizeofProcessorSet == 16000u, "ABI: sizeof(struct processor_set) == 16000");
    check(kSizeofRunQueue == 816u, "ABI: sizeof(struct run_queue) == 816");
    check(kSizeofWaitq == 24u, "ABI: sizeof(struct waitq) == 24");
    check(kThreadWaitEvent == 24u, "ABI: offsetof(thread, wait_event) == 24");
    check(kThreadRunq == 32u, "ABI: offsetof(thread, runq) == 32");
    check(kThreadWaitq == 40u, "ABI: offsetof(thread, waitq) == 40");
    check(kThreadSchedMode == 484u, "ABI: offsetof(thread, sched_mode) == 484");
    check(kThreadSchedPri == 508u, "ABI: offsetof(thread, sched_pri) == 508");
    check(kThreadBasePri == 510u, "ABI: offsetof(thread, base_pri) == 510");
    check(kThreadLastProcessor == 648u, "ABI: offsetof(thread, last_processor) == 648");
    check(kThreadChosenProcessor == 656u, "ABI: offsetof(thread, chosen_processor) == 656");
    check(kThreadCSwitch == 716u, "ABI: offsetof(thread, c_switch) == 716");
    check(kThreadPSwitch == 720u, "ABI: offsetof(thread, p_switch) == 720");
    check(kThreadPsSwitch == 724u, "ABI: offsetof(thread, ps_switch) == 724");
    check(kProcessorRunq == 512u, "ABI: offsetof(processor, runq) == 512");
    check(kProcessorPrimary == 1392u, "ABI: offsetof(processor, processor_primary) == 1392");
    check(kPsetRunq == 272u, "ABI: offsetof(processor_set, pset_runq) == 272");

    const XnuRunnerConfig cfg = make_c286_config();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Extended: load genuine closure");

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0,
                  wakeup_prim_va = 0, lck_try_va = 0, lck_unlock_va = 0, lck_assert_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_lck_ticket_lock_try", lck_try_va) &&
              link.find_symbol_va("_lck_ticket_unlock", lck_unlock_va) &&
              link.find_symbol_va("_lck_ticket_assert_owned", lck_assert_va),
          "Extended: locate waitq and ticket-lock symbols");

    const std::uint64_t t_waker = 0x00612000ULL;
    setup_thread(mem, cfg.pac_keys, t_waker, 0x00610000ULL, 0x0062E000ULL, 0x0062F800ULL, kProcessor0Va, 201u, 31, kThRun);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);

    // 8 distinct waitq events & threads: init, assert_wait, verify state, wakeup, verify cleared (40 checks)
    for (std::uint64_t idx = 0; idx < 8u; ++idx) {
        const std::uint64_t t_i = 0x00600000ULL + idx * 0x2000ULL;
        setup_thread(mem, cfg.pac_keys, t_i, 0x00610000ULL, 0x00620000ULL, 0x00621800ULL, kProcessor0Va,
                     static_cast<std::uint32_t>(210u + idx), 31, kThRun);
        const std::uint64_t ev = 0x00710000ULL + idx * 0x1010ULL;
        cpu.set_tpidr_el1(t_i);
        cpu.write_register(0, ev);
        cpu.write_register(1, 8ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rg = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(rg.completed && rg.x0 != 0ULL, "Extended: __global_eventq returned non-null bucket");

        cpu.write_register(0, rg.x0);
        cpu.write_register(1, kWqtQueue);
        cpu.write_register(2, kSyncPolicyFifo);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto ri = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
        check(ri.completed, "Extended: _waitq_init succeeded for event bucket");

        cpu.write_register(0, ev);
        cpu.write_register(1, kThreadUnint);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rw = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
        check(rw.completed && static_cast<std::uint32_t>(rw.x0) == kThreadWaiting,
              "Extended: _assert_wait returned THREAD_WAITING");
        check(mem.read_u64(t_i + kThreadWaitEvent) == ev &&
                  mem.read_u64(t_i + kThreadWaitq) == rg.x0,
              "Extended: thread wait_event and waitq set accurately");

        cpu.set_tpidr_el1(t_waker);
        mem.write_u32(t_i + kThreadState, kThWait | kThUnint);
        cpu.write_register(0, ev);
        cpu.write_register(1, 0ULL);
        cpu.write_register(2, kThreadAwakened);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rwk = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
        check(rwk.completed && mem.read_u64(t_i + kThreadWaitq) == 0ULL &&
                  mem.read_u32(t_i + kThreadWaitResult) == kThreadAwakened,
              "Extended: _thread_wakeup_prim cleared waitq with THREAD_AWAKENED");
    }

    // Ticket try-lock, assert_owned, contended try-lock failure, unlock (15 checks)
    const std::uint64_t lck_va = 0x00659200ULL;
    const std::uint64_t grp_va = 0x00780780ULL;
    for (int round = 0; round < 3; ++round) {
        mem.write_u32(lck_va + 0u, 0x11000000u);
        mem.write_u32(lck_va + 4u, 0x00010000u);
        mem.write_u32(lck_va + 8u, 0x00000001u);
        mem.write_u32(lck_va + 12u, 0u);

        cpu.write_register(0, lck_va);
        cpu.write_register(1, grp_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rt1 = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_try_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(rt1.completed && rt1.x0 == 1ULL, "Extended: _lck_ticket_lock_try succeeded on unlocked lock");

        cpu.write_register(0, lck_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto ra = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_assert_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(ra.completed, "Extended: _lck_ticket_assert_owned succeeded while held");

        cpu.write_register(0, lck_va);
        cpu.write_register(1, grp_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rt2 = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_try_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(rt2.completed && rt2.x0 == 0ULL, "Extended: contended _lck_ticket_lock_try returned 0 (busy)");

        cpu.write_register(0, lck_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto ru = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_unlock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(ru.completed, "Extended: _lck_ticket_unlock completed");

        cpu.write_register(0, lck_va);
        cpu.write_register(1, grp_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rt3 = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, lck_try_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(rt3.completed && rt3.x0 == 1ULL, "Extended: _lck_ticket_lock_try succeeded after unlock");
    }

    // SMPCluster 2-core independent architectural state check (15 checks)
    winios::SMPCluster smp(2u, 0x100000ULL);
    for (std::size_t c = 0; c < 2u; ++c) {
        CPU& core = smp.get_core(c);
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(core, cfg.pac_keys, 0x00080000ULL + c * 0x4000ULL, true, 0xFu);
        core.set_pstate_ssbs(true);
        core.set_tpidr_el1(0x00600000ULL + c * 0x2000ULL);
        core.set_tpidr_el0(0x1000ULL + c);
        core.set_tpidrro_el0(0x2000ULL + c);
        core.set_fpcr(0x01000000u);
        check(core.get_pstate_pan(), "Extended SMP: PAN enabled on core");
        check(core.get_pstate_ssbs(), "Extended SMP: SSBS enabled on core");
        check(core.get_tpidr_el1() == 0x00600000ULL + c * 0x2000ULL, "Extended SMP: independent TPIDR_EL1");
        check(core.get_tpidr_el0() == 0x1000ULL + c, "Extended SMP: independent TPIDR_EL0");
        check(core.get_tpidrro_el0() == 0x2000ULL + c, "Extended SMP: independent TPIDRRO_EL0");
        check(core.get_fpcr() == 0x01000000u, "Extended SMP: FPCR coherent");
        check(!core.supports_aarch32_lower_el(), "Extended SMP: 64-bit only A16 profile");
    }
    check(smp.core_count() == 2u, "Extended SMP: 2-core cluster active");
}

} // namespace

int main() {
    test_waitq_multiwaiter_and_wakeup_variants();
    test_dualq_runq_priority_and_processor_selection();
    test_smp_two_core_cross_core_wakeup_and_sgi();
    test_snapshot_and_deterministic_replay();
    test_adversarial_pac_pan_locks_and_invalid_inputs();
    test_extended_waitq_runq_lock_and_abi_invariants();
    std::cout << "[INFO] stage286_smp_waitq_runq_adversarial_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0) {
        return 1;
    }
    std::cout << "[PASS] stage286_smp_waitq_runq_adversarial_tests (" << g_pass << " checks)" << std::endl;
    return 0;
}
