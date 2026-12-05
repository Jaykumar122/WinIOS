#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/pointer_auth.h"
#include "loader/macho_object_integrator.h"
#include "memory/memory.h"

namespace winios::loader {

struct XnuRunnerConfig {
    std::uint64_t text_base_va{0x00010000ULL};
    std::uint64_t rodata_base_va{0x00100000ULL};
    std::uint64_t data_base_va{0x00200000ULL};
    std::uint64_t stub_base_va{0x00400000ULL};
    std::uint64_t virtual_base_bias{0ULL};
    std::size_t   ram_size_bytes{0x00800000ULL}; // 8 MiB guest RAM
    winios::cpu::PacKeyRing pac_keys{};
    std::vector<BoundedExternalBinding> extra_bindings;
    bool          use_genuine_dualq_and_waitq{false};
    bool          use_genuine_termination_and_ipi{false};
    bool          use_genuine_bootstrap_and_subsystems{false};
    bool          use_genuine_c289_vm_pmap_closure{false};
    bool          use_genuine_c290_closure{false};
    bool          use_genuine_c291_closure{false};
    bool          use_genuine_c292_closure{false};
    bool          use_genuine_c293_closure{false};
    bool          use_genuine_c294_closure{false};
    bool          use_genuine_c295_closure{false};
    bool          use_genuine_c296_closure{false};
    bool          use_genuine_c297_closure{false};
    bool          use_genuine_c298_closure{false};
    bool          use_genuine_c299_closure{false};
    bool          use_genuine_c300_closure{false};
    bool          use_genuine_c301_closure{false};
    bool          use_genuine_c302_closure{false};
    bool          use_genuine_c303_closure{false};
    bool          use_genuine_c304_closure{false};
    bool          use_genuine_c305_closure{false};
    bool          use_genuine_c306_closure{false};
    bool          use_genuine_c308_closure{false};
    bool          use_genuine_c309_closure{false};
    bool          use_genuine_c310_closure{false};
    bool          use_genuine_c311_closure{false};
};

struct PhysicalPageInventory {
    std::uint64_t total_pages{0};
    std::uint64_t resv_low{0};
    std::uint64_t stolen_meta{0};
    std::uint64_t managed_global_free{0};
    std::uint64_t managed_percpu_free{0};
    std::uint64_t managed_wired_kernel{0};
    std::uint64_t page_table_pages{0};
    std::uint64_t resv_high_unallocated{0};
    std::uint64_t accounted_sum{0};
    bool          balanced{false};
};

struct XnuStepExecutionReport {
    bool          completed{false};
    bool          hit_trapped_exception{false};
    bool          hit_boundary_halt{false};
    std::uint64_t entry_va{0};
    std::uint64_t final_pc{0};
    std::uint64_t steps_executed{0};
    std::uint64_t x0{0};
    std::uint64_t sp{0};
    std::uint32_t daif{0};
    bool          pstate_ssbs{false};
    bool          pstate_pan{false};
    std::uint32_t esr_el1{0};
    std::string   halt_reason;
    std::vector<std::uint64_t> pc_trace;
};

// Bounded genuine XNU continuation & scheduler-primitive runner linking
// C282/C283 unmodified upstream Mach-O objects via MachOObjectIntegrator.
class XnuContinuationSchedulerRunner {
public:
    static constexpr std::uint64_t kSentinelReturnVa = 0x007FF000ULL;

    [[nodiscard]] static bool load_and_stage_default_xnu_set(
        const XnuRunnerConfig& cfg,
        MachOMultiObjectLinkResult& out_link,
        ::Memory& out_mem,
        std::string& out_error);

    // Link the C284 10-object set PLUS genuine upstream lock_ticket.o,
    // sched_dualq.o, priority.o, sfi.o (and optional bsd_kern.o), with
    // _lck_spin_* -> _lck_ticket_* trampolines, preemption accessors/mutators
    // on TPIDR_EL1 + 0x1C0, and lockstat/timeout data & function bindings.
    [[nodiscard]] static bool load_and_stage_scheduler_closure(
        const XnuRunnerConfig& cfg,
        MachOMultiObjectLinkResult& out_link,
        ::Memory& out_mem,
        std::string& out_error);

    // Prepare a CPU core at EL1h with EnIA=1, EnIB=1, FPEN=0b11, PAN=pan_enabled.
    static void configure_arm64e_cpu(::CPU& cpu,
                                     const winios::cpu::PacKeyRing& keys,
                                     std::uint64_t sp_el1,
                                     bool pan_enabled = true,
                                     std::uint8_t daif = 0xFu);

    // Campaign 292: Configure 16 KiB dual-TTBR (TTBR0 identity + 48-bit TTBR1) MMU.
    static void configure_16k_dual_ttbr_mmu(::CPU& cpu,
                                            ::Memory& mem,
                                            std::uint8_t t1sz = 16u,
                                            bool map_ttbr1_data_alias = false);

    // Campaign 292: Compute mutually exclusive physical-page ownership inventory.
    [[nodiscard]] static PhysicalPageInventory inspect_physical_page_inventory(
        const ::Memory& mem,
        const MachOMultiObjectLinkResult& link,
        const XnuRunnerConfig& cfg);

    // Execute from entry_va up to sentinel_va (or max_steps / exception / boundary_vas).
    [[nodiscard]] static XnuStepExecutionReport run_bounded(
        ::CPU& cpu,
        ::Memory& mem,
        std::uint64_t entry_va,
        std::uint64_t sentinel_va,
        std::uint64_t max_steps,
        const std::vector<std::uint64_t>& boundary_halt_vas = {});

    // Helper: sign a pointer using Arm64ePointerAuth with optional addr_div blending.
    [[nodiscard]] static std::uint64_t sign_xnu_pointer(
        const winios::cpu::PacKeyRing& keys,
        std::uint64_t target_va,
        std::uint16_t diversifier,
        std::uint64_t slot_va,
        bool addr_div,
        winios::cpu::PacKeyType key_type);
};

} // namespace winios::loader
