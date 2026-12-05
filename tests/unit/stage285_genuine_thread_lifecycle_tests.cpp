// ============================================================================
// WinIOS Campaign 285: Genuine XNU Thread & Task Lifecycle Execution Tests
// Tests _thread_start, _thread_suspend, _thread_resume, _thread_terminate,
// _thread_apc_ast, and C285 _Static_assert ABI verification.
// ============================================================================

#include "cpu/cpu.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace winios::cpu;
using namespace winios::kernel::xnu_abi;
using namespace winios::loader;
namespace fs = std::filesystem;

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

fs::path locate_gen(const char* rel) {
    for (const fs::path& base : {fs::path("D:/WinISO26/xnu_probe_isolated/gen_build"),
                                 fs::path("../../xnu_probe_isolated/gen_build")}) {
        const fs::path full = base / rel;
        if (fs::exists(full)) {
            return fs::weakly_canonical(full);
        }
    }
    return {};
}

std::string read_text(const fs::path& p) {
    std::ifstream ifs(p);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

constexpr std::uint64_t kBias = 0ULL;

// Common guest RAM addresses for lifecycle bindings
constexpr std::uint64_t kKpcFlagVa        = 0x00780000ULL;
constexpr std::uint64_t kPanicStubVa      = 0x00780100ULL;
constexpr std::uint64_t kTermSelfStubVa   = 0x00780200ULL;

constexpr std::uint64_t kPercpuBaseVa     = 0x00650000ULL;
constexpr std::uint64_t kProcessorVa      = kPercpuBaseVa + 0x80ULL;
constexpr std::uint64_t kKernelTaskVa     = 0x00658000ULL;
constexpr std::uint64_t kUserTaskVa       = 0x00659000ULL;
constexpr std::uint64_t kPset0Va          = 0x00660000ULL;
constexpr std::uint64_t kCpuDataPercpuBaseOffset = 0x1B0u;
constexpr std::uint64_t kPsetSchedLockOffset     = 256u;
constexpr std::uint64_t kProcessorSetPtrOffset   = kProcessorSetPtr; // 40u

std::vector<BoundedExternalBinding> make_lifecycle_bindings() {
    return {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, kPanicStubVa, "BRK #0 panic sentinel"},
        {"_thread_terminate_self", SymbolProvenanceClassification::TestHarnessStub, {}, kTermSelfStubVa, "BRK #0 thread_terminate_self boundary"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, kPset0Va, "pset0"},
        {"_thread_lck_grp", SymbolProvenanceClassification::TestHarnessStub, {}, 0x00780300ULL, "thread_lck_grp slot"},
        {"_thread_mtx_lock", SymbolProvenanceClassification::TestHarnessStub, {0xD65F03C0u}, 0ULL, "RET stub"},
        {"_thread_mtx_unlock", SymbolProvenanceClassification::TestHarnessStub, {0xD65F03C0u}, 0ULL, "RET stub"},
        {"_ipc_thread_port_unpin", SymbolProvenanceClassification::TestHarnessStub, {0xD65F03C0u}, 0ULL, "RET stub"},
        {"_thread_depress_abort_locked", SymbolProvenanceClassification::TestHarnessStub, {0xD65F03C0u}, 0ULL, "RET stub"},
    };
}

void init_processor_and_pset(const MachOMultiObjectLinkResult& link, const PacKeyRing& keys,
                             Memory& mem, std::uint64_t cpudata_va, std::uint64_t active_thread_va) {
    (void)link;
    (void)keys;
    mem.write_u64(static_cast<std::size_t>(cpudata_va + kCpuDataPercpuBaseOffset - kBias), kPercpuBaseVa);
    mem.write_u64(static_cast<std::size_t>(kProcessorVa + kProcessorActiveThread - kBias), active_thread_va);
    mem.write_u64(static_cast<std::size_t>(kProcessorVa + kProcessorIdleThread - kBias), active_thread_va);
    mem.write_u64(static_cast<std::size_t>(kProcessorVa + kProcessorSetPtrOffset - kBias), kPset0Va);
    mem.write_u32(static_cast<std::size_t>(kPset0Va + kPsetSchedLockOffset + 8u - kBias), 0u);
}

void init_thread_struct(Memory& mem, const PacKeyRing& keys,
                        std::uint64_t thread_va, std::uint64_t tro_va,
                        std::uint64_t task_va, std::uint64_t cpudata_va,
                        std::uint64_t kstack_va, std::uint32_t state,
                        bool active, bool started) {
    const std::uint64_t ksp_slot = thread_va + kThreadKstackptr;
    const std::uint64_t signed_ksp = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, kstack_va + 0x2000ULL, kThreadKstackptrDisc, ksp_slot, true, PacKeyType::DataA);
    mem.write_u64(static_cast<std::size_t>(ksp_slot - kBias), signed_ksp);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadKernelStack - kBias), kstack_va);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadReservedStack - kBias), kstack_va);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadCpuDatap - kBias), cpudata_va);
    mem.write_u64(static_cast<std::size_t>(thread_va + 648u - kBias), kProcessorVa); // last_processor
    mem.write_u32(static_cast<std::size_t>(thread_va + 1184u - kBias),
                  static_cast<std::uint32_t>((thread_va >> 8u) | 1u)); // non-zero ctid for lck_ticket_t
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias), 0u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadState - kBias), state);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedFlags - kBias), 0u);
    mem.write_u16(static_cast<std::size_t>(thread_va + kThreadSuspendCount - kBias), 0u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadUserStopCount - kBias), 0u);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadWaitq - kBias), 0ULL);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadWaitResult - kBias), 0u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadAst - kBias), 0u);

    std::uint8_t flags = 0u;
    if (active) flags |= kThreadActiveBit;
    if (started) flags |= kThreadStartedBit;
    mem.write_u8(static_cast<std::size_t>(thread_va + kThreadLifecycleFlagsByte - kBias), flags);

    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadTro - kBias), tro_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoOwner - kBias), thread_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoTask - kBias), task_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoSelfPort - kBias), 0x00660000ULL);
}

void test_c285_abi_and_bsd_kern_artifacts() {
    const fs::path bsd_kern_o = locate_gen("C285_THREAD_LIFECYCLE/osfmk_kern_bsd_kern.o");
    const fs::path abi_o = locate_gen("C285_THREAD_LIFECYCLE/c285_lifecycle_abi_probe.o");
    const fs::path summary_json = locate_gen("C285_THREAD_LIFECYCLE/c285_probe_summary.json");

    check(!bsd_kern_o.empty() && !abi_o.empty() && !summary_json.empty(),
          "C285_THREAD_LIFECYCLE artifacts (osfmk_kern_bsd_kern.o, abi_probe.o, summary.json) exist");

    const std::string summary = read_text(summary_json);
    check(summary.find("\"bsd_kern_compile_rc\": 0") != std::string::npos &&
              summary.find("\"abi_probe_passed\": true") != std::string::npos,
          "C285 probe summary records clean bsd_kern.c compile and passing ABI probe");

    // Verify all newly added C285 ABI constants match _Static_assert probe
    check(kSizeofThread == 1328u && kThreadWaitq == 40u && kThreadWaitResult == 208u,
          "thread size/waitq/wait_result offsets match _Static_assert");
    check(kThreadContinuation == 216u && kThreadParameter == 224u && kThreadState == 480u,
          "thread continuation/parameter/state offsets match _Static_assert");
    check(kThreadSchedFlags == 504u && kThreadSuspendCount == 522u && kThreadUserStopCount == 920u,
          "thread sched_flags/suspend_count/user_stop_count offsets match _Static_assert");
    check(kThreadTro == 984u && kThreadWaitTimerActive == 1016u &&
              kThreadLifecycleFlagsByte == 1019u && kThreadAst == 1020u,
          "thread t_tro/wait_timer_active/lifecycle_byte/ast offsets match _Static_assert");
    check(kThreadActiveBit == 0x01u && kThreadStartedBit == 0x04u && kThreadSuspendParkedBit == 0x40u,
          "thread lifecycle bitfield masks match XNU bitfield packing");
    check(kSizeofThreadRo == 96u && kThreadRoOwner == 0u && kThreadRoTask == 32u && kThreadRoSelfPort == 48u,
          "thread_ro size/tro_owner/tro_task/tro_self_port offsets match _Static_assert");
    check(kSizeofProcessor == 1472u && kProcessorState == 0u && kProcessorActiveThread == 16u &&
              kProcessorIdleThread == 24u && kProcessorStartupThread == 32u &&
              kProcessorCpuId == 84u && kProcessorFirstTimeslice == 120u,
          "processor size and fields match _Static_assert");
}

void test_genuine_thread_start() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.extra_bindings = make_lifecycle_bindings();

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    const bool ok_start = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err);
    check(ok_start,
          "Load XNU set for _thread_start test: status=" +
              std::to_string(static_cast<int>(link.status)) + " err=" + err);

    std::uint64_t thread_start_va = 0;
    check(link.find_symbol_va("_thread_start", thread_start_va), "Locate _thread_start");

    const std::uint64_t cur_thread_va = 0x00600000ULL;
    const std::uint64_t target_va     = 0x00602000ULL;
    const std::uint64_t cpudata_va    = 0x00610000ULL;
    const std::uint64_t kstack_va     = 0x00620000ULL;

    init_thread_struct(mem, cfg.pac_keys, cur_thread_va, 0x00604000ULL, kKernelTaskVa,
                       cpudata_va, kstack_va, kThRun, true, true);
    init_thread_struct(mem, cfg.pac_keys, target_va, 0x00604100ULL, kUserTaskVa,
                       cpudata_va, kstack_va + 0x4000ULL, kThWait | kThUnint, true, false);
    init_processor_and_pset(link, cfg.pac_keys, mem, cpudata_va, cur_thread_va);
    mem.write_u32(static_cast<std::size_t>(target_va + kThreadWaitResult - kBias), 0xFFFFFFFFu);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, kstack_va + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(cur_thread_va);
    cpu.write_register(0, target_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);

    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_start_va, XnuContinuationSchedulerRunner::kSentinelReturnVa,
        3000u, {kPanicStubVa});
    check(rep.completed && !rep.hit_trapped_exception && !rep.hit_boundary_halt,
          "Genuine _thread_start completed without exception or panic: " + rep.halt_reason);

    const std::uint32_t new_state = mem.read_u32(static_cast<std::size_t>(target_va + kThreadState - kBias));
    const std::uint8_t new_flags = mem.read_u8(static_cast<std::size_t>(target_va + kThreadLifecycleFlagsByte - kBias));
    const std::uint32_t wres = mem.read_u32(static_cast<std::size_t>(target_va + kThreadWaitResult - kBias));
    check((new_state & (kThWait | kThUnint)) == 0u && (new_state & kThRun) != 0u,
          "_thread_start transitioned thread->state from TH_WAIT|TH_UNINT to TH_RUN");
    check((new_flags & kThreadStartedBit) != 0u,
          "_thread_start set thread->started == 1");
    check(wres == 0u, "_thread_start set wait_result == THREAD_AWAKENED (0)");
}

void test_genuine_thread_suspend_and_resume() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.extra_bindings = make_lifecycle_bindings();

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load XNU set for _thread_suspend/_thread_resume test: " + err);

    std::uint64_t suspend_va = 0, resume_va = 0;
    check(link.find_symbol_va("_thread_suspend", suspend_va) &&
              link.find_symbol_va("_thread_resume", resume_va),
          "Locate _thread_suspend and _thread_resume");

    const std::uint64_t user_thread_va = 0x00600000ULL;
    const std::uint64_t kern_thread_va = 0x00602000ULL;
    const std::uint64_t cpudata_va     = 0x00610000ULL;
    const std::uint64_t kstack_va      = 0x00620000ULL;

    init_thread_struct(mem, cfg.pac_keys, user_thread_va, 0x00604000ULL, kUserTaskVa,
                       cpudata_va, kstack_va, kThRun, true, true);
    init_thread_struct(mem, cfg.pac_keys, kern_thread_va, 0x00604100ULL, kKernelTaskVa,
                       cpudata_va, kstack_va + 0x4000ULL, kThRun, true, true);
    init_processor_and_pset(link, cfg.pac_keys, mem, cpudata_va, user_thread_va);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, kstack_va + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(user_thread_va);

    // 1. Suspend non-kernel thread (0 -> 1)
    cpu.write_register(0, user_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_s1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, suspend_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u, {kPanicStubVa});
    check(rep_s1.completed && rep_s1.x0 == kKernSuccess,
          "Genuine _thread_suspend(user_thread) returned KERN_SUCCESS");
    check(mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadUserStopCount - kBias)) == 1u &&
              mem.read_u16(static_cast<std::size_t>(user_thread_va + kThreadSuspendCount - kBias)) == 1u,
          "_thread_suspend incremented user_stop_count and suspend_count to 1");
    check((mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadAst - kBias)) & kAstApc) != 0u,
          "_thread_suspend set AST_APC in thread->ast");

    // 2. Nested suspend (user_stop_count -> 2, suspend_count stays 1)
    cpu.write_register(0, user_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_s2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, suspend_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u, {kPanicStubVa});
    check(rep_s2.completed && rep_s2.x0 == kKernSuccess &&
              mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadUserStopCount - kBias)) == 2u &&
              mem.read_u16(static_cast<std::size_t>(user_thread_va + kThreadSuspendCount - kBias)) == 1u,
          "Nested _thread_suspend incremented user_stop_count to 2 without double-holding");

    // 3. First resume (user_stop_count 2 -> 1, suspend_count stays 1)
    cpu.write_register(0, user_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_r1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, resume_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u, {kPanicStubVa});
    check(rep_r1.completed && rep_r1.x0 == kKernSuccess &&
              mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadUserStopCount - kBias)) == 1u &&
              mem.read_u16(static_cast<std::size_t>(user_thread_va + kThreadSuspendCount - kBias)) == 1u,
          "First _thread_resume decremented user_stop_count to 1 while suspend_count remained 1");

    // 4. Second resume (user_stop_count 1 -> 0, suspend_count 1 -> 0)
    cpu.write_register(0, user_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_r2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, resume_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u, {kPanicStubVa});
    check(rep_r2.completed && rep_r2.x0 == kKernSuccess &&
              mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadUserStopCount - kBias)) == 0u &&
              mem.read_u16(static_cast<std::size_t>(user_thread_va + kThreadSuspendCount - kBias)) == 0u,
          "Second _thread_resume dropped user_stop_count and suspend_count to 0");

    // 5. Over-resume returns KERN_FAILURE (5)
    cpu.write_register(0, user_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_r3 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, resume_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 250u, {kPanicStubVa});
    check(rep_r3.completed && rep_r3.x0 == kKernFailure,
          "_thread_resume when user_stop_count == 0 returned KERN_FAILURE (5)");

    // 6. _thread_suspend on kernel_task thread returns KERN_INVALID_ARGUMENT (4)
    cpu.write_register(0, kern_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_sk = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, suspend_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 300u, {kPanicStubVa});
    if (!rep_sk.completed || rep_sk.x0 != kKernInvalidArgument) {
        std::uint64_t kt_va = 0;
        (void)link.find_symbol_va("_kernel_task", kt_va);
        std::cerr << "[DIAG suspend_kern] reason=" << rep_sk.halt_reason << " x0=" << rep_sk.x0
                  << " kt_va=0x" << std::hex << kt_va << " kt_val=0x"
                  << (kt_va ? mem.read_u64(static_cast<std::size_t>(kt_va - kBias)) : 0ULL) << std::dec << "\n";
    }
    check(rep_sk.completed && rep_sk.x0 == kKernInvalidArgument,
          "_thread_suspend on kernel_task thread returned KERN_INVALID_ARGUMENT (4)");
}

void test_genuine_thread_terminate() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    cfg.extra_bindings = make_lifecycle_bindings();

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load XNU set for _thread_terminate test: " + err);

    std::uint64_t term_va = 0;
    check(link.find_symbol_va("_thread_terminate", term_va), "Locate _thread_terminate");

    const std::uint64_t cur_kthread_va   = 0x00600000ULL;
    const std::uint64_t other_kthread_va = 0x00602000ULL;
    const std::uint64_t user_thread_va   = 0x00603000ULL;
    const std::uint64_t cpudata_va       = 0x00610000ULL;
    const std::uint64_t kstack_va        = 0x00620000ULL;

    init_thread_struct(mem, cfg.pac_keys, cur_kthread_va, 0x00604000ULL, kKernelTaskVa,
                       cpudata_va, kstack_va, kThRun, true, true);
    init_thread_struct(mem, cfg.pac_keys, other_kthread_va, 0x00604100ULL, kKernelTaskVa,
                       cpudata_va, kstack_va + 0x4000ULL, kThRun, true, true);
    init_thread_struct(mem, cfg.pac_keys, user_thread_va, 0x00604200ULL, kUserTaskVa,
                       cpudata_va, kstack_va + 0x6000ULL, kThWait, true, true);
    init_processor_and_pset(link, cfg.pac_keys, mem, cpudata_va, cur_kthread_va);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, kstack_va + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(cur_kthread_va);

    // 1. _thread_terminate(other) on kernel_task returns KERN_FAILURE (5)
    cpu.write_register(0, other_kthread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_other = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 300u, {kPanicStubVa});
    check(rep_other.completed && rep_other.x0 == kKernFailure,
          "Genuine _thread_terminate(other) on kernel_task returned KERN_FAILURE (5)");
    check((mem.read_u8(static_cast<std::size_t>(other_kthread_va + kThreadLifecycleFlagsByte - kBias)) & kThreadActiveBit) != 0u,
          "Refused _thread_terminate(other) left target thread active == 1");

    // 2. _thread_terminate(user_thread) from cur_kthread_va sets active=0, TH_SFLAG_ABORT, AST_APC and returns KERN_SUCCESS
    cpu.set_tpidr_el1(cur_kthread_va);
    cpu.write_register(0, user_thread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_user = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 6000u, {kPanicStubVa});
    check(rep_user.completed && rep_user.x0 == kKernSuccess,
          "Genuine _thread_terminate(user_thread) returned KERN_SUCCESS (0)");
    check((mem.read_u8(static_cast<std::size_t>(user_thread_va + kThreadLifecycleFlagsByte - kBias)) & kThreadActiveBit) == 0u,
          "_thread_terminate(user_thread) cleared active bit");
    check((mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadSchedFlags - kBias)) & kThSflagAbort) != 0u &&
              (mem.read_u32(static_cast<std::size_t>(user_thread_va + kThreadAst - kBias)) & kAstApc) != 0u,
          "_thread_terminate(user_thread) set TH_SFLAG_ABORT and AST_APC");

    // 3. _thread_terminate(current) on kernel_task:
    //    clears active, sets TH_SFLAG_ABORT + AST_APC, clears AST_APC, dispatches _thread_apc_ast,
    //    clears TH_SFLAG_ABORTED_MASK, and halts at _thread_terminate_self boundary VA.
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, kstack_va + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(cur_kthread_va);
    cpu.write_register(0, cur_kthread_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep_self = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, term_va, XnuContinuationSchedulerRunner::kSentinelReturnVa,
        800u, {kTermSelfStubVa, kPanicStubVa});
    if (!(rep_self.hit_boundary_halt && rep_self.final_pc == kTermSelfStubVa)) {
        std::cerr << "[DIAG term_self] reason=" << rep_self.halt_reason
                  << " final_pc=0x" << std::hex << rep_self.final_pc << " esr=0x" << rep_self.esr_el1 << std::dec << "\n";
    }
    check(rep_self.hit_boundary_halt && rep_self.final_pc == kTermSelfStubVa,
          "Genuine _thread_terminate(current) dispatched _thread_apc_ast and halted at _thread_terminate_self boundary VA");
    check((mem.read_u8(static_cast<std::size_t>(cur_kthread_va + kThreadLifecycleFlagsByte - kBias)) & kThreadActiveBit) == 0u,
          "_thread_terminate(current) cleared thread->active == 0");
    check((mem.read_u32(static_cast<std::size_t>(cur_kthread_va + kThreadAst - kBias)) & kAstApc) == 0u &&
              (mem.read_u32(static_cast<std::size_t>(cur_kthread_va + kThreadSchedFlags - kBias)) & kThSflagAbort) == 0u,
          "_thread_terminate(current) cleared AST_APC and _thread_apc_ast cleared TH_SFLAG_ABORT before _thread_terminate_self");
}

} // namespace

int main() {
    test_c285_abi_and_bsd_kern_artifacts();
    test_genuine_thread_start();
    test_genuine_thread_suspend_and_resume();
    test_genuine_thread_terminate();

    std::cout << "[INFO] stage285_genuine_thread_lifecycle_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0 || g_pass < 25) {
        return 1;
    }
    std::cout << "[PASS] stage285_genuine_thread_lifecycle_tests (" << g_pass << " checks)\n";
    return 0;
}
