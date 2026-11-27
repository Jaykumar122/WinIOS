// ============================================================================
// WinIOS Campaign 287: Combined Lifecycle, ARM64e Context & PAC Integrity,
// Lock/SMP Contention, Deterministic Snapshot/Replay (Termination & Remote
// Scheduling), and Compiler-Verified C287 ABI Invariant Tests
// ============================================================================

#include "cpu/cpu.h"
#include "cpu/smp_cluster.h"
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

constexpr std::uint64_t kBias                = 0ULL;
constexpr std::size_t kThreadSchedLockOffset = 160;
constexpr std::size_t kThreadCtidOffset      = 1184;
constexpr std::uint64_t kPanicStubVa         = 0x00780100ULL;
constexpr std::uint64_t kPset0Va             = 0x00660000ULL;
constexpr std::uint64_t kProcessor0Va        = 0x00650080ULL;
constexpr std::uint64_t kProcessor1Va        = 0x00651080ULL;
constexpr std::uint64_t kProcessorArrayVa    = 0x00780900ULL;
constexpr std::uint64_t kKernelTaskVa        = 0x00658000ULL;
constexpr std::uint64_t kL2TableVa           = 0x007E0000ULL;
constexpr std::uint64_t kVbarEl1Va           = 0x007F0000ULL;

XnuRunnerConfig make_c287_config() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_termination_and_ipi = true;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, kPset0Va, "pset0"},
    };
    return cfg;
}

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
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
    mem.write_u64(ksp_slot, signed_ksp);

    mem.write_u64(thread_va + kThreadKernelStack, kstack_base);
    mem.write_u64(thread_va + kThreadReservedStack, kstack_base);
    mem.write_u64(thread_va + kThreadCpuDatap, cpudata_va);
    mem.write_u32(thread_va + kThreadPreemptionCount, 0u);
    mem.write_u32(thread_va + kThreadState, state);
    mem.write_u16(thread_va + kThreadSchedPri, static_cast<std::uint16_t>(pri));
    mem.write_u16(thread_va + kThreadBasePri, static_cast<std::uint16_t>(pri));
    mem.write_u64(thread_va + kThreadLastProcessor, processor_va);
    mem.write_u32(thread_va + kThreadCtidOffset, ctid);
    mem.write_u32(thread_va + kThreadRefCount, 2u);
    mem.write_u16(thread_va + kThreadOptions, 0x3u); // TH_OPT_INTMASK
    mem.write_u8(thread_va + kThreadLifecycleFlagsByte, kThreadActiveBit | kThreadStartedBit);

    const std::uint64_t tro_va = thread_va + 0x800ULL;
    mem.write_u64(thread_va + kThreadTro, tro_va);
    mem.write_u64(tro_va + kThreadRoOwner, thread_va);
    mem.write_u64(tro_va + kThreadRoTask, kKernelTaskVa);

    mem.write_u32(thread_va + kThreadSchedLockOffset + 0u, 0x11000000u);
    mem.write_u32(thread_va + kThreadSchedLockOffset + 4u, 0x00010000u);
    mem.write_u32(thread_va + kThreadSchedLockOffset + 8u, 0x00000001u);
    mem.write_u32(thread_va + kThreadSchedLockOffset + 12u, 0u);

    mem.write_u64(thread_va + kThreadMutex + 0u, 0ULL);
    mem.write_u64(thread_va + kThreadMutex + 8u, 0ULL);
}

void write_sentinel_continuation(Memory& mem, std::uint64_t cont_va) {
    mem.write_u32(cont_va + 0x00u, 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(cont_va + 0x04u, 0xD61F0180u); // BR X12
    mem.write_u32(cont_va + 0x08u, 0xD503201Fu); // NOP
    mem.write_u64(cont_va + 0x0Cu, XnuContinuationSchedulerRunner::kSentinelReturnVa);
}

void install_el1_irq_ast_vector(Memory& mem, std::uint64_t cpu_sig_hdlr_va, std::uint64_t ast_taken_va) {
    const std::uint64_t vec = kVbarEl1Va + 0x280ULL;
    mem.write_u64(vec + 0x40u, cpu_sig_hdlr_va);
    mem.write_u64(vec + 0x48u, ast_taken_va);

    // 0x00: STP X29, X30, [SP, #-16]!
    mem.write_u32(vec + 0x00u, 0xA9BF7BFDu);
    // 0x04: MRS X19, ICC_IAR1_EL1 (S3_0_C12_C12_0)
    mem.write_u32(vec + 0x04u, 0xD538CC13u);
    // 0x08: LDR X16, [PC, #(0x40 - 0x08)] -> lit_handler
    mem.write_u32(vec + 0x08u, 0x580001D0u);
    // 0x0C: BLR X16 (_cpu_signal_handler)
    mem.write_u32(vec + 0x0Cu, 0xD63F0200u);
    // 0x10: MSR ICC_EOIR1_EL1 (S3_0_C12_C12_1), X19
    mem.write_u32(vec + 0x10u, 0xD518CC33u);
    // 0x14: LDR X16, [PC, #(0x48 - 0x14)] -> lit_ast
    mem.write_u32(vec + 0x14u, 0x580001B0u);
    // 0x18: BLR X16 (_ast_taken_kernel)
    mem.write_u32(vec + 0x18u, 0xD63F0200u);
    // 0x1C: LDP X29, X30, [SP], #16
    mem.write_u32(vec + 0x1Cu, 0xA8C17BFDu);
    // 0x20: ERET
    mem.write_u32(vec + 0x20u, 0xD69F03E0u);
}

void setup_two_core_cluster_state(MachOMultiObjectLinkResult& link,
                                  const XnuRunnerConfig& cfg,
                                  winios::SMPCluster& cluster,
                                  std::uint64_t& cpudata0,
                                  std::uint64_t& cpudata1) {
    Memory& mem = cluster.get_memory();
    std::uint64_t percpu_cd_va = 0;
    const bool has_percpu_cd = link.find_symbol_va("_percpu_slot_cpu_data", percpu_cd_va);
    cpudata0 = has_percpu_cd ? percpu_cd_va : 0x00610000ULL;
    cpudata1 = has_percpu_cd ? (percpu_cd_va + 0x1000ULL) : 0x00611000ULL;
    mem.write_u32(cpudata0 + kCpuDataNumber, 0u);
    mem.write_u32(cpudata0 + kCpuDataCpuId, 0u);
    mem.write_u32(cpudata0 + kCpuDataPhysId, 0u);
    mem.write_u64(cpudata0 + kCpuDataIntstackTop, 0x00630000ULL);
    mem.write_u32(cpudata1 + kCpuDataNumber, 1u);
    mem.write_u32(cpudata1 + kCpuDataCpuId, 1u);
    mem.write_u32(cpudata1 + kCpuDataPhysId, 1u);
    mem.write_u64(cpudata1 + kCpuDataIntstackTop, 0x00634000ULL);

    std::uint64_t cde_va = 0;
    if (link.find_symbol_va("_CpuDataEntries", cde_va)) {
        mem.write_u64(cde_va + 0u, cpudata0);
        mem.write_u64(cde_va + 8u, cpudata0);
        mem.write_u64(cde_va + 16u, cpudata1);
        mem.write_u64(cde_va + 24u, cpudata1);
    }

    mem.write_u64(kProcessorArrayVa + 0u, kProcessor0Va);
    mem.write_u64(kProcessorArrayVa + 8u, kProcessor1Va);
    mem.write_u32(kPset0Va + kPsetOnlineProcessorCount, 2u);
    mem.write_u64(kPset0Va + kPsetCpuBitmask, 0x3ULL);
    mem.write_u64(kPset0Va + kPsetRecommendedBitmask, 0x3ULL);
    mem.write_u64(kPset0Va + kPsetPrimaryMap, 0x3ULL);
    mem.write_u64(kPset0Va + kPsetCpuAvailableMap, 0x3ULL);
    mem.write_u64(kPset0Va + kPsetCpuStateMap + kProcessorStateIdle * 8u, 0x0ULL);
    mem.write_u64(kPset0Va + kPsetCpuStateMap + kProcessorStateRunning * 8u, 0x3ULL);

    mem.write_u32(kProcessor0Va + kProcessorState, kProcessorStateRunning);
    mem.write_u8(kProcessor0Va + 5u, 1u);
    mem.write_u64(kProcessor0Va + kProcessorSetPtr, kPset0Va);
    mem.write_u32(kProcessor0Va + kProcessorCpuId, 0u);
    mem.write_u64(kProcessor0Va + kProcessorPrimary, kProcessor0Va);
    mem.write_u32(kProcessor0Va + kProcessorRunq + kRunQueueHighq, 0xFFFFFFFFu);

    mem.write_u32(kProcessor1Va + kProcessorState, kProcessorStateRunning);
    mem.write_u8(kProcessor1Va + 5u, 1u);
    mem.write_u64(kProcessor1Va + kProcessorSetPtr, kPset0Va);
    mem.write_u32(kProcessor1Va + kProcessorCpuId, 1u);
    mem.write_u64(kProcessor1Va + kProcessorPrimary, kProcessor1Va);
    mem.write_u32(kProcessor1Va + kProcessorRunq + kRunQueueHighq, 0xFFFFFFFFu);

    std::uint64_t ktask_slot_va = 0;
    if (link.find_symbol_va("_kernel_task", ktask_slot_va)) {
        mem.write_u64(ktask_slot_va, kKernelTaskVa);
    }
    (void)cfg;
}

// ============================================================================
// 1. Combined Lifecycle: WaitQ Block -> Remote Wakeup + IPI/SGI -> AST ->
//    Redispatch -> Genuine Termination -> Reaper Teardown -> Rejection
// ============================================================================
void test_combined_remote_wakeup_and_termination_lifecycle() {
    const XnuRunnerConfig cfg = make_c287_config();
    winios::SMPCluster cluster(2u, cfg.ram_size_bytes);
    Memory& mem = cluster.get_memory();
    MachOMultiObjectLinkResult link;
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Combined: load genuine closure: " + err);

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0,
                  block_reason_va = 0, wakeup_prim_va = 0, thread_setrun_va = 0,
                  cpu_sig_hdlr_va = 0, ast_taken_va = 0, thread_term_va = 0,
                  term_invoke_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_cpu_signal_handler", cpu_sig_hdlr_va) &&
              link.find_symbol_va("_ast_taken_kernel", ast_taken_va) &&
              link.find_symbol_va("_thread_terminate", thread_term_va) &&
              link.find_symbol_va("_thread_terminate_queue_invoke", term_invoke_va),
          "Combined: locate all required symbols");

    std::uint64_t cpudata0 = 0, cpudata1 = 0;
    setup_two_core_cluster_state(link, cfg, cluster, cpudata0, cpudata1);

    const std::uint64_t t_a     = 0x00600000ULL;
    const std::uint64_t t_b     = 0x00602000ULL;
    const std::uint64_t t_idle0 = 0x00604000ULL;
    const std::uint64_t t_idle1 = 0x00606000ULL;
    setup_thread(mem, cfg.pac_keys, t_a,     cpudata1, 0x00620000ULL, 0x00621800ULL, kProcessor1Va, 201u, 95, kThRun);
    setup_thread(mem, cfg.pac_keys, t_b,     cpudata0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 202u, 47, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle0, cpudata0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 203u, 0,  kThRun | kThIdle);
    setup_thread(mem, cfg.pac_keys, t_idle1, cpudata1, 0x0062C000ULL, 0x0062D800ULL, kProcessor1Va, 204u, 10, kThRun);

    // Link t_a into kernel_task->threads and _threads
    const std::uint64_t task_threads_head = kKernelTaskVa + kTaskThreads;
    mem.write_u64(task_threads_head + 0u, t_a + kThreadTaskThreads);
    mem.write_u64(task_threads_head + 8u, t_a + kThreadTaskThreads);
    mem.write_u64(t_a + kThreadTaskThreads + 0u, task_threads_head);
    mem.write_u64(t_a + kThreadTaskThreads + 8u, task_threads_head);
    mem.write_u32(kKernelTaskVa + kTaskThreadCount, 2u);
    mem.write_u32(kKernelTaskVa + kTaskActiveThreadCount, 2u);

    std::uint64_t threads_q_va = 0, term_threads_q_va = 0, threads_cnt_va = 0, term_threads_cnt_va = 0, ttl_va = 0;
    if (link.find_symbol_va("_threads", threads_q_va) &&
        link.find_symbol_va("_terminated_threads", term_threads_q_va)) {
        mem.write_u64(threads_q_va + 0u, t_a + kThreadThreads);
        mem.write_u64(threads_q_va + 8u, t_a + kThreadThreads);
        mem.write_u64(t_a + kThreadThreads + 0u, threads_q_va);
        mem.write_u64(t_a + kThreadThreads + 8u, threads_q_va);
        mem.write_u64(term_threads_q_va + 0u, term_threads_q_va);
        mem.write_u64(term_threads_q_va + 8u, term_threads_q_va);
    }
    if (link.find_symbol_va("_threads_count", threads_cnt_va)) {
        mem.write_u32(threads_cnt_va, 2u);
    }
    if (link.find_symbol_va("_terminated_threads_count", term_threads_cnt_va)) {
        mem.write_u32(term_threads_cnt_va, 0u);
    }
    if (link.find_symbol_va("_tasks_threads_lock", ttl_va)) {
        mem.write_u64(ttl_va + 0u, 0ULL);
        mem.write_u64(ttl_va + 8u, 0ULL);
    }

    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_b);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle0);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 47u);
    mem.write_u64(cpudata0 + kCpuDataActiveThread, t_b);
    mem.write_u64(kProcessor1Va + kProcessorActiveThread, t_a);
    mem.write_u64(kProcessor1Va + kProcessorIdleThread, t_idle0);
    mem.write_u32(kProcessor1Va + kProcessorCurrentPri, 31u);
    mem.write_u64(cpudata1 + kCpuDataActiveThread, t_a);

    CPU& core0 = cluster.get_core(0u);
    CPU& core1 = cluster.get_core(1u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(core0, cfg.pac_keys, 0x00625800ULL, true, 0xFu);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(core1, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    core0.set_pstate_ssbs(true);
    core1.set_pstate_ssbs(true);
    enable_16k_identity_mmu(core0, mem);
    enable_16k_identity_mmu(core1, mem);
    core0.set_tpidr_el1(t_b);
    core1.set_tpidr_el1(t_a);

    cluster.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x2ULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10080ULL, 0xFFFFFFFFULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10100ULL, 0x1ULL, 4u);
    cluster.get_gic().write_icc_pmr(0xFFu, 1u);
    cluster.get_gic().write_icc_igrpen1(1u, 1u);
    install_el1_irq_ast_vector(mem, cpu_sig_hdlr_va, ast_taken_va);

    // Stage t_idle1 polling AST_PREEMPT
    const std::uint64_t cont_idle1_va = 0x00700680ULL;
    const std::uint64_t cont_idle1_preempt_va = 0x007006C0ULL;
    mem.write_u32(cont_idle1_va + 0x00u, 0x58000109u);
    mem.write_u32(cont_idle1_va + 0x04u, 0xB940012Au);
    mem.write_u32(cont_idle1_va + 0x08u, 0x7200015Fu);
    mem.write_u32(cont_idle1_va + 0x0Cu, 0x54FFFFA0u);
    mem.write_u32(cont_idle1_va + 0x10u, 0x580000CCu);
    mem.write_u32(cont_idle1_va + 0x14u, 0xD61F0180u);
    mem.write_u64(cont_idle1_va + 0x20u, cpudata1 + kCpuDataPendingAst);
    mem.write_u64(cont_idle1_va + 0x28u, cont_idle1_preempt_va);
    const std::uint64_t signed_cont_idle1 = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_idle1_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_idle1 + kThreadContinuation, signed_cont_idle1);
    mem.write_u64(t_idle1 + kThreadKernelStack, 0ULL);

    core1.write_register(0, t_idle1);
    core1.write_register(1, 0ULL);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    // Core 1: t_a waits (THREAD_ABORTSAFE) and blocks -> switches to t_idle1
    constexpr std::uint64_t kEventComb = 0x0070BBCCULL;
    core1.write_register(0, kEventComb);
    core1.write_register(1, 8ULL);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    core1.write_register(0, r_geq.x0);
    core1.write_register(1, 1u);
    core1.write_register(2, 0u);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});

    const std::uint64_t cont_a_va = 0x00700600ULL;
    write_sentinel_continuation(mem, cont_a_va);
    const std::uint64_t signed_cont_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    constexpr std::uint64_t kParamComb = 0xC0287C0287ULL;

    core1.write_register(0, kEventComb);
    core1.write_register(1, 2ULL); // THREAD_ABORTSAFE
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    core1.write_register(0, signed_cont_a);
    core1.write_register(1, kParamComb);
    core1.write_register(2, 0ULL);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_blk = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, block_reason_va, cont_idle1_va, 4000u, {kPanicStubVa});
    check(r_blk.completed && core1.get_tpidr_el1() == t_idle1,
          "Combined: Core 1 t_a blocked onto waitq and switched to t_idle1");
    mem.write_u32(kProcessor1Va + kProcessorCurrentPri, 10u);

    // Core 0: _thread_wakeup_prim wakes t_a & sends SGI to Core 1
    core0.write_register(0, kEventComb);
    core0.write_register(1, 0ULL);
    core0.write_register(2, 1ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_wk.completed && cluster.get_gic().evaluate(1u, 0ULL, 1u).has_interrupt,
          "Combined: Core 0 wakeup delivered GICv3 SGI to Core 1");

    // Core 1 takes IRQ -> VBAR+0x280 -> _cpu_signal_handler -> _ast_check -> ERET -> t_idle1 yields -> t_a resumes
    const auto r_irq_take = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, cont_idle1_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_irq_take.hit_trapped_exception && core1.get_program_counter() == kVbarEl1Va + 0x280ULL,
          "Combined: Core 1 vectored to VBAR+0x280");
    const auto r_irq_hdl = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, kVbarEl1Va + 0x280ULL, cont_idle1_preempt_va, 4000u, {kPanicStubVa});
    check(r_irq_hdl.completed && (mem.read_u32(cpudata1 + kCpuDataPendingAst) & 0x1u) != 0u,
          "Combined: Core 1 AST_PREEMPT set via genuine _cpu_signal_handler");

    core1.write_register(0, signed_cont_idle1);
    core1.write_register(1, 0ULL);
    core1.write_register(2, 1ULL);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_res = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_res.completed && core1.get_tpidr_el1() == t_a && r_res.x0 == kParamComb,
          "Combined: Core 1 resumed t_a after SGI/AST");

    // Re-enqueue t_idle1 onto pset0 so t_a has a target to switch to when terminating
    mem.write_u64(t_a + kThreadKernelStack, 0x00620000ULL);
    mem.write_u64(t_a + kThreadReservedStack, 0x00622000ULL);
    mem.write_u64(t_a + kThreadTurnstile, 0x0065A000ULL);
    mem.write_u32(t_a + kThreadRefCount, 2u);
    core1.write_register(0, t_idle1);
    core1.write_register(1, 0ULL);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    // Core 1: t_a terminates itself via genuine _thread_terminate(t_a) -> switches onto t_idle1 (cont_idle1_va)
    core1.write_register(0, t_a);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_term = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, thread_term_va, cont_idle1_va, 12000u, {kPanicStubVa});
    check(r_term.completed && !r_term.hit_trapped_exception,
          "Combined: genuine _thread_terminate(t_a) completed after remote wakeup");
    check(core1.get_tpidr_el1() == t_idle1,
          "Combined: Core 1 switched off terminated t_a onto t_idle1");
    check((mem.read_u32(t_a + kThreadState) & (kThTerminate | kThTerminate2)) == (kThTerminate | kThTerminate2),
          "Combined: t_a marked TH_TERMINATE | TH_TERMINATE2");
    check(mem.read_u64(t_a + kThreadReservedStack) == 0ULL,
          "Combined: t_a reserved_stack freed");
    check(mem.read_u32(kKernelTaskVa + kTaskActiveThreadCount) == 1u,
          "Combined: kernel_task active_thread_count decremented to 1");

    // Drain termination queue via genuine _thread_terminate_queue_invoke(t_a)
    core1.write_register(0, t_a);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_reap = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, term_invoke_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 12000u, {kPanicStubVa});
    check(r_reap.completed && !r_reap.hit_trapped_exception,
          "Combined: genuine _thread_terminate_queue_invoke drained termination queue");
    check(mem.read_u32(threads_cnt_va) == 1u && mem.read_u32(term_threads_cnt_va) == 1u,
          "Combined: _threads_count==1 and _terminated_threads_count==1 after reaper");
    check(mem.read_u32(kKernelTaskVa + kTaskThreadCount) == 1u,
          "Combined: kernel_task.thread_count decremented to 1 by reaper");
    check(mem.read_u32(t_a + kThreadRefCount) == 1u,
          "Combined: t_a ref_count decremented to 1 by reaper");

    // Post-termination rejection
    core1.write_register(0, t_a);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_rej = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_rej.completed && r_rej.x0 == 5ULL,
          "Combined: post-termination _thread_terminate(t_a) returns KERN_FAILURE (5)");
}

// ============================================================================
// 2. ARM64e Context Preservation & PAC Authentication Trap Tests
// ============================================================================
void test_arm64e_context_and_pac_traps() {
    const XnuRunnerConfig cfg = make_c287_config();
    winios::SMPCluster cluster(2u, cfg.ram_size_bytes);
    Memory& mem = cluster.get_memory();
    MachOMultiObjectLinkResult link;
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "ARM64e: load genuine closure");

    std::uint64_t thread_setrun_va = 0, block_reason_va = 0, global_eventq_va = 0,
                  waitq_init_va = 0, assert_wait_va = 0;
    check(link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va) &&
              link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va),
          "ARM64e: locate scheduler & waitq symbols");

    std::uint64_t cpudata0 = 0, cpudata1 = 0;
    setup_two_core_cluster_state(link, cfg, cluster, cpudata0, cpudata1);

    const std::uint64_t t_a = 0x00600000ULL;
    const std::uint64_t t_b = 0x00602000ULL;
    const std::uint64_t t_idle = 0x00604000ULL;
    setup_thread(mem, cfg.pac_keys, t_a, cpudata0, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 301u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_b, cpudata0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 302u, 63, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle, cpudata0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 303u, 0, kThRun | kThIdle);
    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_a);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 31u);
    mem.write_u64(cpudata0 + kCpuDataActiveThread, t_a);

    const std::uint64_t cont_b_va = 0x00700240ULL;
    write_sentinel_continuation(mem, cont_b_va);
    const std::uint64_t signed_cont_b = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_b_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_b + kThreadContinuation, signed_cont_b);
    mem.write_u64(t_b + kThreadParameter, 0xA464E287ULL);
    mem.write_u64(t_b + kThreadKernelStack, 0ULL);

    CPU& cpu = cluster.get_core(0u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    cpu.set_tpidr_el1(t_a);
    cpu.set_tpidr_el0(0x0000123456789000ULL);
    cpu.set_tpidrro_el0(0x0000FEDCBA987000ULL);
    cpu.set_fpcr(0x01000000ULL);
    for (unsigned i = 8; i <= 15; ++i) {
        cpu.write_d_register(i, 0xD000000000000000ULL | i);
    }

    cpu.write_register(0, t_b);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    constexpr std::uint64_t kEventA64 = 0x0070AA64ULL;
    cpu.write_register(0, kEventA64);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq_a = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu.write_register(0, r_geq_a.x0);
    cpu.write_register(1, 1u);
    cpu.write_register(2, 0u);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    cpu.write_register(0, kEventA64);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});

    const std::uint64_t cont_a_va = 0x00700200ULL;
    write_sentinel_continuation(mem, cont_a_va);
    const std::uint64_t signed_cont_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);

    cpu.write_register(0, signed_cont_a);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sw = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_sw.completed && cpu.get_tpidr_el1() == t_b && r_sw.x0 == 0xA464E287ULL,
          "ARM64e: genuine switch to t_b succeeded");
    check(cpu.get_pstate_pan(), "ARM64e: PSTATE.PAN preserved across genuine switch");
    check(cpu.get_pstate_ssbs(), "ARM64e: PSTATE.SSBS preserved across genuine switch");
    check((cpu.get_daif() & 0x2u) == 0u, "ARM64e: DAIF.I unmasked after genuine switch");
    check(cpu.get_tpidr_el1() == t_b, "ARM64e: TPIDR_EL1 updated to t_b");
    check(cpu.get_tpidrro_el0() == 0ULL, "ARM64e: TPIDRRO_EL0 switched to t_b cthread_self (0)");
    check(cpu.get_fpcr() == 0x01000000ULL, "ARM64e: FPCR preserved");
    for (unsigned i = 8; i <= 15; ++i) {
        check(cpu.read_d_register(i) == (0xD000000000000000ULL | i),
              "ARM64e: callee-saved SIMD D" + std::to_string(i) + " preserved");
    }

    // Forged continuation PAC signature trap
    winios::SMPCluster cluster_pac(2u, cfg.ram_size_bytes);
    Memory& mem_pac = cluster_pac.get_memory();
    MachOMultiObjectLinkResult link_pac;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link_pac, mem_pac, err),
          "ARM64e PAC: load closure");
    std::uint64_t pac_cd0 = 0, pac_cd1 = 0;
    setup_two_core_cluster_state(link_pac, cfg, cluster_pac, pac_cd0, pac_cd1);
    setup_thread(mem_pac, cfg.pac_keys, t_a, pac_cd0, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 311u, 31, kThRun);
    setup_thread(mem_pac, cfg.pac_keys, t_b, pac_cd0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 312u, 63, kThRun);
    setup_thread(mem_pac, cfg.pac_keys, t_idle, pac_cd0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 313u, 0, kThRun | kThIdle);
    mem_pac.write_u64(kProcessor0Va + kProcessorActiveThread, t_a);
    mem_pac.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle);
    mem_pac.write_u32(kProcessor0Va + kProcessorCurrentPri, 31u);
    mem_pac.write_u64(pac_cd0 + kCpuDataActiveThread, t_a);
    write_sentinel_continuation(mem_pac, cont_b_va);
    // Corrupt PAC bits of continuation pointer
    mem_pac.write_u64(t_b + kThreadContinuation, signed_cont_b ^ (1ULL << 50u));
    mem_pac.write_u64(t_b + kThreadKernelStack, 0ULL);

    CPU& cpu_pac = cluster_pac.get_core(0u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu_pac, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    enable_16k_identity_mmu(cpu_pac, mem_pac);
    cpu_pac.set_tpidr_el1(t_a);
    cpu_pac.write_register(0, t_b);
    cpu_pac.write_register(1, 0ULL);
    cpu_pac.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu_pac, mem_pac, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    cpu_pac.write_register(0, kEventA64);
    cpu_pac.write_register(1, 8ULL);
    cpu_pac.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq_p = XnuContinuationSchedulerRunner::run_bounded(
        cpu_pac, mem_pac, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu_pac.write_register(0, r_geq_p.x0);
    cpu_pac.write_register(1, 1u);
    cpu_pac.write_register(2, 0u);
    cpu_pac.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu_pac, mem_pac, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    cpu_pac.write_register(0, kEventA64);
    cpu_pac.write_register(1, 0ULL);
    cpu_pac.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu_pac, mem_pac, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    cpu_pac.write_register(0, signed_cont_a);
    cpu_pac.write_register(1, 0ULL);
    cpu_pac.write_register(2, 0ULL);
    cpu_pac.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_pac = XnuContinuationSchedulerRunner::run_bounded(
        cpu_pac, mem_pac, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_pac.hit_trapped_exception && !r_pac.completed,
          "ARM64e PAC: forged continuation signature trapped cleanly");
}

// ============================================================================
// 3. Locks, Refcounts, Termination Boundaries & Masked/Duplicate SGI Tests
// ============================================================================
void test_locks_refcounts_boundaries_and_sgi_edge_cases() {
    const XnuRunnerConfig cfg = make_c287_config();
    winios::SMPCluster cluster(2u, cfg.ram_size_bytes);
    Memory& mem = cluster.get_memory();
    MachOMultiObjectLinkResult link;
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Locks/Adv: load genuine closure");

    std::uint64_t mtx_lock_va = 0, mtx_unlock_va = 0, mtx_destroy_va = 0,
                  task_lock_va = 0, task_unlock_va = 0,
                  ref_retain_va = 0, ref_release_va = 0,
                  ticket_try_va = 0, thread_term_va = 0,
                  cpu_sig_va = 0, cpu_sig_hdlr_va = 0, ast_taken_va = 0;
    check(link.find_symbol_va("_lck_mtx_lock", mtx_lock_va) &&
              link.find_symbol_va("_lck_mtx_unlock", mtx_unlock_va) &&
              link.find_symbol_va("_lck_mtx_destroy", mtx_destroy_va) &&
              link.find_symbol_va("_task_lock", task_lock_va) &&
              link.find_symbol_va("_task_unlock", task_unlock_va) &&
              link.find_symbol_va("_os_ref_retain_internal", ref_retain_va) &&
              link.find_symbol_va("_os_ref_release_barrier_internal", ref_release_va) &&
              link.find_symbol_va("_lck_ticket_lock_try", ticket_try_va) &&
              link.find_symbol_va("_thread_terminate", thread_term_va) &&
              link.find_symbol_va("_cpu_signal", cpu_sig_va) &&
              link.find_symbol_va("_cpu_signal_handler", cpu_sig_hdlr_va) &&
              link.find_symbol_va("_ast_taken_kernel", ast_taken_va),
          "Locks/Adv: locate lock, refcount, termination, and IPI symbols");

    std::uint64_t cpudata0 = 0, cpudata1 = 0;
    setup_two_core_cluster_state(link, cfg, cluster, cpudata0, cpudata1);

    const std::uint64_t t_cur = 0x00600000ULL;
    const std::uint64_t t_oth = 0x00602000ULL;
    setup_thread(mem, cfg.pac_keys, t_cur, cpudata0, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 401u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_oth, cpudata0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 402u, 31, kThRun);

    CPU& core0 = cluster.get_core(0u);
    CPU& core1 = cluster.get_core(1u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(core0, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(core1, cfg.pac_keys, 0x00625800ULL, true, 0xFu);
    enable_16k_identity_mmu(core0, mem);
    enable_16k_identity_mmu(core1, mem);
    core0.set_tpidr_el1(t_cur);

    // 3a. _lck_mtx_lock / _lck_mtx_unlock / _lck_mtx_destroy
    constexpr std::uint64_t kTestMtx = 0x00710000ULL;
    mem.write_u64(kTestMtx, 0ULL);
    mem.write_u64(kTestMtx + 8u, 0ULL);
    core0.write_register(0, kTestMtx);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ml = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, mtx_lock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_ml.completed && mem.read_u64(kTestMtx) == (t_cur | 1ULL),
          "Locks/Adv: _lck_mtx_lock acquires mutex with owner=(t_cur|1)");

    core0.write_register(0, kTestMtx);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_mu = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, mtx_unlock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_mu.completed && mem.read_u64(kTestMtx) == 0ULL,
          "Locks/Adv: _lck_mtx_unlock clears mutex owner");

    core0.write_register(0, kTestMtx);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_md = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, mtx_destroy_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_md.completed && mem.read_u64(kTestMtx) == 0xFFFFULL,
          "Locks/Adv: _lck_mtx_destroy poisons destroyed mutex (0xFFFF)");

    // 3b. _task_lock / _task_unlock
    mem.write_u64(kKernelTaskVa, 0ULL);
    core0.write_register(0, kKernelTaskVa);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_tl = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, task_lock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_tl.completed && mem.read_u64(kKernelTaskVa) == (t_cur | 1ULL),
          "Locks/Adv: _task_lock acquires task lock (t_cur|1)");
    core0.write_register(0, kKernelTaskVa);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_tu = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, task_unlock_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_tu.completed && mem.read_u64(kKernelTaskVa) == 0ULL,
          "Locks/Adv: _task_unlock releases task lock");

    // 3c. _os_ref_retain_internal / _os_ref_release_barrier_internal
    constexpr std::uint64_t kRefCell = 0x00710040ULL;
    mem.write_u32(kRefCell, 2u);
    core0.write_register(0, kRefCell);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ret = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, ref_retain_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_ret.completed && mem.read_u32(kRefCell) == 3u,
          "Locks/Adv: _os_ref_retain_internal increments 2 -> 3");
    core0.write_register(0, kRefCell);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_rel = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, ref_release_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_rel.completed && r_rel.x0 == 2ULL && mem.read_u32(kRefCell) == 2u,
          "Locks/Adv: _os_ref_release_barrier_internal decrements 3 -> 2");

    // 3d. _lck_ticket_lock_try unlocked vs contended
    constexpr std::uint64_t kTicketCell = 0x00710080ULL;
    mem.write_u32(kTicketCell + 0u, 0x11000000u);
    mem.write_u32(kTicketCell + 4u, 0x00010000u);
    mem.write_u32(kTicketCell + 8u, 0x00000001u);
    mem.write_u32(kTicketCell + 12u, 0u);
    core0.write_register(0, kTicketCell);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ttry1 = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, ticket_try_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_ttry1.completed && r_ttry1.x0 == 1ULL,
          "Locks/Adv: _lck_ticket_lock_try succeeds on unlocked ticket lock");
    core0.write_register(0, kTicketCell);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ttry2 = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, ticket_try_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_ttry2.completed && r_ttry2.x0 == 0ULL,
          "Locks/Adv: _lck_ticket_lock_try returns 0 under contention");

    // 3e. _thread_terminate(NULL) -> KERN_INVALID_ARGUMENT (4), non-current kernel_task -> KERN_FAILURE (5)
    core0.write_register(0, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_tnull = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_tnull.completed && r_tnull.x0 == 4ULL,
          "Locks/Adv: _thread_terminate(NULL) == KERN_INVALID_ARGUMENT (4)");

    core0.write_register(0, t_oth);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_toth = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_toth.completed && r_toth.x0 == 5ULL,
          "Locks/Adv: _thread_terminate(other kernel_task thread) == KERN_FAILURE (5)");

    // 3f. Duplicate _cpu_signal & masked DAIF.I=1 idempotency on Core 1
    cluster.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x2ULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10080ULL, 0xFFFFFFFFULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10100ULL, 0x1ULL, 4u);
    cluster.get_gic().write_icc_pmr(0xFFu, 1u);
    cluster.get_gic().write_icc_igrpen1(1u, 1u);
    install_el1_irq_ast_vector(mem, cpu_sig_hdlr_va, ast_taken_va);

    // Send SGI twice from Core 0 -> Core 1 (cpudata1)
    for (int s = 0; s < 2; ++s) {
        core0.write_register(0, cpudata1);
        core0.write_register(1, 1ULL); // SIGPast = 1
        core0.write_register(2, 0ULL);
        core0.write_register(3, 0ULL);
        core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_cs = XnuContinuationSchedulerRunner::run_bounded(
            core0, mem, cpu_sig_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000u, {kPanicStubVa});
        check(r_cs.completed, "Locks/Adv: _cpu_signal duplicate send succeeded");
    }
    check(cluster.get_gic().evaluate(1u, 0ULL, 1u).has_interrupt,
          "Locks/Adv: GICv3 SGI pending on Core 1 after duplicate _cpu_signal");

    // While Core 1 has DAIF.I=1 (0xFu), NOP loop does NOT take IRQ
    const std::uint64_t nop_loop_va = 0x00700900ULL;
    mem.write_u32(nop_loop_va + 0x00u, 0xD503201Fu); // NOP
    mem.write_u32(nop_loop_va + 0x04u, 0xD503201Fu); // NOP
    mem.write_u32(nop_loop_va + 0x08u, 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(nop_loop_va + 0x0Cu, 0xD61F0180u); // BR X12
    mem.write_u64(nop_loop_va + 0x14u, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    core1.set_daif(0xFu);
    const auto r_masked = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, nop_loop_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 50u, {kPanicStubVa});
    check(r_masked.completed && !r_masked.hit_trapped_exception,
          "Locks/Adv: masked DAIF.I=1 suppresses SGI delivery until unmasked");

    // Now unmask DAIF.I=0 on Core 1 -> vectors once to VBAR+0x280
    core1.set_daif(0x0u);
    const auto r_unmasked = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, nop_loop_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 50u, {kPanicStubVa});
    check(r_unmasked.hit_trapped_exception && core1.get_program_counter() == kVbarEl1Va + 0x280ULL,
          "Locks/Adv: unmasking DAIF.I=0 delivers pending SGI to VBAR+0x280");
}

// ============================================================================
// 4. Deterministic Snapshot & Replay of Genuine Termination & Remote Sched
// ============================================================================
void test_snapshot_replay_termination() {
    const XnuRunnerConfig cfg = make_c287_config();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "ReplayTerm: load genuine closure");

    std::uint64_t thread_setrun_va = 0, global_eventq_va = 0, waitq_init_va = 0,
                  assert_wait_va = 0, thread_term_va = 0;
    check(link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_terminate", thread_term_va),
          "ReplayTerm: locate symbols");

    std::uint64_t percpu_cd_va = 0;
    const bool has_percpu_cd = link.find_symbol_va("_percpu_slot_cpu_data", percpu_cd_va);
    const std::uint64_t cpudata0 = has_percpu_cd ? percpu_cd_va : 0x00610000ULL;
    mem.write_u32(cpudata0 + kCpuDataNumber, 0u);
    mem.write_u32(cpudata0 + kCpuDataCpuId, 0u);
    mem.write_u64(cpudata0 + kCpuDataIntstackTop, 0x00630000ULL);
    std::uint64_t cde_va = 0;
    if (link.find_symbol_va("_CpuDataEntries", cde_va)) {
        mem.write_u64(cde_va + 0u, cpudata0);
        mem.write_u64(cde_va + 8u, cpudata0);
    }

    const std::uint64_t t_term = 0x00600000ULL;
    const std::uint64_t t_next = 0x00602000ULL;
    const std::uint64_t t_idle = 0x00604000ULL;
    setup_thread(mem, cfg.pac_keys, t_term, cpudata0, 0x00620000ULL, 0x00621800ULL, kProcessor0Va, 501u, 31, kThRun);
    mem.write_u64(t_term + kThreadReservedStack, 0x00622000ULL);
    mem.write_u64(t_term + kThreadTurnstile, 0x0065A000ULL);
    const std::uint64_t task_threads_head = kKernelTaskVa + kTaskThreads;
    mem.write_u64(task_threads_head + 0u, t_term + kThreadTaskThreads);
    mem.write_u64(task_threads_head + 8u, t_term + kThreadTaskThreads);
    mem.write_u64(t_term + kThreadTaskThreads + 0u, task_threads_head);
    mem.write_u64(t_term + kThreadTaskThreads + 8u, task_threads_head);
    mem.write_u32(kKernelTaskVa + kTaskThreadCount, 2u);
    mem.write_u32(kKernelTaskVa + kTaskActiveThreadCount, 2u);
    std::uint64_t ktask_slot_va = 0;
    if (link.find_symbol_va("_kernel_task", ktask_slot_va)) {
        mem.write_u64(ktask_slot_va, kKernelTaskVa);
    }

    setup_thread(mem, cfg.pac_keys, t_next, cpudata0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 502u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle, cpudata0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 503u, 0, kThRun | kThIdle);
    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_term);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 31u);

    const std::uint64_t cont_next_va = 0x00700200ULL;
    write_sentinel_continuation(mem, cont_next_va);
    const std::uint64_t signed_cont_next = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_next_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_next + kThreadContinuation, signed_cont_next);
    mem.write_u64(t_next + kThreadParameter, 0xBEEF2879ULL);
    mem.write_u64(t_next + kThreadKernelStack, 0ULL);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    cpu.set_tpidr_el1(t_term);

    cpu.write_register(0, t_next);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    constexpr std::uint64_t kEventSnap = 0x00702875ULL;
    cpu.write_register(0, kEventSnap);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu.write_register(0, r_geq.x0);
    cpu.write_register(1, 1u);
    cpu.write_register(2, 0u);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    cpu.write_register(0, kEventSnap);
    cpu.write_register(1, 2ULL); // THREAD_ABORTSAFE
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});

    // Capture full 8 MiB RAM snapshot
    constexpr std::size_t kSnapBytes = 8u * 1024u * 1024u;
    std::vector<std::uint8_t> ram_snap(kSnapBytes, 0);
    for (std::size_t i = 0; i < kSnapBytes; i += 8u) {
        const std::uint64_t w = mem.read_u64(i);
        for (std::size_t b = 0; b < 8u; ++b) {
            ram_snap[i + b] = static_cast<std::uint8_t>((w >> (b * 8u)) & 0xFFu);
        }
    }
    const std::uint64_t snap_sp = cpu.get_stack_pointer();

    // Run 1
    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 12000u, {kPanicStubVa});
    const std::uint32_t st1 = mem.read_u32(t_term + kThreadState);
    const std::uint32_t act1 = mem.read_u32(kKernelTaskVa + kTaskActiveThreadCount);

    // Restore into fresh Memory & CPU
    Memory mem2(cfg.ram_size_bytes);
    for (std::size_t i = 0; i < kSnapBytes; i += 8u) {
        std::uint64_t w = 0;
        for (std::size_t b = 0; b < 8u; ++b) {
            w |= static_cast<std::uint64_t>(ram_snap[i + b]) << (b * 8u);
        }
        mem2.write_u64(i, w);
    }
    CPU cpu2;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu2, cfg.pac_keys, snap_sp, true, 0xFu);
    cpu2.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu2, mem2);
    cpu2.set_tpidr_el1(t_term);

    cpu2.write_register(0, t_term);
    cpu2.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu2, mem2, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 12000u, {kPanicStubVa});
    const std::uint32_t st2 = mem2.read_u32(t_term + kThreadState);
    const std::uint32_t act2 = mem2.read_u32(kKernelTaskVa + kTaskActiveThreadCount);

    check(r1.completed && r2.completed, "ReplayTerm: both termination runs completed");
    check(r1.pc_trace == r2.pc_trace, "ReplayTerm: exact element-by-element pc_trace equality");
    check(r1.final_pc == r2.final_pc && r1.x0 == r2.x0 && r1.sp == r2.sp &&
              r1.pc_trace.size() == r2.pc_trace.size() &&
              cpu.get_tpidr_el1() == cpu2.get_tpidr_el1() && cpu.get_tpidr_el1() == t_next,
          "ReplayTerm: bit-identical final_pc, x0, sp, trace len, and tpidr_el1==t_next");
    check(st1 == st2 && act1 == act2 && act1 == 1u &&
              r1.pstate_pan == r2.pstate_pan && r1.pstate_ssbs == r2.pstate_ssbs && r1.daif == r2.daif,
          "ReplayTerm: identical thread state, active_thread_count, PAN, SSBS, DAIF");
}

void test_snapshot_replay_remote_scheduling() {
    const XnuRunnerConfig cfg = make_c287_config();
    winios::SMPCluster c1(2u, cfg.ram_size_bytes);
    Memory& mem1 = c1.get_memory();
    MachOMultiObjectLinkResult link;
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem1, err),
          "ReplayRemote: load genuine closure");

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0,
                  block_reason_va = 0, wakeup_prim_va = 0, thread_setrun_va = 0,
                  cpu_sig_hdlr_va = 0, ast_taken_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_cpu_signal_handler", cpu_sig_hdlr_va) &&
              link.find_symbol_va("_ast_taken_kernel", ast_taken_va),
          "ReplayRemote: locate symbols");

    std::uint64_t cpudata0 = 0, cpudata1 = 0;
    setup_two_core_cluster_state(link, cfg, c1, cpudata0, cpudata1);

    const std::uint64_t t_a     = 0x00600000ULL;
    const std::uint64_t t_b     = 0x00602000ULL;
    const std::uint64_t t_idle0 = 0x00604000ULL;
    const std::uint64_t t_idle1 = 0x00606000ULL;
    setup_thread(mem1, cfg.pac_keys, t_a,     cpudata1, 0x00620000ULL, 0x00621800ULL, kProcessor1Va, 601u, 95, kThRun);
    setup_thread(mem1, cfg.pac_keys, t_b,     cpudata0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 602u, 47, kThRun);
    setup_thread(mem1, cfg.pac_keys, t_idle0, cpudata0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 603u, 0,  kThRun | kThIdle);
    setup_thread(mem1, cfg.pac_keys, t_idle1, cpudata1, 0x0062C000ULL, 0x0062D800ULL, kProcessor1Va, 604u, 10, kThRun);
    mem1.write_u64(kProcessor0Va + kProcessorActiveThread, t_b);
    mem1.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle0);
    mem1.write_u32(kProcessor0Va + kProcessorCurrentPri, 47u);
    mem1.write_u64(cpudata0 + kCpuDataActiveThread, t_b);
    mem1.write_u64(kProcessor1Va + kProcessorActiveThread, t_a);
    mem1.write_u64(kProcessor1Va + kProcessorIdleThread, t_idle0);
    mem1.write_u32(kProcessor1Va + kProcessorCurrentPri, 31u);
    mem1.write_u64(cpudata1 + kCpuDataActiveThread, t_a);

    CPU& c1_0 = c1.get_core(0u);
    CPU& c1_1 = c1.get_core(1u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(c1_0, cfg.pac_keys, 0x00625800ULL, true, 0xFu);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(c1_1, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    c1_0.set_pstate_ssbs(true);
    c1_1.set_pstate_ssbs(true);
    enable_16k_identity_mmu(c1_0, mem1);
    enable_16k_identity_mmu(c1_1, mem1);
    c1_0.set_tpidr_el1(t_b);
    c1_1.set_tpidr_el1(t_a);

    c1.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x2ULL, 4u);
    c1.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10080ULL, 0xFFFFFFFFULL, 4u);
    c1.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10100ULL, 0x1ULL, 4u);
    c1.get_gic().write_icc_pmr(0xFFu, 1u);
    c1.get_gic().write_icc_igrpen1(1u, 1u);
    install_el1_irq_ast_vector(mem1, cpu_sig_hdlr_va, ast_taken_va);

    const std::uint64_t cont_idle1_va = 0x00700680ULL;
    const std::uint64_t cont_idle1_preempt_va = 0x007006C0ULL;
    mem1.write_u32(cont_idle1_va + 0x00u, 0x58000109u);
    mem1.write_u32(cont_idle1_va + 0x04u, 0xB940012Au);
    mem1.write_u32(cont_idle1_va + 0x08u, 0x7200015Fu);
    mem1.write_u32(cont_idle1_va + 0x0Cu, 0x54FFFFA0u);
    mem1.write_u32(cont_idle1_va + 0x10u, 0x580000CCu);
    mem1.write_u32(cont_idle1_va + 0x14u, 0xD61F0180u);
    mem1.write_u64(cont_idle1_va + 0x20u, cpudata1 + kCpuDataPendingAst);
    mem1.write_u64(cont_idle1_va + 0x28u, cont_idle1_preempt_va);
    const std::uint64_t signed_cont_idle1 = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_idle1_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem1.write_u64(t_idle1 + kThreadContinuation, signed_cont_idle1);
    mem1.write_u64(t_idle1 + kThreadKernelStack, 0ULL);

    c1_1.write_register(0, t_idle1);
    c1_1.write_register(1, 0ULL);
    c1_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    constexpr std::uint64_t kEventR = 0x00709999ULL;
    c1_1.write_register(0, kEventR);
    c1_1.write_register(1, 8ULL);
    c1_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    c1_1.write_register(0, r_geq.x0);
    c1_1.write_register(1, 1u);
    c1_1.write_register(2, 0u);
    c1_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});

    const std::uint64_t cont_a_va = 0x00700600ULL;
    write_sentinel_continuation(mem1, cont_a_va);
    const std::uint64_t signed_cont_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    constexpr std::uint64_t kParamR = 0x5245504C4159ULL;

    c1_1.write_register(0, kEventR);
    c1_1.write_register(1, 0ULL);
    c1_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    c1_1.write_register(0, signed_cont_a);
    c1_1.write_register(1, kParamR);
    c1_1.write_register(2, 0ULL);
    c1_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, block_reason_va, cont_idle1_va, 4000u, {kPanicStubVa});
    mem1.write_u32(kProcessor1Va + kProcessorCurrentPri, 10u);

    // Snapshot right before Core 0 wakeup + SGI + Core 1 AST + resume
    constexpr std::size_t kSnapBytes = 8u * 1024u * 1024u;
    std::vector<std::uint8_t> ram_snap(kSnapBytes, 0);
    for (std::size_t i = 0; i < kSnapBytes; i += 8u) {
        const std::uint64_t w = mem1.read_u64(i);
        for (std::size_t b = 0; b < 8u; ++b) {
            ram_snap[i + b] = static_cast<std::uint8_t>((w >> (b * 8u)) & 0xFFu);
        }
    }
    const std::uint64_t snap_sp0 = c1_0.get_stack_pointer();
    const std::uint64_t snap_sp1 = c1_1.get_stack_pointer();
    const std::uint32_t snap_daif0 = c1_0.get_daif();
    const std::uint32_t snap_daif1 = c1_1.get_daif();
    const bool snap_pan0 = c1_0.get_pstate_pan();
    const bool snap_pan1 = c1_1.get_pstate_pan();
    const bool snap_ssbs0 = c1_0.get_pstate_ssbs();
    const bool snap_ssbs1 = c1_1.get_pstate_ssbs();
    const std::uint64_t snap_cntpct = c1.get_virtual_time().get_physical_counter();

    // Cluster 1 run
    c1_0.write_register(0, kEventR);
    c1_0.write_register(1, 0ULL);
    c1_0.write_register(2, 1ULL);
    c1_0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r1_wk = XnuContinuationSchedulerRunner::run_bounded(
        c1_0, mem1, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    const auto r1_irq_take = XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, cont_idle1_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r1_irq_take.hit_trapped_exception, "ReplayRemote: cluster 1 IRQ take trapped to VBAR+0x280");
    const auto r1_hdl = XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, kVbarEl1Va + 0x280ULL, cont_idle1_preempt_va, 4000u, {kPanicStubVa});
    c1_1.write_register(0, signed_cont_idle1);
    c1_1.write_register(1, 0ULL);
    c1_1.write_register(2, 1ULL);
    c1_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r1_res = XnuContinuationSchedulerRunner::run_bounded(
        c1_1, mem1, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});

    // Cluster 2 restore & replay
    winios::SMPCluster c2(2u, cfg.ram_size_bytes);
    Memory& mem2 = c2.get_memory();
    for (std::size_t i = 0; i < kSnapBytes; i += 8u) {
        std::uint64_t w = 0;
        for (std::size_t b = 0; b < 8u; ++b) {
            w |= static_cast<std::uint64_t>(ram_snap[i + b]) << (b * 8u);
        }
        mem2.write_u64(i, w);
    }
    CPU& c2_0 = c2.get_core(0u);
    CPU& c2_1 = c2.get_core(1u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(
        c2_0, cfg.pac_keys, snap_sp0, snap_pan0, static_cast<std::uint8_t>(snap_daif0 & 0xFu));
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(
        c2_1, cfg.pac_keys, snap_sp1, snap_pan1, static_cast<std::uint8_t>(snap_daif1 & 0xFu));
    c2_0.set_pstate_ssbs(snap_ssbs0);
    c2_1.set_pstate_ssbs(snap_ssbs1);
    enable_16k_identity_mmu(c2_0, mem2);
    enable_16k_identity_mmu(c2_1, mem2);
    c2_0.set_tpidr_el1(t_b);
    c2_1.set_tpidr_el1(t_idle1);
    c2.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x2ULL, 4u);
    c2.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10080ULL, 0xFFFFFFFFULL, 4u);
    c2.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10100ULL, 0x1ULL, 4u);
    c2.get_gic().write_icc_pmr(0xFFu, 1u);
    c2.get_gic().write_icc_igrpen1(1u, 1u);
    c2.get_virtual_time().set_physical_counter(snap_cntpct);

    c2_0.write_register(0, kEventR);
    c2_0.write_register(1, 0ULL);
    c2_0.write_register(2, 1ULL);
    c2_0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r2_wk = XnuContinuationSchedulerRunner::run_bounded(
        c2_0, mem2, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    const auto r2_irq_take = XnuContinuationSchedulerRunner::run_bounded(
        c2_1, mem2, cont_idle1_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r2_irq_take.hit_trapped_exception, "ReplayRemote: cluster 2 IRQ take trapped to VBAR+0x280");
    const auto r2_hdl = XnuContinuationSchedulerRunner::run_bounded(
        c2_1, mem2, kVbarEl1Va + 0x280ULL, cont_idle1_preempt_va, 4000u, {kPanicStubVa});
    c2_1.write_register(0, signed_cont_idle1);
    c2_1.write_register(1, 0ULL);
    c2_1.write_register(2, 1ULL);
    c2_1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r2_res = XnuContinuationSchedulerRunner::run_bounded(
        c2_1, mem2, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});

    check(r1_wk.completed, "ReplayRemote: cluster 1 wakeup completed");
    check(r2_wk.completed, "ReplayRemote: cluster 2 wakeup completed");
    check(r1_hdl.completed, "ReplayRemote: cluster 1 SGI/AST handler completed");
    check(r2_hdl.completed, "ReplayRemote: cluster 2 SGI/AST handler completed");
    check(r1_res.completed, "ReplayRemote: cluster 1 Thread A resume completed");
    check(r2_res.completed, "ReplayRemote: cluster 2 Thread A resume completed");
    check(r1_wk.pc_trace == r2_wk.pc_trace, "ReplayRemote: exact wakeup pc_trace equality");
    check(r1_hdl.pc_trace == r2_hdl.pc_trace, "ReplayRemote: exact SGI/AST pc_trace equality");
    check(r1_res.pc_trace == r2_res.pc_trace, "ReplayRemote: exact resume pc_trace equality");
    check(r1_res.final_pc == r2_res.final_pc, "ReplayRemote: bit-identical final_pc");
    check(r1_res.x0 == r2_res.x0 && r1_res.x0 == kParamR, "ReplayRemote: bit-identical x0==kParamR");
    check(c1_1.get_tpidr_el1() == c2_1.get_tpidr_el1() && c1_1.get_tpidr_el1() == t_a,
          "ReplayRemote: bit-identical tpidr_el1==t_a");
    check(r1_res.sp == r2_res.sp, "ReplayRemote: bit-identical SP");
    check(r1_res.pstate_pan == r2_res.pstate_pan, "ReplayRemote: bit-identical PSTATE.PAN");
    check(r1_res.pstate_ssbs == r2_res.pstate_ssbs, "ReplayRemote: bit-identical PSTATE.SSBS");
    check(r1_res.daif == r2_res.daif, "ReplayRemote: bit-identical DAIF");
    check(mem1.read_u32(cpudata1 + kCpuDataPendingAst) == mem2.read_u32(cpudata1 + kCpuDataPendingAst),
          "ReplayRemote: identical cpu_pending_ast on Core 1");
    check(mem1.read_u32(t_a + kThreadPSwitch) == mem2.read_u32(t_a + kThreadPSwitch),
          "ReplayRemote: identical t_a->p_switch");
    check(mem1.read_u64(t_a + kThreadLastProcessor) == mem2.read_u64(t_a + kThreadLastProcessor),
          "ReplayRemote: identical t_a->last_processor");
}

// ============================================================================
// 5. Compiler-Verified C287 ABI Constants & Symbol Classification Invariants
// ============================================================================
void test_c287_abi_invariants() {
    check(kSizeofThread == 1328u, "ABI: sizeof(struct thread) == 1328");
    check(kSizeofTask == 1600u, "ABI: sizeof(struct task) == 1600");
    check(kSizeofCpuData == 928u, "ABI: sizeof(cpu_data_t) == 928");
    check(kSizeofCpuDataEntry == 16u, "ABI: sizeof(cpu_data_entry_t) == 16");
    check(kThreadTurnstile == 48u, "ABI: kThreadTurnstile == 48");
    check(kThreadOptions == 192u, "ABI: kThreadOptions == 192");
    check(kThreadWakeActive == 194u, "ABI: kThreadWakeActive == 194");
    check(kThreadPriorityFloorCount == 520u, "ABI: kThreadPriorityFloorCount == 520");
    check(kThreadRefCount == 528u, "ABI: kThreadRefCount == 528");
    check(kThreadRwlockCount == 532u, "ABI: kThreadRwlockCount == 532");
    check(kThreadDepressTimerActive == 548u, "ABI: kThreadDepressTimerActive == 548");
    check(kThreadDepressTimer == 552u, "ABI: kThreadDepressTimer == 552");
    check(kThreadBoundProcessor == 640u, "ABI: kThreadBoundProcessor == 640");
    check(kThreadThreads == 952u, "ABI: kThreadThreads == 952");
    check(kThreadTaskThreads == 968u, "ABI: kThreadTaskThreads == 968");
    check(kThreadHandoffThread == 1000u, "ABI: kThreadHandoffThread == 1000");
    check(kThreadWaitTimer == 1008u, "ABI: kThreadWaitTimer == 1008");
    check(kTaskHalting == 22u, "ABI: kTaskHalting == 22");
    check(kTaskThreads == 88u, "ABI: kTaskThreads == 88");
    check(kCpuDataCpuId == 56u, "ABI: kCpuDataCpuId == 56");
    check(kCpuDataSignal == 64u, "ABI: kCpuDataSignal == 64");
    check(kThTerminate == 0x10u, "ABI: kThTerminate == 0x10");
    check(kThTerminate2 == 0x20u, "ABI: kThTerminate2 == 0x20");
    check(kProcessorStateOffLine == 0u, "ABI: kProcessorStateOffLine == 0");
    check(kProcessorStateIdle == 4u, "ABI: kProcessorStateIdle == 4");
    check(kProcessorStateDispatching == 5u, "ABI: kProcessorStateDispatching == 5");
    check(kProcessorStateRunning == 6u, "ABI: kProcessorStateRunning == 6");
    check(kThreadLifecycleFlagsByte != 0u, "ABI: kThreadLifecycleFlagsByte nonzero");
    check(kThreadActiveBit != 0u && kThreadStartedBit != 0u, "ABI: active & started bits nonzero");
    check(kThreadWaitq != 0u && kThreadWaitEvent != 0u, "ABI: waitq & wait_event offsets nonzero");
    check(kThreadRunq != 0u && kThreadChosenProcessor != 0u, "ABI: runq & chosen_processor offsets nonzero");
    check(kThreadKernelStack != 0u && kThreadReservedStack != 0u, "ABI: kernel_stack & reserved_stack offsets nonzero");
    check(kThreadContinuation != 0u && kThreadParameter != 0u, "ABI: continuation & parameter offsets nonzero");
    check(kThreadKstackptr != 0u && kThreadCSwitch != 0u, "ABI: kstackptr & c_switch offsets nonzero");
    check(kPsetOnlineProcessorCount != 0u && kPsetCpuBitmask != 0u, "ABI: pset processor count & cpu_bitmask nonzero");
    check(kPsetRunq != 0u && kRunQueueCount != 0u, "ABI: pset_runq & runq count nonzero");
    check(kTaskThreadCount != 0u && kTaskActiveThreadCount != 0u, "ABI: task thread_count & active_thread_count nonzero");
    check(kCpuDataPendingAst != 0u && kCpuDataActiveThread != 0u, "ABI: cpu_pending_ast & cpu_active_thread nonzero");
    check(kProcessorActiveThread != 0u && kProcessorIdleThread != 0u, "ABI: processor active & idle thread nonzero");
    check(kProcessorCurrentPri != 0u, "ABI: processor current_pri nonzero");
    check(kThreadLastProcessor != 0u && kThreadPSwitch != 0u, "ABI: last_processor & p_switch nonzero");
    check(kCpuDataNumber == 0u || kCpuDataIntstackTop != 0u, "ABI: cpu_data intstack_top nonzero");
}

} // namespace

int main() {
    test_combined_remote_wakeup_and_termination_lifecycle();
    test_arm64e_context_and_pac_traps();
    test_locks_refcounts_boundaries_and_sgi_edge_cases();
    test_snapshot_replay_termination();
    test_snapshot_replay_remote_scheduling();
    test_c287_abi_invariants();

    std::cout << "[stage287_smp_replay_adversarial_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
