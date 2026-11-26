// ============================================================================
// WinIOS Campaign 284: Genuine Upstream Continuation, Interrupt Enable,
// AST Preemption, Context Switch (PAN=1/0), Stack Handoff & Scheduler Audit
// Stages 284.10 - 284.14, 284.20 - 284.21
// ============================================================================

#include "cpu/cpu.h"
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

constexpr std::uint64_t kBias = 0ULL;

void setup_thread_and_cpudata(Memory& mem, const PacKeyRing& keys,
                              std::uint64_t thread_va, std::uint64_t cpudata_va,
                              std::uint64_t kstack_base, std::uint64_t kstackptr_va,
                              std::uint64_t pmap_va, std::uint64_t map_va,
                              std::uint32_t preempt_cnt, std::uint32_t pending_ast,
                              std::uint32_t thread_state) {
    // thread->machine.kstackptr (PAC-signed with DA, addr_div=1, disc=0x6D42)
    const std::uint64_t ksp_slot = thread_va + kThreadKstackptr;
    const std::uint64_t signed_ksp = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, kstackptr_va, kThreadKstackptrDisc, ksp_slot, true, PacKeyType::DataA);
    mem.write_u64(static_cast<std::size_t>(ksp_slot - kBias), signed_ksp);

    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadKernelStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadReservedStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadCpuDatap - kBias), cpudata_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias), preempt_cnt);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadState - kBias), thread_state);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadMap - kBias), map_va);

    // vm_map->pmap at map_va + 0x40 (PAC-signed with DA, addr_div=1, disc=0x250C)
    const std::uint64_t pmap_slot = map_va + 0x40ULL;
    const std::uint64_t signed_pmap = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, pmap_va, kVmMapPmapDisc, pmap_slot, true, PacKeyType::DataA);
    mem.write_u64(static_cast<std::size_t>(pmap_slot - kBias), signed_pmap);

    // cpu_data->cpu_pending_ast (+0x44)
    mem.write_u32(static_cast<std::size_t>(cpudata_va + kCpuDataPendingAst - kBias), pending_ast);
}

void test_genuine_continuation_and_ml_interrupts() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    // Place _kpc_off_cpu_active = 0 (prebound 4-byte zero in guest RAM) & _panic sentinel
    const std::uint64_t kpc_flag_va = 0x00780000ULL;
    const std::uint64_t panic_stub_va = 0x00780100ULL;
    cfg.extra_bindings = {
        {"_kpc_off_cpu_active", SymbolProvenanceClassification::WinIOSArchitectural, {}, kpc_flag_va, "kpc flag=0"},
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {0xD4200000u}, panic_stub_va, "BRK #0 panic sentinel"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_default_xnu_set(cfg, link, mem, err),
          "Load default XNU object set: " + err);
    mem.write_u32(static_cast<std::size_t>(kpc_flag_va - kBias), 0u);

    std::uint64_t call_cont_va = 0, ml_get_int_va = 0, ml_set_int_va = 0, thread_term_va = 0;
    check(link.find_symbol_va("_call_continuation", call_cont_va) &&
              link.find_symbol_va("_ml_get_interrupts_enabled", ml_get_int_va) &&
              link.find_symbol_va("_ml_set_interrupts_enabled", ml_set_int_va) &&
              link.find_symbol_va("_thread_terminate", thread_term_va),
          "Locate _call_continuation, _ml_get_interrupts_enabled, _ml_set_interrupts_enabled, _thread_terminate");

    // Continuation body in guest RAM:
    //   1. Verify interrupts are NOW enabled by _ml_set_interrupts_enabled(1)!
    //   2. Save (param, wresult) to scratch and return to sentinel instead of _thread_terminate
    const std::uint64_t cont_body_va = 0x00700000ULL;
    const std::uint64_t sentinel_va  = XnuContinuationSchedulerRunner::kSentinelReturnVa;
    // Instructions at cont_body_va:
    //   0x00: MRS X9, DAIF         (0xD53B4229)
    //   0x04: B sentinel_va? -> Even simpler: just return to sentinel via X30=sentinel_va?
    //         Wait: BLRAA sets X30 to cont_body_va+8 if we branch, OR we can execute MOVZ X30, ... or BR sentinel!
    //         Let's keep X0=param, X1=wresult, X9=DAIF, and RET to sentinel by setting X30=sentinel_va?
    //         Even cleaner: B directly or LDR X30, [PC, #8]; RET!
    //   0x00: MRS X9, DAIF         (0xD53B4229)
    //   0x04: BRK #0? No, LDR X10, #8 (0x5800004A); BR X10 (0xD61F0140); .quad sentinel_va
    mem.write_u32(static_cast<std::size_t>(cont_body_va + 0x00 - kBias), 0xD53B4229u); // MRS X9, DAIF
    mem.write_u32(static_cast<std::size_t>(cont_body_va + 0x04 - kBias), 0x5800006Au); // LDR X10, .+12 (0x700010, 8-byte aligned)
    mem.write_u32(static_cast<std::size_t>(cont_body_va + 0x08 - kBias), 0xD61F0140u); // BR X10
    mem.write_u32(static_cast<std::size_t>(cont_body_va + 0x0C - kBias), 0xD503201Fu); // NOP
    mem.write_u64(static_cast<std::size_t>(cont_body_va + 0x10 - kBias), sentinel_va);

    const std::uint64_t thread_va  = 0x00600000ULL;
    const std::uint64_t cpudata_va = 0x00610000ULL;
    const std::uint64_t kstack_va  = 0x00620000ULL;
    const std::uint64_t map_va     = 0x00630000ULL;
    const std::uint64_t pmap_va    = 0x00640000ULL;
    setup_thread_and_cpudata(mem, cfg.pac_keys, thread_va, cpudata_va,
                             kstack_va, kstack_va + 0x2000ULL, pmap_va, map_va,
                             0u, 0u, kThRun);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, kstack_va + 0x1000ULL, true, 0xFu);
    cpu.set_tpidr_el1(thread_va);
    const std::uint64_t signed_cont = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_body_va, kThreadContinueDisc, 0u, false, PacKeyType::InstructionA);
    cpu.write_register(0, signed_cont);
    cpu.write_register(1, 0x123456789ABCDEF0ULL); // param
    cpu.write_register(2, 0x0000000000000001ULL); // wresult = THREAD_AWAKENED
    cpu.write_register(3, 1ULL);                  // enable_interrupts = TRUE

    const auto rep1 = XnuContinuationSchedulerRunner::run_bounded(cpu, mem, call_cont_va, sentinel_va, 200u);
    if (rep1.hit_trapped_exception) {
        std::cerr << "[DIAG rep1] esr=0x" << std::hex << rep1.esr_el1
                  << " elr=0x" << cpu.get_elr_el1()
                  << " far=0x" << cpu.get_far_el1()
                  << " steps=" << std::dec << rep1.steps_executed << "\n";
    }
    check(rep1.completed && !rep1.hit_trapped_exception,
          "_call_continuation -> _Call_continuation -> _ml_set_interrupts_enabled(1) -> BLRAA completed: " + rep1.halt_reason);
    check(rep1.x0 == 0x123456789ABCDEF0ULL && cpu.read_register(1) == 1ULL,
          "Continuation received exact (param, wresult)");
    check(((cpu.read_register(9) >> 6u) & 0x7u) == 0u && (rep1.daif & 0x7u) == 0u,
          "Genuine _ml_set_interrupts_enabled(1) cleared DAIF.{A,I,F} before BLRAA");
    check(rep1.sp == kstack_va + 0x2000ULL,
          "_Call_continuation authenticated kstackptr (0x6D42) and switched SP");

    // Now test genuine _ml_set_interrupts_enabled(0) disabling interrupts & returning prev_enabled == 1
    cpu.write_register(0, 0ULL);
    cpu.write_register(30, sentinel_va);
    const auto rep_dis = XnuContinuationSchedulerRunner::run_bounded(cpu, mem, ml_set_int_va, sentinel_va, 80u);
    check(rep_dis.completed && rep_dis.x0 == 1ULL && (rep_dis.daif & 0x7u) == 0x7u,
          "Genuine _ml_set_interrupts_enabled(0) returned TRUE and masked DAIF.{A,I,F}");

    // Test AST_URGENT path inside _ml_set_interrupts_enabled(1) -> ast.o::_ast_taken_kernel -> cpu_common.o::_ast_pending
    mem.write_u32(static_cast<std::size_t>(cpudata_va + kCpuDataPendingAst - kBias), kAstUrgent);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadState - kBias), kThIdle);
    cpu.write_register(0, 1ULL);
    cpu.write_register(30, sentinel_va);
    const auto rep_ast = XnuContinuationSchedulerRunner::run_bounded(cpu, mem, ml_set_int_va, sentinel_va, 150u);
    check(rep_ast.completed && !rep_ast.hit_trapped_exception && (rep_ast.daif & 0x7u) == 0u,
          "Genuine _ml_set_interrupts_enabled(1) traversed ast.o::_ast_taken_kernel and cleared AST_URGENT");
    check(mem.read_u32(static_cast<std::size_t>(cpudata_va + kCpuDataPendingAst - kBias)) == 0u,
          "ast_taken_kernel cleared cpu_pending_ast & AST_URGENT");

    // Negative: tampered continuation PAC signature traps with EC=0x1C at BLRAA
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, kstack_va + 0x1000ULL, true, 0xFu);
    cpu.set_tpidr_el1(thread_va);
    cpu.write_register(0, signed_cont ^ (1ULL << 50u));
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(3, 1ULL);
    const auto rep_bad_pac = XnuContinuationSchedulerRunner::run_bounded(cpu, mem, call_cont_va, sentinel_va, 200u);
    check(rep_bad_pac.hit_trapped_exception && ((rep_bad_pac.esr_el1 >> 26u) & 0x3Fu) == 0x1Cu,
          "Tampered continuation pointer traps with EC=0x1C inside _Call_continuation");
}

void test_genuine_pcb_switch_and_stack_handoff() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    const std::uint64_t kpc_flag_va = 0x00780000ULL;
    const std::uint64_t panic_stub_va = 0x00780100ULL;
    cfg.extra_bindings = {
        {"_kpc_off_cpu_active", SymbolProvenanceClassification::WinIOSArchitectural, {}, kpc_flag_va, "kpc flag=0"},
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {0xD4200000u}, panic_stub_va, "BRK #0 panic sentinel"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_default_xnu_set(cfg, link, mem, err),
          "Load XNU set for pcb/stack tests: " + err);
    mem.write_u32(static_cast<std::size_t>(kpc_flag_va - kBias), 0u);

    std::uint64_t msc_va = 0, stack_handoff_va = 0, thread_term_va = 0;
    check(link.find_symbol_va("_machine_switch_context", msc_va) &&
              link.find_symbol_va("_stack_handoff", stack_handoff_va) &&
              link.find_symbol_va("_thread_terminate", thread_term_va),
          "Locate _machine_switch_context, _stack_handoff, _thread_terminate");

    const std::uint64_t t_a = 0x00600000ULL, t_b = 0x00602000ULL;
    const std::uint64_t cdata_va = 0x00610000ULL;
    const std::uint64_t map_va = 0x00630000ULL, pmap_va = 0x00640000ULL;
    const std::uint64_t stk_a = 0x00620000ULL, stk_b = 0x00628000ULL;
    setup_thread_and_cpudata(mem, cfg.pac_keys, t_a, cdata_va, stk_a, stk_a + 0x2000ULL, pmap_va, map_va, 0u, 0u, kThRun);
    setup_thread_and_cpudata(mem, cfg.pac_keys, t_b, cdata_va, stk_b, stk_b + 0x2000ULL, pmap_va, map_va, 0u, 0u, kThRun);

    // Prepare saved context on t_b's kstackptr (0x2000) for _Switch_context -> RETAA
    const std::uint64_t b_resume_va = XnuContinuationSchedulerRunner::kSentinelReturnVa;
    const std::uint64_t b_sp = stk_b + 0x2000ULL;
    const std::uint64_t signed_b_lr = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, b_resume_va, 0u, b_sp, true, PacKeyType::InstructionA);
    mem.write_u64(static_cast<std::size_t>(b_sp + 0x58 - kBias), signed_b_lr);
    mem.write_u64(static_cast<std::size_t>(b_sp + 0x60 - kBias), b_sp);
    mem.write_u8(static_cast<std::size_t>(b_sp + 0x69 - kBias), 1u);                  // SSBS=1
    mem.write_u32(static_cast<std::size_t>(b_sp + 0xB0 - kBias), 0x02000000u);         // FPCR

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_a + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, t_a);
    cpu.write_register(1, 0ULL); // continuation = NULL (normal context switch)
    cpu.write_register(2, t_b);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);

    const auto rep_sw = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, msc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u);
    if (!rep_sw.completed || rep_sw.hit_trapped_exception) {
        std::cerr << "[DIAG rep_sw] halt='" << rep_sw.halt_reason << "' final_pc=0x" << std::hex << rep_sw.final_pc
                  << " esr=0x" << rep_sw.esr_el1 << " elr=0x" << cpu.get_elr_el1()
                  << " far=0x" << cpu.get_far_el1() << " steps=" << std::dec << rep_sw.steps_executed << "\n";
    }
    check(rep_sw.completed && !rep_sw.hit_trapped_exception,
          "Genuine pcb.o::_machine_switch_context -> cswitch.o::_Switch_context succeeded with PAN=1");
    check(cpu.get_tpidr_el1() == t_b && rep_sw.pstate_ssbs,
          "_Switch_context switched TPIDR_EL1 to thread B and restored SSBS=1");

    // Negative: PAN=0 must trap in pcb.o::_machine_switch_context to _panic
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_a + 0x2000ULL, false, 0xFu);
    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, t_a);
    cpu.write_register(1, t_b);
    cpu.write_register(2, t_b);
    const auto rep_nopan = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, msc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 60u, {panic_stub_va});
    check(rep_nopan.hit_boundary_halt && rep_nopan.final_pc == panic_stub_va,
          "PAN=0 triggers pcb.o::_machine_switch_context panic check");

    // Genuine stack.o::_stack_handoff -> pcb.o::_machine_stack_handoff -> cswitch.o::_machine_set_current_thread
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_a + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, t_a);
    cpu.write_register(1, t_b);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_sh = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, stack_handoff_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u);
    check(rep_sh.completed && !rep_sh.hit_trapped_exception,
          "Genuine stack.o::_stack_handoff -> pcb.o::_machine_stack_handoff -> _machine_set_current_thread succeeded");
    check(cpu.get_tpidr_el1() == t_b &&
              mem.read_u64(static_cast<std::size_t>(t_b + kThreadKernelStack - kBias)) == stk_a,
          "_stack_handoff transferred kernel_stack to thread B and updated TPIDR_EL1");

    // Honest _thread_terminate(NULL) == 4 (KERN_INVALID_ARGUMENT) without faking missing thread.c/locks_arm.c
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_a + 0x2000ULL, true, 0xFu);
    cpu.write_register(0, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_term = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 80u);
    check(rep_term.completed && rep_term.x0 == 4ULL,
          "Genuine thread_act.o::_thread_terminate(NULL) returned KERN_INVALID_ARGUMENT (4)");
}

} // namespace

int main() {
    test_genuine_continuation_and_ml_interrupts();
    test_genuine_pcb_switch_and_stack_handoff();

    std::cout << "[INFO] stage284_genuine_continuation_and_scheduler_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0 || g_pass < 15) {
        return 1;
    }
    std::cout << "[PASS] stage284_genuine_continuation_and_scheduler_tests (" << g_pass << " checks)\n";
    return 0;
}
