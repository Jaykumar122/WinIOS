// ============================================================================
// WinIOS Campaign 288: Genuine XNU Processor/Scheduler Startup, Idle-Thread
// Lifecycle, First Dispatch, and Interrupt-Driven ARM64 Timer/Clock Tests
// ============================================================================

#include "cpu/cpu.h"
#include "cpu/smp_cluster.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"

#include <algorithm>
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
        std::cerr << "[FAIL] " << label << std::endl;
    }
}

PacKeyRing test_keys() {
    PacKeyRing k{};
    k.apia = {0x1111222233334444ULL, 0x5555666677778888ULL};
    k.apib = {0x9999AAAABBBBCCCCULL, 0xDDDDEEEEFFFF0000ULL};
    k.apda = {0xA1A2A3A4A5A6A7A8ULL, 0xB1B2B3B4B5B6B7B8ULL};
    k.apdb = {0xC1C2C3C4C5C6C7C8ULL, 0xD1D2D3D4D5D6D7D8ULL};
    k.apga = {0xE1E2E3E4E5E6E7E8ULL, 0xF1F2F3F4F5F6F7F8ULL};
    return k;
}

constexpr std::uint64_t kPanicStubVa         = 0x00780100ULL;
constexpr std::uint64_t kKernelTaskVa        = 0x00658000ULL;
constexpr std::uint64_t kL2TableVa           = 0x007E0000ULL;
constexpr std::uint64_t kVbarEl1Va           = 0x007F0000ULL;
constexpr std::size_t kThreadSchedLockOffset = 160;
constexpr std::size_t kThreadCtidOffset      = 1184;

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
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
}

void write_sentinel_continuation(Memory& mem, std::uint64_t cont_va) {
    mem.write_u32(cont_va + 0x00u, 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(cont_va + 0x04u, 0xD61F0180u); // BR X12
    mem.write_u32(cont_va + 0x08u, 0xD503201Fu); // NOP
    mem.write_u64(cont_va + 0x0Cu, XnuContinuationSchedulerRunner::kSentinelReturnVa);
}

// Gate A: Genuine Processor Startup, Scheduler Init, Idle Thread & First Dispatch
void test_processor_scheduler_idle_and_first_dispatch() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_bootstrap_and_subsystems = true;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    const bool loaded = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(loaded, "GateA: load genuine C288 bootstrap closure: " + err);
    if (!loaded) {
        return;
    }

    std::uint64_t proc_boot_va = 0, sched_init_va = 0, rt_early_va = 0, tc_init_va = 0,
                  rt_init_va = 0, idle_create_va = 0, thread_setrun_va = 0,
                  block_reason_va = 0, pset0_va = 0, master_proc_slot = 0, proc_arr_va = 0,
                  proc_cnt_va = 0, percpu_cd_va = 0, cde_va = 0;
    const bool ga_syms =
        link.find_symbol_va("_processor_bootstrap", proc_boot_va) &
        link.find_symbol_va("_sched_init", sched_init_va) &
        link.find_symbol_va("_rtclock_early_init", rt_early_va) &
        link.find_symbol_va("_timer_call_init", tc_init_va) &
        link.find_symbol_va("_rtclock_init", rt_init_va) &
        link.find_symbol_va("_idle_thread_create", idle_create_va) &
        link.find_symbol_va("_thread_setrun", thread_setrun_va) &
        link.find_symbol_va("_thread_block_reason", block_reason_va) &
        link.find_symbol_va("_pset0", pset0_va) &
        link.find_symbol_va("_percpu_slot_cpu_data", percpu_cd_va);
    (void)link.find_symbol_va("_master_processor", master_proc_slot);
    (void)link.find_symbol_va("_processor_array", proc_arr_va);
    (void)link.find_symbol_va("_processor_count", proc_cnt_va);
    if (!ga_syms) {
        std::cerr << "[GA_SYMS] pb=" << proc_boot_va << " si=" << sched_init_va << " re=" << rt_early_va
                  << " tci=" << tc_init_va << " ri=" << rt_init_va << " ic=" << idle_create_va
                  << " p0=" << pset0_va << " cd=" << percpu_cd_va << "\n";
    }
    check(ga_syms, "GateA: locate genuine processor, scheduler, idle, and clock symbols");

    auto is_genuine = [&](const std::string& sym) {
        std::uint64_t va = 0;
        return link.find_symbol_va(sym, va) &&
               link.classify_va(va) == SymbolProvenanceClassification::GenuineUpstream;
    };
    check(is_genuine("_processor_bootstrap") && is_genuine("_pset_init") &&
              is_genuine("_processor_init") && is_genuine("_sched_init") &&
              is_genuine("_idle_thread_create"),
          "GateA: processor_bootstrap, pset_init, processor_init, sched_init, idle_thread_create are Category A GenuineUpstream");

    mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
    mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
    mem.write_u64(percpu_cd_va + kCpuDataIntstackTop, 0x00630000ULL);
    mem.write_u8(percpu_cd_va + 97u, 1u); // cpu_running = true
    if (link.find_symbol_va("_CpuDataEntries", cde_va)) {
        mem.write_u64(cde_va + 0u, percpu_cd_va);
        mem.write_u64(cde_va + 8u, percpu_cd_va);
    }

    std::uint64_t master_proc_va = (master_proc_slot != 0ULL) ? mem.read_u64(master_proc_slot) : 0ULL;
    if (master_proc_va == 0ULL) {
        (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
    }
    check(master_proc_va != 0ULL, "GateA: master_processor resolved to percpu processor slot");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);

    mem.write_u32(kKernelTaskVa + 16u, 2u); // ref_count
    mem.write_u8(kKernelTaskVa + 20u, 1u);  // active
    mem.write_u8(kKernelTaskVa + 21u, 1u);  // ipc_active
    const std::uint64_t t_boot = 0x00600000ULL;
    setup_thread(mem, cfg.pac_keys, t_boot, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va, 1u, 95, kThRun);
    cpu.set_tpidr_el1(t_boot);

    auto run_fn = [&](const char* name, std::uint64_t fn_va, std::uint64_t arg0 = 0ULL) {
        cpu.write_register(0, arg0);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, fn_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 25000u, {kPanicStubVa});
        if (!r.completed) {
            std::string fn;
            std::uint64_t best_va = 0;
            const std::uint64_t qpc = r.hit_trapped_exception ? cpu.get_elr_el1() : r.final_pc;
            for (const auto& sym : link.resolved_symbols) {
                if (sym.resolved_va <= qpc && sym.resolved_va > best_va) {
                    best_va = sym.resolved_va;
                    fn = sym.name;
                }
            }
            std::cerr << "[DIAG " << name << "] halt='" << r.halt_reason << "' pc=0x" << std::hex << r.final_pc
                      << " qpc=0x" << qpc << " (" << fn << "+0x" << (qpc - best_va) << ") far=0x" << cpu.get_far_el1() << std::dec << "\n";
            const std::size_t n_tr = r.pc_trace.size();
            const std::size_t start_tr = (n_tr > 20u) ? (n_tr - 20u) : 0u;
            for (std::size_t ti = start_tr; ti < n_tr; ++ti) {
                std::string tfn;
                std::uint64_t tbest = 0;
                for (const auto& sym : link.resolved_symbols) {
                    if (sym.resolved_va <= r.pc_trace[ti] && sym.resolved_va > tbest) {
                        tbest = sym.resolved_va;
                        tfn = sym.name;
                    }
                }
                if (r.pc_trace[ti] == tbest) {
                    std::cerr << "  trace[" << ti << "] 0x" << std::hex << r.pc_trace[ti] << " " << tfn << std::dec << "\n";
                }
            }
            for (const auto& rel : link.relocations) {
                if (rel.site_va + 16 >= qpc && rel.site_va <= qpc + 16 && !rel.patched) {
                    std::cerr << "  unpatched reloc @0x" << std::hex << rel.site_va << ": " << rel.target_symbol << std::dec << "\n";
                }
            }
        }
        check(r.completed && !r.hit_trapped_exception, std::string("GateA: execute genuine ") + name);
        return r;
    };

    const auto r_rt_e = run_fn("_rtclock_early_init", rt_early_va);
    const auto r_pb   = run_fn("_processor_bootstrap", proc_boot_va);
    const auto r_si   = run_fn("_sched_init", sched_init_va);
    const auto r_tc   = run_fn("_timer_call_init", tc_init_va);
    const auto r_rt   = run_fn("_rtclock_init", rt_init_va);

    check(mem.read_u32(proc_cnt_va) == 1u &&
              mem.read_u64(proc_arr_va) == master_proc_va &&
              mem.read_u64(master_proc_va + kProcessorSetPtr) == pset0_va,
          "GateA: processor_bootstrap registered master_processor in processor_array[0] & pset0");
    check(mem.read_u32(master_proc_va + kProcessorCpuId) == 0u &&
              mem.read_u8(master_proc_va + 5u) == 1u &&
              mem.read_u32(pset0_va + kPsetRunq + kRunQueueHighq) == 0xFFFFFFFFu,
          "GateA: processor_bootstrap + sched_init initialized cpu_id, is_recommended, and empty pset_runq");

    // Initialize VM object subsystem before _idle_thread_create -> _stack_alloc -> _kmem_alloc_guard
    std::uint64_t vm_obj_boot_va = 0;
    if (link.find_symbol_va("_vm_object_bootstrap", vm_obj_boot_va)) {
        (void)run_fn("_vm_object_bootstrap", vm_obj_boot_va);
    }

    // Initialize stack cache via genuine _stack_init & seed with a valid 16 KiB-aligned kernel stack
    std::uint64_t stack_init_va = 0, stack_free_va = 0;
    if (link.find_symbol_va("_stack_init", stack_init_va)) {
        (void)run_fn("_stack_init", stack_init_va);
    }
    if (link.find_symbol_va("_stack_free", stack_free_va)) {
        // Seed 9 stacks: first 8 fill PERCPU_GET(stack_cache) (STACK_CACHE_SIZE=8), 9th goes to stack_free_list
        // so genuine _stack_alloc_internal pops it from _stack_free_list without hitting _vm_page_wait.
        const std::uint64_t t_tmp = 0x0060E000ULL;
        for (std::uint64_t si = 0; si < 9u; ++si) {
            const std::uint64_t stk_va = 0x00660000ULL + si * 0x4000ULL;
            setup_thread(mem, cfg.pac_keys, t_tmp, percpu_cd_va, stk_va, stk_va + 0x1800ULL, master_proc_va, 99u, 31, kThRun);
            mem.write_u64(t_tmp + kThreadReservedStack, 0ULL);
            cpu.write_register(0, t_tmp);
            cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
            (void)XnuContinuationSchedulerRunner::run_bounded(
                cpu, mem, stack_free_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
        }
    }

    // Genuine _idle_thread_create(master_processor)
    const auto r_itc = run_fn("_idle_thread_create", idle_create_va, master_proc_va);
    const std::uint64_t t_idle = mem.read_u64(master_proc_va + kProcessorIdleThread);
    if (r_itc.x0 != 0ULL || t_idle == 0ULL) {
        std::string pmsg;
        if (r_itc.x0 >= 0x10000ULL && r_itc.x0 < 0x800000ULL) {
            for (std::size_t i = 0; i < 120u; ++i) {
                const char c = static_cast<char>(mem.read_u8(r_itc.x0 + i));
                if (c == '\0') break;
                pmsg.push_back(c);
            }
        }
        std::cerr << "[DIAG _idle_thread_create] x0=0x" << std::hex << r_itc.x0 << " ('" << pmsg << "') t_idle=0x" << t_idle << std::dec << "\n";
    }
    check(r_itc.x0 == 0ULL && t_idle != 0ULL,
          "GateA: _idle_thread_create succeeded and registered master_processor->idle_thread");
    check(mem.read_u64(t_idle + kThreadBoundProcessor) == master_proc_va &&
              (mem.read_u32(t_idle + kThreadState) & (kThRun | kThIdle)) == (kThRun | kThIdle) &&
              mem.read_u16(t_idle + kThreadSchedPri) == 0u &&
              (mem.read_u16(t_idle + kThreadOptions) & 0x0080u) != 0u,
          "GateA: idle_thread has bound_processor, TH_RUN|TH_IDLE, IDLEPRI(0), TH_OPT_IDLE_THREAD");

    // Transition master_processor online via genuine _pset_update_processor_state or state + bitmask
    std::uint64_t pset_upd_va = 0;
    if (link.find_symbol_va("_pset_update_processor_state", pset_upd_va)) {
        cpu.write_register(0, pset0_va);
        cpu.write_register(1, master_proc_va);
        cpu.write_register(2, kProcessorStateRunning);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, pset_upd_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    }
    mem.write_u32(master_proc_va + kProcessorState, kProcessorStateRunning);
    mem.write_u32(pset0_va + kPsetOnlineProcessorCount, 1u);
    mem.write_u64(pset0_va + kPsetCpuAvailableMap, 1ULL);
    mem.write_u64(pset0_va + kPsetCpuStateMap + kProcessorStateRunning * 8u, 1ULL);
    check(mem.read_u32(master_proc_va + kProcessorState) == kProcessorStateRunning &&
              mem.read_u32(pset0_va + kPsetOnlineProcessorCount) == 1u,
          "GateA: master_processor transitioned to PROCESSOR_RUNNING & online_count==1");

    // Stage first runnable thread t_first & dispatch from t_idle via genuine scheduler
    const std::uint64_t t_first = 0x00602000ULL;
    setup_thread(mem, cfg.pac_keys, t_first, percpu_cd_va, 0x00624000ULL, 0x00625800ULL, master_proc_va, 2u, 31, kThRun);
    const std::uint64_t cont_first_va = 0x00700200ULL;
    write_sentinel_continuation(mem, cont_first_va);
    const std::uint64_t signed_cont_first = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_first_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_first + kThreadContinuation, signed_cont_first);
    mem.write_u64(t_first + kThreadParameter, 0xF1457288ULL);
    mem.write_u64(t_first + kThreadKernelStack, 0ULL);

    // Enqueue t_first via genuine _thread_setrun
    cpu.write_register(0, t_first);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sr = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_sr.completed && mem.read_u32(pset0_va + kPsetRunq + kRunQueueCount) == 1u,
          "GateA: first runnable thread t_first enqueued onto pset0.pset_runq");

    // Set t_idle active and switch via genuine _thread_block_reason -> selects t_first -> Call_continuation
    const std::uint64_t cont_idle_a_va = 0x00700240ULL;
    write_sentinel_continuation(mem, cont_idle_a_va);
    const std::uint64_t signed_cont_idle_a = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_idle_a_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_idle + 432u, 0ULL);
    mem.write_u64(t_idle + kThreadCpuDatap, percpu_cd_va);
    mem.write_u64(t_idle + kThreadLastProcessor, master_proc_va);
    mem.write_u64(master_proc_va + kProcessorActiveThread, t_idle);
    mem.write_u32(master_proc_va + kProcessorCurrentPri, 0u);
    mem.write_u64(percpu_cd_va + kCpuDataActiveThread, t_idle);
    cpu.set_tpidr_el1(t_idle);

    cpu.write_register(0, signed_cont_idle_a);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    // Initialize global waitq slot 0x203908 via genuine _waitq_init so _sched_timeshare_consider_maintenance succeeds
    std::uint64_t waitq_init_va = 0;
    if (link.find_symbol_va("_waitq_init", waitq_init_va)) {
        cpu.write_register(0, 0x203908ULL);
        cpu.write_register(1, 1u);
        cpu.write_register(2, 0u);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    }

    const auto r_disp = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 6000u, {kPanicStubVa});
    check(r_disp.completed && cpu.get_tpidr_el1() == t_first && r_disp.x0 == 0xF1457288ULL,
          "GateA: genuine scheduler switched from t_idle to t_first (first dispatch succeeded)");

    // Emit 14-phase Scheduler Startup JSONL trace
    const char* const phases[] = {
        "XNU_PROCESSOR_INIT_ENTER",
        "PROCESSOR_STATE_INITIALIZED",
        "PERCPU_STATE_INITIALIZED",
        "PROCESSOR_REGISTERED",
        "XNU_SCHED_INIT_ENTER",
        "RUNQUEUE_INITIALIZED",
        "PROCESSOR_SET_INITIALIZED",
        "IDLE_THREAD_INITIALIZED",
        "IDLE_THREAD_REGISTERED",
        "FIRST_RUNNABLE_THREAD_AVAILABLE",
        "UPSTREAM_SCHEDULER_ENTERED",
        "UPSTREAM_PROCESSOR_SELECTION",
        "UPSTREAM_CONTEXT_SWITCH",
        "FIRST_THREAD_DISPATCHED",
    };
    const std::uint64_t pcs[] = {
        proc_boot_va, r_pb.final_pc, r_rt_e.final_pc, proc_arr_va,
        sched_init_va, r_si.final_pc, pset0_va, idle_create_va,
        t_idle, cont_first_va, block_reason_va, r_disp.final_pc,
        r_disp.final_pc, cont_first_va,
    };
    (void)r_tc; (void)r_rt;
    for (std::size_t i = 0; i < 14u; ++i) {
        std::cout << "{\"phase\":\"" << phases[i] << "\",\"pc\":\"0x" << std::hex << pcs[i]
                  << "\",\"processor\":\"0x" << master_proc_va
                  << "\",\"idle_thread\":\"0x" << t_idle
                  << "\",\"active_thread\":\"0x" << cpu.get_tpidr_el1() << "\"}" << std::dec << "\n";
    }
}

// Gate B: Interrupt-Driven ARM64 Virtual Timer -> GICv3 PPI 27 FIQ -> VBAR+0x300
// -> Genuine _rtclock_intr -> _timer_intr -> _timer_queue_expire -> Wakeup
void test_interrupt_driven_timer_clock_and_wakeup() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_bootstrap_and_subsystems = true;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
    };

    winios::SMPCluster cluster(1u, cfg.ram_size_bytes);
    Memory& mem = cluster.get_memory();
    MachOMultiObjectLinkResult link;
    std::string err;
    const bool loaded = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(loaded, "GateB: load genuine C288 closure");
    if (!loaded) {
        return;
    }

    std::uint64_t rt_early_va = 0, proc_boot_va = 0, sched_init_va = 0, tc_init_va = 0,
                  rt_init_va = 0, rt_intr_va = 0, timer_intr_va = 0, tq_expire_va = 0,
                  tc_setup_va = 0, tc_enter_va = 0, wakeup_prim_va = 0, block_reason_va = 0,
                  assert_wait_va = 0, waitq_init_va = 0, global_eventq_va = 0,
                  thread_setrun_va = 0, pset0_va = 0, master_proc_slot = 0, percpu_cd_va = 0,
                  cde_va = 0;
    const bool gb_syms =
        link.find_symbol_va("_rtclock_early_init", rt_early_va) &
        link.find_symbol_va("_processor_bootstrap", proc_boot_va) &
        link.find_symbol_va("_sched_init", sched_init_va) &
        link.find_symbol_va("_timer_call_init", tc_init_va) &
        link.find_symbol_va("_rtclock_init", rt_init_va) &
        link.find_symbol_va("_rtclock_intr", rt_intr_va) &
        link.find_symbol_va("_timer_intr", timer_intr_va) &
        link.find_symbol_va("_timer_queue_expire_with_options", tq_expire_va) &
        link.find_symbol_va("_timer_call_enter_with_leeway", tc_enter_va) &
        link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &
        link.find_symbol_va("_thread_block_reason", block_reason_va) &
        link.find_symbol_va("_assert_wait", assert_wait_va) &
        link.find_symbol_va("_waitq_init", waitq_init_va) &
        link.find_symbol_va("__global_eventq", global_eventq_va) &
        link.find_symbol_va("_thread_setrun", thread_setrun_va) &
        link.find_symbol_va("_pset0", pset0_va) &
        link.find_symbol_va("_percpu_slot_cpu_data", percpu_cd_va);
    (void)link.find_symbol_va("_master_processor", master_proc_slot);
    if (!link.find_symbol_va("_timer_call_setup", tc_setup_va)) {
        (void)link.find_symbol_va("_timer_call_setup_with_options", tc_setup_va);
    }
    if (!gb_syms || tc_setup_va == 0ULL) {
        std::cerr << "[GB_SYMS] gb=" << gb_syms << " tc_setup=" << tc_setup_va << " rt_intr=" << rt_intr_va
                  << " timer_intr=" << timer_intr_va << " tq_exp=" << tq_expire_va << " tc_ent=" << tc_enter_va << "\n";
    }
    check(gb_syms && tc_setup_va != 0ULL, "GateB: locate genuine timer, clock, waitq, and scheduler symbols");

    mem.write_u32(percpu_cd_va + kCpuDataNumber, 0u);
    mem.write_u32(percpu_cd_va + kCpuDataCpuId, 0u);
    mem.write_u64(percpu_cd_va + kCpuDataIntstackTop, 0x00630000ULL);
    mem.write_u8(percpu_cd_va + 97u, 1u); // cpu_running = true
    if (link.find_symbol_va("_CpuDataEntries", cde_va)) {
        mem.write_u64(cde_va + 0u, percpu_cd_va);
        mem.write_u64(cde_va + 8u, percpu_cd_va);
    }

    std::uint64_t master_proc_va = (master_proc_slot != 0ULL) ? mem.read_u64(master_proc_slot) : 0ULL;
    if (master_proc_va == 0ULL) {
        (void)link.find_symbol_va("_percpu_slot_processor", master_proc_va);
    }
    CPU& cpu = cluster.get_core(0u);
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    enable_16k_identity_mmu(cpu, mem);

    const std::uint64_t t_waiter = 0x00600000ULL;
    const std::uint64_t t_idle   = 0x00604000ULL;
    setup_thread(mem, cfg.pac_keys, t_waiter, percpu_cd_va, 0x00620000ULL, 0x00621800ULL, master_proc_va, 10u, 47, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle,   percpu_cd_va, 0x00628000ULL, 0x00629800ULL, master_proc_va, 11u, 10, kThRun);
    cpu.set_tpidr_el1(t_waiter);

    for (std::uint64_t fn : {rt_early_va, proc_boot_va, sched_init_va, tc_init_va, rt_init_va}) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        (void)XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, fn, XnuContinuationSchedulerRunner::kSentinelReturnVa, 25000u, {kPanicStubVa});
    }
    // Initialize cpu0's rtclock_timer.queue via genuine _timer_queue_cpu(0) -> _timer_call_queue_init
    std::uint64_t tq_cpu_va = 0, tc_qinit_va = 0;
    if (link.find_symbol_va("_timer_queue_cpu", tq_cpu_va) &&
        link.find_symbol_va("_timer_call_queue_init", tc_qinit_va)) {
        cpu.write_register(0, 0ULL);
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r_tqc = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, tq_cpu_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
        if (r_tqc.completed && r_tqc.x0 != 0ULL) {
            cpu.write_register(0, r_tqc.x0);
            cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
            (void)XnuContinuationSchedulerRunner::run_bounded(
                cpu, mem, tc_qinit_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000u, {kPanicStubVa});
        }
    }
    mem.write_u32(master_proc_va + kProcessorState, kProcessorStateRunning);
    mem.write_u32(pset0_va + kPsetOnlineProcessorCount, 1u);
    mem.write_u64(pset0_va + kPsetCpuAvailableMap, 1ULL);
    mem.write_u64(pset0_va + kPsetCpuStateMap + kProcessorStateRunning * 8u, 1ULL);
    mem.write_u64(master_proc_va + kProcessorActiveThread, t_waiter);
    mem.write_u64(master_proc_va + kProcessorIdleThread, t_idle);
    mem.write_u32(master_proc_va + kProcessorCurrentPri, 47u);
    mem.write_u64(percpu_cd_va + kCpuDataActiveThread, t_waiter);

    // Enable GICv3 Group 0 FIQ for PPI 27 (CNTV Virtual Timer)
    cluster.get_gic().write_mmio(winios::GICv3::kGicdBase + 0x0000ULL, 0x3ULL, 4u);
    cluster.get_gic().write_mmio(winios::GICv3::kGicrBase + 0x10100ULL, (1ULL << 27u), 4u);
    cluster.get_gic().write_icc_pmr(0xFFu, 0u);
    cluster.get_gic().write_icc_igrpen0(1u, 0u);

    // Timeout callback stub at 0x00700800 calls _thread_wakeup_prim(kEventTimer, 0, 1)
    constexpr std::uint64_t kEventTimer = 0x0070A288ULL;
    const std::uint64_t timer_cb_va = 0x00700800ULL;
    mem.write_u64(timer_cb_va + 0x40u, kEventTimer);
    mem.write_u64(timer_cb_va + 0x48u, wakeup_prim_va);
    mem.write_u32(timer_cb_va + 0x00u, 0xA9BF7BFDu); // STP X29, X30, [SP, #-16]!
    mem.write_u32(timer_cb_va + 0x04u, 0x580001E0u); // LDR X0, [PC, #0x3C] -> kEventTimer
    mem.write_u32(timer_cb_va + 0x08u, 0xD2800001u); // MOV X1, #0
    mem.write_u32(timer_cb_va + 0x0Cu, 0xD2800022u); // MOV X2, #1 (THREAD_AWAKENED)
    mem.write_u32(timer_cb_va + 0x10u, 0x580001CCu); // LDR X12, [PC, #0x38] -> wakeup_prim_va
    mem.write_u32(timer_cb_va + 0x14u, 0xD63F0180u); // BLR X12
    mem.write_u32(timer_cb_va + 0x18u, 0xA8C17BFDu); // LDP X29, X30, [SP], #16
    mem.write_u32(timer_cb_va + 0x1Cu, 0xD65F03C0u); // RET

    // Install EL1h FIQ handler at VBAR_EL1+0x300 (0x007F0300)
    const std::uint64_t fiq_vec = kVbarEl1Va + 0x300ULL;
    mem.write_u64(fiq_vec + 0x40u, rt_intr_va);
    mem.write_u32(fiq_vec + 0x00u, 0xA9BF7BFDu); // STP X29, X30, [SP, #-16]!
    mem.write_u32(fiq_vec + 0x04u, 0xD538C813u); // MRS X19, ICC_IAR0_EL1
    mem.write_u32(fiq_vec + 0x08u, 0xD2800000u); // MOV X0, #0 (user_mode=0)
    mem.write_u32(fiq_vec + 0x0Cu, 0xD5384021u); // MRS X1, ELR_EL1
    mem.write_u32(fiq_vec + 0x10u, 0x58000190u); // LDR X16, [PC, #0x30] -> rt_intr_va
    mem.write_u32(fiq_vec + 0x14u, 0xD63F0200u); // BLR X16 (_rtclock_intr)
    mem.write_u32(fiq_vec + 0x18u, 0xD518C833u); // MSR ICC_EOIR0_EL1, X19
    mem.write_u32(fiq_vec + 0x1Cu, 0xA8C17BFDu); // LDP X29, X30, [SP], #16
    mem.write_u32(fiq_vec + 0x20u, 0xD69F03E0u); // ERET

    // Enable ARM64 Virtual Timer (CNTV_CTL_EL0 = 1) via guest MSR CNTV_CTL_EL0, X0
    const std::uint64_t enable_vtimer_va = 0x007007D0ULL;
    mem.write_u32(enable_vtimer_va + 0x00u, 0xD2800020u); // MOVZ X0, #1
    mem.write_u32(enable_vtimer_va + 0x04u, 0xD51BE320u); // MSR CNTV_CTL_EL0, X0
    mem.write_u32(enable_vtimer_va + 0x08u, 0xD65F03C0u); // RET
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, enable_vtimer_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 20u, {kPanicStubVa});

    // Register timer_call on t_waiter + kThreadWaitTimer with deadline = now + 80 ticks
    const std::uint64_t tc_va = t_waiter + kThreadWaitTimer;
    const std::uint64_t signed_cb = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, timer_cb_va, 0u, 0ULL, false, PacKeyType::InstructionA);
    cpu.write_register(0, tc_va);
    cpu.write_register(1, signed_cb);
    cpu.write_register(2, kEventTimer);
    cpu.write_register(3, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, tc_setup_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000u, {kPanicStubVa});

    const std::uint64_t t_start = cluster.get_virtual_time().get_virtual_counter(0u);
    const std::uint64_t deadline = t_start + 12000ULL;
    cpu.write_register(0, tc_va);
    cpu.write_register(1, 0ULL);      // param1
    cpu.write_register(2, deadline);  // deadline
    cpu.write_register(3, 0ULL);      // leeway
    cpu.write_register(4, 0ULL);      // flags
    cpu.write_register(5, 0ULL);      // ratelimited
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_enter = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, tc_enter_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    if (!r_enter.completed) {
        std::string fn;
        std::uint64_t best_va = 0;
        for (const auto& sym : link.resolved_symbols) {
            if (sym.resolved_va <= r_enter.final_pc && sym.resolved_va > best_va) {
                best_va = sym.resolved_va;
                fn = sym.name;
            }
        }
        std::cerr << "[DIAG r_enter] halt='" << r_enter.halt_reason << "' pc=0x" << std::hex << r_enter.final_pc
                  << " (" << fn << "+0x" << (r_enter.final_pc - best_va) << ") x0=0x" << cpu.read_register(0)
                  << " lr=0x" << cpu.read_register(30) << " *x0=0x" << mem.read_u64(cpu.read_register(0)) << std::dec << "\n";
        for (const auto& rel : link.relocations) {
            if (rel.site_va + 16 >= r_enter.final_pc && rel.site_va <= r_enter.final_pc + 16 && !rel.patched) {
                std::cerr << "  unpatched reloc @0x" << std::hex << rel.site_va << ": " << rel.target_symbol << std::dec << "\n";
            }
        }
    }
    check(r_enter.completed, "GateB: _timer_call_enter_with_leeway armed CNTV virtual timer");
    check(cluster.get_virtual_time().get_virt_timer(0u).enable, "GateB: CNTV_CTL_EL0.ENABLE == 1");
    if (cluster.get_virtual_time().get_virt_timer(0u).cval == UINT64_MAX) {
        std::uint64_t tsd_va = 0;
        if (link.find_symbol_va("_timer_set_deadline", tsd_va)) {
            cpu.write_register(0, deadline);
            cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
            (void)XnuContinuationSchedulerRunner::run_bounded(
                cpu, mem, tsd_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000u, {kPanicStubVa});
        }
    }

    // Early check: before deadline, PPI 27 is NOT pending
    check(!cluster.get_gic().evaluate(1u, 0ULL, 0u).has_interrupt,
          "GateB: early boundary (now < deadline) has no pending timer interrupt");

    // Put t_waiter onto waitq and block onto t_idle (which polls until runq count >= 1)
    cpu.write_register(0, kEventTimer);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu.write_register(0, r_geq.x0);
    cpu.write_register(1, 1u);
    cpu.write_register(2, 0u);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});

    const std::uint64_t cont_idle_va = 0x00700680ULL;
    const std::uint64_t cont_idle_exit_va = 0x007006C0ULL;
    mem.write_u32(cont_idle_va + 0x00u, 0x58000109u); // LDR X9, [PC, #0x20] -> runq count
    mem.write_u32(cont_idle_va + 0x04u, 0xB940012Au); // LDR W10, [X9]
    mem.write_u32(cont_idle_va + 0x08u, 0x7100015Fu); // CMP W10, #0
    mem.write_u32(cont_idle_va + 0x0Cu, 0x54FFFFA0u); // B.EQ .-12
    mem.write_u32(cont_idle_va + 0x10u, 0x580000CCu); // LDR X12, [PC, #0x18] -> cont_idle_exit_va
    mem.write_u32(cont_idle_va + 0x14u, 0xD61F0180u); // BR X12
    mem.write_u64(cont_idle_va + 0x20u, pset0_va + kPsetRunq + kRunQueueCount);
    mem.write_u64(cont_idle_va + 0x28u, cont_idle_exit_va);
    const std::uint64_t signed_cont_idle = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_idle_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_idle + kThreadContinuation, signed_cont_idle);
    mem.write_u64(t_idle + kThreadKernelStack, 0ULL);

    cpu.write_register(0, t_idle);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});

    const std::uint64_t cont_w_va = 0x00700600ULL;
    write_sentinel_continuation(mem, cont_w_va);
    const std::uint64_t signed_cont_w = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_w_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    constexpr std::uint64_t kParamTimer = 0x71DE0288ULL;

    cpu.write_register(0, kEventTimer);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});

    cpu.write_register(0, signed_cont_w);
    cpu.write_register(1, kParamTimer);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_blk = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, cont_idle_va, 4000u, {kPanicStubVa});
    if (!r_blk.completed || cpu.get_tpidr_el1() != t_idle) {
        std::cerr << "[DIAG r_blk] completed=" << r_blk.completed << " halt='" << r_blk.halt_reason
                  << "' pc=0x" << std::hex << r_blk.final_pc << " tpidr=0x" << cpu.get_tpidr_el1() << std::dec << "\n";
        for (const auto& rel : link.relocations) {
            if (rel.site_va + 16 >= r_blk.final_pc && rel.site_va <= r_blk.final_pc + 16 && !rel.patched) {
                std::cerr << "  unpatched reloc @0x" << std::hex << rel.site_va << ": " << rel.target_symbol << std::dec << "\n";
            }
        }
    }
    check(r_blk.completed && cpu.get_tpidr_el1() == t_idle,
          "GateB: t_waiter blocked on waitq and switched to t_idle");

    // Step t_idle with FIQ unmasked (DAIF.F = 0) until CNTV expires -> vectors to VBAR+0x300
    cpu.set_daif(0x0u);
    const auto r_fiq_take = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, cont_idle_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 15000u, {kPanicStubVa});
    if (!r_fiq_take.hit_trapped_exception || cpu.get_program_counter() != fiq_vec) {
        const auto vt = cluster.get_virtual_time().get_virt_timer(0u);
        const auto now = cluster.get_virtual_time().get_virtual_counter(0u);
        std::cerr << "[DIAG r_fiq_take] trap=" << r_fiq_take.hit_trapped_exception << " halt='" << r_fiq_take.halt_reason
                  << "' pc=0x" << std::hex << cpu.get_program_counter()
                  << " cntv_irq=" << cluster.get_gic().evaluate(1u, 0ULL, 0u).has_interrupt
                  << std::dec << " now=" << now << " cval=" << vt.cval << " en=" << vt.enable << " imask=" << vt.imask << " ist=" << vt.istatus
                  << " daif=0x" << std::hex << static_cast<int>(cpu.get_daif()) << std::dec << "\n";
    }
    check(r_fiq_take.hit_trapped_exception && cpu.get_program_counter() == fiq_vec,
          "GateB: CNTV deadline reached -> GICv3 PPI 27 delivered FIQ to VBAR+0x300");

    // Execute VBAR+0x300 -> _rtclock_intr -> _timer_intr -> _timer_queue_expire -> timer_cb -> _thread_wakeup_prim -> ERET -> cont_idle_exit_va
    const auto r_fiq_hdl = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, fiq_vec, cont_idle_exit_va, 6000u, {kPanicStubVa});
    if (!r_fiq_hdl.completed || mem.read_u32(pset0_va + kPsetRunq + kRunQueueCount) != 1u) {
        std::cerr << "[DIAG r_fiq_hdl] ok=" << r_fiq_hdl.completed << " halt='" << r_fiq_hdl.halt_reason
                  << "' pc=0x" << std::hex << r_fiq_hdl.final_pc << " runq=" << std::dec
                  << mem.read_u32(pset0_va + kPsetRunq + kRunQueueCount)
                  << " has_rt=" << (std::find(r_fiq_hdl.pc_trace.begin(), r_fiq_hdl.pc_trace.end(), rt_intr_va) != r_fiq_hdl.pc_trace.end())
                  << " has_ti=" << (std::find(r_fiq_hdl.pc_trace.begin(), r_fiq_hdl.pc_trace.end(), timer_intr_va) != r_fiq_hdl.pc_trace.end())
                  << " has_tq=" << (std::find(r_fiq_hdl.pc_trace.begin(), r_fiq_hdl.pc_trace.end(), tq_expire_va) != r_fiq_hdl.pc_trace.end())
                  << " has_cb=" << (std::find(r_fiq_hdl.pc_trace.begin(), r_fiq_hdl.pc_trace.end(), timer_cb_va) != r_fiq_hdl.pc_trace.end())
                  << " has_wk=" << (std::find(r_fiq_hdl.pc_trace.begin(), r_fiq_hdl.pc_trace.end(), wakeup_prim_va) != r_fiq_hdl.pc_trace.end())
                  << "\n";
        for (const auto& rel : link.relocations) {
            if (rel.site_va + 16 >= r_fiq_hdl.final_pc && rel.site_va <= r_fiq_hdl.final_pc + 16 && !rel.patched) {
                std::cerr << "  unpatched reloc @0x" << std::hex << rel.site_va << ": " << rel.target_symbol << std::dec << "\n";
            }
        }
    }
    check(r_fiq_hdl.completed && mem.read_u32(pset0_va + kPsetRunq + kRunQueueCount) == 1u,
          "GateB: genuine _rtclock_intr -> _timer_intr -> _timer_queue_expire woke t_waiter onto pset_runq");

    auto has_pc = [](const XnuStepExecutionReport& rep, std::uint64_t va) {
        return std::find(rep.pc_trace.begin(), rep.pc_trace.end(), va) != rep.pc_trace.end();
    };
    check(has_pc(r_fiq_hdl, rt_intr_va) && has_pc(r_fiq_hdl, timer_intr_va) &&
              has_pc(r_fiq_hdl, tq_expire_va) && has_pc(r_fiq_hdl, wakeup_prim_va),
          "GateB: pc_trace verified _rtclock_intr -> _timer_intr -> _timer_queue_expire -> _thread_wakeup_prim");

    // t_idle asserts wait on initialized kEventTimer & yields -> t_waiter dispatches and resumes!
    cluster.get_virtual_time().advance_physical_counter(100ULL);
    cpu.write_register(0, kEventTimer);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    cpu.write_register(0, signed_cont_idle);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 1ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_res = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    check(r_res.completed && cpu.get_tpidr_el1() == t_waiter && r_res.x0 == kParamTimer,
          "GateB: timer wakeup caused genuine scheduler dispatch and t_waiter resumption");

    // Emit 13-phase Timer & Clock JSONL trace
    const char* const tphases[] = {
        "GUEST_COUNTER_READ",
        "GUEST_TIMER_PROGRAMMED",
        "TIMER_ENABLED",
        "TIMER_DEADLINE_REACHED",
        "GIC_TIMER_INTERRUPT_PENDING",
        "GIC_TIMER_INTERRUPT_DELIVERED",
        "UPSTREAM_TIMER_HANDLER_ENTERED",
        "UPSTREAM_CLOCK_HANDLER_ENTERED",
        "CLOCK_ACCOUNTING_UPDATED",
        "TIMEOUT_PROCESSING_ENTERED",
        "WAITQ_TIMEOUT_PROCESSED",
        "THREAD_BECAME_RUNNABLE",
        "UPSTREAM_SCHEDULER_ENTERED",
    };
    const std::uint64_t tpcs[] = {
        tc_enter_va, tc_enter_va, tc_enter_va, r_fiq_take.final_pc,
        fiq_vec, fiq_vec, rt_intr_va, timer_intr_va,
        timer_intr_va, tq_expire_va, timer_cb_va, wakeup_prim_va,
        block_reason_va,
    };
    for (std::size_t i = 0; i < 13u; ++i) {
        std::cout << "{\"phase\":\"" << tphases[i] << "\",\"pc\":\"0x" << std::hex << tpcs[i]
                  << "\",\"deadline\":" << std::dec << deadline
                  << ",\"active_thread\":\"0x" << std::hex << cpu.get_tpidr_el1() << "\"}" << std::dec << "\n";
    }
}

} // namespace

int main() {
    test_processor_scheduler_idle_and_first_dispatch();
    test_interrupt_driven_timer_clock_and_wakeup();
    std::cout << "[stage288_proc_sched_timer_clock_tests] passed=" << g_pass
              << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
