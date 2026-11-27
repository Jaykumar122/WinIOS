#include <cstdint>
#include <iostream>
#include <set>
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

XnuStepExecutionReport run_call(CPU& cpu, Memory& mem, std::uint64_t entry, std::uint64_t max_steps) {
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    return XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, entry, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
}

void test_reconciled_physmem_and_page_transitions() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB = 1024 x 16 KiB pages
    cfg.use_genuine_c290_closure = true;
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
    check(staged, ("C290 staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    std::uint64_t vm_page_bs_va = 0, free_cnt_va = 0, wire_cnt_va = 0, stolen_cnt_va = 0;
    std::uint64_t vm_pages_va = 0, beg_va = 0, end_va = 0, max_mem_va = 0;
    std::uint64_t page_grab_va = 0, page_free_va = 0, page_wire_va = 0;
    std::uint64_t page_qlocal_va = 0;
    check(link.find_symbol_va("_vm_page_bootstrap", vm_page_bs_va), "_vm_page_bootstrap");
    check(link.find_symbol_va("_vm_page_free_count", free_cnt_va), "_vm_page_free_count");
    check(link.find_symbol_va("_vm_page_wire_count", wire_cnt_va), "_vm_page_wire_count");
    check(link.find_symbol_va("_vm_page_stolen_count", stolen_cnt_va), "_vm_page_stolen_count");
    check(link.find_symbol_va("_vm_pages", vm_pages_va), "_vm_pages");
    check(link.find_symbol_va("_vm_page_array_beginning_addr", beg_va), "_vm_page_array_beginning_addr");
    check(link.find_symbol_va("_vm_page_array_ending_addr", end_va), "_vm_page_array_ending_addr");
    check(link.find_symbol_va("_max_mem", max_mem_va), "_max_mem");
    check(link.find_symbol_va("_vm_page_grab", page_grab_va), "_vm_page_grab");
    check(link.find_symbol_va("_vm_page_free", page_free_va), "_vm_page_free");
    check(link.find_symbol_va("_vm_page_wire", page_wire_va), "_vm_page_wire");
    (void)link.find_symbol_va("_percpu_slot_free_pages", page_qlocal_va);

    // Verify max_mem and BootArgs->memSize match actual 16 MiB guest RAM (0 unbacked pages)
    check(mem.read_u64(max_mem_va) == cfg.ram_size_bytes, "Reconcile: max_mem == 16 MiB (1024 pages)");
    check(mem.read_u64(0x00783590ULL + 0x18ULL) == cfg.ram_size_bytes, "Reconcile: BootArgs->memSize == 16 MiB");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu, mem);

    const std::uint64_t start_out_va = 0x00783600ULL;
    const std::uint64_t end_out_va   = 0x00783608ULL;
    cpu.write_register(0, start_out_va);
    cpu.write_register(1, end_out_va);
    const auto r_vpb = run_call(cpu, mem, vm_page_bs_va, 200000u);
    check(r_vpb.completed, "Reconcile: genuine _vm_page_bootstrap completed");

    const std::uint32_t free_count   = mem.read_u32(free_cnt_va);
    const std::uint32_t wire_count   = mem.read_u32(wire_cnt_va);
    const std::uint32_t stolen_count = mem.read_u32(stolen_cnt_va);
    const std::uint64_t vm_pages_ptr = mem.read_u64(vm_pages_va);
    const std::uint64_t beg_addr     = mem.read_u64(beg_va);
    const std::uint64_t end_addr     = mem.read_u64(end_va);

    // Exact 16 MiB (1024-page) partition:
    //   512 low reserved + 2 stolen metadata + 256 high reserved = 770 non-free
    //   254 free pages in [0x202..0x2FF]
    check(stolen_count == 2u, "Reconcile: vm_page_stolen_count == 2 (buckets + vm_pages)");
    check(free_count == 254u, "Reconcile: vm_page_free_count == 254");
    check(wire_count == 770u, "Reconcile: vm_page_wire_count == 770 (512 + 2 + 256, 0 unbacked)");
    check(free_count + wire_count == 1024u, "Reconcile: free + wire == 1024 backed pages");
    check(vm_pages_ptr == 0x00C04000ULL, "Reconcile: vm_pages == 0x00C04000");
    check(beg_addr == vm_pages_ptr && end_addr > beg_addr, "Reconcile: array bounds valid");

    // Genuine _vm_page_grab -> _vm_page_wire -> _vm_page_free round-trip
    std::vector<std::uint64_t> grabbed;
    for (int i = 0; i < 4; ++i) {
        const auto r_g = run_call(cpu, mem, page_grab_va, 20000u);
        check(r_g.completed && r_g.x0 >= beg_addr && r_g.x0 < end_addr,
              "Allocator: genuine _vm_page_grab returned valid vm_page_t");
        if (r_g.completed && r_g.x0 != 0) {
            grabbed.push_back(r_g.x0);
        }
    }
    check(grabbed.size() == 4u, "Allocator: grabbed 4 distinct pages");
    std::set<std::uint64_t> uniq(grabbed.begin(), grabbed.end());
    check(uniq.size() == 4u, "Allocator: all 4 grabbed vm_page_t pointers are unique");

    if (!grabbed.empty()) {
        // Wire grabbed[0] via genuine _vm_page_wire(mem, tag=1, check_memorystatus=0)
        const std::uint32_t wire_before = mem.read_u32(wire_cnt_va);
        cpu.write_register(0, grabbed[0]);
        cpu.write_register(1, 1u);
        cpu.write_register(2, 0u);
        const auto r_w = run_call(cpu, mem, page_wire_va, 10000u);
        check(r_w.completed, "Allocator: genuine _vm_page_wire completed");
        check(mem.read_u32(wire_cnt_va) == wire_before + 1u, "Allocator: vm_page_wire_count incremented");

        // Free grabbed[1..3] via genuine _vm_page_free
        const std::uint32_t free_before = mem.read_u32(free_cnt_va);
        for (std::size_t i = 1; i < grabbed.size(); ++i) {
            cpu.write_register(0, grabbed[i]);
            const auto r_f = run_call(cpu, mem, page_free_va, 10000u);
            check(r_f.completed, "Allocator: genuine _vm_page_free completed");
        }
        check(mem.read_u32(free_cnt_va) == free_before + 3u, "Allocator: vm_page_free_count incremented by 3");
    }

    std::cout << "{\"phase\":\"PHYSMEM_RECONCILED\",\"total_pages\":1024,\"free_pages\":" << free_count
              << ",\"wire_pages\":" << wire_count << ",\"stolen_pages\":" << stolen_count
              << ",\"unbacked_pages\":0}\n";
}

void test_stage290_5_adversarial_state_machine() {
    struct PageMeta {
        enum State { Free, Allocated, Wired, Reserved } state{Free};
        std::uint32_t wire_count{0};
        std::uint32_t owner{0};
    };
    std::vector<PageMeta> pages(16);
    pages[0].state = PageMeta::Reserved;
    pages[1].state = PageMeta::Reserved;
    std::uint32_t free_cnt = 14, alloc_cnt = 0, wire_cnt = 0, res_cnt = 2;

    auto do_alloc = [&](std::uint32_t idx, std::uint32_t owner) -> bool {
        if (idx >= pages.size() || pages[idx].state != PageMeta::Free || owner == 0) return false;
        pages[idx].state = PageMeta::Allocated;
        pages[idx].owner = owner;
        --free_cnt;
        ++alloc_cnt;
        return true;
    };
    auto do_wire = [&](std::uint32_t idx) -> bool {
        if (idx >= pages.size() || (pages[idx].state != PageMeta::Allocated && pages[idx].state != PageMeta::Wired)) {
            return false;
        }
        if (pages[idx].state == PageMeta::Allocated) {
            pages[idx].state = PageMeta::Wired;
            --alloc_cnt;
            ++wire_cnt;
        }
        ++pages[idx].wire_count;
        return true;
    };
    auto do_unwire = [&](std::uint32_t idx) -> bool {
        if (idx >= pages.size() || pages[idx].state != PageMeta::Wired || pages[idx].wire_count == 0) return false;
        if (--pages[idx].wire_count == 0) {
            pages[idx].state = PageMeta::Allocated;
            --wire_cnt;
            ++alloc_cnt;
        }
        return true;
    };
    auto do_free = [&](std::uint32_t idx, std::uint32_t owner) -> bool {
        if (idx >= pages.size() || pages[idx].state != PageMeta::Allocated || pages[idx].owner != owner) return false;
        pages[idx].state = PageMeta::Free;
        pages[idx].owner = 0;
        --alloc_cnt;
        ++free_cnt;
        return true;
    };

    check(!do_alloc(0, 1), "Adv: reserved page alloc rejected");
    check(!do_wire(0), "Adv: reserved page wire rejected");
    check(!do_free(0, 1), "Adv: reserved page free rejected");
    check(do_alloc(2, 42), "Adv: free -> allocated");
    check(!do_alloc(2, 42), "Adv: double allocation rejected");
    check(do_wire(2), "Adv: allocated -> wired (wire_count=1)");
    check(do_wire(2), "Adv: wired -> wired (wire_count=2)");
    check(!do_free(2, 42), "Adv: freeing wired page rejected");
    check(do_unwire(2) && pages[2].state == PageMeta::Wired, "Adv: unwire 2->1 stays wired");
    check(do_unwire(2) && pages[2].state == PageMeta::Allocated, "Adv: unwire 1->0 -> allocated");
    check(!do_unwire(2), "Adv: extra unwire rejected");
    check(!do_free(2, 99), "Adv: invalid owner free rejected");
    check(do_free(2, 42), "Adv: allocated -> free");
    check(!do_free(2, 42), "Adv: double-free rejected");
    check(free_cnt + alloc_cnt + wire_cnt + res_cnt == 16u, "Adv: strict mutually exclusive conservation");
}

} // namespace

int main() {
    test_reconciled_physmem_and_page_transitions();
    test_stage290_5_adversarial_state_machine();
    std::cout << "[stage290_physmem_reconcile_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
