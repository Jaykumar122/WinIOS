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

void test_genuine_kmem_alloc_external_contract_and_exhaustion() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c299_closure = true;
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
          "C299 closure staged cleanly");

    std::uint64_t kmem_ext_va = 0, kmap_va = 0;
    (void)link.find_symbol_va("_kmem_alloc_external", kmem_ext_va);
    (void)link.find_symbol_va("_kernel_map", kmap_va);
    check(kmem_ext_va != 0 && kmap_va != 0, "genuine _kmem_alloc_external and _kernel_map resolved");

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

    // 1. Zero-size contract: kmem_alloc_external(map, &addr, 0) -> KERN_INVALID_ARGUMENT (4)
    constexpr std::uint64_t kAddrOut = 0x00796000ULL;
    mem.write_u64(kAddrOut, 0ULL);
    cpu.write_register(0, mem.read_u64(kmap_va));
    cpu.write_register(1, kAddrOut);
    cpu.write_register(2, 0ULL);
    const auto r_zero = call0(kmem_ext_va, 50000u);
    check(r_zero.completed && r_zero.x0 == 4ULL,
          "genuine _kmem_alloc_external(size=0) returns KERN_INVALID_ARGUMENT (4)");

    // 2. Oversized contract: kmem_alloc_external(map, &addr, 1<<60) -> KERN_NO_SPACE (3)
    cpu.write_register(0, mem.read_u64(kmap_va));
    cpu.write_register(1, kAddrOut);
    cpu.write_register(2, 1ULL << 60);
    const auto r_big = call0(kmem_ext_va, 50000u);
    check(r_big.completed && r_big.x0 == 3ULL,
          "genuine _kmem_alloc_external(size=1<<60) returns KERN_NO_SPACE (3)");

    // 3. 1,024-page inventory balanced without fabricated memory
    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    std::cout << "C299_PHYS total=" << inv.total_pages
              << " resv_low=" << inv.resv_low
              << " stolen=" << inv.stolen_meta
              << " gfree=" << inv.managed_global_free
              << " pfree=" << inv.managed_percpu_free
              << " wired=" << inv.managed_wired_kernel
              << " pt=" << inv.page_table_pages
              << " resv_hi=" << inv.resv_high_unallocated
              << " sum=" << inv.accounted_sum << "\n";
    check(inv.balanced && inv.accounted_sum == 1024ULL,
          "1024-page physical inventory balanced");
}

} // namespace

int main() {
    test_genuine_kmem_alloc_external_contract_and_exhaustion();
    std::cout << "[stage299_kmem_alloc_and_physmem_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
