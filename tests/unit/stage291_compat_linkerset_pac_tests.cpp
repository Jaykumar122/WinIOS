#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/pointer_auth.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::loader;

constexpr std::uint64_t kPanicStubVa = 0x00780100ULL;
constexpr std::uint64_t kL2TableVa   = 0x007E0000ULL;
constexpr std::uint64_t kStartupEntrySize = 24ULL;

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

void test_compat_reduction_linkerset_and_pac() {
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

    // 1. Verify 12 former c290_startup_zero_ret stubs are now GenuineUpstream
    const char* const now_genuine[] = {
        "_machine_timeout_init", "_compact_id_table_init",
        "_lck_attr_startup_init", "_lck_grp_startup_init",
        "_lck_mtx_startup_init", "_lck_rw_startup_init",
        "_lck_spin_startup_init", "_lck_ticket_startup_init",
        "_usimple_lock_startup_init", "_lck_spin_lock_grp",
        "_kext_alloc_init", "_atm_init",
        "_ipc_kobject_register_startup", "_processor_up"
    };
    for (const char* sym : now_genuine) {
        MachOSymbolEntry se;
        const bool found = link.find_symbol(sym, se);
        check(found && se.classification == SymbolProvenanceClassification::GenuineUpstream, sym);
    }

    // 2. Verify 6 former c290_startup_zero_ret stubs are now WinIOSArchitectural
    const char* const now_arch[] = {
        "_pmap_enter_options", "_pmap_enter_options_addr",
        "_pmap_zero_page", "_csm_address_space_exempt",
        "_current_task_early", "_pmap_init"
    };
    for (const char* sym : now_arch) {
        MachOSymbolEntry se;
        const bool found = link.find_symbol(sym, se);
        check(found && se.classification == SymbolProvenanceClassification::WinIOSArchitectural, sym);
    }

    // 3. Verify genuine _pmap_zero_page, _csm_address_space_exempt, _pmap_enter_options, _current_task_early behavior
    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu, mem);

    // _pmap_zero_page(pn = 0x210 -> PA 0x00840000)
    constexpr std::uint64_t kZeroTestPa = 0x00840000ULL;
    mem.write_u64(kZeroTestPa, 0xDEADBEEFCAFEBABEULL);
    mem.write_u64(kZeroTestPa + 0x3FF8ULL, 0x123456789ABCDEF0ULL);
    std::uint64_t zp_va = 0, csm_va = 0, peo_va = 0, cte_va = 0;
    check(link.find_symbol_va("_pmap_zero_page", zp_va), "find _pmap_zero_page");
    check(link.find_symbol_va("_csm_address_space_exempt", csm_va), "find _csm_address_space_exempt");
    check(link.find_symbol_va("_pmap_enter_options", peo_va), "find _pmap_enter_options");
    check(link.find_symbol_va("_current_task_early", cte_va), "find _current_task_early");

    cpu.write_register(0, 0x210ULL);
    const auto r_zp = run_call(cpu, mem, zp_va, 10000u);
    check(r_zp.completed, "Arch: _pmap_zero_page completed");
    check(mem.read_u64(kZeroTestPa) == 0ULL && mem.read_u64(kZeroTestPa + 0x3FF8ULL) == 0ULL,
          "Arch: _pmap_zero_page cleared full 16 KiB page");

    // _csm_address_space_exempt: non-kernel pmap must return KERN_NOT_SUPPORTED (46), kernel_pmap returns 0
    cpu.write_register(0, 0x00999000ULL);
    const auto r_csm_user = run_call(cpu, mem, csm_va, 1000u);
    check(r_csm_user.completed && r_csm_user.x0 == 46ULL, "Arch: _csm_address_space_exempt rejects non-kernel pmap (46)");
    cpu.write_register(0, 0x00782400ULL);
    const auto r_csm_kern = run_call(cpu, mem, csm_va, 1000u);
    check(r_csm_kern.completed && r_csm_kern.x0 == 0ULL, "Arch: _csm_address_space_exempt allows kernel_pmap (0)");

    // _pmap_enter_options(kernel_pmap, 0x00804000, 0x201, VM_PROT_READ) -> writes RO + NX L3 PTE
    cpu.write_register(0, 0x00782400ULL);
    cpu.write_register(1, 0x00804000ULL);
    cpu.write_register(2, 0x201ULL);
    cpu.write_register(3, 1ULL);
    const auto r_peo = run_call(cpu, mem, peo_va, 1000u);
    check(r_peo.completed && r_peo.x0 == 0ULL, "Arch: _pmap_enter_options completed");
    const std::uint64_t pte_ro = mem.read_u64(0x00784000ULL + ((0x00804000ULL >> 14u) & 0x7FFu) * 8ULL);
    check((pte_ro & 0x3u) == 0x3u && (pte_ro & 0x80ULL) != 0ULL && ((pte_ro >> 53u) & 0x3u) == 0x3u,
          "Arch: _pmap_enter_options wrote real L3 PTE (Valid, AP[2]=1, UXN|PXN=1)");

    // _current_task_early: returns 0 when t_tro == NULL
    const auto r_cte = run_call(cpu, mem, cte_va, 1000u);
    check(r_cte.completed && r_cte.x0 == 0ULL, "Arch: _current_task_early returns 0 when t_tro == NULL");

    // 4. Verify ALL __BOOTDATA,__init_entry_set entries (now including entry[57..59] _ipc_kobject_register_startup!)
    std::uint64_t init_start_va = 0, init_end_va = 0;
    check(link.find_symbol_va("section$start$__BOOTDATA$__init_entry_set", init_start_va), "linkerset start");
    check(link.find_symbol_va("section$end$__BOOTDATA$__init_entry_set", init_end_va), "linkerset end");
    const std::size_t entry_count = static_cast<std::size_t>((init_end_va - init_start_va) / kStartupEntrySize);
    check(entry_count >= 137u, "GateC: >= 137 startup entries discovered");

    Arm64ePointerAuth pac(PacFaultMode::TrapException);
    pac.set_keyring(cfg.pac_keys);
    std::size_t bound_count = 0, auth_ok = 0, unbound_count = 0;
    for (std::size_t i = 0; i < entry_count; ++i) {
        const std::uint64_t ea = init_start_va + i * kStartupEntrySize;
        const std::uint64_t signed_fn = mem.read_u64(ea + 8ULL);
        if (signed_fn == 0x8000000000000000ULL || signed_fn == 0ULL) {
            ++unbound_count;
            continue;
        }
        ++bound_count;
        pac.clear_fault();
        const std::uint64_t auth_va = pac.authenticate_pointer(signed_fn, 0ULL, PacKeyType::InstructionA);
        if (!pac.has_fault() && auth_va != 0ULL) {
            ++auth_ok;
        }
    }
    check(unbound_count == 0u, "GateC: 0 unbound startup entries remain (entry[57..59] resolved!)");
    check(bound_count == entry_count && auth_ok == entry_count,
          "GateC: 100% of discovered startup entries resolved and PAC-authenticated (IA, div=0)");

    // 5. Adversarial PAC test: forged pointer fails authentication
    const std::uint64_t first_signed = mem.read_u64(init_start_va + 8ULL);
    const std::uint64_t forged = first_signed ^ (1ULL << 50u);
    pac.clear_fault();
    (void)pac.authenticate_pointer(forged, 0ULL, PacKeyType::InstructionA);
    check(pac.has_fault(), "GateC: forged startup PAC pointer rejected by authenticate_pointer");

    // 6. Execute genuine _kernel_startup_bootstrap() across all resolved startup entries
    std::uint64_t ks_bs_va = 0, ikot_arr_va = 0;
    check(link.find_symbol_va("_kernel_startup_bootstrap", ks_bs_va), "_kernel_startup_bootstrap");
    check(link.find_symbol_va("_ipc_kobject_ops_array", ikot_arr_va), "_ipc_kobject_ops_array");
    const auto r_ks = run_call(cpu, mem, ks_bs_va, 300000u);
    check(r_ks.completed, "GateC: genuine _kernel_startup_bootstrap completed end-to-end");

    // Verify genuine _ipc_kobject_register_startup (entry[57..59]) executes and populates _ipc_kobject_ops_array
    std::uint64_t ikot_reg_va = 0, ops_ctrl_va = 0, ops_read_va = 0, ops_insp_va = 0;
    check(link.find_symbol_va("_ipc_kobject_register_startup", ikot_reg_va), "_ipc_kobject_register_startup");
    check(link.find_symbol_va("_ipc_kobject_ops_IKOT_THREAD_CONTROL", ops_ctrl_va), "IKOT_THREAD_CONTROL ops");
    check(link.find_symbol_va("_ipc_kobject_ops_IKOT_THREAD_READ", ops_read_va), "IKOT_THREAD_READ ops");
    check(link.find_symbol_va("_ipc_kobject_ops_IKOT_THREAD_INSPECT", ops_insp_va), "IKOT_THREAD_INSPECT ops");
    for (std::uint64_t ops_va : {ops_ctrl_va, ops_read_va, ops_insp_va}) {
        cpu.write_register(0, ops_va);
        const auto r_ik = run_call(cpu, mem, ikot_reg_va, 10000u);
        check(r_ik.completed, "GateC: genuine _ipc_kobject_register_startup executed");
    }
    const std::uint32_t ctrl_idx = mem.read_u32(ops_ctrl_va);
    const std::uint32_t read_idx = mem.read_u32(ops_read_va);
    const std::uint32_t insp_idx = mem.read_u32(ops_insp_va);
    constexpr std::uint64_t kIkotOpsSize = 32ULL;
    check(mem.read_u32(ikot_arr_va + static_cast<std::uint64_t>(ctrl_idx) * kIkotOpsSize) == ctrl_idx,
          "GateC: _ipc_kobject_ops_array[IKOT_THREAD_CONTROL] populated");
    check(mem.read_u32(ikot_arr_va + static_cast<std::uint64_t>(read_idx) * kIkotOpsSize) == read_idx,
          "GateC: _ipc_kobject_ops_array[IKOT_THREAD_READ] populated");
    check(mem.read_u32(ikot_arr_va + static_cast<std::uint64_t>(insp_idx) * kIkotOpsSize) == insp_idx,
          "GateC: _ipc_kobject_ops_array[IKOT_THREAD_INSPECT] populated");

    std::cout << "{\"phase\":\"LINKERSET_C291\",\"discovered\":" << entry_count
              << ",\"bound\":" << bound_count << ",\"auth_ok\":" << auth_ok
              << ",\"unbound\":" << unbound_count << "}\n";
}

} // namespace

int main() {
    test_compat_reduction_linkerset_and_pac();
    std::cout << "[stage291_compat_linkerset_pac_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
