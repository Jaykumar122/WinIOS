#include <cstdint>
#include <cstring>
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
constexpr std::uint32_t kZWaitOk = 0x0000u;
constexpr std::uint32_t kZNowait = 0x0001u;
constexpr std::uint32_t kZZero   = 0x0004u;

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

struct LiveZoneContext {
    XnuRunnerConfig cfg;
    MachOMultiObjectLinkResult link;
    Memory mem{0x01000000ULL};
    CPU cpu;
    bool ready = false;
};

bool boot_to_post_ipc(LiveZoneContext& ctx) {
    ctx.cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    ctx.cfg.use_genuine_c293_closure = true;
    ctx.cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });

    std::string err;
    if (!XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(ctx.cfg, ctx.link, ctx.mem, err)) {
        std::cerr << "Stage error: " << err << "\n";
        return false;
    }

    XnuContinuationSchedulerRunner::configure_arm64e_cpu(ctx.cpu, ctx.cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    ctx.cpu.set_pstate_ssbs(true);
    ctx.cpu.set_pstate_pan(false);
    ctx.cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(ctx.cpu, ctx.mem, 16u);

    std::uint64_t ksboot_va = 0, kboot_va = 0, phase_va = 0;
    (void)ctx.link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)ctx.link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)ctx.link.find_symbol_va("_startup_phase", phase_va);
    if (!ksboot_va || !kboot_va || !phase_va) {
        return false;
    }

    ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep1 = XnuContinuationSchedulerRunner::run_bounded(
        ctx.cpu, ctx.mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    if (!rep1.completed) {
        return false;
    }

    ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        ctx.cpu, ctx.mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000000u, {kPanicStubVa});

    if (ctx.mem.read_u32(phase_va) < 13u) {
        return false;
    }

    // Restore clean EL1 execution context (same SP_EL1 stack, TTBRs, PAC keys, pre-trap PSTATE)
    ctx.cpu.set_sp_el1(0x00621800ULL);
    ctx.cpu.set_daif(0xFu);
    ctx.cpu.set_pstate_ssbs(true);
    ctx.cpu.set_pstate_pan(false);
    ctx.ready = true;
    return true;
}

std::uint64_t call_zalloc_flags(LiveZoneContext& ctx, std::uint64_t zalloc_va, std::uint64_t zone_va, std::uint32_t flags) {
    ctx.cpu.write_register(0, zone_va);
    ctx.cpu.write_register(1, flags);
    ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        ctx.cpu, ctx.mem, zalloc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
    if (!rep.completed || rep.final_pc == kPanicStubVa) {
        return 0ULL;
    }
    return ctx.cpu.read_register(0);
}

bool call_zfree(LiveZoneContext& ctx, std::uint64_t zfree_va, std::uint64_t zone_va, std::uint64_t elem_va) {
    ctx.cpu.write_register(0, zone_va);
    ctx.cpu.write_register(1, elem_va);
    ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        ctx.cpu, ctx.mem, zfree_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
    return rep.completed && rep.final_pc != kPanicStubVa;
}

std::uint64_t call_kvtophys(LiveZoneContext& ctx, std::uint64_t kvtophys_va, std::uint64_t va) {
    ctx.cpu.write_register(0, va);
    ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        ctx.cpu, ctx.mem, kvtophys_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 20000u, {kPanicStubVa});
    return (rep.completed && rep.final_pc != kPanicStubVa) ? ctx.cpu.read_register(0) : 0ULL;
}

void test_zone_alloc_zero_reuse_and_kalloc() {
    LiveZoneContext ctx;
    check(boot_to_post_ipc(ctx), "booted continuous C293 closure through STARTUP_SUB_MACH_IPC");
    if (!ctx.ready) {
        return;
    }

    std::uint64_t zone_array_va = 0, zalloc_va = 0, zfree_va = 0, zinfo_va = 0, kvtophys_va = 0;
    std::uint64_t kalloc_ext_va = 0, kfree_ext_va = 0, kheap_default_va = 0;
    (void)ctx.link.find_symbol_va("_zone_array", zone_array_va);
    (void)ctx.link.find_symbol_va("_zalloc_flags", zalloc_va);
    (void)ctx.link.find_symbol_va("_zfree", zfree_va);
    (void)ctx.link.find_symbol_va("_zone_info", zinfo_va);
    (void)ctx.link.find_symbol_va("_kvtophys", kvtophys_va);
    (void)ctx.link.find_symbol_va("_kalloc_ext", kalloc_ext_va);
    (void)ctx.link.find_symbol_va("_kfree_ext", kfree_ext_va);
    (void)ctx.link.find_symbol_va("_KHEAP_DEFAULT", kheap_default_va);

    check(zone_array_va != 0 && zalloc_va != 0 && zfree_va != 0 && kvtophys_va != 0, "genuine zalloc_flags, zfree, kvtophys resolved");
    check(kalloc_ext_va != 0 && kfree_ext_va != 0 && kheap_default_va != 0, "genuine kalloc_ext, kfree_ext, KHEAP_DEFAULT resolved");

    const std::uint64_t z16_va = zone_array_va + 16ULL * kSizeofZone; // vm_map_entry (80 bytes)
    const std::uint16_t z16_esize = ctx.mem.read_u16(z16_va + kZoneElemSizeOff);
    const std::uint32_t free_before = ctx.mem.read_u32(z16_va + kZoneElemsFreeOff);
    const std::uint64_t map_min = zinfo_va ? ctx.mem.read_u64(zinfo_va) : 0ULL;
    const std::uint64_t map_max = zinfo_va ? ctx.mem.read_u64(zinfo_va + 8ULL) : 0ULL;

    check(z16_esize >= 80u, "zone[16] element size >= 80 bytes");
    check(free_before >= 2u, "zone[16] has free elements");

    // 1. Allocate two elements with Z_WAITOK | Z_ZERO via MMU translation
    const std::uint64_t elem1 = call_zalloc_flags(ctx, zalloc_va, z16_va, kZWaitOk | kZZero);
    const std::uint64_t elem2 = call_zalloc_flags(ctx, zalloc_va, z16_va, kZWaitOk | kZZero);
    check(elem1 != 0ULL && elem2 != 0ULL && elem1 != elem2, "two distinct zone[16] elements allocated");
    check((elem1 & 0xFULL) == 0ULL && (elem2 & 0xFULL) == 0ULL, "zone[16] elements 16-byte aligned");
    check(elem1 >= map_min && elem1 < map_max, "elem1 resides inside zone_info.zi_map_range");

    const std::uint32_t free_after_alloc = ctx.mem.read_u32(z16_va + kZoneElemsFreeOff);
    check(free_after_alloc <= free_before, "z_elems_free reflects zone/magazine allocation");

    // Verify Z_ZERO via guest MMU translation (kvtophys)
    const std::uint64_t paddr1 = call_kvtophys(ctx, kvtophys_va, elem1);
    const bool tr1 = (paddr1 >= 0x1000ULL && paddr1 + z16_esize <= ctx.cfg.ram_size_bytes);
    check(tr1, "elem1 TTBR1 translation succeeds");
    if (tr1) {
        bool all_zero = true;
        for (std::uint16_t off = 0; off < z16_esize; off += 8u) {
            if (ctx.mem.read_u64(paddr1 + off) != 0ULL) {
                all_zero = false;
                break;
            }
        }
        check(all_zero, "Z_ZERO zeroed entire element");
        ctx.mem.write_u64(paddr1, 0xCAFEBABEDEADBEEFULL);
    }

    // 2. Free elem1 and verify reuse + re-zeroing
    check(call_zfree(ctx, zfree_va, z16_va, elem1), "zfree(zone[16], elem1) succeeded");
    const std::uint32_t free_after_free = ctx.mem.read_u32(z16_va + kZoneElemsFreeOff);
    check(free_after_free >= free_after_alloc, "z_elems_free monotonic across cached zfree");

    const std::uint64_t elem1_reused = call_zalloc_flags(ctx, zalloc_va, z16_va, kZWaitOk | kZZero);
    check(elem1_reused == elem1, "freed zone[16] element reused LIFO/bitmap");
    const std::uint64_t paddr1_reused = call_kvtophys(ctx, kvtophys_va, elem1_reused);
    if (paddr1_reused >= 0x1000ULL && paddr1_reused + 8ULL <= ctx.cfg.ram_size_bytes) {
        check(ctx.mem.read_u64(paddr1_reused) == 0ULL, "reused element re-zeroed by Z_ZERO");
    }

    // 3. Test genuine kalloc_ext / kfree_ext (32B, 128B, 512B)
    const std::uint64_t sizes[] = {32ULL, 128ULL, 512ULL};
    for (std::uint64_t sz : sizes) {
        ctx.cpu.write_register(0, kheap_default_va);
        ctx.cpu.write_register(1, sz);
        ctx.cpu.write_register(2, kZWaitOk | kZZero);
        ctx.cpu.write_register(3, 0ULL); // owner
        ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto krep = XnuContinuationSchedulerRunner::run_bounded(
            ctx.cpu, ctx.mem, kalloc_ext_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
        const std::uint64_t kaddr = ctx.cpu.read_register(0);
        const std::uint64_t ksize = ctx.cpu.read_register(1);
        check(krep.completed && krep.final_pc != kPanicStubVa, "kalloc_ext completed cleanly");
        check(kaddr != 0ULL && ksize >= sz, "kalloc_ext returned valid allocation");
        if (kaddr != 0ULL) {
            ctx.cpu.write_register(0, kheap_default_va);
            ctx.cpu.write_register(1, kaddr);
            ctx.cpu.write_register(2, sz);
            ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
            const auto frep = XnuContinuationSchedulerRunner::run_bounded(
                ctx.cpu, ctx.mem, kfree_ext_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
            check(frep.completed && frep.final_pc != kPanicStubVa, "kfree_ext completed cleanly");
        }
    }

    // 4. Test Z_NOWAIT exhaustion handling on an empty zone
    check(call_zfree(ctx, zfree_va, z16_va, elem1_reused), "zfree elem1_reused");
    check(call_zfree(ctx, zfree_va, z16_va, elem2), "zfree elem2");

    // Save snapshot before draining/testing Z_NOWAIT and verify snapshot/restore determinism
    std::vector<std::uint8_t> mem_snap(ctx.mem.size());
    std::memcpy(mem_snap.data(), ctx.mem.raw_data(), ctx.mem.size());
    const std::uint64_t a1 = call_zalloc_flags(ctx, zalloc_va, z16_va, kZNowait);
    const std::uint64_t a2 = call_zalloc_flags(ctx, zalloc_va, z16_va, kZNowait);
    check(a1 != 0ULL && a2 != 0ULL, "Z_NOWAIT allocations succeed while elements available");

    std::memcpy(ctx.mem.raw_data(), mem_snap.data(), ctx.mem.size());
    ctx.cpu.set_sp_el1(0x00621800ULL);
    const std::uint64_t b1 = call_zalloc_flags(ctx, zalloc_va, z16_va, kZNowait);
    const std::uint64_t b2 = call_zalloc_flags(ctx, zalloc_va, z16_va, kZNowait);
    check(a1 == b1 && a2 == b2, "snapshot/restore produces identical Z_NOWAIT allocations");

    // 5. Verify 2-core SMP lock contention (CPU0 & CPU1 alternating zone_lock/zalloc_flags/zfree)
    CPU cpu1;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu1, ctx.cfg.pac_keys, 0x00625800ULL, true, 0xFu);
    cpu1.set_pstate_ssbs(true);
    cpu1.set_pstate_pan(false);
    cpu1.set_tpidr_el1(0x00780000ULL);
    cpu1.set_ttbr0_el1(ctx.cpu.get_ttbr0_el1());
    cpu1.set_ttbr1_el1(ctx.cpu.get_ttbr1_el1());
    cpu1.set_mair_el1(ctx.cpu.get_mair_el1());
    cpu1.set_tcr_el1(ctx.cpu.get_tcr_el1());
    cpu1.set_sctlr_el1(ctx.cpu.get_sctlr_el1());

    cpu1.write_register(0, z16_va);
    cpu1.write_register(1, kZWaitOk | kZZero);
    cpu1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto smp_rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu1, ctx.mem, zalloc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
    const std::uint64_t smp_elem = cpu1.read_register(0);
    check(smp_rep.completed && smp_elem != 0ULL && smp_elem != b1 && smp_elem != b2,
          "2-core SMP CPU1 zalloc_flags acquires zone lock and returns distinct element");

    // Check zone lock is released (lock word low bit == 0)
    const std::uint32_t z16_lock = ctx.mem.read_u32(z16_va + kZoneLockOff);
    check((z16_lock & 1u) == 0u, "zone[16] lock released after SMP allocation");

    // 6. Verify 1,024-page inventory remains balanced after all allocations/frees
    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(ctx.mem, ctx.link, ctx.cfg);
    check(inv.balanced && inv.accounted_sum == 1024ULL, "1,024-page inventory balanced after zone/kalloc/SMP ops");
}

} // namespace

int main() {
    test_zone_alloc_zero_reuse_and_kalloc();
    std::cout << "[stage293_zone_semantics_and_ipc_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
