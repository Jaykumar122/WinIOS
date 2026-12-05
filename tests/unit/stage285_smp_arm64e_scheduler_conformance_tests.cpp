// ============================================================================
// Stage 285: ARM64e Architecture, SMP & Replay Conformance Tests
//
// Verifies:
// 1. SmpCoreState & smp_snapshot_format PSTATE.PAN round-trip, canonical hash
//    sensitivity, and zero-size-change backwards compatibility.
// 2. 2-core SMPCluster with distinct per-core TPIDR_EL1 (cpu_data), TPIDRRO_EL0,
//    PAC keys, and PAN under run_deterministic and run_parallel; snapshot/restore
//    via both SnapshotManager (.wsnap v3) and SmpSnapshotManager with
//    ReplayStateHash equality verification.
// 3. Multi-core LDXR/STXR + LSE CAS/LDADD spinlock contention + SEV/WFE
//    cross-core wake + PACIASP/RETAA/FPCR/d8-d15 context preservation.
// ============================================================================

#include "cpu/cpu.h"
#include "cpu/gicv3.h"
#include "cpu/pointer_auth.h"
#include "cpu/smp_cluster.h"
#include "cpu/smp_core_state.h"
#include "cpu/smp_scheduler.h"
#include "cpu/smp_shared_memory.h"
#include "cpu/virtual_time.h"
#include "memory/memory.h"
#include "replay/replay_state_hash.h"
#include "snapshot/smp_snapshot_format.h"
#include "snapshot/smp_snapshot_manager.h"
#include "snapshot/snapshot_manager.h"
#include "snapshot/snapshot_restore.h"

#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

int g_checks_passed = 0;
int g_checks_failed = 0;

void check_impl(bool cond, const char* expr, const std::string& msg, const char* file, int line) {
    if (cond) {
        ++g_checks_passed;
    } else {
        ++g_checks_failed;
        std::cerr << "[FAIL] " << expr << " (" << msg << ") at " << file << ":" << line << "\n";
    }
}

#define TEST_CHECK(cond, msg) check_impl((cond), #cond, (msg), __FILE__, __LINE__)

using namespace winios;
using namespace winios::cpu;
using namespace winios::replay;
using namespace winios::snapshot;

// ----------------------------------------------------------------------------
// ARM64 / ARM64e Instruction Encoders
// ----------------------------------------------------------------------------
constexpr std::uint32_t kInsnNop     = 0xD503201Fu;
constexpr std::uint32_t kInsnWfe     = 0xD503205Fu;
constexpr std::uint32_t kInsnSev     = 0xD503209Fu;
constexpr std::uint32_t kInsnPaciasp = 0xD503233Fu;
constexpr std::uint32_t kInsnRetaa   = 0xD65F0BFFu;
constexpr std::uint32_t kInsnHlt0    = 0xD4400000u;
constexpr std::uint32_t kInsnDmbIsh  = 0xD5033B9Fu;

constexpr std::uint32_t encode_add_imm(std::uint32_t rd, std::uint32_t rn, std::uint32_t imm12) noexcept {
    return 0x91000000u | ((imm12 & 0xFFFu) << 10u) | ((rn & 0x1Fu) << 5u) | (rd & 0x1Fu);
}

constexpr std::uint32_t encode_sub_imm(std::uint32_t rd, std::uint32_t rn, std::uint32_t imm12) noexcept {
    return 0xD1000000u | ((imm12 & 0xFFFu) << 10u) | ((rn & 0x1Fu) << 5u) | (rd & 0x1Fu);
}

constexpr std::uint32_t encode_movz(std::uint32_t rd, std::uint16_t imm16, std::uint32_t shift16 = 0) noexcept {
    return 0xD2800000u | ((shift16 & 0x3u) << 21u) | (static_cast<std::uint32_t>(imm16) << 5u) | (rd & 0x1Fu);
}

constexpr std::uint32_t encode_str_x(std::uint32_t rt, std::uint32_t rn, std::uint32_t imm12_scaled = 0) noexcept {
    return 0xF9000000u | ((imm12_scaled & 0xFFFu) << 10u) | ((rn & 0x1Fu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_ldr_x(std::uint32_t rt, std::uint32_t rn, std::uint32_t imm12_scaled = 0) noexcept {
    return 0xF9400000u | ((imm12_scaled & 0xFFFu) << 10u) | ((rn & 0x1Fu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_ldxr_x(std::uint32_t rt, std::uint32_t rn) noexcept {
    return 0xC85F7C00u | ((rn & 0x1Fu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_stxr_x(std::uint32_t rs, std::uint32_t rt, std::uint32_t rn) noexcept {
    return 0xC8007C00u | ((rs & 0x1Fu) << 16u) | ((rn & 0x1Fu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_cas_x(std::uint32_t rs, std::uint32_t rt, std::uint32_t rn) noexcept {
    return 0xC8A07C00u | ((rs & 0x1Fu) << 16u) | ((rn & 0x1Fu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_ldadd_x(std::uint32_t rs, std::uint32_t rt, std::uint32_t rn) noexcept {
    return 0xF8200000u | ((rs & 0x1Fu) << 16u) | ((rn & 0x1Fu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_cbnz_x(std::uint32_t rt, std::int32_t byte_offset) noexcept {
    const std::int32_t imm19 = byte_offset >> 2;
    return 0xB5000000u | ((static_cast<std::uint32_t>(imm19) & 0x7FFFFu) << 5u) | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_b(std::int32_t byte_offset) noexcept {
    const std::int32_t imm26 = byte_offset >> 2;
    return 0x14000000u | (static_cast<std::uint32_t>(imm26) & 0x03FFFFFFu);
}

constexpr std::uint32_t encode_bl(std::int32_t byte_offset) noexcept {
    const std::int32_t imm26 = byte_offset >> 2;
    return 0x94000000u | (static_cast<std::uint32_t>(imm26) & 0x03FFFFFFu);
}

constexpr std::uint32_t encode_mrs_tpidr_el1(std::uint32_t rt) noexcept {
    // MRS Xt, TPIDR_EL1: op0=3, op1=0, CRn=13, CRm=0, op2=4
    return 0xD538D080u | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_mrs_tpidrro_el0(std::uint32_t rt) noexcept {
    // MRS Xt, TPIDRRO_EL0: op0=3, op1=3, CRn=13, CRm=0, op2=3
    return 0xD53BD060u | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_msr_fpcr(std::uint32_t rt) noexcept {
    return 0xD51B4400u | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_mrs_fpcr(std::uint32_t rt) noexcept {
    return 0xD53B4400u | (rt & 0x1Fu);
}

constexpr std::uint32_t encode_fmov_d_from_x(std::uint32_t rd, std::uint32_t rn) noexcept {
    return 0x9E670000u | ((rn & 0x1Fu) << 5u) | (rd & 0x1Fu);
}

constexpr std::uint32_t encode_fmov_x_from_d(std::uint32_t rd, std::uint32_t rn) noexcept {
    return 0x9E660000u | ((rn & 0x1Fu) << 5u) | (rd & 0x1Fu);
}

constexpr std::uint32_t encode_stp_d(std::uint32_t rt1, std::uint32_t rt2, std::uint32_t rn, std::int32_t imm7_scaled) noexcept {
    return 0x6D000000u | ((static_cast<std::uint32_t>(imm7_scaled) & 0x7Fu) << 15u) |
           ((rt2 & 0x1Fu) << 10u) | ((rn & 0x1Fu) << 5u) | (rt1 & 0x1Fu);
}

constexpr std::uint32_t encode_ldp_d(std::uint32_t rt1, std::uint32_t rt2, std::uint32_t rn, std::int32_t imm7_scaled) noexcept {
    return 0x6D400000u | ((static_cast<std::uint32_t>(imm7_scaled) & 0x7Fu) << 15u) |
           ((rt2 & 0x1Fu) << 10u) | ((rn & 0x1Fu) << 5u) | (rt1 & 0x1Fu);
}

PacKeyRing make_distinct_keyring(std::uint64_t seed) noexcept {
    PacKeyRing kr{};
    kr.apia = {seed ^ 0x1111111111111111ULL, seed ^ 0x2222222222222222ULL};
    kr.apib = {seed ^ 0x3333333333333333ULL, seed ^ 0x4444444444444444ULL};
    kr.apda = {seed ^ 0x5555555555555555ULL, seed ^ 0x6666666666666666ULL};
    kr.apdb = {seed ^ 0x7777777777777777ULL, seed ^ 0x8888888888888888ULL};
    kr.apga = {seed ^ 0x9999999999999999ULL, seed ^ 0xAAAAAAAAAAAAAAAAULL};
    return kr;
}

// ----------------------------------------------------------------------------
// Group 1: SmpCoreState & smp_snapshot_format PSTATE.PAN Round-Trip
// ----------------------------------------------------------------------------
void test_group_1_pstate_pan() {
    std::cout << "[Group 1] SmpCoreState & smp_snapshot_format PSTATE.PAN...\n";

    SmpCoreState s1;
    TEST_CHECK(!s1.pstate_pan, "Default pstate_pan is false");

    s1.pstate_pan = true;
    s1.reset(0, CoreLifecycleState::Runnable);
    TEST_CHECK(!s1.pstate_pan, "reset() clears pstate_pan to false");

    CPU cpu;
    cpu.set_pstate_pan(true);
    s1.capture_from_cpu(cpu);
    TEST_CHECK(s1.pstate_pan, "capture_from_cpu captures pstate_pan=true");

    CPU cpu_restored;
    cpu_restored.set_pstate_pan(false);
    s1.apply_to_cpu(cpu_restored);
    TEST_CHECK(cpu_restored.get_pstate_pan(), "apply_to_cpu restores pstate_pan=true");

    SmpCoreState s2 = s1;
    s2.pstate_pan = false;
    TEST_CHECK(s1 != s2, "operator== distinguishes pstate_pan");
    TEST_CHECK(s1.compute_canonical_hash() != s2.compute_canonical_hash(),
               "compute_canonical_hash is sensitive to pstate_pan");

    const std::vector<std::uint8_t> payload_true = serialize_core_architectural_state(s1);
    TEST_CHECK(payload_true.size() == kCoreArchPayloadSize,
               "Serialized payload size unchanged (kCoreArchPayloadSize)");

    SmpCoreState deser_true;
    const auto res_true = deserialize_core_architectural_state(payload_true.data(), payload_true.size(), deser_true);
    TEST_CHECK(res_true.success && deser_true.pstate_pan,
               "deserialize_core_architectural_state restores pstate_pan=true");
    TEST_CHECK(deser_true == s1 && deser_true.compute_canonical_hash() == s1.compute_canonical_hash(),
               "Round-trip SmpCoreState equality & canonical hash match for pstate_pan=true");

    const std::vector<std::uint8_t> payload_false = serialize_core_architectural_state(s2);
    SmpCoreState deser_false;
    deser_false.pstate_pan = true;
    const auto res_false = deserialize_core_architectural_state(payload_false.data(), payload_false.size(), deser_false);
    TEST_CHECK(res_false.success && !deser_false.pstate_pan,
               "deserialize_core_architectural_state restores pstate_pan=false");
}

// ----------------------------------------------------------------------------
// Group 2: 2-Core SMPCluster Per-Core State, Snapshot/Restore & ReplayStateHash
// ----------------------------------------------------------------------------
void test_group_2_smp_snapshot_and_replay_hash() {
    std::cout << "[Group 2] 2-Core SMPCluster Snapshot/Restore & ReplayStateHash...\n";

    constexpr std::size_t kRamSize = 0x40000;
    const PacKeyRing kr0 = make_distinct_keyring(0xA000000000000001ULL);
    const PacKeyRing kr1 = make_distinct_keyring(0xB000000000000002ULL);
    constexpr std::uint64_t kCpuData0 = 0xFFFF800000011000ULL;
    constexpr std::uint64_t kCpuData1 = 0xFFFF800000022000ULL;
    constexpr std::uint64_t kTpidrro0 = 0x0000000100001000ULL;
    constexpr std::uint64_t kTpidrro1 = 0x0000000200002000ULL;

    auto setup_cluster = [&](SMPCluster& cluster) {
        Memory& mem = cluster.get_memory();
        CPU& c0 = cluster.get_core(0);
        CPU& c1 = cluster.get_core(1);

        for (std::size_t idx = 0; idx < 2; ++idx) {
            CPU& c = cluster.get_core(idx);
            c.set_current_el(1);
            c.set_sctlr_el1(1ULL << 31u); // Enable EnIA for PACIASP/RETAA
            c.set_sp_sel(true);
        }

        c0.set_tpidr_el1(kCpuData0);
        auto write_prog = [&](std::uint64_t base) {
            mem.write_u32(base + 0,  encode_mrs_tpidr_el1(2));
            mem.write_u32(base + 4,  encode_str_x(2, 1, 0));
            mem.write_u32(base + 8,  encode_mrs_tpidrro_el0(3));
            mem.write_u32(base + 12, encode_str_x(3, 1, 1));
            mem.write_u32(base + 16, kInsnHlt0);
        };
        write_prog(0x2000ULL);
        write_prog(0x3000ULL);

        cluster.initialize_core(0, 0x2000ULL);
        cluster.start_secondary_core(1, 0x3000ULL);

        c0.set_tpidr_el1(kCpuData0);
        c0.set_tpidrro_el0(kTpidrro0);
        c0.set_pac_keyring(kr0);
        c0.set_pstate_pan(true);
        c0.set_sp_el1(0x10000ULL);
        c0.write_register(1, 0x18000ULL);

        c1.set_tpidr_el1(kCpuData1);
        c1.set_tpidrro_el0(kTpidrro1);
        c1.set_pac_keyring(kr1);
        c1.set_pstate_pan(false);
        c1.set_sp_el1(0x12000ULL);
        c1.write_register(1, 0x19000ULL);
    };

    // --- 2A: run_deterministic + SnapshotManager (.wsnap v3) ---
    SMPCluster det_cluster(2, kRamSize);
    setup_cluster(det_cluster);
    const std::size_t det_retired = det_cluster.run_deterministic(100);
    TEST_CHECK(det_retired == 10, "run_deterministic retired 10 instructions across 2 cores");
    TEST_CHECK(det_cluster.get_memory().read_u64(0x18000ULL) == kCpuData0, "Core 0 wrote distinct TPIDR_EL1");
    TEST_CHECK(det_cluster.get_memory().read_u64(0x18008ULL) == kTpidrro0, "Core 0 wrote distinct TPIDRRO_EL0");
    TEST_CHECK(det_cluster.get_memory().read_u64(0x19000ULL) == kCpuData1, "Core 1 wrote distinct TPIDR_EL1");
    TEST_CHECK(det_cluster.get_memory().read_u64(0x19008ULL) == kTpidrro1, "Core 1 wrote distinct TPIDRRO_EL0");

    const ReplayComponentHashes det_h0 = ReplayStateHash::compute_state_hashes(
        det_cluster.get_core(0), det_cluster.get_memory(), &det_cluster.get_virtual_time(), &det_cluster.get_gic());
    const ReplayComponentHashes det_h1 = ReplayStateHash::compute_state_hashes(
        det_cluster.get_core(1), det_cluster.get_memory(), &det_cluster.get_virtual_time(), &det_cluster.get_gic());

    SnapshotRestoreContext cap_ctx{};
    cap_ctx.primary_cpu = &det_cluster.get_core(0);
    cap_ctx.secondary_cpus = {&det_cluster.get_core(1)};
    cap_ctx.memory = &det_cluster.get_memory();
    cap_ctx.virtual_time = &det_cluster.get_virtual_time();
    cap_ctx.gic = &det_cluster.get_gic();

    std::vector<std::uint8_t> wsnap_buf;
    const auto wsnap_cap = SnapshotManager::capture_to_buffer(cap_ctx, wsnap_buf);
    TEST_CHECK(wsnap_cap.success && !wsnap_buf.empty(), "SnapshotManager (.wsnap v3) capture succeeded");

    SMPCluster restored_det(2, kRamSize);
    SnapshotRestoreContext rst_ctx{};
    rst_ctx.primary_cpu = &restored_det.get_core(0);
    rst_ctx.secondary_cpus = {&restored_det.get_core(1)};
    rst_ctx.memory = &restored_det.get_memory();
    rst_ctx.virtual_time = &restored_det.get_virtual_time();
    rst_ctx.gic = &restored_det.get_gic();

    const auto wsnap_rst = restore_snapshot_from_buffer(wsnap_buf.data(), wsnap_buf.size(), rst_ctx);
    TEST_CHECK(wsnap_rst.success, "SnapshotManager (.wsnap v3) restore succeeded");

    const ReplayComponentHashes rst_h0 = ReplayStateHash::compute_state_hashes(
        restored_det.get_core(0), restored_det.get_memory(), &restored_det.get_virtual_time(), &restored_det.get_gic());
    const ReplayComponentHashes rst_h1 = ReplayStateHash::compute_state_hashes(
        restored_det.get_core(1), restored_det.get_memory(), &restored_det.get_virtual_time(), &restored_det.get_gic());

    TEST_CHECK(det_h0 == rst_h0, "ReplayStateHash core 0 matches after .wsnap v3 restore");
    TEST_CHECK(det_h1 == rst_h1, "ReplayStateHash core 1 matches after .wsnap v3 restore");
    TEST_CHECK(restored_det.get_core(0).get_pstate_pan() && !restored_det.get_core(1).get_pstate_pan(),
               ".wsnap v3 restore preserved per-core PAN");
    TEST_CHECK(restored_det.get_core(0).get_pac_keyring().apia == kr0.apia &&
               restored_det.get_core(1).get_pac_keyring().apia == kr1.apia,
               ".wsnap v3 restore preserved per-core PAC keys");

    // --- 2B: run_parallel + SmpSnapshotManager ---
    SMPCluster par_cluster(2, kRamSize);
    setup_cluster(par_cluster);
    par_cluster.start_parallel();
    const std::size_t par_retired = par_cluster.run_parallel(100);
    par_cluster.stop_parallel();
    TEST_CHECK(par_retired == 10, "run_parallel retired 10 instructions across 2 cores");

    auto shared_mem = std::make_shared<SmpSharedMemory>(par_cluster.get_memory().size(), 2);
    std::copy_n(par_cluster.get_memory().raw_data(), par_cluster.get_memory().size(),
                shared_mem->raw_memory().raw_data());
    SmpScheduler sched_src(shared_mem, 2, 1000);
    auto cpu0_ptr = std::make_shared<CPU>();
    auto cpu1_ptr = std::make_shared<CPU>();
    SmpCoreState st0, st1;
    st0.capture_from_cpu(par_cluster.get_core(0));
    st1.capture_from_cpu(par_cluster.get_core(1));
    st0.apply_to_cpu(*cpu0_ptr);
    st1.apply_to_cpu(*cpu1_ptr);
    sched_src.register_core(0, cpu0_ptr, st0.lifecycle);
    sched_src.register_core(1, cpu1_ptr, st1.lifecycle);
    // register_core resets slot.state; re-apply captured ARM64e state after registration
    sched_src.get_slot(0).state = st0;
    sched_src.get_slot(1).state = st1;
    st0.apply_to_cpu(*cpu0_ptr);
    st1.apply_to_cpu(*cpu1_ptr);

    std::vector<std::uint8_t> smp_buf;
    const auto smp_cap = SmpSnapshotManager::capture_to_buffer(sched_src, smp_buf);
    TEST_CHECK(smp_cap.success && !smp_buf.empty(), "SmpSnapshotManager capture succeeded");

    auto shared_mem_dst = std::make_shared<SmpSharedMemory>(kRamSize, 2);
    SmpScheduler sched_dst(shared_mem_dst, 2, 1000);
    sched_dst.register_core(0, std::make_shared<CPU>(), CoreLifecycleState::Halted);
    sched_dst.register_core(1, std::make_shared<CPU>(), CoreLifecycleState::Halted);

    const auto smp_rst = SmpSnapshotManager::restore_from_buffer(smp_buf.data(), smp_buf.size(), sched_dst);
    TEST_CHECK(smp_rst.success, "SmpSnapshotManager restore succeeded");

    const ReplayComponentHashes smp_src_h0 = ReplayStateHash::compute_state_hashes(*cpu0_ptr, shared_mem->raw_memory());
    const ReplayComponentHashes smp_src_h1 = ReplayStateHash::compute_state_hashes(*cpu1_ptr, shared_mem->raw_memory());
    const ReplayComponentHashes smp_dst_h0 = ReplayStateHash::compute_state_hashes(
        *sched_dst.get_slot(0).cpu, shared_mem_dst->raw_memory());
    const ReplayComponentHashes smp_dst_h1 = ReplayStateHash::compute_state_hashes(
        *sched_dst.get_slot(1).cpu, shared_mem_dst->raw_memory());

    TEST_CHECK(smp_src_h0 == smp_dst_h0 && smp_src_h1 == smp_dst_h1,
               "ReplayStateHash matches for both cores after SmpSnapshotManager restore");
    if (!sched_dst.get_slot(0).cpu->get_pstate_pan() || sched_dst.get_slot(1).cpu->get_pstate_pan()) {
        std::cerr << "[DIAG PAN] par_c0=" << par_cluster.get_core(0).get_pstate_pan()
                  << " st0=" << st0.pstate_pan
                  << " dst_state0=" << sched_dst.get_slot(0).state.pstate_pan
                  << " dst_cpu0=" << sched_dst.get_slot(0).cpu->get_pstate_pan() << "\n";
    }
    TEST_CHECK(sched_dst.get_slot(0).cpu->get_pstate_pan() && !sched_dst.get_slot(1).cpu->get_pstate_pan(),
               "SmpSnapshotManager restore preserved per-core PAN");
}

// ----------------------------------------------------------------------------
// Group 3: LDXR/STXR + LSE CAS/LDADD + SEV/WFE + PACIASP/RETAA/FPCR/d8-d15
// ----------------------------------------------------------------------------
void test_group_3_atomics_wfe_and_arm64e_context() {
    std::cout << "[Group 3] LDXR/STXR, LSE CAS/LDADD, SEV/WFE, PACIASP/RETAA/FPCR/d8-d15...\n";

    // --- 3A: LDXR / STXR Spinlock Contention ---
    {
        SMPCluster cluster(2, 0x40000);
        Memory& mem = cluster.get_memory();
        CPU& c0 = cluster.get_core(0);
        CPU& c1 = cluster.get_core(1);
        c0.set_current_el(1);
        c1.set_current_el(1);

        constexpr std::uint64_t kLockAddr = 0x8000ULL;
        mem.write_u64(kLockAddr, 0ULL);

        // Core 0: LDXR X0, [X1]; STXR W2, X3, [X1]
        mem.write_u32(0x1000ULL, encode_ldxr_x(0, 1));
        mem.write_u32(0x1004ULL, encode_stxr_x(2, 3, 1));
        c0.set_program_counter(0x1000ULL);
        c0.write_register(1, kLockAddr);
        c0.write_register(3, 1ULL);

        // Core 1: LDXR X0, [X1]; STXR W2, X3, [X1]
        mem.write_u32(0x2000ULL, encode_ldxr_x(0, 1));
        mem.write_u32(0x2004ULL, encode_stxr_x(2, 3, 1));
        c1.set_program_counter(0x2000ULL);
        c1.write_register(1, kLockAddr);
        c1.write_register(3, 2ULL);

        c0.step(mem); // Core 0 acquires reservation
        c1.step(mem); // Core 1 also acquires reservation
        c0.step(mem); // Core 0 STXR succeeds (status 0) and invalidates Core 1
        c1.step(mem); // Core 1 STXR must fail (status 1)

        TEST_CHECK(c0.read_register(2) == 0ULL, "Core 0 STXR succeeded");
        TEST_CHECK(c1.read_register(2) == 1ULL, "Core 1 STXR failed due to Core 0 store");
        TEST_CHECK(mem.read_u64(kLockAddr) == 1ULL, "Lock holds Core 0 owner value");
    }

    // --- 3B: LSE CAS Spinlock + LSE LDADD Contention under run_deterministic & run_parallel ---
    for (int mode = 0; mode < 2; ++mode) {
        SMPCluster cluster(2, 0x40000);
        Memory& mem = cluster.get_memory();

        constexpr std::uint64_t kCasLockAddr = 0x8100ULL;
        constexpr std::uint64_t kProtectedCounterAddr = 0x8108ULL;
        constexpr std::uint64_t kLdaddCounterAddr = 0x8110ULL;
        constexpr std::uint64_t kIterations = 25;

        mem.write_u64(kCasLockAddr, 0ULL);
        mem.write_u64(kProtectedCounterAddr, 0ULL);
        mem.write_u64(kLdaddCounterAddr, 0ULL);

        // Program per core:
        // X10 = kCasLockAddr, X11 = kProtectedCounterAddr, X12 = kLdaddCounterAddr, X13 = kIterations
        // loop:
        //   0x00: MOVZ X0, #0          (expected = 0)
        //   0x04: MOVZ X1, #1          (desired = 1)
        //   0x08: CAS X0, X1, [X10]    (try lock; old value -> X0)
        //   0x0C: CBNZ X0, -0x0C       (retry at 0x00 if X0 != 0)
        //   0x10: LDR X2, [X11]
        //   0x14: ADD X2, X2, #1
        //   0x18: STR X2, [X11]
        //   0x1C: DMB ISH
        //   0x20: STR XZR, [X10]       (unlock: XZR = 31)
        //   0x24: MOVZ X4, #1
        //   0x28: LDADD X4, X5, [X12]  (atomic add)
        //   0x2C: SUB X13, X13, #1
        //   0x30: CBNZ X13, -0x30      (loop back to 0x00)
        //   0x34: HLT #0
        auto write_lse_worker = [&](std::uint64_t base) {
            mem.write_u32(base + 0x00, encode_movz(0, 0));
            mem.write_u32(base + 0x04, encode_movz(1, 1));
            mem.write_u32(base + 0x08, encode_cas_x(0, 1, 10));
            mem.write_u32(base + 0x0C, encode_cbnz_x(0, -0x0C));
            mem.write_u32(base + 0x10, encode_ldr_x(2, 11, 0));
            mem.write_u32(base + 0x14, encode_add_imm(2, 2, 1));
            mem.write_u32(base + 0x18, encode_str_x(2, 11, 0));
            mem.write_u32(base + 0x1C, kInsnDmbIsh);
            mem.write_u32(base + 0x20, encode_str_x(31, 10, 0));
            mem.write_u32(base + 0x24, encode_movz(4, 1));
            mem.write_u32(base + 0x28, encode_ldadd_x(4, 5, 12));
            mem.write_u32(base + 0x2C, encode_sub_imm(13, 13, 1));
            mem.write_u32(base + 0x30, encode_cbnz_x(13, -0x30));
            mem.write_u32(base + 0x34, kInsnHlt0);
        };

        write_lse_worker(0x2000ULL);
        write_lse_worker(0x3000ULL);

        cluster.initialize_core(0, 0x2000ULL);
        cluster.start_secondary_core(1, 0x3000ULL);
        for (std::size_t idx = 0; idx < 2; ++idx) {
            CPU& c = cluster.get_core(idx);
            c.set_current_el(1);
            c.write_register(10, kCasLockAddr);
            c.write_register(11, kProtectedCounterAddr);
            c.write_register(12, kLdaddCounterAddr);
            c.write_register(13, kIterations);
        }

        if (mode == 0) {
            cluster.run_deterministic(50000);
        } else {
            cluster.start_parallel();
            cluster.run_parallel(50000);
            cluster.stop_parallel();
        }

        const std::string tag = (mode == 0) ? "deterministic" : "parallel";
        TEST_CHECK(mem.read_u64(kProtectedCounterAddr) == kIterations * 2,
                   "LSE CAS spinlock protected counter exact (" + tag + ")");
        TEST_CHECK(mem.read_u64(kLdaddCounterAddr) == kIterations * 2,
                   "LSE LDADD atomic counter exact (" + tag + ")");
    }

    // --- 3C: SEV / WFE Cross-Core Wake ---
    {
        SMPCluster cluster(2, 0x40000);
        Memory& mem = cluster.get_memory();
        CPU& c0 = cluster.get_core(0);
        CPU& c1 = cluster.get_core(1);
        c0.set_current_el(1);
        c1.set_current_el(1);

        constexpr std::uint64_t kWakeFlagAddr = 0x8200ULL;
        mem.write_u64(kWakeFlagAddr, 0ULL);

        // Core 1: WFE; MOVZ X0, #0xCAFE; STR X0, [X1]; HLT #0
        mem.write_u32(0x3000ULL, kInsnWfe);
        mem.write_u32(0x3004ULL, encode_movz(0, 0xCAFEu));
        mem.write_u32(0x3008ULL, encode_str_x(0, 1, 0));
        mem.write_u32(0x300CULL, kInsnHlt0);
        cluster.start_secondary_core(1, 0x3000ULL);
        c1.set_current_el(1);
        c1.set_architectural_exceptions(true);
        c1.write_register(1, kWakeFlagAddr);

        // Step Core 1 into WFE
        c1.step(mem);
        TEST_CHECK(c1.is_waiting_for_event(), "Core 1 entered WFE state");
        TEST_CHECK(mem.read_u64(kWakeFlagAddr) == 0ULL, "Core 1 has not written wake flag yet");

        // Core 0: SEV; HLT #0
        mem.write_u32(0x2000ULL, kInsnSev);
        mem.write_u32(0x2004ULL, kInsnHlt0);
        cluster.initialize_core(0, 0x2000ULL);
        c0.set_current_el(1);
        c0.set_architectural_exceptions(true);

        cluster.run_deterministic(100);
        TEST_CHECK(!c1.is_waiting_for_event(), "Core 1 woken by Core 0 SEV");
        TEST_CHECK(mem.read_u64(kWakeFlagAddr) == 0xCAFEULL, "Core 1 completed post-WFE store");
    }

    // --- 3D: PACIASP / RETAA / FPCR / d8-d15 Context Preservation ---
    {
        SMPCluster cluster(1, 0x40000);
        Memory& mem = cluster.get_memory();
        CPU& c0 = cluster.get_core(0);
        c0.set_current_el(1);
        c0.set_sctlr_el1(1ULL << 31u); // EnIA
        c0.set_sp_sel(true);
        c0.set_sp_el1(0x14000ULL);
        c0.set_pac_keyring(make_distinct_keyring(0xC000000000000003ULL));

        // Caller at 0x2000:
        //   0x00: MOVZ X0, #0x1234
        //   0x04: FMOV D8, X0
        //   0x08: MOVZ X1, #0x0040       (FPCR FZ bit / custom bits)
        //   0x0C: MSR FPCR, X1
        //   0x10: BL +0x100              (call callee at 0x2110)
        //   0x14: FMOV X2, D8
        //   0x18: MRS X3, FPCR
        //   0x1C: HLT #0
        mem.write_u32(0x2000ULL, encode_movz(0, 0x1234u));
        mem.write_u32(0x2004ULL, encode_fmov_d_from_x(8, 0));
        mem.write_u32(0x2008ULL, encode_movz(1, 0x0040u, 1)); // 0x00400000 (FZ bit 24? 0x0040<<16 = 0x400000)
        mem.write_u32(0x200CULL, encode_msr_fpcr(1));
        mem.write_u32(0x2010ULL, encode_bl(0x100));
        mem.write_u32(0x2014ULL, encode_fmov_x_from_d(2, 8));
        mem.write_u32(0x2018ULL, encode_mrs_fpcr(3));
        mem.write_u32(0x201CULL, kInsnHlt0);

        // Callee at 0x2110:
        //   0x00: PACIASP
        //   0x04: SUB SP, SP, #16
        //   0x08: STP D8, D9, [SP, #0]
        //   0x0C: MOVZ X4, #0x9999
        //   0x10: FMOV D8, X4            (clobber D8 inside callee)
        //   0x14: LDP D8, D9, [SP, #0]
        //   0x18: ADD SP, SP, #16
        //   0x1C: RETAA
        mem.write_u32(0x2110ULL, kInsnPaciasp);
        mem.write_u32(0x2114ULL, encode_sub_imm(31, 31, 16));
        mem.write_u32(0x2118ULL, encode_stp_d(8, 9, 31, 0));
        mem.write_u32(0x211CULL, encode_movz(4, 0x9999u));
        mem.write_u32(0x2120ULL, encode_fmov_d_from_x(8, 4));
        mem.write_u32(0x2124ULL, encode_ldp_d(8, 9, 31, 0));
        mem.write_u32(0x2128ULL, encode_add_imm(31, 31, 16));
        mem.write_u32(0x212CULL, kInsnRetaa);

        cluster.initialize_core(0, 0x2000ULL);
        c0.set_current_el(1);
        c0.set_sctlr_el1(1ULL << 31u); // EnIA
        c0.set_cpacr_el1(3ULL << 20u); // FPEN
        c0.set_sp_sel(true);
        c0.set_sp_el1(0x14000ULL);
        c0.set_pac_keyring(make_distinct_keyring(0xC000000000000003ULL));
        const std::size_t retired = cluster.run_deterministic(100);

        TEST_CHECK(retired == 16, "Caller+Callee retired 16 instructions via PACIASP/RETAA");
        TEST_CHECK(c0.read_register(2) == 0x1234ULL, "Callee-saved D8 preserved across PACIASP/RETAA");
        TEST_CHECK(c0.read_register(3) == 0x00400000ULL, "FPCR preserved across PACIASP/RETAA");
        TEST_CHECK(!c0.get_pac().has_fault(), "No PAC fault on valid PACIASP/RETAA return");
    }
}

} // namespace

int main() {
    std::cout << "=== Stage 285: ARM64e Architecture, SMP & Replay Conformance Tests ===\n";

    test_group_1_pstate_pan();
    test_group_2_smp_snapshot_and_replay_hash();
    test_group_3_atomics_wfe_and_arm64e_context();

    std::cout << "Summary: " << g_checks_passed << " passed, " << g_checks_failed << " failed.\n";
    return (g_checks_failed == 0) ? 0 : 1;
}
