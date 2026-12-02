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

struct ContinuousBootSnapshot {
    bool ksboot_completed = false;
    std::uint32_t startup_phase = 0;
    std::uint32_t current_sub = 0;
    std::uint64_t final_pc = 0;
    std::uint64_t elr_el1 = 0;
    std::uint64_t esr_el1 = 0;
    std::uint64_t steps_executed = 0;
    std::uint64_t zone15_self = 0;
    std::uint64_t zone16_self = 0;
    std::uint64_t zone40_self = 0;
    std::uint64_t zone47_self = 0;
    std::uint32_t zone16_elems_free = 0;
    std::uint64_t ipc_space_kernel = 0;
    std::uint64_t ipc_space_reply = 0;
    std::uint64_t ux_handler_port = 0;
    std::uint64_t accounted_pages = 0;
    bool inventory_balanced = false;
};

ContinuousBootSnapshot run_continuous_c293_once() {
    ContinuousBootSnapshot snap{};

    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c293_closure = true;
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
    check(staged, "C293 closure with zalloc/kalloc/btlog/zalloc_bounds/smr staged");
    if (!staged) {
        std::cerr << "Stage error: " << err << "\n";
        return snap;
    }

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u);

    std::uint64_t ksboot_va = 0, kboot_va = 0, phase_va = 0, zone_array_va = 0, cur_ptr_va = 0;
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_zone_array", zone_array_va);
    (void)link.find_symbol_va("_startup_entry_cur", cur_ptr_va);

    check(ksboot_va != 0ULL && kboot_va != 0ULL, "_kernel_startup_bootstrap and _kernel_bootstrap resolved");
    check(zone_array_va != 0ULL && phase_va != 0ULL, "_zone_array and _startup_phase resolved");

    // 1. Run genuine _kernel_startup_bootstrap()
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    snap.ksboot_completed = rep1.completed;
    check(rep1.completed, "_kernel_startup_bootstrap completes");

    // 2. Run continuous _kernel_bootstrap() on the SAME guest state
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000000u, {kPanicStubVa});

    snap.startup_phase = phase_va ? mem.read_u32(phase_va) : 0u;
    const std::uint64_t cur_va = cur_ptr_va ? mem.read_u64(cur_ptr_va) : 0ULL;
    snap.current_sub = (cur_va >= 0x1000ULL && cur_va + 4ULL <= cfg.ram_size_bytes) ? mem.read_u32(cur_va) : 0u;
    snap.final_pc = rep2.final_pc;
    snap.elr_el1 = cpu.get_elr_el1();
    snap.esr_el1 = cpu.get_esr_el1();
    snap.steps_executed = rep2.steps_executed;

    check(rep2.final_pc != kPanicStubVa, "continuous _kernel_bootstrap did not hit _panic");
    check(snap.startup_phase >= 13u, "continuous _kernel_bootstrap completed STARTUP_SUB_MACH_IPC (phase >= 13)");
    check(snap.current_sub == 14u, "continuous _kernel_bootstrap entered STARTUP_SUB_THREAD_CALL (sub=14)");

    // 3. Verify genuine zone_array population from _zone_init + _kalloc_init + STARTUP_SUB_PERCPU
    if (zone_array_va != 0ULL) {
        snap.zone15_self = mem.read_u64(zone_array_va + 15ULL * kSizeofZone + kZoneSelfOff);
        snap.zone16_self = mem.read_u64(zone_array_va + 16ULL * kSizeofZone + kZoneSelfOff);
        snap.zone40_self = mem.read_u64(zone_array_va + 40ULL * kSizeofZone + kZoneSelfOff);
        snap.zone47_self = mem.read_u64(zone_array_va + 47ULL * kSizeofZone + kZoneSelfOff);
        snap.zone16_elems_free = mem.read_u32(zone_array_va + 16ULL * kSizeofZone + kZoneElemsFreeOff);
        const std::uint64_t z16_pva_partial = mem.read_u32(zone_array_va + 16ULL * kSizeofZone + 156ULL);
        check(snap.zone15_self == zone_array_va + 15ULL * kSizeofZone, "zone[15] (vm_map) self-pointer initialized");
        check(snap.zone16_self == zone_array_va + 16ULL * kSizeofZone, "zone[16] (vm_map_entry) self-pointer initialized");
        check(snap.zone40_self == zone_array_va + 40ULL * kSizeofZone, "zone[40] (kalloc) self-pointer initialized");
        check(snap.zone47_self == zone_array_va + 47ULL * kSizeofZone, "zone[47] (kalloc) self-pointer initialized");
        check(snap.zone16_elems_free > 0u, "zone[16] has live free elements after _zone_init");
        check((z16_pva_partial & 0x80000000u) != 0u, "zone[16] early page relocated into TTBR1 negative PVA");
    }

    // 4. Verify Mach IPC startup artifacts from continuous STARTUP_SUB_MACH_IPC (13)
    std::uint64_t ipc_k_va = 0, ipc_r_va = 0, ux_port_va = 0, realhost_va = 0;
    (void)link.find_symbol_va("_ipc_space_kernel", ipc_k_va);
    (void)link.find_symbol_va("_ipc_space_reply", ipc_r_va);
    (void)link.find_symbol_va("_ux_handler_port", ux_port_va);
    (void)link.find_symbol_va("_realhost", realhost_va);
    snap.ipc_space_kernel = ipc_k_va ? mem.read_u64(ipc_k_va) : 0ULL;
    snap.ipc_space_reply = ipc_r_va ? mem.read_u64(ipc_r_va) : 0ULL;
    snap.ux_handler_port = ux_port_va ? mem.read_u64(ux_port_va) : 0ULL;
    check(snap.ipc_space_kernel != 0ULL, "continuous STARTUP_SUB_MACH_IPC initialized _ipc_space_kernel");
    check(snap.ipc_space_reply != 0ULL, "continuous STARTUP_SUB_MACH_IPC initialized _ipc_space_reply");
    check(snap.ux_handler_port != 0ULL, "continuous STARTUP_SUB_MACH_IPC initialized _ux_handler_port");
    check(realhost_va != 0ULL, "_realhost resolved");

    // 5. Verify 1,024-page physical ownership inventory
    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    snap.accounted_pages = inv.accounted_sum;
    snap.inventory_balanced = inv.balanced;
    if (!inv.balanced) {
        std::cout << "INV_DEBUG total=" << inv.total_pages
                  << " resv_low=" << inv.resv_low
                  << " stolen=" << inv.stolen_meta
                  << " gfree=" << inv.managed_global_free
                  << " pfree=" << inv.managed_percpu_free
                  << " mwired=" << inv.managed_wired_kernel
                  << " pt=" << inv.page_table_pages
                  << " rhigh_unalloc=" << inv.resv_high_unallocated
                  << " sum=" << inv.accounted_sum << "\n";
    }
    check(inv.total_pages == 1024ULL, "16 MiB guest RAM = 1,024 16-KiB pages");
    check(inv.balanced && inv.accounted_sum == 1024ULL, "1,024-page ownership inventory balanced");

    // 6. Verify ARM64e state integrity (on EL1 trap, pre-trap PSTATE is saved in SPSR_EL1)
    check(cpu.get_tpidr_el1() == 0x00780000ULL, "TPIDR_EL1 preserved");
    const std::uint64_t spsr = cpu.get_spsr_el1();
    check((spsr & (1ULL << 12u)) != 0ULL, "Pre-trap PSTATE.SSBS preserved in SPSR_EL1");
    check((spsr & (1ULL << 22u)) == 0ULL, "Pre-trap PSTATE.PAN preserved in SPSR_EL1");
    check((cpu.get_sctlr_el1() & 1ULL) != 0ULL, "SCTLR_EL1.M remains enabled");

    return snap;
}

void test_continuous_bootstrap_and_deterministic_replay() {
    const auto run1 = run_continuous_c293_once();
    const auto run2 = run_continuous_c293_once();

    check(run1.ksboot_completed && run2.ksboot_completed, "dual-run ksboot completed");
    check(run1.startup_phase == run2.startup_phase, "dual-run startup_phase deterministic");
    check(run1.current_sub == run2.current_sub, "dual-run current_sub deterministic");
    check(run1.final_pc == run2.final_pc, "dual-run final_pc deterministic");
    check(run1.elr_el1 == run2.elr_el1 && run1.esr_el1 == run2.esr_el1, "dual-run ELR/ESR deterministic");
    check(run1.steps_executed == run2.steps_executed, "dual-run steps_executed deterministic");
    check(run1.zone16_elems_free == run2.zone16_elems_free, "dual-run zone[16] free count deterministic");
    check(run1.ipc_space_kernel == run2.ipc_space_kernel, "dual-run ipc_space_kernel deterministic");
    check(run1.accounted_pages == run2.accounted_pages && run1.inventory_balanced, "dual-run 1024-page inventory deterministic");
}

} // namespace

int main() {
    test_continuous_bootstrap_and_deterministic_replay();
    std::cout << "[stage293_zone_and_continuous_bootstrap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
