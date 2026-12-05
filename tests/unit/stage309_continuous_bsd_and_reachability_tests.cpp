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

void test_continuous_bsd_with_kmem_ranges_and_suballoc() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c309_closure = true;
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
          "C300 closure staged cleanly");

    std::uint64_t bsd_init_va = 0, rt_early_va = 0, ksboot_va = 0, kboot_va = 0;
    std::uint64_t kinit_upto_va = 0, startup_phase_va = 0, clock_svc_va = 0, startup_cur_va = 0;
    std::uint64_t pe_init_iokit_va = 0, mac_initmach_va = 0, machine_ld_va = 0, lockdown_done_va = 0;
    std::uint64_t pe_ld_iokit_va = 0, zone_share_va = 0, vm_restr_va = 0, bsd_exec_setup_va = 0;
    std::uint64_t kmem_ranges_va = 0, bsd_pageable_map_va = 0;

    (void)link.find_symbol_va("_bsd_init", bsd_init_va);
    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kernel_startup_initialize_upto", kinit_upto_va);
    (void)link.find_symbol_va("_startup_phase", startup_phase_va);
    (void)link.find_symbol_va("_clock_service_create", clock_svc_va);
    (void)link.find_symbol_va("_startup_entry_cur", startup_cur_va);
    (void)link.find_symbol_va("_PE_init_iokit", pe_init_iokit_va);
    (void)link.find_symbol_va("_mac_policy_initmach", mac_initmach_va);
    (void)link.find_symbol_va("_machine_lockdown", machine_ld_va);
    (void)link.find_symbol_va("_lockdown_done", lockdown_done_va);
    (void)link.find_symbol_va("_PE_lockdown_iokit", pe_ld_iokit_va);
    (void)link.find_symbol_va("_zone_share_always", zone_share_va);
    (void)link.find_symbol_va("_vm_set_restrictions", vm_restr_va);
    (void)link.find_symbol_va("_bsd_exec_setup", bsd_exec_setup_va);
    (void)link.find_symbol_va("_kmem_ranges", kmem_ranges_va);
    (void)link.find_symbol_va("_bsd_pageable_map", bsd_pageable_map_va);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };

    if (rt_early_va) (void)call0(rt_early_va, 200000u);
    if (ksboot_va) (void)call0(ksboot_va, 500000u);
    (void)call0(kboot_va, 10000000u);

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

    if (mac_initmach_va) (void)call0(mac_initmach_va, 100000u);
    cpu.write_register(0, 0xFFFFFFFFULL);
    (void)call0(kinit_upto_va, 2000000u);
    if (machine_ld_va) (void)call0(machine_ld_va, 50000u);
    if (pe_ld_iokit_va) (void)call0(pe_ld_iokit_va, 50000u);
    if (vm_restr_va) {
        cpu.write_register(0, 2ULL);
        (void)call0(vm_restr_va, 50000u);
    }

    check((startup_phase_va ? mem.read_u32(startup_phase_va) : 0u) == 0xFFFFFFFFu,
          "STARTUP_SUB_LOCKDOWN (~0u) preserved");
    check((lockdown_done_va ? mem.read_u32(lockdown_done_va) : mem.read_u32(kLockdownDoneVa)) == 1u,
          "_lockdown_done == 1 preserved");
    check((zone_share_va ? mem.read_u32(zone_share_va) : 1u) == 0u,
          "_zone_share_always == 0 preserved");
    check(mem.read_u32(kVmRestrictedVa) == 1u,
          "vm_restricted_to_single_processor == 1 preserved");
    check(kmem_ranges_va != 0 && mem.read_u64(kmem_ranges_va + 16ULL) != 0ULL,
          "genuine _kmem_range_init populated _kmem_ranges[1]");

    if (bsd_exec_setup_va) {
        cpu.write_register(0, 1ULL);
        (void)call0(bsd_exec_setup_va, 50000u);
    }
    const auto r_bsd = call0(bsd_init_va, 500000u);
    std::cout << "C309_BSD_CONT pc=0x" << std::hex << r_bsd.final_pc
              << " lr=0x" << (cpu.read_register(30) & 0x0000FFFFFFFFFFFFULL)
              << " bsd_pageable_map=0x" << (bsd_pageable_map_va ? mem.read_u64(bsd_pageable_map_va) : 0ULL)
              << " steps=" << std::dec << r_bsd.steps_executed << "\n";
    check(r_bsd.steps_executed > 1000u, "genuine _bsd_init executed >1000 instructions");

    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    std::cout << "C309_PHYS_AFTER total=" << inv.total_pages
              << " resv_low=" << inv.resv_low
              << " stolen=" << inv.stolen_meta
              << " gfree=" << inv.managed_global_free
              << " pfree=" << inv.managed_percpu_free
              << " wired=" << inv.managed_wired_kernel
              << " pt=" << inv.page_table_pages
              << " resv_hi=" << inv.resv_high_unallocated
              << " sum=" << inv.accounted_sum << "\n";
    check(inv.balanced && inv.accounted_sum == 1024ULL,
          "post-_bsd_init 1024-page physical inventory balanced");
}

} // namespace

int main() {
    test_continuous_bsd_with_kmem_ranges_and_suballoc();
    std::cout << "[stage309_continuous_bsd_and_reachability_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
