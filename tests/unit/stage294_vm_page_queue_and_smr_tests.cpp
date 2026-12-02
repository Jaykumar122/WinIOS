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

struct LiveVmContext {
    XnuRunnerConfig cfg;
    MachOMultiObjectLinkResult link;
    Memory mem{0x01000000ULL};
    CPU cpu;
    bool ready = false;
};

bool boot_c294_to_post_smr(LiveVmContext& ctx) {
    ctx.cfg.ram_size_bytes = 0x01000000ULL;
    ctx.cfg.use_genuine_c294_closure = true;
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
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(ctx.cpu, ctx.mem, 16u, true);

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

    ctx.cpu.set_sp_el1(0x00621800ULL);
    ctx.cpu.set_daif(0xFu);
    ctx.cpu.set_pstate_ssbs(true);
    ctx.cpu.set_pstate_pan(false);
    ctx.ready = (ctx.mem.read_u32(phase_va) >= 13u);
    return ctx.ready;
}

std::uint64_t call1(CPU& cpu, Memory& mem, std::uint64_t fn, std::uint64_t a0) {
    cpu.write_register(0, a0);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, fn, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000000u, {kPanicStubVa});
    if (!rep.completed || rep.final_pc == kPanicStubVa) {
        std::cerr << "[CALL1_FAIL] fn=0x" << std::hex << fn << " completed=" << rep.completed
                  << " pc=0x" << rep.final_pc << " insn=0x" << mem.read_u32(rep.final_pc)
                  << " elr=0x" << cpu.get_elr_el1()
                  << " esr=0x" << cpu.get_esr_el1() << " far=0x" << cpu.get_far_el1()
                  << " reason=" << rep.halt_reason << std::dec << "\n";
        return 0ULL;
    }
    return cpu.read_register(0);
}

std::uint64_t call2(CPU& cpu, Memory& mem, std::uint64_t fn, std::uint64_t a0, std::uint64_t a1) {
    cpu.write_register(0, a0);
    cpu.write_register(1, a1);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, fn, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
    return (rep.completed && rep.final_pc != kPanicStubVa) ? cpu.read_register(0) : 0ULL;
}

void test_vm_object_page_queue_and_smp() {
    LiveVmContext ctx;
    check(boot_c294_to_post_smr(ctx), "booted C294 continuous closure past SMR thread init");
    if (!ctx.ready) {
        return;
    }

    std::uint64_t vm_obj_alloc_va = 0, vm_obj_ref_va = 0, vm_obj_dealloc_va = 0;
    std::uint64_t vm_obj_lock_va = 0, vm_obj_unlock_va = 0;
    std::uint64_t vm_page_grab_va = 0, vm_page_insert_va = 0, vm_page_lookup_va = 0, vm_page_remove_va = 0;
    std::uint64_t vm_page_lock_q_va = 0, vm_page_unlock_q_va = 0, kvtophys_va = 0;
    (void)ctx.link.find_symbol_va("_vm_object_allocate", vm_obj_alloc_va);
    (void)ctx.link.find_symbol_va("_vm_object_reference", vm_obj_ref_va);
    (void)ctx.link.find_symbol_va("_vm_object_deallocate", vm_obj_dealloc_va);
    (void)ctx.link.find_symbol_va("_vm_object_lock", vm_obj_lock_va);
    (void)ctx.link.find_symbol_va("_vm_object_unlock", vm_obj_unlock_va);
    (void)ctx.link.find_symbol_va("_vm_page_grab", vm_page_grab_va);
    (void)ctx.link.find_symbol_va("_vm_page_insert_internal", vm_page_insert_va);
    (void)ctx.link.find_symbol_va("_vm_page_lookup", vm_page_lookup_va);
    (void)ctx.link.find_symbol_va("_vm_page_remove", vm_page_remove_va);
    (void)ctx.link.find_symbol_va("_vm_page_lock_queues", vm_page_lock_q_va);
    (void)ctx.link.find_symbol_va("_vm_page_unlock_queues", vm_page_unlock_q_va);
    (void)ctx.link.find_symbol_va("_kvtophys", kvtophys_va);

    check(vm_obj_alloc_va && vm_obj_ref_va && vm_obj_dealloc_va, "vm_object lifecycle symbols resolved");
    check(vm_obj_lock_va && vm_obj_unlock_va && vm_page_grab_va && vm_page_insert_va && vm_page_lookup_va && vm_page_remove_va,
          "vm_page insertion/lookup/removal symbols resolved");

    // 1. Allocate a genuine vm_object from vm_object_zone
    const std::uint64_t obj = call1(ctx.cpu, ctx.mem, vm_obj_alloc_va, 0x40000ULL);
    if (obj == 0ULL) {
        const std::uint64_t fpc = ctx.cpu.get_program_counter();
        for (const auto& r : ctx.link.relocations) {
            if (r.site_va == fpc) std::cerr << "[RELOC_AT_PC] " << r.target_symbol << "\n";
        }
    }
    check(obj != 0ULL, "vm_object_allocate(0x40000) returned non-null vm_object");
    const std::uint64_t obj_pa = call1(ctx.cpu, ctx.mem, kvtophys_va, obj);
    check(obj_pa >= 0x1000ULL && obj_pa + kSizeofVmObject <= ctx.cfg.ram_size_bytes, "vm_object translates via TTBR1");
    if (obj_pa < 0x1000ULL) {
        return;
    }

    check(ctx.mem.read_u32(obj_pa + kVmObjectRefCountOff) == 1u, "new vm_object ref_count == 1");
    check(ctx.mem.read_u64(obj_pa + kVmObjectSizeOff) == 0x40000ULL, "new vm_object vo_size == 0x40000");
    const std::uint32_t init_next = ctx.mem.read_u32(obj_pa + kVmObjectMemqOff);
    const std::uint32_t init_prev = ctx.mem.read_u32(obj_pa + kVmObjectMemqOff + 4ULL);
    check(init_next != 0u && init_next == init_prev, "new vm_object memq initialized to empty self-loop");

    // 2. Reference count transitions
    call1(ctx.cpu, ctx.mem, vm_obj_ref_va, obj);
    check(ctx.mem.read_u32(obj_pa + kVmObjectRefCountOff) == 2u, "vm_object_reference incremented ref_count to 2");
    call1(ctx.cpu, ctx.mem, vm_obj_dealloc_va, obj);
    check(ctx.mem.read_u32(obj_pa + kVmObjectRefCountOff) == 1u, "vm_object_deallocate decremented ref_count to 1");

    // 3. Snapshot before vm_page_grab + vm_page_insert_internal for deterministic replay
    std::vector<std::uint8_t> mem_snap(ctx.mem.size());
    std::memcpy(mem_snap.data(), ctx.mem.raw_data(), ctx.mem.size());

    auto run_insert_seq = [&]() -> std::pair<std::uint64_t, std::uint64_t> {
        const std::uint64_t m1 = call1(ctx.cpu, ctx.mem, vm_page_grab_va, 0ULL);
        const std::uint64_t m2 = call1(ctx.cpu, ctx.mem, vm_page_grab_va, 0ULL);
        call1(ctx.cpu, ctx.mem, vm_obj_lock_va, obj);
        // vm_page_insert_internal(mem, object, offset, tag, private, insert_in_hash, queues_lock_held, delayed, dlu)
        ctx.cpu.write_register(0, m1);
        ctx.cpu.write_register(1, obj);
        ctx.cpu.write_register(2, 0x4000ULL);
        ctx.cpu.write_register(3, 0ULL);
        ctx.cpu.write_register(4, 0ULL);
        ctx.cpu.write_register(5, 1ULL);
        ctx.cpu.write_register(6, 0ULL);
        ctx.cpu.write_register(7, 0ULL);
        ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        // 9th arg (delayed_ledger_update = NULL) at [SP]
        const std::uint64_t sp = ctx.cpu.get_sp_el1();
        ctx.mem.write_u64(sp, 0ULL);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            ctx.cpu, ctx.mem, vm_page_insert_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});

        ctx.cpu.write_register(0, m2);
        ctx.cpu.write_register(1, obj);
        ctx.cpu.write_register(2, 0x8000ULL);
        ctx.cpu.write_register(3, 0ULL);
        ctx.cpu.write_register(4, 0ULL);
        ctx.cpu.write_register(5, 1ULL);
        ctx.cpu.write_register(6, 0ULL);
        ctx.cpu.write_register(7, 0ULL);
        ctx.cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        ctx.mem.write_u64(sp, 0ULL);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            ctx.cpu, ctx.mem, vm_page_insert_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});

        call1(ctx.cpu, ctx.mem, vm_obj_unlock_va, obj);
        return {m1, m2};
    };

    const auto p_run1 = run_insert_seq();
    check(p_run1.first != 0ULL && p_run1.second != 0ULL && p_run1.first != p_run1.second,
          "vm_page_grab + vm_page_insert_internal inserted 2 distinct pages");
    check(ctx.mem.read_u32(obj_pa + kVmObjectResidentCountOff) == 2u, "resident_page_count == 2 after 2 insertions");

    // Restore snapshot and replay
    std::memcpy(ctx.mem.raw_data(), mem_snap.data(), ctx.mem.size());
    ctx.cpu.set_sp_el1(0x00621800ULL);
    const auto p_run2 = run_insert_seq();
    check(p_run1.first == p_run2.first && p_run1.second == p_run2.second,
          "snapshot/restore produces identical vm_page_grab + insert addresses");

    // 4. Lookup & removal
    call1(ctx.cpu, ctx.mem, vm_obj_lock_va, obj);
    const std::uint64_t found1 = call2(ctx.cpu, ctx.mem, vm_page_lookup_va, obj, 0x4000ULL);
    const std::uint64_t found2 = call2(ctx.cpu, ctx.mem, vm_page_lookup_va, obj, 0x8000ULL);
    check(found1 == p_run2.first, "vm_page_lookup finds page 1 at offset 0x4000");
    check(found2 == p_run2.second, "vm_page_lookup finds page 2 at offset 0x8000");

    call2(ctx.cpu, ctx.mem, vm_page_remove_va, p_run2.first, 1ULL);
    check(ctx.mem.read_u32(obj_pa + kVmObjectResidentCountOff) == 1u, "resident_page_count == 1 after vm_page_remove");
    const std::uint64_t after_rem1 = call2(ctx.cpu, ctx.mem, vm_page_lookup_va, obj, 0x4000ULL);
    const std::uint64_t after_rem2 = call2(ctx.cpu, ctx.mem, vm_page_lookup_va, obj, 0x8000ULL);
    check(after_rem1 == 0ULL, "removed page no longer found at offset 0x4000");
    check(after_rem2 == p_run2.second, "remaining page still found at offset 0x8000");
    call1(ctx.cpu, ctx.mem, vm_obj_unlock_va, obj);

    // 5. 2-Core SMP object lock + reference contention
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

    call1(cpu1, ctx.mem, vm_obj_lock_va, obj);
    const std::uint64_t smp_found = call2(cpu1, ctx.mem, vm_page_lookup_va, obj, 0x8000ULL);
    check(smp_found == p_run2.second, "CPU1 acquires vm_object_lock and looks up page 2");
    call1(cpu1, ctx.mem, vm_obj_unlock_va, obj);

    call1(cpu1, ctx.mem, vm_obj_ref_va, obj);
    check(ctx.mem.read_u32(obj_pa + kVmObjectRefCountOff) == 2u, "CPU1 vm_object_reference -> 2");
    call1(ctx.cpu, ctx.mem, vm_obj_dealloc_va, obj);
    check(ctx.mem.read_u32(obj_pa + kVmObjectRefCountOff) == 1u, "CPU0 vm_object_deallocate -> 1");

    // 6. 1,024-page physical ownership inventory remains balanced
    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(ctx.mem, ctx.link, ctx.cfg);
    check(inv.total_pages == 1024ULL && inv.balanced && inv.accounted_sum == 1024ULL,
          "1,024-page inventory balanced after VM object/page queue/SMP ops");
}

} // namespace

int main() {
    test_vm_object_page_queue_and_smp();
    std::cout << "[stage294_vm_page_queue_and_smr_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
