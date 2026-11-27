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
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

XnuRunnerConfig make_c288_config() {
    XnuRunnerConfig cfg;
    cfg.use_genuine_dualq_and_waitq = true;
    cfg.use_genuine_termination_and_ipi = true;
    cfg.use_genuine_bootstrap_and_subsystems = true;
    cfg.ram_size_bytes = 0x01000000ULL;
    cfg.extra_bindings.push_back({
        "_panic",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kPanicStubVa,
        "panic halt boundary"
    });
    return cfg;
}

void setup_thread(Memory& mem,
                  const PacKeyRing& keys,
                  std::uint64_t thread_va,
                  std::uint64_t cpudata_va,
                  std::uint64_t kstack_base,
                  std::uint64_t kstackptr_va,
                  std::uint64_t processor_va,
                  std::uint32_t ctid,
                  std::int16_t pri,
                  std::uint32_t state) {
    const std::uint64_t ksp_slot = thread_va + kThreadKstackptr;
    const std::uint64_t signed_ksp = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, kstackptr_va, kThreadKstackptrDisc, ksp_slot, true, PacKeyType::DataA);
    mem.write_u64(ksp_slot, signed_ksp);
    mem.write_u64(thread_va + kThreadKernelStack, kstack_base);
    mem.write_u64(thread_va + kThreadReservedStack, kstack_base);
    mem.write_u64(thread_va + kThreadCpuDatap, cpudata_va);
    mem.write_u32(thread_va + kThreadPreemptionCount, 0u);
    mem.write_u32(thread_va + kThreadState, state);
    mem.write_u16(thread_va + kThreadSchedPri, static_cast<std::uint16_t>(pri));
    mem.write_u16(thread_va + kThreadBasePri, static_cast<std::uint16_t>(pri));
    mem.write_u64(thread_va + kThreadLastProcessor, processor_va);
    mem.write_u32(thread_va + kThreadCtidOffset, ctid);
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
    mem.write_u32(thread_va + kThreadSchedLockOffset + 12u, 0u);
    mem.write_u64(thread_va + kThreadMutex + 0u, 0ULL);
    mem.write_u64(thread_va + kThreadMutex + 8u, 0ULL);

    mem.write_u32(kKernelTaskVa + 16u, 2u);
    mem.write_u8(kKernelTaskVa + 20u, 1u);
    mem.write_u8(kKernelTaskVa + 21u, 1u);
}

void test_c288_compiler_verified_abi_constants() {
    check(kSizeofTimerCall == 128u, "ABI: kSizeofTimerCall == 128");
    check(kSizeofIpcObject == 8u, "ABI: kSizeofIpcObject == 8");
    check(kSizeofIpcSpace == 120u, "ABI: kSizeofIpcSpace == 120");
    check(kSizeofIpcEntry == 24u, "ABI: kSizeofIpcEntry == 24");
    check(kSizeofIpcMqueue == 32u, "ABI: kSizeofIpcMqueue == 32");
    check(kSizeofIpcPort == 144u, "ABI: kSizeofIpcPort == 144");
    check(kSizeofIpcKmsg == 80u, "ABI: kSizeofIpcKmsg == 80");
    check(kSizeofVmMap == 160u, "ABI: kSizeofVmMap == 160");
    check(kSizeofVmMapEntry == 80u, "ABI: kSizeofVmMapEntry == 80");
    check(kSizeofVmObject == 224u, "ABI: kSizeofVmObject == 224");
    check(kSizeofPmap == 224u, "ABI: kSizeofPmap == 224");
    check(kProcessorStartingPri == 80u, "ABI: kProcessorStartingPri == 80");
    check(kProcessorQuantumEnd == 88u, "ABI: kProcessorQuantumEnd == 88");
    check(kProcessorLastDispatch == 96u, "ABI: kProcessorLastDispatch == 96");
    check(kProcessorDeadline == 112u, "ABI: kProcessorDeadline == 112");
    check(kProcessorSelf == 1408u, "ABI: kProcessorSelf == 1408");
    check(kPsetNode == 15664u, "ABI: kPsetNode == 15664");
    check(kCpuDataActiveStack == 48u, "ABI: kCpuDataActiveStack == 48");
    check(kCpuDataRtcPop == 256u, "ABI: kCpuDataRtcPop == 256");
    check(kIpcObjectBits == 0u && kIpcObjectReferences == 4u, "ABI: ipc_object fields");
    check(kIpcSpaceBits == 16u && kIpcSpaceTable == 32u, "ABI: ipc_space fields");
    check(kIpcPortObject == 0u && kIpcPortMessages == 32u, "ABI: ipc_port fields");
    check(kIpcPortMscount == 124u && kIpcPortSrights == 128u, "ABI: ipc_port rights/mscount");
    check(kPmapTte == 0u, "ABI: kPmapTte == 0");
    check(kPmapTtep == 8u, "ABI: kPmapTtep == 8");
    check(kPmapMin == 16u, "ABI: kPmapMin == 16");
    check(kPmapMax == 24u, "ABI: kPmapMax == 24");
    check(kPmapRefCount == 184u, "ABI: kPmapRefCount == 184");
    check(kPmapHwAsid == 196u, "ABI: kPmapHwAsid == 196");
    check(kIpcSpaceLock == 0u, "ABI: kIpcSpaceLock == 0");
    check(kIpcMqueueMsgcount == 16u, "ABI: kIpcMqueueMsgcount == 16");
    check(kIpcMqueueQlimit == 18u, "ABI: kIpcMqueueQlimit == 18");
    check(kArmPgShift == 14u && kArmPgBytes == 16384u, "ABI: 16 KiB ARM64 granule");
    check((kArmPgBytes & (kArmPgBytes - 1u)) == 0u, "ABI: 16 KiB granule is power of 2");
    check((1ULL << kArmPgShift) == kArmPgBytes, "ABI: 1 << kArmPgShift == kArmPgBytes");
}

void test_ipc_vm_adversarial_and_repeated_init() {
    const XnuRunnerConfig cfg = make_c288_config();
    MachOMultiObjectLinkResult link;
    Memory mem(static_cast<std::size_t>(cfg.ram_size_bytes));
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Adv: load C288 closure");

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
    setup_thread(mem, cfg.pac_keys, t_boot, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va, 1u, 95, kThRun);
    cpu.set_tpidr_el1(t_boot);

    std::uint64_t ipc_init_va = 0, space_create_va = 0, entry_alloc_va = 0;
    std::uint64_t rt_early_va = 0, tc_init_va = 0, vm_obj_boot_va = 0;
    (void)link.find_symbol_va("_ipc_init", ipc_init_va);
    (void)link.find_symbol_va("_ipc_space_create", space_create_va);
    (void)link.find_symbol_va("_ipc_entry_alloc", entry_alloc_va);
    (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
    (void)link.find_symbol_va("_timer_call_init", tc_init_va);
    (void)link.find_symbol_va("_vm_object_bootstrap", vm_obj_boot_va);

    auto run_fn = [&](std::uint64_t va, std::uint64_t a0 = 0, std::uint64_t a1 = 0, std::uint64_t a2 = 0, std::uint64_t a3 = 0) {
        cpu.write_register(0, a0);
        cpu.write_register(1, a1);
        cpu.write_register(2, a2);
        cpu.write_register(3, a3);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        return XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 30000u, {kPanicStubVa});
    };

    check(run_fn(rt_early_va).completed, "Adv: _rtclock_early_init first call");
    check(run_fn(rt_early_va).completed, "Adv: _rtclock_early_init repeated idempotent call");
    check(run_fn(tc_init_va).completed, "Adv: _timer_call_init first call");
    check(run_fn(vm_obj_boot_va).completed, "Adv: _vm_object_bootstrap first call");
    const auto r_ipc_adv = run_fn(ipc_init_va);
    check(r_ipc_adv.steps_executed > 0u && (r_ipc_adv.completed || r_ipc_adv.hit_boundary_halt),
          "Adv: _ipc_init executed to kmem_suballoc boundary");

    // Create inactive space -> ipc_entry_alloc must return KERN_INVALID_TASK (is_table == NULL)
    const std::uint64_t space_out = 0x00710000ULL;
    check(run_fn(space_create_va, 0ULL, space_out).completed, "Adv: _ipc_space_create");
    const std::uint64_t space = mem.read_u64(space_out);
    check(space != 0ULL, "Adv: allocated space != NULL");
    const std::uint64_t saved_table = mem.read_u64(space + kIpcSpaceTable);
    check(saved_table != 0ULL, "Adv: newly created space has non-null is_table");
    mem.write_u64(space + kIpcSpaceTable, 0ULL);
    mem.write_u32(space + kIpcSpaceBits, 0u);
    const auto r_inact = run_fn(entry_alloc_va, space, 0ULL, 0x00710010ULL, 0x00710018ULL);
    check(r_inact.completed && r_inact.x0 != 0ULL,
          "Adv: _ipc_entry_alloc on inactive space returns non-zero error");

    // Regression: ___kalloc_array_decode returns (ptr, 0x400) for non-null and (0, 0) for null
    std::uint64_t kalloc_dec_va = 0, rbgb_va = 0, port_alloc_va = 0, port_destroy_va = 0;
    (void)link.find_symbol_va("___kalloc_array_decode", kalloc_dec_va);
    (void)link.find_symbol_va("_random_bool_gen_bits", rbgb_va);
    (void)link.find_symbol_va("_ipc_port_alloc", port_alloc_va);
    (void)link.find_symbol_va("_ipc_port_destroy", port_destroy_va);
    const auto r_dec_null = run_fn(kalloc_dec_va, 0ULL);
    check(r_dec_null.completed && r_dec_null.x0 == 0ULL && cpu.read_register(1) == 0ULL,
          "Reg: ___kalloc_array_decode(NULL) returns (0, 0)");
    const auto r_dec_valid = run_fn(kalloc_dec_va, saved_table);
    check(r_dec_valid.completed && r_dec_valid.x0 == saved_table && cpu.read_register(1) == 0x400ULL,
          "Reg: ___kalloc_array_decode(ptr) returns (ptr, 0x400)");

    // Regression: _random_bool_gen_bits advances seed and produces bounded bits
    const std::uint64_t bg_va = 0x00710100ULL;
    mem.write_u32(bg_va, 0x12345678u);
    std::uint32_t seen_mask = 0u;
    for (std::uint32_t iter = 0; iter < 8u; ++iter) {
        const auto r_rb = run_fn(rbgb_va, bg_va, 0ULL, 0ULL, 1ULL);
        check(r_rb.completed && r_rb.x0 <= 1ULL, "Reg: _random_bool_gen_bits(1 bit) bounded");
        seen_mask |= (1u << static_cast<std::uint32_t>(r_rb.x0));
    }
    check(seen_mask == 0x3u, "Reg: _random_bool_gen_bits produces both 0 and 1 (not stuck at constant)");

    // Regression: allocate and destroy 10 distinct ports in a fresh active space
    const std::uint64_t space2_out = 0x00710200ULL;
    check(run_fn(space_create_va, 0ULL, space2_out).completed, "Reg: second _ipc_space_create");
    const std::uint64_t space2 = mem.read_u64(space2_out);
    check(space2 != 0ULL && space2 != space, "Reg: second space is distinct");
    std::vector<std::uint32_t> names;
    for (std::uint32_t pi = 0; pi < 10u; ++pi) {
        const std::uint64_t n_out = 0x00710300ULL + pi * 16u;
        const std::uint64_t p_out = n_out + 8u;
        const auto r_pa = run_fn(port_alloc_va, space2, 0ULL, n_out, p_out);
        const std::uint32_t nm = mem.read_u32(n_out);
        const std::uint64_t pt = mem.read_u64(p_out);
        check(r_pa.completed && r_pa.x0 == 0ULL && nm != 0u && pt != 0ULL,
              "Reg: multi-port _ipc_port_alloc succeeded");
        names.push_back(nm);
        check(mem.read_u32(pt + kIpcObjectReferences) >= 1u, "Reg: allocated port has refcount >= 1");
        check(run_fn(port_destroy_va, pt).completed, "Reg: _ipc_port_destroy on allocated port");
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        for (std::size_t j = i + 1; j < names.size(); ++j) {
            check(names[i] != names[j], "Reg: allocated port names are unique");
        }
    }

    // ARM64e context & unmapped VA fault check
    check(cpu.get_pstate_pan() && cpu.get_pstate_ssbs() && cpu.get_daif() == 0xFu,
          "Adv: ARM64e PAN/SSBS/DAIF preserved across IPC & VM calls");
    mem.write_u32(0x00700A00ULL, 0xF9400020u); // LDR X0, [X1]
    mem.write_u32(0x00700A04ULL, 0xD65F03C0u); // RET
    cpu.write_register(1, 0x20000000ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_unmapped = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, 0x00700A00ULL, XnuContinuationSchedulerRunner::kSentinelReturnVa, 10u, {kPanicStubVa});
    check(r_unmapped.hit_trapped_exception, "Adv: unmapped 16 KiB VA 0x20000000 rejected by MMU");
}

void test_smp_cross_core_timer_and_deterministic_replay() {
    auto run_scenario = [](std::uint64_t& out_counter, std::uint32_t& out_runq_count, bool& out_core1_woke) {
        const XnuRunnerConfig cfg = make_c288_config();
        MachOMultiObjectLinkResult link;
        winios::SMPCluster cluster(2u, cfg.ram_size_bytes);
        Memory& mem = cluster.get_memory();
        std::string err;
        const bool ok = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
        check(ok, "SMP/Replay: load C288 closure");
        if (!ok) return;

        for (std::uint32_t core = 0; core < 2u; ++core) {
            CPU& c = cluster.get_core(core);
            XnuContinuationSchedulerRunner::configure_arm64e_cpu(c, cfg.pac_keys, 0x00621800ULL + core * 0x4000ULL, true, 0xFu);
            c.set_pstate_ssbs(true);
            enable_16k_identity_mmu(c, mem);
            c.set_vbar_el1(0x007F0000ULL);
        }

        std::uint64_t percpu_cd_va = 0, master_proc_va = 0, pset0_va = 0;
        (void)link.find_symbol_va("_BootCpuData", percpu_cd_va);
        (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
        (void)link.find_symbol_va("_pset0", pset0_va);
        mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
        mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
        mem.write_u8(percpu_cd_va + 97u, 1u);

        const std::uint64_t t0 = 0x00600000ULL;
        setup_thread(mem, cfg.pac_keys, t0, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va, 1u, 31, kThRun);
        cluster.get_core(0).set_tpidr_el1(t0);
        cluster.get_core(1).set_tpidr_el1(t0);

        std::uint64_t rt_early_va = 0, proc_boot_va = 0, sched_init_va = 0;
        std::uint64_t tc_init_va = 0, rt_init_va = 0, tq_cpu_va = 0, tc_queue_init_va = 0;
        std::uint64_t tc_enter_va = 0, global_eventq_va = 0, waitq_init_va = 0;
        std::uint64_t assert_wait_va = 0, block_reason_va = 0, wakeup_prim_va = 0, rt_intr_va = 0;
        (void)link.find_symbol_va("_rtclock_early_init", rt_early_va);
        (void)link.find_symbol_va("_processor_bootstrap", proc_boot_va);
        (void)link.find_symbol_va("_sched_init", sched_init_va);
        (void)link.find_symbol_va("_timer_call_init", tc_init_va);
        (void)link.find_symbol_va("_rtclock_init", rt_init_va);
        (void)link.find_symbol_va("_timer_queue_cpu", tq_cpu_va);
        (void)link.find_symbol_va("_timer_call_queue_init", tc_queue_init_va);
        (void)link.find_symbol_va("_timer_call_enter_with_leeway", tc_enter_va);
        (void)link.find_symbol_va("__global_eventq", global_eventq_va);
        (void)link.find_symbol_va("_waitq_init", waitq_init_va);
        (void)link.find_symbol_va("_assert_wait", assert_wait_va);
        (void)link.find_symbol_va("_thread_block_reason", block_reason_va);
        (void)link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va);
        (void)link.find_symbol_va("_rtclock_intr", rt_intr_va);

        std::uint64_t cde_va = 0, master_proc_slot = 0;
        if (link.find_symbol_va("_CpuDataEntries", cde_va)) {
            mem.write_u64(cde_va + 0u, percpu_cd_va);
            mem.write_u64(cde_va + 8u, percpu_cd_va);
        }
        if (link.find_symbol_va("_master_processor", master_proc_slot) && mem.read_u64(master_proc_slot) != 0ULL) {
            master_proc_va = mem.read_u64(master_proc_slot);
        }

        CPU& cpu0 = cluster.get_core(0);
        auto run0 = [&](std::uint64_t va, std::uint64_t a0 = 0) {
            cpu0.write_register(0, a0);
            cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
            return XnuContinuationSchedulerRunner::run_bounded(
                cpu0, mem, va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 25000u, {kPanicStubVa});
        };
        check(run0(rt_early_va).completed, "SMP/Replay: _rtclock_early_init");
        check(run0(proc_boot_va).completed, "SMP/Replay: _processor_bootstrap");
        check(run0(sched_init_va).completed, "SMP/Replay: _sched_init");
        check(run0(tc_init_va).completed, "SMP/Replay: _timer_call_init");
        check(run0(rt_init_va).completed, "SMP/Replay: _rtclock_init");
        mem.write_u32(master_proc_va + kProcessorState, kProcessorStateRunning);
        mem.write_u32(pset0_va + kPsetOnlineProcessorCount, 1u);
        mem.write_u64(pset0_va + kPsetCpuAvailableMap, 1ULL);
        mem.write_u64(pset0_va + kPsetCpuStateMap + kProcessorStateRunning * 8u, 1ULL);
        const auto r_tq = run0(tq_cpu_va, 0ULL);
        check(r_tq.completed && run0(tc_queue_init_va, r_tq.x0).completed, "SMP/Replay: timer_queue_cpu(0) init");

        // Setup timer callback waking kEventCrossCore (mapped in guest RAM, waking t_core1)
        constexpr std::uint64_t kEventCrossCore = 0x0070B288ULL;
        const std::uint64_t t_core1 = 0x00606000ULL;
        const std::uint64_t t_idle  = 0x00604000ULL;
        setup_thread(mem, cfg.pac_keys, t_idle, percpu_cd_va, 0x00624000ULL, 0x00625800ULL, master_proc_va, 2u, 0, kThRun);
        setup_thread(mem, cfg.pac_keys, t_core1, percpu_cd_va, 0x00626000ULL, 0x00627800ULL, master_proc_va, 3u, 31, kThRun);
        mem.write_u64(master_proc_va + kProcessorActiveThread, t_core1);
        mem.write_u64(master_proc_va + kProcessorIdleThread, t_idle);
        mem.write_u32(master_proc_va + kProcessorCurrentPri, 31u);
        mem.write_u64(percpu_cd_va + kCpuDataActiveThread, t_core1);

        cpu0.write_register(0, kEventCrossCore);
        cpu0.write_register(1, 8ULL);
        cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
            cpu0, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
        if (!r_geq.completed) {
            std::cerr << "[DIAG smp r_geq] va=0x" << std::hex << global_eventq_va << " ok=" << r_geq.completed
                      << " halt='" << r_geq.halt_reason << "' elr=0x" << cpu0.get_elr_el1()
                      << " far=0x" << cpu0.get_far_el1() << std::dec << "\n";
        }
        cpu0.write_register(0, r_geq.x0);
        cpu0.write_register(1, 1u);
        cpu0.write_register(2, 0u);
        cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_wi = XnuContinuationSchedulerRunner::run_bounded(
            cpu0, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
        if (!r_wi.completed) {
            std::cerr << "[DIAG smp r_wi] ok=" << r_wi.completed << " halt='" << r_wi.halt_reason
                      << "' pc=0x" << std::hex << r_wi.final_pc << " geq=0x" << r_geq.x0 << std::dec << "\n";
        }

        // t_core1 asserts wait & blocks onto t_idle
        cpu0.set_tpidr_el1(t_core1);
        cpu0.write_register(0, kEventCrossCore);
        cpu0.write_register(1, 0ULL);
        cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_aw = XnuContinuationSchedulerRunner::run_bounded(
            cpu0, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
        if (!r_aw.completed) {
            std::cerr << "[DIAG smp r_aw] ok=" << r_aw.completed << " halt='" << r_aw.halt_reason
                      << "' pc=0x" << std::hex << r_aw.final_pc << " x0=0x" << r_aw.x0 << std::dec << "\n";
        }

        const std::uint64_t cont_idle = 0x00700680ULL;
        mem.write_u32(cont_idle, 0xD65F03C0u); // RET
        const std::uint64_t signed_idle = XnuContinuationSchedulerRunner::sign_xnu_pointer(
            cfg.pac_keys, cont_idle, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
        mem.write_u64(t_idle + kThreadContinuation, signed_idle);
        mem.write_u64(t_idle + kThreadKernelStack, 0ULL);
        cpu0.write_register(0, t_idle);
        cpu0.write_register(1, 0ULL);
        cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        std::uint64_t setrun_va = 0;
        (void)link.find_symbol_va("_thread_setrun", setrun_va);
        cpu0.write_register(0, t_idle);
        cpu0.write_register(1, 0ULL);
        cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            cpu0, mem, setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

        const std::uint64_t cont_c1 = 0x00700600ULL;
        mem.write_u32(cont_c1, 0xD65F03C0u);
        const std::uint64_t signed_c1 = XnuContinuationSchedulerRunner::sign_xnu_pointer(
            cfg.pac_keys, cont_c1, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
        cpu0.set_tpidr_el1(t_core1);
        cpu0.write_register(0, signed_c1);
        cpu0.write_register(1, 0x5119CAFEULL);
        cpu0.write_register(2, 0ULL);
        cpu0.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_blk = XnuContinuationSchedulerRunner::run_bounded(
            cpu0, mem, block_reason_va, cont_idle, 4000u, {kPanicStubVa});
        if (!r_blk.completed || cpu0.get_tpidr_el1() != t_idle) {
            std::string fn, pmsg;
            for (const auto& sym : link.resolved_symbols) {
                if (sym.resolved_va == r_blk.final_pc) { fn = sym.name; break; }
            }
            if (r_blk.x0 >= 0x10000ULL && r_blk.x0 < 0x800000ULL) {
                for (std::size_t i = 0; i < 120u; ++i) {
                    const char c = static_cast<char>(mem.read_u8(r_blk.x0 + i));
                    if (c == '\0') break;
                    pmsg.push_back(c);
                }
            }
            std::cerr << "[DIAG smp r_blk] ok=" << r_blk.completed << " halt='" << r_blk.halt_reason
                      << "' pc=0x" << std::hex << r_blk.final_pc << " (" << fn << ") tpidr=0x" << cpu0.get_tpidr_el1()
                      << " x0=0x" << r_blk.x0 << " ('" << pmsg << "') lock=0x" << mem.read_u64(r_blk.sp)
                      << " owner=0x" << mem.read_u64(r_blk.sp + 8u) << std::dec << "\n";
            for (std::size_t di = 0u; di < r_blk.pc_trace.size(); ++di) {
                for (const auto& sym : link.resolved_symbols) {
                    if (sym.resolved_va == r_blk.pc_trace[di] && !sym.name.empty()) {
                        std::cerr << "  fn[" << di << "] " << sym.name << "\n";
                        break;
                    }
                }
            }
        }
        check(r_blk.completed && cpu0.get_tpidr_el1() == t_idle, "SMP/Replay: t_core1 blocked onto t_idle");

        // Core 1 (via genuine _thread_wakeup_prim) wakes t_core1 onto pset_runq
        CPU& cpu1 = cluster.get_core(1);
        cpu1.write_register(0, kEventCrossCore);
        cpu1.write_register(1, 0ULL);
        cpu1.write_register(2, 0ULL);
        cpu1.write_register(3, 1u);
        cpu1.write_register(4, 0ULL);
        cpu1.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_wk1 = XnuContinuationSchedulerRunner::run_bounded(
            cpu1, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});

        out_counter = cluster.get_virtual_time().get_virtual_counter(0u);
        out_runq_count = mem.read_u32(pset0_va + kPsetRunq + kRunQueueCount);
        out_core1_woke = r_wk1.completed && (out_runq_count == 1u);
        check(out_core1_woke, "SMP/Replay: Core 1 woke t_core1 onto shared pset_runq");
    };

    std::uint64_t c1 = 0, c2 = 0;
    std::uint32_t rq1 = 0, rq2 = 0;
    bool w1 = false, w2 = false;
    run_scenario(c1, rq1, w1);
    run_scenario(c2, rq2, w2);
    check(w1 && w2 && c1 == c2 && rq1 == rq2,
          "SMP/Replay: two independent runs produced identical deterministic counter and runqueue state");
}

} // namespace

int main() {
    test_c288_compiler_verified_abi_constants();
    test_ipc_vm_adversarial_and_repeated_init();
    test_smp_cross_core_timer_and_deterministic_replay();
    std::cout << "[stage288_smp_replay_adversarial_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
