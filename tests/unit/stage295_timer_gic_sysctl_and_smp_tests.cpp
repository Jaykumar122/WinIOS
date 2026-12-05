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

void test_arm64_timer_and_gicv3_ppi27() {
    winios::SMPCluster cluster(1u, 0x01000000ULL);
    auto& mem = cluster.get_memory();
    auto& cpu = cluster.get_core(0u);
    auto& gic = cluster.get_gic();

    constexpr std::uint64_t kVbar = 0x00400000ULL;
    constexpr std::uint64_t kCode = 0x00402000ULL;
    constexpr std::uint64_t kFiqVec = kVbar + 0x300ULL;
    XnuRunnerConfig base_cfg;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(
        cpu, base_cfg.pac_keys, 0x00621800ULL, true, 0x0u); // DAIF=0 (FIQ unmasked)
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, false);

    // GICv3 Group 0 FIQ for PPI 27 (CNTV Virtual Timer)
    gic.write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x3ULL, 4u);
    gic.write_mmio(winios::GICv3::kGicrBase + 0x10100ULL, (1ULL << 27u), 4u);
    gic.write_icc_pmr(0xFFu, 0u);
    gic.write_icc_igrpen0(1u, 0u);

    // FIQ handler at VBAR+0x300: disable CNTV_CTL_EL0 (X9=0), set X10=0xCAFE, RET (via ERET or sentinel)
    mem.write_u32(kFiqVec + 0x00u, 0xD2800009u); // MOVZ X9, #0
    mem.write_u32(kFiqVec + 0x04u, 0xD51BE329u); // MSR CNTV_CTL_EL0, X9
    mem.write_u32(kFiqVec + 0x08u, 0xD2995FC0u); // MOVZ X0, #0xCAFE
    mem.write_u32(kFiqVec + 0x0Cu, 0x14000000u); // B . (halt marker)

    // Code at kCode:
    //   MRS X1, CNTFRQ_EL0
    //   MRS X2, CNTVCT_EL0
    //   ADD X3, X2, #40
    //   MSR CNTV_CVAL_EL0, X3
    //   MOVZ X4, #1
    //   MSR CNTV_CTL_EL0, X4
    //   MRS X5, CNTVCT_EL0
    //   loop: B loop (waits for FIQ)
    mem.write_u32(kCode + 0x00u, 0xD53BE001u); // MRS X1, CNTFRQ_EL0
    mem.write_u32(kCode + 0x04u, 0xD53BE042u); // MRS X2, CNTVCT_EL0
    mem.write_u32(kCode + 0x08u, 0x9100A043u); // ADD X3, X2, #40
    mem.write_u32(kCode + 0x0Cu, 0xD51BE343u); // MSR CNTV_CVAL_EL0, X3
    mem.write_u32(kCode + 0x10u, 0xD2800024u); // MOVZ X4, #1
    mem.write_u32(kCode + 0x14u, 0xD51BE324u); // MSR CNTV_CTL_EL0, X4
    mem.write_u32(kCode + 0x18u, 0xD53BE045u); // MRS X5, CNTVCT_EL0
    mem.write_u32(kCode + 0x1Cu, 0x14000000u); // B .

    cluster.initialize_core(0u, kCode);
    cpu.set_vbar_el1(kVbar);
    cpu.set_daif(0x0u);
    for (int i = 0; i < 7; ++i) {
        cluster.step_round_robin();
    }
    check(cpu.read_register(1) == 24000000ULL, "CNTFRQ_EL0 == 24000000ULL (24 MHz)");
    check(cpu.read_register(5) > cpu.read_register(2), "CNTVCT_EL0 advances monotonically");
    check(cluster.get_virtual_time().get_virt_timer(0u).enable, "CNTV_CTL_EL0.ENABLE == 1");
    check(!gic.evaluate(1u, 0ULL, 0u).has_interrupt, "PPI 27 not pending before CNTV_CVAL_EL0 deadline");

    bool fiq_hit = false;
    for (int i = 0; i < 200; ++i) {
        cluster.step_round_robin();
        if (cpu.get_program_counter() == kFiqVec + 0x0Cu) {
            fiq_hit = true;
            break;
        }
    }
    check(fiq_hit, "CNTV_CVAL_EL0 expiration delivered GICv3 PPI 27 FIQ to VBAR+0x300");
    check(cpu.read_register(0) == 0xCAFEULL, "FIQ handler executed and set X0=0xCAFE");
    check(!cluster.get_virtual_time().get_virt_timer(0u).enable, "FIQ handler cleared CNTV_CTL_EL0.ENABLE");
}

void test_smp_2core_clock_timer_and_replay() {
    auto run_2core = []() -> std::vector<std::uint64_t> {
        winios::SMPCluster cluster(2u, 0x01000000ULL);
        auto& mem = cluster.get_memory();
        auto& gic = cluster.get_gic();
        gic.write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x3ULL, 4u);
        XnuRunnerConfig base_cfg;
        for (std::uint32_t c = 0u; c < 2u; ++c) {
            auto& core = cluster.get_core(c);
            XnuContinuationSchedulerRunner::configure_arm64e_cpu(
                core, base_cfg.pac_keys, 0x00621800ULL + c * 0x2000ULL, true, 0x0u);
            XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(core, mem, 16u, false);
            gic.write_mmio(winios::GICv3::kGicrBase + c * 0x20000ULL + 0x10100ULL, (1ULL << 27u), 4u);
            gic.write_icc_pmr(0xFFu, c);
            gic.write_icc_igrpen0(1u, c);
            const std::uint64_t vbar = 0x00410000ULL + c * 0x2000ULL;
            mem.write_u32(vbar + 0x300u + 0x00u, 0xD2800009u); // MOVZ X9, #0
            mem.write_u32(vbar + 0x300u + 0x04u, 0xD51BE329u); // MSR CNTV_CTL_EL0, X9
            mem.write_u32(vbar + 0x300u + 0x08u, 0xD53BE04Au); // MRS X10, CNTVCT_EL0
            mem.write_u32(vbar + 0x300u + 0x0Cu, 0x14000000u); // B .
            const std::uint64_t code = 0x00420000ULL + c * 0x1000ULL;
            mem.write_u32(code + 0x00u, 0xD53BE001u); // MRS X1, CNTFRQ_EL0
            mem.write_u32(code + 0x04u, 0xD53BE042u); // MRS X2, CNTVCT_EL0
            mem.write_u32(code + 0x08u, c == 0u ? 0x9100A043u : 0x91014043u); // ADD X3, X2, #40 or #80
            mem.write_u32(code + 0x0Cu, 0xD51BE343u); // MSR CNTV_CVAL_EL0, X3
            mem.write_u32(code + 0x10u, 0xD2800024u); // MOVZ X4, #1
            mem.write_u32(code + 0x14u, 0xD51BE324u); // MSR CNTV_CTL_EL0, X4
            mem.write_u32(code + 0x18u, 0x14000000u); // B .
            if (c == 0u) {
                cluster.initialize_core(0u, code);
            } else {
                cluster.start_secondary_core(c, code);
            }
            core.set_vbar_el1(vbar);
            core.set_daif(0x0u);
        }

        cluster.run_deterministic(240u);
        return {
            cluster.get_core(0u).read_register(1),
            cluster.get_core(1u).read_register(1),
            cluster.get_core(0u).read_register(10),
            cluster.get_core(1u).read_register(10),
            cluster.get_core(0u).get_program_counter(),
            cluster.get_core(1u).get_program_counter(),
        };
    };

    const auto r1 = run_2core();
    const auto r2 = run_2core();
    check(r1[0] == 24000000ULL && r1[1] == 24000000ULL, "2-core SMP CNTFRQ_EL0 == 24000000 on both cores");
    check(r1[2] > 0ULL && r1[3] > r1[2], "2-core SMP independent CNTV deadlines fired in staggered order");
    check(r1 == r2, "2-core SMP timer/GICv3 execution deterministic across replay");
}

void test_c295_sysctl_registration_and_regression() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c295_closure = true;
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
          "C295 regression closure staged");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t rt_early_va = 0, ksboot_va = 0, kboot_va = 0, kinit_upto_va = 0, cur_ptr_va = 0;
    std::uint64_t host_priv_va = 0, sysctl_children_va = 0;
    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kernel_startup_initialize_upto", kinit_upto_va);
    (void)link.find_symbol_va("_startup_entry_cur", cur_ptr_va);
    (void)link.find_symbol_va("_host_priv_self", host_priv_va);
    (void)link.find_symbol_va("_sysctl__children", sysctl_children_va);

    auto call0 = [&](std::uint64_t va, std::uint32_t max_steps) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
    };

    check(call0(rt_early_va, 200000u).completed, "rtclock_early_init completed");
    check(call0(ksboot_va, 500000u).completed, "kernel_startup_bootstrap completed");
    (void)call0(kboot_va, 10000000u);

    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    if (cur_ptr_va != 0) {
        const std::uint64_t cur = mem.read_u64(cur_ptr_va);
        if (cur >= 0x1000ULL && cur + 24ULL <= cfg.ram_size_bytes && mem.read_u32(cur) == 14u) {
            mem.write_u64(cur_ptr_va, cur + 24ULL);
        }
    }
    cpu.write_register(0, 15ULL); // STARTUP_SUB_SYSCTL
    check(call0(kinit_upto_va, 2000000u).completed, "STARTUP_SUB_SYSCTL completed in C295 regression");

    // Verify genuine SYSCTL OIDs registered into _sysctl__children or parent slots
    const std::uint64_t root_first = sysctl_children_va ? mem.read_u64(sysctl_children_va) : 0ULL;
    const std::uint64_t kern_first = mem.read_u64(0x00785B00ULL); // _sysctl__kern_children
    check(root_first != 0ULL || kern_first != 0ULL, "SYSCTL OID list populated after STARTUP_SUB_SYSCTL");

    // C294 Mach IPC regression: _host_priv_self returns non-null port
    check(host_priv_va != 0 && call0(host_priv_va, 50000u).completed && cpu.read_register(0) != 0ULL,
          "C294 regression: genuine _host_priv_self returns non-null port");
}

} // namespace

int main() {
    test_arm64_timer_and_gicv3_ppi27();
    test_smp_2core_clock_timer_and_replay();
    test_c295_sysctl_registration_and_regression();
    std::cout << "[stage295_timer_gic_sysctl_and_smp_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
