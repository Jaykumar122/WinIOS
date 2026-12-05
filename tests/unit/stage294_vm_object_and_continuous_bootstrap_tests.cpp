#include <cstdint>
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

struct C294BootSnapshot {
    bool ksboot_completed = false;
    std::uint32_t startup_phase = 0;
    std::uint32_t current_sub = 0;
    std::uint64_t final_pc = 0;
    std::uint64_t elr_el1 = 0;
    std::uint64_t esr_el1 = 0;
    std::uint64_t steps_executed = 0;
    std::uint64_t kobj_va = 0;
    std::uint32_t kobj_ref = 0;
    std::uint32_t kobj_res = 0;
    std::uint32_t kobj_memq_next = 0;
    std::uint32_t kobj_memq_prev = 0;
    std::uint64_t pobj_va = 0;
    std::uint32_t pobj_ref = 0;
    std::uint32_t pobj_res = 0;
    std::uint32_t pobj_wired = 0;
    std::uint32_t pobj_memq_next = 0;
    std::uint32_t pobj_memq_prev = 0;
    std::uint64_t accounted_pages = 0;
    bool inventory_balanced = false;
};

C294BootSnapshot run_c294_continuous_once() {
    C294BootSnapshot snap{};

    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c294_closure = true;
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
    check(staged, "C294 closure staged");
    if (!staged) {
        std::cerr << "Stage error: " << err << "\n";
        return snap;
    }

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u, true);

    std::uint64_t ksboot_va = 0, kboot_va = 0, phase_va = 0, cur_ptr_va = 0;
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_startup_phase", phase_va);
    (void)link.find_symbol_va("_startup_entry_cur", cur_ptr_va);

    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    snap.ksboot_completed = rep1.completed;
    check(rep1.completed, "_kernel_startup_bootstrap completes");

    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000000u, {kPanicStubVa});

    snap.startup_phase = phase_va ? mem.read_u32(phase_va) : 0u;
    const std::uint64_t cur_va = cur_ptr_va ? mem.read_u64(cur_ptr_va) : 0ULL;
    snap.current_sub = (cur_va >= 0x1000ULL && cur_va + 4ULL <= cfg.ram_size_bytes) ? mem.read_u32(cur_va) : 0u;
    snap.final_pc = rep2.final_pc;
    snap.elr_el1 = cpu.get_elr_el1();
    snap.esr_el1 = cpu.get_esr_el1();
    snap.steps_executed = rep2.steps_executed;

    check(rep2.final_pc != kPanicStubVa, "continuous _kernel_bootstrap did not hit _panic");
    check(snap.startup_phase >= 13u, "continuous _kernel_bootstrap completed STARTUP_SUB_MACH_IPC");
    check(snap.current_sub == 14u, "continuous _kernel_bootstrap completed STARTUP_SUB_THREAD_CALL (___smr_cpu_init_thread)");

    std::uint64_t mach_init_va = 0;
    (void)link.find_symbol_va("_machine_init", mach_init_va);
    check(mach_init_va != 0ULL && snap.elr_el1 >= mach_init_va, "continuous bootstrap advanced beyond THREAD_CALL into _machine_init");

    std::uint64_t kobj_ptr_va = 0, pobj_ptr_va = 0;
    (void)link.find_symbol_va("_kernel_object_default", kobj_ptr_va);
    (void)link.find_symbol_va("_pmap_object", pobj_ptr_va);
    snap.kobj_va = kobj_ptr_va ? mem.read_u64(kobj_ptr_va) : 0ULL;
    snap.pobj_va = pobj_ptr_va ? mem.read_u64(pobj_ptr_va) : 0ULL;
    const std::uint64_t kobj_pa = snap.kobj_va & 0x000000FFFFFFFFFFULL;
    const std::uint64_t pobj_pa = snap.pobj_va & 0x000000FFFFFFFFFFULL;

    check((snap.kobj_va & 0xFFFFFE0000000000ULL) == 0xFFFFFE0000000000ULL, "kernel_object_default in TTBR1");
    check((snap.pobj_va & 0xFFFFFE0000000000ULL) == 0xFFFFFE0000000000ULL, "pmap_object in TTBR1");
    check((kobj_pa & 0x3FULL) == 0ULL && (pobj_pa & 0x3FULL) == 0ULL, "VM object stores 64-byte aligned");

    if (kobj_pa >= 0x1000ULL && kobj_pa + kSizeofVmObject <= cfg.ram_size_bytes) {
        snap.kobj_ref = mem.read_u32(kobj_pa + kVmObjectRefCountOff);
        snap.kobj_res = mem.read_u32(kobj_pa + kVmObjectResidentCountOff);
        snap.kobj_memq_next = mem.read_u32(kobj_pa + kVmObjectMemqOff);
        snap.kobj_memq_prev = mem.read_u32(kobj_pa + kVmObjectMemqOff + 4ULL);
        check(snap.kobj_ref >= 1u, "kernel_object_store ref_count >= 1");
        check(snap.kobj_res >= 30u, "kernel_object_store has >= 30 resident pages inserted");
        check((snap.kobj_memq_next & 0x80000000u) != 0u && (snap.kobj_memq_prev & 0x80000000u) != 0u,
              "kernel_object_store memq packed pointers reference vm_pages array");
    }

    if (pobj_pa >= 0x1000ULL && pobj_pa + kSizeofVmObject <= cfg.ram_size_bytes) {
        snap.pobj_ref = mem.read_u32(pobj_pa + kVmObjectRefCountOff);
        snap.pobj_res = mem.read_u32(pobj_pa + kVmObjectResidentCountOff);
        snap.pobj_wired = mem.read_u32(pobj_pa + kVmObjectWiredCountOff);
        snap.pobj_memq_next = mem.read_u32(pobj_pa + kVmObjectMemqOff);
        snap.pobj_memq_prev = mem.read_u32(pobj_pa + kVmObjectMemqOff + 4ULL);
        check(snap.pobj_ref == 1u, "pmap_object_store ref_count == 1");
        check(snap.pobj_res >= 20u && snap.pobj_wired == snap.pobj_res,
              "pmap_object_store has >= 20 wired resident pages inserted");
        check((snap.pobj_memq_next & 0x80000000u) != 0u && (snap.pobj_memq_prev & 0x80000000u) != 0u,
              "pmap_object_store memq packed pointers reference vm_pages array");
    }

    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    snap.accounted_pages = inv.accounted_sum;
    snap.inventory_balanced = inv.balanced;
    check(inv.total_pages == 1024ULL && inv.balanced && inv.accounted_sum == 1024ULL,
          "1,024-page physical ownership inventory balanced");

    check(cpu.get_tpidr_el1() == 0x00780000ULL, "TPIDR_EL1 preserved");
    const std::uint64_t spsr = cpu.get_spsr_el1();
    check((spsr & (1ULL << 12u)) != 0ULL, "Pre-trap PSTATE.SSBS preserved in SPSR_EL1");
    check((spsr & (1ULL << 22u)) == 0ULL, "Pre-trap PSTATE.PAN preserved in SPSR_EL1");
    check((cpu.get_sctlr_el1() & 1ULL) != 0ULL, "SCTLR_EL1.M remains enabled");

    return snap;
}

void test_c294_continuous_and_replay() {
    const auto r1 = run_c294_continuous_once();
    const auto r2 = run_c294_continuous_once();

    check(r1.ksboot_completed && r2.ksboot_completed, "dual-run ksboot completed");
    check(r1.startup_phase == r2.startup_phase, "dual-run startup_phase deterministic");
    check(r1.current_sub == r2.current_sub, "dual-run current_sub deterministic");
    check(r1.final_pc == r2.final_pc && r1.elr_el1 == r2.elr_el1 && r1.esr_el1 == r2.esr_el1,
          "dual-run final_pc/ELR/ESR deterministic");
    check(r1.steps_executed == r2.steps_executed, "dual-run steps_executed deterministic");
    check(r1.kobj_res == r2.kobj_res && r1.kobj_memq_next == r2.kobj_memq_next,
          "dual-run kernel_object_store state deterministic");
    check(r1.pobj_res == r2.pobj_res && r1.pobj_wired == r2.pobj_wired && r1.pobj_memq_next == r2.pobj_memq_next,
          "dual-run pmap_object_store state deterministic");
    check(r1.accounted_pages == r2.accounted_pages && r1.inventory_balanced,
          "dual-run 1,024-page inventory deterministic");
}

} // namespace

int main() {
    test_c294_continuous_and_replay();
    std::cout << "[stage294_vm_object_and_continuous_bootstrap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
