#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::loader;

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

void test_c296_kmem_crypto_and_early_boot() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB (1,024 16-KiB pages)
    cfg.use_genuine_c296_closure = true;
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
    check(staged, "C296 closure staged");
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

    std::uint64_t rt_early_va = 0, ksboot_va = 0, kboot_va = 0, kinit_upto_va = 0;
    std::uint64_t clk_svc_va = 0, pe_iokit_va = 0, g_crypto_va = 0, phase_va = 0, cur_ptr_va = 0;
    std::uint64_t kmem_crypto_va = 0, cry_ctx_sz_va = 0, cry_uni_va = 0, cry_gen_va = 0;
    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kernel_startup_initialize_upto", kinit_upto_va);
    (void)link.find_symbol_va("_clock_service_create", clk_svc_va);
    (void)link.find_symbol_va("_PE_init_iokit", pe_iokit_va);
    (void)link.find_symbol_va("_g_crypto_funcs", g_crypto_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_startup_entry_cur", cur_ptr_va);
    (void)link.find_symbol_va("_kmem_crypto_init", kmem_crypto_va);
    (void)link.find_symbol_va("_crypto_random_kmem_ctx_size", cry_ctx_sz_va);
    (void)link.find_symbol_va("_crypto_random_uniform", cry_uni_va);
    (void)link.find_symbol_va("_crypto_random_generate", cry_gen_va);

    check(g_crypto_va != 0 && kmem_crypto_va != 0 && cry_ctx_sz_va != 0 && cry_uni_va != 0 && cry_gen_va != 0,
          "genuine kmem_crypto & corecrypto_rand symbols resolved");

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };

    check(call0(rt_early_va, 200000u).completed, "rtclock_early_init completed");
    check(call0(ksboot_va, 500000u).completed, "kernel_startup_bootstrap completed");
    const auto r_boot = call0(kboot_va, 10000000u);
    check(r_boot.final_pc != kPanicStubVa, "continuous _kernel_bootstrap did not hit _panic");

    // Continue kernel_bootstrap_thread() with clean EL1h stack/CPU state (preserve dynamic TTBR1 page tables!)
    cpu.set_stack_pointer(0x00621800ULL);
    cpu.set_daif(0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);

    check(clk_svc_va != 0 && call0(clk_svc_va, 500000u).completed, "genuine _clock_service_create completed");
    if (cur_ptr_va != 0) {
        const std::uint64_t cur = mem.read_u64(cur_ptr_va);
        if (cur >= 0x1000ULL && cur + 24ULL <= cfg.ram_size_bytes && mem.read_u32(cur) == 14u) {
            mem.write_u64(cur_ptr_va, cur + 24ULL);
        }
    }

    cpu.write_register(0, 15ULL); // STARTUP_SUB_SYSCTL
    check(call0(kinit_upto_va, 2000000u).completed, "STARTUP_SUB_SYSCTL (15) completed");

    check(pe_iokit_va != 0 && call0(pe_iokit_va, 100000u).completed,
          "PE_init_iokit -> genuine _register_crypto_functions completed");
    const std::uint64_t g_crypto_val = g_crypto_va ? (mem.read_u64(g_crypto_va) & 0x0000FFFFFFFFFFFFULL) : 0ULL;
    check(g_crypto_val == 0x00790000ULL, "_g_crypto_funcs registered at 0x00790000");

    // Genuine _crypto_random_kmem_ctx_size() through libkern_crypto_corecrypto_rand.o
    const auto r_csz = call0(cry_ctx_sz_va, 50000u);
    if (!r_csz.completed) {
        std::cout << "CSZ_INSNS:" << std::hex;
        for (std::uint64_t o = 0; o < 24; o += 4) std::cout << " " << mem.read_u32(cry_ctx_sz_va + o);
        std::cout << " slot150=0x" << mem.read_u64(0x00785C00ULL + 0x150ULL)
                  << " g_crypto=0x" << mem.read_u64(g_crypto_va)
                  << " elr=0x" << cpu.get_elr_el1() << " esr=0x" << cpu.get_esr_el1() << " far=0x" << cpu.get_far_el1() << std::dec << "\n";
    }
    check(r_csz.completed && cpu.read_register(0) == 64ULL,
          "genuine _crypto_random_kmem_ctx_size() returned 64");

    // Gate A & B: Execute STARTUP_SUB_EARLY_BOOT (16) -> genuine _kmem_crypto_init()
    cpu.write_register(0, 16ULL); // STARTUP_SUB_EARLY_BOOT
    const auto r_eb = call0(kinit_upto_va, 2000000u);
    std::string eb_sym = "<unknown>";
    std::uint64_t eb_va = 0;
    for (const auto& sym : link.resolved_symbols) {
        if (sym.resolved_va <= cpu.get_elr_el1() && sym.resolved_va > eb_va) {
            eb_va = sym.resolved_va;
            eb_sym = sym.name;
        }
    }
    std::uint64_t zi_va = 0, za_va = 0;
    (void)link.find_symbol_va("_zone_info", zi_va);
    (void)link.find_symbol_va("_zone_array", za_va);
    std::cout << "C296_EARLY_BOOT completed=" << r_eb.completed
              << " pc=0x" << std::hex << r_eb.final_pc
              << " elr=0x" << cpu.get_elr_el1() << " (" << eb_sym << "+0x" << (cpu.get_elr_el1() - eb_va) << ")"
              << " insn=0x" << mem.read_u32(cpu.get_elr_el1())
              << " X8=0x" << cpu.read_register(8)
              << " zi_meta=0x" << (zi_va ? mem.read_u64(zi_va + 8ULL) : 0ULL)
              << " esr=0x" << cpu.get_esr_el1()
              << " far=0x" << cpu.get_far_el1()
              << " phase=" << std::dec << (phase_va ? mem.read_u32(phase_va) : 0u)
              << " steps=" << r_eb.steps_executed << "\n";
    check(r_eb.completed, "STARTUP_SUB_EARLY_BOOT (16) / genuine _kmem_crypto_init completed");
    const std::uint32_t phase_after = phase_va ? mem.read_u32(phase_va) : 0u;
    check(phase_after >= 16u, "_startup_phase >= 16 (STARTUP_SUB_EARLY_BOOT)");

    // Verify genuine crypto_random_generate & crypto_random_uniform on an initialized ctx
    constexpr std::uint64_t kTestCtxVa = 0x00790400ULL;
    constexpr std::uint64_t kOutBufVa  = 0x00790460ULL;
    constexpr std::uint64_t kOutUniVa  = 0x00790480ULL;
    mem.write_u64(kTestCtxVa, 0x12345678ULL);
    cpu.write_register(0, kTestCtxVa);
    cpu.write_register(1, 16ULL);
    cpu.write_register(2, kOutBufVa);
    check(call0(cry_gen_va, 50000u).completed && cpu.read_register(0) == 0ULL,
          "genuine _crypto_random_generate() succeeded");
    check(mem.read_u64(kOutBufVa) != 0ULL, "_crypto_random_generate() produced non-zero bytes");

    cpu.write_register(0, kTestCtxVa);
    cpu.write_register(1, 100ULL);
    cpu.write_register(2, kOutUniVa);
    check(call0(cry_uni_va, 50000u).completed && cpu.read_register(0) == 0ULL,
          "genuine _crypto_random_uniform() succeeded");
    check(mem.read_u64(kOutUniVa) < 100ULL, "_crypto_random_uniform(100) in range [0, 100)");

    // Mutually exclusive 1,024-page physical ownership inventory (before/after check)
    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    std::cout << "C296_PHYS total=" << inv.total_pages
              << " resv_low=" << inv.resv_low
              << " stolen=" << inv.stolen_meta
              << " gfree=" << inv.managed_global_free
              << " pfree=" << inv.managed_percpu_free
              << " wired=" << inv.managed_wired_kernel
              << " pt=" << inv.page_table_pages
              << " resv_hi=" << inv.resv_high_unallocated
              << " sum=" << inv.accounted_sum << "\n";
    check(inv.total_pages == 1024ULL && inv.accounted_sum == 1024ULL && inv.balanced,
          "1,024-page physical ownership sum == 1024");

    // Verify double-registration rejection in genuine _register_crypto_functions
    std::uint64_t reg_va = 0;
    (void)link.find_symbol_va("_register_crypto_functions", reg_va);
    if (reg_va != 0) {
        cpu.write_register(0, 0x00790000ULL);
        check(call0(reg_va, 50000u).completed && static_cast<std::int32_t>(cpu.read_register(0)) == -1,
              "genuine _register_crypto_functions rejects duplicate registration (-1)");
    }

    // Subsequent STARTUP_SUB_LOCKDOWN (17) probe
    if (kinit_upto_va != 0) {
        cpu.write_register(0, 17ULL); // STARTUP_SUB_LOCKDOWN
        const auto r_ld = call0(kinit_upto_va, 500000u);
        check(r_ld.completed || r_ld.final_pc != kPanicStubVa,
              "STARTUP_SUB_LOCKDOWN (17) probed without panic");
    }

    // Tampered g_crypto_funcs pointer triggers ARM64e PAC trap (EC=0x1C)
    const std::uint64_t saved_fn = mem.read_u64(0x00790000ULL + 0x150ULL);
    mem.write_u64(0x00790000ULL + 0x150ULL, saved_fn ^ 0x0001000000000000ULL);
    const auto r_tamper = call0(cry_ctx_sz_va, 50000u);
    check(!r_tamper.completed && r_tamper.hit_trapped_exception &&
          ((cpu.get_esr_el1() >> 26u) & 0x3Fu) == 0x1Cu,
          "tampered g_crypto_funcs->random_kmem_ctx_size_fn traps with EC=0x1C (FPAC)");
    mem.write_u64(0x00790000ULL + 0x150ULL, saved_fn);

    // Dual-run determinism of STARTUP_SUB_EARLY_BOOT (_kmem_crypto_init)
    Memory mem_b(cfg.ram_size_bytes);
    MachOMultiObjectLinkResult link_b;
    std::string err_b;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link_b, mem_b, err_b),
          "C296 second-run closure staged");
    CPU cpu_b;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu_b, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu_b.set_pstate_ssbs(true);
    cpu_b.set_pstate_pan(true);
    cpu_b.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu_b, mem_b, 16u, true);
    auto call_b = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu_b.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu_b, mem_b, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };
    (void)call_b(rt_early_va, 200000u);
    (void)call_b(ksboot_va, 500000u);
    (void)call_b(kboot_va, 10000000u);
    cpu_b.set_stack_pointer(0x00621800ULL);
    cpu_b.set_daif(0xFu);
    cpu_b.set_pstate_ssbs(true);
    cpu_b.set_pstate_pan(true);
    cpu_b.set_tpidr_el1(0x00780000ULL);
    (void)call_b(clk_svc_va, 500000u);
    if (cur_ptr_va != 0) {
        const std::uint64_t cur_b = mem_b.read_u64(cur_ptr_va);
        if (cur_b >= 0x1000ULL && cur_b + 24ULL <= cfg.ram_size_bytes && mem_b.read_u32(cur_b) == 14u) {
            mem_b.write_u64(cur_ptr_va, cur_b + 24ULL);
        }
    }
    cpu_b.write_register(0, 15ULL);
    (void)call_b(kinit_upto_va, 2000000u);
    (void)call_b(pe_iokit_va, 100000u);
    cpu_b.write_register(0, 16ULL);
    const auto r_eb_b = call_b(kinit_upto_va, 2000000u);
    check(r_eb_b.completed && r_eb_b.steps_executed == r_eb.steps_executed &&
          mem_b.read_u32(phase_va) == phase_after,
          "STARTUP_SUB_EARLY_BOOT (_kmem_crypto_init) deterministic across dual runs");
}

} // namespace

int main() {
    test_c296_kmem_crypto_and_early_boot();
    std::cout << "[stage296_kmem_crypto_and_continuous_bootstrap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
