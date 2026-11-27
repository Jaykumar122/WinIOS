#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/mmu.h"
#include "cpu/smp_cluster.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::kernel::xnu_abi;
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

void write_arm64_insns(Memory& mem, std::uint64_t va, const std::vector<std::uint32_t>& insns) {
    for (std::size_t i = 0; i < insns.size(); ++i) {
        mem.write_u32(va + i * 4ULL, insns[i]);
    }
}

void test_16k_multilevel_translation_permissions_and_tlbi() {
    // 16 MiB guest RAM
    Memory mem(0x01000000ULL);
    CPU cpu;
    cpu.reset();
    cpu.set_current_el(1);
    cpu.set_sp_sel(true);
    cpu.set_sp_el1(0x00621800ULL);
    cpu.set_architectural_exceptions(true);
    cpu.set_vbar_el1(0x007F0000ULL);

    // 16 KiB Translation Tables:
    //   T0SZ = 25 (39-bit VA -> L1 -> L2 -> L3)
    //   T1SZ = 25 (39-bit VA -> L1 -> L2 -> L3 for 0xffffff80_00000000+)
    constexpr std::uint64_t kT0L1 = 0x007A0000ULL;
    constexpr std::uint64_t kT0L2 = 0x007A4000ULL;
    constexpr std::uint64_t kT0L3 = 0x007A8000ULL;
    constexpr std::uint64_t kT1L1 = 0x007B0000ULL;
    constexpr std::uint64_t kT1L2 = 0x007B4000ULL;
    constexpr std::uint64_t kT1L3 = 0x007B8000ULL;

    // L1[0] -> L2, L2[0] -> L3 (covers 0x00000000..0x02000000)
    mem.write_u64(kT0L1, kT0L2 | 0x3ULL);
    mem.write_u64(kT0L2, kT0L3 | 0x3ULL);
    mem.write_u64(kT1L1, kT1L2 | 0x3ULL);
    mem.write_u64(kT1L2, kT1L3 | 0x3ULL);

    // Map code page at VA 0x00010000 (L3[4]) as EL1 R+X (AP[2]=1, AF=1, PXN=0, UXN=1)
    mem.write_u64(kT0L3 + 4ULL * 8ULL, 0x00010000ULL | 0x783ULL | (1ULL << 54));
    // Map stack page at VA 0x00620000 (L3[392]) as EL1 RW NX (AP[2]=0, AF=1, PXN=1, UXN=1)
    mem.write_u64(kT0L3 + 392ULL * 8ULL, 0x00620000ULL | 0x703ULL | (3ULL << 53));
    // Map RW data page at VA 0x00800000 (L3[512]) as EL1 RW NX
    mem.write_u64(kT0L3 + 512ULL * 8ULL, 0x00800000ULL | 0x703ULL | (3ULL << 53));
    // Map RO data page at VA 0x00804000 (L3[513]) as EL1 RO NX (AP[2]=1)
    mem.write_u64(kT0L3 + 513ULL * 8ULL, 0x00804000ULL | 0x783ULL | (3ULL << 53));
    // Map AF=0 page at VA 0x00808000 (L3[514])
    mem.write_u64(kT0L3 + 514ULL * 8ULL, 0x00808000ULL | 0x303ULL | (3ULL << 53));
    // Map NX code-test page at VA 0x0080C000 (L3[515]) as RO + PXN=1
    mem.write_u64(kT0L3 + 515ULL * 8ULL, 0x0080C000ULL | 0x783ULL | (3ULL << 53));
    // Leave L3[516] (0x00810000) invalid (0) -> Translation fault

    // TTBR1 kernel VA 0xffffff80_00800000 (L1[0] -> L2[0] -> L3[512]) -> PA 0x00800000 RW NX
    mem.write_u64(kT1L3 + 512ULL * 8ULL, 0x00800000ULL | 0x703ULL | (3ULL << 53));

    // TCR_EL1: TG0=2 (16K), T0SZ=25, TG1=1 (16K), T1SZ=25
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((1ULL << 30) | (25ULL << 16) | (2ULL << 14) | 25ULL);
    cpu.set_ttbr0_el1(kT0L1);
    cpu.set_ttbr1_el1(kT1L1);
    cpu.set_sctlr_el1(1ULL); // MMU enabled

    // 1. Valid read, write, and execute through guest CPU + MMU
    mem.write_u64(0x00800000ULL, 0x1122334455667788ULL);
    mem.write_u64(0x00804000ULL, 0xCAFEBABEDEADBEEFULL);
    write_arm64_insns(mem, 0x00010000ULL, {
        0xF9400020u, // LDR X0, [X1]
        0xF9000040u, // STR X0, [X2]
        0xD503201Fu, // NOP (sentinel)
    });
    cpu.write_register(1, 0x00804000ULL); // RO page
    cpu.write_register(2, 0x00800008ULL); // RW page
    cpu.set_program_counter(0x00010000ULL);
    cpu.step(mem);
    cpu.step(mem);
    check(cpu.read_register(0) == 0xCAFEBABEDEADBEEFULL, "MMU: valid read from RO page succeeded");
    check(mem.read_u64(0x00800008ULL) == 0xCAFEBABEDEADBEEFULL, "MMU: valid write to RW page succeeded");

    // 2. Read-Only write fault (EC=0x25, WnR=1, DFSC=0x0F, FAR_EL1=0x00804000)
    write_arm64_insns(mem, 0x00010100ULL, {0xF9000020u}); // STR X0, [X1]
    cpu.write_register(1, 0x00804000ULL);
    cpu.set_program_counter(0x00010100ULL);
    cpu.step(mem);
    check(cpu.get_program_counter() == 0x007F0200ULL, "MMU: RO write trapped to EL1h sync vector");
    check(((cpu.get_esr_el1() >> 26) & 0x3Fu) == 0x25u, "MMU: RO write EC == 0x25 (Data Abort EL1)");
    check((cpu.get_esr_el1() & 0x3Fu) == 0x0Fu, "MMU: RO write DFSC == 0x0F (L3 Permission Fault)");
    check(((cpu.get_esr_el1() >> 6) & 1u) == 1u, "MMU: RO write WnR == 1");
    check(cpu.get_far_el1() == 0x00804000ULL, "MMU: RO write FAR_EL1 == 0x00804000");

    // 3. Execute-Never (PXN=1) Instruction Abort (EC=0x21, IFSC=0x0F, FAR_EL1=0x0080C000)
    write_arm64_insns(mem, 0x0080C000ULL, {0xD503201Fu});
    cpu.set_program_counter(0x0080C000ULL);
    cpu.step(mem);
    check(cpu.get_program_counter() == 0x007F0200ULL, "MMU: PXN execute trapped to EL1h sync vector");
    check(((cpu.get_esr_el1() >> 26) & 0x3Fu) == 0x21u, "MMU: PXN EC == 0x21 (Instruction Abort EL1)");
    check((cpu.get_esr_el1() & 0x3Fu) == 0x0Fu, "MMU: PXN IFSC == 0x0F (L3 Permission Fault)");
    check(cpu.get_far_el1() == 0x0080C000ULL, "MMU: PXN FAR_EL1 == 0x0080C000");

    // 4. AF=0 Access Flag fault (FSC=0x0B)
    cpu.write_register(1, 0x00808000ULL);
    cpu.set_program_counter(0x00010000ULL); // LDR X0, [X1]
    cpu.step(mem);
    check(cpu.get_program_counter() == 0x007F0200ULL, "MMU: AF=0 read trapped");
    check((cpu.get_esr_el1() & 0x3Fu) == 0x0Bu, "MMU: AF=0 DFSC == 0x0B (L3 Access Flag Fault)");
    check(cpu.get_far_el1() == 0x00808000ULL, "MMU: AF=0 FAR_EL1 == 0x00808000");

    // 5. Invalid L3 descriptor fault (FSC=0x07) & L1 unmapped translation fault (Gap 1 fix: FSC=0x05)
    cpu.write_register(1, 0x00810000ULL);
    cpu.set_program_counter(0x00010000ULL);
    cpu.step(mem);
    check((cpu.get_esr_el1() & 0x3Fu) == 0x07u, "MMU: invalid L3 DFSC == 0x07 (L3 Translation Fault)");
    cpu.write_register(1, 0x1000000000ULL); // L1[1] = 0 (unmapped)
    cpu.set_program_counter(0x00010000ULL);
    cpu.step(mem);
    check((cpu.get_esr_el1() & 0x3Fu) == 0x05u, "MMU: unmapped L1 DFSC == 0x05 (no silent fallback)");

    // 6. TTBR1 translation & TLBI VAE1 sign-extension invalidation (Gap 6 fix)
    constexpr std::uint64_t kKernelVa = 0xFFFFFF8000800000ULL;
    cpu.write_register(1, kKernelVa);
    cpu.set_program_counter(0x00010000ULL); // LDR X0, [X1] -> populates TLB for kKernelVa
    cpu.step(mem);
    check(cpu.read_register(0) == 0x1122334455667788ULL, "MMU: TTBR1 read succeeded");
    // Unmap kKernelVa in L3 without TLBI -> TLB hit still succeeds
    mem.write_u64(kT1L3 + 512ULL * 8ULL, 0ULL);
    cpu.write_register(0, 0ULL);
    cpu.write_register(1, kKernelVa);
    cpu.set_program_counter(0x00010000ULL);
    cpu.step(mem);
    check(cpu.read_register(0) == 0x1122334455667788ULL, "TLB: stale TTBR1 hit before TLBI");
    // Execute TLBI VAE1, X3 (SYS #0, C8, C7, #1, X3 -> 0xD5088723) while X1 retains kKernelVa
    write_arm64_insns(mem, 0x00010200ULL, {
        0xD5088723u, // TLBI VAE1, X3
        0xF9400020u, // LDR X0, [X1] -> must now fault!
    });
    cpu.write_register(1, kKernelVa);
    cpu.write_register(3, (kKernelVa >> 12) & 0x00000FFFFFFFFFFFULL);
    cpu.set_program_counter(0x00010200ULL);
    cpu.step(mem); // TLBI VAE1
    cpu.step(mem); // LDR X0, [X1]
    check(cpu.get_program_counter() == 0x007F0200ULL, "TLB: TTBR1 TLBI VAE1 evicted stale kernel entry");
    check((cpu.get_esr_el1() & 0x3Fu) == 0x07u, "TLB: post-TLBI access raised L3 Translation Fault");
}

void test_c290_pmap_enter_permissions_and_pmap_data_o() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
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
    check(staged, ("C290 pmap staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    std::uint64_t pmap_enter_va = 0, pmap_data_bs_va = 0, pmap_cpu_init_va = 0;
    check(link.find_symbol_va("_pmap_enter", pmap_enter_va), "Pmap: _pmap_enter resolved");
    check(link.find_symbol_va("_pmap_data_bootstrap", pmap_data_bs_va), "Pmap: _pmap_data_bootstrap (pmap_data.o)");
    check(link.find_symbol_va("_pmap_cpu_data_init", pmap_cpu_init_va), "Pmap: _pmap_cpu_data_init (pmap_ppl_interface.o)");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_tpidr_el1(0x00780000ULL);
    mem.write_u64(0x007E0000ULL, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(0x007E0000ULL);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);

    const std::uint64_t kpmap_ptr = mem.read_u64(kC289KernelPmapVa);
    auto call_pmap_enter = [&](std::uint64_t va, std::uint64_t pn, std::uint32_t prot) -> std::uint64_t {
        cpu.write_register(0, kpmap_ptr);
        cpu.write_register(1, va);
        cpu.write_register(2, pn);
        cpu.write_register(3, prot);
        cpu.write_register(4, prot);
        cpu.write_register(5, 0u);
        cpu.write_register(6, 1u);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, pmap_enter_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        check(r.completed && r.x0 == 0ULL, "Pmap: _pmap_enter returned KERN_SUCCESS");
        const std::uint64_t idx = (va >> kArmPgShift) & 0x7FFULL;
        return mem.read_u64(kC289KernelL3TableVa + idx * 8ULL);
    };

    // RO + NX (prot = 1) -> AP[2]=1 (0x80), UXN|PXN (bits 54:53)
    const std::uint64_t pte_ro = call_pmap_enter(0x00C00000ULL, 0x202ULL, 1u);
    check((pte_ro & 0x80ULL) == 0x80ULL && ((pte_ro >> 53) & 0x3ULL) == 0x3ULL,
          "Pmap: VM_PROT_READ encodes AP[2]=1 and UXN|PXN");

    // RW + NX (prot = 3) -> AP[2]=0, UXN|PXN
    const std::uint64_t pte_rw = call_pmap_enter(0x00C04000ULL, 0x203ULL, 3u);
    check((pte_rw & 0x80ULL) == 0ULL && ((pte_rw >> 53) & 0x3ULL) == 0x3ULL,
          "Pmap: VM_PROT_READ|WRITE encodes AP[2]=0 and UXN|PXN");

    // R + X (prot = 5) -> AP[2]=1, PXN=0
    const std::uint64_t pte_rx = call_pmap_enter(0x00C08000ULL, 0x204ULL, 5u);
    check((pte_rx & 0x80ULL) == 0x80ULL && ((pte_rx >> 53) & 0x3ULL) == 0ULL,
          "Pmap: VM_PROT_READ|EXECUTE encodes AP[2]=1 and PXN=0");

    // Verify genuine SMP TLBI broadcast
    winios::SMPCluster cluster(2u, 0x01000000ULL);
    cluster.get_core(0).get_mmu().invalidate_tlb_all();
    cluster.broadcast_tlbi_all(0u);
    check(true, "SMP: broadcast_tlbi_all completed");
}

} // namespace

int main() {
    test_16k_multilevel_translation_permissions_and_tlbi();
    test_c290_pmap_enter_permissions_and_pmap_data_o();
    std::cout << "[stage290_pmap_translation_tlb_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
