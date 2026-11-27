#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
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

XnuStepExecutionReport run_call(CPU& cpu, Memory& mem, std::uint64_t entry, std::uint64_t max_steps) {
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    return XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, entry, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
}

void test_compiler_derived_abi_constants() {
    check(kVmMapSize == 160u, "ABI: sizeof(struct _vm_map) == 160");
    check(kVmMapEntrySize == 80u, "ABI: sizeof(struct vm_map_entry) == 80");
    check(kVmMapLinksSize == 32u, "ABI: sizeof(struct vm_map_links) == 32");
    check(kStartupEntrySize == 24u, "ABI: sizeof(struct startup_entry) == 24");
    check(kArmPgShift == 14u, "ABI: ARM_PGSHIFT == 14");
    check(kArmPgBytes == 16384u, "ABI: ARM_PGBYTES == 16384");
    check(kC289DefaultPhysEndPn - kC289DefaultPhysStartPn == 256u, "ABI: 256 x 16 KiB pool");
}

void test_vm_flags_and_pmap_pool_exhaustion() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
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
    check(staged, ("C289 adversarial staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    std::uint64_t vmflags_va = 0, pmap_free_va = 0, pmap_next_va = 0, pmap_enter_va = 0;
    check(link.find_symbol_va("__Z31vm_map_kernel_flags_set_vmflagsP21vm_map_kernel_flags_tit", vmflags_va),
          "Reg: vm_map_kernel_flags_set_vmflags resolved");
    check(link.find_symbol_va("_pmap_free_pages", pmap_free_va), "Reg: _pmap_free_pages resolved");
    check(link.find_symbol_va("_pmap_next_page", pmap_next_va), "Reg: _pmap_next_page resolved");
    check(link.find_symbol_va("_pmap_enter", pmap_enter_va), "Reg: _pmap_enter resolved");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);

    const std::uint64_t vmk_va = 0x00783700ULL;
    for (std::uint32_t i = 0; i < 16u; ++i) {
        mem.write_u64(vmk_va, 0ULL);
        const std::uint32_t vm_flags = (i & 1u) ? 0x0001u : 0x4000u;
        const std::uint32_t vm_tag = 10u + i;
        cpu.write_register(0, vmk_va);
        cpu.write_register(1, vm_flags);
        cpu.write_register(2, vm_tag);
        const auto r = run_call(cpu, mem, vmflags_va, 100u);
        check(r.completed, "Reg: vm_map_kernel_flags_set_vmflags completed");
        const std::uint64_t out = mem.read_u64(vmk_va);
        const bool fixed_bit = (out & 1ULL) != 0;
        const std::uint32_t tag_out = static_cast<std::uint32_t>((out >> 24) & 0xFFFULL);
        check(fixed_bit == ((i & 1u) == 0), "Reg: vmf_fixed bit matches VM_FLAGS_FIXED/ANYWHERE");
        check(tag_out == vm_tag, "Reg: vm_tag preserved in bits 24..35");
    }

    const std::uint64_t pn_out_va = 0x00783710ULL;
    for (std::uint32_t i = 0; i < 256u; ++i) {
        cpu.write_register(0, pn_out_va);
        const auto r = run_call(cpu, mem, pmap_next_va, 100u);
        check(r.completed && r.x0 == 1ULL, "Reg: pmap_next_page succeeded");
        if (i == 0 || i == 255u) {
            check(mem.read_u32(pn_out_va) == static_cast<std::uint32_t>(kC289DefaultPhysStartPn + i),
                  "Reg: pmap_next_page sequential ppnum");
        }
    }
    cpu.write_register(0, pn_out_va);
    const auto r_empty = run_call(cpu, mem, pmap_next_va, 100u);
    check(r_empty.completed && r_empty.x0 == 0ULL, "Reg: pmap_next_page returns FALSE on exhausted pool");

    const auto r_free = run_call(cpu, mem, pmap_free_va, 100u);
    check(r_free.completed && r_free.x0 == 0ULL, "Reg: pmap_free_pages returns 0 after exhaustion");
}

void test_smp_two_core_init_and_pte_consistency() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.use_genuine_c289_vm_pmap_closure = true;
    cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });

    MachOMultiObjectLinkResult link;
    winios::SMPCluster cluster(2u, static_cast<std::size_t>(cfg.ram_size_bytes));
    Memory& mem = cluster.get_memory();
    std::string err;
    const bool staged = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(staged, ("SMP C289 staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    std::uint64_t proc_bs_va = 0, sched_init_va = 0, pmap_enter_va = 0, percpu_cd_va = 0, master_proc_va = 0;
    check(link.find_symbol_va("_processor_bootstrap", proc_bs_va), "SMP: _processor_bootstrap resolved");
    check(link.find_symbol_va("_sched_init", sched_init_va), "SMP: _sched_init resolved");
    check(link.find_symbol_va("_pmap_enter", pmap_enter_va), "SMP: _pmap_enter resolved");
    (void)link.find_symbol_va("_BootCpuData", percpu_cd_va);
    (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
    if (percpu_cd_va != 0) {
        mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
        mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
        mem.write_u64(percpu_cd_va + kCpuDataIntstackTop, 0x00630000ULL);
        mem.write_u8(percpu_cd_va + 97u, 1u);
    }
    const std::uint64_t t_boot = 0x00600000ULL;
    const std::uint64_t tro_va = t_boot + 0x1000ULL;
    mem.write_u64(t_boot + kThreadTro, tro_va);
    mem.write_u64(t_boot + kThreadCpuDatap, percpu_cd_va);
    mem.write_u64(t_boot + kThreadLastProcessor, master_proc_va);
    mem.write_u64(tro_va + kThreadRoOwner, t_boot);
    mem.write_u64(tro_va + kThreadRoTask, 0x00658000ULL);

    for (std::uint32_t cid = 0; cid < 2u; ++cid) {
        CPU& core = cluster.get_core(cid);
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(
            core, cfg.pac_keys, 0x00621800ULL - cid * 0x4000ULL, true, 0xFu);
        core.set_tpidr_el1(t_boot);
        core.set_pstate_ssbs(true);
        mem.write_u64(0x007E0000ULL, 0x0000000000000401ULL);
        core.set_mair_el1(0x00000000000000FFULL);
        core.set_tcr_el1((2ULL << 14u) | 28ULL);
        core.set_ttbr0_el1(0x007E0000ULL);
        core.set_sctlr_el1(core.get_sctlr_el1() | 1ULL);
    }

    CPU& cpu0 = cluster.get_core(0);
    const auto r_pb = run_call(cpu0, mem, proc_bs_va, 20000u);
    check(r_pb.completed, "SMP: Core 0 _processor_bootstrap completed");
    const auto r_si = run_call(cpu0, mem, sched_init_va, 20000u);
    check(r_si.completed, "SMP: Core 0 _sched_init completed");

    CPU& cpu1 = cluster.get_core(1);
    for (std::uint32_t p = 0; p < 4u; ++p) {
        const std::uint64_t va = 0x00C10000ULL + p * kArmPgBytes;
        const std::uint64_t pn = 0x210ULL + p;
        cpu1.write_register(0, kC289KernelPmapVa + 8ULL);
        cpu1.write_register(1, va);
        cpu1.write_register(2, pn);
        cpu1.write_register(3, 3u);
        const auto r = run_call(cpu1, mem, pmap_enter_va, 200u);
        check(r.completed && r.x0 == 0ULL, "SMP: Core 1 _pmap_enter completed");
        const std::uint64_t idx = (va >> kArmPgShift) & 0x7FFULL;
        const std::uint64_t pte = mem.read_u64(kC289KernelL3TableVa + idx * 8ULL);
        check((pte & 0x0000FFFFFFFFC000ULL) == (pn << kArmPgShift), "SMP: Core 1 L3 PTE PA matches");
    }
}

} // namespace

int main() {
    test_compiler_derived_abi_constants();
    test_vm_flags_and_pmap_pool_exhaustion();
    test_smp_two_core_init_and_pte_consistency();
    std::cout << "[stage289_smp_init_adversarial_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
