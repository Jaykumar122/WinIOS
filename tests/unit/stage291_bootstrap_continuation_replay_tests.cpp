#include <cstdint>
#include <iostream>
#include <string>

#include "cpu/cpu.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::loader;

constexpr std::uint64_t kPanicStubVa = 0x00780100ULL;
constexpr std::uint64_t kL2TableVa   = 0x007E0000ULL;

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

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

struct ColdBootTrace {
    bool staged{false};
    XnuStepExecutionReport report;
    std::uint32_t startup_phase{0};
    std::uint32_t mac_numloaded{0};
    std::uint32_t mac_max{0};
    std::uint64_t mac_entries{0};
    std::uint64_t kernel_map{0};
    std::uint32_t free_pages{0};
    std::uint32_t wire_pages{0};
    std::uint64_t tpidr_el1{0};
    std::uint64_t tpidr_el0{0};
    std::uint64_t tpidrro_el0{0};
    std::uint64_t sp{0};
    std::uint64_t spsr_el1{0};
    std::uint64_t elr_el1{0};
    std::uint64_t far_el1{0};
    std::uint64_t fpcr{0};
    bool pan{false};
    bool ssbs{false};
};

ColdBootTrace run_cold_boot_kernel_bootstrap(const XnuRunnerConfig& cfg) {
    ColdBootTrace t;
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    t.staged = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    if (!t.staged) {
        return t;
    }

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu, mem);

    std::uint64_t kboot_va = 0, phase_va = 0, mac_list_va = 0, kmap_va = 0, free_va = 0, wire_va = 0;
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_mac_policy_list", mac_list_va);
    (void)link.find_symbol_va("_kernel_map", kmap_va);
    (void)link.find_symbol_va("_vm_page_free_count", free_va);
    (void)link.find_symbol_va("_vm_page_wire_count", wire_va);

    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    t.report = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});

    t.startup_phase = (phase_va != 0) ? mem.read_u32(phase_va) : 0u;
    t.mac_numloaded = (mac_list_va != 0) ? mem.read_u32(mac_list_va + 0x00ULL) : 0xFFFFFFFFu;
    t.mac_max       = (mac_list_va != 0) ? mem.read_u32(mac_list_va + 0x04ULL) : 0u;
    t.mac_entries   = (mac_list_va != 0) ? mem.read_u64(mac_list_va + 0x18ULL) : 0ULL;
    t.kernel_map    = (kmap_va != 0) ? mem.read_u64(kmap_va) : 0ULL;
    t.free_pages    = (free_va != 0) ? mem.read_u32(free_va) : 0u;
    t.wire_pages    = (wire_va != 0) ? mem.read_u32(wire_va) : 0u;
    t.tpidr_el1     = cpu.get_tpidr_el1();
    t.tpidr_el0     = cpu.get_tpidr_el0();
    t.tpidrro_el0   = cpu.get_tpidrro_el0();
    t.sp            = cpu.get_stack_pointer();
    t.spsr_el1      = cpu.get_spsr_el1();
    t.elr_el1       = cpu.get_elr_el1();
    t.far_el1       = cpu.get_far_el1();
    t.fpcr          = cpu.get_fpcr();
    t.pan           = cpu.get_pstate_pan();
    t.ssbs          = cpu.get_pstate_ssbs();
    return t;
}

void test_bootstrap_continuation_and_deterministic_replay() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c291_closure = true;
    cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });

    const ColdBootTrace run1 = run_cold_boot_kernel_bootstrap(cfg);
    const ColdBootTrace run2 = run_cold_boot_kernel_bootstrap(cfg);

    check(run1.staged && run2.staged, "GateD/E: both cold-boot C291 stagings succeeded");
    check(run1.startup_phase >= 12u && run1.free_pages == 126u,
          "GateD: _kernel_bootstrap crossed _mac_policy_init into STARTUP_SUB_MACH_IPC (waitq_bootstrap allocated 128 pages)");
    check(run1.mac_max == 8u && run1.mac_numloaded == 0u && run1.mac_entries != 0ULL,
          "GateA/D: _mac_policy_init initialized mac_policy_list during cold _kernel_bootstrap");
    check(run1.kernel_map != 0ULL && run1.kernel_map != 0x00782400ULL,
          "GateD: kernel_map initialized during cold _kernel_bootstrap");
    check(run1.free_pages <= 254u && run1.wire_pages >= 770u,
          "GateD: 16 MiB physical memory accounting invariant preserved");
    check(run1.report.hit_trapped_exception && run1.report.esr_el1 == 0x96000004u,
          "GateD: exact next architectural boundary reached (_kmem_locate_space TTBR1 kmem_meta DFSC=0x04)");

    // ARM64e state integrity checks
    check(run1.tpidr_el1 == 0x00780000ULL, "ARM64e: TPIDR_EL1 preserved");
    check(run1.tpidr_el0 == 0ULL && run1.tpidrro_el0 == 0ULL, "ARM64e: TPIDR_EL0/TPIDRRO_EL0 clean");
    check(run1.sp != 0ULL && (run1.sp & 0xFULL) == 0ULL, "ARM64e: SP 16-byte aligned");
    check((run1.spsr_el1 & 0xFu) == 0x5u && (run1.spsr_el1 & (1ULL << 22u)) == 0ULL,
          "ARM64e: SPSR_EL1 EL1h mode and pre-exception PAN=0 preserved across exception entry");
    check(run1.elr_el1 != 0ULL && run1.far_el1 == 0xFFFFFFFFFFFFFFECULL,
          "ARM64e: ELR_EL1 and FAR_EL1 accurately latched at _kmem_locate_space boundary");

    // Gate E: Deterministic cold-boot replay
    check(run1.report.final_pc == run2.report.final_pc, "GateE: deterministic final_pc across two cold boots");
    check(run1.report.steps_executed == run2.report.steps_executed, "GateE: deterministic step count across two cold boots");
    check(run1.startup_phase == run2.startup_phase, "GateE: deterministic startup_phase across two cold boots");
    check(run1.mac_entries == run2.mac_entries && run1.kernel_map == run2.kernel_map,
          "GateE: deterministic MAC & kernel_map addresses across two cold boots");
    check(run1.free_pages == run2.free_pages && run1.wire_pages == run2.wire_pages,
          "GateE: deterministic physical page counters across two cold boots");
    check(run1.elr_el1 == run2.elr_el1 && run1.far_el1 == run2.far_el1 && run1.spsr_el1 == run2.spsr_el1,
          "GateE: deterministic exception syndrome/ELR/FAR/SPSR across two cold boots");
    check(run1.fpcr == run2.fpcr && run1.sp == run2.sp,
          "GateE: deterministic FPCR and SP across two cold boots");

    std::cout << "{\"phase\":\"KERNEL_BOOTSTRAP_C291_TRACE\",\"pc\":\"0x" << std::hex << run1.report.final_pc
              << "\",\"sp\":\"0x" << run1.sp << std::dec << "\",\"steps\":" << run1.report.steps_executed
              << ",\"startup_phase\":" << run1.startup_phase << ",\"free_pages\":" << run1.free_pages
              << ",\"wire_pages\":" << run1.wire_pages << "}\n";
}

} // namespace

int main() {
    test_bootstrap_continuation_and_deterministic_replay();
    std::cout << "[stage291_bootstrap_continuation_replay_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
