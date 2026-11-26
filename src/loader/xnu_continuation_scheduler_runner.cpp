#include "loader/xnu_continuation_scheduler_runner.h"

#include <algorithm>
#include <filesystem>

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
    opts.enable_authenticated_pointer_signing = false;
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

        cpu.step(mem);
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
