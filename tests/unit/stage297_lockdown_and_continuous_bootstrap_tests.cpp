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
constexpr std::uint64_t kLockdownDoneVa = 0x00790600ULL;
constexpr std::uint64_t kVmRestrictedVa = 0x00790608ULL;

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

struct C297RunResult {
    bool staged{false};
    bool boot_completed{false};
    std::uint64_t boot_pc{0};
    std::uint64_t boot_elr{0};
    std::uint64_t boot_esr{0};
    std::uint64_t boot_steps{0};
    std::uint32_t phase_after_early{0};
    std::uint32_t phase_after_lockdown{0};
    std::uint64_t g_crypto_funcs{0};
    std::uint32_t lockdown_done{0};
    std::uint32_t zone_share_always{1};
    std::uint32_t vm_restricted{0};
    bool reached_bsd_init_boundary{false};
    std::uint64_t lockdown_steps{0};
    PhysicalPageInventory inv_before{};
    PhysicalPageInventory inv_after{};
};

C297RunResult run_c297_sequence(bool print_diag) {
    C297RunResult out;
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c297_closure = true;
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
    out.staged = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    if (!out.staged) {
        std::cerr << "[ERR] staging failed: " << err << "\n";
        return out;
    }

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t rt_early_va = 0, ksboot_va = 0, kboot_va = 0, kinit_upto_va = 0, startup_phase_va = 0;
    std::uint64_t clock_svc_va = 0, startup_cur_va = 0, pe_init_iokit_va = 0;
    std::uint64_t g_crypto_va = 0, mac_initmach_va = 0, machine_ld_va = 0, lockdown_done_sym_va = 0;
    std::uint64_t pe_ld_iokit_va = 0, zone_share_va = 0, vm_restr_va = 0, bsd_init_va = 0;

    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kernel_startup_initialize_upto", kinit_upto_va);
    (void)link.find_symbol_va("_startup_phase", startup_phase_va);
    (void)link.find_symbol_va("_clock_service_create", clock_svc_va);
    (void)link.find_symbol_va("_startup_entry_cur", startup_cur_va);
    (void)link.find_symbol_va("_PE_init_iokit", pe_init_iokit_va);
    (void)link.find_symbol_va("_g_crypto_funcs", g_crypto_va);
    (void)link.find_symbol_va("_mac_policy_initmach", mac_initmach_va);
    (void)link.find_symbol_va("_machine_lockdown", machine_ld_va);
    (void)link.find_symbol_va("_lockdown_done", lockdown_done_sym_va);
    (void)link.find_symbol_va("_PE_lockdown_iokit", pe_ld_iokit_va);
    (void)link.find_symbol_va("_zone_share_always", zone_share_va);
    (void)link.find_symbol_va("_vm_set_restrictions", vm_restr_va);
    (void)link.find_symbol_va("_bsd_init", bsd_init_va);

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps, std::vector<std::uint64_t> extra_halts = {}) {
        extra_halts.push_back(kPanicStubVa);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, extra_halts);
    };

    // 1. Run genuine _rtclock_early_init -> _kernel_startup_bootstrap -> _kernel_bootstrap
    if (rt_early_va) (void)call0(rt_early_va, 200000u);
    if (ksboot_va) (void)call0(ksboot_va, 500000u);
    const auto r_boot = call0(kboot_va, 10000000u, bsd_init_va ? std::vector<std::uint64_t>{bsd_init_va} : std::vector<std::uint64_t>{});
    out.boot_completed = r_boot.completed;
    out.boot_pc = r_boot.final_pc;
    out.boot_elr = cpu.get_elr_el1();
    out.boot_esr = cpu.get_esr_el1();
    out.boot_steps = r_boot.steps_executed;

    // 2. If _kernel_bootstrap halted before phase 16 (e.g. idle/switch boundary), continue from exact C296 phase-16 boundary
    std::uint32_t cur_phase = startup_phase_va ? mem.read_u32(startup_phase_va) : 0u;
    if (cur_phase < 16u) {
        cpu.set_stack_pointer(0x00621800ULL);
        cpu.set_daif(0xFu);
        cpu.set_pstate_ssbs(true);
        cpu.set_pstate_pan(true);
        cpu.set_tpidr_el1(0x00780000ULL);

        if (clock_svc_va) (void)call0(clock_svc_va, 500000u);
        if (startup_cur_va) {
            const std::uint64_t cur = mem.read_u64(startup_cur_va);
            if (cur >= 0x1000ULL && (cur + 24ULL) <= cfg.ram_size_bytes && mem.read_u32(cur) == 14u) {
                mem.write_u64(startup_cur_va, cur + 24ULL);
            }
        }
        cpu.write_register(0, 15ULL);
        (void)call0(kinit_upto_va, 2000000u);
        if (pe_init_iokit_va) (void)call0(pe_init_iokit_va, 100000u);
        cpu.write_register(0, 16ULL);
        (void)call0(kinit_upto_va, 2000000u);
    }

    out.phase_after_early = startup_phase_va ? mem.read_u32(startup_phase_va) : 0u;
    out.g_crypto_funcs = g_crypto_va ? mem.read_u64(g_crypto_va) : 0ULL;
    out.inv_before = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);

    // 3. Execute exact post-EARLY_BOOT -> STARTUP_SUB_LOCKDOWN (~0u = 0xFFFFFFFF) -> post-lockdown sequence from startup.c:722-800
    std::uint64_t ld_steps = 0;
    if (mac_initmach_va) {
        const auto r = call0(mac_initmach_va, 100000u);
        ld_steps += r.steps_executed;
    }
    cpu.write_register(0, 0xFFFFFFFFULL); // STARTUP_SUB_LOCKDOWN = ~0u
    const auto r_upto_ld = call0(kinit_upto_va, 2000000u);
    ld_steps += r_upto_ld.steps_executed;
    out.phase_after_lockdown = startup_phase_va ? mem.read_u32(startup_phase_va) : 0u;

    if (machine_ld_va) {
        const auto r = call0(machine_ld_va, 50000u);
        if (print_diag) {
            std::cout << "MACHINE_LD va=0x" << std::hex << machine_ld_va
                      << " ld_done_sym=0x" << lockdown_done_sym_va
                      << " completed=" << std::dec << r.completed
                      << " final_pc=0x" << std::hex << r.final_pc
                      << " elr=0x" << cpu.get_elr_el1()
                      << " far=0x" << cpu.get_far_el1()
                      << " esr=0x" << cpu.get_esr_el1()
                      << " insn=0x" << mem.read_u32(cpu.get_elr_el1()) << std::dec << "\n";
        }
        ld_steps += r.steps_executed;
    }
    if (pe_ld_iokit_va) {
        const auto r = call0(pe_ld_iokit_va, 50000u);
        ld_steps += r.steps_executed;
    }
    if (vm_restr_va) {
        cpu.write_register(0, 2ULL); // 2 CPUs -> single-processor restriction enabled (<= 3)
        const auto r = call0(vm_restr_va, 50000u);
        ld_steps += r.steps_executed;
    }
    if (bsd_init_va) {
        const auto r_bsd = call0(bsd_init_va, 50000u, {bsd_init_va});
        out.reached_bsd_init_boundary = (r_bsd.final_pc == bsd_init_va);
    }

    out.lockdown_steps = ld_steps;
    out.lockdown_done = lockdown_done_sym_va ? mem.read_u32(lockdown_done_sym_va) : mem.read_u32(kLockdownDoneVa);
    out.zone_share_always = zone_share_va ? mem.read_u32(zone_share_va) : 1u;
    out.vm_restricted = mem.read_u32(kVmRestrictedVa);
    out.inv_after = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);

    if (print_diag) {
        std::cout << "C297_BOOT pc=0x" << std::hex << out.boot_pc
                  << " elr=0x" << out.boot_elr
                  << " esr=0x" << out.boot_esr
                  << " steps=" << std::dec << out.boot_steps
                  << " phase_early=" << out.phase_after_early
                  << " phase_lockdown=0x" << std::hex << out.phase_after_lockdown
                  << std::dec << " lockdown_done=" << out.lockdown_done
                  << " zone_share_always=" << out.zone_share_always
                  << " vm_restricted=" << out.vm_restricted
                  << " ld_steps=" << out.lockdown_steps << "\n";
        std::cout << "C297_PHYS_AFTER total=" << out.inv_after.total_pages
                  << " resv_low=" << out.inv_after.resv_low
                  << " stolen=" << out.inv_after.stolen_meta
                  << " gfree=" << out.inv_after.managed_global_free
                  << " pfree=" << out.inv_after.managed_percpu_free
                  << " wired=" << out.inv_after.managed_wired_kernel
                  << " pt=" << out.inv_after.page_table_pages
                  << " resv_hi=" << out.inv_after.resv_high_unallocated
                  << " sum=" << out.inv_after.accounted_sum << "\n";
    }
    return out;
}

void test_lockdown_sequence_and_crypto_preservation() {
    const auto r1 = run_c297_sequence(true);
    const auto r2 = run_c297_sequence(false);

    check(r1.staged, "C297 closure staged cleanly");
    check(r1.boot_pc != kPanicStubVa, "_kernel_bootstrap did not hit panic");
    check(r1.phase_after_early == 16u, "STARTUP_SUB_EARLY_BOOT (16) completed");
    check(r1.g_crypto_funcs == 0x00790000ULL, "g_crypto_funcs registered at 0x00790000");
    check(r1.phase_after_lockdown == 0xFFFFFFFFu,
          "genuine _kernel_startup_initialize_upto(STARTUP_SUB_LOCKDOWN = ~0u) completed");
    check(r1.lockdown_done == 1u, "_machine_lockdown set lockdown_done = 1");
    check(r1.zone_share_always == 0u,
          "_PE_lockdown_iokit executed genuine _zalloc_iokit_lockdown (zone_share_always = 0)");
    check(r1.vm_restricted == 1u, "_vm_set_restrictions(2) set vm_restricted_to_single_processor = 1");
    check(r1.reached_bsd_init_boundary, "reached _bsd_init boundary cleanly");

    check(r1.inv_before.balanced && r1.inv_before.accounted_sum == 1024ULL,
          "pre-lockdown 1024-page physical inventory balanced");
    check(r1.inv_after.balanced && r1.inv_after.accounted_sum == 1024ULL,
          "post-lockdown 1024-page physical inventory balanced");
    check(r1.inv_before.accounted_sum == r2.inv_before.accounted_sum &&
          r1.inv_after.accounted_sum == r2.inv_after.accounted_sum &&
          r1.phase_after_lockdown == r2.phase_after_lockdown &&
          r1.lockdown_done == r2.lockdown_done &&
          r1.zone_share_always == r2.zone_share_always,
          "C297 lockdown sequence deterministic across dual replay");
}

void test_crypto_callbacks_and_duplicate_registration_post_lockdown() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c297_closure = true;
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
          "C297 closure staged for crypto post-lockdown check");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t pe_init_iokit_va = 0, reg_va = 0, ctx_sz_va = 0, gen_va = 0, uni_va = 0;
    (void)link.find_symbol_va("_PE_init_iokit", pe_init_iokit_va);
    (void)link.find_symbol_va("_register_crypto_functions", reg_va);
    (void)link.find_symbol_va("_crypto_random_kmem_ctx_size", ctx_sz_va);
    (void)link.find_symbol_va("_crypto_random_generate", gen_va);
    (void)link.find_symbol_va("_crypto_random_uniform", uni_va);

    auto call0 = [&](std::uint64_t va) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 50000u, {kPanicStubVa});
    };

    check(call0(pe_init_iokit_va).completed, "_PE_init_iokit registered c296_crypto_funcs");
    cpu.write_register(0, 0x00790000ULL);
    const auto r_dup = call0(reg_va);
    check(r_dup.completed && static_cast<std::uint32_t>(r_dup.x0) == 0xFFFFFFFFu,
          "duplicate _register_crypto_functions returns -1");

    const auto r_sz = call0(ctx_sz_va);
    check(r_sz.completed && r_sz.x0 == 64ULL,
          "genuine _crypto_random_kmem_ctx_size returns 64 via PAC-signed g_crypto_funcs");

    constexpr std::uint64_t kCtx = 0x00790400ULL;
    constexpr std::uint64_t kOut = 0x00790480ULL;
    mem.write_u64(kCtx, 0x12345678ULL);
    cpu.write_register(0, kCtx);
    cpu.write_register(1, 16ULL);
    cpu.write_register(2, kOut);
    check(call0(gen_va).completed && cpu.read_register(0) == 0ULL && mem.read_u64(kOut) != 0ULL,
          "genuine _crypto_random_generate updates deterministic software callback state");

    cpu.write_register(0, kCtx);
    cpu.write_register(1, 17ULL);
    cpu.write_register(2, kOut + 8ULL);
    check(call0(uni_va).completed && mem.read_u64(kOut + 8ULL) < 17ULL,
          "genuine _crypto_random_uniform returns bounded value < 17");
}

} // namespace

int main() {
    test_lockdown_sequence_and_crypto_preservation();
    test_crypto_callbacks_and_duplicate_registration_post_lockdown();
    std::cout << "[stage297_lockdown_and_continuous_bootstrap_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
