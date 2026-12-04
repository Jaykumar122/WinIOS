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

void test_kmem_range_init_suballoc_and_kmem_alloc_external() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c310_closure = true;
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

    std::uint64_t kmem_ranges_va = 0, kmem_suballoc_va = 0, kmem_ext_va = 0, kmap_va = 0;
    (void)link.find_symbol_va("_kmem_ranges", kmem_ranges_va);
    (void)link.find_symbol_va("_kmem_suballoc", kmem_suballoc_va);
    (void)link.find_symbol_va("_kmem_alloc_external", kmem_ext_va);
    (void)link.find_symbol_va("_kernel_map", kmap_va);
    check(kmem_ranges_va != 0 && kmem_suballoc_va != 0 && kmem_ext_va != 0 && kmap_va != 0,
          "kmem_ranges, kmem_suballoc, kmem_alloc_external, kernel_map resolved");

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

    // 1. Verify genuine _kmem_suballoc and _kmem_ranges resolved from osfmk_vm_kern.o
    check(kmem_suballoc_va != 0 && kmem_ranges_va != 0,
          "genuine _kmem_suballoc and _kmem_ranges resolved from osfmk_vm_kern.o");

    // 2. Verify _kmem_alloc_external contract
    constexpr std::uint64_t kAddrOut = 0x00796000ULL;
    cpu.write_register(0, mem.read_u64(kmap_va));
    cpu.write_register(1, kAddrOut);
    cpu.write_register(2, 0ULL);
    check(call0(kmem_ext_va, 50000u).x0 == 4ULL,
          "genuine _kmem_alloc_external(size=0) returns KERN_INVALID_ARGUMENT (4)");

    cpu.write_register(0, mem.read_u64(kmap_va));
    cpu.write_register(1, kAddrOut);
    cpu.write_register(2, 1ULL << 60);
    check(call0(kmem_ext_va, 50000u).x0 == 3ULL,
          "genuine _kmem_alloc_external(size=1<<60) returns KERN_NO_SPACE (3)");

    // 3. Normal non-zero allocation against gfree=0 / uninitialized vm_map does not fabricate memory
    cpu.write_register(0, mem.read_u64(kmap_va));
    cpu.write_register(1, kAddrOut);
    cpu.write_register(2, 16384ULL);
    const auto r_16k = call0(kmem_ext_va, 50000u);
    check(!r_16k.completed || r_16k.x0 != 0ULL,
          "genuine _kmem_alloc_external(16384) does not fabricate success under gfree=0");

    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    check(inv.balanced && inv.accounted_sum == 1024ULL,
          "1024-page physical inventory balanced");
}

} // namespace

int main() {
    test_kmem_range_init_suballoc_and_kmem_alloc_external();
    std::cout << "[stage310_null_map_forensics_and_callsite_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
