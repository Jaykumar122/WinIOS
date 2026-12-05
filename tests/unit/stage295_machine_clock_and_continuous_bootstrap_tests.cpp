#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::loader;
using namespace winios::kernel::xnu_abi;

constexpr std::uint64_t kPanicStubVa = 0x00780100ULL;

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const char* msg) {
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::cerr << "[FAIL] " << msg << "\n";
    }
}

void test_c295_continuous_bootstrap() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c295_closure = true;
    cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    const bool staged = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(staged, "C295 closure staged");
    if (!staged) {
        std::cerr << "Stage error: " << err << "\n";
        return;
    }

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t rt_early_va = 0, ksboot_va = 0, kboot_va = 0, phase_va = 0, cur_ptr_va = 0;
    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_startup_entry_cur", cur_ptr_va);

    if (rt_early_va != 0) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rep0 = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, rt_early_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
        check(rep0.completed, "_rtclock_early_init completes");
    }

    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    check(rep1.completed, "_kernel_startup_bootstrap completes");

    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 10000000u, {kPanicStubVa});

    const std::uint32_t phase = phase_va ? mem.read_u32(phase_va) : 0u;
    const std::uint64_t cur_va = cur_ptr_va ? mem.read_u64(cur_ptr_va) : 0ULL;
    const std::uint32_t csub = (cur_va >= 0x1000ULL && cur_va + 4ULL <= cfg.ram_size_bytes) ? mem.read_u32(cur_va) : 0u;
    const std::uint32_t crank = (cur_va >= 0x1000ULL && cur_va + 8ULL <= cfg.ram_size_bytes) ? mem.read_u32(cur_va + 4ULL) : 0u;
    const std::uint64_t cfunc = (cur_va >= 0x1000ULL && cur_va + 16ULL <= cfg.ram_size_bytes) ? (mem.read_u64(cur_va + 8ULL) & 0x0000FFFFFFFFFFFFULL) : 0ULL;

    const std::uint64_t inspect_va = rep2.hit_trapped_exception ? cpu.get_elr_el1() : rep2.final_pc;
    std::string nearest_sym = "<unknown>";
    std::uint64_t nearest_va = 0;
    for (const auto& sym : link.resolved_symbols) {
        if (sym.resolved_va <= inspect_va && sym.resolved_va > nearest_va) {
            nearest_va = sym.resolved_va;
            nearest_sym = sym.name;
        }
    }
    std::string reloc_target = "<none>";
    for (const auto& r : link.relocations) {
        if (r.site_va == inspect_va) {
            reloc_target = r.target_symbol;
        }
    }

    std::uint64_t is_clk_va = 0, ticks_va = 0;
    (void)link.find_symbol_va("_is_clock_configured", is_clk_va);
    (void)link.find_symbol_va("_ticks_per_sec", ticks_va);
    const std::uint32_t is_clk = is_clk_va ? mem.read_u32(is_clk_va) : 0u;
    const std::uint64_t ticks_sec = ticks_va ? mem.read_u64(ticks_va) : 0ULL;

    if (rep2.final_pc == kPanicStubVa) {
        const std::uint64_t fmt_va = cpu.read_register(0);
        std::string pfmt;
        if (fmt_va >= 0x1000ULL && fmt_va + 128ULL < cfg.ram_size_bytes) {
            for (int k = 0; k < 128; ++k) {
                char ch = static_cast<char>(mem.read_u8(fmt_va + k));
                if (!ch) break;
                pfmt.push_back(ch);
            }
        }
        std::cout << "PANIC_FMT=\"" << pfmt << "\"\n";
    }

    std::cout << std::hex
              << "C295_CONT completed=" << rep2.completed
              << " pc=0x" << rep2.final_pc
              << " elr=0x" << cpu.get_elr_el1()
              << " esr=0x" << cpu.get_esr_el1()
              << " far=0x" << cpu.get_far_el1()
              << " sym=" << nearest_sym << "+0x" << (inspect_va - nearest_va)
              << " reloc=" << reloc_target
              << " phase=" << std::dec << phase
              << " sub=" << csub << " rank=" << crank << " cfunc=0x" << std::hex << cfunc
              << " is_clk=" << std::dec << is_clk << " ticks_sec=" << ticks_sec
              << " steps=" << rep2.steps_executed
              << " reason=" << rep2.halt_reason << "\n";

    check(rep2.final_pc != kPanicStubVa, "continuous _kernel_bootstrap did not hit _panic");
    check(is_clk == 1u, "_is_clock_configured == 1");
    check(ticks_sec == 24000000ULL, "_ticks_per_sec == 24000000");
    check(phase >= 13u && csub >= 14u, "continuous bootstrap reached kernel_bootstrap_thread() + STARTUP_SUB_THREAD_CALL");
    check(nearest_sym == "_machine_switch_context" || rep2.completed,
          "continuous bootstrap reached documented scheduler handoff (_machine_switch_context)");

    // Physical page ownership reconciliation (1,024 16-KiB pages in 16 MiB guest RAM)
    std::uint64_t free_va = 0, wired_va = 0, active_va = 0, inactive_va = 0;
    (void)link.find_symbol_va("_vm_page_free_count", free_va);
    (void)link.find_symbol_va("_vm_page_wire_count", wired_va);
    (void)link.find_symbol_va("_vm_page_active_count", active_va);
    (void)link.find_symbol_va("_vm_page_inactive_count", inactive_va);
    const std::uint32_t free_cnt = free_va ? mem.read_u32(free_va) : 0u;
    const std::uint32_t wired_cnt = wired_va ? mem.read_u32(wired_va) : 0u;
    const std::uint32_t active_cnt = active_va ? mem.read_u32(active_va) : 0u;
    const std::uint32_t inactive_cnt = inactive_va ? mem.read_u32(inactive_va) : 0u;
    const std::uint64_t phys_sum = static_cast<std::uint64_t>(free_cnt) + wired_cnt + active_cnt + inactive_cnt;
    check(phys_sum <= 1024ULL && wired_cnt > 0u,
          "bounded physical page accounting coherent within 1,024-page 16 MiB budget");

    // Dual-run determinism check
    Memory mem_b(cfg.ram_size_bytes);
    MachOMultiObjectLinkResult link_b;
    std::string err_b;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link_b, mem_b, err_b),
          "C295 second-run closure staged");
    CPU cpu_b;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu_b, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu_b.set_pstate_ssbs(true);
    cpu_b.set_pstate_pan(true);
    cpu_b.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu_b, mem_b, 16u, true);
    if (rt_early_va != 0) {
        cpu_b.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            cpu_b, mem_b, rt_early_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
    }
    cpu_b.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu_b, mem_b, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    cpu_b.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep2_b = XnuContinuationSchedulerRunner::run_bounded(
        cpu_b, mem_b, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 10000000u, {kPanicStubVa});
    check(rep2_b.steps_executed == rep2.steps_executed &&
          rep2_b.final_pc == rep2.final_pc &&
          cpu_b.get_elr_el1() == cpu.get_elr_el1() &&
          cpu_b.get_esr_el1() == cpu.get_esr_el1(),
          "C295 continuous bootstrap deterministic across dual runs");
}

void test_c295_clock_service_and_sysctl_startup() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c295_closure = true;
    cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "C295 clock_service + sysctl closure staged");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t rt_early_va = 0, ksboot_va = 0, kboot_va = 0, kinit_upto_va = 0, clk_svc_va = 0;
    std::uint64_t phase_va = 0, cur_ptr_va = 0;
    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kernel_startup_initialize_upto", kinit_upto_va);
    (void)link.find_symbol_va("_clock_service_create", clk_svc_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_startup_entry_cur", cur_ptr_va);

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };

    check(rt_early_va != 0 && call0(rt_early_va, 200000u).completed, "rtclock_early_init completed");
    check(ksboot_va != 0 && call0(ksboot_va, 500000u).completed, "kernel_startup_bootstrap completed");
    (void)call0(kboot_va, 10000000u); // advances continuously through machine_init, clock_init, load_context -> kernel_bootstrap_thread

    // Continue from kernel_bootstrap_thread() with clean EL1h ARM64e state & kernel stack
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);
    check(clk_svc_va != 0, "_clock_service_create resolved");
    if (clk_svc_va != 0) {
        const auto r_csvc = call0(clk_svc_va, 500000u);
        std::cout << "C295_CSVC completed=" << r_csvc.completed << " pc=0x" << std::hex << r_csvc.final_pc
                  << " elr=0x" << cpu.get_elr_el1() << " esr=0x" << cpu.get_esr_el1() << std::dec << "\n";
        check(r_csvc.completed, "genuine _clock_service_create completed");
    }

    // Advance startup_entry_cur past the already-started STARTUP_SUB_THREAD_CALL (14) entry if still pointing at sub=14
    if (cur_ptr_va != 0) {
        const std::uint64_t cur = mem.read_u64(cur_ptr_va);
        if (cur >= 0x1000ULL && cur + 24ULL <= cfg.ram_size_bytes && mem.read_u32(cur) == 14u) {
            mem.write_u64(cur_ptr_va, cur + 24ULL);
        }
    }

    if (kinit_upto_va != 0) {
        cpu.write_register(0, 15ULL); // STARTUP_SUB_SYSCTL
        const auto r_sys = call0(kinit_upto_va, 2000000u);
        std::cout << "C295_SYSCTL completed=" << r_sys.completed << " pc=0x" << std::hex << r_sys.final_pc
                  << " elr=0x" << cpu.get_elr_el1() << " esr=0x" << cpu.get_esr_el1()
                  << " far=0x" << cpu.get_far_el1() << std::dec << " steps=" << r_sys.steps_executed << "\n";
        check(r_sys.completed, "kernel_startup_initialize_upto(STARTUP_SUB_SYSCTL=15) completed");

        cpu.write_register(0, 16ULL); // STARTUP_SUB_EARLY_BOOT
        const auto r_eb = call0(kinit_upto_va, 2000000u);
        std::string eb_sym = "<unknown>";
        std::uint64_t eb_va = 0;
        for (const auto& sym : link.resolved_symbols) {
            if (sym.resolved_va <= r_eb.final_pc && sym.resolved_va > eb_va) {
                eb_va = sym.resolved_va;
                eb_sym = sym.name;
            }
        }
        std::cout << "C295_EARLY_BOOT completed=" << r_eb.completed << " pc=0x" << std::hex << r_eb.final_pc
                  << " (" << eb_sym << "+0x" << (r_eb.final_pc - eb_va) << ")"
                  << " elr=0x" << cpu.get_elr_el1() << " esr=0x" << cpu.get_esr_el1()
                  << " far=0x" << cpu.get_far_el1() << std::dec << " steps=" << r_eb.steps_executed << "\n";
        check(r_eb.completed || r_eb.final_pc != kPanicStubVa,
              "kernel_startup_initialize_upto(STARTUP_SUB_EARLY_BOOT=16) entered without panic");
    }
    const std::uint32_t phase_after = phase_va ? mem.read_u32(phase_va) : 0u;
    check(phase_after >= 15u, "_startup_phase advanced to >= 15 (STARTUP_SUB_SYSCTL / EARLY_BOOT)");
}

} // namespace

int main() {
    test_c295_continuous_bootstrap();
    test_c295_clock_service_and_sysctl_startup();
    std::cout << "[stage295_machine_clock_and_continuous_bootstrap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
