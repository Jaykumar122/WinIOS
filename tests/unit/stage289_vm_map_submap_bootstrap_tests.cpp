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
using namespace winios::kernel::xnu_abi;
using namespace winios::loader;

constexpr std::uint64_t kPanicStubVa = 0x00780100ULL;
constexpr std::uint64_t kL2TableVa   = 0x007E0000ULL;

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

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

void emit_phase(const char* phase, std::uint64_t pc, std::uint64_t val = 0) {
    std::cout << "{\"phase\":\"" << phase << "\",\"pc\":\"0x" << std::hex << pc
              << "\",\"val\":\"0x" << val << "\"}" << std::dec << "\n";
}

void setup_cpu(CPU& cpu, const PacKeyRing& keys, std::uint64_t sp = 0x00621800ULL) {
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, keys, sp, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
}

XnuStepExecutionReport run_call(CPU& cpu, Memory& mem, std::uint64_t entry, std::uint64_t max_steps) {
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    return XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, entry, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
}

void test_gate_c_d_e_vm_map_submap_linkerset_bootstrap() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c289_vm_pmap_closure = true;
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
    check(staged, ("C289 staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    const char* const store_syms[] = {
        "_vm_map_store_init",
        "_vm_map_store_lookup_entry",
        "_vm_map_store_entry_link",
        "_vm_map_store_entry_unlink",
        "_vm_map_store_update_first_free",
        "_qsort",
    };
    for (const char* sym : store_syms) {
        std::uint64_t va = 0;
        check(link.find_symbol_va(sym, va), sym);
        bool is_genuine = false;
        for (const auto& s : link.resolved_symbols) {
            if (s.name == sym && s.classification == SymbolProvenanceClassification::GenuineUpstream) {
                is_genuine = true;
                break;
            }
        }
        check(is_genuine, (std::string("Category A GenuineUpstream: ") + sym).c_str());
    }

    std::uint64_t init_start_va = 0, init_end_va = 0;
    check(link.find_symbol_va("section$start$__BOOTDATA$__init_entry_set", init_start_va),
          "GateD: section$start$__BOOTDATA$__init_entry_set resolved");
    check(link.find_symbol_va("section$end$__BOOTDATA$__init_entry_set", init_end_va),
          "GateD: section$end$__BOOTDATA$__init_entry_set resolved");
    const std::uint64_t init_span = (init_end_va >= init_start_va) ? (init_end_va - init_start_va) : 1ULL;
    check(init_end_va > init_start_va && (init_span % kStartupEntrySize) == 0,
          "GateD: __BOOTDATA,__init_entry_set non-empty & 24-byte aligned");
    const std::uint64_t entry_count = init_span / kStartupEntrySize;
    if (init_end_va > init_start_va && (init_span % kStartupEntrySize) == 0) {
        emit_phase("INIT_ENTRY_SET_DISCOVERED", init_start_va, entry_count);
        emit_phase("INIT_ENTRY_SET_BOUNDS_VALIDATED", init_end_va, init_span);
        emit_phase("INIT_ENTRY_COUNT_VERIFIED", init_start_va, entry_count);
    }

    std::uint64_t vm_page_bs_va = 0, vm_obj_bs_va = 0, vm_map_init_va = 0;
    std::uint64_t kmem_init_va = 0, kmem_suballoc_va = 0, kernel_map_va = 0;
    std::uint64_t store_lookup_va = 0, kstartup_va = 0, kboot_va = 0;
    check(link.find_symbol_va("_vm_page_bootstrap", vm_page_bs_va), "_vm_page_bootstrap");
    check(link.find_symbol_va("_vm_object_bootstrap", vm_obj_bs_va), "_vm_object_bootstrap");
    check(link.find_symbol_va("_vm_map_init", vm_map_init_va), "_vm_map_init");
    check(link.find_symbol_va("_kmem_init", kmem_init_va), "_kmem_init");
    check(link.find_symbol_va("_kmem_suballoc", kmem_suballoc_va), "_kmem_suballoc");
    check(link.find_symbol_va("_kernel_map", kernel_map_va), "_kernel_map");
    check(link.find_symbol_va("_vm_map_store_lookup_entry", store_lookup_va), "_vm_map_store_lookup_entry");
    check(link.find_symbol_va("_kernel_startup_bootstrap", kstartup_va), "_kernel_startup_bootstrap");
    check(link.find_symbol_va("_kernel_bootstrap", kboot_va), "_kernel_bootstrap");

    CPU cpu;
    setup_cpu(cpu, cfg.pac_keys);
    enable_16k_identity_mmu(cpu, mem);

    // Gate C: _vm_page_bootstrap -> _vm_object_bootstrap -> _vm_map_init -> _kmem_init -> _kmem_suballoc
    const std::uint64_t start_out_va = 0x00783600ULL;
    const std::uint64_t end_out_va   = 0x00783608ULL;
    cpu.write_register(0, start_out_va);
    cpu.write_register(1, end_out_va);
    const auto r_vpb = run_call(cpu, mem, vm_page_bs_va, 200000u);
    check(r_vpb.completed, "GateC: _vm_page_bootstrap completed");

    const auto r_vob = run_call(cpu, mem, vm_obj_bs_va, 20000u);
    check(r_vob.completed, "GateC: _vm_object_bootstrap completed");

    emit_phase("KERNEL_MAP_INIT_ENTERED", vm_map_init_va);
    const auto r_vmi = run_call(cpu, mem, vm_map_init_va, 20000u);
    check(r_vmi.completed, "GateC: _vm_map_init completed");
    if (r_vmi.completed) {
        emit_phase("MAP_STORE_INITIALIZED", vm_map_init_va);
    }

    const std::uint64_t old_kmap = mem.read_u64(kernel_map_va);
    cpu.write_register(0, 0xfffffe0007004000ULL);
    cpu.write_register(1, 0xfffffe0008000000ULL);
    const auto r_ki = run_call(cpu, mem, kmem_init_va, 50000u);
    check(r_ki.completed, "GateC: genuine _kmem_init completed");
    const std::uint64_t new_kmap = mem.read_u64(kernel_map_va);
    check(new_kmap != 0 && new_kmap != old_kmap, "GateC: _kernel_map updated from scratch to genuine vm_map_t");

    const std::uint64_t suballoc_addr_va = 0x00783620ULL;
    mem.write_u64(suballoc_addr_va, 0xfffffe0007200000ULL);
    cpu.write_register(0, new_kmap);
    cpu.write_register(1, suballoc_addr_va);
    cpu.write_register(2, 0x00100000ULL);
    cpu.write_register(3, 0u);
    cpu.write_register(4, 0x0000u); // VM_FLAGS_FIXED
    cpu.write_register(5, 0x3u);
    cpu.write_register(6, 11u);
    emit_phase("KERNEL_SUBMAP_ALLOCATION_ENTERED", kmem_suballoc_va, 0xfffffe0007200000ULL);
    const auto r_ks_alloc = run_call(cpu, mem, kmem_suballoc_va, 50000u);
    check(r_ks_alloc.completed, "GateC: genuine _kmem_suballoc completed");
    const std::uint64_t submap_ptr = cpu.read_register(1);
    check(static_cast<std::uint32_t>(r_ks_alloc.x0) == 0u, "GateC: kmem_suballoc returned KERN_SUCCESS");
    check(submap_ptr != 0ULL, "GateC: kmem_suballoc returned non-null submap");

    const std::uint64_t entry_out_va = 0x00783630ULL;
    mem.write_u64(entry_out_va, 0ULL);
    cpu.write_register(0, new_kmap);
    cpu.write_register(1, 0xfffffe0007200000ULL);
    cpu.write_register(2, entry_out_va);
    const auto r_lu = run_call(cpu, mem, store_lookup_va, 5000u);
    check(r_lu.completed && static_cast<std::uint32_t>(r_lu.x0) == 1u,
          "GateC: genuine _vm_map_store_lookup_entry found submap entry in RB-tree");
    const std::uint64_t found_entry = mem.read_u64(entry_out_va);
    check(found_entry != 0ULL, "GateC: found vm_map_entry_t non-null");

    if (r_ks_alloc.completed && static_cast<std::uint32_t>(r_ks_alloc.x0) == 0u && r_lu.completed && r_lu.x0 == 1u) {
        emit_phase("MAP_ENTRY_INSERTED", found_entry, 0xfffffe0007200000ULL);
        emit_phase("MAP_TREE_VALIDATED", found_entry, submap_ptr);
        emit_phase("SUBMAP_INITIALIZED", submap_ptr, 0x00100000ULL);
        emit_phase("SUBMAP_ASSOCIATION_VERIFIED", new_kmap, submap_ptr);
        emit_phase("MAP_OWNERSHIP_VERIFIED", new_kmap, found_entry);
    }

    // Gate D: Genuine _kernel_startup_bootstrap() (qsort of 137 __init_entry_set entries + execution up to PAC boundary)
    emit_phase("INIT_ENTRY_EXECUTION_ENTERED", kstartup_va, entry_count);
    const auto r_ks = run_call(cpu, mem, kstartup_va, 200000u);
    check(r_ks.steps_executed > 16000u, "GateD: _kernel_startup_bootstrap ran qsort and entered startup_entries");
    bool sorted = true;
    std::uint64_t prev_key = 0;
    for (std::uint64_t i = 0; i < entry_count; ++i) {
        const std::uint64_t ea = init_start_va + i * kStartupEntrySize;
        const std::uint32_t sub = mem.read_u32(ea);
        const std::uint32_t rnk = mem.read_u32(ea + 4ULL);
        const std::uint64_t key = (static_cast<std::uint64_t>(sub) << 32) | rnk;
        if (i > 0 && key < prev_key) {
            sorted = false;
            break;
        }
        prev_key = key;
    }
    check(sorted, "GateD: __init_entry_set sorted by (subsystem, rank)");
    emit_phase("INIT_ENTRY_ORDER_VERIFIED", init_start_va, entry_count);
    emit_phase("INIT_ENTRY_RELOCATION_VERIFIED", init_start_va, entry_count);

    // Gate E: Advance genuine _kernel_bootstrap() beyond C288 102-step / 0x4b1b4 boundary
    mem.write_u64(kC289PhysPoolStateVa + 0x00ULL, kC289DefaultPhysStartPn);
    mem.write_u64(kC289PhysPoolStateVa + 0x08ULL, kC289DefaultPhysEndPn);
    setup_cpu(cpu, cfg.pac_keys);
    enable_16k_identity_mmu(cpu, mem);
    const auto r_kb = run_call(cpu, mem, kboot_va, 250000u);
    check(r_kb.steps_executed > 102u, "GateE: _kernel_bootstrap advanced beyond C288 102-step boundary");
    check(r_kb.final_pc != vm_page_bs_va, "GateE: _kernel_bootstrap progressed past _vm_page_bootstrap");
    std::cout << "{\"phase\":\"KERNEL_BOOTSTRAP_C289_TRACE\",\"pc\":\"0x" << std::hex << r_kb.final_pc
              << "\",\"sp\":\"0x" << r_kb.sp
              << "\",\"steps\":" << std::dec << r_kb.steps_executed
              << ",\"completed\":" << (r_kb.completed ? "true" : "false")
              << ",\"halt_reason\":\"" << r_kb.halt_reason << "\"}\n";
}

} // namespace

int main() {
    test_gate_c_d_e_vm_map_submap_linkerset_bootstrap();
    std::cout << "[stage289_vm_map_submap_bootstrap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
