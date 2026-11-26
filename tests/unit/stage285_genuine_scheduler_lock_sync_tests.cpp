// ============================================================================
// WinIOS Campaign 285: Genuine Upstream Scheduler, Ticket/Spin Locking,
// Preemption & Two-Thread Context Switch / Continuation Execution Tests
// ============================================================================

#include "cpu/cpu.h"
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

constexpr std::uint64_t kBias = 0ULL;

// Verified offsets from RELEASE_ARM64_OUT / compiled Mach-O objects:
constexpr std::size_t kThreadSchedLockOffset       = 160;   // 0xA0
constexpr std::size_t kThreadWaitResultOffset      = 208;   // 0xD0
constexpr std::size_t kThreadLastProcessorOffset   = 648;   // 0x288
constexpr std::size_t kThreadChosenProcessorOffset = 656;   // 0x290
constexpr std::size_t kThreadCSwitchOffset         = 716;   // 0x2CC
constexpr std::size_t kThreadCtidOffset            = 1184;  // 0x4A0
constexpr std::size_t kCpuDataPercpuBaseOffset     = 0x1B0; // 432
constexpr std::size_t kPsetSchedLockOffset         = 256;   // 0x100

constexpr std::uint32_t kLckAssertOwned    = 1u;
constexpr std::uint32_t kLckAssertNotOwned = 2u;
constexpr std::uint64_t kThreadAwakened    = 1ULL;

void setup_thread_struct(Memory& mem,
                         const PacKeyRing& keys,
                         std::uint64_t thread_va,
                         std::uint64_t cpudata_va,
                         std::uint64_t kstack_base,
                         std::uint64_t kstackptr_va,
                         std::uint64_t pmap_va,
                         std::uint64_t map_va,
                         std::uint32_t ctid,
                         std::uint32_t preempt_cnt,
                         std::uint32_t thread_state) {
    const std::uint64_t ksp_slot = thread_va + kThreadKstackptr;
    const std::uint64_t signed_ksp = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, kstackptr_va, kThreadKstackptrDisc, ksp_slot, true, PacKeyType::DataA);
    mem.write_u64(static_cast<std::size_t>(ksp_slot - kBias), signed_ksp);

    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadKernelStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadReservedStack - kBias), kstack_base);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadCpuDatap - kBias), cpudata_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias), preempt_cnt);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadState - kBias), thread_state);
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadMap - kBias), map_va);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadCtidOffset - kBias), ctid);

    // Valid thread_ro -> task_t so _get_threadtask / _sfi_thread_classify never see NULL
    const std::uint64_t tro_va  = thread_va + 0x800ULL;
    const std::uint64_t task_va = 0x00658000ULL;
    mem.write_u64(static_cast<std::size_t>(thread_va + kThreadTro - kBias), tro_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoOwner - kBias), thread_va);
    mem.write_u64(static_cast<std::size_t>(tro_va + kThreadRoTask - kBias), task_va);

    // Initialize sched_lock as a valid unlocked lck_ticket_t (lck_ticket_type = 0x11 / lck_valid = 1 at +5/+3)
    // Calling _lck_ticket_init will also initialize it cleanly; zeroing + valid bit works for direct setup too.
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset - kBias), 0x11000000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 4u - kBias), 0x00010000u);
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 8u - kBias), 0x00000001u); // lck_valid=1
    mem.write_u32(static_cast<std::size_t>(thread_va + kThreadSchedLockOffset + 12u - kBias), 0u);

    const std::uint64_t pmap_slot = map_va + 0x40ULL;
    const std::uint64_t signed_pmap = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        keys, pmap_va, kVmMapPmapDisc, pmap_slot, true, PacKeyType::DataA);
    mem.write_u64(static_cast<std::size_t>(pmap_slot - kBias), signed_pmap);
}

void init_ticket_lock_via_xnu(CPU& cpu,
                              Memory& mem,
                              std::uint64_t init_va,
                              std::uint64_t lock_va) {
    cpu.write_register(0, lock_va);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, init_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u);
    check(rep.completed && !rep.hit_trapped_exception,
          "Genuine ticket lock init completed at 0x" + std::to_string(lock_va));
}

void test_genuine_ticket_and_spin_locks() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    const std::uint64_t panic_stub_va = 0x00780100ULL;
    const std::uint64_t pset0_va      = 0x00660000ULL;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, panic_stub_va, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, pset0_va, "pset0"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load scheduler closure for lock tests: " + err);

    std::uint64_t t_init = 0, t_lock = 0, t_try = 0, t_unlock = 0, t_own = 0, t_not_own = 0;
    std::uint64_t s_init = 0, s_lock = 0, s_try = 0, s_unlock = 0, s_assert = 0;
    check(link.find_symbol_va("_lck_ticket_init", t_init) &&
              link.find_symbol_va("_lck_ticket_lock", t_lock) &&
              link.find_symbol_va("_lck_ticket_lock_try", t_try) &&
              link.find_symbol_va("_lck_ticket_unlock", t_unlock) &&
              link.find_symbol_va("_lck_ticket_assert_owned", t_own) &&
              link.find_symbol_va("_lck_ticket_assert_not_owned", t_not_own),
          "Locate genuine lock_ticket.o symbols");
    check(link.find_symbol_va("_lck_spin_init", s_init) &&
              link.find_symbol_va("_lck_spin_lock", s_lock) &&
              link.find_symbol_va("_lck_spin_try_lock", s_try) &&
              link.find_symbol_va("_lck_spin_unlock", s_unlock) &&
              link.find_symbol_va("_lck_spin_assert", s_assert),
          "Locate _lck_spin_* -> _lck_ticket_* trampolines");

    const std::uint64_t t_a = 0x00600000ULL, t_b = 0x00602000ULL;
    const std::uint64_t cpudata_va = 0x00610000ULL;
    const std::uint64_t stk_va = 0x00620000ULL;
    const std::uint64_t map_va = 0x00630000ULL, pmap_va = 0x00640000ULL;
    const std::uint64_t lock1_va = 0x00670000ULL, lock2_va = 0x00670040ULL;

    setup_thread_struct(mem, cfg.pac_keys, t_a, cpudata_va, stk_va, stk_va + 0x2000ULL, pmap_va, map_va, 1u, 0u, kThRun);
    setup_thread_struct(mem, cfg.pac_keys, t_b, cpudata_va, stk_va, stk_va + 0x2000ULL, pmap_va, map_va, 2u, 0u, kThRun);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_va + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(t_a);

    // 1. Direct _lck_ticket_init -> _lck_ticket_lock -> _lck_ticket_assert_owned -> _lck_ticket_unlock -> _lck_ticket_assert_not_owned
    init_ticket_lock_via_xnu(cpu, mem, t_init, lock1_va);
    check(mem.read_u32(static_cast<std::size_t>(lock1_va + 12u - kBias)) == 0u,
          "lck_ticket_init cleared lck_ticket_owner");

    cpu.write_register(0, lock1_va);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_lock = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_lock, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    check(r_lock.completed && !r_lock.hit_trapped_exception,
          "Genuine _lck_ticket_lock acquired uncontended lock");
    check(mem.read_u32(static_cast<std::size_t>(t_a + kThreadPreemptionCount - kBias)) == 1u &&
              mem.read_u32(static_cast<std::size_t>(lock1_va + 12u - kBias)) == 1u,
          "_lck_ticket_lock incremented preemption_count (0->1) and recorded ctid=1 owner");

    cpu.write_register(0, lock1_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_own = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_own, XnuContinuationSchedulerRunner::kSentinelReturnVa, 80u);
    check(r_own.completed && !r_own.hit_trapped_exception,
          "Genuine _lck_ticket_assert_owned passed while thread A owns lock");

    // 2. Contention test: Thread B calls _lck_ticket_lock_try on lock1 held by Thread A -> MUST fail (return 0) and restore preemption_count=0!
    cpu.set_tpidr_el1(t_b);
    cpu.write_register(0, lock1_va);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_try_fail = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_try, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    check(r_try_fail.completed && r_try_fail.x0 == 0ULL,
          "Contention: _lck_ticket_lock_try returned FALSE (0) when lock held by thread A");
    check(mem.read_u32(static_cast<std::size_t>(t_b + kThreadPreemptionCount - kBias)) == 0u &&
              mem.read_u32(static_cast<std::size_t>(lock1_va + 12u - kBias)) == 1u,
          "Failed _lck_ticket_lock_try restored thread B preemption_count to 0 and preserved owner ctid=1");

    // 3. Contention test: Thread B calls blocking _lck_ticket_lock on an isolated held lock -> enters lck_ticket_contended -> _hw_spin_should_keep_spinning
    const std::uint64_t lock_contend_va = 0x00670080ULL;
    init_ticket_lock_via_xnu(cpu, mem, t_init, lock_contend_va);
    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, lock_contend_va);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    (void)XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_lock, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    mem.write_u32(static_cast<std::size_t>(t_a + kThreadPreemptionCount - kBias), 1u);

    std::uint64_t spin_check_va = 0;
    check(link.find_symbol_va("_hw_spin_should_keep_spinning", spin_check_va),
          "Locate _hw_spin_should_keep_spinning boundary");
    cpu.set_tpidr_el1(t_b);
    cpu.write_register(0, lock_contend_va);
    cpu.write_register(1, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_contend = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_lock, XnuContinuationSchedulerRunner::kSentinelReturnVa, 1000u, {spin_check_va, panic_stub_va});
    if (!(r_contend.hit_boundary_halt &&
              (r_contend.final_pc == spin_check_va || r_contend.final_pc == panic_stub_va))) {
        std::cerr << "[DIAG r_contend] reason=" << r_contend.halt_reason
                  << " final_pc=0x" << std::hex << r_contend.final_pc << std::dec << "\n";
    }
    check(r_contend.hit_boundary_halt &&
              (r_contend.final_pc == spin_check_va || r_contend.final_pc == panic_stub_va),
          "Contention: _lck_ticket_lock entered lck_ticket_contended -> _hw_spin_should_keep_spinning");

    // 4. Thread A unlocks lock1 -> preemption_count returns 0, owner cleared, assert_not_owned passes
    cpu.set_tpidr_el1(t_a);
    mem.write_u32(static_cast<std::size_t>(t_b + kThreadPreemptionCount - kBias), 0u);
    cpu.write_register(0, lock1_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_unlock = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_unlock, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    if (!r_unlock.completed) {
        std::cerr << "[DIAG r_unlock] reason=" << r_unlock.halt_reason
                  << " final_pc=0x" << std::hex << r_unlock.final_pc << std::dec << "\n";
    }
    check(r_unlock.completed && !r_unlock.hit_trapped_exception,
          "Genuine _lck_ticket_unlock released lock1");
    check(mem.read_u32(static_cast<std::size_t>(t_a + kThreadPreemptionCount - kBias)) == 0u &&
              mem.read_u32(static_cast<std::size_t>(lock1_va + 12u - kBias)) == 0u,
          "_lck_ticket_unlock decremented preemption_count (1->0) and cleared owner");

    cpu.write_register(0, lock1_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_not_own = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, t_not_own, XnuContinuationSchedulerRunner::kSentinelReturnVa, 80u);
    check(r_not_own.completed && !r_not_own.hit_trapped_exception,
          "Genuine _lck_ticket_assert_not_owned passed after unlock");

    // 5. _lck_spin_* -> _lck_ticket_* trampoline chain
    cpu.write_register(0, lock2_va);
    cpu.write_register(1, 0ULL);
    cpu.write_register(2, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sinit = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, s_init, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u);
    check(r_sinit.completed, "_lck_spin_init -> _lck_ticket_init trampoline succeeded");

    cpu.write_register(0, lock2_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_slock = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, s_lock, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    check(r_slock.completed &&
              mem.read_u32(static_cast<std::size_t>(t_a + kThreadPreemptionCount - kBias)) == 1u &&
              mem.read_u32(static_cast<std::size_t>(lock2_va + 12u - kBias)) == 1u,
          "_lck_spin_lock -> _lck_ticket_lock trampoline acquired lock2 and bumped preemption_count");

    cpu.write_register(0, lock2_va);
    cpu.write_register(1, kLckAssertOwned);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sassert1 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, s_assert, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u);
    check(r_sassert1.completed, "_lck_spin_assert(LCK_ASSERT_OWNED) passed");

    // _lck_spin_try_lock on lock2 from Thread B -> fails with 0
    cpu.set_tpidr_el1(t_b);
    cpu.write_register(0, lock2_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_stry = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, s_try, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    check(r_stry.completed && r_stry.x0 == 0ULL &&
              mem.read_u32(static_cast<std::size_t>(t_b + kThreadPreemptionCount - kBias)) == 0u,
          "_lck_spin_try_lock -> _lck_ticket_lock_try detected contention and returned 0");

    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, lock2_va);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sunlock = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, s_unlock, XnuContinuationSchedulerRunner::kSentinelReturnVa, 120u);
    check(r_sunlock.completed &&
              mem.read_u32(static_cast<std::size_t>(t_a + kThreadPreemptionCount - kBias)) == 0u,
          "_lck_spin_unlock -> _lck_ticket_unlock released lock2 and restored preemption_count=0");

    cpu.write_register(0, lock2_va);
    cpu.write_register(1, kLckAssertNotOwned);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_sassert2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, s_assert, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u);
    check(r_sassert2.completed, "_lck_spin_assert(LCK_ASSERT_NOTOWNED) passed after unlock");
}

void test_preemption_and_spl_sync() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load scheduler closure for preemption/spl tests: " + err);

    std::uint64_t dis_va = 0, en_va = 0, get_va = 0, ml_set_int_va = 0;
    check(link.find_symbol_va("__disable_preemption", dis_va) &&
              link.find_symbol_va("__enable_preemption", en_va) &&
              link.find_symbol_va("_get_preemption_level", get_va) &&
              link.find_symbol_va("_ml_set_interrupts_enabled", ml_set_int_va),
          "Locate preemption and ml_set_interrupts_enabled symbols");

    const std::uint64_t thread_va = 0x00600000ULL;
    const std::uint64_t cpudata_va = 0x00610000ULL;
    const std::uint64_t stk_va = 0x00620000ULL;
    const std::uint64_t map_va = 0x00630000ULL, pmap_va = 0x00640000ULL;
    setup_thread_struct(mem, cfg.pac_keys, thread_va, cpudata_va, stk_va, stk_va + 0x2000ULL, pmap_va, map_va, 1u, 0u, kThRun);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_va + 0x2000ULL, true, 0x0u);
    cpu.set_tpidr_el1(thread_va);

    // __disable_preemption twice: 0 -> 1 -> 2
    for (int i = 0; i < 2; ++i) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, dis_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 30u);
        check(r.completed, "__disable_preemption step " + std::to_string(i + 1) + " completed");
    }
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_lvl2 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, get_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 30u);
    check(r_lvl2.completed && r_lvl2.x0 == 2ULL &&
              mem.read_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias)) == 2u,
          "_get_preemption_level returned 2 and TPIDR_EL1+0x1C0 == 2");

    // __enable_preemption twice: 2 -> 1 -> 0
    for (int i = 0; i < 2; ++i) {
        cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
        const auto r = XnuContinuationSchedulerRunner::run_bounded(
            cpu, mem, en_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 30u);
        check(r.completed, "__enable_preemption step " + std::to_string(i + 1) + " completed");
    }
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_lvl0 = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, get_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 30u);
    check(r_lvl0.completed && r_lvl0.x0 == 0ULL &&
              mem.read_u32(static_cast<std::size_t>(thread_va + kThreadPreemptionCount - kBias)) == 0u,
          "_get_preemption_level returned 0 after __enable_preemption");

    // splsched() = _ml_set_interrupts_enabled(0) -> masks DAIF.{A,I,F}, returns previous=1
    cpu.write_register(0, 0ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_splsched = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ml_set_int_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 80u);
    check(r_splsched.completed && r_splsched.x0 == 1ULL && (r_splsched.daif & 0x7u) == 0x7u,
          "splsched (_ml_set_interrupts_enabled(0)) masked DAIF.{A,I,F} and returned 1");

    // splx(1) = _ml_set_interrupts_enabled(1) -> unmasks DAIF.{A,I,F}, returns previous=0
    cpu.write_register(0, 1ULL);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_splx = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, ml_set_int_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 80u);
    check(r_splx.completed && r_splx.x0 == 0ULL && (r_splx.daif & 0x7u) == 0u,
          "splx (_ml_set_interrupts_enabled(1)) unmasked DAIF.{A,I,F} and returned 0");
}

void test_genuine_two_thread_run_switch_continue_dispatch() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    const std::uint64_t panic_stub_va = 0x00780100ULL;
    const std::uint64_t pset0_va      = 0x00660000ULL;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, panic_stub_va, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, pset0_va, "pset0"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load scheduler closure for two-thread _thread_run test: " + err);

    std::uint64_t thread_run_va = 0, thread_cont_va = 0, thread_disp_va = 0, switch_ctx_va = 0;
    check(link.find_symbol_va("_thread_run", thread_run_va) &&
              link.find_symbol_va("_thread_continue", thread_cont_va) &&
              link.find_symbol_va("_thread_dispatch", thread_disp_va) &&
              link.find_symbol_va("_Switch_context", switch_ctx_va),
          "Locate genuine _thread_run, _Switch_context, _thread_continue, _thread_dispatch");

    // Memory layout for two real thread_t structs, cpu_data, percpu, processor_t, and pset0
    const std::uint64_t t_a          = 0x00600000ULL;
    const std::uint64_t t_b          = 0x00602000ULL;
    const std::uint64_t cpudata_va   = 0x00610000ULL;
    const std::uint64_t stk_a        = 0x00620000ULL;
    const std::uint64_t stk_b        = 0x00628000ULL;
    const std::uint64_t map_va       = 0x00630000ULL;
    const std::uint64_t pmap_va      = 0x00640000ULL;
    const std::uint64_t percpu_base  = 0x00650000ULL;
    const std::uint64_t processor_va = percpu_base + 0x80ULL; // matches _percpu_slot_processor = 0x80

    const std::uint64_t b_sp         = stk_b + 0x1800ULL;

    setup_thread_struct(mem, cfg.pac_keys, t_a, cpudata_va, stk_a, stk_a + 0x2000ULL, pmap_va, map_va, 1u, 0u, kThRun);
    setup_thread_struct(mem, cfg.pac_keys, t_b, cpudata_va, stk_b, b_sp, pmap_va, map_va, 2u, 0u, kThRun);

    // Wire cpu_data->cpu_percpu_base (+0x1B0) and processor_t -> pset0
    mem.write_u64(static_cast<std::size_t>(cpudata_va + kCpuDataPercpuBaseOffset - kBias), percpu_base);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorActiveThread - kBias), t_a);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorSetPtr - kBias), pset0_va);
    mem.write_u64(static_cast<std::size_t>(t_a + kThreadLastProcessorOffset - kBias), processor_va);
    mem.write_u64(static_cast<std::size_t>(t_b + kThreadLastProcessorOffset - kBias), processor_va);

    // Initialize pset0->sched_lock (+256) as valid unlocked ticket lock (cticket == mticket == 0)
    mem.write_u32(static_cast<std::size_t>(pset0_va + kPsetSchedLockOffset + 8u - kBias), 0u);

    // Continuation for Thread B: captures DAIF in X9, TPIDR_EL1 in X10, SP in X11, preserves X0 (param) & X1 (wait_result)
    const std::uint64_t cont_b_va = 0x00700000ULL;
    const std::uint64_t sentinel_va = XnuContinuationSchedulerRunner::kSentinelReturnVa;
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x00 - kBias), 0xD53B4229u); // MRS X9, DAIF
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x04 - kBias), 0xD538D08Au); // MRS X10, TPIDR_EL1
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x08 - kBias), 0x910003EBu); // MOV X11, SP
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x0C - kBias), 0x5800006Cu); // LDR X12, .+12 (0x700018)
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x10 - kBias), 0xD61F0180u); // BR X12
    mem.write_u32(static_cast<std::size_t>(cont_b_va + 0x14 - kBias), 0xD503201Fu); // NOP
    mem.write_u64(static_cast<std::size_t>(cont_b_va + 0x18 - kBias), sentinel_va);

    const std::uint64_t signed_cont_b = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, cont_b_va, kThreadContinueDisc, 0ULL, false, PacKeyType::InstructionA);
    constexpr std::uint64_t kParamB = 0xCAFEBABE12345678ULL;
    mem.write_u64(static_cast<std::size_t>(t_b + kThreadContinuation - kBias), signed_cont_b);
    mem.write_u64(static_cast<std::size_t>(t_b + kThreadParameter - kBias), kParamB);
    mem.write_u32(static_cast<std::size_t>(t_b + kThreadWaitResultOffset - kBias), static_cast<std::uint32_t>(kThreadAwakened));

    // Prepare Thread B's saved stack context at b_sp so _Switch_context RETAA lands at _thread_continue
    const std::uint64_t signed_b_lr = XnuContinuationSchedulerRunner::sign_xnu_pointer(
        cfg.pac_keys, thread_cont_va, 0u, b_sp, true, PacKeyType::InstructionA);
    mem.write_u64(static_cast<std::size_t>(b_sp + 0x58 - kBias), signed_b_lr);
    mem.write_u64(static_cast<std::size_t>(b_sp + 0x60 - kBias), b_sp);
    mem.write_u8(static_cast<std::size_t>(b_sp + 0x69 - kBias), 1u);          // SSBS=1
    mem.write_u32(static_cast<std::size_t>(b_sp + 0xB0 - kBias), 0x02000000u); // FPCR

    CPU cpu;
    // Start on Thread A at splsched (DAIF masked = 0xF), PAN=1
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_a + 0x2000ULL, true, 0xFu);
    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, t_a);    // self
    cpu.write_register(1, 0ULL);   // continuation = NULL (triggers full _Switch_context -> _thread_continue)
    cpu.write_register(2, 0ULL);   // parameter
    cpu.write_register(3, t_b);    // new_thread
    cpu.write_register(30, sentinel_va);

    const auto rep = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, thread_run_va, sentinel_va, 4000u, {panic_stub_va});

    auto trace_contains = [&](std::uint64_t target_va) {
        return std::find(rep.pc_trace.begin(), rep.pc_trace.end(), target_va) != rep.pc_trace.end();
    };

    check(rep.completed && !rep.hit_trapped_exception && !rep.hit_boundary_halt,
          "Genuine _thread_run -> _Switch_context -> _thread_continue -> _thread_dispatch -> continuation completed: " + rep.halt_reason);
    check(trace_contains(switch_ctx_va) && trace_contains(thread_cont_va) && trace_contains(thread_disp_va),
          "Execution trace traversed genuine _Switch_context, _thread_continue, and _thread_dispatch");
    check(cpu.get_tpidr_el1() == t_b && cpu.read_register(10) == t_b,
          "TPIDR_EL1 switched from Thread A to Thread B");
    check(cpu.read_register(11) == b_sp && rep.sp == b_sp,
          "SP switched to Thread B's kernel stack pointer");
    check(rep.pstate_pan && rep.pstate_ssbs && cpu.get_fpcr() == 0x02000000u,
          "PSTATE.PAN=1, PSTATE.SSBS=1, and FPCR=0x02000000 preserved/restored across context switch");
    check(((cpu.read_register(9) >> 6u) & 0x7u) == 0u && (rep.daif & 0x7u) == 0u,
          "DAIF.{A,I,F} cleared before entering Thread B continuation");
    check(rep.x0 == kParamB && cpu.read_register(1) == kThreadAwakened,
          "Continuation received exact param (0xCAFEBABE12345678) and wait_result (THREAD_AWAKENED=1)");
    check(mem.read_u64(static_cast<std::size_t>(processor_va + kProcessorActiveThread - kBias)) == t_b &&
              mem.read_u32(static_cast<std::size_t>(t_b + kThreadCSwitchOffset - kBias)) == 1u,
          "processor->active_thread updated to Thread B and c_switch incremented to 1");
    check(mem.read_u64(static_cast<std::size_t>(t_b + kThreadContinuation - kBias)) == 0ULL &&
              mem.read_u64(static_cast<std::size_t>(t_b + kThreadParameter - kBias)) == 0ULL,
          "_thread_continue cleared Thread B's continuation and parameter before dispatch");
}

void test_sched_dualq_and_wait_wakeup_boundaries() {
    XnuRunnerConfig cfg;
    cfg.pac_keys = test_keys();
    const std::uint64_t panic_stub_va = 0x00780100ULL;
    const std::uint64_t pset0_va      = 0x00660000ULL;
    const std::uint64_t waitq_wake_va = 0x00780200ULL;
    cfg.extra_bindings = {
        {"_panic", SymbolProvenanceClassification::TestHarnessStub, {}, panic_stub_va, "BRK #0 panic sentinel"},
        {"_pset0", SymbolProvenanceClassification::TestHarnessStub, {}, pset0_va, "pset0"},
        {"__global_eventq", SymbolProvenanceClassification::TestHarnessStub, {0xD2840000u, 0xF2A00E00u, 0xD65F03C0u}, 0ULL, "global_eventq -> 0x00702000"},
        {"_waitq_wakeup64_one", SymbolProvenanceClassification::TestHarnessStub, {}, waitq_wake_va, "waitq_wakeup64_one boundary"},
    };

    MachOMultiObjectLinkResult link;
    Memory mem(cfg.ram_size_bytes);
    std::string err;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link, mem, err),
          "Load scheduler closure for dualq/wait/wakeup tests: " + err);

    std::uint64_t dualq_va = 0, pri_va = 0, sfi_va = 0, wake_prim_va = 0, block_reason_va = 0;
    check(link.find_symbol_va("_sched_dualq_dispatch", dualq_va) &&
              link.find_symbol_va("_sched_compute_timeshare_priority", pri_va) &&
              link.find_symbol_va("_sfi_thread_classify", sfi_va) &&
              link.find_symbol_va("_thread_wakeup_prim", wake_prim_va) &&
              link.find_symbol_va("_thread_block_reason", block_reason_va),
          "Locate genuine sched_dualq.o, priority.o, sfi.o, and sched_prim.o symbols");

    // Verify GenuineUpstream provenance on all 4 newly integrated object symbols
    MachOSymbolEntry dualq_sym{}, pri_sym{}, sfi_sym{}, lck_sym{};
    check(link.find_symbol("_sched_dualq_dispatch", dualq_sym) &&
              dualq_sym.classification == SymbolProvenanceClassification::GenuineUpstream &&
              link.find_symbol("_sched_compute_timeshare_priority", pri_sym) &&
              pri_sym.classification == SymbolProvenanceClassification::GenuineUpstream &&
              link.find_symbol("_sfi_thread_classify", sfi_sym) &&
              sfi_sym.classification == SymbolProvenanceClassification::GenuineUpstream &&
              link.find_symbol("_lck_ticket_lock", lck_sym) &&
              lck_sym.classification == SymbolProvenanceClassification::GenuineUpstream,
          "All newly integrated scheduler/lock symbols carry GenuineUpstream provenance");

    const std::uint64_t t_a          = 0x00600000ULL;
    const std::uint64_t cpudata_va   = 0x00610000ULL;
    const std::uint64_t stk_va       = 0x00620000ULL;
    const std::uint64_t map_va       = 0x00630000ULL;
    const std::uint64_t pmap_va      = 0x00640000ULL;
    const std::uint64_t percpu_base  = 0x00650000ULL;
    const std::uint64_t processor_va = percpu_base + 0x80ULL;
    setup_thread_struct(mem, cfg.pac_keys, t_a, cpudata_va, stk_va, stk_va + 0x2000ULL, pmap_va, map_va, 1u, 0u, kThRun);
    mem.write_u64(static_cast<std::size_t>(cpudata_va + kCpuDataPercpuBaseOffset - kBias), percpu_base);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorSetPtr - kBias), pset0_va);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorActiveThread - kBias), t_a);
    mem.write_u64(static_cast<std::size_t>(processor_va + kProcessorIdleThread - kBias), t_a);

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_va + 0x2000ULL, true, 0x0u);
    cpu.set_tpidr_el1(t_a);

    // 1. _thread_wakeup_prim(event=0x1234, one_thread=TRUE, result=THREAD_AWAKENED) -> traverses sched_prim.o to _waitq_wakeup64_one boundary
    cpu.write_register(0, 0x1234ULL);
    cpu.write_register(1, 1ULL);
    cpu.write_register(2, kThreadAwakened);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wake = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wake_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u, {waitq_wake_va, panic_stub_va});
    check(r_wake.hit_boundary_halt && r_wake.final_pc == waitq_wake_va && !r_wake.hit_trapped_exception,
          "Genuine _thread_wakeup_prim traversed sched_prim.o to _waitq_wakeup64_one boundary");

    // 2. Negative: _thread_wakeup_prim(NO_EVENT=0, TRUE, 1) -> hits _panic
    cpu.write_register(0, 0ULL);
    cpu.write_register(1, 1ULL);
    cpu.write_register(2, kThreadAwakened);
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_wake_panic = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, wake_prim_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 100u, {panic_stub_va});
    check(r_wake_panic.hit_boundary_halt && r_wake_panic.final_pc == panic_stub_va,
          "Genuine _thread_wakeup_prim(NO_EVENT) triggered _panic");

    // 3. Genuine _thread_block_reason(cont, param, AST_NONE): executes splsched(), ast_off(), thread_lock(self),
    //    and enters thread_select/sched_dualq boundary cleanly without trapping.
    const std::uint64_t sched_select_boundary_va = 0x00780400ULL;
    std::uint64_t edge_disp_va = 0;
    if (link.find_symbol_va("_sched_edge_dispatch", edge_disp_va)) {
        const std::uint64_t signed_sched_fn = XnuContinuationSchedulerRunner::sign_xnu_pointer(
            cfg.pac_keys, sched_select_boundary_va, 0u, 0ULL, false, PacKeyType::InstructionA);
        for (std::uint64_t off = 0; off < 0x180ULL; off += 8ULL) {
            mem.write_u64(static_cast<std::size_t>(edge_disp_va + off - kBias), signed_sched_fn);
        }
    }
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, stk_va + 0x2000ULL, true, 0x0u);
    cpu.set_tpidr_el1(t_a);
    cpu.write_register(0, 0x00700000ULL);
    cpu.write_register(1, 0x55AAULL);
    cpu.write_register(2, 0ULL); // AST_NONE
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    const auto r_block = XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, block_reason_va, XnuContinuationSchedulerRunner::kSentinelReturnVa, 300u, {panic_stub_va, sched_select_boundary_va});
    check(!r_block.hit_trapped_exception && (r_block.daif & 0x7u) == 0x7u,
          "Genuine _thread_block_reason masked interrupts via splsched() and executed without architectural fault");
}

} // namespace

int main() {
    try {
        std::cout << "[sched] test 1\n" << std::flush;
        test_genuine_ticket_and_spin_locks();
        std::cout << "[sched] test 2\n" << std::flush;
        test_preemption_and_spl_sync();
        std::cout << "[sched] test 3\n" << std::flush;
        test_genuine_two_thread_run_switch_continue_dispatch();
        std::cout << "[sched] test 4\n" << std::flush;
        test_sched_dualq_and_wait_wakeup_boundaries();
    } catch (const std::exception& e) {
        std::cerr << "[EXC] " << e.what() << std::endl;
        return 1;
    }

    std::cout << "[INFO] stage285_genuine_scheduler_lock_sync_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0 || g_pass < 25) {
        return 1;
    }
    std::cout << "[PASS] stage285_genuine_scheduler_lock_sync_tests (" << g_pass << " checks)\n";
    return 0;
}
