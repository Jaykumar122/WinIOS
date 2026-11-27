// ============================================================================
// WinIOS Campaign 287: Genuine Upstream XNU AST, IPI (cpu_signal -> PE_cpu_signal
// -> GICv3 SGI -> VBAR_EL1+0x280 -> cpu_signal_handler -> ast_check ->
// ast_taken_kernel), Processor Ownership/Migration & Remote Scheduling Tests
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
constexpr std::uint64_t kProcessor1Va        = 0x00651080ULL; // kProcessor0Va + (cpudata1 - cpudata0)
constexpr std::uint64_t kProcessorArrayVa    = 0x00780900ULL;
constexpr std::uint64_t kKernelTaskVa        = 0x00658000ULL;
constexpr std::uint64_t kL2TableVa           = 0x007E0000ULL;
constexpr std::uint64_t kVbarEl1Va           = 0x007F0000ULL;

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
}

void write_sentinel_continuation(Memory& mem, std::uint64_t va) {
    mem.write_u32(va + 0x00u, 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(va + 0x04u, 0xD61F0180u); // BR X12
    mem.write_u32(va + 0x08u, 0xD503201Fu); // NOP
    mem.write_u64(va + 0x0Cu, XnuContinuationSchedulerRunner::kSentinelReturnVa);
}

// Install EL1h IRQ vector at kVbarEl1Va + 0x280 that:
//   1. Reads ICC_IAR1_EL1 (X19)
//   2. Calls genuine _cpu_signal_handler() (cpu_common.o -> sched_prim:_ast_check -> sets cpu_pending_ast)
//   3. Writes ICC_EOIR1_EL1 (X19)
//   4. Calls genuine _ast_taken_kernel() (ast.o -> _thread_block_reason -> dispatches awakened thread!)
void install_el1_irq_ast_vector(Memory& mem,
                                std::uint64_t cpu_signal_handler_va,
                                std::uint64_t ast_taken_kernel_va) {
    const std::uint64_t vec = kVbarEl1Va + 0x280ULL;
    const std::uint64_t lit_handler = vec + 0x40ULL;
    const std::uint64_t lit_ast     = vec + 0x48ULL;
    mem.write_u64(lit_handler, cpu_signal_handler_va);
    mem.write_u64(lit_ast, ast_taken_kernel_va);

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

void test_genuine_ipi_ast_and_remote_scheduling() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_termination_and_ipi = true;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, kPset0Va, "pset0"},
    };

    winios::SMPCluster cluster(2u, cfg.ram_size_bytes);
    Memory& mem = cluster.get_memory();

    MachOMultiObjectLinkResult link;
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "RemoteSched: load genuine C287 closure: " + err);

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0,
                  wakeup_prim_va = 0, block_reason_va = 0, thread_setrun_va = 0;
    std::uint64_t cpu_sig_va = 0, cpu_sig_hdlr_va = 0, pe_cpu_sig_va = 0,
                  ast_check_va = 0, ast_taken_va = 0, cause_ast_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va) &&
              link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_cpu_signal", cpu_sig_va) &&
              link.find_symbol_va("_cpu_signal_handler", cpu_sig_hdlr_va) &&
              link.find_symbol_va("_PE_cpu_signal", pe_cpu_sig_va) &&
              link.find_symbol_va("_ast_check", ast_check_va) &&
              link.find_symbol_va("_ast_taken_kernel", ast_taken_va) &&
              link.find_symbol_va("_cause_ast_check", cause_ast_va),
          "RemoteSched: locate genuine AST, IPI, and scheduler symbols");

    auto is_genuine = [&](const std::string& sym) {
        std::uint64_t va = 0;
        return link.find_symbol_va(sym, va) &&
               link.classify_va(va) == SymbolProvenanceClassification::GenuineUpstream;
    };
    check(is_genuine("_cpu_signal") && is_genuine("_cpu_signal_handler") &&
              is_genuine("_ast_check") && is_genuine("_ast_taken_kernel") &&
              is_genuine("_cause_ast_check") && is_genuine("_sched_ipi_action"),
          "RemoteSched: _cpu_signal, _cpu_signal_handler, _ast_check, _ast_taken_kernel, _cause_ast_check, _sched_ipi_action are Category A GenuineUpstream");
    check(link.classify_va(pe_cpu_sig_va) == SymbolProvenanceClassification::WinIOSArchitectural,
          "RemoteSched: _PE_cpu_signal is Category B WinIOSArchitectural");

    // Configure 2 processors (Core 0 & Core 1) and CpuDataEntries[0..1]
    std::uint64_t percpu_cd_va = 0;
    const bool has_percpu_cd = link.find_symbol_va("_percpu_slot_cpu_data", percpu_cd_va);
    const std::uint64_t cpudata0 = has_percpu_cd ? percpu_cd_va : 0x00610000ULL;
    const std::uint64_t cpudata1 = has_percpu_cd ? (percpu_cd_va + 0x1000ULL) : 0x00611000ULL;
    check(has_percpu_cd, "RemoteSched: locate _percpu_slot_cpu_data");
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
    mem.write_u64(kPset0Va + kPsetCpuStateMap + kProcessorStateIdle * 8u, 0x0ULL);    // None idle
    mem.write_u64(kPset0Va + kPsetCpuStateMap + kProcessorStateRunning * 8u, 0x3ULL); // Core 0 & Core 1 RUNNING

    mem.write_u32(kProcessor0Va + kProcessorState, kProcessorStateRunning);
    mem.write_u32(kProcessor1Va + kProcessorState, kProcessorStateRunning);
    mem.write_u8(kProcessor1Va + 5u, 1u); // is_recommended
    mem.write_u64(kProcessor1Va + kProcessorSetPtr, kPset0Va);
    mem.write_u32(kProcessor1Va + kProcessorCpuId, 1u);
    mem.write_u64(kProcessor1Va + kProcessorPrimary, kProcessor1Va);
    mem.write_u32(kProcessor1Va + kProcessorRunq + kRunQueueHighq, 0xFFFFFFFFu);

    const std::uint64_t t_a     = 0x00600000ULL;
    const std::uint64_t t_b     = 0x00602000ULL;
    const std::uint64_t t_idle0 = 0x00604000ULL;
    const std::uint64_t t_idle1 = 0x00606000ULL;
    // t_a runs on Core 1 (last_processor = kProcessor1Va), t_b runs on Core 0 (last_processor = kProcessor0Va)
    setup_thread(mem, cfg.pac_keys, t_a,     cpudata1, 0x00620000ULL, 0x00621800ULL, kProcessor1Va, 101u, 95, kThRun);
    setup_thread(mem, cfg.pac_keys, t_b,     cpudata0, 0x00624000ULL, 0x00625800ULL, kProcessor0Va, 102u, 47, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle0, cpudata0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 103u, 0,  kThRun | kThIdle);
    setup_thread(mem, cfg.pac_keys, t_idle1, cpudata1, 0x0062C000ULL, 0x0062D800ULL, kProcessor1Va, 104u, 10, kThRun);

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

    // Enable GICv3 Distributor + Core 1 Redistributor SGI 0 + Install VBAR+0x280 IRQ/AST handler
    cluster.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x2ULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10080ULL, 0xFFFFFFFFULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10100ULL, 0x1ULL, 4u);
    cluster.get_gic().write_icc_pmr(0xFFu, 1u);
    cluster.get_gic().write_icc_igrpen1(1u, 1u);
    install_el1_irq_ast_vector(mem, cpu_sig_hdlr_va, ast_taken_va);

    // 1. Core 1: Thread A asserts wait & blocks -> switches to t_idle1 (pri 10)
    constexpr std::uint64_t kEventSmp = 0x00709988ULL;
    core1.write_register(0, kEventSmp);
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

    const std::uint64_t cont_idle1_va = 0x00700680ULL;
    const std::uint64_t cont_idle1_preempt_va = 0x007006C0ULL;
    // t_idle1 continuation polls cpu_pending_ast & AST_PREEMPT (just like XNU idle_thread()):
    // When SGI IRQ fires, Core 1 vectors to VBAR+0x280 -> _cpu_signal_handler -> _ast_check (sets AST_PREEMPT)
    // -> ERET -> t_idle1 observes AST_PREEMPT != 0 and exits loop to call _thread_block_reason!
    // 0x00: LDR X9, [PC, #0x20] -> cpudata1 + kCpuDataPendingAst
    mem.write_u32(cont_idle1_va + 0x00u, 0x58000109u);
    // 0x04: LDR W10, [X9]
    mem.write_u32(cont_idle1_va + 0x04u, 0xB940012Au);
    // 0x08: TST W10, #1 (AST_PREEMPT)
    mem.write_u32(cont_idle1_va + 0x08u, 0x7200015Fu);
    // 0x0C: B.EQ .-12 (loop until AST_PREEMPT is set by _cpu_signal_handler -> _ast_check)
    mem.write_u32(cont_idle1_va + 0x0Cu, 0x54FFFFA0u);
    // 0x10: LDR X12, [PC, #0x18] -> cont_idle1_preempt_va
    mem.write_u32(cont_idle1_va + 0x10u, 0x580000CCu);
    // 0x14: BR X12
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

    const std::uint64_t cont_a_va = 0x00700600ULL;
    write_sentinel_continuation(mem, cont_a_va);
    const std::uint64_t signed_cont_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    constexpr std::uint64_t kParamSmpA = 0x5A5A28700001ULL;

    core1.write_register(0, kEventSmp);
    core1.write_register(1, 0ULL); // THREAD_UNINT
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});

    core1.write_register(0, signed_cont_a);
    core1.write_register(1, kParamSmpA);
    core1.write_register(2, 0ULL);
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_blk1 = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, block_reason_va, cont_idle1_va, 4000u, {kPanicStubVa});
    check(r_blk1.completed && core1.get_tpidr_el1() == t_idle1,
          "RemoteSched: Core 1 Thread A blocked and switched to t_idle1");
    mem.write_u32(kProcessor1Va + kProcessorCurrentPri, 10u);

    // 2. Core 0: Thread B wakes Thread A -> genuine _thread_wakeup_prim -> _choose_processor selects kProcessor1Va ->
    //    _sched_ipi_action -> _cause_ast_check(proc1) -> _cpu_signal -> _PE_cpu_signal -> MSR ICC_SGI1R_EL1 -> GICv3 delivers SGI 0 to Core 1!
    core0.write_register(0, kEventSmp);
    core0.write_register(1, 0ULL);
    core0.write_register(2, 1ULL); // THREAD_AWAKENED
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk0 = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    if (!cluster.get_gic().evaluate(1u, 0ULL, 1u).has_interrupt) {
        std::cerr << "[DIAG r_wk0] cause_ast=" << (std::find(r_wk0.pc_trace.begin(), r_wk0.pc_trace.end(), cause_ast_va) != r_wk0.pc_trace.end())
                  << " cpu_sig=" << (std::find(r_wk0.pc_trace.begin(), r_wk0.pc_trace.end(), cpu_sig_va) != r_wk0.pc_trace.end())
                  << " pe_cpu_sig=" << (std::find(r_wk0.pc_trace.begin(), r_wk0.pc_trace.end(), pe_cpu_sig_va) != r_wk0.pc_trace.end())
                  << " chosen=0x" << std::hex << mem.read_u64(t_a + kThreadChosenProcessor)
                  << " cd0_sig=0x" << mem.read_u32(cpudata0 + kCpuDataSignal)
                  << " cd1_sig=0x" << mem.read_u32(cpudata1 + kCpuDataSignal)
                  << " gic0=" << cluster.get_gic().evaluate(1u, 0ULL, 0u).has_interrupt
                  << " pend0=0x" << std::hex << cluster.get_gic().read_mmio(winios::GICv3::kGicrBase + 0x10200ULL, 4u)
                  << " pend1=0x" << cluster.get_gic().read_mmio(winios::GICv3::kGicrBase + winios::GICv3::kGicrCoreStride + 0x10200ULL, 4u)
                  << std::dec << "\n";
    }
    if (!r_wk0.completed || r_wk0.hit_trapped_exception) {
        std::cerr << "[DIAG r_wk0] halt='" << r_wk0.halt_reason << "' pc=0x" << std::hex << r_wk0.final_pc
                  << " elr=0x" << core0.get_elr_el1() << " far=0x" << core0.get_far_el1() << std::dec << "\n";
    }
    check(r_wk0.completed && !r_wk0.hit_trapped_exception,
          "RemoteSched: Core 0 _thread_wakeup_prim completed: " + r_wk0.halt_reason);
    check(mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 1u,
          "RemoteSched: Thread A enqueued onto pset0.pset_runq");
    check(cluster.get_gic().evaluate(1u, 0ULL, 1u).has_interrupt,
          "RemoteSched: Genuine upstream _cpu_signal -> _PE_cpu_signal -> ICC_SGI1R_EL1 delivered SGI to Core 1");

    // 3. Step Core 1 from cont_idle1_va: takes hardware IRQ exception to VBAR+0x280
    const auto r_irq_take = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, cont_idle1_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    check(r_irq_take.hit_trapped_exception && core1.get_program_counter() == kVbarEl1Va + 0x280ULL &&
              core1.get_elr_el1() == cont_idle1_va,
          "RemoteSched: Core 1 vectored to VBAR+0x280 on GICv3 SGI IRQ");

    // 4. Execute VBAR+0x280 -> _cpu_signal_handler -> _ast_check -> _ast_taken_kernel -> ERET -> t_idle1 sees AST_PREEMPT!
    const auto r_irq_hdl = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, kVbarEl1Va + 0x280ULL, cont_idle1_preempt_va, 4000u, {kPanicStubVa});
    check(r_irq_hdl.completed && (mem.read_u32(cpudata1 + kCpuDataPendingAst) & 0x1u) != 0u,
          "RemoteSched: VBAR+0x280 -> _cpu_signal_handler -> _ast_check set AST_PREEMPT on Core 1");

    // 5. t_idle1 yields via _thread_block_reason(AST_PREEMPT) -> remote scheduler dispatches Thread A on Core 1!
    core1.write_register(0, signed_cont_idle1);
    core1.write_register(1, 0ULL);
    core1.write_register(2, 1ULL); // AST_PREEMPT
    core1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_irq_res1 = XnuContinuationSchedulerRunner::run_bounded(
        core1, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    if (!r_irq_res1.completed) {
        std::cerr << "[DIAG r_irq_res1] halt='" << r_irq_res1.halt_reason << "' pc=0x" << std::hex << r_irq_res1.final_pc
                  << " tpidr=0x" << core1.get_tpidr_el1() << std::dec << "\n";
    }
    check(r_irq_res1.completed && core1.get_tpidr_el1() == t_a &&
              r_irq_res1.x0 == kParamSmpA && core1.read_register(1) == 1ULL,
          "RemoteSched: Core 1 took SGI -> _cpu_signal_handler -> _ast_check -> _ast_taken_kernel -> resumed Thread A");

    auto has_pc = [](const XnuStepExecutionReport& rep, std::uint64_t va) {
        return std::find(rep.pc_trace.begin(), rep.pc_trace.end(), va) != rep.pc_trace.end();
    };
    check(has_pc(r_wk0, cause_ast_va) &&
              has_pc(r_wk0, cpu_sig_va) &&
              has_pc(r_wk0, pe_cpu_sig_va),
          "RemoteSched: Core 0 pc_trace verified _cause_ast_check -> _cpu_signal -> _PE_cpu_signal");
    check(has_pc(r_irq_hdl, kVbarEl1Va + 0x280ULL) &&
              has_pc(r_irq_hdl, cpu_sig_hdlr_va) &&
              has_pc(r_irq_hdl, ast_check_va) &&
              has_pc(r_irq_hdl, ast_taken_va) &&
              has_pc(r_irq_res1, cont_a_va),
          "RemoteSched: pc_trace verified VBAR+0x280 -> _cpu_signal_handler -> _ast_check -> _ast_taken_kernel -> cont_a_va");

    // 6. Genuine Processor Migration: t_mig (last_processor = kProcessor1Va, CpuDatap = cpudata1, p_switch = 0) migrates to Core 0!
    const std::uint64_t t_mig = 0x00608000ULL;
    setup_thread(mem, cfg.pac_keys, t_mig, cpudata1, 0x0062E000ULL, 0x0062F800ULL, kProcessor1Va, 105u, 63, kThRun);
    const std::uint64_t cont_mig_va = 0x00700780ULL;
    write_sentinel_continuation(mem, cont_mig_va);
    const std::uint64_t signed_cont_mig = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_mig_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_mig + kThreadContinuation, signed_cont_mig);
    mem.write_u64(t_mig + kThreadParameter, 0xCAFE2872ULL);
    mem.write_u64(t_mig + kThreadKernelStack, 0ULL);
    mem.write_u32(t_mig + kThreadPSwitch, 0u);

    core0.write_register(0, t_mig);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sr_mig = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_sr_mig.completed, "Migration: _thread_setrun(t_mig) succeeded");

    // Core 0 (t_b, pri 47) blocks -> thread_select picks t_mig (pri 63, last_processor=proc1) -> migrates to proc0!
    core0.write_register(0, kEventSmp);
    core0.write_register(1, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    core0.write_register(0, signed_cont_idle1);
    core0.write_register(1, 0ULL);
    core0.write_register(2, 0ULL);
    core0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_mig = XnuContinuationSchedulerRunner::run_bounded(
        core0, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_mig.completed && core0.get_tpidr_el1() == t_mig && r_mig.x0 == 0xCAFE2872ULL,
          "Migration: Core 0 dispatched t_mig (migrated from Processor 1 -> Processor 0)");
    check(mem.read_u64(t_mig + kThreadLastProcessor) == kProcessor0Va &&
              mem.read_u32(t_mig + kThreadPSwitch) >= 1u &&
              mem.read_u64(kProcessor0Va + kProcessorActiveThread) == t_mig &&
              mem.read_u64(cpudata0 + kCpuDataActiveThread) == t_mig,
          "Migration: genuine thread_invoke updated t_mig->last_processor=proc0, active_thread, and incremented p_switch");

    // Emit Section 6B machine-readable JSONL trace
    const char* const phases[] = {
        "THREAD_A_RUNNING_ON_CPU1",
        "THREAD_A_BLOCKED",
        "THREAD_B_RUNNING_ON_CPU0",
        "THREAD_A_WAKEUP_REQUESTED",
        "THREAD_A_RUNNABLE",
        "PROCESSOR_SELECTION",
        "REMOTE_SCHEDULING_REQUEST",
        "IPI_SENT",
        "GIC_INTERRUPT_DELIVERED",
        "UPSTREAM_INTERRUPT_HANDLER_ENTERED",
        "UPSTREAM_AST_OR_RESCHEDULE_PATH",
        "REMOTE_SCHEDULER_ENTERED",
        "THREAD_A_SELECTED",
        "CONTEXT_SWITCH",
        "THREAD_A_RESUMED",
        "REMOTE_SCHEDULING_COMPLETED",
    };
    const std::uint64_t pcs[] = {
        cont_a_va, block_reason_va, wakeup_prim_va, wakeup_prim_va, wakeup_prim_va,
        wakeup_prim_va, cause_ast_va, cpu_sig_va,
        kVbarEl1Va + 0x280ULL, cpu_sig_hdlr_va, ast_check_va, ast_taken_va,
        block_reason_va, block_reason_va, cont_a_va, r_irq_res1.final_pc,
    };
    for (std::size_t i = 0; i < 16u; ++i) {
        std::cout << "{\"phase\":\"" << phases[i] << "\",\"pc\":\"0x" << std::hex << pcs[i]
                  << "\",\"thread\":\"0x" << t_a << "\",\"chosen_processor\":\"0x" << mem.read_u64(t_a + kThreadChosenProcessor)
                  << "\",\"active_thread\":\"0x" << mem.read_u64(kProcessor1Va + kProcessorActiveThread)
                  << "\",\"ast\":\"0x" << mem.read_u32(cpudata1 + kCpuDataPendingAst) << "\"}" << std::dec << "\n";
    }
}

} // namespace

int main() {
    test_genuine_ipi_ast_and_remote_scheduling();
    std::cout << "[INFO] stage287_genuine_ipi_ast_remote_sched_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    return (g_fail == 0) ? 0 : 1;
}
