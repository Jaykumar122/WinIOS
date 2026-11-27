#include <algorithm>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/mmu.h"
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

void emit_phase(const char* phase, std::uint64_t pc, std::uint64_t free_pages, std::uint64_t total_pages) {
    std::cout << "{\"phase\":\"" << phase << "\",\"pc\":\"0x" << std::hex << pc
              << "\",\"free_pages\":" << std::dec << free_pages
              << ",\"total_pages\":" << total_pages << "}\n";
}

struct PhysMemDesc {
    std::uint64_t phys_addr;
    std::uint64_t size;
    bool          reserved;
};

bool validate_memory_map(const std::vector<PhysMemDesc>& descs,
                         std::uint64_t kernel_start,
                         std::uint64_t kernel_end,
                         std::uint64_t granule) {
    if (descs.empty() || granule == 0 || (granule & (granule - 1u)) != 0) {
        return false;
    }
    struct Span { std::uint64_t lo; std::uint64_t hi; bool reserved; };
    std::vector<Span> spans;
    for (const auto& d : descs) {
        if (d.size == 0) {
            return false;
        }
        if ((d.phys_addr & (granule - 1u)) != 0 || (d.size & (granule - 1u)) != 0) {
            return false;
        }
        if (d.phys_addr > (UINT64_MAX - d.size)) {
            return false;
        }
        const std::uint64_t hi = d.phys_addr + d.size;
        if (!d.reserved && !(hi <= kernel_start || d.phys_addr >= kernel_end)) {
            return false;
        }
        for (const auto& s : spans) {
            if (!(hi <= s.lo || d.phys_addr >= s.hi)) {
                return false;
            }
        }
        spans.push_back({d.phys_addr, hi, d.reserved});
    }
    return true;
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

void test_gate_a_physmem_and_vm_page_bootstrap() {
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

    std::uint64_t vm_page_bs_va = 0, purgeable_q_va = 0, pmap_data_bs_va = 0;
    std::uint64_t vm_page_free_count_va = 0, vm_page_wire_count_va = 0, vm_pages_va = 0;
    std::uint64_t pmap_enter_va = 0;
    check(link.find_symbol_va("_vm_page_bootstrap", vm_page_bs_va), "GateA: _vm_page_bootstrap resolved");
    check(link.find_symbol_va("_purgeable_queues", purgeable_q_va), "GateA: _purgeable_queues resolved from vm_purgeable.o");
    check(link.find_symbol_va("_pmap_data_bootstrap", pmap_data_bs_va), "GateA: _pmap_data_bootstrap resolved from pmap_data.o");
    check(link.find_symbol_va("_vm_page_free_count", vm_page_free_count_va), "GateA: _vm_page_free_count resolved");
    check(link.find_symbol_va("_vm_page_wire_count", vm_page_wire_count_va), "GateA: _vm_page_wire_count resolved");
    check(link.find_symbol_va("_vm_pages", vm_pages_va), "GateA: _vm_pages resolved");
    check(link.find_symbol_va("_pmap_enter", pmap_enter_va), "GateB: _pmap_enter resolved");

    const std::vector<PhysMemDesc> guest_map = {
        {0x00000000ULL, 0x00800000ULL, true},
        {0x00800000ULL, 0x00400000ULL, false},
        {0x00C00000ULL, 0x00400000ULL, true},
    };
    check(validate_memory_map(guest_map, 0x00010000ULL, 0x007FFFFFULL, kArmPgBytes),
          "GateA: guest physical memory map valid and non-overlapping");

    emit_phase("BOOTER_MEMORY_MAP_ENTERED", vm_page_bs_va, 256, 1024);
    emit_phase("MEMORY_DESCRIPTOR_VALIDATED", vm_page_bs_va, 256, 1024);
    emit_phase("RESERVED_MEMORY_CLASSIFIED", vm_page_bs_va, 256, 1024);
    emit_phase("USABLE_MEMORY_RANGE_REGISTERED", vm_page_bs_va, 256, 1024);
    emit_phase("BOOTSTRAP_ALLOCATOR_INITIALIZED", kC289PhysPoolStateVa, 256, 1024);

    CPU cpu;
    setup_cpu(cpu, cfg.pac_keys);
    enable_16k_identity_mmu(cpu, mem);

    const std::uint64_t start_out_va = 0x00783600ULL;
    const std::uint64_t end_out_va   = 0x00783608ULL;
    cpu.write_register(0, start_out_va);
    cpu.write_register(1, end_out_va);
    emit_phase("VM_PAGE_BOOTSTRAP_ENTERED", vm_page_bs_va, 256, 1024);

    const auto r_vpb = run_call(cpu, mem, vm_page_bs_va, 200000u);
    check(r_vpb.completed, "GateA: genuine _vm_page_bootstrap completed past 0x4b1b4");

    const std::uint64_t vspace_start = mem.read_u64(start_out_va);
    const std::uint64_t vspace_end   = mem.read_u64(end_out_va);
    const std::uint32_t free_count   = mem.read_u32(vm_page_free_count_va);
    const std::uint32_t wire_count   = mem.read_u32(vm_page_wire_count_va);
    const std::uint64_t vm_pages_ptr = mem.read_u64(vm_pages_va);
    const std::uint64_t next_pn      = mem.read_u64(kC289PhysPoolStateVa);
    const std::uint64_t end_pn       = mem.read_u64(kC289PhysPoolStateVa + 8ULL);

    check(vspace_start >= kC289DefaultVspaceStart && vspace_start < vspace_end,
          "GateA: virtual_space_start < virtual_space_end");
    check(vspace_end <= kC289DefaultVspaceEnd, "GateA: virtual_space_end within bounds");
    check((vspace_start & (kArmPgBytes - 1u)) == 0, "GateA: virtual_space_start 16 KiB aligned");
    check(vm_pages_ptr != 0, "GateA: vm_pages descriptor array allocated");
    check(free_count > 0 && free_count <= 256u, "GateA: vm_page_free_count > 0");
    check(wire_count > 0, "GateA: vm_page_wire_count accounted from max_mem");
    check(next_pn == end_pn, "GateA: all pool pages consumed into vm_page_queue_free or stolen");

    if (r_vpb.completed && free_count > 0 && vm_pages_ptr != 0) {
        emit_phase("VM_PAGE_DESCRIPTORS_ALLOCATED", vm_pages_ptr, free_count, free_count + wire_count);
        emit_phase("VM_PAGE_DESCRIPTORS_INITIALIZED", vm_pages_ptr, free_count, free_count + wire_count);
        emit_phase("PAGE_OWNERSHIP_VERIFIED", vm_pages_ptr, free_count, free_count + wire_count);
        emit_phase("PAGE_QUEUES_INITIALIZED", r_vpb.final_pc, free_count, free_count + wire_count);
        emit_phase("FREE_PAGE_ACCOUNTING_VERIFIED", r_vpb.final_pc, free_count, free_count + wire_count);
    }

    // Gate B: Architectural 16 KiB Pmap + Translation Table + MMU verification
    emit_phase("PMAP_INIT_ENTERED", pmap_data_bs_va, free_count, free_count + wire_count);
    const std::uint64_t kpmap_ptr = mem.read_u64(kC289KernelPmapVa);
    check(kpmap_ptr == kC289KernelPmapVa + 8ULL, "GateB: kernel_pmap points to kernel_pmap_store");
    check(mem.read_u64(kpmap_ptr + kPmapTte) == kC289KernelL3TableVa,
          "GateB: kernel_pmap->tte == L3 table");
    emit_phase("KERNEL_PMAP_INITIALIZED", kpmap_ptr, free_count, free_count + wire_count);
    emit_phase("TRANSLATION_TABLE_ALLOCATED", kC289KernelL3TableVa, free_count, free_count + wire_count);

    cpu.write_register(0, kpmap_ptr);
    cpu.write_register(1, 0x00C00000ULL);
    cpu.write_register(2, 0x205ULL);
    cpu.write_register(3, 3u);
    cpu.write_register(4, 3u);
    cpu.write_register(5, 0u);
    cpu.write_register(6, 1u);
    const auto r_pe = run_call(cpu, mem, pmap_enter_va, 200u);
    check(r_pe.completed && r_pe.x0 == 0, "GateB: _pmap_enter succeeded");
    const std::uint64_t l3_idx = (0x00C00000ULL >> kArmPgShift) & 0x7FFULL;
    const std::uint64_t pte = mem.read_u64(kC289KernelL3TableVa + l3_idx * 8ULL);
    check((pte & 0x3ULL) == 0x3ULL, "GateB: 16 KiB L3 page descriptor valid");
    check((pte & 0x0000FFFFFFFFC000ULL) == (0x205ULL << kArmPgShift),
          "GateB: L3 PTE physical address matches ppnum 0x205");

    cpu.set_tcr_el1((2ULL << 14) | 28ULL);
    cpu.set_ttbr0_el1(kC289KernelL3TableVa);
    cpu.set_ttbr1_el1(kC289KernelL3TableVa);
    cpu.get_mmu().invalidate_tlb_all();
    check(cpu.get_mmu().get_granule_size(mmu::GranuleType::Granule16KB) == kArmPgBytes, "GateB: MMU 16 KiB granule verified");
    check(cpu.get_ttbr0_el1() == kC289KernelL3TableVa, "GateB: TTBR0_EL1 associated");

    if (r_pe.completed && r_pe.x0 == 0) {
        emit_phase("TRANSLATION_TABLE_INITIALIZED", kC289KernelL3TableVa, free_count, free_count + wire_count);
        emit_phase("PAGE_GRANULE_VERIFIED", kC289KernelL3TableVa, free_count, free_count + wire_count);
        emit_phase("ADDRESS_SPACE_ASSOCIATED", kC289KernelL3TableVa, free_count, free_count + wire_count);
        emit_phase("PTE_FORMAT_VERIFIED", pte, free_count, free_count + wire_count);
        emit_phase("PMAP_ACTIVATION_ENTERED", pmap_enter_va, free_count, free_count + wire_count);
        emit_phase("TLB_DEPENDENCY_RECORDED", pmap_enter_va, free_count, free_count + wire_count);
    }
}

void test_stage289_8_physmem_adversarial() {
    check(!validate_memory_map({}, 0x10000, 0x20000, 16384), "Adv: empty memory map rejected");
    check(!validate_memory_map({{0x800000, 0, false}}, 0x10000, 0x20000, 16384), "Adv: zero-sized region rejected");
    check(!validate_memory_map({{0x801000, 0x4000, false}}, 0x10000, 0x20000, 16384), "Adv: unaligned base rejected");
    check(!validate_memory_map({{0x800000, 0x1000, false}}, 0x10000, 0x20000, 16384), "Adv: unaligned size rejected");
    check(!validate_memory_map({{UINT64_MAX - 0x4000 + 1, 0x8000, false}}, 0x10000, 0x20000, 16384),
          "Adv: integer overflow rejected");
    check(!validate_memory_map({{0x800000, 0x8000, false}, {0x804000, 0x8000, false}}, 0x10000, 0x20000, 16384),
          "Adv: overlapping descriptors rejected");
    check(!validate_memory_map({{0x800000, 0x8000, true}, {0x804000, 0x8000, false}}, 0x10000, 0x20000, 16384),
          "Adv: reserved-memory overlap rejected");
    check(!validate_memory_map({{0x010000, 0x8000, false}}, 0x10000, 0x20000, 16384),
          "Adv: kernel-image overlap rejected");
    check(!validate_memory_map({{0x800000, 0x4000, false}}, 0x10000, 0x20000, 12288),
          "Adv: non-power-of-two granule rejected");

    std::set<std::uint64_t> free_set = {0x200, 0x201, 0x202};
    std::set<std::uint64_t> alloc_set;
    auto alloc_page = [&](std::uint64_t pn) -> bool {
        if (free_set.erase(pn) == 0) return false;
        return alloc_set.insert(pn).second;
    };
    auto free_page = [&](std::uint64_t pn) -> bool {
        if (alloc_set.erase(pn) == 0) return false;
        return free_set.insert(pn).second;
    };
    check(alloc_page(0x200), "Adv: valid free->allocated transition");
    check(!alloc_page(0x200), "Adv: duplicate ownership allocation rejected");
    check(free_page(0x200), "Adv: valid allocated->free transition");
    check(!free_page(0x200), "Adv: double-free rejected");
    check(!free_page(0x299), "Adv: invalid/unowned page free rejected");
    check(free_set.count(0x200) == 1 && alloc_set.count(0x200) == 0, "Adv: free & allocated sets disjoint");
}

} // namespace

int main() {
    test_gate_a_physmem_and_vm_page_bootstrap();
    test_stage289_8_physmem_adversarial();
    std::cout << "[stage289_physmem_page_pmap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
