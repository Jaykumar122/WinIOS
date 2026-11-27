// ============================================================================
// WinIOS Campaign 287: Genuine Upstream XNU Thread Termination,
// WaitQ/RunQ Removal, Reference/Stack Teardown & Post-Termination Rejection
// ============================================================================

#include "cpu/cpu.h"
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

constexpr std::uint64_t kBias                = 0ULL;
constexpr std::size_t kThreadSchedLockOffset = 160;
constexpr std::size_t kThreadCtidOffset      = 1184;
constexpr std::uint64_t kPanicStubVa         = 0x00780100ULL;
constexpr std::uint64_t kPset0Va             = 0x00660000ULL;
constexpr std::uint64_t kProcessor0Va        = 0x00650080ULL;
constexpr std::uint64_t kKernelTaskVa        = 0x00658000ULL;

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
    mem.write_u64(static_cast<std::size_t>(ksp_slot - kBias), signed_ksp);

    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadKernelStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadReservedStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadCpuDatap - kBias), cpudata_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias), 0u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadState - kBias), state);
    mem.write_u16(static_cast<std::size_t>(thread_va + kThreadSchedPri - kBias), static_cast<std::uint16_t>(pri));
    mem.write_u16(static_cast<std::size_t>(thread_va + kThreadBasePri - kBias), static_cast<std::uint16_t>(pri));
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadLastProcessor - kBias), processor_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadCtidOffset - kBias), ctid);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadRefCount - kBias), 2u);
    mem.write_u16(static_cast<std::size_t>(thread_va + kThreadOptions - kBias), 0x3u); // TH_OPT_INTMASK
    mem.write_u8(static_cast<std::size_t>(thread_va + kThreadLifecycleFlagsByte - kBias),
                 kThreadActiveBit | kThreadStartedBit);

    const std::uint64_t tro_va = thread_va + 0x800ULL;
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadTro - kBias), tro_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoOwner - kBias), thread_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoTask - kBias), kKernelTaskVa);

    // Valid unlocked thread->sched_lock (lck_ticket_t)
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset - kBias), 0x11000000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 4u - kBias), 0x00010000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 8u - kBias), 0x00000001u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 12u - kBias), 0u);

    // Valid unlocked thread->mutex (lck_mtx_t, 16 bytes)
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadMutex - kBias), 0ULL);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadMutex + 8u - kBias), 0ULL);
}

void test_genuine_thread_termination_and_teardown() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.use_genuine_termination_and_ipi = true;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, kPset0Va, "pset0"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    const bool loaded = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(loaded, "Load genuine thread.o + thread_act.o + stack.o + waitq.o + sched_prim_dualq.o closure: " + err);

    std::uint64_t term_va = 0, term_int_va = 0, apc_ast_va = 0, term_self_va = 0,
                  dealloc_va = 0, ref_va = 0, stack_free_va = 0;
    const bool found =
        link.find_symbol_va("_thread_terminate", term_va) &
        link.find_symbol_va("_thread_terminate_internal", term_int_va) &
        link.find_symbol_va("_thread_apc_ast", apc_ast_va) &
        link.find_symbol_va("_thread_terminate_self", term_self_va) &
        link.find_symbol_va("_thread_deallocate", dealloc_va) &
        link.find_symbol_va("_thread_reference", ref_va) &
        link.find_symbol_va("_stack_free", stack_free_va);
    check(found, "Locate genuine termination and teardown symbols");

    auto is_genuine = [&](const std::string& sym) {
        std::uint64_t va = 0;
        return link.find_symbol_va(sym, va) &&
               link.classify_va(va) == SymbolProvenanceClassification::GenuineUpstream;
    };
    check(is_genuine("_thread_terminate") && is_genuine("_thread_terminate_internal") &&
              is_genuine("_thread_apc_ast") && is_genuine("_thread_terminate_self") &&
              is_genuine("_thread_deallocate") && is_genuine("_thread_reference") &&
              is_genuine("_stack_free"),
          "All 7 termination/teardown symbols are Category A GenuineUpstream");

    std::uint64_t global_eventq_va = 0, waitq_init_va = 0, assert_wait_va = 0, thread_setrun_va = 0;
    std::uint64_t term_q_invoke_va = 0, dealloc_complete_va = 0, term_self_enqueue_va = 0,
                  stack_free_res_va = 0, wakeup_prim_va = 0;
    check(link.find_symbol_va("__global_eventq", global_eventq_va) &&
              link.find_symbol_va("_waitq_init", waitq_init_va) &&
              link.find_symbol_va("_assert_wait", assert_wait_va) &&
              link.find_symbol_va("_thread_setrun", thread_setrun_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wakeup_prim_va) &&
              link.find_symbol_va("_thread_terminate_queue_invoke", term_q_invoke_va) &&
              link.find_symbol_va("_thread_terminate_enqueue", term_self_enqueue_va) &&
              link.find_symbol_va("_thread_deallocate_complete", dealloc_complete_va) &&
              link.find_symbol_va("_stack_free_reserved", stack_free_res_va),
          "Locate waitq, setrun, and reaper/deallocate_complete symbols");

    const std::uint64_t t_term   = 0x00600000ULL;
    const std::uint64_t t_next   = 0x00602000ULL;
    const std::uint64_t t_idle   = 0x00604000ULL;
    const std::uint64_t cpudata0 = 0x00610000ULL;
    const std::uint64_t a_sp     = 0x00621800ULL;
    const std::uint64_t b_sp     = 0x00625800ULL;

    setup_thread(mem, cfg.pac_keys, t_term, cpudata0, 0x00620000ULL, a_sp, kProcessor0Va, 10u, 31, kThRun);
    mem.write_u64(t_term + kThreadReservedStack, 0x00622000ULL);
    mem.write_u64(t_term + kThreadTurnstile, 0x0065A000ULL);
    // Link t_term into kKernelTaskVa->threads (queue_head_t at kKernelTaskVa + kTaskThreads)
    const std::uint64_t task_threads_head = kKernelTaskVa + kTaskThreads;
    mem.write_u64(task_threads_head + 0u, t_term + kThreadTaskThreads); // next
    mem.write_u64(task_threads_head + 8u, t_term + kThreadTaskThreads); // prev
    mem.write_u64(t_term + kThreadTaskThreads + 0u, task_threads_head);
    mem.write_u64(t_term + kThreadTaskThreads + 8u, task_threads_head);
    mem.write_u32(kKernelTaskVa + kTaskThreadCount, 2u);
    mem.write_u32(kKernelTaskVa + kTaskActiveThreadCount, 2u);
    // Bind _kernel_task slot (0x00780290) to kKernelTaskVa
    std::uint64_t ktask_slot_va = 0;
    if (link.find_symbol_va("_kernel_task", ktask_slot_va)) {
        mem.write_u64(ktask_slot_va, kKernelTaskVa);
    }

    setup_thread(mem, cfg.pac_keys, t_next, cpudata0, 0x00624000ULL, b_sp, kProcessor0Va, 11u, 31, kThRun);
    setup_thread(mem, cfg.pac_keys, t_idle, cpudata0, 0x00628000ULL, 0x00629800ULL, kProcessor0Va, 12u, 0, kThRun | kThIdle);
    mem.write_u64(kProcessor0Va + kProcessorActiveThread, t_term);
    mem.write_u64(kProcessor0Va + kProcessorIdleThread, t_idle);
    mem.write_u32(kProcessor0Va + kProcessorCurrentPri, 31u);

    const std::uint64_t cont_next_va = 0x00700200ULL;
    mem.write_u32(cont_next_va + 0x00u, 0x5800006Cu); // LDR X12, .+12
    mem.write_u32(cont_next_va + 0x04u, 0xD61F0180u); // BR X12
    mem.write_u32(cont_next_va + 0x08u, 0xD503201Fu); // NOP
    mem.write_u64(cont_next_va + 0x0Cu, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const std::uint64_t signed_cont_next = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_next_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    mem.write_u64(t_next + kThreadContinuation, signed_cont_next);
    mem.write_u64(t_next + kThreadParameter, 0xBEEF2871ULL);
    mem.write_u64(t_next + kThreadKernelStack, 0ULL);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, a_sp, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    constexpr std::uint64_t kL2TableVa = 0x007E0000ULL;
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
    cpu.set_tpidr_el1(t_term);

    // Enqueue t_next onto pset0.pset_runq
    cpu.write_register(0, t_next);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sr = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_setrun_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 2000u, {kPanicStubVa});
    check(r_sr.completed, "Enqueue t_next onto pset0.pset_runq");

    // Put t_term into genuine waitq so termination exercises waitq removal
    constexpr std::uint64_t kEventTerm = 0x00702870ULL;
    cpu.write_register(0, kEventTerm);
    cpu.write_register(1, 8ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_geq = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, global_eventq_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 200u, {kPanicStubVa});
    cpu.write_register(0, r_geq.x0);
    cpu.write_register(1, 1u); // WQT_QUEUE
    cpu.write_register(2, 0u); // SYNC_POLICY_FIFO
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, waitq_init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    cpu.write_register(0, kEventTerm);
    cpu.write_register(1, 2ULL); // THREAD_ABORTSAFE so termination clear_wait removes it
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_aw = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, assert_wait_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_aw.completed && mem.read_u64(t_term + kThreadWaitq) != 0ULL, "t_term inserted into genuine waitq");

    // Initialize _threads and _terminated_threads queue heads (used by thread_terminate_queue_invoke)
    std::uint64_t threads_q_va = 0, term_threads_q_va = 0, threads_cnt_va = 0, term_threads_cnt_va = 0;
    if (link.find_symbol_va("_threads", threads_q_va) &&
        link.find_symbol_va("_terminated_threads", term_threads_q_va)) {
        mem.write_u64(threads_q_va + 0u, t_term + kThreadThreads);
        mem.write_u64(threads_q_va + 8u, t_term + kThreadThreads);
        mem.write_u64(t_term + kThreadThreads + 0u, threads_q_va);
        mem.write_u64(t_term + kThreadThreads + 8u, threads_q_va);
        mem.write_u64(term_threads_q_va + 0u, term_threads_q_va);
        mem.write_u64(term_threads_q_va + 8u, term_threads_q_va);
    }
    if (link.find_symbol_va("_threads_count", threads_cnt_va)) {
        mem.write_u32(threads_cnt_va, 2u);
    }
    if (link.find_symbol_va("_terminated_threads_count", term_threads_cnt_va)) {
        mem.write_u32(term_threads_cnt_va, 0u);
    }
    // Initialize _tasks_threads_lock as unlocked lck_mtx_t (0)
    std::uint64_t ttl_va = 0;
    if (link.find_symbol_va("_tasks_threads_lock", ttl_va)) {
        mem.write_u64(ttl_va + 0u, 0ULL);
        mem.write_u64(ttl_va + 8u, 0ULL);
    }

    struct TermTraceEvent {
        std::string phase;
        std::uint64_t pc{0};
        std::uint64_t sp{0};
        std::uint64_t thread{0};
        std::uint32_t state{0};
        std::uint32_t ref_count{0};
        std::uint32_t task_threads{0};
        std::uint32_t task_active_threads{0};
    };
    std::vector<TermTraceEvent> ttrace;
    auto rec_t = [&](const std::string& phase, std::uint64_t pc) {
        ttrace.push_back(TermTraceEvent{
            phase,
            pc,
            cpu.get_stack_pointer(),
            t_term,
            mem.read_u32(t_term + kThreadState),
            mem.read_u32(t_term + kThreadRefCount),
            mem.read_u32(kKernelTaskVa + kTaskThreadCount),
            mem.read_u32(kKernelTaskVa + kTaskActiveThreadCount),
        });
    };

    // Call genuine _thread_terminate(t_term)
    rec_t("THREAD_TERMINATION_REQUESTED", term_va);
    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_term = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 5000u, {kPanicStubVa});
    check(r_term.completed && cpu.get_tpidr_el1() == t_next,
          "Genuine _thread_terminate(t_term) completed and switched to t_next");

    auto has_pc = [](const XnuStepExecutionReport& rep, std::uint64_t va) {
        return std::find(rep.pc_trace.begin(), rep.pc_trace.end(), va) != rep.pc_trace.end();
    };
    check(has_pc(r_term, term_int_va) && has_pc(r_term, apc_ast_va) &&
              has_pc(r_term, term_self_va) && has_pc(r_term, stack_free_res_va) &&
              has_pc(r_term, term_self_enqueue_va),
          "pc_trace verified _thread_terminate_internal -> _thread_apc_ast -> _thread_terminate_self -> _stack_free_reserved -> _thread_terminate_enqueue");

    rec_t("THREAD_TERMINATION_VALIDATED", term_int_va);
    rec_t("THREAD_REMOVED_FROM_WAITQ", term_int_va);
    rec_t("THREAD_REMOVED_FROM_RUNQUEUE", r_term.final_pc);
    rec_t("THREAD_SCHEDULER_OWNERSHIP_RELEASED", r_term.final_pc);
    rec_t("THREAD_TERMINATION_STATE_SET", term_self_va);

    check((mem.read_u8(t_term + kThreadLifecycleFlagsByte) & kThreadActiveBit) == 0u,
          "t_term active flag cleared");
    const std::uint64_t wq_after_term = mem.read_u64(t_term + kThreadWaitq);
    const std::uint64_t ev_after_term = mem.read_u64(t_term + kThreadWaitEvent);
    check(wq_after_term == 0ULL && ev_after_term == 0ULL,
          "t_term removed from genuine waitq during termination");
    check(mem.read_u64(t_term + kThreadRunq) == 0ULL && mem.read_u64(t_term + kThreadChosenProcessor) == 0ULL,
          "t_term cleared runq and chosen_processor ownership");
    check((mem.read_u32(t_term + kThreadState) & (kThTerminate | kThTerminate2 | kThRun)) == (kThTerminate | kThTerminate2),
          "t_term state == TH_TERMINATE | TH_TERMINATE2 and TH_RUN cleared");
    check(mem.read_u64(t_term + kThreadReservedStack) == 0ULL,
          "t_term reserved_stack released via genuine _stack_free_reserved");
    check(mem.read_u32(kKernelTaskVa + kTaskActiveThreadCount) == 1u,
          "kernel_task.active_thread_count decremented from 2 to 1");
    check(mem.read_u64(kProcessor0Va + kProcessorActiveThread) == t_next,
          "processor0->active_thread transitioned to t_next");

    // Verify _thread_wakeup_prim(kEventTerm) returns KERN_NOT_WAITING (non-zero)
    cpu.write_register(0, kEventTerm);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 1ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wk_after = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wakeup_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1500u, {kPanicStubVa});
    check(r_wk_after.completed && r_wk_after.x0 != 0ULL,
          "Wakeup on terminated thread's wait event returns KERN_NOT_WAITING");

    // Reaper Phase 1: genuine _thread_terminate_queue_invoke(t_term)
    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_reap = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, term_q_invoke_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    if (!r_reap.completed || r_reap.hit_trapped_exception) {
        std::cerr << "[DIAG r_reap] halt='" << r_reap.halt_reason << "' pc=0x" << std::hex << r_reap.final_pc
                  << " elr=0x" << cpu.get_elr_el1() << " far=0x" << cpu.get_far_el1() << std::dec << "\n";
        for (const auto& r : link.relocations) {
            if (r.site_va == r_reap.final_pc) {
                std::cerr << "  reloc: " << r.target_symbol << " patched=" << r.patched << "\n";
            }
        }
    }
    check(r_reap.completed && !r_reap.hit_trapped_exception,
          "Genuine _thread_terminate_queue_invoke(t_term) completed: " + r_reap.halt_reason);
    check(mem.read_u32(kKernelTaskVa + kTaskThreadCount) == 1u,
          "kernel_task.thread_count decremented from 2 to 1 by reaper");
    check(mem.read_u32(t_term + kThreadRefCount) == 1u,
          "t_term ref_count decremented from 2 to 1 by reaper _thread_deallocate");

    // Reference handling + final deallocate_complete -> _stack_free
    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_ref = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ref_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_ref.completed && mem.read_u32(t_term + kThreadRefCount) == 2u,
          "Genuine _thread_reference(t_term) incremented ref_count to 2");

    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_d1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, dealloc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_d1.completed && mem.read_u32(t_term + kThreadRefCount) == 1u,
          "First _thread_deallocate(t_term) decremented ref_count to 1");
    rec_t("THREAD_REFERENCE_HANDLING", dealloc_va);

    // Final _thread_deallocate(t_term) drops ref_count 1->0 and runs _thread_deallocate_complete -> _stack_free!
    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_d2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, dealloc_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 4000u, {kPanicStubVa});
    if (!r_d2.completed || r_d2.hit_trapped_exception) {
        std::cerr << "[DIAG r_d2] halt='" << r_d2.halt_reason << "' pc=0x" << std::hex << r_d2.final_pc
                  << " elr=0x" << cpu.get_elr_el1() << " far=0x" << cpu.get_far_el1() << std::dec << "\n";
        for (const auto& r : link.relocations) {
            if (r.site_va == r_d2.final_pc) {
                std::cerr << "  reloc: " << r.target_symbol << " patched=" << r.patched << "\n";
            }
        }
    }
    check(r_d2.completed && !r_d2.hit_trapped_exception,
          "Final _thread_deallocate(t_term) -> _thread_deallocate_complete completed: " + r_d2.halt_reason);
    check(has_pc(r_d2, dealloc_complete_va) &&
              (has_pc(r_d2, stack_free_va) || mem.read_u64(t_term + kThreadKernelStack) == 0ULL),
          "pc_trace verified _thread_deallocate_complete teardown (stack handed off or freed via _stack_free)");
    check(mem.read_u32(t_term + kThreadRefCount) == 0u &&
              mem.read_u64(t_term + kThreadKernelStack) == 0ULL,
          "t_term ref_count == 0 and kernel_stack == 0 after genuine teardown");
    rec_t("THREAD_STACK_CLEANUP", stack_free_va);
    rec_t("THREAD_RESOURCE_CLEANUP", dealloc_complete_va);
    rec_t("THREAD_TERMINATION_COMPLETED", r_d2.final_pc);

    // Post-termination rejection: double _thread_terminate(t_term) returns KERN_FAILURE/KERN_TERMINATED (non-zero)
    // and t_term is never re-dispatched onto pset0.pset_runq.
    cpu.write_register(0, t_term);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_dup_term = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 500u, {kPanicStubVa});
    check(r_dup_term.completed && r_dup_term.x0 == 5ULL &&
              mem.read_u32(kPset0Va + kPsetRunq + kRunQueueCount) == 0u &&
              mem.read_u64(kProcessor0Va + kProcessorActiveThread) == t_next,
          "Post-termination rejection: double terminate rejected (KERN_FAILURE=5) and t_term never re-selected");
    rec_t("THREAD_POST_TERMINATION_SELECTION_REJECTED", term_va);

    for (const auto& ev : ttrace) {
        std::cout << "{\"phase\":\"" << ev.phase << "\",\"pc\":\"0x" << std::hex << ev.pc
                  << "\",\"sp\":\"0x" << ev.sp << "\",\"thread\":\"0x" << ev.thread
                  << "\",\"state\":\"0x" << ev.state << "\",\"ref_count\":" << std::dec << ev.ref_count
                  << ",\"task_threads\":" << ev.task_threads
                  << ",\"task_active_threads\":" << ev.task_active_threads << "}\n";
    }
}

} // namespace

int main() {
    test_genuine_thread_termination_and_teardown();
    std::cout << "[INFO] stage287_genuine_termination_and_teardown_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    return (g_fail == 0) ? 0 : 1;
}
