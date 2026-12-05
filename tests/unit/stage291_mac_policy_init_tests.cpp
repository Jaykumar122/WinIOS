#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::loader;

constexpr std::uint64_t kPanicStubVa = 0x00780100ULL;
constexpr std::uint64_t kL2TableVa   = 0x007E0000ULL;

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

void enable_16k_identity_mmu(CPU& cpu, Memory& mem) {
    mem.write_u64(kL2TableVa, 0x0000000000000401ULL);
    cpu.set_mair_el1(0x00000000000000FFULL);
    cpu.set_tcr_el1((2ULL << 14u) | 28ULL);
    cpu.set_ttbr0_el1(kL2TableVa);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

XnuStepExecutionReport run_call(CPU& cpu, Memory& mem, std::uint64_t entry, std::uint64_t max_steps) {
    cpu.write_register(30, XnuContinuationSchedulerRunner::kSentinelReturnVa);
    return XnuContinuationSchedulerRunner::run_bounded(
        cpu, mem, entry, XnuContinuationSchedulerRunner::kSentinelReturnVa, max_steps, {kPanicStubVa});
}

void test_mac_policy_init_and_lifecycle() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c291_closure = true;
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
    check(staged, ("C291 staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    // 1. Verify genuine MAC Framework symbols from security/mac_base.o
    std::uint64_t mac_init_va = 0, mac_initmach_va = 0, mac_initbsd_va = 0;
    std::uint64_t mac_reg_va = 0, mac_unreg_va = 0, mac_list_va = 0;
    std::uint64_t mac_lbl_list_va = 0, mac_slbl_list_va = 0, mac_late_va = 0;
    std::uint64_t mac_busy_cond_va = 0, mac_unbusy_va = 0;
    check(link.find_symbol_va("_mac_policy_init", mac_init_va), "MAC: _mac_policy_init resolved");
    check(link.find_symbol_va("_mac_policy_initmach", mac_initmach_va), "MAC: _mac_policy_initmach resolved");
    check(link.find_symbol_va("_mac_policy_initbsd", mac_initbsd_va), "MAC: _mac_policy_initbsd resolved");
    check(link.find_symbol_va("_mac_policy_register", mac_reg_va), "MAC: _mac_policy_register resolved");
    check(link.find_symbol_va("_mac_policy_unregister", mac_unreg_va), "MAC: _mac_policy_unregister resolved");
    check(link.find_symbol_va("_mac_policy_list", mac_list_va), "MAC: _mac_policy_list resolved");
    check(link.find_symbol_va("_mac_label_element_list", mac_lbl_list_va), "MAC: _mac_label_element_list resolved");
    check(link.find_symbol_va("_mac_static_label_element_list", mac_slbl_list_va), "MAC: _mac_static_label_element_list resolved");
    check(link.find_symbol_va("_mac_late", mac_late_va), "MAC: _mac_late resolved");
    check(link.find_symbol_va("_mac_policy_list_conditional_busy", mac_busy_cond_va), "MAC: _mac_policy_list_conditional_busy resolved");
    check(link.find_symbol_va("_mac_policy_list_unbusy", mac_unbusy_va), "MAC: _mac_policy_list_unbusy resolved");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu, mem);

    // Execute _kernel_startup_bootstrap() so lock groups & mac_policy_mtx are initialized,
    // and initialize g_boot_waitq via genuine _waitq_init(g_boot_waitq, WQT_QUEUE=1, SYNC_POLICY_FIFO=0)
    std::uint64_t ks_bs_va = 0, boot_wq_va = 0, wq_init_va = 0;
    check(link.find_symbol_va("_kernel_startup_bootstrap", ks_bs_va), "MAC: _kernel_startup_bootstrap resolved");
    check(link.find_symbol_va("_g_boot_waitq", boot_wq_va), "MAC: _g_boot_waitq resolved");
    check(link.find_symbol_va("_waitq_init", wq_init_va), "MAC: _waitq_init resolved");
    const auto r_ks = run_call(cpu, mem, ks_bs_va, 500000u);
    check(r_ks.completed, "MAC: _kernel_startup_bootstrap completed (locks initialized)");
    cpu.write_register(0, boot_wq_va);
    cpu.write_register(1, 1u); // WQT_QUEUE
    cpu.write_register(2, 0u); // SYNC_POLICY_FIFO
    const auto r_wqi = run_call(cpu, mem, wq_init_va, 10000u);
    check(r_wqi.completed, "MAC: genuine _waitq_init(&g_boot_waitq, WQT_QUEUE, SYNC_POLICY_FIFO) completed");

    // 2. Execute genuine _mac_policy_init() -> verify struct mac_policy_list fields
    // struct mac_policy_list (arm64 LP64):
    //   +0x00 numloaded (u32), +0x04 max (u32), +0x08 maxindex (u32),
    //   +0x0C staticmax (u32), +0x10 chunks (u32), +0x14 freehint (u32),
    //   +0x18 entries (ptr)
    const auto r_init = run_call(cpu, mem, mac_init_va, 50000u);
    check(r_init.completed, "MAC: genuine _mac_policy_init completed");
    const std::uint32_t numloaded = mem.read_u32(mac_list_va + 0x00ULL);
    const std::uint32_t max_cnt   = mem.read_u32(mac_list_va + 0x04ULL);
    const std::uint32_t maxindex  = mem.read_u32(mac_list_va + 0x08ULL);
    const std::uint32_t staticmax = mem.read_u32(mac_list_va + 0x0CULL);
    const std::uint32_t chunks    = mem.read_u32(mac_list_va + 0x10ULL);
    const std::uint32_t freehint  = mem.read_u32(mac_list_va + 0x14ULL);
    const std::uint64_t entries   = mem.read_u64(mac_list_va + 0x18ULL);

    check(numloaded == 0u, "MAC: numloaded == 0 after _mac_policy_init");
    check(max_cnt == 8u, "MAC: max == 8 (MAC_POLICY_LIST_CHUNKSIZE)");
    check(maxindex == 0u, "MAC: maxindex == 0");
    check(staticmax == 0u, "MAC: staticmax == 0");
    check(chunks == 1u, "MAC: chunks == 1");
    check(freehint == 0u, "MAC: freehint == 0");
    check(entries != 0ULL && entries < cfg.ram_size_bytes, "MAC: mac_policy_list.entries allocated in guest RAM");
    check(mem.read_u64(entries) == 0ULL, "MAC: entries[0].mpc == NULL (empty policy list)");
    check(mem.read_u64(mac_lbl_list_va) == 0ULL, "MAC: mac_label_element_list initialized empty");
    check(mem.read_u64(mac_slbl_list_va) == 0ULL, "MAC: mac_static_label_element_list initialized empty");

    // 3. Empty-policy fast path: mac_policy_list_conditional_busy() must return 0 without acquiring lock
    const auto r_cb0 = run_call(cpu, mem, mac_busy_cond_va, 10000u);
    check(r_cb0.completed && r_cb0.x0 == 0ULL, "MAC: empty-policy conditional_busy returns 0 (lock-free fast path)");

    // 4. Static policy registration before mac_late = 1 (validates genuine _mac_policy_register)
    // Place struct mac_policy_conf + ops + name strings in scratch guest RAM (0x00786000)
    constexpr std::uint64_t kScratch = 0x00786000ULL;
    const auto write_cstr = [&](std::uint64_t va, const char* s) {
        std::size_t i = 0;
        for (; s[i] != '\0'; ++i) {
            mem.write_u8(va + i, static_cast<std::uint8_t>(s[i]));
        }
        mem.write_u8(va + i, 0u);
    };
    const std::uint64_t name1_va = kScratch + 0x000ULL;
    const std::uint64_t full1_va = kScratch + 0x020ULL;
    const std::uint64_t ops1_va  = 0x00788000ULL; // zeroed struct mac_policy_ops (~3 KB, isolated from kScratch)
    const std::uint64_t mpc1_va  = kScratch + 0x200ULL; // struct mac_policy_conf
    const std::uint64_t hnd1_va  = kScratch + 0x280ULL;
    write_cstr(name1_va, "winios_static_test");
    write_cstr(full1_va, "WinIOS Static Test Policy");
    // mac_policy_conf offsets (arm64 LP64):
    // +0x00 mpc_name, +0x08 mpc_fullname, +0x10 mpc_labelnames, +0x18 mpc_labelname_count,
    // +0x20 mpc_ops, +0x28 mpc_loadtime_flags (u32), +0x2C mpc_field_off (ptr @ +0x30), +0x38 mpc_runtime_flags (u32)
    mem.write_u64(mpc1_va + 0x00ULL, name1_va);
    mem.write_u64(mpc1_va + 0x08ULL, full1_va);
    mem.write_u64(mpc1_va + 0x20ULL, ops1_va);
    mem.write_u32(mpc1_va + 0x28ULL, 0u); // static policy (not UNLOADOK)
    mem.write_u32(hnd1_va, 0xFFFFFFFFu);

    cpu.write_register(0, mpc1_va);
    cpu.write_register(1, hnd1_va);
    cpu.write_register(2, 0ULL);
    const auto r_reg1 = run_call(cpu, mem, mac_reg_va, 50000u);
    check(r_reg1.completed && r_reg1.x0 == 0ULL, "MAC: static _mac_policy_register succeeded (0)");
    check(mem.read_u32(hnd1_va) == 0u, "MAC: static handle == 0");
    check(mem.read_u32(mac_list_va + 0x00ULL) == 1u, "MAC: numloaded == 1");
    check(mem.read_u32(mac_list_va + 0x08ULL) == 0u, "MAC: maxindex == 0 (highest index)");
    check(mem.read_u32(mac_list_va + 0x0CULL) == 1u, "MAC: staticmax == 1");
    check((mem.read_u32(mpc1_va + 0x38ULL) & 1u) != 0u, "MAC: MPC_RUNTIME_FLAG_REGISTERED set");

    // Duplicate registration of same mpc_name must return EEXIST (17)
    const std::uint64_t hnd_dup_va = kScratch + 0x290ULL;
    cpu.write_register(0, mpc1_va);
    cpu.write_register(1, hnd_dup_va);
    cpu.write_register(2, 0ULL);
    const auto r_dup = run_call(cpu, mem, mac_reg_va, 50000u);
    check(r_dup.completed && r_dup.x0 == 17ULL, "MAC: duplicate policy name rejected with EEXIST (17)");

    // Unregistering non-UNLOADOK policy must return EBUSY (16)
    cpu.write_register(0, 0u);
    const auto r_unreg1 = run_call(cpu, mem, mac_unreg_va, 50000u);
    check(r_unreg1.completed && r_unreg1.x0 == 16ULL, "MAC: non-UNLOADOK unregister rejected with EBUSY (16)");

    // 5. Execute genuine _mac_policy_initmach() and _mac_policy_initbsd()
    const auto r_im = run_call(cpu, mem, mac_initmach_va, 50000u);
    check(r_im.completed, "MAC: genuine _mac_policy_initmach completed");
    check(mem.read_u32(mac_late_va) == 1u, "MAC: mac_late == 1 after _mac_policy_initmach");

    const auto r_ib = run_call(cpu, mem, mac_initbsd_va, 50000u);
    check(r_ib.completed, "MAC: genuine _mac_policy_initbsd completed");

    // 6. Late policy tests after mac_late == 1:
    //    (a) MPC_LOADTIME_FLAG_NOTLATE (1) rejected with EPERM (1)
    const std::uint64_t name2_va = kScratch + 0x300ULL;
    const std::uint64_t full2_va = kScratch + 0x320ULL;
    const std::uint64_t mpc2_va  = kScratch + 0x380ULL;
    const std::uint64_t hnd2_va  = kScratch + 0x3E0ULL;
    write_cstr(name2_va, "winios_notlate_test");
    write_cstr(full2_va, "WinIOS NotLate Policy");
    mem.write_u64(mpc2_va + 0x00ULL, name2_va);
    mem.write_u64(mpc2_va + 0x08ULL, full2_va);
    mem.write_u64(mpc2_va + 0x20ULL, ops1_va);
    mem.write_u32(mpc2_va + 0x28ULL, 1u); // MPC_LOADTIME_FLAG_NOTLATE
    cpu.write_register(0, mpc2_va);
    cpu.write_register(1, hnd2_va);
    cpu.write_register(2, 0ULL);
    const auto r_notlate = run_call(cpu, mem, mac_reg_va, 50000u);
    check(r_notlate.completed && r_notlate.x0 == 1ULL, "MAC: NOTLATE policy after mac_late rejected with EPERM (1)");

    //    (b) Dynamic unloadable policy (MPC_LOADTIME_FLAG_UNLOADOK = 2) succeeds, increments numloaded, activates conditional_busy, and unregisters cleanly
    const std::uint64_t name3_va = kScratch + 0x400ULL;
    const std::uint64_t full3_va = kScratch + 0x420ULL;
    const std::uint64_t mpc3_va  = kScratch + 0x480ULL;
    const std::uint64_t hnd3_va  = kScratch + 0x4E0ULL;
    write_cstr(name3_va, "winios_dyn_test");
    write_cstr(full3_va, "WinIOS Dynamic Policy");
    mem.write_u64(mpc3_va + 0x00ULL, name3_va);
    mem.write_u64(mpc3_va + 0x08ULL, full3_va);
    mem.write_u64(mpc3_va + 0x20ULL, ops1_va);
    mem.write_u32(mpc3_va + 0x28ULL, 2u); // MPC_LOADTIME_FLAG_UNLOADOK
    cpu.write_register(0, mpc3_va);
    cpu.write_register(1, hnd3_va);
    cpu.write_register(2, 0ULL);
    const auto r_dyn = run_call(cpu, mem, mac_reg_va, 50000u);
    check(r_dyn.completed && r_dyn.x0 == 0ULL, "MAC: dynamic UNLOADOK policy registered");
    check(mem.read_u32(mac_list_va + 0x00ULL) == 2u, "MAC: numloaded == 2");
    check(mem.read_u32(mac_list_va + 0x0CULL) == 1u, "MAC: staticmax remains 1");

    const auto r_cb1 = run_call(cpu, mem, mac_busy_cond_va, 20000u);
    check(r_cb1.completed && r_cb1.x0 == 1ULL, "MAC: conditional_busy returns 1 when dynamic policy active");
    const auto r_ub = run_call(cpu, mem, mac_unbusy_va, 20000u);
    check(r_ub.completed, "MAC: mac_policy_list_unbusy completed");

    const std::uint32_t dyn_handle = mem.read_u32(hnd3_va);
    cpu.write_register(0, dyn_handle);
    const auto r_unreg2 = run_call(cpu, mem, mac_unreg_va, 50000u);
    check(r_unreg2.completed && r_unreg2.x0 == 0ULL, "MAC: dynamic policy unregistered cleanly (0)");
    check(mem.read_u32(mac_list_va + 0x00ULL) == 1u, "MAC: numloaded decremented back to 1");

    // 7. Adversarial panic check: NULL mpc_name triggers upstream panic
    const std::uint64_t mpc_bad_va = kScratch + 0x500ULL;
    mem.write_u64(mpc_bad_va + 0x08ULL, full3_va);
    mem.write_u64(mpc_bad_va + 0x20ULL, ops1_va);
    cpu.write_register(0, mpc_bad_va);
    cpu.write_register(1, hnd3_va);
    cpu.write_register(2, 0ULL);
    const auto r_bad = run_call(cpu, mem, mac_reg_va, 50000u);
    check(r_bad.hit_boundary_halt && r_bad.final_pc == kPanicStubVa, "MAC: NULL mpc_name trapped to upstream panic");

    std::cout << "{\"phase\":\"MAC_POLICY_INIT_C291\",\"numloaded\":" << numloaded
              << ",\"max\":" << max_cnt << ",\"chunks\":" << chunks
              << ",\"entries\":\"0x" << std::hex << entries << std::dec << "\"}\n";
}

} // namespace

int main() {
    test_mac_policy_init_and_lifecycle();
    std::cout << "[stage291_mac_policy_init_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
