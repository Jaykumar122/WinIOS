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

void test_pac_tamper_on_crypto_and_startup_entries() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c297_closure = true;

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "C297 closure staged for PAC integrity tests");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t pe_init_iokit_va = 0, ctx_sz_va = 0;
    (void)link.find_symbol_va("_PE_init_iokit", pe_init_iokit_va);
    (void)link.find_symbol_va("_crypto_random_kmem_ctx_size", ctx_sz_va);

    auto call0 = [&](std::uint64_t va) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 50000u, {kPanicStubVa});
    };

    check(call0(pe_init_iokit_va).completed, "registered PAC-signed crypto table");
    check(cpu.get_pstate_pan() && cpu.get_pstate_ssbs(), "PSTATE PAN and SSBS preserved");

    // Tamper g_crypto_funcs + 0x150 (ctx_size callback)
    const std::uint64_t orig = mem.read_u64(0x00790150ULL);
    mem.write_u64(0x00790150ULL, orig ^ 0x0001000000000000ULL);
    const auto r_tamper = call0(ctx_sz_va);
    const std::uint32_t ec = static_cast<std::uint32_t>((cpu.get_esr_el1() >> 26u) & 0x3Fu);
    check(!r_tamper.completed && r_tamper.hit_trapped_exception && ec == 0x1Cu,
          "tampered g_crypto_funcs callback trapped with ARM64e PAC fault EC=0x1C");
    check(cpu.get_pstate_pan(), "PSTATE PAN enforced across PAC trap exception entry");
}

void test_ttbr1_ro_zone_protection_post_lockdown() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c297_closure = true;

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "C297 closure staged for TTBR1 RO-zone tests");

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

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };

    constexpr std::uint64_t kRoVa = 0xFFFFFE0000900000ULL;
    constexpr std::uint64_t kRoPa = 0x00900000ULL;
    mem.write_u64(kRoPa, 0xAABBCCDDEEFF0011ULL);

    cpu.write_register(0, kpmap_va ? mem.read_u64(kpmap_va) : 0ULL);
    cpu.write_register(1, kRoVa);
    cpu.write_register(2, 0x240ULL);
    cpu.write_register(3, 1ULL); // VM_PROT_READ
    cpu.write_register(4, 0ULL);
    cpu.write_register(5, 0ULL);
    cpu.write_register(6, 0ULL);
    cpu.write_register(7, 0ULL);
    check(call0(pmap_enter_va, 50000u).completed, "_pmap_enter_options mapped RO TTBR1 page");

    constexpr std::uint64_t kWriteCode = 0x00404100ULL;
    mem.write_u32(kWriteCode + 0x00u, 0xF9000001u); // STR X1, [X0]
    mem.write_u32(kWriteCode + 0x04u, 0xD65F03C0u); // RET
    cpu.write_register(0, kRoVa);
    cpu.write_register(1, 0xDEADBEEFCAFEBABEULL);
    const auto r_wr = call0(kWriteCode, 500u);
    check(!r_wr.completed && r_wr.hit_trapped_exception && cpu.get_esr_el1() == 0x9600004Fu,
          "direct EL1 write to RO TTBR1 page trapped with ESR=0x9600004F");

    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);

    constexpr std::uint64_t kSrcBuf = 0x00790500ULL;
    mem.write_u64(kSrcBuf, 0x1122334455667788ULL);
    cpu.write_register(0, 0ULL);
    cpu.write_register(1, kRoVa);
    cpu.write_register(2, 8ULL);
    cpu.write_register(3, kSrcBuf);
    cpu.write_register(4, 8ULL);
    check(call0(ro_memcpy_va, 5000u).completed && mem.read_u64(kRoPa + 8ULL) == 0x1122334455667788ULL,
          "_pmap_ro_zone_memcpy updated RO TTBR1 page via 4-level PA walk");

    cpu.write_register(0, 0ULL);
    cpu.write_register(1, kRoVa);
    cpu.write_register(2, 8ULL);
    cpu.write_register(3, 8ULL);
    check(call0(ro_bzero_va, 5000u).completed && mem.read_u64(kRoPa + 8ULL) == 0ULL,
          "_pmap_ro_zone_bzero zeroed RO TTBR1 page via 4-level PA walk");
}

void test_smp_2core_lockdown_and_deterministic_replay() {
    auto run_smp = []() -> std::vector<std::uint64_t> {
        winios::SMPCluster cluster(2u, 0x01000000ULL);
        auto& mem = cluster.get_memory();
        XnuRunnerConfig base_cfg;

        for (std::uint32_t c = 0u; c < 2u; ++c) {
            const std::uint64_t slot = 0x00791800ULL + c * 0x1000ULL;
            mem.write_u64(slot, 0x2000ULL + c * 0x100ULL);
            const std::uint64_t code = 0x00430000ULL + c * 0x1000ULL;
            mem.write_u32(code + 0x00u, 0xD2800000u | (static_cast<std::uint32_t>((slot & 0xFFFFu) << 5u)));
            mem.write_u32(code + 0x04u, 0xF2A00000u | (static_cast<std::uint32_t>(((slot >> 16u) & 0xFFFFu) << 5u)));
            mem.write_u32(code + 0x08u, 0xF9400001u); // LDR X1, [X0]
            mem.write_u32(code + 0x0Cu, 0x91000421u); // ADD X1, X1, #1
            mem.write_u32(code + 0x10u, 0xD5033B9Fu); // DSB ISH
            mem.write_u32(code + 0x14u, 0xD5033FDFu); // ISB
            mem.write_u32(code + 0x18u, 0xF9000001u); // STR X1, [X0]
            mem.write_u32(code + 0x1Cu, 0x14000000u); // B .

            auto& core = cluster.get_core(c);
            XnuContinuationSchedulerRunner::configure_arm64e_cpu(
                core, base_cfg.pac_keys, 0x00621800ULL + c * 0x2000ULL, true, 0xFu);
            core.set_pstate_ssbs(true);
            core.set_pstate_pan(true);
            XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(core, mem, 16u, false);
            if (c == 0u) {
                cluster.initialize_core(0u, code);
            } else {
                cluster.start_secondary_core(c, code);
            }
        }
        cluster.run_deterministic(40u);
        return {mem.read_u64(0x00791800ULL), mem.read_u64(0x00792800ULL)};
    };

    const auto r1 = run_smp();
    const auto r2 = run_smp();
    check(r1[0] == 0x2001ULL && r1[1] == 0x2101ULL,
          "2-core SMP lockdown/barriers updated per-CPU state independently");
    check(r1 == r2, "2-core SMP lockdown state deterministic across replay");
}

} // namespace

int main() {
    test_pac_tamper_on_crypto_and_startup_entries();
    test_ttbr1_ro_zone_protection_post_lockdown();
    test_smp_2core_lockdown_and_deterministic_replay();
    std::cout << "[stage297_pac_pmap_and_smp_security_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
