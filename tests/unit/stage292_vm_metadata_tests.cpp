#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>

#include "cpu/cpu.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::loader;
using namespace winios::kernel::xnu_abi;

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

void test_c291_fault_repro_and_1024_page_reconciliation() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c291_closure = true;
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
    check(staged, "C291 closure staged for forensic capture");
    if (!staged) return;

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu, mem);

    std::uint64_t kboot_va = 0, locate_va = 0, hwm_va = 0;
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kmem_locate_space", locate_va);
    (void)link.find_symbol_va("_kmem_meta_hwm", hwm_va);

    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});

    check(rep.hit_trapped_exception && cpu.get_elr_el1() == locate_va + 0x168ULL,
          "C291 fault reproduced at _kmem_locate_space+0x168");
    check(cpu.get_esr_el1() == 0x96000004u && cpu.get_far_el1() == 0xFFFFFFFFFFFFFFECULL,
          "C291 fault ESR=0x96000004 FAR=0xFFFFFFFFFFFFFFEC");
    check(hwm_va != 0 && mem.read_u64(hwm_va) == 0ULL,
          "C291 root cause confirmed: kmem_meta_hwm[0] == NULL (startup_bootstrap skipped)");

    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    std::cout << "INV1 resv_low=" << inv.resv_low << " stolen=" << inv.stolen_meta
              << " gfree=" << inv.managed_global_free << " pcpu=" << inv.managed_percpu_free
              << " wired=" << inv.managed_wired_kernel << " pt=" << inv.page_table_pages
              << " high=" << inv.resv_high_unallocated << " sum=" << inv.accounted_sum << "\n";
    check(inv.total_pages == 1024ULL, "Total guest pages == 1024");
    check(inv.resv_low == 512ULL, "RESV_LOW == 512");
    check(inv.stolen_meta == 10ULL, "STOLEN_META == 10 (2 boot + 8 C291 hi-steal)");
    check(inv.managed_global_free == 126ULL, "MANAGED_GLOBAL_FREE == 126");
    check(inv.managed_percpu_free == 127ULL, "MANAGED_PERCPU_FREE == 127 (per-CPU magazine)");
    check(inv.managed_wired_kernel == 1ULL, "MANAGED_WIRED_KERNEL == 1 (254 - 126 - 127)");
    check(inv.resv_high_unallocated == 248ULL, "RESV_HIGH_UNALLOCATED == 248 (256 - 8 hi-steal)");
    check(inv.balanced && inv.accounted_sum == 1024ULL, "1024-page inventory balanced");
}

void test_c292_dynamic_ttbr1_pt_growth_and_cpu_access() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c292_closure = true;

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    const bool staged = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(staged, "C292 closure staged for dynamic PT growth test");
    if (!staged) return;

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u);

    std::uint64_t pmap_enter_va = 0, kernel_pmap_va = 0;
    check(link.find_symbol_va("_pmap_enter", pmap_enter_va), "_pmap_enter resolved");
    check(link.find_symbol_va("_kernel_pmap", kernel_pmap_va), "_kernel_pmap resolved");

    const std::uint64_t target_va = 0xFFFF800002004000ULL; // 48-bit TTBR1 high VA
    const std::uint64_t target_pn = 0x250ULL;               // PA 0x00940000
    cpu.write_register(0, mem.read_u64(kernel_pmap_va));
    cpu.write_register(1, target_va);
    cpu.write_register(2, target_pn);
    cpu.write_register(3, 3u); // VM_PROT_READ | VM_PROT_WRITE
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);

    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, pmap_enter_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 20000u);
    std::cout << "ENTER_REP completed=" << rep.completed << " pc=0x" << std::hex << rep.final_pc
              << " x0=0x" << rep.x0 << " esr=0x" << cpu.get_esr_el1() << " elr=0x" << cpu.get_elr_el1()
              << " far=0x" << cpu.get_far_el1() << std::dec << " reason=" << rep.halt_reason << "\n";
    check(rep.completed && rep.x0 == 0ULL, "Dynamic 48-bit TTBR1 _pmap_enter returns KERN_SUCCESS");

    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    std::cout << "INV2 pt=" << inv.page_table_pages << " high=" << inv.resv_high_unallocated
              << " sum=" << inv.accounted_sum << " next_pn=0x" << std::hex
              << mem.read_u64(kC292PtPoolStateVa) << std::dec << "\n";
    // 256 pages [0x200..0x300) are not yet populated by _vm_page_bootstrap in this isolated unit test;
    // verify the PT pool accounting directly: 2 PT pages allocated, 254 remaining in [0x300..0x400).
    check(inv.page_table_pages == 2ULL, "Dynamic PT allocator allocated 2 16-KiB tables (L2 + L3)");
    check(inv.resv_high_unallocated == 254ULL, "RESV_HIGH_UNALLOCATED decremented 256 -> 254");
    check((inv.page_table_pages + inv.resv_high_unallocated) == 256ULL, "High 4 MiB pool conserved (2 + 254 = 256)");

    // Actual guest CPU read/write through the dynamically grown 48-bit TTBR1 mapping
    mem.write_u64(target_pn << 14u, 0x1122334455667788ULL);
    const std::uint64_t code_pa = 0x00790000ULL;
    mem.write_u32(code_pa + 0x00ULL, 0xF9400020u); // LDR X0, [X1]
    mem.write_u32(code_pa + 0x04ULL, 0x91000400u); // ADD X0, X0, #1
    mem.write_u32(code_pa + 0x08ULL, 0xF9000020u); // STR X0, [X1]
    mem.write_u32(code_pa + 0x0CULL, 0xD65F03C0u); // RET
    cpu.write_register(1, target_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto cpu_rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, code_pa, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u);
    std::cout << "CPU_REP completed=" << cpu_rep.completed << " x0=0x" << std::hex << cpu_rep.x0
              << " esr=0x" << cpu.get_esr_el1() << " elr=0x" << cpu.get_elr_el1()
              << " far=0x" << cpu.get_far_el1() << std::dec << "\n";
    check(cpu_rep.completed && cpu_rep.x0 == 0x1122334455667789ULL,
          "Guest CPU LDR/ADD/STR via dynamically allocated 48-bit TTBR1 tables succeeds");
    check(mem.read_u64(target_pn << 14u) == 0x1122334455667789ULL,
          "Backing physical frame updated via 48-bit TTBR1");

    // Test PT pool exhaustion
    mem.write_u64(kC292PtPoolStateVa + 0x00ULL, kC292PtReserveEndPn);
    cpu.write_register(0, mem.read_u64(kernel_pmap_va));
    cpu.write_register(1, 0xFFFF800004004000ULL); // new L2 index -> needs new L3
    cpu.write_register(2, 0x251ULL);
    cpu.write_register(3, 3u);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto exh_rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, pmap_enter_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u);
    check(exh_rep.completed && exh_rep.x0 == 2ULL,
          "PT pool exhaustion returns KERN_RESOURCE_SHORTAGE (2)");
    check(mem.read_u64(kC292PtPoolStateVa + 0x18ULL) == 1ULL,
          "PT pool exhaustion failure counter incremented");
}

void test_c292_kernel_startup_and_bootstrap_continuation() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c292_closure = true;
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
    check(staged, "C292 closure staged for bootstrap continuation");
    if (!staged) return;

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u);

    std::uint64_t ksboot_va = 0, kboot_va = 0, phase_va = 0, hwm_va = 0;
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_kmem_meta_hwm", hwm_va);

    // Stage 1: Run genuine _kernel_startup_bootstrap() (sorts __init_entry_set, runs up to STARTUP_SUB_LOCKS)
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    std::cout << std::hex
              << "C292_STARTUP_BOOTSTRAP completed=" << rep1.completed
              << " pc=0x" << rep1.final_pc
              << " steps=" << std::dec << rep1.steps_executed
              << " phase=" << (phase_va ? mem.read_u32(phase_va) : 0u)
              << " esr=0x" << std::hex << cpu.get_esr_el1()
              << " elr=0x" << cpu.get_elr_el1()
              << " far=0x" << cpu.get_far_el1() << std::dec << "\n";

    // Stage 2: Run genuine _kernel_bootstrap()
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000000u, {kPanicStubVa});
    const std::uint64_t inspect_va = rep2.hit_trapped_exception ? cpu.get_elr_el1() : rep2.final_pc;
    std::string nearest_sym = "<unknown>";
    std::uint64_t nearest_va = 0;
    for (const auto& sym : link.resolved_symbols) {
        if (sym.resolved_va <= inspect_va && sym.resolved_va > nearest_va) {
            nearest_va = sym.resolved_va;
            nearest_sym = sym.name;
        }
    }
    std::cout << "NEAREST_SYM " << nearest_sym << "+0x" << std::hex << (inspect_va - nearest_va);
    for (const auto& r : link.relocations) {
        if (r.site_va == inspect_va) {
            std::cout << " reloc_target=" << r.target_symbol;
        }
    }
    std::cout << std::dec << "\n";
    std::cout << std::hex
              << "C292_KERNEL_BOOTSTRAP completed=" << rep2.completed
              << " pc=0x" << rep2.final_pc
              << " steps=" << std::dec << rep2.steps_executed
              << " phase=" << (phase_va ? mem.read_u32(phase_va) : 0u)
              << " hwm0=0x" << std::hex << (hwm_va ? mem.read_u64(hwm_va) : 0ULL)
              << " pt_alloc=" << std::dec << mem.read_u64(kC292PtPoolStateVa + 0x10ULL)
              << " pt_fail=" << mem.read_u64(kC292PtPoolStateVa + 0x18ULL)
              << " esr=0x" << std::hex << cpu.get_esr_el1()
              << " elr=0x" << cpu.get_elr_el1()
              << " far=0x" << cpu.get_far_el1() << std::dec << "\n";
    check(rep1.completed, "_kernel_startup_bootstrap completes");
    check(hwm_va != 0 && mem.read_u64(hwm_va) != 0ULL,
          "Genuine kmem_metadata_init populated kmem_meta_hwm[0] via 48-bit TTBR1");
    check(mem.read_u64(kC292PtPoolStateVa + 0x10ULL) >= 6ULL,
          "Dynamic PT allocator grew TTBR1 tables during kmem_metadata_init");

    // Stage 3: Execute genuine _kmem_locate_space(0x4000, KMEM_RANGE_ID_PTR_0=1, from_right=0, &start_out, &entry_out)
    std::uint64_t locate_va = 0;
    check(link.find_symbol_va("_kmem_locate_space", locate_va), "_kmem_locate_space resolved");
    if (locate_va != 0) {
        const std::uint64_t start_inout_va = 0x00791000ULL;
        const std::uint64_t entry_out_va   = 0x00791008ULL;
        mem.write_u64(start_inout_va, 0ULL);
        mem.write_u64(entry_out_va, 0ULL);
        const std::uint64_t hwm_before = mem.read_u64(hwm_va);

        // Clear exception state & reset SP while preserving 48-bit TTBR1 MMU configuration
        cpu.set_stack_pointer(0x00621800ULL);
        cpu.set_esr_el1(0u);
        cpu.set_elr_el1(0ULL);
        cpu.set_far_el1(0ULL);
        cpu.set_tpidr_el1(0x00780000ULL);
        cpu.write_register(0, 0x4000ULL);     // size = 16 KiB
        cpu.write_register(1, 1ULL);          // range_id = KMEM_RANGE_ID_PTR_0
        cpu.write_register(2, 0ULL);          // from_right = false
        cpu.write_register(3, start_inout_va);
        cpu.write_register(4, entry_out_va);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);

        const auto rep3 = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, locate_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100000u, {kPanicStubVa});
        const std::uint64_t allocated_va = mem.read_u64(start_inout_va);
        const std::uint64_t hwm_after = mem.read_u64(hwm_va);
        std::cout << std::hex
                  << "C292_KMEM_LOCATE_SPACE completed=" << rep3.completed
                  << " x0=0x" << rep3.x0
                  << " allocated_va=0x" << allocated_va
                  << " hwm_before=0x" << hwm_before
                  << " hwm_after=0x" << hwm_after
                  << " esr=0x" << cpu.get_esr_el1()
                  << " elr=0x" << cpu.get_elr_el1()
                  << " far=0x" << cpu.get_far_el1() << std::dec << "\n";
        check(rep3.completed && rep3.x0 == 0ULL,
              "Genuine _kmem_locate_space returns KERN_SUCCESS (0) without fault");
        check(allocated_va != 0ULL && (allocated_va & 0x3FFFULL) == 0ULL,
              "_kmem_locate_space returns 16-KiB aligned kernel VA");
        check(hwm_after > hwm_before,
              "_kmem_locate_space advances kmem_meta_hwm[0]");
    }
}

} // namespace

int main() {
    test_c291_fault_repro_and_1024_page_reconciliation();
    test_c292_dynamic_ttbr1_pt_growth_and_cpu_access();
    test_c292_kernel_startup_and_bootstrap_continuation();
    std::cout << "[stage292_vm_metadata_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
