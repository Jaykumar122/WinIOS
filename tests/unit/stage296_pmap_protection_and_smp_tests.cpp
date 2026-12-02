#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/smp_cluster.h"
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

void test_ttbr1_ro_zone_permissions_and_pmap_ro_memcpy() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c296_closure = true;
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
          "C296 pmap protection closure staged");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t pmap_enter_va = 0, ro_memcpy_va = 0, ro_bzero_va = 0, kpmap_va = 0;
    (void)link.find_symbol_va("_pmap_enter_options", pmap_enter_va);
    (void)link.find_symbol_va("_pmap_ro_zone_memcpy", ro_memcpy_va);
    (void)link.find_symbol_va("_pmap_ro_zone_bzero", ro_bzero_va);
    (void)link.find_symbol_va("_kernel_pmap", kpmap_va);
    check(pmap_enter_va != 0 && ro_memcpy_va != 0 && ro_bzero_va != 0,
          "pmap_enter_options, pmap_ro_zone_memcpy, pmap_ro_zone_bzero resolved");

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };

    // Map VA 0xFFFFFE0000900000ULL -> PA PN 0x240 (0x00900000) as VM_PROT_READ (1)
    constexpr std::uint64_t kRoVa = 0xFFFFFE0000900000ULL;
    constexpr std::uint64_t kRoPa = 0x00900000ULL;
    mem.write_u64(kRoPa, 0x1122334455667788ULL);

    cpu.write_register(0, kpmap_va ? mem.read_u64(kpmap_va) : 0ULL);
    cpu.write_register(1, kRoVa);
    cpu.write_register(2, 0x240ULL); // PN 0x240
    cpu.write_register(3, 1ULL);     // VM_PROT_READ (RO, NX)
    cpu.write_register(4, 0ULL);
    cpu.write_register(5, 0ULL);
    cpu.write_register(6, 0ULL);
    cpu.write_register(7, 0ULL);
    check(call0(pmap_enter_va, 50000u).completed, "_pmap_enter_options mapped RO TTBR1 page");

    // Verify EL1 read succeeds via TTBR1, EL1 write faults with Level 3 Permission Fault (0x9600004F)
    constexpr std::uint64_t kProbeCode = 0x00404000ULL;
    mem.write_u32(kProbeCode + 0x00u, 0xF9400001u); // LDR X1, [X0]
    mem.write_u32(kProbeCode + 0x04u, 0xD65F03C0u); // RET
    cpu.write_register(0, kRoVa);
    check(call0(kProbeCode, 500u).completed && cpu.read_register(1) == 0x1122334455667788ULL,
          "EL1 read from RO TTBR1 page succeeded");

    constexpr std::uint64_t kWriteCode = 0x00404100ULL;
    mem.write_u32(kWriteCode + 0x00u, 0xF9000001u); // STR X1, [X0]
    mem.write_u32(kWriteCode + 0x04u, 0xD65F03C0u); // RET
    cpu.write_register(0, kRoVa);
    cpu.write_register(1, 0xDEADBEEFCAFEBABEULL);
    const auto r_wr = call0(kWriteCode, 500u);
    check(!r_wr.completed && r_wr.hit_trapped_exception && cpu.get_esr_el1() == 0x9600004Fu,
          "direct EL1 write to RO TTBR1 page trapped with ESR=0x9600004F (L3 permission fault)");

    // Clear trapped state and verify _pmap_ro_zone_memcpy & _pmap_ro_zone_bzero via TTBR1 PA walk
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);

    constexpr std::uint64_t kSrcBuf = 0x00790500ULL;
    mem.write_u64(kSrcBuf, 0xCAFEBABE12345678ULL);
    cpu.write_register(0, 0ULL);      // zid
    cpu.write_register(1, kRoVa);     // elem
    cpu.write_register(2, 8ULL);      // offset
    cpu.write_register(3, kSrcBuf);   // new_data
    cpu.write_register(4, 8ULL);      // size
    check(call0(ro_memcpy_va, 5000u).completed && mem.read_u64(kRoPa + 8ULL) == 0xCAFEBABE12345678ULL,
          "_pmap_ro_zone_memcpy updated RO TTBR1 page via PA walk");

    cpu.write_register(0, 0ULL);
    cpu.write_register(1, kRoVa);
    cpu.write_register(2, 8ULL);
    cpu.write_register(3, 8ULL);
    check(call0(ro_bzero_va, 5000u).completed && mem.read_u64(kRoPa + 8ULL) == 0ULL,
          "_pmap_ro_zone_bzero zeroed RO TTBR1 page via PA walk");
}

void test_smp_2core_percpu_crypto_and_replay() {
    auto run_smp = []() -> std::vector<std::uint64_t> {
        winios::SMPCluster cluster(2u, 0x01000000ULL);
        auto& mem = cluster.get_memory();
        XnuRunnerConfig base_cfg;

        // Per-CPU kmem RNG contexts at 0x00791000 (core 0) and 0x00792000 (core 1)
        for (std::uint32_t c = 0u; c < 2u; ++c) {
            const std::uint64_t ctx = 0x00791000ULL + c * 0x1000ULL;
            mem.write_u64(ctx, 0x1000ULL + c * 0x100ULL);
            const std::uint64_t code = 0x00430000ULL + c * 0x1000ULL;
            // Read ctx, increment with DMB ISH, store back, halt
            mem.write_u32(code + 0x00u, 0xD2800000u | (static_cast<std::uint32_t>((ctx & 0xFFFFu) << 5u))); // MOVZ X0, #lo
            mem.write_u32(code + 0x04u, 0xF2A00000u | (static_cast<std::uint32_t>(((ctx >> 16u) & 0xFFFFu) << 5u))); // MOVK X0, #hi, LSL #16
            mem.write_u32(code + 0x08u, 0xF9400001u); // LDR X1, [X0]
            mem.write_u32(code + 0x0Cu, 0x91000421u); // ADD X1, X1, #1
            mem.write_u32(code + 0x10u, 0xD5033BBFu); // DMB ISH
            mem.write_u32(code + 0x14u, 0xF9000001u); // STR X1, [X0]
            mem.write_u32(code + 0x18u, 0x14000000u); // B .

            auto& core = cluster.get_core(c);
            XnuContinuationSchedulerRunner::configure_arm64e_cpu(
                core, base_cfg.pac_keys, 0x00621800ULL + c * 0x2000ULL, true, 0xFu);
            XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(core, mem, 16u, false);
            if (c == 0u) {
                cluster.initialize_core(0u, code);
            } else {
                cluster.start_secondary_core(c, code);
            }
        }
        cluster.run_deterministic(40u);
        return {mem.read_u64(0x00791000ULL), mem.read_u64(0x00792000ULL)};
    };

    const auto r1 = run_smp();
    const auto r2 = run_smp();
    check(r1[0] == 0x1001ULL && r1[1] == 0x1101ULL,
          "2-core SMP per-CPU kmem RNG contexts updated independently with DMB ISH");
    check(r1 == r2, "2-core SMP per-CPU crypto state deterministic across replay");
}

} // namespace

int main() {
    test_ttbr1_ro_zone_permissions_and_pmap_ro_memcpy();
    test_smp_2core_percpu_crypto_and_replay();
    std::cout << "[stage296_pmap_protection_and_smp_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
