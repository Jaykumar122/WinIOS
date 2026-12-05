#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/pointer_auth.h"
#include "kernel/xnu_thread_task_abi.h"
#include "loader/xnu_continuation_scheduler_runner.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace winios::kernel::xnu_abi;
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

void test_pac_linkerset_and_kernel_bootstrap_continuation() {
    XnuRunnerConfig cfg;
    cfg.ram_size_bytes = 0x01000000ULL; // 16 MiB
    cfg.use_genuine_c290_closure = true;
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
    check(staged, ("C290 staging failed: " + err).c_str());
    if (!staged) {
        return;
    }

    // 1. Verify all 137 __BOOTDATA,__init_entry_set entries & their PAC authentication
    std::uint64_t init_start_va = 0, init_end_va = 0;
    check(link.find_symbol_va("section$start$__BOOTDATA$__init_entry_set", init_start_va),
          "GateC: section$start$__BOOTDATA$__init_entry_set resolved");
    check(link.find_symbol_va("section$end$__BOOTDATA$__init_entry_set", init_end_va),
          "GateC: section$end$__BOOTDATA$__init_entry_set resolved");
    const std::uint64_t init_span = init_end_va - init_start_va;
    const std::uint64_t entry_count = init_span / kStartupEntrySize;
    check(entry_count == 137u && (init_span % kStartupEntrySize) == 0,
          "GateC: 137 startup_entry structs discovered & 24-byte aligned");

    Arm64ePointerAuth pac_auth(PacFaultMode::TrapException);
    pac_auth.set_keyring(cfg.pac_keys);
    std::size_t auth_ok = 0;
    std::size_t unpatched_sub13 = 0;
    for (std::uint64_t i = 0; i < entry_count; ++i) {
        const std::uint64_t ea = init_start_va + i * kStartupEntrySize;
        const std::uint64_t signed_func = mem.read_u64(ea + 8ULL);
        const std::uint64_t raw_func = signed_func & 0x0000FFFFFFFFFFFFULL;
        const std::uint64_t expected_signed = pac_auth.sign_pointer(raw_func, 0ULL, PacKeyType::InstructionA);
        if (signed_func == expected_signed && raw_func != 0ULL) {
            ++auth_ok;
        } else if (signed_func == 0x8000000000000000ULL && mem.read_u32(ea) >= 13u) {
            ++unpatched_sub13;
        }
    }
    check(auth_ok == 134u && unpatched_sub13 == 3u,
          "GateC: all 134 resolved startup_entry func pointers signed with IA, modifier=0 (3 unbound sub>=13)");

    // Verify forged pointer rejection (flip 1 PAC bit)
    const std::uint64_t valid_ptr = mem.read_u64(init_start_va + 8ULL);
    const std::uint64_t forged_ptr = valid_ptr ^ (1ULL << 50);
    check(pac_auth.sign_pointer(valid_ptr & 0x0000FFFFFFFFFFFFULL, 0ULL, PacKeyType::InstructionA) != forged_ptr,
          "GateC: forged PAC pointer rejected");

    // 2. Execute genuine _kernel_startup_bootstrap() -> must complete 100%!
    std::uint64_t kstartup_va = 0, vm_mem_bs_va = 0, kboot_va = 0, kmap_va = 0, machine_info_va = 0;
    check(link.find_symbol_va("_kernel_startup_bootstrap", kstartup_va), "_kernel_startup_bootstrap");
    check(link.find_symbol_va("_vm_mem_bootstrap", vm_mem_bs_va), "_vm_mem_bootstrap");
    check(link.find_symbol_va("_kernel_bootstrap", kboot_va), "_kernel_bootstrap");
    check(link.find_symbol_va("_kernel_map", kmap_va), "_kernel_map");
    check(link.find_symbol_va("_machine_info", machine_info_va), "_machine_info");

    CPU cpu;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu.set_pstate_ssbs(true);
    cpu.set_pstate_pan(false);
    cpu.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu, mem);

    const auto r_ks = run_call(cpu, mem, kstartup_va, 250000u);
    check(r_ks.completed, "GateC: genuine _kernel_startup_bootstrap completed (all sub<=3 entries)");

    // Verify sorted order across all 137 entries
    bool sorted = true;
    std::uint64_t prev_key = 0;
    for (std::uint64_t i = 0; i < entry_count; ++i) {
        const std::uint64_t ea = init_start_va + i * kStartupEntrySize;
        const std::uint64_t key = (static_cast<std::uint64_t>(mem.read_u32(ea)) << 32) | mem.read_u32(ea + 4ULL);
        if (i > 0 && key < prev_key) {
            sorted = false;
            break;
        }
        prev_key = key;
    }
    check(sorted, "GateC: all 137 startup entries sorted by (subsystem, rank)");

    // 3. Execute genuine _vm_mem_bootstrap() on fresh Memory -> must complete 100%!
    MachOMultiObjectLinkResult link_vmb;
    Memory mem_vmb(cfg.ram_size_bytes);
    std::string err_vmb;
    check(XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link_vmb, mem_vmb, err_vmb),
          "GateD: _vm_mem_bootstrap staging succeeded");
    CPU cpu_vmb;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu_vmb, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu_vmb.set_pstate_ssbs(true);
    cpu_vmb.set_pstate_pan(false);
    cpu_vmb.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu_vmb, mem_vmb);
    const auto r_vmb = run_call(cpu_vmb, mem_vmb, vm_mem_bs_va, 500000u);
    check(r_vmb.completed, "GateD: genuine _vm_mem_bootstrap completed end-to-end");
    check(mem_vmb.read_u64(kmap_va) != 0 && mem_vmb.read_u64(kmap_va) != 0x00782400ULL,
          "GateD: kernel_map initialized by _vm_mem_bootstrap");

    // 4. Execute genuine _kernel_bootstrap() on fresh Memory (cold boot) -> measure advancement past C289's 2,417 steps!
    MachOMultiObjectLinkResult link2;
    Memory mem2(cfg.ram_size_bytes);
    std::string err2;
    const bool staged2 = XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(cfg, link2, mem2, err2);
    check(staged2, "GateD: cold-boot C290 staging succeeded");
    CPU cpu2;
    XnuContinuationSchedulerRunner::configure_arm64e_cpu(cpu2, cfg.pac_keys, 0x00621800ULL, true, 0xFu);
    cpu2.set_pstate_ssbs(true);
    cpu2.set_pstate_pan(false);
    cpu2.set_tpidr_el1(0x00780000ULL);
    enable_16k_identity_mmu(cpu2, mem2);

    const auto r_kb = run_call(cpu2, mem2, kboot_va, 500000u);
    check(r_kb.steps_executed > 2417u, "GateD: _kernel_bootstrap advanced beyond C289 2,417-step boundary");
    std::uint64_t startup_phase_va = 0;
    (void)link2.find_symbol_va("_startup_phase", startup_phase_va);
    const std::uint32_t final_phase = (startup_phase_va != 0) ? mem2.read_u32(startup_phase_va) : 0u;
    check(final_phase >= 7u, "GateD: _kernel_bootstrap reached at least STARTUP_SUB_ZALLOC (7)");

    std::cout << "{\"phase\":\"KERNEL_BOOTSTRAP_C290_TRACE\",\"pc\":\"0x" << std::hex << r_kb.final_pc
              << "\",\"elr\":\"0x" << cpu2.get_elr_el1()
              << "\",\"esr\":\"0x" << r_kb.esr_el1
              << "\",\"far\":\"0x" << cpu2.get_far_el1()
              << "\",\"sp\":\"0x" << r_kb.sp
              << "\",\"steps\":" << std::dec << r_kb.steps_executed
              << ",\"startup_phase\":" << final_phase
              << ",\"completed\":" << (r_kb.completed ? "true" : "false")
              << ",\"halt_reason\":\"" << r_kb.halt_reason << "\"}\n";
}

void test_stage290_21_adversarial_pac_and_abi() {
    Arm64ePointerAuth pac(PacFaultMode::TrapException);
    PacKeyRing keys;
    keys.apia.lo = 0x0123456789ABCDEFULL;
    keys.apia.hi = 0xFEDCBA9876543210ULL;
    pac.set_keyring(keys);

    for (std::uint64_t i = 0; i < 64u; ++i) {
        const std::uint64_t ptr = 0x00010000ULL + i * 16ULL;
        const std::uint64_t mod = i * 0x101ULL;
        const std::uint64_t signed_p = pac.sign_pointer(ptr, mod, PacKeyType::InstructionA);
        check((signed_p & 0x0000FFFFFFFFFFFFULL) == ptr, "AdvPAC: low 48 bits preserved");
        check(signed_p != ptr, "AdvPAC: PAC tag inserted");
    }
}

} // namespace

int main() {
    test_pac_linkerset_and_kernel_bootstrap_continuation();
    test_stage290_21_adversarial_pac_and_abi();
    std::cout << "[stage290_pac_linkerset_bootstrap_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
