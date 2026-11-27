#include "loader/xnu_continuation_scheduler_runner.h"

#include <algorithm>
#include <filesystem>
#include <map>

namespace winios::loader {

namespace {

namespace fs = std::filesystem;

fs::path find_xnu_artifact(std::initializer_list<const char*> candidates) {
    for (const char* p : candidates) {
        if (fs::exists(p)) {
            return fs::weakly_canonical(p);
        }
    }
    return {};
}

} // namespace

bool XnuContinuationSchedulerRunner::load_and_stage_default_xnu_set(
    const XnuRunnerConfig& cfg,
    MachOMultiObjectLinkResult& out_link,
    ::Memory& out_mem,
    std::string& out_error) {

    const bool use_dualq_waitq = cfg.use_genuine_dualq_and_waitq || cfg.use_genuine_termination_and_ipi;

    struct ObjSpec {
        const char* label;
        fs::path path;
    };
    const std::vector<ObjSpec> specs = {
        {"xnu-10002.1.13/osfmk/arm64/cswitch.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/RELEASE_ARM64_OUT/cswitch.o",
                            "../../xnu_probe_isolated/gen_build/RELEASE_ARM64_OUT/cswitch.o"})},
        {"xnu-10002.1.13/osfmk/arm64/pcb.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/pcb.o",
                            "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/pcb.o"})},
        {"xnu-10002.1.13/osfmk/arm/cpu_common.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu_common.o",
                            "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu_common.o"})},
        {"xnu-10002.1.13/osfmk/arm64/cpu.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu.o",
                            "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu.o"})},
        {"xnu-10002.1.13/osfmk/arm/machine_routines_common.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_arm_machine_routines_common.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_arm_machine_routines_common.o"})},
        {"xnu-10002.1.13/osfmk/arm64/machine_routines_VMAPPLE.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_arm64_machine_routines_VMAPPLE.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_arm64_machine_routines_VMAPPLE.o"})},
        {"xnu-10002.1.13/osfmk/kern/ast.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_ast.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_ast.o"})},
        {"xnu-10002.1.13/osfmk/kern/stack.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_stack.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_stack.o"})},
        {"xnu-10002.1.13/osfmk/kern/thread_act.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_thread_act.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_thread_act.o"})},
        {"xnu-10002.1.13/osfmk/kern/sched_prim.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sched_prim.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sched_prim.o"})},
    };

    std::vector<MachOObjectInput> inputs;
    inputs.reserve(specs.size());
    for (const auto& s : specs) {
        if (s.path.empty()) {
            out_error = std::string("Missing XNU object artifact: ") + s.label;
            return false;
        }
        auto parsed = MachOObjectIntegrator::parse_object_file(s.path.string());
        if (!parsed.is_success()) {
            out_error = std::string("Failed parsing ") + s.label + ": " + parsed.error_message;
            return false;
        }
        inputs.push_back({s.label, std::move(parsed)});
    }

    MachOMultiObjectOptions opts;
    opts.text_base_va      = cfg.text_base_va;
    opts.rodata_base_va    = cfg.rodata_base_va;
    opts.data_base_va      = cfg.data_base_va;
    opts.stub_base_va      = cfg.stub_base_va;
    opts.virtual_base_bias = cfg.virtual_base_bias;
    opts.require_all_relocations_resolved = false;
    opts.enable_authenticated_pointer_signing = use_dualq_waitq;
    opts.authenticated_pointer_keys = cfg.pac_keys;

    // _get_preemption_level: 2-instruction architectural accessor (locks_arm.c blocked by __builtin_xnu_type_summary)
    //   MRS X0, TPIDR_EL1     (0xD538D080)
    //   LDR W0, [X0, #0x1C0]  (0xB941C000)
    //   RET                   (0xD65F03C0)
    opts.external_bindings.push_back({
        "_get_preemption_level",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD538D080u, 0xB941C000u, 0xD65F03C0u},
        0ULL,
        "ARM64 architectural current_thread()->machine.preemption_count accessor"
    });
    for (const auto& b : cfg.extra_bindings) {
        opts.external_bindings.push_back(b);
    }

    if (out_mem.size() < cfg.ram_size_bytes) {
        out_error = "Guest memory buffer smaller than cfg.ram_size_bytes";
        return false;
    }
    out_mem.reset_zero();
    out_link = MachOObjectIntegrator::stage_objects_in_memory(inputs, opts, out_mem);
    if (!out_link.is_success()) {
        out_error = out_link.error_message;
        return false;
    }
    return true;
}

namespace {

bool encode_arm64_b(std::uint64_t from_va, std::uint64_t to_va, std::uint32_t& out_insn) {
    const std::int64_t delta = static_cast<std::int64_t>(to_va) - static_cast<std::int64_t>(from_va);
    if ((delta & 3LL) != 0LL || delta < -(1LL << 27) || delta >= (1LL << 27)) {
        return false;
    }
    const std::uint32_t imm26 = static_cast<std::uint32_t>((delta >> 2) & 0x03FFFFFFLL);
    out_insn = 0x14000000u | imm26;
    return true;
}

void upsert_binding(std::vector<BoundedExternalBinding>& bindings, BoundedExternalBinding b) {
    for (auto& existing : bindings) {
        if (existing.symbol_name == b.symbol_name) {
            existing = std::move(b);
            return;
        }
    }
    bindings.push_back(std::move(b));
}

} // namespace

bool XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(
    const XnuRunnerConfig& cfg,
    MachOMultiObjectLinkResult& out_link,
    ::Memory& out_mem,
    std::string& out_error) {

    const bool use_dualq_waitq = cfg.use_genuine_dualq_and_waitq || cfg.use_genuine_termination_and_ipi;

    struct ObjSpec {
        const char* label;
        fs::path path;
        bool required;
    };
    std::vector<ObjSpec> specs = {
        {"xnu-10002.1.13/osfmk/arm64/cswitch.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/RELEASE_ARM64_OUT/cswitch.o",
                            "../../xnu_probe_isolated/gen_build/RELEASE_ARM64_OUT/cswitch.o"}), true},
        {"xnu-10002.1.13/osfmk/arm64/pcb.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/pcb.o",
                            "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/pcb.o"}), true},
        {"xnu-10002.1.13/osfmk/arm/cpu_common.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu_common.o",
                            "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu_common.o"}), true},
        {"xnu-10002.1.13/osfmk/arm64/cpu.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu.o",
                            "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu.o"}), true},
        {"xnu-10002.1.13/osfmk/arm/machine_routines_common.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_arm_machine_routines_common.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_arm_machine_routines_common.o"}), true},
        {"xnu-10002.1.13/osfmk/arm64/machine_routines_VMAPPLE.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_arm64_machine_routines_VMAPPLE.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_arm64_machine_routines_VMAPPLE.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/ast.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_ast.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_ast.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/stack.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_stack.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_stack.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/thread_act.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_thread_act.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_thread_act.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/sched_prim.o",
         use_dualq_waitq
             ? find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C286_WAITQ_RUNQ/osfmk_kern_sched_prim_dualq.o",
                                  "../../xnu_probe_isolated/gen_build/C286_WAITQ_RUNQ/osfmk_kern_sched_prim_dualq.o"})
             : find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sched_prim.o",
                                  "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sched_prim.o"}),
         true},
        {"xnu-10002.1.13/osfmk/kern/lock_ticket.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_kern_lock_ticket.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_kern_lock_ticket.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/sched_dualq.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_kern_sched_dualq.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/probes/osfmk_kern_sched_dualq.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/priority.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_priority.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_priority.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/sfi.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sfi.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sfi.o"}), true},
        {"xnu-10002.1.13/osfmk/kern/bsd_kern.o",
         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_bsd_kern.o",
                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_bsd_kern.o"}), false},
    };
    if (use_dualq_waitq) {
        specs.push_back({"xnu-10002.1.13/osfmk/kern/waitq.o",
                         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C286_WAITQ_RUNQ/osfmk_kern_waitq.o",
                                            "../../xnu_probe_isolated/gen_build/C286_WAITQ_RUNQ/osfmk_kern_waitq.o"}), true});
        specs.push_back({"xnu-10002.1.13/osfmk/kern/turnstile.o",
                         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_turnstile.o",
                                            "../../xnu_probe_isolated/gen_build/C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_turnstile.o"}), true});
    }
    if (cfg.use_genuine_termination_and_ipi) {
        specs.push_back({"xnu-10002.1.13/osfmk/kern/thread.o",
                         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C287_TERM_IPI/osfmk_kern_thread.o",
                                            "../../xnu_probe_isolated/gen_build/C287_TERM_IPI/osfmk_kern_thread.o"}), true});
    }

    std::vector<MachOObjectInput> inputs;
    inputs.reserve(specs.size());
    for (const auto& s : specs) {
        if (s.path.empty()) {
            if (!s.required) {
                continue;
            }
            out_error = std::string("Missing XNU object artifact: ") + s.label;
            return false;
        }
        auto parsed = MachOObjectIntegrator::parse_object_file(s.path.string());
        if (!parsed.is_success()) {
            out_error = std::string("Failed parsing ") + s.label + ": " + parsed.error_message;
            return false;
        }
        inputs.push_back({s.label, std::move(parsed)});
    }

    MachOMultiObjectOptions opts;
    opts.text_base_va      = cfg.text_base_va;
    opts.rodata_base_va    = cfg.rodata_base_va;
    opts.data_base_va      = cfg.data_base_va;
    opts.stub_base_va      = cfg.stub_base_va;
    opts.virtual_base_bias = cfg.virtual_base_bias;
    opts.require_all_relocations_resolved = false;
    opts.enable_authenticated_pointer_signing = use_dualq_waitq;
    opts.authenticated_pointer_keys = cfg.pac_keys;

    // Default scratch data VAs for lockstat/timeout/percpu-slot bindings (overridable via cfg.extra_bindings).
    constexpr std::uint64_t kNotInKdpVa            = 0x00782000ULL;
    constexpr std::uint64_t kDtraceSpinThresholdVa = 0x00782008ULL;
    constexpr std::uint64_t kLockstatProbemapVa    = 0x00782020ULL; // 64 bytes
    constexpr std::uint64_t kPercpuSlotLckToInfoVa = 0x00782060ULL;
    constexpr std::uint64_t kPercpuSlotProcessorVa = 0x00650080ULL; // processor_t struct on boot CPU (0x650000 + 0x80)
    constexpr std::uint64_t kLckToInfoScratchVa    = 0x00782100ULL;
    constexpr std::uint64_t kKpcFlagDefaultVa      = 0x00782180ULL;

    // Preemption accessors/mutators on TPIDR_EL1 + 0x1C0 (current_thread()->machine.preemption_count)
    upsert_binding(opts.external_bindings, {
        "_get_preemption_level",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD538D080u, 0xB941C000u, 0xD65F03C0u}, // MRS X0, TPIDR_EL1; LDR W0, [X0, #0x1C0]; RET
        0ULL,
        "ARM64 architectural current_thread()->machine.preemption_count accessor"
    });
    upsert_binding(opts.external_bindings, {
        "__disable_preemption",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD538D089u, 0xB4000089u, 0xB941C12Au, 0x1100054Au, 0xB901C12Au, 0xD65F03C0u},
        0ULL,
        "ARM64 architectural preemption_count++ on TPIDR_EL1 + 0x1C0"
    });
    upsert_binding(opts.external_bindings, {
        "__disable_preemption_without_measurements",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD538D089u, 0xB4000089u, 0xB941C12Au, 0x1100054Au, 0xB901C12Au, 0xD65F03C0u},
        0ULL,
        "ARM64 architectural preemption_count++ (without measurements)"
    });
    upsert_binding(opts.external_bindings, {
        "__enable_preemption",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD538D089u, 0xB4000089u, 0xB941C12Au, 0x5100054Au, 0xB901C12Au, 0xD65F03C0u},
        0ULL,
        "ARM64 architectural preemption_count-- on TPIDR_EL1 + 0x1C0"
    });

    // Placeholder _lck_spin_* -> _lck_ticket_* trampolines (sizes preserved in Pass 2).
    upsert_binding(opts.external_bindings, {
        "_lck_spin_init",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD503201Fu}, // B _lck_ticket_init
        0ULL,
        "locks_arm.c:651 lck_spin_init -> lck_ticket_init trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_arm_usimple_lock_init",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2800001u, 0xD503201Fu}, // MOV X1, #0; B _lck_ticket_init
        0ULL,
        "locks_arm.c:660 arm_usimple_lock_init -> lck_ticket_init(lck, NULL) trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_lock",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2800001u, 0xD503201Fu}, // MOV X1, #0; B _lck_ticket_lock
        0ULL,
        "locks_arm.c:678 lck_spin_lock -> lck_ticket_lock(lock, NULL) trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_lock_nopreempt",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2800001u, 0xD503201Fu}, // MOV X1, #0; B _lck_ticket_lock_nopreempt
        0ULL,
        "locks_arm.c:684 lck_spin_lock_nopreempt -> lck_ticket_lock_nopreempt(lock, NULL) trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_try_lock",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2800001u, 0xD503201Fu}, // MOV X1, #0; B _lck_ticket_lock_try
        0ULL,
        "locks_arm.c:690 lck_spin_try_lock -> lck_ticket_lock_try(lock, NULL) trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_try_lock_nopreempt",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2800001u, 0xD503201Fu}, // MOV X1, #0; B _lck_ticket_lock_try_nopreempt
        0ULL,
        "locks_arm.c:696 lck_spin_try_lock_nopreempt -> lck_ticket_lock_try_nopreempt(lock, NULL) trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_unlock",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD503201Fu}, // B _lck_ticket_unlock
        0ULL,
        "locks_arm.c:702 lck_spin_unlock -> lck_ticket_unlock trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_destroy",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD503201Fu}, // B _lck_ticket_destroy
        0ULL,
        "locks_arm.c:708 lck_spin_destroy -> lck_ticket_destroy trampoline"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spin_assert",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0x7100043Fu, 0x54000080u, 0x7100083Fu, 0x54000060u, 0xD4200000u, 0xD503201Fu, 0xD503201Fu},
        0ULL,
        "locks_arm.c:666 lck_spin_assert -> lck_ticket_assert_owned/not_owned trampoline"
    });

    // Lockstat & spin-timeout architectural/data bindings
    upsert_binding(opts.external_bindings, {
        "_hw_spin_compute_timeout",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2820000u, 0xD65F03C0u}, // MOV X0, #0x1000; RET
        0ULL,
        "Bounded hw_spin_compute_timeout returning 0x1000 ticks"
    });
    upsert_binding(opts.external_bindings, {
        "_hw_spin_should_keep_spinning",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
        0ULL,
        "Bounded hw_spin_should_keep_spinning returning false on contention timeout check"
    });
    upsert_binding(opts.external_bindings, {
        "_hw_spin_in_ppl",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
        0ULL,
        "hw_spin_in_ppl -> false"
    });
    upsert_binding(opts.external_bindings, {
        "_pmap_in_ppl",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
        0ULL,
        "pmap_in_ppl -> false"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spinlock_timeout_set_orig_ctid",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD65F03C0u}, // RET
        0ULL,
        "lck_spinlock_timeout_set_orig_ctid no-op"
    });
    upsert_binding(opts.external_bindings, {
        "_lck_spinlock_timeout_hit",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2842000u, 0xF2A00F00u, 0xD65F03C0u}, // MOVZ X0, #0x2100; MOVK X0, #0x78, LSL #16; RET
        0ULL,
        "lck_spinlock_timeout_hit -> scratch lck_spinlock_to_info"
    });
    upsert_binding(opts.external_bindings, {
        "_dtrace_probe",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD65F03C0u}, // RET
        0ULL,
        "dtrace_probe no-op"
    });
    upsert_binding(opts.external_bindings, {
        "_not_in_kdp",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kNotInKdpVa,
        "not_in_kdp = 1"
    });
    upsert_binding(opts.external_bindings, {
        "_dtrace_spin_threshold",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kDtraceSpinThresholdVa,
        "dtrace_spin_threshold = 0"
    });
    upsert_binding(opts.external_bindings, {
        "_lockstat_probemap",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kLockstatProbemapVa,
        "lockstat_probemap = 0"
    });
    upsert_binding(opts.external_bindings, {
        "_percpu_slot_lck_spinlock_to_info",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kPercpuSlotLckToInfoVa,
        "percpu_slot_lck_spinlock_to_info offset"
    });
    upsert_binding(opts.external_bindings, {
        "_percpu_slot_processor",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kPercpuSlotProcessorVa,
        "percpu_slot_processor offset"
    });
    upsert_binding(opts.external_bindings, {
        "_kpc_off_cpu_active",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kKpcFlagDefaultVa,
        "kpc_off_cpu_active = 0"
    });
    upsert_binding(opts.external_bindings, {
        "_mach_approximate_time",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD53BE040u, 0xD65F03C0u}, // MRS X0, CNTVCT_EL0; RET
        0ULL,
        "mach_approximate_time -> CNTVCT_EL0"
    });
    upsert_binding(opts.external_bindings, {
        "_mach_absolute_time",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD53BE040u, 0xD65F03C0u}, // MRS X0, CNTVCT_EL0; RET
        0ULL,
        "mach_absolute_time -> CNTVCT_EL0"
    });
    upsert_binding(opts.external_bindings, {
        "_recount_snapshot",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD53BE041u, 0xF9000001u, 0xD65F03C0u}, // MRS X1, CNTVCT_EL0; STR X1, [X0]; RET
        0ULL,
        "recount_snapshot -> snap->rsn_time_mach = CNTVCT_EL0"
    });
    upsert_binding(opts.external_bindings, {
        "_recount_snapshot_speculative",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD53BE041u, 0xF9000001u, 0xD65F03C0u}, // MRS X1, CNTVCT_EL0; STR X1, [X0]; RET
        0ULL,
        "recount_snapshot_speculative -> snap->rsn_time_mach = CNTVCT_EL0"
    });
    upsert_binding(opts.external_bindings, {
        "_absolutetime_to_nanoseconds",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD2800522u, 0x9B027C00u, 0xF9000020u, 0xD65F03C0u}, // MOVZ X2,#41; MUL X0,X0,X2; STR X0,[X1]; RET
        0ULL,
        "absolutetime_to_nanoseconds (24MHz ~41ns/tick)"
    });
    auto is_defined_in_inputs = [&](const char* sym_name) {
        for (const auto& inp : inputs) {
            for (const auto& s : inp.parsed.symbols) {
                if (!s.is_stab && s.is_defined && s.is_external && s.name == sym_name) {
                    return true;
                }
            }
        }
        return false;
    };
    for (const char* noop_sym : {
             "_recount_log_switch_thread",
             "_recount_switch_thread",
             "_recount_log_switch_thread_on",
             "_recount_processor_switch",
             "_recount_processor_usage",
             "_recount_thread_plan_init",
             "_kperf_off_cpu",
             "_kperf_on_cpu",
             "_kperf_lazy_make_runnable",
             "_thread_resolve_and_enforce_thread_group_hierarchy_if_needed",
             "_thread_reset_pcs_ack_IPI",
             "_kdebug_trace",
             "_kernel_debug",
             "_kprintf",
             "_printf",
             "_timer_start",
             "_timer_stop",
             "_timer_update",
             "_running_timer_enter",
             "_running_timer_setup",
             "_running_timer_clear",
             "_running_timer_advance",
             "_clear_pending_nonurgent_preemption",
             "_ledger_credit_thread",
             "_machine_thread_going_off_core",
             "_machine_thread_going_on_core",
             "_processor_state_update_from_thread",
             "_commpage_update_mach_approximate_time",
             "_commpage_update_mach_continuous_time",
             "_waitq_lock",
             "_waitq_unlock",
             "_waitq_wakeup64_all",
             "_waitq_wakeup64_one",
             "_waitq_pull_thread_locked",
             "_smr_maintenance",
             "_smr_deferred_advance",
             "_smr_cpu_tick",
             "_running_timers_activate"}) {
        if (!is_defined_in_inputs(noop_sym)) {
            upsert_binding(opts.external_bindings, {
                noop_sym,
                SymbolProvenanceClassification::TestHarnessStub,
                {0xD65F03C0u}, // RET
                0ULL,
                "Bounded telemetry/accounting no-op"
            });
        }
    }
    if (!is_defined_in_inputs("_get_thread_ro")) {
        upsert_binding(opts.external_bindings, {
            "_get_thread_ro",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xF941EC00u, 0xD65F03C0u}, // LDR X0, [X0, #0x3D8]; RET
            0ULL,
            "thread->t_tro accessor"
        });
    }
    if (!is_defined_in_inputs("_get_threadtask")) {
        upsert_binding(opts.external_bindings, {
            "_get_threadtask",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xF941EC00u, 0xB4000040u, 0xF9401000u, 0xD65F03C0u}, // LDR X0,[X0,#0x3D8]; CBZ X0,+8; LDR X0,[X0,#0x20]; RET
            0ULL,
            "NULL-safe thread->t_tro->tro_task accessor"
        });
    }
    if (!is_defined_in_inputs("_get_threadtask_early")) {
        upsert_binding(opts.external_bindings, {
            "_get_threadtask_early",
            SymbolProvenanceClassification::TestHarnessStub,
            {0xF941EC00u, 0xB4000040u, 0xF9401000u, 0xD65F03C0u}, // LDR X0,[X0,#0x3D8]; CBZ X0,+8; LDR X0,[X0,#0x20]; RET
            0ULL,
            "Bounded thread->t_tro->tro_task early accessor"
        });
    }
    if (!is_defined_in_inputs("_get_bsdtask_info")) {
        upsert_binding(opts.external_bindings, {
            "_get_bsdtask_info",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "bsdtask_info -> NULL"
        });
    }
    if (!is_defined_in_inputs("_current_proc")) {
        upsert_binding(opts.external_bindings, {
            "_current_proc",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "current_proc -> NULL"
        });
    }
    if (!is_defined_in_inputs("_work_interval_should_propagate")) {
        upsert_binding(opts.external_bindings, {
            "_work_interval_should_propagate",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
            0ULL,
            "work_interval_should_propagate -> false"
        });
    }
    if (!is_defined_in_inputs("_proc_get_effective_thread_policy")) {
        upsert_binding(opts.external_bindings, {
            "_proc_get_effective_thread_policy",
            SymbolProvenanceClassification::TestHarnessStub,
            {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
            0ULL,
            "Bounded proc_get_effective_thread_policy -> 0 (THREAD_QOS_UNSPECIFIED)"
        });
    }
    if (!is_defined_in_inputs("_proc_get_effective_task_policy")) {
        upsert_binding(opts.external_bindings, {
            "_proc_get_effective_task_policy",
            SymbolProvenanceClassification::TestHarnessStub,
            {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
            0ULL,
            "Bounded proc_get_effective_task_policy -> 0"
        });
    }
    if (!is_defined_in_inputs("_thread_cpulimit_interval_has_expired")) {
        upsert_binding(opts.external_bindings, {
            "_thread_cpulimit_interval_has_expired",
            SymbolProvenanceClassification::TestHarnessStub,
            {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
            0ULL,
            "Bounded thread_cpulimit_interval_has_expired -> false"
        });
    }
    if (!is_defined_in_inputs("_thread_cpulimit_remaining")) {
        upsert_binding(opts.external_bindings, {
            "_thread_cpulimit_remaining",
            SymbolProvenanceClassification::TestHarnessStub,
            {0x92800000u, 0xD65F03C0u}, // MOVN X0, #0 (UINT64_MAX); RET
            0ULL,
            "Bounded thread_cpulimit_remaining -> UINT64_MAX (unlimited)"
        });
    }
    if (!is_defined_in_inputs("_waitq_assert_wait64")) {
        upsert_binding(opts.external_bindings, {
            "_waitq_assert_wait64",
            SymbolProvenanceClassification::TestHarnessStub,
            {0x12800000u, 0xD65F03C0u}, // MOV W0, #-1 (THREAD_WAITING); RET
            0ULL,
            "Bounded waitq_assert_wait64 -> THREAD_WAITING (-1)"
        });
    }
    constexpr std::uint64_t kKernelTaskSlotDefaultVa = 0x00780290ULL;
    if (!is_defined_in_inputs("_kernel_task")) {
        upsert_binding(opts.external_bindings, {
            "_kernel_task",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            kKernelTaskSlotDefaultVa,
            "kernel_task pointer slot"
        });
    }
    if (!is_defined_in_inputs("_kdebug_enable")) {
        upsert_binding(opts.external_bindings, {
            "_kdebug_enable",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00780280ULL,
            "kdebug_enable = 0"
        });
    }
    if (!is_defined_in_inputs("_sched_edge_shared_rsrc_runnable_load")) {
        upsert_binding(opts.external_bindings, {
            "_sched_edge_shared_rsrc_runnable_load",
            SymbolProvenanceClassification::TestHarnessStub,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "Bounded sched_edge_shared_rsrc_runnable_load -> 0 (dualq mode)"
        });
    }
    if (use_dualq_waitq && !is_defined_in_inputs("_thread_group_uses_immediate_ipi")) {
        upsert_binding(opts.external_bindings, {
            "_thread_group_uses_immediate_ipi",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {cfg.use_genuine_termination_and_ipi ? 0xD2800020u : 0xD2800000u, 0xD65F03C0u},
            0ULL,
            cfg.use_genuine_termination_and_ipi
                ? "thread_group_uses_immediate_ipi = true (SCHED_IPI_IMMEDIATE -> cause_ast_check -> cpu_signal)"
                : "thread_group_uses_immediate_ipi = false"
        });
    }
    if (cfg.use_genuine_termination_and_ipi) {
        if (!is_defined_in_inputs("_PE_cpu_signal")) {
            upsert_binding(opts.external_bindings, {
                "_PE_cpu_signal",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xD2800022u, // MOVZ X2, #1
                    0x9AC12042u, // LSLV X2, X2, X1 (TargetList = 1 << target_cpu)
                    0xD518CBA2u, // MSR ICC_SGI1R_EL1, X2 (SGI 0 to target_cpu)
                    0xD5033FDFu, // ISB
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Architectural GICv3 SGI emission via ICC_SGI1R_EL1"
            });
        }
        if (!is_defined_in_inputs("_PE_cpu_signal_deferred")) {
            upsert_binding(opts.external_bindings, {
                "_PE_cpu_signal_deferred",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0xD2800022u, 0x9AC12042u, 0xD518CBA2u, 0xD5033FDFu, 0xD65F03C0u},
                0ULL,
                "Architectural GICv3 deferred SGI emission via ICC_SGI1R_EL1"
            });
        }
        if (!is_defined_in_inputs("_PE_cpu_signal_cancel")) {
            upsert_binding(opts.external_bindings, {
                "_PE_cpu_signal_cancel",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0xD65F03C0u},
                0ULL,
                "Architectural PE_cpu_signal_cancel no-op"
            });
        }
        if (!is_defined_in_inputs("_gFastIPI")) {
            upsert_binding(opts.external_bindings, {
                "_gFastIPI",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {},
                0x00782190ULL,
                "gFastIPI = 0 (use GICv3 PE_cpu_signal)"
            });
        }
        if (!is_defined_in_inputs("_current_percpu_base")) {
            upsert_binding(opts.external_bindings, {
                "_current_percpu_base",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xD538D080u, // MRS X0, TPIDR_EL1
                    0xB40000A0u, // CBZ X0, +20 (ret 0)
                    0xF940DC00u, // LDR X0, [X0, #440] (machine.CpuDatap)
                    0xB4000060u, // CBZ X0, +12 (ret 0)
                    0xB9400000u, // LDR W0, [X0] (cpu_number)
                    0xD374CC00u, // LSL X0, X0, #12 (cpu_number * 0x1000)
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Per-CPU base = current_thread()->CpuDatap->cpu_number * 0x1000"
            });
        }
        if (!is_defined_in_inputs("_lck_mtx_lock")) {
            upsert_binding(opts.external_bindings, {
                "_lck_mtx_lock",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xD538D082u, // MRS X2, TPIDR_EL1
                    0xB2400042u, // ORR X2, X2, #1
                    0xC85FFC01u, // LDAXR X1, [X0]
                    0xB5FFFFE1u, // CBNZ X1, .-4
                    0xC803FC02u, // STLXR W3, X2, [X0]
                    0x35FFFFA3u, // CBNZ W3, .-12
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic LDAXR/STLXR mutex acquire"
            });
        }
        if (!is_defined_in_inputs("_lck_mtx_unlock")) {
            upsert_binding(opts.external_bindings, {
                "_lck_mtx_unlock",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xC89FFC1Fu, // STLR XZR, [X0]
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic STLR mutex release"
            });
        }
        if (!is_defined_in_inputs("_lck_mtx_destroy")) {
            upsert_binding(opts.external_bindings, {
                "_lck_mtx_destroy",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x529FFFE1u, // MOVZ W1, #0xFFFF
                    0xF9000001u, // STR X1, [X0]
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Mutex destroy sentinel"
            });
        }
        if (!is_defined_in_inputs("_lck_mtx_assert")) {
            upsert_binding(opts.external_bindings, {
                "_lck_mtx_assert",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0xD65F03C0u},
                0ULL,
                "Mutex assert"
            });
        }
        if (!is_defined_in_inputs("_task_lock")) {
            upsert_binding(opts.external_bindings, {
                "_task_lock",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xD538D082u, 0xB2400042u, 0xC85FFC01u, 0xB5FFFFE1u,
                    0xC803FC02u, 0x35FFFFA3u, 0xD65F03C0u,
                },
                0ULL,
                "Atomic task->lock acquire"
            });
        }
        if (!is_defined_in_inputs("_task_unlock")) {
            upsert_binding(opts.external_bindings, {
                "_task_unlock",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0xC89FFC1Fu, 0xD65F03C0u},
                0ULL,
                "Atomic task->lock release"
            });
        }
        if (!is_defined_in_inputs("_os_ref_release_barrier_internal")) {
            upsert_binding(opts.external_bindings, {
                "_os_ref_release_barrier_internal",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x885FFC02u, // LDAXR W2, [X0]
                    0x51000442u, // SUB W2, W2, #1
                    0x8803FC02u, // STLXR W3, W2, [X0]
                    0x35FFFFA3u, // CBNZ W3, .-12
                    0x2A0203E0u, // MOV W0, W2
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic os_ref_release_barrier_internal"
            });
        }
        if (!is_defined_in_inputs("_os_ref_retain_internal")) {
            upsert_binding(opts.external_bindings, {
                "_os_ref_retain_internal",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x885FFC02u, // LDAXR W2, [X0]
                    0x11000442u, // ADD W2, W2, #1
                    0x8803FC02u, // STLXR W3, W2, [X0]
                    0x35FFFFA3u, // CBNZ W3, .-12
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic os_ref_retain_internal"
            });
        }
        static const char* const kTermZeroRetSyms[] = {
            "_thread_depress_abort_locked",
            "_ipc_thread_port_unpin",
            "_ipc_thread_disable",
            "_ipc_thread_terminate",
            "_pal_thread_terminate_self",
            "_thread_sched_call",
            "_work_interval_thread_terminate",
            "_thread_policy_reset",
            "_bank_swap_thread_bank_ledger",
            "_uthread_cleanup",
            "_uthread_destroy",
            "_proc_thread_qos_deallocate",
            "_ledger_dereference",
            "_turnstile_compact_id_put",
            "_ipc_voucher_release",
            "_kfree_data",
            "_kfree_ext",
            "_recount_thread_deinit",
            "_machine_thread_destroy",
            "_task_deallocate_grp",
            "_ctid_table_remove",
            "_thread_ro_destroy",
            "_zfree",
            "_zfree_ro",
            "_mpsc_daemon_enqueue",
            "_thread_affinity_terminate",
            "_thead_remove_taskwatch",
            "_get_bsdthread_info",
            "_coalitions_remove_task",
            "_timer_call_cancel",
            "_delay",
            "_task_is_exec_copy",
            "_task_is_a_corpse_fork",
            "_recount_task_rollup_thread",
            "_timer_grab",
            "_ml_gpu_stat",
            "_thread_update_qos_cpu_time",
            "_kpc_thread_destroy",
            "_timer_call_free",
            "_thread_group_release",
            "_compact_id_put",
            "_zone_id_require",
            "_ipc_thread_reset",
            "_thread_stack_enqueue",
            "_smr_ack_ipi",
        };
        for (const char* sym : kTermZeroRetSyms) {
            if (!is_defined_in_inputs(sym)) {
                upsert_binding(opts.external_bindings, {
                    sym,
                    SymbolProvenanceClassification::TestHarnessStub,
                    {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                    0ULL,
                    "Bounded C287 termination subsystem stub"
                });
            }
        }
        // Global data slots for thread_terminate_queue_invoke / thread_deallocate_complete
        struct TermDataBinding { const char* sym; std::uint64_t va; };
        const TermDataBinding term_data[] = {
            {"_thread_zone",             0x00782200ULL},
            {"_tasks_threads_lock",      0x00782220ULL},
            {"_threads",                 0x00782240ULL},
            {"_terminated_threads",      0x00782260ULL},
            {"_threads_count",           0x00782280ULL},
            {"_terminated_threads_count",0x00782288ULL},
            {"_thread_terminate_queue",  0x007822A0ULL},
            {"_thread_deallocate_queue", 0x007822E0ULL},
        };
        for (const auto& td : term_data) {
            if (!is_defined_in_inputs(td.sym)) {
                upsert_binding(opts.external_bindings, {
                    td.sym,
                    SymbolProvenanceClassification::TestHarnessStub,
                    {},
                    td.va,
                    "C287 termination/reaper global data slot"
                });
            }
        }
    }
    if (!is_defined_in_inputs("_sched_edge_cluster_cumulative_count")) {
        upsert_binding(opts.external_bindings, {
            "_sched_edge_cluster_cumulative_count",
            SymbolProvenanceClassification::TestHarnessStub,
            {0x52800000u, 0xD65F03C0u}, // MOV W0, #0; RET
            0ULL,
            "Bounded sched_edge_cluster_cumulative_count -> 0 (dualq mode)"
        });
    }
    if (!use_dualq_waitq && !is_defined_in_inputs("_sched_edge_dispatch")) {
        upsert_binding(opts.external_bindings, {
            "_sched_edge_dispatch",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00781000ULL,
            "sched_edge_dispatch table"
        });
    }
    if (!is_defined_in_inputs("_task_ledgers")) {
        upsert_binding(opts.external_bindings, {
            "_task_ledgers",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x007802A8ULL,
            "task_ledgers = 0"
        });
    }
    if (!is_defined_in_inputs("_thread_get_tag")) {
        upsert_binding(opts.external_bindings, {
            "_thread_get_tag",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "thread_get_tag -> 0"
        });
    }
    if (!is_defined_in_inputs("_thread_group_get")) {
        upsert_binding(opts.external_bindings, {
            "_thread_group_get",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "thread_group_get -> NULL"
        });
    }
    if (!is_defined_in_inputs("_thread_group_get_id")) {
        upsert_binding(opts.external_bindings, {
            "_thread_group_get_id",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "thread_group_get_id -> 0"
        });
    }
    if (!is_defined_in_inputs("_thread_group_get_machine_data")) {
        upsert_binding(opts.external_bindings, {
            "_thread_group_get_machine_data",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
            0ULL,
            "thread_group_get_machine_data -> NULL"
        });
    }
    if (!is_defined_in_inputs("_pset_node_lock")) {
        upsert_binding(opts.external_bindings, {
            "_pset_node_lock",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00780440ULL,
            "pset_node_lock ticket lock"
        });
    }
    if (!is_defined_in_inputs("_pset_node0")) {
        upsert_binding(opts.external_bindings, {
            "_pset_node0",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00780460ULL,
            "pset_node0"
        });
    }
    if (!is_defined_in_inputs("_pset_array")) {
        upsert_binding(opts.external_bindings, {
            "_pset_array",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00780500ULL,
            "pset_array"
        });
    }
    if (!is_defined_in_inputs("_thread_ledgers")) {
        upsert_binding(opts.external_bindings, {
            "_thread_ledgers",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x007802B0ULL,
            "thread_ledgers = 0"
        });
    }
    if (!is_defined_in_inputs("_bank_ledgers")) {
        upsert_binding(opts.external_bindings, {
            "_bank_ledgers",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x007802B8ULL,
            "bank_ledgers = 0"
        });
    }
    if (!is_defined_in_inputs("_kperf_lazy_cpu_action")) {
        upsert_binding(opts.external_bindings, {
            "_kperf_lazy_cpu_action",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00780298ULL,
            "kperf_lazy_cpu_action = 0"
        });
    }
    if (!is_defined_in_inputs("_kperf_on_cpu_active")) {
        upsert_binding(opts.external_bindings, {
            "_kperf_on_cpu_active",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x007802A0ULL,
            "kperf_on_cpu_active = 0"
        });
    }
    // _pset_lck_grp: inline lck_grp_t struct (328 bytes under CONFIG_DTRACE=1) passed by address (&pset_lck_grp).
    if (!is_defined_in_inputs("_pset_lck_grp")) {
        upsert_binding(opts.external_bindings, {
            "_pset_lck_grp",
            SymbolProvenanceClassification::TestHarnessStub,
            {},
            0x007805C0ULL,
            "pset_lck_grp inline lck_grp_t (328 bytes at 0x007805C0)"
        });
    }
    // _xcall_ack_timeout_abstime: IPI acknowledgement timeout (uint64_t, absolute timebase ticks).
    // Placed at 0x00780740 (well past 328-byte _pset_lck_grp ending at 0x00780708).
    if (!is_defined_in_inputs("_xcall_ack_timeout_abstime")) {
        upsert_binding(opts.external_bindings, {
            "_xcall_ack_timeout_abstime",
            SymbolProvenanceClassification::TestHarnessStub,
            {},
            0x00780740ULL,
            "xcall_ack_timeout_abstime = 0x100000000 ticks"
        });
    }
    if (use_dualq_waitq && !is_defined_in_inputs("_processor_array")) {
        upsert_binding(opts.external_bindings, {
            "_processor_array",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00780900ULL,
            "processor_array[MAX_CPUS] pointer table"
        });
    }
    // _waitq_lck_grp: inline lck_grp_t struct (328 bytes under CONFIG_DTRACE=1) for waitq.o.
    if (use_dualq_waitq && !is_defined_in_inputs("_waitq_lck_grp")) {
        upsert_binding(opts.external_bindings, {
            "_waitq_lck_grp",
            SymbolProvenanceClassification::TestHarnessStub,
            {},
            0x00780780ULL,
            "waitq_lck_grp inline lck_grp_t (328 bytes at 0x00780780)"
        });
    }
    if (!is_defined_in_inputs("__global_eventq")) {
        upsert_binding(opts.external_bindings, {
            "__global_eventq",
            SymbolProvenanceClassification::TestHarnessStub,
            {0xD2840000u, 0xF2A00E00u, 0xD65F03C0u}, // MOVZ X0, #0x2000; MOVK X0, #0x70, LSL #16; RET
            0ULL,
            "Bounded global_eventq -> 0x00702000"
        });
    }

    for (const auto& b : cfg.extra_bindings) {
        upsert_binding(opts.external_bindings, b);
    }

    if (out_mem.size() < cfg.ram_size_bytes) {
        out_error = "Guest memory buffer smaller than cfg.ram_size_bytes";
        return false;
    }

    // Pass 1: stage objects to resolve final VAs of all _lck_ticket_* targets and trampolines.
    out_mem.reset_zero();
    out_link = MachOObjectIntegrator::stage_objects_in_memory(inputs, opts, out_mem);
    if (!out_link.is_success()) {
        out_error = out_link.error_message;
        return false;
    }

    std::uint64_t t_init = 0, t_lock = 0, t_lock_np = 0, t_try = 0, t_try_np = 0;
    std::uint64_t t_unlock = 0, t_destroy = 0, t_assert_own = 0, t_assert_not = 0;
    if (!out_link.find_symbol_va("_lck_ticket_init", t_init) ||
        !out_link.find_symbol_va("_lck_ticket_lock", t_lock) ||
        !out_link.find_symbol_va("_lck_ticket_lock_nopreempt", t_lock_np) ||
        !out_link.find_symbol_va("_lck_ticket_lock_try", t_try) ||
        !out_link.find_symbol_va("_lck_ticket_lock_try_nopreempt", t_try_np) ||
        !out_link.find_symbol_va("_lck_ticket_unlock", t_unlock) ||
        !out_link.find_symbol_va("_lck_ticket_destroy", t_destroy) ||
        !out_link.find_symbol_va("_lck_ticket_assert_owned", t_assert_own) ||
        !out_link.find_symbol_va("_lck_ticket_assert_not_owned", t_assert_not)) {
        out_error = "Missing genuine _lck_ticket_* symbols from lock_ticket.o";
        return false;
    }

    auto patch_trampoline_b = [&](const char* sym, std::size_t insn_idx, std::uint64_t target_va) -> bool {
        std::uint64_t stub_va = 0;
        if (!out_link.find_symbol_va(sym, stub_va)) {
            out_error = std::string("Missing trampoline symbol: ") + sym;
            return false;
        }
        std::uint32_t branch_insn = 0;
        if (!encode_arm64_b(stub_va + static_cast<std::uint64_t>(insn_idx) * 4ULL, target_va, branch_insn)) {
            out_error = std::string("ARM64 B range overflow for trampoline ") + sym;
            return false;
        }
        for (auto& b : opts.external_bindings) {
            if (b.symbol_name == sym && insn_idx < b.stub_instructions.size()) {
                b.stub_instructions[insn_idx] = branch_insn;
                return true;
            }
        }
        return false;
    };

    if (!patch_trampoline_b("_lck_spin_init", 0, t_init) ||
        !patch_trampoline_b("_arm_usimple_lock_init", 1, t_init) ||
        !patch_trampoline_b("_lck_spin_lock", 1, t_lock) ||
        !patch_trampoline_b("_lck_spin_lock_nopreempt", 1, t_lock_np) ||
        !patch_trampoline_b("_lck_spin_try_lock", 1, t_try) ||
        !patch_trampoline_b("_lck_spin_try_lock_nopreempt", 1, t_try_np) ||
        !patch_trampoline_b("_lck_spin_unlock", 0, t_unlock) ||
        !patch_trampoline_b("_lck_spin_destroy", 0, t_destroy) ||
        !patch_trampoline_b("_lck_spin_assert", 5, t_assert_own) ||
        !patch_trampoline_b("_lck_spin_assert", 6, t_assert_not)) {
        return false;
    }
    std::uint64_t panic_va = 0;
    if (out_link.find_symbol_va("_panic", panic_va)) {
        (void)patch_trampoline_b("_lck_spin_assert", 4, panic_va);
    }

    // Pass 2: re-stage with final encoded trampoline instructions so out_link and out_mem match.
    out_mem.reset_zero();
    out_link = MachOObjectIntegrator::stage_objects_in_memory(inputs, opts, out_mem);
    if (!out_link.is_success()) {
        out_error = out_link.error_message;
        return false;
    }

    // Initialize lockstat / timeout / percpu-slot guest data words.
    const std::uint64_t bias = cfg.virtual_base_bias;
    std::uint64_t va = 0;
    if (out_link.find_symbol_va("_not_in_kdp", va)) {
        out_mem.write_u32(static_cast<std::size_t>(va - bias), 1u);
    }
    if (out_link.find_symbol_va("_TLockTimeOut", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), 0x100000ULL);
    }
    if (out_link.find_symbol_va("_dtrace_spin_threshold", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), 0ULL);
    }
    if (out_link.find_symbol_va("_percpu_slot_lck_spinlock_to_info", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), 0x40ULL);
    }
    if (out_link.find_symbol_va("_master_processor", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), kPercpuSlotProcessorVa);
    }
    if (out_link.find_symbol_va("_kernel_task", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), 0x00658000ULL);
    }
    if (out_link.find_symbol_va("_pset_node_lock", va)) {
        out_mem.write_u32(static_cast<std::size_t>(va + 8u - bias), 0u);
    }
    std::uint64_t pset0_va = 0, pset_arr_va = 0, pset_node0_va = 0;
    if (out_link.find_symbol_va("_pset0", pset0_va) && out_link.find_symbol_va("_pset_array", pset_arr_va)) {
        out_mem.write_u64(static_cast<std::size_t>(pset_arr_va - bias), pset0_va);
    }
    if (pset0_va != 0 && out_link.find_symbol_va("_pset_node0", pset_node0_va)) {
        out_mem.write_u64(static_cast<std::size_t>(pset_node0_va - bias), pset0_va); // psets
        out_mem.write_u32(static_cast<std::size_t>(pset_node0_va + 0x24u - bias), 1u);
        for (std::uint64_t off = 0x28u; off <= 0x48u; off += 8u) {
            out_mem.write_u64(static_cast<std::size_t>(pset_node0_va + off - bias), 1ULL);
        }
    }
    std::uint64_t pc_switch_slot = 0, pc_switch_def = 0;
    if (out_link.find_symbol_va("_sched_perfcontrol_switch", pc_switch_slot) &&
        out_link.find_symbol_va("_sched_perfcontrol_switch_default", pc_switch_def)) {
        out_mem.write_u64(static_cast<std::size_t>(pc_switch_slot - bias),
                          sign_xnu_pointer(cfg.pac_keys, pc_switch_def, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA));
    }
    std::uint64_t pc_csw_slot = 0, pc_csw_def = 0;
    if (out_link.find_symbol_va("_sched_perfcontrol_csw", pc_csw_slot) &&
        out_link.find_symbol_va("_sched_perfcontrol_csw_default", pc_csw_def)) {
        out_mem.write_u64(static_cast<std::size_t>(pc_csw_slot - bias),
                          sign_xnu_pointer(cfg.pac_keys, pc_csw_def, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA));
    }
    constexpr std::uint64_t kPerfcontrolRetStubVa = 0x00780420ULL;
    out_mem.write_u32(static_cast<std::size_t>(kPerfcontrolRetStubVa - bias), 0xD65F03C0u); // RET
    for (const char* pc_sym : {"_sched_perfcontrol_offcore", "_sched_perfcontrol_oncore", "_cpu_qos_update"}) {
        std::uint64_t pc_slot = 0;
        if (out_link.find_symbol_va(pc_sym, pc_slot)) {
            out_mem.write_u64(static_cast<std::size_t>(pc_slot - bias),
                              sign_xnu_pointer(cfg.pac_keys, kPerfcontrolRetStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA));
        }
    }
    std::uint64_t edge_disp_va = 0;
    if (!use_dualq_waitq && out_link.find_symbol_va("_sched_edge_dispatch", edge_disp_va)) {
        // choose_processor(pset, hint, thread): XNU contract requires that when it returns NULL,
        // it has already released the pset sched_lock (at pset+0x100). Our stub must therefore:
        //   1. Unlock pset->sched_lock (ADD X0,X0,#0x100; BL lck_ticket_unlock)
        //   2. Return NULL (MOV X0,XZR; RET)
        // Place this 4-instruction unlock-and-return stub at kChooseProcNullStubVa.
        constexpr std::uint64_t kChooseProcNullStubVa = 0x00780428ULL;
        // Look up _lck_ticket_unlock VA from the re-staged link (Pass 2).
        std::uint64_t t_unlock_va = 0;
        if (out_link.find_symbol_va("_lck_ticket_unlock", t_unlock_va)) {
            // Encode: STP X29, X30, [SP, #-16]!
            out_mem.write_u32(static_cast<std::size_t>(kChooseProcNullStubVa + 0u - bias), 0xA9BF7BFDu);
            // Encode: ADD X0, X0, #0x100
            out_mem.write_u32(static_cast<std::size_t>(kChooseProcNullStubVa + 4u - bias), 0x91040000u);
            // Encode: BL _lck_ticket_unlock (from kChooseProcNullStubVa+8)
            const std::uint64_t bl_from = kChooseProcNullStubVa + 8ULL;
            const std::int64_t bl_delta = static_cast<std::int64_t>(t_unlock_va) - static_cast<std::int64_t>(bl_from);
            const std::uint32_t bl_imm26 = static_cast<std::uint32_t>((bl_delta >> 2) & 0x03FFFFFFLL);
            out_mem.write_u32(static_cast<std::size_t>(bl_from - bias), 0x94000000u | bl_imm26); // BL
            // Encode: MOV X0, XZR (return NULL)
            out_mem.write_u32(static_cast<std::size_t>(kChooseProcNullStubVa + 12u - bias), 0xAA1F03E0u);
            // Encode: LDP X29, X30, [SP], #16
            out_mem.write_u32(static_cast<std::size_t>(kChooseProcNullStubVa + 16u - bias), 0xA8C17BFDu);
            // Encode: RET
            out_mem.write_u32(static_cast<std::size_t>(kChooseProcNullStubVa + 20u - bias), 0xD65F03C0u);
            // Fill sched_edge_dispatch table (0x190 bytes under CONFIG_THREAD_GROUPS=1):
            //   +0x00 (sched_name): "edge" string at 0x007803E0
            //   +0x50 (choose_node): returns &pset_node0 (or 0 if not found)
            //   +0x58 (choose_processor): unlocks pset->sched_lock and returns NULL
            //   +0x60 (processor_enqueue): sets thread->runq = processor (X1+0x20 = X0)
            //   +0x98 (initial_quantum_size): returns 0x10000 (assert3u(new_quantum, >, 0))
            //   +0xE8..+0xF0 (multiple_psets_enabled, sched_groups_enabled, avoid_processor_enabled): 0 (FALSE)
            //   +0x100 (processor_balance): unlocks pset->sched_lock and returns 0
            //   all other slots: return 0 without unlocking pset->sched_lock.
            constexpr std::uint64_t kEdgeChooseNodeStubVa = 0x007803D0ULL;
            const std::uint32_t node_lo16 = static_cast<std::uint32_t>(pset_node0_va & 0xFFFFULL);
            const std::uint32_t node_hi16 = static_cast<std::uint32_t>((pset_node0_va >> 16u) & 0xFFFFULL);
            out_mem.write_u32(static_cast<std::size_t>(kEdgeChooseNodeStubVa + 0u - bias), 0xD2800000u | (node_lo16 << 5u)); // MOVZ X0, #lo16
            out_mem.write_u32(static_cast<std::size_t>(kEdgeChooseNodeStubVa + 4u - bias), 0xF2A00000u | (node_hi16 << 5u)); // MOVK X0, #hi16, LSL #16
            out_mem.write_u32(static_cast<std::size_t>(kEdgeChooseNodeStubVa + 8u - bias), 0xD65F03C0u); // RET
            constexpr std::uint64_t kEdgeNameStrVa = 0x007803E0ULL;
            out_mem.write_u64(static_cast<std::size_t>(kEdgeNameStrVa - bias), 0x0000000065676465ULL); // "edge\0"
            constexpr std::uint64_t kEdgeEnqueueStubVa = 0x007803F0ULL;
            out_mem.write_u32(static_cast<std::size_t>(kEdgeEnqueueStubVa + 0u - bias), 0xF9001020u); // STR X0, [X1, #0x20]
            out_mem.write_u32(static_cast<std::size_t>(kEdgeEnqueueStubVa + 4u - bias), 0x52800000u); // MOV W0, #0
            out_mem.write_u32(static_cast<std::size_t>(kEdgeEnqueueStubVa + 8u - bias), 0xD65F03C0u); // RET
            constexpr std::uint64_t kEdgeQuantumStubVa = 0x00780408ULL;
            out_mem.write_u32(static_cast<std::size_t>(kEdgeQuantumStubVa + 0u - bias), 0xD2A00020u); // MOVZ X0, #1, LSL #16
            out_mem.write_u32(static_cast<std::size_t>(kEdgeQuantumStubVa + 4u - bias), 0xD65F03C0u); // RET
            constexpr std::uint64_t kEdgeReturnZeroStubVa = 0x00780418ULL;
            out_mem.write_u32(static_cast<std::size_t>(kEdgeReturnZeroStubVa + 0u - bias), 0xAA1F03E0u); // MOV X0, XZR
            out_mem.write_u32(static_cast<std::size_t>(kEdgeReturnZeroStubVa + 4u - bias), 0xD65F03C0u); // RET
            const std::uint64_t signed_zero_stub = sign_xnu_pointer(
                cfg.pac_keys, kEdgeReturnZeroStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
            const std::uint64_t signed_choose_node_stub = sign_xnu_pointer(
                cfg.pac_keys, kEdgeChooseNodeStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
            const std::uint64_t signed_null_stub = sign_xnu_pointer(
                cfg.pac_keys, kChooseProcNullStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
            const std::uint64_t signed_enqueue_stub = sign_xnu_pointer(
                cfg.pac_keys, kEdgeEnqueueStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
            const std::uint64_t signed_quantum_stub = sign_xnu_pointer(
                cfg.pac_keys, kEdgeQuantumStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
            for (std::uint64_t off = 0; off < 0x190ULL; off += 8ULL) {
                std::uint64_t val = signed_zero_stub;
                if (off == 0x00ULL) {
                    val = kEdgeNameStrVa;
                } else if (off == 0x50ULL) {
                    val = signed_choose_node_stub;
                } else if (off == 0x58ULL || off == 0x100ULL) {
                    val = signed_null_stub;
                } else if (off == 0x60ULL) {
                    val = signed_enqueue_stub;
                } else if (off == 0x98ULL) {
                    val = signed_quantum_stub;
                } else if (off == 0xE8ULL || off == 0xF0ULL) {
                    val = 0ULL; // multiple_psets_enabled=0, sched_groups_enabled=0, avoid_processor_enabled=0
                }
                out_mem.write_u64(static_cast<std::size_t>(edge_disp_va + off - bias), val);
            }
        } else {
            // Fallback: bare RET stub if lck_ticket_unlock not found (should not happen).
            const std::uint64_t signed_ret = sign_xnu_pointer(
                cfg.pac_keys, kPerfcontrolRetStubVa, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
            for (std::uint64_t off = 0; off < 0x190ULL; off += 8ULL) {
                out_mem.write_u64(static_cast<std::size_t>(edge_disp_va + off - bias), signed_ret);
            }
        }
    }
    // Initialize _pset_lck_grp inline lck_grp_t (328 bytes under CONFIG_DTRACE=1):
    // refcnt=1 at +0x00, attr_id=0 at +0x04, counters=0 at +0x08..+0x17, lck_grp_name="pset" at +0x18.
    if (out_link.find_symbol_va("_pset_lck_grp", va)) {
        for (std::size_t off = 0; off < 328u; off += 8u) {
            out_mem.write_u64(static_cast<std::size_t>(va - bias + off), 0ULL);
        }
        out_mem.write_u32(static_cast<std::size_t>(va - bias), 1u); // lck_grp_refcnt = 1
        out_mem.write_u64(static_cast<std::size_t>(va + 0x18u - bias), 0x0000000074657370ULL); // "pset\0"
    }
    // Initialize _xcall_ack_timeout_abstime: large value ensures IPI timeout never triggers.
    if (out_link.find_symbol_va("_xcall_ack_timeout_abstime", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), 0x100000000ULL);
    }
    if (use_dualq_waitq) {
        if (out_link.find_symbol_va("_waitq_lck_grp", va)) {
            for (std::size_t off = 0; off < 328u; off += 8u) {
                out_mem.write_u64(static_cast<std::size_t>(va - bias + off), 0ULL);
            }
            out_mem.write_u32(static_cast<std::size_t>(va - bias), 1u);
            out_mem.write_u64(static_cast<std::size_t>(va + 0x18u - bias), 0x0000007174696177ULL); // "waitq\0"
        }
        auto init_run_queue_mem = [&](std::uint64_t rq_va) {
            // highq = -1; bitmap, count, urgency, and circle_queue_head_t queues[] are already zeroed.
            out_mem.write_u32(static_cast<std::size_t>(rq_va + 0u - bias), 0xFFFFFFFFu); // highq = -1
        };
        if (pset0_va != 0) {
            // Initialize _pset0 for genuine dualq choose_processor / run_queue_enqueue
            out_mem.write_u32(static_cast<std::size_t>(pset0_va + 0u - bias), 0u);    // pset_id = 0
            out_mem.write_u32(static_cast<std::size_t>(pset0_va + 4u - bias), 1u);    // online_processor_count = 1
            out_mem.write_u32(static_cast<std::size_t>(pset0_va + 20u - bias), 0xFFFFFFFFu); // last_chosen = -1
            out_mem.write_u64(static_cast<std::size_t>(pset0_va + 88u - bias), 1ULL); // cpu_bitmask = 1
            out_mem.write_u64(static_cast<std::size_t>(pset0_va + 96u - bias), 1ULL); // recommended_bitmask = 1
            out_mem.write_u64(static_cast<std::size_t>(pset0_va + 104u + 4u * 8u - bias), 1ULL); // cpu_state_map[PROCESSOR_RUNNING=4] = 1
            out_mem.write_u64(static_cast<std::size_t>(pset0_va + 160u - bias), 1ULL); // primary_map = 1
            out_mem.write_u64(static_cast<std::size_t>(pset0_va + 176u - bias), 1ULL); // cpu_available_map = 1
            out_mem.write_u64(static_cast<std::size_t>(pset0_va + 15664u - bias), pset_node0_va); // node
            out_mem.write_u32(static_cast<std::size_t>(pset0_va + 15920u - bias), 0xFFFFFFFFu); // cpu_preferred_last_chosen = -1
            init_run_queue_mem(pset0_va + 272ULL); // pset_runq
        }
        // Initialize boot processor (kPercpuSlotProcessorVa = 0x00650080) and processor_array[0]
        constexpr std::uint64_t kBootProcVa = 0x00650080ULL;
        if (out_link.find_symbol_va("_processor_array", va)) {
            out_mem.write_u64(static_cast<std::size_t>(va - bias), kBootProcVa);
        }
        out_mem.write_u32(static_cast<std::size_t>(kBootProcVa + 0u - bias), 4u); // PROCESSOR_RUNNING = 4
        out_mem.write_u8(static_cast<std::size_t>(kBootProcVa + 5u - bias), 1u);  // is_recommended = true
        out_mem.write_u64(static_cast<std::size_t>(kBootProcVa + 40u - bias), pset0_va); // processor_set
        out_mem.write_u32(static_cast<std::size_t>(kBootProcVa + 84u - bias), 0u); // cpu_id = 0
        out_mem.write_u64(static_cast<std::size_t>(kBootProcVa + 1392u - bias), kBootProcVa); // processor_primary
        init_run_queue_mem(kBootProcVa + 512ULL); // processor->runq
    }
    (void)kLckToInfoScratchVa;
    return true;
}

void XnuContinuationSchedulerRunner::configure_arm64e_cpu(::CPU& cpu,
                                                          const winios::cpu::PacKeyRing& keys,
                                                          std::uint64_t sp_el1,
                                                          bool pan_enabled,
                                                          std::uint8_t daif) {
    cpu.reset();
    cpu.set_current_el(1);
    cpu.set_sp_sel(true);
    cpu.set_sp_el1(sp_el1);
    cpu.set_architectural_exceptions(true);
    cpu.set_vbar_el1(0x007F0000ULL);
    cpu.set_sctlr_el1((1ULL << 31u) | (1ULL << 30u)); // EnIA=1, EnIB=1
    cpu.set_cpacr_el1(3ULL << 20u);                    // FPEN=0b11
    cpu.set_daif(daif);
    cpu.set_pstate_pan(pan_enabled);
    cpu.set_pac_keyring(keys);
}

XnuStepExecutionReport XnuContinuationSchedulerRunner::run_bounded(
    ::CPU& cpu,
    ::Memory& mem,
    std::uint64_t entry_va,
    std::uint64_t sentinel_va,
    std::uint64_t max_steps,
    const std::vector<std::uint64_t>& boundary_halt_vas) {

    XnuStepExecutionReport rep;
    rep.entry_va = entry_va;
    cpu.set_program_counter(entry_va);

    for (std::uint64_t step = 0; step < max_steps; ++step) {
        const std::uint64_t pc = cpu.get_program_counter();
        rep.pc_trace.push_back(pc);

        if (pc == sentinel_va) {
            rep.completed = true;
            rep.halt_reason = "Reached sentinel return VA";
            break;
        }
        if (std::find(boundary_halt_vas.begin(), boundary_halt_vas.end(), pc) != boundary_halt_vas.end()) {
            rep.hit_boundary_halt = true;
            rep.halt_reason = "Reached explicit uncompiled upstream boundary VA";
            break;
        }

        try {
            cpu.step(mem);
        } catch (const std::exception& e) {
            rep.hit_trapped_exception = true;
            rep.final_pc = pc;
            rep.halt_reason = std::string("Host exception at PC=0x") +
                              ([](std::uint64_t v) {
                                  char buf[32];
                                  std::snprintf(buf, sizeof(buf), "%llx", static_cast<unsigned long long>(v));
                                  return std::string(buf);
                              })(pc) + ": " + e.what();
            break;
        }
        ++rep.steps_executed;

        if (cpu.exception_taken_in_step()) {
            rep.hit_trapped_exception = true;
            rep.esr_el1 = cpu.get_esr_el1();
            rep.halt_reason = "Architectural exception taken";
            break;
        }
    }

    rep.final_pc = cpu.get_program_counter();
    rep.x0 = cpu.read_register(0);
    rep.sp = cpu.get_stack_pointer();
    rep.daif = cpu.get_daif();
    rep.pstate_ssbs = cpu.get_pstate_ssbs();
    rep.pstate_pan = cpu.get_pstate_pan();
    if (!rep.completed && !rep.hit_trapped_exception && !rep.hit_boundary_halt && rep.halt_reason.empty()) {
        rep.halt_reason = "Step limit reached";
    }
    return rep;
}

std::uint64_t XnuContinuationSchedulerRunner::sign_xnu_pointer(
    const winios::cpu::PacKeyRing& keys,
    std::uint64_t target_va,
    std::uint16_t diversifier,
    std::uint64_t slot_va,
    bool addr_div,
    winios::cpu::PacKeyType key_type) {
    winios::cpu::Arm64ePointerAuth pac(winios::cpu::PacFaultMode::TrapException);
    pac.set_keyring(keys);
    const std::uint64_t mod = addr_div
        ? ((slot_va & 0x0000FFFFFFFFFFFFULL) | (static_cast<std::uint64_t>(diversifier) << 48u))
        : static_cast<std::uint64_t>(diversifier);
    return pac.sign_pointer(target_va, mod, key_type);
}

} // namespace winios::loader
