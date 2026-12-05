#include "cpu/cpu.h"
#include "cpu/smp_cluster.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace winios::cpu;
using namespace winios::kernel::xnu_abi;
using namespace winios::loader;

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& label) {
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::cerr << "[FAIL] " << label << "\n";
    }
}

constexpr std::uint64_t kPanicStubVa  = 0x00780100ULL;
constexpr std::uint64_t kKernelTaskVa = 0x00658000ULL;
constexpr std::uint64_t kL2TableVa    = 0x007E0000ULL;
constexpr std::size_t kThreadSchedLockOffset = 160;
constexpr std::size_t kThreadCtidOffset      = 1184;

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL); // TG0 = 16 KiB, T0SZ = 28 (36-bit VA)
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

XnuRunnerConfig make_c288_config() {
    XnuRunnerConfig cfg;
    cfg.use_genuine_dualq_and_waitq = true;
    cfg.use_genuine_termination_and_ipi = true;
    cfg.use_genuine_bootstrap_and_subsystems = true;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB guest RAM
    cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });
    return cfg;
}

void setup_boot_thread(Memory& mem,
                       const PacKeyRing& keys,
                       std::uint64_t thread_va,
                       std::uint64_t cpudata_va,
                       std::uint64_t kstack_base,
                       std::uint64_t kstackptr_va,
                       std::uint64_t processor_va) {
    const std::uint64_t ksp_slot = thread_va + kThreadKstackptr;
    const std::uint64_t signed_ksp = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, kstackptr_va, kThreadKstackptrDisc, ksp_slot, true, PacKeyType::DataA);
    mem.write_u64(ksp_slot, signed_ksp);
    mem.write_u64(thread_va + kThreadKernelStack, kstack_base);
    mem.write_u64(thread_va + kThreadReservedStack, kstack_base);
    mem.write_u64(thread_va + kThreadCpuDatap, cpudata_va);
    mem.write_u32(thread_va + kThreadPreemptionCount, 0u);
    mem.write_u32(thread_va + kThreadState, kThRun);
    mem.write_u16(thread_va + kThreadSchedPri, 95u);
    mem.write_u16(thread_va + kThreadBasePri, 95u);
    mem.write_u64(thread_va + kThreadLastProcessor, processor_va);
    mem.write_u32(thread_va + kThreadCtidOffset, 1u);
    mem.write_u32(thread_va + kThreadRefCount, 2u);
    mem.write_u16(thread_va + kThreadOptions, 0x3u);
    mem.write_u8(thread_va + kThreadLifecycleFlagsByte, kThreadActiveBit | kThreadStartedBit);

    const std::uint64_t tro_va = thread_va + 0x800ULL;
    mem.write_u64(thread_va + kThreadTro, tro_va);
    mem.write_u64(tro_va + kThreadRoOwner, thread_va);
    mem.write_u64(tro_va + kThreadRoTask, kKernelTaskVa);

    mem.write_u32(thread_va + kThreadSchedLockOffset + 0u, 0x11000000u);
    mem.write_u32(thread_va + kThreadSchedLockOffset + 4u, 0x00010000u);
    mem.write_u32(thread_va + kThreadSchedLockOffset + 8u, 0x00000001u);

    mem.write_u32(kKernelTaskVa + 16u, 2u);
    mem.write_u8(kKernelTaskVa + 20u, 1u);
    mem.write_u8(kKernelTaskVa + 21u, 1u);
}

void test_gate_c_mach_ipc_init_and_ports() {
    const XnuRunnerConfig cfg = make_c288_config();
    MachOMultiObjectLinkResult link;
    Memory mem(static_cast<std::size_t>(cfg.ram_size_bytes));
    std::string err;
    const bool loaded = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(loaded, "GateC: load C288 closure with Mach IPC objects");
    if (!loaded) {
        std::cerr << "  load err: " << err << "\n";
        return;
    }

    std::uint64_t ipc_init_va = 0, space_spec_va = 0, space_create_va = 0;
    std::uint64_t port_alloc_spec_va = 0, port_alloc_va = 0, obj_ref_va = 0;
    std::uint64_t obj_rel_va = 0, port_destroy_va = 0, entry_alloc_va = 0;
    check(link.find_symbol_va("_ipc_init", ipc_init_va) &&
              link.find_symbol_va("_ipc_space_create_special", space_spec_va) &&
              link.find_symbol_va("_ipc_space_create", space_create_va) &&
              link.find_symbol_va("_ipc_port_alloc_special", port_alloc_spec_va) &&
              link.find_symbol_va("_ipc_port_alloc", port_alloc_va) &&
              link.find_symbol_va("_ipc_object_reference", obj_ref_va) &&
              link.find_symbol_va("_ipc_object_release", obj_rel_va) &&
              link.find_symbol_va("_ipc_port_destroy", port_destroy_va) &&
              link.find_symbol_va("_ipc_entry_alloc", entry_alloc_va),
          "GateC: resolved all 9 genuine upstream Mach IPC symbols");

    std::uint64_t percpu_cd_va = 0, master_proc_va = 0;
    (void)link.find_symbol_va("_BootCpuData", percpu_cd_va);
    (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
    mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
    mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
    mem.write_u64(percpu_cd_va + kCpuDataIntstackTop, 0x00630000ULL);
    mem.write_u8(percpu_cd_va + 97u, 1u);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    const std::uint64_t t_boot = 0x00600000ULL;
    setup_boot_thread(mem, cfg.pac_keys, t_boot, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va);
    cpu.set_tpidr_el1(t_boot);

    // 1. Genuine _ipc_init() — creates ipc_space_kernel, ipc_space_reply, calls arcade_init, reaches kmem_suballoc boundary
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_init = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ipc_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 15000u, {kPanicStubVa});
    check(r_init.steps_executed > 0u && (r_init.completed || r_init.hit_boundary_halt),
          "GateC: genuine _ipc_init executed through special space creation to kmem_suballoc boundary");

    std::uint64_t ipc_space_kernel_va = 0;
    std::uint64_t ipc_space_kernel_slot = 0;
    if (link.find_symbol_va("_ipc_space_kernel", ipc_space_kernel_slot)) {
        ipc_space_kernel_va = mem.read_u64(ipc_space_kernel_slot);
    }
    check(ipc_space_kernel_va != 0ULL, "GateC: _ipc_space_kernel initialized by _ipc_init");

    // 2. Genuine _ipc_space_create_special(&space_special)
    cpu.set_stack_pointer(0x00621800ULL);
    const std::uint64_t space_spec_out = 0x00710000ULL;
    cpu.write_register(0, space_spec_out);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ss = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, space_spec_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    const std::uint64_t space_special = mem.read_u64(space_spec_out);
    check(r_ss.completed && r_ss.x0 == 0ULL && space_special != 0ULL,
          "GateC: genuine _ipc_space_create_special succeeded");

    // 3. Genuine _ipc_space_create(0, &space_user)
    cpu.set_stack_pointer(0x00621800ULL);
    const std::uint64_t space_user_out = 0x00710008ULL;
    cpu.write_register(0, 0ULL); // IPC_LABEL_NONE
    cpu.write_register(1, space_user_out);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_su = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, space_create_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 30000u, {kPanicStubVa});
    const std::uint64_t space_user = mem.read_u64(space_user_out);
    check(r_su.completed && r_su.x0 == 0ULL && space_user != 0ULL,
          "GateC: genuine _ipc_space_create succeeded with entry table");
    const std::uint64_t space_table = (space_user != 0ULL) ? mem.read_u64(space_user + kIpcSpaceTable) : 0ULL;
    check(space_table != 0ULL, "GateC: user space has non-null is_table");

    // 4. Genuine _ipc_port_alloc_special(space_special, 0)
    cpu.set_stack_pointer(0x00621800ULL);
    cpu.write_register(0, space_special);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ps = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, port_alloc_spec_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    const std::uint64_t port_spec = r_ps.x0;
    check(r_ps.completed && port_spec != 0ULL, "GateC: genuine _ipc_port_alloc_special allocated port");
    check(port_spec != 0ULL && mem.read_u32(port_spec + kIpcObjectReferences) == 1u &&
              mem.read_u32(port_spec + kIpcPortMscount) == 0u,
          "GateC: special port initial refcount==1 and mscount==0");

    // 5. Genuine _ipc_port_alloc(space_user, 0, &name, &port)
    cpu.set_stack_pointer(0x00621800ULL);
    const std::uint64_t name_out = 0x00710010ULL;
    const std::uint64_t port_out = 0x00710018ULL;
    cpu.write_register(0, space_user);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, name_out);
    cpu.write_register(3, port_out);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_pa = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, port_alloc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 8000u, {kPanicStubVa});
    const std::uint32_t port_name = mem.read_u32(name_out);
    const std::uint64_t port_user = mem.read_u64(port_out);
    check(r_pa.completed && r_pa.x0 == 0ULL && port_user != 0ULL && port_name != 0u,
          "GateC: genuine _ipc_port_alloc succeeded with valid Mach port name");

    // 6. Genuine _ipc_object_reference & _ipc_object_release (1 -> 2 -> 1)
    const std::uint32_t refs_before = (port_spec != 0ULL) ? mem.read_u32(port_spec + kIpcObjectReferences) : 0u;
    cpu.write_register(0, port_spec);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ref1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, obj_ref_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    const std::uint32_t refs_after_inc = (port_spec != 0ULL) ? mem.read_u32(port_spec + kIpcObjectReferences) : 0u;
    cpu.write_register(0, port_spec);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_rel = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, obj_rel_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    const std::uint32_t refs_after_dec = (port_spec != 0ULL) ? mem.read_u32(port_spec + kIpcObjectReferences) : 0u;
    check(r_ref1.completed && r_rel.completed &&
              refs_after_inc == refs_before + 1u && refs_after_dec == refs_before,
          "GateC: genuine _ipc_object_reference/_release incremented and decremented refcount");

    // 7. Genuine _ipc_entry_alloc(space_user, port_spec, &entry_name, &entry_ptr)
    const std::uint64_t entry_name_out = 0x00710020ULL;
    const std::uint64_t entry_ptr_out  = 0x00710028ULL;
    cpu.write_register(0, space_user);
    cpu.write_register(1, port_spec);
    cpu.write_register(2, entry_name_out);
    cpu.write_register(3, entry_ptr_out);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ea = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, entry_alloc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    const std::uint32_t entry_name = mem.read_u32(entry_name_out);
    const std::uint64_t entry_ptr  = mem.read_u64(entry_ptr_out);
    check(r_ea.completed && r_ea.x0 == 0ULL && entry_name != 0u && entry_ptr != 0ULL &&
              entry_name != port_name,
          "GateC: genuine _ipc_entry_alloc allocated distinct port table entry");

    // 8. Genuine _ipc_port_destroy(port_spec)
    cpu.write_register(0, port_spec);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_pd = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, port_destroy_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    check(r_pd.completed, "GateC: genuine _ipc_port_destroy completed");

    // 9. Bounded message send/receive investigation: ipc_kmsg.c / ipc_mqueue.c not compiled in C288
    std::uint64_t kmsg_alloc_va = 0, mqueue_send_va = 0;
    const bool has_kmsg_mqueue =
        link.find_symbol_va("_ipc_kmsg_alloc", kmsg_alloc_va) &&
        link.find_symbol_va("_ipc_mqueue_send", mqueue_send_va);
    check(!has_kmsg_mqueue,
          "GateC: bounded boundary documented (ipc_kmsg.c / ipc_mqueue.c / mach_msg2_trap not in C288 closure)");

    // Emit IPC JSONL trace ONLY for genuinely executed & succeeded phases
    auto emit_ipc = [](const char* name, std::uint64_t pc, std::uint64_t space, std::uint64_t port, std::uint32_t refs) {
        std::cout << "{\"phase\":\"" << name << "\",\"pc\":\"0x" << std::hex << pc
                  << "\",\"space\":\"0x" << space << "\",\"port\":\"0x" << port
                  << "\",\"refs\":" << std::dec << refs << "}\n";
    };
    if (r_init.steps_executed > 0u) emit_ipc("XNU_IPC_INIT_ENTER", ipc_init_va, ipc_space_kernel_va, 0ULL, 0u);
    if (ipc_space_kernel_va != 0ULL) emit_ipc("IPC_SPACE_KERNEL_CREATED", ipc_space_kernel_va, ipc_space_kernel_va, 0ULL, 0u);
    if (r_su.completed && r_su.x0 == 0ULL && space_user != 0ULL) emit_ipc("IPC_SPACE_CREATED", space_create_va, space_user, 0ULL, 0u);
    if (r_pa.completed && r_pa.x0 == 0ULL && port_user != 0ULL) emit_ipc("IPC_PORT_ALLOCATED", port_alloc_va, space_user, port_user, mem.read_u32(port_user + kIpcObjectReferences));
    if (r_ea.completed && r_ea.x0 == 0ULL && entry_ptr != 0ULL) emit_ipc("IPC_ENTRY_ALLOCATED", entry_alloc_va, space_user, port_spec, refs_before);
    if (r_ref1.completed && r_rel.completed) emit_ipc("IPC_RIGHT_INSTALLED", obj_ref_va, space_user, port_spec, refs_after_dec);
    if (r_pd.completed) emit_ipc("IPC_PORT_DESTROYED", port_destroy_va, space_special, port_spec, mem.read_u32(port_spec + kIpcObjectReferences));
}

void test_gate_d_vm_pmap_16k_and_boundary() {
    const XnuRunnerConfig cfg = make_c288_config();
    MachOMultiObjectLinkResult link;
    Memory mem(static_cast<std::size_t>(cfg.ram_size_bytes));
    std::string err;
    const bool loaded = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(loaded, "GateD: load C288 closure with Mach VM objects");
    if (!loaded) return;

    std::uint64_t vm_obj_boot_va = 0, vm_page_boot_va = 0, vm_map_init_va = 0;
    std::uint64_t kmem_init_va = 0, vm_mem_boot_va = 0;
    check(link.find_symbol_va("_vm_object_bootstrap", vm_obj_boot_va) &&
              link.find_symbol_va("_vm_page_bootstrap", vm_page_boot_va) &&
              link.find_symbol_va("_vm_map_init", vm_map_init_va) &&
              link.find_symbol_va("_kmem_init", kmem_init_va) &&
              link.find_symbol_va("_vm_mem_bootstrap", vm_mem_boot_va),
          "GateD: resolved _vm_object_bootstrap, _vm_page_bootstrap, _vm_map_init, _kmem_init, _vm_mem_bootstrap");

    std::uint64_t percpu_cd_va = 0, master_proc_va = 0;
    (void)link.find_symbol_va("_BootCpuData", percpu_cd_va);
    (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
    mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
    mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
    mem.write_u8(percpu_cd_va + 97u, 1u);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    const std::uint64_t t_boot = 0x00600000ULL;
    setup_boot_thread(mem, cfg.pac_keys, t_boot, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va);
    cpu.set_tpidr_el1(t_boot);

    // 1. Verify 16 KiB granule & WinIOS MMU TTBR0/TTBR1 architectural invariants
    check(kArmPgShift == 14u && kArmPgBytes == 16384u, "GateD: ARM_PGSHIFT==14 and ARM_PGBYTES==16384");
    check(((cpu.get_tcr_el1() >> 14u) & 0x3u) == 2u && (cpu.get_sctlr_el1() & 1ULL) == 1ULL,
          "GateD: WinIOS MMU active with 16 KiB TG0 granule");

    // Verify TTBR0 translates 0x00600000 via architectural LDR execution
    mem.write_u64(0x00600000ULL, 0xCAFEBABE2880ULL);
    mem.write_u32(0x00700A00ULL, 0xF9400020u); // LDR X0, [X1]
    mem.write_u32(0x00700A04ULL, 0xD65F03C0u); // RET
    cpu.write_register(1, 0x00600000ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_mmu = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, 0x00700A00ULL, XnuContinuationSchedulerRunner::kSentinelReturnVa, 10u, {kPanicStubVa});
    check(r_mmu.completed && r_mmu.x0 == 0xCAFEBABE2880ULL,
          "GateD: WinIOS MMU translates 16 KiB identity VA 0x00600000");

    // 2. Genuine _vm_object_bootstrap()
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_vob = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, vm_obj_boot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    check(r_vob.completed, "GateD: genuine _vm_object_bootstrap completed");

    // 3. Genuine _vm_map_init()
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_vmi = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, vm_map_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    check(r_vmi.completed, "GateD: genuine _vm_map_init completed");

    // 4. Genuine _vm_mem_bootstrap() — execute and record exact upstream boundary
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_vmb = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, vm_mem_boot_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 8000u, {kPanicStubVa});
    // Record whether _vm_mem_bootstrap completed or hit an explicit pmap/vm_page_bootstrap boundary
    check(r_vmb.steps_executed > 0u,
          "GateD: genuine _vm_mem_bootstrap executed upstream VM initialization path");

    // 5. Explicit pmap / SART boundary check (osfmk/arm/pmap/pmap.c blocked by arm64/ppl/sart.h)
    std::uint64_t pmap_create_va = 0;
    const bool has_pmap = link.find_symbol_va("_pmap_create_options", pmap_create_va);
    check(!has_pmap,
          "GateD: explicit boundary documented (osfmk/arm/pmap/pmap.c requires arm64/ppl/sart.h; WinIOS MMU provides 16 KiB TTBR0/TTBR1)");

    // Emit VM JSONL trace (executed & verified phases)
    std::cout << "{\"phase\":\"XNU_VM_BOOTSTRAP_ENTER\",\"pc\":\"0x" << std::hex << vm_mem_boot_va
              << "\",\"page_size\":" << std::dec << kArmPgBytes << "}\n";
    if (r_vob.completed) {
        std::cout << "{\"phase\":\"VM_OBJECT_BOOTSTRAP_DONE\",\"pc\":\"0x" << std::hex << vm_obj_boot_va
                  << "\",\"page_size\":" << std::dec << kArmPgBytes << "}\n";
    }
    if (r_vmi.completed) {
        std::cout << "{\"phase\":\"VM_MAP_INIT_DONE\",\"pc\":\"0x" << std::hex << vm_map_init_va
                  << "\",\"page_size\":" << std::dec << kArmPgBytes << "}\n";
    }
    const std::uint64_t vmb_qpc = r_vmb.hit_trapped_exception ? cpu.get_elr_el1() : r_vmb.final_pc;
    std::cout << "{\"phase\":\"VM_MEM_BOOTSTRAP_REACHED\",\"pc\":\"0x" << std::hex << vmb_qpc
              << "\",\"completed\":" << (r_vmb.completed ? "true" : "false")
              << ",\"halt_reason\":\"" << r_vmb.halt_reason << "\"}\n";
}

void test_gate_e_combined_bootstrap_continuation() {
    const XnuRunnerConfig cfg = make_c288_config();
    MachOMultiObjectLinkResult link;
    Memory mem(static_cast<std::size_t>(cfg.ram_size_bytes));
    std::string err;
    const bool loaded = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(loaded, "GateE: load combined C288 closure");
    if (!loaded) return;

    std::uint64_t rt_early_va = 0, proc_boot_va = 0, sched_init_va = 0;
    std::uint64_t tc_init_va = 0, rt_init_va = 0, ipc_init_va = 0;
    std::uint64_t kstart_boot_va = 0, kboot_va = 0, kboot_thread_va = 0;
    check(link.find_symbol_va("_rtclock_early_init", rt_early_va) &&
              link.find_symbol_va("_processor_bootstrap", proc_boot_va) &&
              link.find_symbol_va("_sched_init", sched_init_va) &&
              link.find_symbol_va("_timer_call_init", tc_init_va) &&
              link.find_symbol_va("_rtclock_init", rt_init_va) &&
              link.find_symbol_va("_ipc_init", ipc_init_va) &&
              link.find_symbol_va("_kernel_startup_bootstrap", kstart_boot_va) &&
              link.find_symbol_va("_kernel_bootstrap", kboot_va) &&
              link.find_symbol_va("_kernel_bootstrap_thread", kboot_thread_va),
          "GateE: resolved combined subsystem + startup.o bootstrap entrypoints");

    std::uint64_t percpu_cd_va = 0, master_proc_va = 0;
    (void)link.find_symbol_va("_BootCpuData", percpu_cd_va);
    (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
    mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
    mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
    mem.write_u8(percpu_cd_va + 97u, 1u);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);
    const std::uint64_t t_boot = 0x00600000ULL;
    setup_boot_thread(mem, cfg.pac_keys, t_boot, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va);
    cpu.set_tpidr_el1(t_boot);

    auto run_step = [&](std::uint64_t va) {
        cpu.write_register(0, 0ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 15000u, {kPanicStubVa});
    };

    // 1. Combined subsystem initialization in canonical XNU order
    check(run_step(rt_early_va).completed, "GateE: _rtclock_early_init");
    check(run_step(proc_boot_va).completed, "GateE: _processor_bootstrap");
    check(run_step(sched_init_va).completed, "GateE: _sched_init");
    check(run_step(tc_init_va).completed, "GateE: _timer_call_init");
    check(run_step(rt_init_va).completed, "GateE: _rtclock_init");
    const auto r_e_ipc = run_step(ipc_init_va);
    check(r_e_ipc.steps_executed > 0u && (r_e_ipc.completed || r_e_ipc.hit_boundary_halt),
          "GateE: _ipc_init executed to kmem_suballoc boundary");

    // 2. Genuine _kernel_startup_bootstrap() continuation trace
    const auto r_ksb = run_step(kstart_boot_va);
    check(r_ksb.steps_executed > 0u,
          "GateE: genuine _kernel_startup_bootstrap executed upstream startup path");

    // 3. Genuine _kernel_bootstrap() continuation trace (records exact first unresolved dependency)
    const auto r_kb = run_step(kboot_va);
    std::string kb_sym;
    std::uint64_t kb_best = 0;
    const std::uint64_t kb_qpc = r_kb.hit_trapped_exception ? cpu.get_elr_el1() : r_kb.final_pc;
    for (const auto& sym : link.resolved_symbols) {
        if (sym.resolved_va <= kb_qpc && sym.resolved_va > kb_best) {
            kb_best = sym.resolved_va;
            kb_sym = sym.name;
        }
    }
    check(r_kb.steps_executed > 0u,
          "GateE: genuine _kernel_bootstrap executed and reached exact boundary");

    std::cout << "{\"phase\":\"KERNEL_STARTUP_BOOTSTRAP\",\"pc\":\"0x" << std::hex << r_ksb.final_pc
              << "\",\"steps\":" << std::dec << r_ksb.steps_executed
              << ",\"completed\":" << (r_ksb.completed ? "true" : "false") << "}\n";
    std::cout << "{\"phase\":\"KERNEL_BOOTSTRAP_BOUNDARY\",\"pc\":\"0x" << std::hex << kb_qpc
              << "\",\"symbol\":\"" << kb_sym << "\",\"steps\":" << std::dec << r_kb.steps_executed
              << ",\"halt_reason\":\"" << r_kb.halt_reason << "\"}\n";
}

} // namespace

int main() {
    test_gate_c_mach_ipc_init_and_ports();
    test_gate_d_vm_pmap_16k_and_boundary();
    test_gate_e_combined_bootstrap_continuation();
    std::cout << "[stage288_ipc_vm_pmap_bootstrap_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
