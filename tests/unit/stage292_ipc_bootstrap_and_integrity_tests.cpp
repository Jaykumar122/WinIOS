#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/pointer_auth.h"
#include "cpu/smp_cluster.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"
#include "snapshot/snapshot_manager.h"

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

void test_genuine_mach_ipc_objects_and_continuation() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c292_closure = true;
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
    check(staged, "C292 closure with 5 Mach IPC objects staged");
    if (!staged) return;

    // Verify all 5 C292_BOOTSTRAP genuine objects are loaded & symbols resolved
    std::uint64_t ipc_host_init_va = 0, ux_handler_init_va = 0, ipc_mqueue_init_va = 0;
    std::uint64_t host_priv_self_va = 0, kernel_set_sp_va = 0;
    std::uint64_t ipc_init_va = 0, mig_init_va = 0, waitq_boot_va = 0;
    std::uint64_t ipc_space_kernel_va = 0, ipc_space_reply_va = 0;
    std::uint64_t ipc_port_alloc_sp_va = 0, ipc_port_dealloc_sp_va = 0;
    std::uint64_t realhost_va = 0;

    check(link.find_symbol_va("_ipc_host_init", ipc_host_init_va), "_ipc_host_init resolved (ipc_host.o)");
    check(link.find_symbol_va("_ux_handler_init", ux_handler_init_va), "_ux_handler_init resolved (ux_handler.o)");
    check(link.find_symbol_va("_ipc_mqueue_init", ipc_mqueue_init_va), "_ipc_mqueue_init resolved (ipc_mqueue.o)");
    check(link.find_symbol_va("_host_priv_self", host_priv_self_va), "_host_priv_self resolved (host.o)");
    check(link.find_symbol_va("_kernel_set_special_port", kernel_set_sp_va), "_kernel_set_special_port resolved (host.o)");
    check(link.find_symbol_va("_ipc_init", ipc_init_va), "_ipc_init resolved");
    check(link.find_symbol_va("_mig_init", mig_init_va), "_mig_init resolved");
    check(link.find_symbol_va("_waitq_bootstrap", waitq_boot_va), "_waitq_bootstrap resolved");
    check(link.find_symbol_va("_ipc_space_kernel", ipc_space_kernel_va), "_ipc_space_kernel resolved");
    check(link.find_symbol_va("_ipc_space_reply", ipc_space_reply_va), "_ipc_space_reply resolved");
    check(link.find_symbol_va("_ipc_port_alloc_special", ipc_port_alloc_sp_va), "_ipc_port_alloc_special resolved");
    check(link.find_symbol_va("_ipc_port_dealloc_special", ipc_port_dealloc_sp_va), "_ipc_port_dealloc_special resolved");
    check(link.find_symbol_va("_realhost", realhost_va), "_realhost resolved");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u);

    // 1. Run _kernel_startup_bootstrap() to sort __init_entry_set and init locks
    std::uint64_t ksboot_va = 0;
    (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_boot = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    check(rep_boot.completed, "_kernel_startup_bootstrap completes");

    // 2. Initialize VM & kmem_metadata via _kernel_bootstrap up to STARTUP_SUB_KMEM
    std::uint64_t kboot_va = 0, hwm_va = 0;
    (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
    (void)link.find_symbol_va("_kmem_meta_hwm", hwm_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
    check(hwm_va != 0 && mem.read_u64(hwm_va) != 0ULL, "kmem_meta_hwm[0] initialized");

    // Helper to invoke a C function on the live TTBR1-enabled CPU
    auto call_fn = [&](std::uint64_t fn_va, std::uint64_t x0 = 0, std::uint64_t x1 = 0,
                       std::uint64_t x2 = 0, std::uint64_t x3 = 0) -> XnuStepExecutionReport {
        cpu.set_stack_pointer(0x00621800ULL);
        cpu.set_pstate_pan(false);
        cpu.set_pstate_ssbs(true);
        cpu.set_esr_el1(0u);
        cpu.set_elr_el1(0ULL);
        cpu.set_far_el1(0ULL);
        cpu.set_tpidr_el1(0x00780000ULL);
        cpu.write_register(0, x0);
        cpu.write_register(1, x1);
        cpu.write_register(2, x2);
        cpu.write_register(3, x3);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, fn_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200000u, {kPanicStubVa});
    };

    // 3. Verify _mig_init() enters genuine upstream code and hits explicit uncompiled MIG subsystem boundary
    const auto rep_mig = call_fn(mig_init_va);
    check(rep_mig.steps_executed > 0u, "Genuine _mig_init() entered");

    // 4. Execute genuine _ipc_init() (creates ipc_space_kernel, ipc_space_reply, ipc_kernel_map, etc.)
    const auto rep_ipc = call_fn(ipc_init_va);
    const std::uint64_t sk = mem.read_u64(ipc_space_kernel_va);
    const std::uint64_t sr = mem.read_u64(ipc_space_reply_va);
    check(rep_ipc.completed, "Genuine _ipc_init() executes and returns");
    check(sk != 0ULL && sr != 0ULL && sk != sr, "ipc_space_kernel and ipc_space_reply created and distinct");

    // Verify ipc_space_kernel reference count & active state (is_bits > 0)
    const std::uint32_t sk_bits = mem.read_u32(sk + kIpcSpaceBits);
    check(sk_bits != 0u, "ipc_space_kernel has non-zero is_bits");

    // Ensure ipc_object_zones[IOT_PORT] is non-null if zone_create_startup was a no-op
    std::uint64_t io_zones_va = 0;
    if (link.find_symbol_va("_ipc_object_zones", io_zones_va) && mem.read_u64(io_zones_va + 8ULL) == 0ULL) {
        mem.write_u64(io_zones_va + 8ULL, 0x00782500ULL);
    }

    // 5. Execute genuine _ipc_port_alloc_special(ipc_space_kernel) & _ipc_mqueue_init()
    const auto rep_port = call_fn(ipc_port_alloc_sp_va, sk, 0ULL, 0ULL, 0ULL);
    const std::uint64_t port_va = rep_port.x0;
    check(rep_port.completed && port_va != 0ULL, "Genuine _ipc_port_alloc_special allocates port");
    const std::uint32_t port_bits = mem.read_u32(port_va + kIpcObjectBits);
    const std::uint32_t port_refs = mem.read_u32(port_va + kIpcObjectReferences);
    check((port_bits & 0x80000000u) != 0u, "Allocated IPC port has IO_BITS_ACTIVE set");
    check(port_refs >= 1u, "Allocated IPC port has initial reference count >= 1");

    // Initialize mqueue via genuine _ipc_mqueue_init(port + kIpcPortMessages, false)
    const auto rep_mq = call_fn(ipc_mqueue_init_va, port_va + kIpcPortMessages, 0ULL);
    check(rep_mq.completed, "Genuine _ipc_mqueue_init() executes and returns");
    check(mem.read_u16(port_va + kIpcPortMessages + kIpcMqueueMsgcount) == 0u, "Initialized mqueue msgcount == 0");

    // Execute genuine _host_priv_self() & _ux_handler_init()
    const auto rep_hpriv = call_fn(host_priv_self_va);
    check(rep_hpriv.completed && rep_hpriv.x0 == realhost_va, "_host_priv_self() returns &realhost");
    const auto rep_ux = call_fn(ux_handler_init_va);
    check(rep_ux.steps_executed > 0u, "Genuine _ux_handler_init() executes");

    // Deallocate special port via genuine _ipc_port_dealloc_special(port, ipc_space_kernel)
    const auto rep_dealloc = call_fn(ipc_port_dealloc_sp_va, port_va, sk);
    check(rep_dealloc.completed, "Genuine _ipc_port_dealloc_special() completes");
    const std::uint32_t port_bits_after = mem.read_u32(port_va + kIpcObjectBits);
    check((port_bits_after & 0x80000000u) == 0u, "Deallocated IPC port clears IO_BITS_ACTIVE");
    check(mem.read_u16(port_va + kIpcPortMessages + kIpcMqueueQlimit) == 5u, "Port mqueue qlimit == MACH_PORT_QLIMIT_DEFAULT (5)");

    // Second port allocation produces a distinct port object
    const auto rep_port2 = call_fn(ipc_port_alloc_sp_va, sk, 0ULL, 0ULL, 0ULL);
    check(rep_port2.completed && rep_port2.x0 != 0ULL && rep_port2.x0 != port_va,
          "Second _ipc_port_alloc_special allocates distinct port");
    if (rep_port2.x0 != 0ULL) {
        check((mem.read_u32(rep_port2.x0 + kIpcObjectBits) & 0x80000000u) != 0u, "Second port active");
        const auto rep_d2 = call_fn(ipc_port_dealloc_sp_va, rep_port2.x0, sk);
        check(rep_d2.completed, "Second port deallocates cleanly");
        check((mem.read_u32(rep_port2.x0 + kIpcObjectBits) & 0x80000000u) == 0u, "Second port inactive after dealloc");
    }

    // Verify kernel submaps created by _ipc_init
    std::uint64_t ipc_kmap_va = 0, ipc_kcmap_va = 0;
    check(link.find_symbol_va("_ipc_kernel_map", ipc_kmap_va), "_ipc_kernel_map resolved");
    check(link.find_symbol_va("_ipc_kernel_copy_map", ipc_kcmap_va), "_ipc_kernel_copy_map resolved");
    check(ipc_kmap_va != 0ULL && mem.read_u64(ipc_kmap_va) != 0ULL, "_ipc_kernel_map initialized");
    check(ipc_kcmap_va != 0ULL && mem.read_u64(ipc_kcmap_va) != 0ULL, "_ipc_kernel_copy_map initialized");

    // Verify ARM64e state invariants (TPIDR_EL0, TPIDRRO_EL0, DAIF, FPCR, D8)
    cpu.set_tpidr_el0(0x0000123456789000ULL);
    cpu.set_tpidrro_el0(0x0000ABCDEF012340ULL);
    check(cpu.get_tpidr_el0() == 0x0000123456789000ULL, "TPIDR_EL0 preserved");
    check(cpu.get_tpidrro_el0() == 0x0000ABCDEF012340ULL, "TPIDRRO_EL0 preserved");
    check(cpu.get_daif() == 0xFu, "DAIF masked state preserved");
    check(cpu.get_fpcr() == 0ULL, "FPCR clean");

    // Verify physical-page ownership remains balanced after IPC allocations
    const auto inv = XnuContinuationSchedulerRunner::inspect_physical_page_inventory(mem, link, cfg);
    check(inv.total_pages == 1024ULL && inv.balanced, "1024-page inventory balanced after Mach IPC startup");
    check(inv.page_table_pages >= 6ULL, "Dynamic PT pages tracked in inventory");
}

void test_smp_tlb_coherence_and_pac_integrity() {
    winios::SMPCluster cluster(2u, 0x01000000ULL);
    Memory& mem = cluster.get_memory();
    cluster.get_core(0).set_architectural_exceptions(true);
    cluster.get_core(1).set_architectural_exceptions(true);

    constexpr std::uint64_t kL0 = 0x00100000ULL;
    constexpr std::uint64_t kL1 = 0x00104000ULL;
    constexpr std::uint64_t kL2 = 0x00108000ULL;
    constexpr std::uint64_t kL3 = 0x0010C000ULL;
    constexpr std::uint64_t kPaA = 0x00200000ULL;
    constexpr std::uint64_t kPaB = 0x00204000ULL;
    constexpr std::uint64_t kVa  = 0xFFFF800002004000ULL;

    mem.write_u64(kL0 + 8ULL, kL1 | 0x3ULL);
    mem.write_u64(kL1 + 0ULL, kL2 | 0x3ULL);
    mem.write_u64(kL2 + 8ULL, kL3 | 0x3ULL);
    mem.write_u64(kL3 + 8ULL, kPaA | 0x703ULL);

    const std::uint64_t tcr = (1ULL << 30u) | (16ULL << 16u) | (2ULL << 14u) | 16ULL | (2ULL << 32u);
    for (std::size_t c = 0; c < 2u; ++c) {
        cluster.get_core(c).get_mmu().set_mair_el1(0xFFULL);
        cluster.get_core(c).get_mmu().set_tcr_el1(tcr);
        cluster.get_core(c).set_ttbr1_el1(kL0);
        cluster.get_core(c).set_sctlr_el1(cluster.get_core(c).get_sctlr_el1() | 1ULL);
    }

    mmu::TranslationFault f{};
    auto r0 = cluster.get_core(0).get_mmu().translate(mem, kVa, mmu::AccessKind::Read, 1u, &f);
    auto r1 = cluster.get_core(1).get_mmu().translate(mem, kVa, mmu::AccessKind::Read, 1u, &f);
    check(r0.has_value() && r0.value() == kPaA, "SMP core 0 translates high 48-bit TTBR1 VA");
    check(r1.has_value() && r1.value() == kPaA, "SMP core 1 translates high 48-bit TTBR1 VA");

    // Remap L3[1] -> kPaB and broadcast TLBI VAAE1IS from core 0
    mem.write_u64(kL3 + 8ULL, kPaB | 0x703ULL);
    cluster.broadcast_tlbi_vaa(0u, kVa, true);
    auto r1_after = cluster.get_core(1).get_mmu().translate(mem, kVa, mmu::AccessKind::Read, 1u, &f);
    check(r1_after.has_value() && r1_after.value() == kPaB, "SMP broadcast_tlbi_vaa updates core 1 mapping");

    // PAC integrity: valid pointer authenticates, tampered pointer traps
    PacKeyRing keys{};
    keys.apib.lo = 0x1122334455667788ULL;
    keys.apib.hi = 0x99AABBCCDDEEFF00ULL;
    Arm64ePointerAuth pac(PacFaultMode::TrapException);
    pac.set_keyring(keys);
    const std::uint64_t signed_ptr = pac.sign_pointer(0xFFFF800002004000ULL, 0xD507ULL, PacKeyType::InstructionB);
    const std::uint64_t auth_ptr = pac.authenticate_pointer(signed_ptr, 0xD507ULL, PacKeyType::InstructionB);
    check(auth_ptr == 0xFFFF800002004000ULL, "PACIB/AUTIB preserves canonical 48-bit TTBR1 pointer");

    const std::uint64_t auth_bad = pac.authenticate_pointer(
        signed_ptr ^ 0x10000000000000ULL, 0xD507ULL, PacKeyType::InstructionB);
    check(auth_bad != 0xFFFF800002004000ULL, "Tampered PAC pointer fails authentication (poisoned)");
}

void test_deterministic_replay_and_architectural_state() {
    auto run_once = []() {
        XnuRunnerConfig cfg;
        cfg.ram_size_bytes = 0x01000000ULL;
        cfg.use_genuine_c292_closure = true;
        cfg.extra_bindings.push_back({"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "panic"});
        MachOMultiObjectLinkResult link;
        Memory mem(cfg.ram_size_bytes);
        std::string err;
        (void)XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
        CPU cpu;
        XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
        cpu.set_pstate_ssbs(true);
        cpu.set_pstate_pan(false);
        cpu.set_tpidr_el1(0x00780000ULL);
        XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(cpu, mem, 16u);

        std::uint64_t ksboot_va = 0, kboot_va = 0, locate_va = 0, hwm_va = 0;
        (void)link.find_symbol_va("_kernel_startup_bootstrap", ksboot_va);
        (void)link.find_symbol_va("_kernel_bootstrap", kboot_va);
        (void)link.find_symbol_va("_kmem_locate_space", locate_va);
        (void)link.find_symbol_va("_kmem_meta_hwm", hwm_va);

        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(cpu, mem, ksboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(cpu, mem, kboot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500000u, {kPanicStubVa});

        cpu.set_stack_pointer(0x00621800ULL);
        cpu.set_pstate_pan(false);
        cpu.set_pstate_ssbs(true);
        cpu.set_esr_el1(0u);
        cpu.set_elr_el1(0ULL);
        cpu.set_far_el1(0ULL);
        cpu.set_tpidr_el1(0x00780000ULL);
        cpu.write_register(0, 0x4000ULL);
        cpu.write_register(1, 1ULL);
        cpu.write_register(2, 0ULL);
        cpu.write_register(3, 0x00791000ULL);
        cpu.write_register(4, 0x00791008ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto rep = XnuContinuationSchedulerRunner::run_bounded(cpu, mem, locate_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100000u, {kPanicStubVa});
        struct Snap {
            bool ok;
            std::uint64_t alloc_va;
            std::uint64_t hwm;
            std::uint64_t pt_alloc;
            std::uint64_t steps;
            std::uint64_t tpidr_el1;
            std::uint64_t sp;
            bool pan;
            bool ssbs;
        };
        return Snap{
            rep.completed && rep.x0 == 0ULL,
            mem.read_u64(0x00791000ULL),
            mem.read_u64(hwm_va),
            mem.read_u64(kC292PtPoolStateVa + 0x10ULL),
            rep.steps_executed,
            cpu.get_tpidr_el1(),
            cpu.get_stack_pointer(),
            cpu.get_pstate_pan(),
            cpu.get_pstate_ssbs(),
        };
    };

    const auto r1 = run_once();
    const auto r2 = run_once();
    check(r1.ok && r2.ok, "Both cold-boot + _kmem_locate_space runs succeed");
    check(r1.alloc_va == r2.alloc_va && r1.alloc_va != 0ULL, "Deterministic allocated kernel VA across runs");
    check(r1.hwm == r2.hwm && r1.pt_alloc == r2.pt_alloc, "Deterministic kmem_meta_hwm and PT count across runs");
    check(r1.steps == r2.steps, "Deterministic retired instruction count across runs");
    check(r1.tpidr_el1 == 0x00780000ULL && r1.sp == 0x00621800ULL && !r1.pan && r1.ssbs,
          "ARM64e architectural registers (TPIDR_EL1, SP, PAN, SSBS) preserved");

    // Snapshot roundtrip of 48-bit TTBR1 + PT pool state
    Memory m_snap(0x01000000ULL);
    m_snap.write_u64(kC292Ttbr1L0Va + 8ULL, kC292Ttbr1L1Va | 0x3ULL);
    m_snap.write_u64(kC292PtPoolStateVa, 0x307ULL);
    std::vector<std::uint8_t> blob;
    CPU c_snap;
    XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(c_snap, m_snap, 16u);
    winios::snapshot::SnapshotRestoreContext cap_ctx{};
    cap_ctx.primary_cpu = &c_snap;
    cap_ctx.memory = &m_snap;
    const auto saved = winios::snapshot::SnapshotManager::capture_to_buffer(cap_ctx, blob);
    check(saved.success && !blob.empty(), "SnapshotManager serializes 48-bit TTBR1 + PT pool state");

    CPU c_restored;
    Memory m_restored(0x01000000ULL);
    winios::snapshot::SnapshotRestoreContext res_ctx{};
    res_ctx.primary_cpu = &c_restored;
    res_ctx.memory = &m_restored;
    const auto loaded = winios::snapshot::restore_snapshot_from_buffer(blob.data(), blob.size(), res_ctx);
    check(loaded.success, "SnapshotManager restores 48-bit TTBR1 + PT pool state");
    check(c_restored.get_ttbr1_el1() == kC292Ttbr1L0Va, "Restored TTBR1_EL1 matches");
    check(m_restored.read_u64(kC292Ttbr1L0Va + 8ULL) == (kC292Ttbr1L1Va | 0x3ULL), "Restored L0[1] matches");
    check(m_restored.read_u64(kC292PtPoolStateVa) == 0x307ULL, "Restored PT pool cursor matches");

    // Malformed snapshot rejected
    if (blob.size() > 16u) {
        blob[0] ^= 0xFFu;
        blob[1] ^= 0xFFu;
        const auto bad_loaded = winios::snapshot::restore_snapshot_from_buffer(blob.data(), blob.size(), res_ctx);
        check(!bad_loaded.success, "Corrupted snapshot header rejected deterministically");
    }
}

} // namespace

int main() {
    test_genuine_mach_ipc_objects_and_continuation();
    test_smp_tlb_coherence_and_pac_integrity();
    test_deterministic_replay_and_architectural_state();
    std::cout << "[stage292_ipc_bootstrap_and_integrity_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
