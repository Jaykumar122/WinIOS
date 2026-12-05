#include "loader/xnu_continuation_scheduler_runner.h"

#include "kernel/xnu_thread_task_abi.h"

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

    const bool use_c291 = cfg.use_genuine_c291_closure;
    const bool use_c290 = cfg.use_genuine_c290_closure || use_c291;
    const bool use_c289 = cfg.use_genuine_c289_vm_pmap_closure || use_c290;
    const bool use_bootstrap = cfg.use_genuine_bootstrap_and_subsystems || use_c289;
    const bool use_term_ipi = cfg.use_genuine_termination_and_ipi || use_bootstrap;
    const bool use_dualq_waitq = cfg.use_genuine_dualq_and_waitq || use_term_ipi;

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
    opts.group_bootdata_init_entry_set = use_c289;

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

// Campaign 292: Architectural 16 KiB dual-TTBR (TTBR0 + 48/47/39-bit TTBR1)
// dynamic page-table-page allocator & pmap_enter machine-code generators.
std::uint32_t encode_b(std::size_t from_idx, std::size_t to_idx) {
    const std::int64_t diff = static_cast<std::int64_t>(to_idx) - static_cast<std::int64_t>(from_idx);
    return 0x14000000u | (static_cast<std::uint32_t>(diff) & 0x03FFFFFFu);
}

std::uint32_t encode_b_cond(std::size_t from_idx, std::size_t to_idx, std::uint32_t cond) {
    const std::int64_t diff = static_cast<std::int64_t>(to_idx) - static_cast<std::int64_t>(from_idx);
    return 0x54000000u | ((static_cast<std::uint32_t>(diff) & 0x7FFFFu) << 5u) | (cond & 0xFu);
}

std::uint32_t encode_cbz(std::size_t from_idx, std::size_t to_idx, std::uint32_t reg) {
    const std::int64_t diff = static_cast<std::int64_t>(to_idx) - static_cast<std::int64_t>(from_idx);
    return 0xB4000000u | ((static_cast<std::uint32_t>(diff) & 0x7FFFFu) << 5u) | (reg & 0x1Fu);
}

std::uint32_t encode_tbnz(std::size_t from_idx, std::size_t to_idx, std::uint32_t reg, std::uint32_t bit) {
    const std::int64_t diff = static_cast<std::int64_t>(to_idx) - static_cast<std::int64_t>(from_idx);
    const std::uint32_t b5 = (bit >> 5u) & 1u;
    const std::uint32_t b40 = bit & 0x1Fu;
    return 0x37000000u | (b5 << 31u) | (b40 << 19u) | ((static_cast<std::uint32_t>(diff) & 0x3FFFu) << 5u) | (reg & 0x1Fu);
}

std::vector<std::uint32_t> build_c292_pmap_pages_alloc_insns() {
    std::vector<std::uint32_t> c;
    c.push_back(0xD2868A09u); // MOVZ X9, #0x3450
    c.push_back(0xF2A00F09u); // MOVK X9, #0x78, LSL #16
    c.push_back(0xF940012Au); // LDR X10, [X9, #0]  (next_pn)
    c.push_back(0xF940052Bu); // LDR X11, [X9, #8]  (end_pn)
    c.push_back(0xEB0B015Fu); // CMP X10, X11
    const std::size_t bhs_fail = c.size();
    c.push_back(0u);          // B.HS fail (cond=2)
    c.push_back(0x9100054Cu); // ADD X12, X10, #1
    c.push_back(0xF900012Cu); // STR X12, [X9, #0]
    c.push_back(0xF940092Cu); // LDR X12, [X9, #16] (alloc_cnt)
    c.push_back(0x9100058Cu); // ADD X12, X12, #1
    c.push_back(0xF900092Cu); // STR X12, [X9, #16]
    c.push_back(0xD372C54Au); // LSL X10, X10, #14  (pa = pn << 14)
    c.push_back(0xAA0A03EDu); // MOV X13, X10
    c.push_back(0x9140114Eu); // ADD X14, X10, #0x4000
    c.push_back(0xA8817DBFu); // STP XZR, XZR, [X13], #16
    c.push_back(0xEB0E01BFu); // CMP X13, X14
    c.push_back(0x54FFFFC3u); // B.LO -8
    c.push_back(0xF900000Au); // STR X10, [X0]
    c.push_back(0x52800000u); // MOVZ W0, #0
    c.push_back(0xD65F03C0u); // RET
    const std::size_t fail_idx = c.size();
    c[bhs_fail] = encode_b_cond(bhs_fail, fail_idx, 2u);
    c.push_back(0xF9400D2Cu); // LDR X12, [X9, #24] (fail_cnt)
    c.push_back(0x9100058Cu); // ADD X12, X12, #1
    c.push_back(0xF9000D2Cu); // STR X12, [X9, #24]
    c.push_back(0x52800040u); // MOVZ W0, #2 (KERN_RESOURCE_SHORTAGE)
    c.push_back(0xD65F03C0u); // RET
    return c;
}

std::vector<std::uint32_t> build_c292_pmap_enter_insns(bool addr_mode) {
    std::vector<std::uint32_t> c;
    std::vector<std::size_t> call_sites;
    std::vector<std::size_t> fail_sites;

    auto emit_walk_or_alloc = [&](std::vector<std::size_t>* opt_block_hit = nullptr) {
        c.push_back(0xF86C792Au); // LDR X10, [X9, X12, LSL #3]
        c.push_back(0x9240054Eu); // AND X14, X10, #3
        c.push_back(0xF1000DDFu); // CMP X14, #3
        const std::size_t beq_follow = c.size();
        c.push_back(0u);          // B.EQ follow (cond=0)
        if (opt_block_hit) {
            c.push_back(0xF10005DFu); // CMP X14, #1
            opt_block_hit->push_back(c.size());
            c.push_back(0u);          // B.EQ success_ret (cond=0)
        }
        c.push_back(0x1000004Fu); // ADR X15, .+8
        call_sites.push_back(c.size());
        c.push_back(0u);          // B alloc_sub
        fail_sites.push_back(c.size());
        c.push_back(0u);          // CBZ X10, alloc_fail
        c.push_back(0xB240054Eu); // ORR X14, X10, #3
        c.push_back(0xF82C792Eu); // STR X14, [X9, X12, LSL #3]
        c.push_back(0xAA0A03E9u); // MOV X9, X10
        const std::size_t b_done = c.size();
        c.push_back(0u);          // B done
        const std::size_t follow_idx = c.size();
        c[beq_follow] = encode_b_cond(beq_follow, follow_idx, 0u);
        c.push_back(0xD34EFD49u); // LSR X9, X10, #14 (Rn=10: 10<<5=0x140)
        c.push_back(0xD372C529u); // LSL X9, X9, #14  (Rn=9: 9<<5=0x120)
        c.push_back(0xD370BD29u); // LSL X9, X9, #16  (Rn=9)
        c.push_back(0xD350FD29u); // LSR X9, X9, #16  (Rn=9)
        const std::size_t done_idx = c.size();
        c[b_done] = encode_b(b_done, done_idx);
    };

    if (addr_mode) {
        c.push_back(0xD34EFC42u); // LSR X2, X2, #14
    }
    const std::size_t tbnz_ttbr1 = c.size();
    c.push_back(0u); // TBNZ X1, #55, ttbr1

    std::vector<std::size_t> block_hits;
    c.push_back(0xD5382009u); // MRS X9, TTBR0_EL1
    c.push_back(0xD370BD29u); // LSL X9, X9, #16 (Rn=9)
    c.push_back(0xD350FD29u); // LSR X9, X9, #16 (Rn=9)
    c.push_back(0xD34EFD29u); // LSR X9, X9, #14 (Rn=9)
    c.push_back(0xD372C529u); // LSL X9, X9, #14 (Rn=9)
    c.push_back(0xD3598C2Cu); // UBFX X12, X1, #25, #11 (immr=25, imms=35)
    emit_walk_or_alloc(&block_hits);
    const std::size_t b_l3_from_ttbr0 = c.size();
    c.push_back(0u); // B l3_ready

    const std::size_t ttbr1_idx = c.size();
    c[tbnz_ttbr1] = encode_tbnz(tbnz_ttbr1, ttbr1_idx, 1u, 55u);
    c.push_back(0xD5382029u); // MRS X9, TTBR1_EL1
    c.push_back(0xD370BD29u); // LSL X9, X9, #16 (Rn=9)
    c.push_back(0xD350FD29u); // LSR X9, X9, #16 (Rn=9)
    c.push_back(0xD346FD29u); // LSR X9, X9, #6  (Rn=9)
    c.push_back(0xD37AE529u); // LSL X9, X9, #6  (Rn=9)
    c.push_back(0xD538204Du); // MRS X13, TCR_EL1
    c.push_back(0xD35055ADu); // UBFX X13, X13, #16, #6
    const std::size_t cbz_t1sz0 = c.size();
    c.push_back(0u);          // CBZ X13, do_l0
    c.push_back(0xF10041BFu); // CMP X13, #16
    const std::size_t bne_skip_l0 = c.size();
    c.push_back(0u);          // B.NE skip_l0
    const std::size_t do_l0_idx = c.size();
    c[cbz_t1sz0] = encode_cbz(cbz_t1sz0, do_l0_idx, 13u);
    c.push_back(0xD36FBC2Cu); // UBFX X12, X1, #47, #1 (immr=47, imms=47)
    emit_walk_or_alloc();

    const std::size_t skip_l0_idx = c.size();
    c[bne_skip_l0] = encode_b_cond(bne_skip_l0, skip_l0_idx, 1u);
    c.push_back(0xD364B82Cu); // UBFX X12, X1, #36, #11
    c.push_back(0xF10045BFu); // CMP X13, #17
    const std::size_t bls_l1_full = c.size();
    c.push_back(0u);          // B.LS l1_idx_ready
    c.push_back(0xD280038Eu); // MOVZ X14, #28
    c.push_back(0xCB0D01CEu); // SUB X14, X14, X13
    c.push_back(0xD280002Fu); // MOVZ X15, #1
    c.push_back(0x9ACE21EFu); // LSL X15, X15, X14
    c.push_back(0xD10005EFu); // SUB X15, X15, #1
    c.push_back(0x8A0F018Cu); // AND X12, X12, X15
    const std::size_t l1_idx_ready = c.size();
    c[bls_l1_full] = encode_b_cond(bls_l1_full, l1_idx_ready, 9u);
    emit_walk_or_alloc();

    c.push_back(0xD3598C2Cu); // UBFX X12, X1, #25, #11 (immr=25, imms=35)
    emit_walk_or_alloc();

    const std::size_t l3_ready_idx = c.size();
    c[b_l3_from_ttbr0] = encode_b(b_l3_from_ttbr0, l3_ready_idx);
    c.push_back(0xD34E602Cu); // UBFX X12, X1, #14, #11
    c.push_back(0xD372C44Bu); // LSL X11, X2, #14
    c.push_back(0xD280E06Eu); // MOVZ X14, #0x703
    c.push_back(0xAA0E016Bu); // ORR X11, X11, X14
    c.push_back(0x37080043u); // TBNZ W3, #1, +8
    c.push_back(0xB279016Bu); // ORR X11, X11, #0x80
    c.push_back(0x37100063u); // TBNZ W3, #2, +12
    c.push_back(0xD2E00C0Eu); // MOVZ X14, #0x0060, LSL #48
    c.push_back(0xAA0E016Bu); // ORR X11, X11, X14
    c.push_back(0xF82C792Bu); // STR X11, [X9, X12, LSL #3]
    c.push_back(0xD5033B9Fu); // DSB ISH
    c.push_back(0xD34CFC2Eu); // LSR X14, X1, #12
    c.push_back(0xD508836Eu); // TLBI VAAE1IS, X14
    c.push_back(0xD5033B9Fu); // DSB ISH
    c.push_back(0xD5033FDFu); // ISB

    const std::size_t success_idx = c.size();
    for (std::size_t bh : block_hits) {
        c[bh] = encode_b_cond(bh, success_idx, 0u);
    }
    c.push_back(0x52800000u); // MOVZ W0, #0
    c.push_back(0xD65F03C0u); // RET

    const std::size_t fail_idx = c.size();
    for (std::size_t fs_idx : fail_sites) {
        c[fs_idx] = encode_cbz(fs_idx, fail_idx, 10u);
    }
    c.push_back(0x52800040u); // MOVZ W0, #2
    c.push_back(0xD65F03C0u); // RET

    const std::size_t alloc_sub_idx = c.size();
    for (std::size_t cs : call_sites) {
        c[cs] = encode_b(cs, alloc_sub_idx);
    }
    c.push_back(0xD2868A0Au); // MOVZ X10, #0x3450
    c.push_back(0xF2A00F0Au); // MOVK X10, #0x78, LSL #16
    c.push_back(0xF940014Bu); // LDR X11, [X10, #0]
    c.push_back(0xF940054Eu); // LDR X14, [X10, #8]
    c.push_back(0xEB0E017Fu); // CMP X11, X14
    const std::size_t sub_bhs_fail = c.size();
    c.push_back(0u);          // B.HS sub_fail
    c.push_back(0x9100056Eu); // ADD X14, X11, #1
    c.push_back(0xF900014Eu); // STR X14, [X10, #0]
    c.push_back(0xF940094Eu); // LDR X14, [X10, #16]
    c.push_back(0x910005CEu); // ADD X14, X14, #1
    c.push_back(0xF900094Eu); // STR X14, [X10, #16]
    c.push_back(0xD372C56Au); // LSL X10, X11, #14
    c.push_back(0xAA0A03EBu); // MOV X11, X10
    c.push_back(0x9140114Eu); // ADD X14, X10, #0x4000
    c.push_back(0xA8817D7Fu); // STP XZR, XZR, [X11], #16
    c.push_back(0xEB0E017Fu); // CMP X11, X14
    c.push_back(0x54FFFFC3u); // B.LO -8
    c.push_back(0xD61F01E0u); // BR X15
    const std::size_t sub_fail_idx = c.size();
    c[sub_bhs_fail] = encode_b_cond(sub_bhs_fail, sub_fail_idx, 2u);
    c.push_back(0xF9400D4Eu); // LDR X14, [X10, #24]
    c.push_back(0x910005CEu); // ADD X14, X14, #1
    c.push_back(0xF9000D4Eu); // STR X14, [X10, #24]
    c.push_back(0xD280000Au); // MOVZ X10, #0
    c.push_back(0xD61F01E0u); // BR X15
    return c;
}

std::vector<std::uint32_t> build_c293_pmap_find_phys_insns() {
    std::vector<std::uint32_t> c;
    std::vector<std::size_t> miss_sites;

    auto emit_walk_only = [&]() {
        c.push_back(0xF86C792Au); // LDR X10, [X9, X12, LSL #3]
        c.push_back(0x9240054Eu); // AND X14, X10, #3
        c.push_back(0xF1000DDFu); // CMP X14, #3
        miss_sites.push_back(c.size());
        c.push_back(0u);          // B.NE miss (cond=1)
        c.push_back(0xD34EFD49u); // LSR X9, X10, #14
        c.push_back(0xD372C529u); // LSL X9, X9, #14
        c.push_back(0xD370BD29u); // LSL X9, X9, #16
        c.push_back(0xD350FD29u); // LSR X9, X9, #16
    };

    const std::size_t tbnz_ttbr1 = c.size();
    c.push_back(0u); // TBNZ X1, #55, ttbr1

    c.push_back(0xD5382009u); // MRS X9, TTBR0_EL1
    c.push_back(0xD370BD29u); // LSL X9, X9, #16
    c.push_back(0xD350FD29u); // LSR X9, X9, #16
    c.push_back(0xD34EFD29u); // LSR X9, X9, #14
    c.push_back(0xD372C529u); // LSL X9, X9, #14
    c.push_back(0xD3598C2Cu); // UBFX X12, X1, #25, #11
    c.push_back(0xF86C792Au); // LDR X10, [X9, X12, LSL #3]
    c.push_back(0x9240054Eu); // AND X14, X10, #3
    c.push_back(0xF10005DFu); // CMP X14, #1 (block?)
    const std::size_t beq_block = c.size();
    c.push_back(0u);          // B.EQ block_hit
    c.push_back(0xF1000DDFu); // CMP X14, #3
    miss_sites.push_back(c.size());
    c.push_back(0u);          // B.NE miss
    c.push_back(0xD34EFD49u); // LSR X9, X10, #14
    c.push_back(0xD372C529u); // LSL X9, X9, #14
    c.push_back(0xD370BD29u); // LSL X9, X9, #16
    c.push_back(0xD350FD29u); // LSR X9, X9, #16
    const std::size_t b_l3_from_ttbr0 = c.size();
    c.push_back(0u);          // B l3_ready

    const std::size_t block_hit_idx = c.size();
    c[beq_block] = encode_b_cond(beq_block, block_hit_idx, 0u);
    c.push_back(0xD370BD40u); // LSL X0, X10, #16
    c.push_back(0xD35EFC00u); // LSR X0, X0, #30
    c.push_back(0xD34E602Bu); // UBFX X11, X1, #14, #11
    c.push_back(0x8B0B0000u); // ADD X0, X0, X11
    c.push_back(0xD65F03C0u); // RET

    const std::size_t ttbr1_idx = c.size();
    c[tbnz_ttbr1] = encode_tbnz(tbnz_ttbr1, ttbr1_idx, 1u, 55u);
    c.push_back(0xD5382029u); // MRS X9, TTBR1_EL1
    c.push_back(0xD370BD29u); // LSL X9, X9, #16
    c.push_back(0xD350FD29u); // LSR X9, X9, #16
    c.push_back(0xD346FD29u); // LSR X9, X9, #6
    c.push_back(0xD37AE529u); // LSL X9, X9, #6
    c.push_back(0xD538204Du); // MRS X13, TCR_EL1
    c.push_back(0xD35055ADu); // UBFX X13, X13, #16, #6
    const std::size_t cbz_t1sz0 = c.size();
    c.push_back(0u);          // CBZ X13, do_l0
    c.push_back(0xF10041BFu); // CMP X13, #16
    const std::size_t bne_skip_l0 = c.size();
    c.push_back(0u);          // B.NE skip_l0
    const std::size_t do_l0_idx = c.size();
    c[cbz_t1sz0] = encode_cbz(cbz_t1sz0, do_l0_idx, 13u);
    c.push_back(0xD36FBC2Cu); // UBFX X12, X1, #47, #1
    emit_walk_only();

    const std::size_t skip_l0_idx = c.size();
    c[bne_skip_l0] = encode_b_cond(bne_skip_l0, skip_l0_idx, 1u);
    c.push_back(0xD364B82Cu); // UBFX X12, X1, #36, #11
    c.push_back(0xF10045BFu); // CMP X13, #17
    const std::size_t bls_l1_full = c.size();
    c.push_back(0u);          // B.LS l1_idx_ready
    c.push_back(0xD280038Eu); // MOVZ X14, #28
    c.push_back(0xCB0D01CEu); // SUB X14, X14, X13
    c.push_back(0xD280002Fu); // MOVZ X15, #1
    c.push_back(0x9ACE21EFu); // LSL X15, X15, X14
    c.push_back(0xD10005EFu); // SUB X15, X15, #1
    c.push_back(0x8A0F018Cu); // AND X12, X12, X15
    const std::size_t l1_idx_ready = c.size();
    c[bls_l1_full] = encode_b_cond(bls_l1_full, l1_idx_ready, 9u);
    emit_walk_only();

    c.push_back(0xD3598C2Cu); // UBFX X12, X1, #25, #11
    emit_walk_only();

    const std::size_t l3_ready_idx = c.size();
    c[b_l3_from_ttbr0] = encode_b(b_l3_from_ttbr0, l3_ready_idx);
    c.push_back(0xD34E602Cu); // UBFX X12, X1, #14, #11
    c.push_back(0xF86C792Au); // LDR X10, [X9, X12, LSL #3]
    c.push_back(0x9240054Eu); // AND X14, X10, #3
    c.push_back(0xF1000DDFu); // CMP X14, #3
    miss_sites.push_back(c.size());
    c.push_back(0u);          // B.NE miss
    c.push_back(0xD370BD40u); // LSL X0, X10, #16
    c.push_back(0xD35EFC00u); // LSR X0, X0, #30
    c.push_back(0xD65F03C0u); // RET

    const std::size_t miss_idx = c.size();
    for (std::size_t ms : miss_sites) {
        c[ms] = encode_b_cond(ms, miss_idx, 1u);
    }
    c.push_back(0x52800000u); // MOVZ W0, #0
    c.push_back(0xD65F03C0u); // RET
    return c;
}

std::vector<std::uint32_t> build_c293_pmap_remove_insns() {
    std::vector<std::uint32_t> c;
    // X0 = pmap, X1 = sva, X2 = eva
    const std::size_t loop_top = c.size();
    c.push_back(0xEB02003Fu); // CMP X1, X2
    const std::size_t bhs_done = c.size();
    c.push_back(0u);          // B.HS done (cond=2)

    std::vector<std::size_t> next_page_sites;
    auto emit_walk_only = [&]() {
        c.push_back(0xF86C792Au); // LDR X10, [X9, X12, LSL #3]
        c.push_back(0x9240054Eu); // AND X14, X10, #3
        c.push_back(0xF1000DDFu); // CMP X14, #3
        next_page_sites.push_back(c.size());
        c.push_back(0u);          // B.NE next_page (cond=1)
        c.push_back(0xD34EFD49u); // LSR X9, X10, #14
        c.push_back(0xD372C529u); // LSL X9, X9, #14
        c.push_back(0xD370BD29u); // LSL X9, X9, #16
        c.push_back(0xD350FD29u); // LSR X9, X9, #16
    };

    const std::size_t tbnz_ttbr1 = c.size();
    c.push_back(0u); // TBNZ X1, #55, ttbr1

    c.push_back(0xD5382009u); // MRS X9, TTBR0_EL1
    c.push_back(0xD370BD29u); // LSL X9, X9, #16
    c.push_back(0xD350FD29u); // LSR X9, X9, #16
    c.push_back(0xD34EFD29u); // LSR X9, X9, #14
    c.push_back(0xD372C529u); // LSL X9, X9, #14
    c.push_back(0xD3598C2Cu); // UBFX X12, X1, #25, #11
    emit_walk_only();
    const std::size_t b_l3_from_ttbr0 = c.size();
    c.push_back(0u);

    const std::size_t ttbr1_idx = c.size();
    c[tbnz_ttbr1] = encode_tbnz(tbnz_ttbr1, ttbr1_idx, 1u, 55u);
    c.push_back(0xD5382029u); // MRS X9, TTBR1_EL1
    c.push_back(0xD370BD29u); // LSL X9, X9, #16
    c.push_back(0xD350FD29u); // LSR X9, X9, #16
    c.push_back(0xD346FD29u); // LSR X9, X9, #6
    c.push_back(0xD37AE529u); // LSL X9, X9, #6
    c.push_back(0xD538204Du); // MRS X13, TCR_EL1
    c.push_back(0xD35055ADu); // UBFX X13, X13, #16, #6
    const std::size_t cbz_t1sz0 = c.size();
    c.push_back(0u);
    c.push_back(0xF10041BFu); // CMP X13, #16
    const std::size_t bne_skip_l0 = c.size();
    c.push_back(0u);
    const std::size_t do_l0_idx = c.size();
    c[cbz_t1sz0] = encode_cbz(cbz_t1sz0, do_l0_idx, 13u);
    c.push_back(0xD36FBC2Cu); // UBFX X12, X1, #47, #1
    emit_walk_only();

    const std::size_t skip_l0_idx = c.size();
    c[bne_skip_l0] = encode_b_cond(bne_skip_l0, skip_l0_idx, 1u);
    c.push_back(0xD364B82Cu); // UBFX X12, X1, #36, #11
    c.push_back(0xF10045BFu); // CMP X13, #17
    const std::size_t bls_l1_full = c.size();
    c.push_back(0u);
    c.push_back(0xD280038Eu); // MOVZ X14, #28
    c.push_back(0xCB0D01CEu); // SUB X14, X14, X13
    c.push_back(0xD280002Fu); // MOVZ X15, #1
    c.push_back(0x9ACE21EFu); // LSL X15, X15, X14
    c.push_back(0xD10005EFu); // SUB X15, X15, #1
    c.push_back(0x8A0F018Cu); // AND X12, X12, X15
    const std::size_t l1_idx_ready = c.size();
    c[bls_l1_full] = encode_b_cond(bls_l1_full, l1_idx_ready, 9u);
    emit_walk_only();

    c.push_back(0xD3598C2Cu); // UBFX X12, X1, #25, #11
    emit_walk_only();

    const std::size_t l3_ready_idx = c.size();
    c[b_l3_from_ttbr0] = encode_b(b_l3_from_ttbr0, l3_ready_idx);
    c.push_back(0xD34E602Cu); // UBFX X12, X1, #14, #11
    c.push_back(0xF82C793Fu); // STR XZR, [X9, X12, LSL #3]
    c.push_back(0xD5033B9Fu); // DSB ISH
    c.push_back(0xD34CFC2Eu); // LSR X14, X1, #12
    c.push_back(0xD508836Eu); // TLBI VAAE1IS, X14
    c.push_back(0xD5033B9Fu); // DSB ISH
    c.push_back(0xD5033FDFu); // ISB

    const std::size_t next_page_idx = c.size();
    for (std::size_t np : next_page_sites) {
        c[np] = encode_b_cond(np, next_page_idx, 1u);
    }
    c.push_back(0x91401021u); // ADD X1, X1, #0x4000
    c.push_back(encode_b(c.size(), loop_top));

    const std::size_t done_idx = c.size();
    c[bhs_done] = encode_b_cond(bhs_done, done_idx, 2u);
    c.push_back(0x52800000u); // MOVZ W0, #0
    c.push_back(0xD65F03C0u); // RET
    return c;
}

} // namespace

bool XnuContinuationSchedulerRunner::load_and_stage_scheduler_closure(
    const XnuRunnerConfig& cfg,
    MachOMultiObjectLinkResult& out_link,
    ::Memory& out_mem,
    std::string& out_error) {

    const bool use_c311 = cfg.use_genuine_c311_closure;
    const bool use_c310 = cfg.use_genuine_c310_closure || use_c311;
    const bool use_c309 = cfg.use_genuine_c309_closure || use_c310;
    const bool use_c308 = cfg.use_genuine_c308_closure || use_c309;
    const bool use_c306 = cfg.use_genuine_c306_closure || use_c308;
    const bool use_c305 = cfg.use_genuine_c305_closure || use_c306;
    const bool use_c304 = cfg.use_genuine_c304_closure || use_c305;
    const bool use_c303 = cfg.use_genuine_c303_closure || use_c304;
    const bool use_c302 = cfg.use_genuine_c302_closure || use_c303;
    const bool use_c301 = cfg.use_genuine_c301_closure || use_c302;
    const bool use_c300 = cfg.use_genuine_c300_closure || use_c301;
    const bool use_c299 = cfg.use_genuine_c299_closure || use_c300;
    const bool use_c298 = cfg.use_genuine_c298_closure || use_c299;
    const bool use_c297 = cfg.use_genuine_c297_closure || use_c298;
    const bool use_c296 = cfg.use_genuine_c296_closure || use_c297;
    const bool use_c295 = cfg.use_genuine_c295_closure || use_c296;
    const bool use_c294 = cfg.use_genuine_c294_closure || use_c295;
    const bool use_c293 = cfg.use_genuine_c293_closure || use_c294;
    const bool use_c292 = cfg.use_genuine_c292_closure || use_c293;
    const bool use_c291 = cfg.use_genuine_c291_closure || use_c292;
    const bool use_c290 = cfg.use_genuine_c290_closure || use_c291;
    const bool use_c289 = cfg.use_genuine_c289_vm_pmap_closure || use_c290;
    const bool use_bootstrap = cfg.use_genuine_bootstrap_and_subsystems || use_c289;
    const bool use_term_ipi = cfg.use_genuine_termination_and_ipi || use_bootstrap;
    const bool use_dualq_waitq = cfg.use_genuine_dualq_and_waitq || use_term_ipi;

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
         use_c290
             ? find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C290_BOOTSTRAP/osfmk_arm64_pcb.o",
                                  "../../xnu_probe_isolated/gen_build/C290_BOOTSTRAP/osfmk_arm64_pcb.o"})
             : find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/pcb.o",
                                  "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/pcb.o"}), true},
        {"xnu-10002.1.13/osfmk/arm/cpu_common.o",
         use_c290
             ? find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C290_BOOTSTRAP/osfmk_arm_cpu_common.o",
                                  "../../xnu_probe_isolated/gen_build/C290_BOOTSTRAP/osfmk_arm_cpu_common.o"})
             : find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu_common.o",
                                  "../../xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu_common.o"}), true},
        {"xnu-10002.1.13/osfmk/arm64/cpu.o",
         use_c290
             ? find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C290_BOOTSTRAP/osfmk_arm64_cpu.o",
                                  "../../xnu_probe_isolated/gen_build/C290_BOOTSTRAP/osfmk_arm64_cpu.o"})
             : find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C282_XNU_DEPS/cpu.o",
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
    if (use_term_ipi) {
        specs.push_back({"xnu-10002.1.13/osfmk/kern/thread.o",
                         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C287_TERM_IPI/osfmk_kern_thread.o",
                                            "../../xnu_probe_isolated/gen_build/C287_TERM_IPI/osfmk_kern_thread.o"}), true});
    }
    if (use_bootstrap) {
        const char* const c288_objs[][2] = {
            {"xnu-10002.1.13/osfmk/kern/processor.o", "osfmk_kern_processor.o"},
            {"xnu-10002.1.13/osfmk/arm/rtclock.o", "osfmk_arm_rtclock.o"},
            {"xnu-10002.1.13/osfmk/arm/arm_timer.o", "osfmk_arm_arm_timer.o"},
            {"xnu-10002.1.13/osfmk/kern/clock.o", "osfmk_kern_clock.o"},
            {"xnu-10002.1.13/osfmk/kern/timer_call.o", "osfmk_kern_timer_call.o"},
            {"xnu-10002.1.13/osfmk/ipc/ipc_init.o", "osfmk_ipc_init.o"},
            {"xnu-10002.1.13/osfmk/ipc/ipc_space.o", "osfmk_ipc_space.o"},
            {"xnu-10002.1.13/osfmk/ipc/ipc_object.o", "osfmk_ipc_object.o"},
            {"xnu-10002.1.13/osfmk/ipc/ipc_port.o", "osfmk_ipc_port.o"},
            {"xnu-10002.1.13/osfmk/ipc/ipc_entry.o", "osfmk_ipc_entry.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_init.o", "osfmk_vm_init.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_object.o", "osfmk_vm_object.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_resident.o", "osfmk_vm_resident.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_kern.o", "osfmk_vm_kern.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_map.o", "osfmk_vm_map.o"},
            {"xnu-10002.1.13/osfmk/kern/startup.o", "osfmk_kern_startup.o"},
        };
        for (const auto& entry : c288_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C288_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C288_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
    }
    if (use_c289) {
        const char* const c289_objs[][2] = {
            {"xnu-10002.1.13/osfmk/vm/vm_purgeable.o", "osfmk_vm_purgeable.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_map_store.o", "osfmk_vm_map_store.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_map_store_ll.o", "osfmk_vm_map_store_ll.o"},
            {"xnu-10002.1.13/osfmk/vm/vm_map_store_rb.o", "osfmk_vm_map_store_rb.o"},
            {"xnu-10002.1.13/bsd/kern/qsort.o", "bsd_kern_qsort.o"},
            {"xnu-10002.1.13/osfmk/arm/pmap/pmap_ppl_interface.o", "osfmk_arm_pmap_ppl_interface.o"},
            {"xnu-10002.1.13/osfmk/arm/pmap/pmap_data.o", "osfmk_arm_pmap_data.o"},
        };
        for (const auto& entry : c289_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C289_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C289_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
    }
    if (use_c291) {
        static const char* const c291_objs[][2] = {
            {"xnu-10002.1.13/security/mac_base.o", "security_mac_base.o"},
            {"xnu-10002.1.13/osfmk/kern/ipc_kobject.o", "osfmk_kern_ipc_kobject.o"},
            {"xnu-10002.1.13/osfmk/kern/locks.o", "osfmk_kern_locks.o"},
            {"xnu-10002.1.13/osfmk/arm/locks_arm.o", "osfmk_arm_locks_arm.o"},
            {"xnu-10002.1.13/osfmk/kern/lock_group.o", "osfmk_kern_lock_group.o"},
            {"xnu-10002.1.13/osfmk/kern/compact_id.o", "osfmk_kern_compact_id.o"},
            {"xnu-10002.1.13/osfmk/kern/kext_alloc.o", "osfmk_kern_kext_alloc.o"},
            {"xnu-10002.1.13/osfmk/atm/atm.o", "osfmk_atm_atm.o"},
            {"xnu-10002.1.13/osfmk/kern/machine.o", "osfmk_kern_machine.o"},
            {"xnu-10002.1.13/osfmk/arm64/strnlen.o", "osfmk_arm64_strnlen.o"},
            {"xnu-10002.1.13/bsd/kern/kern_newsysctl.o", "bsd_kern_newsysctl.o"},
        };
        for (const auto& entry : c291_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C291_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C291_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
    }
    if (use_c292) {
        static const char* const c292_objs[][2] = {
            {"xnu-10002.1.13/osfmk/kern/ipc_host.o", "osfmk_kern_ipc_host.o"},
            {"xnu-10002.1.13/osfmk/kern/ux_handler.o", "osfmk_kern_ux_handler.o"},
            {"xnu-10002.1.13/osfmk/ipc/ipc_mqueue.o", "osfmk_ipc_ipc_mqueue.o"},
            {"xnu-10002.1.13/osfmk/kern/host.o", "osfmk_kern_host.o"},
            {"xnu-10002.1.13/osfmk/kern/host_notify.o", "osfmk_kern_host_notify.o"},
        };
        for (const auto& entry : c292_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C292_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C292_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
    }
    if (use_c293) {
        static const char* const c293_objs[][2] = {
            {"xnu-10002.1.13/osfmk/kern/zalloc.o", "osfmk_kern_zalloc.o"},
            {"xnu-10002.1.13/osfmk/kern/zalloc_bounds.o", "osfmk_kern_zalloc_bounds.o"},
            {"xnu-10002.1.13/osfmk/kern/btlog.o", "osfmk_kern_btlog.o"},
            {"xnu-10002.1.13/osfmk/kern/kalloc.o", "osfmk_kern_kalloc.o"},
            {"xnu-10002.1.13/osfmk/kern/smr.o", "osfmk_kern_smr.o"},
        };
        for (const auto& entry : c293_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C293_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C293_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
    }
    if (use_c295) {
        specs.push_back({"xnu-10002.1.13/osfmk/kern/clock_oldops.o",
                         find_xnu_artifact({"D:/WinISO26/xnu_probe_isolated/gen_build/C295_BOOTSTRAP/osfmk_kern_clock_oldops.o",
                                            "../../xnu_probe_isolated/gen_build/C295_BOOTSTRAP/osfmk_kern_clock_oldops.o"}), true});
    }
    if (use_c296) {
        const char* c296_objs[][2] = {
            {"xnu-10002.1.13/libkern/crypto/corecrypto_rand.o", "libkern_crypto_corecrypto_rand.o"},
            {"xnu-10002.1.13/libkern/crypto/register_crypto.o", "libkern_crypto_register_crypto.o"},
        };
        for (const auto& entry : c296_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C296_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C296_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
    }
    if (use_c298) {
        const char* c298_objs[][2] = {
            {"xnu-10002.1.13/bsd/kern/bsd_init.o", "bsd_kern_bsd_init.o"},
            {"xnu-10002.1.13/bsd/kern/kern_authorization.o", "bsd_kern_kern_authorization.o"},
            {"xnu-10002.1.13/bsd/kern/kern_mib.o", "bsd_kern_kern_mib.o"},
            {"xnu-10002.1.13/bsd/vfs/vfs_init.o", "bsd_vfs_vfs_init.o"},
        };
        for (const auto& entry : c298_objs) {
            const std::string abs_p = std::string("D:/WinISO26/xnu_probe_isolated/gen_build/C298_BOOTSTRAP/") + entry[1];
            const std::string rel_p = std::string("../../xnu_probe_isolated/gen_build/C298_BOOTSTRAP/") + entry[1];
            specs.push_back({entry[0], find_xnu_artifact({abs_p.c_str(), rel_p.c_str()}), true});
        }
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
    opts.group_bootdata_init_entry_set = use_c289;

    // Default scratch data VAs for lockstat/timeout/percpu-slot bindings (overridable via cfg.extra_bindings).
    constexpr std::uint64_t kNotInKdpVa            = 0x00782000ULL;
    constexpr std::uint64_t kDtraceSpinThresholdVa = 0x00782008ULL;
    constexpr std::uint64_t kLockstatProbemapVa    = 0x00782020ULL; // 64 bytes
    constexpr std::uint64_t kPercpuSlotLckToInfoVa = 0x00782060ULL;
    constexpr std::uint64_t kPercpuSlotProcessorVa = 0x00650080ULL; // processor_t struct on boot CPU (0x650000 + 0x80)
    constexpr std::uint64_t kLckToInfoScratchVa    = 0x00782100ULL;
    constexpr std::uint64_t kKpcFlagDefaultVa      = 0x00782180ULL;
    constexpr std::uint64_t kPercpuSlotStackCacheVa = 0x00782200ULL;
    constexpr std::uint64_t kDebugTaskVa           = 0x00782240ULL;
    constexpr std::uint64_t kSchedPerfctlPolicyUtilVa = 0x00782248ULL;
    constexpr std::uint64_t kSchedPerfctlPolicyBgVa   = 0x00782250ULL;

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
        "_percpu_slot_stack_cache",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {},
        kPercpuSlotStackCacheVa,
        "percpu_slot_stack_cache slot"
    });
    upsert_binding(opts.external_bindings, {
        "_ml_get_timebase",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD53BE040u, 0xD65F03C0u}, // MRS X0, CNTVCT_EL0; RET
        0ULL,
        "ml_get_timebase -> CNTVCT_EL0"
    });
    upsert_binding(opts.external_bindings, {
        "_ml_pac_safe_interrupts_disable",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD53B4220u, 0xD50343DFu, 0xD65F03C0u}, // MRS X0, DAIF; MSR DAIFSET, #3; RET
        0ULL,
        "ml_pac_safe_interrupts_disable -> MRS X0, DAIF; MSR DAIFSET, #3; RET"
    });
    upsert_binding(opts.external_bindings, {
        "_ml_pac_safe_interrupts_restore",
        SymbolProvenanceClassification::WinIOSArchitectural,
        {0xD51B4220u, 0xD65F03C0u}, // MSR DAIF, X0; RET
        0ULL,
        "ml_pac_safe_interrupts_restore -> MSR DAIF, X0; RET"
    });
    upsert_binding(opts.external_bindings, {
        "_debug_task",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kDebugTaskVa,
        "debug_task = 0"
    });
    upsert_binding(opts.external_bindings, {
        "_sched_perfctl_policy_util",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kSchedPerfctlPolicyUtilVa,
        "sched_perfctl_policy_util = 0"
    });
    upsert_binding(opts.external_bindings, {
        "_sched_perfctl_policy_bg",
        SymbolProvenanceClassification::TestHarnessStub,
        {},
        kSchedPerfctlPolicyBgVa,
        "sched_perfctl_policy_bg = 0"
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
             "_kperf_is_sampling",
             "_kptimer_running_setup",
             "_thread_resolve_and_enforce_thread_group_hierarchy_if_needed",
             "_thread_reset_pcs_ack_IPI",
             "_kdebug_trace",
             "_kernel_debug",
             "_kprintf",
             "_printf",
             "_bsd_setthreadname",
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
    if (use_term_ipi) {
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
    if (use_term_ipi && !is_defined_in_inputs("_sched_edge_dispatch")) {
        upsert_binding(opts.external_bindings, {
            "_sched_edge_dispatch",
            SymbolProvenanceClassification::WinIOSArchitectural,
            {},
            0x00781000ULL,
            "sched_edge_dispatch alias -> sched_dualq_dispatch"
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

    if (use_bootstrap) {
        // Guest bump allocator (0x00500000..0x005E0000, 1 KiB aligned blocks, cursor at 0x00783000)
        const std::vector<std::uint32_t> bump_alloc_insns = {
            0xD2860009u, // MOVZ X9, #0x3000
            0xF2A00F09u, // MOVK X9, #0x78, LSL #16
            0xF940012Au, // LDR  X10, [X9]
            0x9110014Bu, // ADD  X11, X10, #0x400
            0xF900012Bu, // STR  X11, [X9]
            0xAA0A03E0u, // MOV  X0, X10
            0xD65F03C0u, // RET
        };
        for (const char* alloc_sym : {
                 "_zalloc_flags", "_zalloc_ext", "_zalloc_ro_mut", "_zalloc_ro", "_zalloc_id", "_zalloc_permanent",
                 "_kalloc_ext", "_kalloc_data_ext", "_kalloc_type_impl_internal",
                 "_kalloc_type_var_impl", "_pmap_steal_memory", "_pmap_steal_freeable_memory",
                 "_zone_create", "_zone_create_ext", "_zone_create_ro", "_thread_ro_create",
                 "_ledger_instantiate"}) {
            if (!is_defined_in_inputs(alloc_sym)) {
                upsert_binding(opts.external_bindings, {
                    alloc_sym,
                    SymbolProvenanceClassification::TestHarnessStub,
                    bump_alloc_insns,
                    0ULL,
                    "C288 guest RAM bump allocator (0x00500000+)"
                });
            }
        }
        const char* const c288_zero_ret[] = {
            "_zfree", "_zfree_ext", "_zfree_ro", "_kfree_ext", "_kfree_data_ext",
            "_kfree_type_impl_internal", "_kfree_type_var_impl", "_zone_cram_early",
            "_lck_grp_init", "_lck_grp_attr_setdefault", "_lck_attr_setdefault",
            "_lck_rw_init", "_lck_rw_lock_exclusive", "_lck_rw_lock_shared",
            "_lck_rw_done", "_lck_rw_unlock_exclusive", "_lck_rw_unlock_shared",
            "_lck_mtx_init", "_simple_lock_init", "_hw_lock_init", "_hw_lock_lock",
            "_hw_lock_unlock", "_hw_lock_try", "_recount_processor_init",
            "_recount_processor_idle", "_smr_cpu_init",
            "_smr_cpu_join", "_smr_cpu_leave", "_smr_init_store",
            "_PE_parse_boot_argn", "_PE_get_default", "_kern_feature_override",
            "_kprintf", "_printf", "_snprintf", "_strlcpy", "___strlcpy_chk", "_machine_track_platform_idle",
            "_machine_idle", "_ml_cpu_power_enable", "_cpu_start",
            "_pmap_startup", "_pmap_reference", "_pmap_destroy",
            "_vm_map_store_init", "_vm_map_store_lookup_entry", "_vm_map_store_entry_link",
            "_vm_map_store_entry_unlink", "_vm_map_store_update_first_free",
            "_vm_retire_boot_pages", "_ml_get_booter_memory_size", "_bsd_scale_setup",
            "_ipc_mqueue_init", "_ipc_mqueue_changed", "_ipc_mqueue_destroy_locked",
            "_vm_tag_init", "_zone_bootstrap", "_vm_fault_init",
            "_pmap_virtual_region", "_patch_low_glo_vm_page_info", "_fillPage", "_vm_pressure_response",
            "_kdebug_trace", "_kernel_debug_string_early", "_early_random",
            "_ipc_host_init", "_ux_handler_init", "_arcade_init",
            "__Z31vm_map_kernel_flags_set_vmflagsP21vm_map_kernel_flags_tit",
            "_ipc_port_send_turnstile_recompute_push_locked",
            "_ipc_kobject_destroy", "_ipc_kmsg_reap_delayed", "_ipc_notify_port_destroyed",
            "_ipc_notify_no_senders_prepare", "_ipc_notify_send_once_and_unlock",
            "_ipc_port_dnnotify", "_random_bool_init", "_smr_ipc_call",
            "_sched_timer_deadline_tracking_init", "_thread_set_thread_name",
            "_machine_thread_state_initialize", "_uthread_init", "_task_is_a_corpse",
            "_thread_policy_init", "_ipc_thread_init", "_ipc_thread_enable",
            "_machine_thread_inherit_taskwide", "_task_reference_grp", "_ledger_dereference",
            "_ledger_entry_setactive", "_ledger_reference", "_recount_thread_init",
            "_kpc_thread_create", "_thread_group_init_thread", "_sched_clutch_thread_pri_shift",
            "_thread_recompute_priority", "_sched_edge_thread_preferred_cluster",
            "_thread_policy_create", "_compact_id_put", "_turnstile_compact_id_put",
            "___queue_element_linkage_invalid",
            "__Z30priority_queue_entry_decreasedP27priority_queue_deadline_minP29priority_queue_entry_deadline",
            "__Z30priority_queue_entry_increasedP27priority_queue_deadline_minP29priority_queue_entry_deadline",
        };
        for (const char* sym : c288_zero_ret) {
            if (!is_defined_in_inputs(sym)) {
                upsert_binding(opts.external_bindings, {
                    sym,
                    SymbolProvenanceClassification::TestHarnessStub,
                    {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                    0ULL,
                    "C288 bounded subsystem stub -> 0"
                });
            }
        }
        const char* const c288_one_ret[] = {
            "_ml_early_cpu_max_number", "_zone_count_free", "_ml_cpu_can_exit",
            "_ctid_alloc", "_compact_id_get", "_turnstile_compact_id_get",
        };
        for (const char* sym : c288_one_ret) {
            if (!is_defined_in_inputs(sym)) {
                upsert_binding(opts.external_bindings, {
                    sym,
                    SymbolProvenanceClassification::TestHarnessStub,
                    {0xD2800020u, 0xD65F03C0u}, // MOVZ X0, #1; RET
                    0ULL,
                    "C288 bounded subsystem stub -> 1"
                });
            }
        }
        if (!is_defined_in_inputs("_memcpy")) {
            upsert_binding(opts.external_bindings, {
                "_memcpy",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xAA0003E9u, // MOV X9, X0
                    0xB40000A2u, // CBZ X2, +20
                    0x3840142Au, // LDRB W10, [X1], #1
                    0x3800152Au, // STRB W10, [X9], #1
                    0xD1000442u, // SUB X2, X2, #1
                    0xB5FFFFA2u, // CBNZ X2, -12
                    0xD65F03C0u, // RET
                },
                0ULL,
                "ARM64 memcpy"
            });
        }
        if (!is_defined_in_inputs("_memset")) {
            upsert_binding(opts.external_bindings, {
                "_memset",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xAA0003E9u, // MOV X9, X0
                    0xB4000082u, // CBZ X2, +16
                    0x38001521u, // STRB W1, [X9], #1
                    0xD1000442u, // SUB X2, X2, #1
                    0xB5FFFFC2u, // CBNZ X2, -8
                    0xD65F03C0u, // RET
                },
                0ULL,
                "ARM64 memset"
            });
        }
        if (!is_defined_in_inputs("_bzero")) {
            upsert_binding(opts.external_bindings, {
                "_bzero",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xAA0103E2u, // MOV X2, X1
                    0x52800001u, // MOV W1, #0
                    0xAA0003E9u, // MOV X9, X0
                    0xB4000082u, // CBZ X2, +16
                    0x38001521u, // STRB W1, [X9], #1
                    0xD1000442u, // SUB X2, X2, #1
                    0xB5FFFFC2u, // CBNZ X2, -8
                    0xD65F03C0u, // RET
                },
                0ULL,
                "ARM64 bzero"
            });
        }
        if (!is_defined_in_inputs("__Z21priority_queue_insertP27priority_queue_deadline_minP29priority_queue_entry_deadline")) {
            upsert_binding(opts.external_bindings, {
                "__Z21priority_queue_insertP27priority_queue_deadline_minP29priority_queue_entry_deadline",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xF9400009u, // LDR X9, [X0] (pq->pq_root)
                    0xB5000069u, // CBNZ X9, +12 (already has root)
                    0xF9000001u, // STR X1, [X0] (pq->pq_root = elt)
                    0xD2800020u, // MOVZ X0, #1  (new root = true)
                    0xD65F03C0u, // RET
                    0xD2800000u, // MOVZ X0, #0
                    0xD65F03C0u, // RET
                },
                0ULL,
                "priority_queue_insert(priority_queue_deadline_min*, elt*)"
            });
        }
        if (!is_defined_in_inputs("__Z27_priority_queue_remove_rootP27priority_queue_deadline_min")) {
            upsert_binding(opts.external_bindings, {
                "__Z27_priority_queue_remove_rootP27priority_queue_deadline_min",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xF9400009u, // LDR X9, [X0]
                    0xF900001Fu, // STR XZR, [X0]
                    0xAA0903E0u, // MOV X0, X9
                    0xD65F03C0u, // RET
                },
                0ULL,
                "_priority_queue_remove_root(priority_queue_deadline_min*)"
            });
        }
        if (!is_defined_in_inputs("__Z21priority_queue_removeP27priority_queue_deadline_minP29priority_queue_entry_deadline")) {
            upsert_binding(opts.external_bindings, {
                "__Z21priority_queue_removeP27priority_queue_deadline_minP29priority_queue_entry_deadline",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xF900001Fu, // STR XZR, [X0]
                    0xD2800020u, // MOVZ X0, #1
                    0xD65F03C0u, // RET
                },
                0ULL,
                "priority_queue_remove(priority_queue_deadline_min*, elt*)"
            });
        }
        for (const char* mtx_sym : {"_lck_mtx_lock_spin", "_lck_mtx_lock_spin_always"}) {
            if (!is_defined_in_inputs(mtx_sym)) {
                upsert_binding(opts.external_bindings, {
                    mtx_sym,
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0xD538D082u, 0xB2400042u, 0xC85FFC01u, 0xB5FFFFE1u,
                        0xC803FC02u, 0x35FFFFA3u, 0xD65F03C0u,
                    },
                    0ULL,
                    "Atomic LDAXR/STLXR mutex spin acquire"
                });
            }
        }
        if (!is_defined_in_inputs("_OSAddAtomic")) {
            upsert_binding(opts.external_bindings, {
                "_OSAddAtomic",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x885FFC29u, // LDAXR W9, [X1]
                    0x0B00012Au, // ADD W10, W9, W0
                    0x880BFC2Au, // STLXR W11, W10, [X1]
                    0x35FFFFABu, // CBNZ W11, -12
                    0x2A0903E0u, // MOV W0, W9
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic OSAddAtomic(amount, addr)"
            });
        }
        if (!is_defined_in_inputs("_OSIncrementAtomic")) {
            upsert_binding(opts.external_bindings, {
                "_OSIncrementAtomic",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x885FFC09u, // LDAXR W9, [X0]
                    0x1100052Au, // ADD W10, W9, #1
                    0x880BFC0Au, // STLXR W11, W10, [X0]
                    0x35FFFFABu, // CBNZ W11, -12
                    0x2A0903E0u, // MOV W0, W9
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic OSIncrementAtomic(addr)"
            });
        }
        if (!is_defined_in_inputs("_OSDecrementAtomic")) {
            upsert_binding(opts.external_bindings, {
                "_OSDecrementAtomic",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x885FFC09u, // LDAXR W9, [X0]
                    0x5100052Au, // SUB W10, W9, #1
                    0x880BFC0Au, // STLXR W11, W10, [X0]
                    0x35FFFFABu, // CBNZ W11, -12
                    0x2A0903E0u, // MOV W0, W9
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Atomic OSDecrementAtomic(addr)"
            });
        }
        if (!is_defined_in_inputs("_os_ref_init_count_internal")) {
            upsert_binding(opts.external_bindings, {
                "_os_ref_init_count_internal",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0xB9000002u, 0xD65F03C0u}, // STR W2, [X0]; RET
                0ULL,
                "os_ref_init_count_internal(ref, grp, count)"
            });
        }
        if (!is_defined_in_inputs("___kalloc_array_decode")) {
            upsert_binding(opts.external_bindings, {
                "___kalloc_array_decode",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xB4000060u, // CBZ  X0, #12
                    0xD2808001u, // MOVZ X1, #0x400 (1024 bytes, matching bump_alloc_insns)
                    0xD65F03C0u, // RET
                    0xD2800001u, // MOVZ X1, #0
                    0xD65F03C0u, // RET
                },
                0ULL,
                "AAPCS64 struct kalloc_result __kalloc_array_decode(ptr) -> (X0=ptr, X1=0x400)"
            });
        }
        if (!is_defined_in_inputs("_random_bool_gen_bits")) {
            upsert_binding(opts.external_bindings, {
                "_random_bool_gen_bits",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xB9400008u, // LDR  W8, [X0]
                    0x5289CDA9u, // MOVZ W9, #0x4E6D
                    0x72A838C9u, // MOVK W9, #0x41C6, LSL #16 (a = 0x41C64E6D, odd, a%4==1)
                    0x11000508u, // ADD  W8, W8, #1 (c = 1, odd)
                    0x1B097D08u, // MUL  W8, W8, W9
                    0xB9000008u, // STR  W8, [X0]
                    0x5280002Au, // MOVZ W10, #1
                    0x1AC3214Au, // LSL  W10, W10, W3
                    0x5100054Au, // SUB  W10, W10, #1
                    0x0A0A0100u, // AND  W0, W8, W10
                    0xD65F03C0u, // RET
                },
                0ULL,
                "random_bool_gen_bits(bg, buf, count, numbits) -> LCG masked to numbits"
            });
        }
        if (!is_defined_in_inputs("_kmem_suballoc")) {
            upsert_binding(opts.external_bindings, {
                "_kmem_suballoc",
                SymbolProvenanceClassification::WinIOSArchitectural,
                use_c300
                    ? std::vector<std::uint32_t>{0xD2800000u, 0xD2848001u, 0xF2A00F01u, 0xD65F03C0u} // X0=0 (KERN_SUCCESS), X1=0x00782400 (kmr_submap)
                    : std::vector<std::uint32_t>{0xD2848000u, 0xF2A00F00u, 0xD65F03C0u}, // MOVZ X0, #0x2400; MOVK X0, #0x78, LSL #16; RET
                0ULL,
                "Bounded kmem_suballoc -> 0x00782400 scratch vm_map"
            });
        }
        if (!is_defined_in_inputs("_os_ref_init_count_mask")) {
            upsert_binding(opts.external_bindings, {
                "_os_ref_init_count_mask",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0x1AC12063u, 0x2A040063u, 0xB9000003u, 0xD65F03C0u}, // LSL W3, W3, W1; ORR W3, W3, W4; STR W3, [X0]; RET
                0ULL,
                "os_ref_init_count_mask(rc, b, grp, count, init_bits)"
            });
        }
        if (!is_defined_in_inputs("_PE_register_timebase_callback")) {
            upsert_binding(opts.external_bindings, {
                "_PE_register_timebase_callback",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xAA0003E9u, // MOV X9, X0
                    0xD2862400u, // MOVZ X0, #0x3120
                    0xF2A00F00u, // MOVK X0, #0x78, LSL #16
                    0xDAC143E9u, // XPACI X9
                    0xD61F0120u, // BR X9 (tail-call timebase_callback(&freq))
                },
                0ULL,
                "PE_register_timebase_callback -> invoke timebase_callback(24MHz, 1)"
            });
        }
        if (!is_defined_in_inputs("_vm_pageout_scan_wants_object")) {
            upsert_binding(opts.external_bindings, {
                "_vm_pageout_scan_wants_object",
                SymbolProvenanceClassification::TestHarnessStub,
                {},
                0x00783320ULL,
                "vm_pageout_scan_wants_object (0 at 0x00783320)"
            });
        }
        if (!is_defined_in_inputs("_sane_size")) {
            upsert_binding(opts.external_bindings, {
                "_sane_size",
                SymbolProvenanceClassification::TestHarnessStub,
                {},
                0x00783300ULL,
                "sane_size (128 MiB at 0x00783300)"
            });
        }
        for (const char* mem_sz_sym : {"_max_mem", "_max_mem_actual", "_mem_size"}) {
            if (!is_defined_in_inputs(mem_sz_sym)) {
                upsert_binding(opts.external_bindings, {
                    mem_sz_sym,
                    SymbolProvenanceClassification::TestHarnessStub,
                    {},
                    0x00783300ULL,
                    "128 MiB memory size global at 0x00783300"
                });
            }
        }
        const struct { const char* name; std::uint64_t va; const char* desc; } kBootGlobals[] = {
            {"_task_max",       0x00783340ULL, "task_max = 1024"},
            {"_task_threadmax", 0x00783348ULL, "task_threadmax = 2048"},
            {"_thread_max",     0x00783350ULL, "thread_max = 2048"},
            {"_serverperfmode", 0x00783358ULL, "serverperfmode = 0"},
            {"_version_major",  0x00783360ULL, "version_major = 23"},
            {"_version_minor",  0x00783368ULL, "version_minor = 0"},
            {"_version",        0x00783370ULL, "version string"},
            {"_machine_info",   0x00783380ULL, "machine_info struct"},
        };
        for (const auto& bg : kBootGlobals) {
            if (!is_defined_in_inputs(bg.name)) {
                upsert_binding(opts.external_bindings, {
                    bg.name,
                    SymbolProvenanceClassification::TestHarnessStub,
                    {},
                    bg.va,
                    bg.desc
                });
            }
        }
        if (use_c289) {
            upsert_binding(opts.external_bindings, {
                "__Z31vm_map_kernel_flags_set_vmflagsP21vm_map_kernel_flags_tit",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0x52000021u, // EOR W1, W1, #1 (VM_FLAGS_FIXED <-> VM_FLAGS_ANYWHERE)
                    0xF9400009u, // LDR X9, [X0]
                    0xB3405C29u, // BFI X9, X1, #0, #24
                    0xB3682C49u, // BFI X9, X2, #24, #12
                    0xF9000009u, // STR X9, [X0]
                    0xD65F03C0u, // RET
                },
                0ULL,
                "vm_map_kernel_flags_set_vmflags(vmk_flags, vm_flags, vm_tag)"
            });
            upsert_binding(opts.external_bindings, {
                "_vm_debug_events",
                SymbolProvenanceClassification::TestHarnessStub,
                {},
                0x00783328ULL,
                "vm_debug_events = 0"
            });
            const struct { const char* name; std::uint64_t va; const char* desc; } kC289VmGlobals[] = {
                {"_vm_global_user_wire_limit",          0x007833A0ULL, "vm_global_user_wire_limit"},
                {"_vm_per_task_user_wire_limit",        0x007833A8ULL, "vm_per_task_user_wire_limit"},
                {"_vm_add_wire_count_over_global_limit",0x007833B0ULL, "vm_add_wire_count_over_global_limit"},
                {"_vm_add_wire_count_over_user_limit",  0x007833B8ULL, "vm_add_wire_count_over_user_limit"},
            };
            for (const auto& vg : kC289VmGlobals) {
                if (!is_defined_in_inputs(vg.name)) {
                    upsert_binding(opts.external_bindings, {
                        vg.name,
                        SymbolProvenanceClassification::TestHarnessStub,
                        {},
                        vg.va,
                        vg.desc
                    });
                }
            }
            upsert_binding(opts.external_bindings, {
                "_kernel_pmap",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {},
                winios::kernel::xnu_abi::kC289KernelPmapVa,
                "kernel_pmap pointer (points to kernel_pmap_store at +8)"
            });
            upsert_binding(opts.external_bindings, {
                "_BootArgs",
                SymbolProvenanceClassification::TestHarnessStub,
                {},
                0x00783580ULL,
                "BootArgs pointer (points to boot_args struct at 0x00783590)"
            });
            const std::vector<std::uint32_t> pmap_free_insns = {
                0xD2868009u, // MOVZ X9, #0x3400
                0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                0xF940012Au, // LDR X10, [X9, #0]
                0xF940052Bu, // LDR X11, [X9, #8]
                0x4B0A0160u, // SUB W0, W11, W10
                0xD65F03C0u, // RET
            };
            upsert_binding(opts.external_bindings, {
                "_pmap_free_pages",
                SymbolProvenanceClassification::WinIOSArchitectural,
                pmap_free_insns,
                0ULL,
                "Architectural 16 KiB pmap_free_pages() from guest pool"
            });
            upsert_binding(opts.external_bindings, {
                "_pmap_free_pages_span",
                SymbolProvenanceClassification::WinIOSArchitectural,
                pmap_free_insns,
                0ULL,
                "Architectural 16 KiB pmap_free_pages_span() from guest pool"
            });
            upsert_binding(opts.external_bindings, {
                "_pmap_virtual_space",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {
                    0xD2868009u, // MOVZ X9, #0x3400
                    0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                    0xF940092Au, // LDR X10, [X9, #0x10]
                    0xF9400D2Bu, // LDR X11, [X9, #0x18]
                    0xF900000Au, // STR X10, [X0]
                    0xF900002Bu, // STR X11, [X1]
                    0xD65F03C0u, // RET
                },
                0ULL,
                "Architectural 16 KiB pmap_virtual_space(startp, endp)"
            });
            const std::vector<std::uint32_t> pmap_next_insns = {
                0xD2868009u, // MOVZ X9, #0x3400
                0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                0xF940012Au, // LDR X10, [X9, #0]
                0xF940052Bu, // LDR X11, [X9, #8]
                0xEB0B015Fu, // CMP X10, X11
                0x540000C2u, // B.HS +24 (skip 6 insns to MOVZ W0, #0)
                0xB900000Au, // STR W10, [X0]
                0x9100054Au, // ADD X10, X10, #1
                0xF900012Au, // STR X10, [X9, #0]
                0x52800020u, // MOVZ W0, #1
                0xD65F03C0u, // RET
                0x52800000u, // MOVZ W0, #0
                0xD65F03C0u, // RET
            };
            upsert_binding(opts.external_bindings, {
                "_pmap_next_page",
                SymbolProvenanceClassification::WinIOSArchitectural,
                pmap_next_insns,
                0ULL,
                "Architectural 16 KiB pmap_next_page(pn)"
            });
            const std::vector<std::uint32_t> pmap_next_hi_insns = {
                0xD2868009u, // MOVZ X9, #0x3400
                0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                0xF940012Au, // LDR X10, [X9, #0]
                0xF940052Bu, // LDR X11, [X9, #8]
                0xEB0B015Fu, // CMP X10, X11
                0x540000C3u, // B.LO +24 (to STR W10, [X0])
                0x91014129u, // ADD X9, X9, #0x50 (0x00783450 steal pool)
                0xF940012Au, // LDR X10, [X9, #0]
                0xF940052Bu, // LDR X11, [X9, #8]
                0xEB0B015Fu, // CMP X10, X11
                0x540000C2u, // B.HS +24 (to MOVZ W0, #0)
                0xB900000Au, // STR W10, [X0]
                0x9100054Au, // ADD X10, X10, #1
                0xF900012Au, // STR X10, [X9, #0]
                0x52800020u, // MOVZ W0, #1
                0xD65F03C0u, // RET
                0x52800000u, // MOVZ W0, #0
                0xD65F03C0u, // RET
            };
            upsert_binding(opts.external_bindings, {
                "_pmap_next_page_hi",
                SymbolProvenanceClassification::WinIOSArchitectural,
                (use_c290 && !use_c292) ? pmap_next_hi_insns : pmap_next_insns,
                0ULL,
                "Architectural 16 KiB pmap_next_page_hi(pn, might_free)"
            });
            upsert_binding(opts.external_bindings, {
                "_pmap_enter",
                SymbolProvenanceClassification::WinIOSArchitectural,
                use_c290
                    ? std::vector<std::uint32_t>{
                        0xD34E6029u, // UBFX X9, X1, #14, #11
                        0xD288000Au, // MOVZ X10, #0x4000
                        0xF2A00F0Au, // MOVK X10, #0x78, LSL #16
                        0xD372C44Bu, // LSL X11, X2, #14
                        0xD280E06Cu, // MOVZ X12, #0x703 (AF=1, SH=3, ValidPage=3)
                        0xAA0C016Bu, // ORR X11, X11, X12
                        0x37080043u, // TBNZ W3, #1, +8 (VM_PROT_WRITE -> skip AP[2]=1)
                        0xB279016Bu, // ORR X11, X11, #0x80 (AP[2]=1 -> Read-Only)
                        0x37100063u, // TBNZ W3, #2, +12 (VM_PROT_EXECUTE -> skip PXN|UXN)
                        0xD2E00C0Cu, // MOVZ X12, #0x0060, LSL #48 (UXN|PXN)
                        0xAA0C016Bu, // ORR X11, X11, X12
                        0xF829794Bu, // STR X11, [X10, X9, LSL #3]
                        0x52800000u, // MOVZ W0, #0 (KERN_SUCCESS)
                        0xD65F03C0u, // RET
                    }
                    : std::vector<std::uint32_t>{
                        0xD34E6029u, // UBFX X9, X1, #14, #11
                        0xD288000Au, // MOVZ X10, #0x4000
                        0xF2A00F0Au, // MOVK X10, #0x78, LSL #16
                        0xD372C44Bu, // LSL X11, X2, #14
                        0xD280E06Cu, // MOVZ X12, #0x703 (valid 16 KiB L3 page, AF=1, SH=3, EL1 RW)
                        0xAA0C016Bu, // ORR X11, X11, X12
                        0xF829794Bu, // STR X11, [X10, X9, LSL #3]
                        0x52800000u, // MOVZ W0, #0 (KERN_SUCCESS)
                        0xD65F03C0u, // RET
                    },
                0ULL,
                "Architectural 16 KiB pmap_enter -> L3 PTE in guest translation table"
            });
            if (use_c291) {
                // C291 reduced compatibility list: 19 of 29 C290 stubs eliminated
                // (12 replaced by genuine C291 .o files, 1 dead removed, 6 replaced by WinIOSArchitectural).
                const char* const c291_startup_zero_ret[] = {
                    "_scalable_counter_static_boot_mangle", "_scalable_counter_static_init",
                    "__Z31counter_inc_preemption_disabledPPy",
                    "_zone_create_startup", "_zfree_id",
                    "_telemetry_init", "_PE_i_can_has_debugger", "_console_init", "_stackshot_init",
                    "_pmap_clear_noencrypt", "_backtrace",
                };
                for (const char* sym : c291_startup_zero_ret) {
                    if (!is_defined_in_inputs(sym)) {
                        upsert_binding(opts.external_bindings, {
                            sym,
                            SymbolProvenanceClassification::TestHarnessStub,
                            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                            0ULL,
                            "C291 justified config/telemetry compatibility no-op"
                        });
                    }
                }
                const std::vector<std::uint32_t> c291_pmap_enter_insns = {
                    0xD34E6029u, 0xD288000Au, 0xF2A00F0Au, 0xD372C44Bu, 0xD280E06Cu,
                    0xAA0C016Bu, 0x37080043u, 0xB279016Bu, 0x37100063u, 0xD2E00C0Cu,
                    0xAA0C016Bu, 0xF829794Bu, 0x52800000u, 0xD65F03C0u,
                };
                upsert_binding(opts.external_bindings, {
                    "_pmap_enter_options",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    c291_pmap_enter_insns,
                    0ULL,
                    "Architectural 16 KiB pmap_enter_options -> L3 PTE"
                });
                std::vector<std::uint32_t> c291_pmap_enter_addr_insns = {0xD34EFC42u}; // LSR X2, X2, #14
                c291_pmap_enter_addr_insns.insert(c291_pmap_enter_addr_insns.end(),
                                                  c291_pmap_enter_insns.begin(), c291_pmap_enter_insns.end());
                upsert_binding(opts.external_bindings, {
                    "_pmap_enter_options_addr",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    c291_pmap_enter_addr_insns,
                    0ULL,
                    "Architectural 16 KiB pmap_enter_options_addr -> L3 PTE"
                });
                if (use_c292) {
                    const auto c292_enter = build_c292_pmap_enter_insns(false);
                    const auto c292_enter_addr = build_c292_pmap_enter_insns(true);
                    const auto c292_pt_alloc = build_c292_pmap_pages_alloc_insns();
                    upsert_binding(opts.external_bindings, {
                        "_pmap_enter",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        c292_enter,
                        0ULL,
                        "C292 dynamic dual-TTBR 16 KiB pmap_enter"
                    });
                    upsert_binding(opts.external_bindings, {
                        "_pmap_enter_options",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        c292_enter,
                        0ULL,
                        "C292 dynamic dual-TTBR 16 KiB pmap_enter_options"
                    });
                    upsert_binding(opts.external_bindings, {
                        "_pmap_enter_options_addr",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        c292_enter_addr,
                        0ULL,
                        "C292 dynamic dual-TTBR 16 KiB pmap_enter_options_addr"
                    });
                    upsert_binding(opts.external_bindings, {
                        "_pmap_pages_alloc_zeroed",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        c292_pt_alloc,
                        0ULL,
                        "C292 dynamic 16 KiB PT page allocator"
                    });
                    upsert_binding(opts.external_bindings, {
                        "_pmap_pages_free",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0x52800000u, 0xD65F03C0u}, // MOVZ W0, #0; RET
                        0ULL,
                        "C292 PT page free no-op"
                    });
                    if (!is_defined_in_inputs("_klist_init")) {
                        upsert_binding(opts.external_bindings, {
                            "_klist_init",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {0xF900001Fu, 0xD65F03C0u}, // STR XZR, [X0]; RET
                            0ULL,
                            "Architectural klist_init(struct klist *)"
                        });
                    }
                    if (!is_defined_in_inputs("_ipc_kmsg_delayed_destroy_queue")) {
                        upsert_binding(opts.external_bindings, {
                            "_ipc_kmsg_delayed_destroy_queue",
                            SymbolProvenanceClassification::TestHarnessStub,
                            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                            0ULL,
                            "C292 empty kmsg delayed-destroy compatibility no-op"
                        });
                    }
                    if (use_c293 && !is_defined_in_inputs("_uthread_size")) {
                        upsert_binding(opts.external_bindings, {
                            "_uthread_size",
                            SymbolProvenanceClassification::TestHarnessStub,
                            {},
                            winios::kernel::xnu_abi::kC293UthreadSizeVa,
                            "C293 uthread_size data slot (512 bytes)"
                        });
                    }
                    if (use_c293 && !is_defined_in_inputs("___stack_chk_guard")) {
                        upsert_binding(opts.external_bindings, {
                            "___stack_chk_guard",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {},
                            winios::kernel::xnu_abi::kC293UthreadSizeVa + 8ULL,
                            "C293 stack_chk_guard data slot"
                        });
                    }
                    if (use_c293 && !is_defined_in_inputs("___stack_chk_fail")) {
                        upsert_binding(opts.external_bindings, {
                            "___stack_chk_fail",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {0xD4200020u, 0xD65F03C0u}, // BRK #1; RET
                            0ULL,
                            "C293 stack_chk_fail trap"
                        });
                    }
                    if (use_c293) {
                        const char* const c293_zero_stubs[] = {
                            "_thread_call_setup_with_options",
                            "_thread_call_enter",
                            "_thread_call_allocate_with_options",
                            "_thread_call_cancel_wait",
                            "_thread_call_enter1",
                            "_thread_call_enter1_delayed",
                            "_thread_call_free",
                            "_rorgn_begin",
                            "_rorgn_end",
                            "_rorgn_contains",
                        };
                        for (const char* sym : c293_zero_stubs) {
                            if (!is_defined_in_inputs(sym)) {
                                upsert_binding(opts.external_bindings, {
                                    sym,
                                    SymbolProvenanceClassification::TestHarnessStub,
                                    {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                                    0ULL,
                                    "C293 bounded subsystem stub -> 0"
                                });
                            }
                        }
                        if (!is_defined_in_inputs("___memcpy_chk")) {
                            upsert_binding(opts.external_bindings, {
                                "___memcpy_chk",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xAA0003E9u, // MOV X9, X0
                                    0xB40000A2u, // CBZ X2, +20
                                    0x3840142Au, // LDRB W10, [X1], #1
                                    0x3800152Au, // STRB W10, [X9], #1
                                    0xD1000442u, // SUB X2, X2, #1
                                    0xB5FFFFA2u, // CBNZ X2, -12
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 __memcpy_chk"
                            });
                        }
                        if (!is_defined_in_inputs("___memset_chk")) {
                            upsert_binding(opts.external_bindings, {
                                "___memset_chk",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xAA0003E9u, // MOV X9, X0
                                    0xB4000082u, // CBZ X2, +16
                                    0x38001521u, // STRB W1, [X9], #1
                                    0xD1000442u, // SUB X2, X2, #1
                                    0xB5FFFFC2u, // CBNZ X2, -8
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 __memset_chk"
                            });
                        }
                        if (!is_defined_in_inputs("___bzero")) {
                            upsert_binding(opts.external_bindings, {
                                "___bzero",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xAA0003E9u, // MOV X9, X0
                                    0xB4000081u, // CBZ X1, +16
                                    0x3800153Fu, // STRB WZR, [X9], #1
                                    0xD1000421u, // SUB X1, X1, #1
                                    0xB5FFFFC1u, // CBNZ X1, -8
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 __bzero"
                            });
                        }
                        if (!is_defined_in_inputs("_kvtophys")) {
                            // kvtophys(va): if low/identity VA (bit 55 == 0), return va; else walk TTBR1 via pmap_find_phys.
                            std::vector<std::uint32_t> kv_insns = {
                                0xB6B80040u, // 0: TBZ X0, #55, +8 (idx 2)
                                0x14000002u, // 1: B +8 (idx 3)
                                0xD65F03C0u, // 2: RET (identity)
                                0xAA0003E1u, // 3: MOV X1, X0
                                0xAA1E03F0u, // 4: MOV X16, X30
                                0x94000007u, // 5: BL +28 (idx 12 = fp)
                                0xAA1003FEu, // 6: MOV X30, X16
                                0x34000080u, // 7: CBZ W0, +16 (idx 11 = RET)
                                0xD372C400u, // 8: LSL X0, X0, #14
                                0xD340342Bu, // 9: UBFX X11, X1, #0, #14
                                0xAA0B0000u, // 10: ORR X0, X0, X11
                                0xD65F03C0u, // 11: RET
                            };
                            auto fp = build_c293_pmap_find_phys_insns();
                            kv_insns.insert(kv_insns.end(), fp.begin(), fp.end());
                            upsert_binding(opts.external_bindings, {
                                "_kvtophys",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                std::move(kv_insns),
                                0ULL,
                                "ARM64 kvtophys(va)"
                            });
                        }
                        if (!is_defined_in_inputs("_scnprintf")) {
                            upsert_binding(opts.external_bindings, {
                                "_scnprintf",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xB4000041u, // CBZ X1, +8
                                    0x3900001Fu, // STRB WZR, [X0]
                                    0x52800000u, // MOVZ W0, #0
                                    0xD65F03C0u  // RET
                                },
                                0ULL,
                                "scnprintf(buf, size, fmt, ...) -> 0 (nul-terminated)"
                            });
                        }
                        if (!is_defined_in_inputs("_PE_get_primary_kc_format")) {
                            upsert_binding(opts.external_bindings, {
                                "_PE_get_primary_kc_format",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0x52800028u, // MOVZ W8, #1 (KCFormatStatic)
                                    0xB9000008u, // STR W8, [X0]
                                    0x52800020u, // MOVZ W0, #1 (true)
                                    0xD65F03C0u  // RET
                                },
                                0ULL,
                                "PE_get_primary_kc_format(&fmt) -> KCFormatStatic"
                            });
                        }
                        if (!is_defined_in_inputs("_gPhysBase")) {
                            upsert_binding(opts.external_bindings, {
                                "_gPhysBase",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {},
                                0x00783CE0ULL,
                                "gPhysBase = 0"
                            });
                        }
                        if (!is_defined_in_inputs("_gVirtBase")) {
                            upsert_binding(opts.external_bindings, {
                                "_gVirtBase",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {},
                                0x00783CE8ULL,
                                "gVirtBase = 0"
                            });
                        }
                        if (!is_defined_in_inputs("_gPhysSize")) {
                            upsert_binding(opts.external_bindings, {
                                "_gPhysSize",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {},
                                0x00783CF0ULL,
                                "gPhysSize = ram_size_bytes"
                            });
                        }
                        if (!is_defined_in_inputs("_pmap_set_cache_attributes")) {
                            upsert_binding(opts.external_bindings, {
                                "_pmap_set_cache_attributes",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "pmap_set_cache_attributes(phys, attr)"
                            });
                        }
                        if (!is_defined_in_inputs("_vm_fault_unwire")) {
                            upsert_binding(opts.external_bindings, {
                                "_vm_fault_unwire",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "vm_fault_unwire(map, entry, arithmetic, pmap, pmap_addr)"
                            });
                        }
                        {
                            const char* const kMigSubsystems[] = {
                                "_mach_vm_subsystem", "_mach_port_subsystem", "_mach_host_subsystem",
                                "_host_priv_subsystem", "_clock_subsystem", "_processor_subsystem",
                                "_processor_set_subsystem", "_is_iokit_subsystem", "_task_subsystem",
                                "_thread_act_subsystem", "_vm32_map_subsystem", "_UNDReply_subsystem",
                                "_mach_voucher_subsystem", "_memory_entry_subsystem", "_task_restartable_subsystem",
                                "_catch_exc_subsystem", "_catch_mach_exc_subsystem", "_arcade_register_subsystem",
                                "_mach_eventlink_subsystem"
                            };
                            for (std::size_t mi = 0; mi < sizeof(kMigSubsystems) / sizeof(kMigSubsystems[0]); ++mi) {
                                if (!is_defined_in_inputs(kMigSubsystems[mi])) {
                                    upsert_binding(opts.external_bindings, {
                                        kMigSubsystems[mi],
                                        SymbolProvenanceClassification::TestHarnessStub,
                                        {},
                                        0x00783800ULL + mi * 64ULL,
                                        "mig_kern_subsystem descriptor"
                                    });
                                }
                            }
                        }
                        if (!is_defined_in_inputs("_pmap_protect_options")) {
                            upsert_binding(opts.external_bindings, {
                                "_pmap_protect_options",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "pmap_protect_options(pmap, start, end, prot, opts, arg)"
                            });
                        }
                        if (!is_defined_in_inputs("_pmap_remove")) {
                            upsert_binding(opts.external_bindings, {
                                "_pmap_remove",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                build_c293_pmap_remove_insns(),
                                0ULL,
                                "ARM64 16 KiB dual-TTBR pmap_remove(pmap, sva, eva)"
                            });
                        }
                        if (!is_defined_in_inputs("_pmap_find_phys")) {
                            upsert_binding(opts.external_bindings, {
                                "_pmap_find_phys",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                build_c293_pmap_find_phys_insns(),
                                0ULL,
                                "ARM64 16 KiB dual-TTBR pmap_find_phys(pmap, va) -> ppnum"
                            });
                        }
                        if (!is_defined_in_inputs("_pmap_virtual_region")) {
                            upsert_binding(opts.external_bindings, {
                                "_pmap_virtual_region",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0x35000100u, // CBNZ W0, +32 (to MOVZ W0, #0)
                                    0xD2DFC009u, // MOVZ X9, #0xFE00, LSL #32
                                    0xF2FFFFE9u, // MOVK X9, #0xFFFF, LSL #48
                                    0xF9000029u, // STR X9, [X1]
                                    0xD2C0020Au, // MOVZ X10, #0x10, LSL #32
                                    0xF900004Au, // STR X10, [X2]
                                    0x52800020u, // MOVZ W0, #1
                                    0xD65F03C0u, // RET
                                    0x52800000u, // MOVZ W0, #0
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 pmap_virtual_region(0 -> [0xfffffe0000000000, 0xfffffe1000000000))"
                            });
                        }
                        if (!is_defined_in_inputs("_flsll")) {
                            upsert_binding(opts.external_bindings, {
                                "_flsll",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xB4000080u, // CBZ X0, +16
                                    0xDAC01009u, // CLZ X9, X0
                                    0x52800808u, // MOVZ W8, #64
                                    0x4B090100u, // SUB W0, W8, W9
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 flsll(long long)"
                            });
                        }
                        if (!is_defined_in_inputs("_fls")) {
                            upsert_binding(opts.external_bindings, {
                                "_fls",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0x34000080u, // CBZ W0, +16
                                    0x5AC01009u, // CLZ W9, W0
                                    0x52800408u, // MOVZ W8, #32
                                    0x4B090100u, // SUB W0, W8, W9
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 fls(int)"
                            });
                        }
                        if (!is_defined_in_inputs("_memcmp_zero_ptr_aligned")) {
                            upsert_binding(opts.external_bindings, {
                                "_memcmp_zero_ptr_aligned",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xAA0003E9u, // MOV X9, X0
                                    0xD2800000u, // MOVZ X0, #0
                                    0xB40000A1u, // CBZ X1, +20 (ret)
                                    0x3840152Au, // LDRB W10, [X9], #1
                                    0xB500008Au, // CBNZ X10, +16 (nonzero)
                                    0xD1000421u, // SUB X1, X1, #1
                                    0xB5FFFFA1u, // CBNZ X1, -12 (loop)
                                    0xD65F03C0u, // RET
                                    0xD2800020u, // MOVZ X0, #1
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "ARM64 memcmp_zero_ptr_aligned"
                            });
                        }
                    }
                    if (!is_defined_in_inputs("_zone_enable_caching")) {
                        upsert_binding(opts.external_bindings, {
                            "_zone_enable_caching",
                            SymbolProvenanceClassification::TestHarnessStub,
                            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                            0ULL,
                            "C292 zone_enable_caching compatibility no-op"
                        });
                    }
                }
                upsert_binding(opts.external_bindings, {
                    "_pmap_zero_page",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0xD372C409u, // LSL X9, X0, #14
                        0x9140112Au, // ADD X10, X9, #0x4000
                        0xA8817D3Fu, // STP XZR, XZR, [X9], #16
                        0xEB0A013Fu, // CMP X9, X10
                        0x54FFFFC3u, // B.LO -8
                        0xD65F03C0u, // RET
                    },
                    0ULL,
                    "Architectural 16 KiB pmap_zero_page(pn)"
                });
                upsert_binding(opts.external_bindings, {
                    "_csm_address_space_exempt",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0xD2848009u, // MOVZ X9, #0x2400
                        0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                        0xEB09001Fu, // CMP X0, X9
                        0x540000E0u, // B.EQ +28
                        0xD286A109u, // MOVZ X9, #0x3508
                        0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                        0xEB09001Fu, // CMP X0, X9
                        0x54000060u, // B.EQ +12
                        0x528005C0u, // MOVZ W0, #46 (KERN_NOT_SUPPORTED)
                        0xD65F03C0u, // RET
                        0x52800000u, // MOVZ W0, #0 (KERN_SUCCESS for kernel_pmap)
                        0xD65F03C0u, // RET
                    },
                    0ULL,
                    "Architectural csm_address_space_exempt: KERN_SUCCESS only for kernel_pmap"
                });
                upsert_binding(opts.external_bindings, {
                    "_current_task_early",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0xD538D080u, // MRS X0, TPIDR_EL1
                        0xB4000080u, // CBZ X0, +16 (ret 0)
                        0xF941EC00u, // LDR X0, [X0, #0x3D8] (t_tro)
                        0xB4000040u, // CBZ X0, +8 (ret 0)
                        0xF9401000u, // LDR X0, [X0, #0x20] (tro_task)
                        0xD65F03C0u, // RET
                    },
                    0ULL,
                    "Architectural current_task_early() via TPIDR_EL1->t_tro->tro_task"
                });
                upsert_binding(opts.external_bindings, {
                    "_pmap_init",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {0xD65F03C0u}, // RET (bounded pmap_init; 16 KiB L3 table pre-staged)
                    0ULL,
                    "Architectural bounded pmap_init()"
                });
                upsert_binding(opts.external_bindings, {
                    "_strcmp",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0x38401409u, // LDRB W9, [X0], #1
                        0x3840142Au, // LDRB W10, [X1], #1
                        0x6B0A013Fu, // CMP W9, W10
                        0x54000041u, // B.NE +8
                        0x35FFFF89u, // CBNZ W9, -16
                        0x4B0A0120u, // SUB W0, W9, W10
                        0xD65F03C0u, // RET
                    },
                    0ULL,
                    "Architectural ARM64 strcmp()"
                });
                const std::vector<std::uint32_t> strlcpy_insns = {
                    0xAA0003EBu, // MOV X11, X0
                    0xD280000Cu, // MOVZ X12, #0
                    0xB4000142u, // CBZ X2, +40
                    0xD1000442u, // SUB X2, X2, #1
                    0x386C6829u, // LDRB W9, [X1, X12]
                    0x340000C9u, // CBZ W9, +24
                    0xEB02019Fu, // CMP X12, X2
                    0x54000082u, // B.HS +16
                    0x382C6969u, // STRB W9, [X11, X12]
                    0x9100058Cu, // ADD X12, X12, #1
                    0x17FFFFFAu, // B -24
                    0x382C697Fu, // STRB WZR, [X11, X12]
                    0xAA0C03E0u, // MOV X0, X12
                    0xD65F03C0u, // RET
                };
                upsert_binding(opts.external_bindings, {
                    "_strlcpy",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    strlcpy_insns,
                    0ULL,
                    "Architectural ARM64 strlcpy()"
                });
                upsert_binding(opts.external_bindings, {
                    "___strlcpy_chk",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    strlcpy_insns,
                    0ULL,
                    "Architectural ARM64 __strlcpy_chk()"
                });
                const std::vector<std::uint32_t> strlcat_insns = {
                    0xD280000Cu, // MOVZ X12, #0
                    0xEB02019Fu, // CMP X12, X2
                    0x540001C2u, // B.HS +56 (ret)
                    0x386C6809u, // LDRB W9, [X0, X12]
                    0x34000069u, // CBZ W9, +12 (copy)
                    0x9100058Cu, // ADD X12, X12, #1
                    0x17FFFFFBu, // B -20
                    0xD1000442u, // SUB X2, X2, #1
                    0x38401429u, // LDRB W9, [X1], #1
                    0x340000C9u, // CBZ W9, +24 (term)
                    0xEB02019Fu, // CMP X12, X2
                    0x54000082u, // B.HS +16 (term)
                    0x382C6809u, // STRB W9, [X0, X12]
                    0x9100058Cu, // ADD X12, X12, #1
                    0x17FFFFFAu, // B -24
                    0x382C681Fu, // STRB WZR, [X0, X12]
                    0xAA0C03E0u, // MOV X0, X12
                    0xD65F03C0u, // RET
                };
                upsert_binding(opts.external_bindings, {
                    "_strlcat",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    strlcat_insns,
                    0ULL,
                    "Architectural ARM64 strlcat()"
                });
                upsert_binding(opts.external_bindings, {
                    "___strlcat_chk",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    strlcat_insns,
                    0ULL,
                    "Architectural ARM64 __strlcat_chk()"
                });
                upsert_binding(opts.external_bindings, {
                    "_SecureDTLookupEntry",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {0x12800000u, 0xD65F03C0u}, // MOVN W0, #0; RET (-1 = kError: DT entry absent)
                    0ULL,
                    "Architectural SecureDTLookupEntry (no DT override -> default)"
                });
                upsert_binding(opts.external_bindings, {
                    "_SecureDTGetProperty",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {0x12800000u, 0xD65F03C0u}, // MOVN W0, #0; RET (-1 = kError)
                    0ULL,
                    "Architectural SecureDTGetProperty (no DT override)"
                });
            } else if (use_c290) {
                const char* const c290_startup_zero_ret[] = {
                    "_scalable_counter_static_boot_mangle", "_scalable_counter_static_init",
                    "__Z31counter_inc_preemption_disabledPPy", "_current_task_early", "_pmap_clear_noencrypt",
                    "_machine_timeout_init", "_compact_id_table_init",
                    "_lck_attr_startup_init", "_lck_grp_startup_init",
                    "_lck_mtx_startup_init", "_lck_rw_startup_init",
                    "_lck_spin_startup_init", "_lck_ticket_startup_init",
                    "_usimple_lock_startup_init", "_kmem_range_startup_init",
                    "_zone_create_startup", "_atm_init", "_telemetry_init",
                    "_PE_i_can_has_debugger", "_console_init", "_stackshot_init", "_kext_alloc_init",
                    "_csm_address_space_exempt", "_pmap_init", "_zfree_id", "_pmap_zero_page",
                    "_lck_spin_lock_grp", "_pmap_enter_options", "_pmap_enter_options_addr",
                };
                for (const char* sym : c290_startup_zero_ret) {
                    if (!is_defined_in_inputs(sym)) {
                        upsert_binding(opts.external_bindings, {
                            sym,
                            SymbolProvenanceClassification::TestHarnessStub,
                            {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                            0ULL,
                            "C290 bounded startup/init compatibility stub"
                        });
                    }
                }
            }
            if (use_c294) {
                upsert_binding(opts.external_bindings, {
                    "_pmap_init",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {0xD503201Fu, 0xD503201Fu, 0xD503201Fu, 0xD503201Fu, 0xD503201Fu, 0xD503201Fu},
                    0ULL,
                    "C294 architectural pmap_init -> _vm_object_allocate(mem_size, pmap_object)"
                });
                upsert_binding(opts.external_bindings, {
                    "_OSCompareAndSwap",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0x885FFC48u, // LDAXR W8, [X2]
                        0x6B00011Fu, // CMP W8, W0
                        0x540000A1u, // B.NE fail (+20)
                        0x8809FC41u, // STLXR W9, W1, [X2]
                        0x35FFFF89u, // CBNZ W9, loop (-16)
                        0x52800020u, // MOVZ W0, #1
                        0xD65F03C0u, // RET
                        0xD5033F5Fu, // CLREX
                        0x52800000u, // MOVZ W0, #0
                        0xD65F03C0u  // RET
                    },
                    0ULL,
                    "ARM64 LL/SC OSCompareAndSwap(old, new, addr)"
                });
                upsert_binding(opts.external_bindings, {
                    "_OSAddAtomic",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0x885FFC28u, // LDAXR W8, [X1]
                        0x0B000109u, // ADD W9, W8, W0
                        0x880AFC29u, // STLXR W10, W9, [X1]
                        0x35FFFFAAu, // CBNZ W10, loop (-12)
                        0x2A0803E0u, // MOV W0, W8
                        0xD65F03C0u  // RET
                    },
                    0ULL,
                    "ARM64 LL/SC OSAddAtomic(amount, addr) -> old"
                });
                upsert_binding(opts.external_bindings, {
                    "_OSAddAtomic64",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0xC85FFC28u, // LDAXR X8, [X1]
                        0x8B000109u, // ADD X9, X8, X0
                        0xC80AFC29u, // STLXR W10, X9, [X1]
                        0x35FFFFAAu, // CBNZ W10, loop (-12)
                        0xAA0803E0u, // MOV X0, X8
                        0xD65F03C0u  // RET
                    },
                    0ULL,
                    "ARM64 LL/SC OSAddAtomic64(amount, addr) -> old"
                });
                upsert_binding(opts.external_bindings, {
                    "_OSCompareAndSwap64",
                    SymbolProvenanceClassification::WinIOSArchitectural,
                    {
                        0xC85FFC48u, // LDAXR X8, [X2]
                        0xEB00011Fu, // CMP X8, X0
                        0x540000A1u, // B.NE fail (+20)
                        0xC809FC41u, // STLXR W9, X1, [X2]
                        0x35FFFF89u, // CBNZ W9, loop (-16)
                        0x52800020u, // MOVZ W0, #1
                        0xD65F03C0u, // RET
                        0xD5033F5Fu, // CLREX
                        0x52800000u, // MOVZ W0, #0
                        0xD65F03C0u  // RET
                    },
                    0ULL,
                    "ARM64 LL/SC OSCompareAndSwap64(old, new, addr)"
                });
                if (!is_defined_in_inputs("_phystokv")) {
                    upsert_binding(opts.external_bindings, {
                        "_phystokv",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0xD65F03C0u}, // RET (identity pa -> va in TTBR0)
                        0ULL,
                        "phystokv(pa) -> va (identity)"
                    });
                }
                if (!is_defined_in_inputs("_debug_log_init")) {
                    upsert_binding(opts.external_bindings, {
                        "_debug_log_init",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0xD65F03C0u}, // RET
                        0ULL,
                        "debug_log_init()"
                    });
                }
                if (!is_defined_in_inputs("_clock_oldconfig")) {
                    upsert_binding(opts.external_bindings, {
                        "_clock_oldconfig",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0xD65F03C0u}, // RET
                        0ULL,
                        "clock_oldconfig()"
                    });
                }
                if (!is_defined_in_inputs("_ntp_init")) {
                    upsert_binding(opts.external_bindings, {
                        "_ntp_init",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0xD65F03C0u}, // RET
                        0ULL,
                        "ntp_init()"
                    });
                }
                if (!is_defined_in_inputs("_pmap_set_noencrypt")) {
                    upsert_binding(opts.external_bindings, {
                        "_pmap_set_noencrypt",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0xD65F03C0u}, // RET
                        0ULL,
                        "pmap_set_noencrypt(pn)"
                    });
                }
                if (use_c295) {
                    if (!is_defined_in_inputs("_debug_enabled")) {
                        upsert_binding(opts.external_bindings, {
                            "_debug_enabled",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {},
                            0x00783CF8ULL,
                            "debug_enabled = FALSE (0)"
                        });
                    }
                    if (!is_defined_in_inputs("_ml_lockdown_init")) {
                        upsert_binding(opts.external_bindings, {
                            "_ml_lockdown_init",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {0xD65F03C0u}, // RET (no-op when KTRR/CTRR disabled)
                            0ULL,
                            "ml_lockdown_init()"
                        });
                    }
                    if (!is_defined_in_inputs("_thread_call_setup")) {
                        upsert_binding(opts.external_bindings, {
                            "_thread_call_setup",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {0xD65F03C0u}, // RET
                            0ULL,
                            "thread_call_setup(call, func, param0)"
                        });
                    }
                    for (const char* init_sym : {
                             "_thread_group_init", "_coalitions_init", "_code_signing_init",
                             "_code_signing_configuration", "_task_init", "_thread_init",
                             "_restartable_init", "_workq_init", "_turnstiles_init",
                             "_mach_init_activity_id", "_host_statistics_init",
                             "_exception_init", "_sfi_init", "_thread_deallocate",
                             "_thread_deallocate_daemon_register_queue",
                             "_wait_while_mp_kdp_trap", "_commpage_update_active_cpus",
                             "_ml_cpu_up", "_smr_cpu_up", "_sched_mark_processor_online_locked",
                             "_recount_processor_run", "_recount_update_snap",
                             "_smr_cpu_join", "_thread_group_recommendation",
                             "_idle_thread_create", "_sched_startup", "_thread_daemon_init",
                             "_thread_bind", "_mapping_adjust", "_device_service_create",
                             "_ipc_clock_init",
                             "_phys_carveout_init", "_hv_support_init", "_bootprofile_init",
                             "_PE_init_iokit"}) {
                        if (!is_defined_in_inputs(init_sym)) {
                            upsert_binding(opts.external_bindings, {
                                init_sym,
                                SymbolProvenanceClassification::TestHarnessStub,
                                {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                                0ULL,
                                "C295 bounded post-clock_init subsystem hook"
                            });
                        }
                    }
                    if (use_c296 && !is_defined_in_inputs("_PE_init_iokit")) {
                        upsert_binding(opts.external_bindings, {
                            "_PE_init_iokit",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {0xD503201Fu, 0xD503201Fu, 0xD503201Fu, 0xD65F03C0u}, // 16-byte slot patched to _register_crypto_functions
                            0ULL,
                            "PE_init_iokit -> register_crypto_functions(c296_crypto_funcs)"
                        });
                    }
                    if (use_c297) {
                        if (!is_defined_in_inputs("_initialize_screen")) {
                            upsert_binding(opts.external_bindings, {
                                "_initialize_screen",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: initialize_screen no-op (no Apple display)"
                            });
                        }
                        if (!is_defined_in_inputs("_vm_commpage_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_vm_commpage_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: vm_commpage_init no-op"
                            });
                        }
                        if (!is_defined_in_inputs("_vm_commpage_text_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_vm_commpage_text_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: vm_commpage_text_init no-op"
                            });
                        }
                        if (!is_defined_in_inputs("_dtrace_early_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_dtrace_early_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: dtrace_early_init no-op"
                            });
                        }
                        if (!is_defined_in_inputs("_sdt_early_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_sdt_early_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: sdt_early_init no-op"
                            });
                        }
                        if (!is_defined_in_inputs("_csm_initialize_provisioning_profiles")) {
                            upsert_binding(opts.external_bindings, {
                                "_csm_initialize_provisioning_profiles",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: csm_initialize_provisioning_profiles no-op (no Apple CSM/PPL)"
                            });
                        }
                        if (!is_defined_in_inputs("_trust_cache_runtime_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_trust_cache_runtime_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: trust_cache_runtime_init no-op (no AppleImage4/AMFI)"
                            });
                        }
                        if (!is_defined_in_inputs("_load_static_trust_cache")) {
                            upsert_binding(opts.external_bindings, {
                                "_load_static_trust_cache",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: load_static_trust_cache no-op (no AppleImage4/AMFI)"
                            });
                        }
                        if (!is_defined_in_inputs("_OSKextRemoveKextBootstrap")) {
                            upsert_binding(opts.external_bindings, {
                                "_OSKextRemoveKextBootstrap",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: OSKextRemoveKextBootstrap no-op"
                            });
                        }
                        if (!is_defined_in_inputs("_mbuf_tag_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_mbuf_tag_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: mbuf_tag_init no-op"
                            });
                        }
                        if (!is_defined_in_inputs("_PE_state")) {
                            upsert_binding(opts.external_bindings, {
                                "_PE_state",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {},
                                0x00783500ULL,
                                "C297: PE_state struct at 0x00783500 (bootArgs at +0xA0)"
                            });
                        }
                        if (!is_defined_in_inputs("_arm_vm_prot_finalize")) {
                            upsert_binding(opts.external_bindings, {
                                "_arm_vm_prot_finalize",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD5033B9Fu, 0xD5033FDFu, 0xD65F03C0u}, // DSB ISH; ISB; RET
                                0ULL,
                                "C297: arm_vm_prot_finalize (DSB ISH + ISB; no KLD/PRELINK segments)"
                            });
                        }
                        if (!is_defined_in_inputs("_machine_lockdown")) {
                            // Sets lockdown_done = 1 at 0x00790600, DSB ISH, ISB, RET
                            upsert_binding(opts.external_bindings, {
                                "_machine_lockdown",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0xD280C009u, // MOVZ X9, #0x600
                                    0xF2A00F29u, // MOVK X9, #0x79, LSL #16 (0x00790600)
                                    0x5280002Au, // MOVZ W10, #1
                                    0xB900012Au, // STR W10, [X9] (lockdown_done = 1)
                                    0xD5033B9Fu, // DSB ISH
                                    0xD5033FDFu, // ISB
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "C297: machine_lockdown (software lockdown_done=1 + DSB ISH + ISB; no KTRR/CTRR/WT)"
                            });
                        }
                        if (!is_defined_in_inputs("_PE_lockdown_iokit")) {
                            upsert_binding(opts.external_bindings, {
                                "_PE_lockdown_iokit",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD503201Fu, 0xD65F03C0u}, // Patched in C297 to B _zalloc_iokit_lockdown
                                0ULL,
                                "C297: PE_lockdown_iokit -> genuine _zalloc_iokit_lockdown"
                            });
                        }
                        if (!is_defined_in_inputs("_vm_set_restrictions")) {
                            // Sets vm_restricted_to_single_processor = (X0 <= 3) at 0x00790608
                            upsert_binding(opts.external_bindings, {
                                "_vm_set_restrictions",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {
                                    0x71000C1Fu, // CMP W0, #3
                                    0x1A9F87EAu, // CSET W10, LS (W0 <= 3)
                                    0xD280C109u, // MOVZ X9, #0x608
                                    0xF2A00F29u, // MOVK X9, #0x79, LSL #16 (0x00790608)
                                    0xB900012Au, // STR W10, [X9]
                                    0xD65F03C0u, // RET
                                },
                                0ULL,
                                "C297: vm_set_restrictions(num_cpus) -> vm_restricted_to_single_processor"
                            });
                        }
                        if (!is_defined_in_inputs("_kperf_init_early")) {
                            upsert_binding(opts.external_bindings, {
                                "_kperf_init_early",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET
                                0ULL,
                                "C297: kperf_init_early no-op"
                            });
                        }
                        if (!use_c298 && !is_defined_in_inputs("_bsd_init")) {
                            upsert_binding(opts.external_bindings, {
                                "_bsd_init",
                                SymbolProvenanceClassification::WinIOSArchitectural,
                                {0xD65F03C0u}, // RET (or halt boundary at its VA)
                                0ULL,
                                "C297: bsd_init next upstream boundary"
                            });
                        }
                        if (use_c298) {
                            for (const char* bsd_noop : {"_platform_stall_panic_or_spin", "_throttle_init", "_dev_kmem_init", "_kauth_cred_get_with_ref", "_set_bsdtask_info", "_kauth_cred_set", "_process_name", "___strlcpy_chk", "_fdt_init", "_proc_list_lock", "_proc_list_unlock", "_pghash_insert_locked", "_proc_set_task", "_proc_update_creds_onproc", "_proc_ref_hold_proc_task_struct", "_chgproccnt", "_mac_policy_initbsd", "_mac_cred_label_associate_kernel", "_os_ref_init_count_mask", "_os_ref_init_mask_internal", "_os_ref_init_raw_internal", "_os_ref_init_count_internal", "_bsd_bufferinit", "_IOKitInitializeTime", "_proc_uuid_policy_init", "_mcache_init", "_mbinit", "_restricted_in_port_init", "_audit_init", "_knote_init", "_eventhandler_init", "_aio_init", "_pthread_init", "_pshm_cache_init", "_psem_cache_init", "_nwk_wq_init", "_dlil_init", "_socketinit", "_domaininit", "_iptap_init", "_flow_divert_init", "_necp_init", "_netagent_init", "_memorystatus_freeze_init", "_memorystatus_init", "_kminit", "_IOKitBSDInit", "_dtrace_postinit", "_loopattach", "_gif_init", "_pfloginit", "_ether_family_init", "_cfil_init", "_pkt_mnglr_init", "_utun_register_control", "_ipsec_init", "_netsrc_init", "_nstat_init", "_mptcp_control_register", "_rvi_init", "_if_redirect_init", "_kctl_test_init", "_net_init_run", "_inittodr", "_microtime_with_abstime", "_siginit", "_pal_kernel_announce", "_mountroot_post_hook", "_machine_timeout_bsd_init", "_vntblinit", "_vfs_event_init", "_nchinit", "_vnode_authorize_init", "_nspace_resolver_init", "_decmpfs_init", "_mac_mount_label_init", "_mac_mount_label_associate"}) {
                                if (!is_defined_in_inputs(bsd_noop)) {
                                    upsert_binding(opts.external_bindings, {
                                        bsd_noop,
                                        SymbolProvenanceClassification::WinIOSArchitectural,
                                        {0xD65F03C0u}, // RET
                                        0ULL,
                                        "C298: early bsd_init dependency binding"
                                    });
                                }
                            }
                            if (!is_defined_in_inputs("_current_task")) {
                                upsert_binding(opts.external_bindings, {
                                    "_current_task",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD2900000u, 0xF2A00CA0u, 0xD65F03C0u}, // MOVZ X0, #0x8000; MOVK X0, #0x65, LSL #16; RET
                                    0ULL,
                                    "C298: current_task -> kernel_task (0x00658000)"
                                });
                            }
                            if (!is_defined_in_inputs("_current_uthread")) {
                                upsert_binding(opts.external_bindings, {
                                    "_current_uthread",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD28A0000u, 0xF2A00F20u, 0xD65F03C0u}, // MOVZ X0, #0x5000; MOVK X0, #0x79, LSL #16; RET
                                    0ULL,
                                    "C298: current_uthread -> 0x00795000"
                                });
                            }
                            if (!is_defined_in_inputs("_zalloc_permanent_tag")) {
                                upsert_binding(opts.external_bindings, {
                                    "_zalloc_permanent_tag",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD28B0000u, 0xF2A00F20u, 0xD65F03C0u}, // MOVZ X0, #0x5800; MOVK X0, #0x79, LSL #16; RET
                                    0ULL,
                                    "C298: zalloc_permanent_tag -> 0x00795800"
                                });
                            }
                            if (!is_defined_in_inputs("_setconf")) {
                                upsert_binding(opts.external_bindings, {
                                    "_setconf",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD65F03C0u}, // RET (boundary halt target)
                                    0ULL,
                                    "C298: setconf / root-mount next upstream boundary"
                                });
                            }
                            if (!is_defined_in_inputs("_pseudo_inits")) {
                                upsert_binding(opts.external_bindings, {
                                    "_pseudo_inits",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x00794600ULL, // zeroed pseudo_inits terminator
                                    "C298: empty pseudo_inits table"
                                });
                            }
                            if (!is_defined_in_inputs("_allproc")) {
                                upsert_binding(opts.external_bindings, {
                                    "_allproc",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x00794620ULL,
                                    "C298: allproc head"
                                });
                            }
                            if (!is_defined_in_inputs("_sesshashtbl")) {
                                upsert_binding(opts.external_bindings, {
                                    "_sesshashtbl",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x00794640ULL,
                                    "C298: sesshashtbl"
                                });
                            }
                            if (!is_defined_in_inputs("_sesshash")) {
                                upsert_binding(opts.external_bindings, {
                                    "_sesshash",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x00794660ULL,
                                    "C298: sesshash mask"
                                });
                            }
                            if (!is_defined_in_inputs("_p_refgrp")) {
                                upsert_binding(opts.external_bindings, {
                                    "_p_refgrp",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x00794680ULL,
                                    "C298: p_refgrp"
                                });
                            }
                            if (!is_defined_in_inputs("_vfstbllist")) {
                                upsert_binding(opts.external_bindings, {
                                    "_vfstbllist",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x007946A0ULL,
                                    "C298: vfstbllist"
                                });
                            }
                            if (!is_defined_in_inputs("_vfs_opv_descs")) {
                                upsert_binding(opts.external_bindings, {
                                    "_vfs_opv_descs",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {},
                                    0x007946C0ULL,
                                    "C298: vfs_opv_descs"
                                });
                            }
                            if (!is_defined_in_inputs("_proc_ro_alloc")) {
                                upsert_binding(opts.external_bindings, {
                                    "_proc_ro_alloc",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD2880000u, 0xF2A00F20u, 0xD65F03C0u}, // MOVZ X0, #0x4000; MOVK X0, #0x79, LSL #16; RET
                                    0ULL,
                                    "C298: proc_ro_alloc -> 0x00794000"
                                });
                            }
                            if (!is_defined_in_inputs("_session_alloc")) {
                                upsert_binding(opts.external_bindings, {
                                    "_session_alloc",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD2884000u, 0xF2A00F20u, 0xD65F03C0u}, // MOVZ X0, #0x4200; MOVK X0, #0x79, LSL #16; RET
                                    0ULL,
                                    "C298: session_alloc -> 0x00794200"
                                });
                            }
                            if (!is_defined_in_inputs("_pgrp_alloc")) {
                                upsert_binding(opts.external_bindings, {
                                    "_pgrp_alloc",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {0xD2888000u, 0xF2A00F20u, 0xD65F03C0u}, // MOVZ X0, #0x4400; MOVK X0, #0x79, LSL #16; RET
                                    0ULL,
                                    "C298: pgrp_alloc -> 0x00794400"
                                });
                            }
                            if (!is_defined_in_inputs("_strlen")) {
                                upsert_binding(opts.external_bindings, {
                                    "_strlen",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {
                                        0xAA0003E9u, // MOV X9, X0
                                        0x3840152Au, // LDRB W10, [X9], #1
                                        0x35FFFFEAu, // CBNZ W10, -4
                                        0xCB000129u, // SUB X9, X9, X0
                                        0xD1000520u, // SUB X0, X9, #1
                                        0xD65F03C0u, // RET
                                    },
                                    0ULL,
                                    "C298: strlen(s)"
                                });
                            }
                            if (!is_defined_in_inputs("_strncmp")) {
                                upsert_binding(opts.external_bindings, {
                                    "_strncmp",
                                    SymbolProvenanceClassification::WinIOSArchitectural,
                                    {
                                        0xB40001A2u, // CBZ X2, +52 (ret 0)
                                        0x38401409u, // LDRB W9, [X0], #1
                                        0x3840142Au, // LDRB W10, [X1], #1
                                        0x6B0A013Fu, // CMP W9, W10
                                        0x540000E1u, // B.NE +28 (diff)
                                        0x34000109u, // CBZ W9, +32 (ret 0)
                                        0xF1000442u, // SUBS X2, X2, #1
                                        0x54FFFF41u, // B.NE -24 (loop)
                                        0x52800000u, // MOVZ W0, #0
                                        0xD65F03C0u, // RET
                                        0x4B0A0120u, // SUB W0, W9, W10
                                        0xD65F03C0u, // RET
                                    },
                                    0ULL,
                                    "C298: strncmp(s1, s2, n)"
                                });
                            }
                        }
                    }
                    if (!is_defined_in_inputs("_kernel_thread_create")) {
                        upsert_binding(opts.external_bindings, {
                            "_kernel_thread_create",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0xD28A0009u, // MOVZ X9, #0x5000
                                0xF2A00F09u, // MOVK X9, #0x78, LSL #16
                                0xF9008120u, // STR X0, [X9, #0x100]
                                0xF9000069u, // STR X9, [X3]
                                0xD2800000u, // MOVZ X0, #0
                                0xD65F03C0u, // RET
                            },
                            0ULL,
                            "kernel_thread_create -> bootstrap thread slot at 0x00785000"
                        });
                    }
                    if (!is_defined_in_inputs("_ledger_template_create")) {
                        upsert_binding(opts.external_bindings, {
                            "_ledger_template_create",
                            SymbolProvenanceClassification::TestHarnessStub,
                            {
                                0xD28B0000u, // MOVZ X0, #0x5800
                                0xF2A00F00u, // MOVK X0, #0x78, LSL #16
                                0xD65F03C0u, // RET
                            },
                            0ULL,
                            "ledger_template_create -> 0x00785800"
                        });
                    }
                    for (const char* ledger_sym : {
                             "_ledger_entry_add", "_ledger_set_callback", "_ledger_template_complete"}) {
                        if (!is_defined_in_inputs(ledger_sym)) {
                            upsert_binding(opts.external_bindings, {
                                ledger_sym,
                                SymbolProvenanceClassification::TestHarnessStub,
                                {0xD2800000u, 0xD65F03C0u}, // MOVZ X0, #0; RET
                                0ULL,
                                "C295 bounded ledger template init hook"
                            });
                        }
                    }
                    if (!is_defined_in_inputs("_pmap_ro_zone_memcpy")) {
                        upsert_binding(opts.external_bindings, {
                            "_pmap_ro_zone_memcpy",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0x8B020021u, // ADD X1, X1, X2 (dst = elem + offset)
                                0xB4000384u, // CBZ X4, +112 (to RET)
                                0xD5382029u, // MRS X9, TTBR1_EL1
                                0xD298000Bu, // MOVZ X11, #0xC000
                                0xF2BFFFEBu, // MOVK X11, #0xFFFF, LSL #16
                                0xF2DFFFEBu, // MOVK X11, #0xFFFF, LSL #32 (X11 = 0x0000FFFFFFFFC000)
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD538204Du, // MRS X13, TCR_EL1
                                0xD35055ADu, // UBFX X13, X13, #16, #6 (T1SZ)
                                0xF10041BFu, // CMP X13, #16
                                0x54000081u, // B.NE +16 (skip L0 when T1SZ != 16)
                                0xD36FBC2Au, // UBFX X10, X1, #47, #1 (L0 idx)
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD364B82Au, // UBFX X10, X1, #36, #11 (L1 idx)
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD3598C2Au, // UBFX X10, X1, #25, #11 (L2 idx)
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD34E602Au, // UBFX X10, X1, #14, #11 (L3 idx)
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0x9240342Au, // AND X10, X1, #0x3FFF
                                0xAA0A0121u, // ORR X1, X9, X10 (PA = identity-mapped RW)
                                0x38401465u, // LDRB W5, [X3], #1
                                0x38001425u, // STRB W5, [X1], #1
                                0xF1000484u, // SUBS X4, X4, #1
                                0x54FFFFA1u, // B.NE -12
                                0xD65F03C0u, // RET
                            },
                            0ULL,
                            "pmap_ro_zone_memcpy(zid, elem, offset, new_data, size) via TTBR1 PA walk"
                        });
                    }
                    if (!is_defined_in_inputs("_pmap_ro_zone_bzero")) {
                        upsert_binding(opts.external_bindings, {
                            "_pmap_ro_zone_bzero",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0x8B020021u, // ADD X1, X1, X2 (dst = elem + offset)
                                0xB4000363u, // CBZ X3, +108 (to RET)
                                0xD5382029u, // MRS X9, TTBR1_EL1
                                0xD298000Bu, // MOVZ X11, #0xC000
                                0xF2BFFFEBu, // MOVK X11, #0xFFFF, LSL #16
                                0xF2DFFFEBu, // MOVK X11, #0xFFFF, LSL #32
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD538204Du, // MRS X13, TCR_EL1
                                0xD35055ADu, // UBFX X13, X13, #16, #6 (T1SZ)
                                0xF10041BFu, // CMP X13, #16
                                0x54000081u, // B.NE +16 (skip L0 when T1SZ != 16)
                                0xD36FBC2Au, // UBFX X10, X1, #47, #1 (L0 idx)
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD364B82Au, // UBFX X10, X1, #36, #11
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD3598C2Au, // UBFX X10, X1, #25, #11
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0xD34E602Au, // UBFX X10, X1, #14, #11
                                0xF86A7929u, // LDR X9, [X9, X10, LSL #3]
                                0x8A0B0129u, // AND X9, X9, X11
                                0x9240342Au, // AND X10, X1, #0x3FFF
                                0xAA0A0121u, // ORR X1, X9, X10 (PA = identity-mapped RW)
                                0x3800143Fu, // STRB WZR, [X1], #1
                                0xF1000463u, // SUBS X3, X3, #1
                                0x54FFFFC1u, // B.NE -8
                                0xD65F03C0u, // RET
                            },
                            0ULL,
                            "pmap_ro_zone_bzero(zid, elem, offset, size) via TTBR1 PA walk"
                        });
                    }
                    if (!is_defined_in_inputs("_dtrace_cpu_state_changed_hook")) {
                        upsert_binding(opts.external_bindings, {
                            "_dtrace_cpu_state_changed_hook",
                            SymbolProvenanceClassification::TestHarnessStub,
                            {},
                            0x00785A40ULL,
                            "dtrace_cpu_state_changed_hook (NULL)"
                        });
                    }
                    {
                        std::uint64_t sysctl_slot = 0x00785B00ULL;
                        for (const char* sc_sym : {
                                 "_sysctl__kern_children", "_sysctl__vm_children",
                                 "_sysctl__debug_children", "_sysctl__hw_children",
                                 "_sysctl__machdep_children", "_sysctl__net_children",
                                 "_sysctl__vfs_children", "_sysctl__user_children",
                                 "_sysctl__security_children", "_sysctl__kdebug_children",
                                 "_sysctl__sysctl_children", "_sysctl__kern_ipc_children"}) {
                            if (!is_defined_in_inputs(sc_sym)) {
                                upsert_binding(opts.external_bindings, {
                                    sc_sym,
                                    SymbolProvenanceClassification::TestHarnessStub,
                                    {},
                                    sysctl_slot,
                                    "C295 sysctl_oid_list parent slot"
                                });
                                sysctl_slot += 16ULL;
                            }
                        }
                    }
                    if (!is_defined_in_inputs("_sched_available_cores_lock")) {
                        upsert_binding(opts.external_bindings, {
                            "_sched_available_cores_lock",
                            SymbolProvenanceClassification::TestHarnessStub,
                            {},
                            0x00785A00ULL,
                            "sched_available_cores_lock data slot"
                        });
                    }
                    if (!is_defined_in_inputs("_thread_policy_create")) {
                        upsert_binding(opts.external_bindings, {
                            "_thread_policy_create",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0xD538D08Bu, // MRS X11, TPIDR_EL1 (init_thread)
                                0xF940D96Bu, // LDR X11, [X11, #0x1B0] (init_thread->machine.CpuDatap)
                                0xF900D80Bu, // STR X11, [X0, #0x1B0] (new_thread->machine.CpuDatap)
                                0xF900DC0Bu, // STR X11, [X0, #0x1B8] (kThreadCpuDatap = 440)
                                0x52800BEBu, // MOVZ W11, #95 (MAXPRI_KERNEL)
                                0x7903F80Bu, // STRH W11, [X0, #508] (kThreadSchedPri)
                                0x7903FC0Bu, // STRH W11, [X0, #510] (kThreadBasePri)
                                0xF9406C09u, // LDR X9, [X0, #216] (thread->continuation)
                                0xB40000A9u, // CBZ X9, +20 (to RET)
                                0xDAC133E9u, // AUTIZA X9 (authenticate 0-discriminated continuation from startup.o)
                                0xD29AA0EAu, // MOVZ X10, #0xD507 (THREAD_CONTINUE_T_DISC)
                                0xDAC10149u, // PACIA X9, X10 (re-sign for genuine Call_continuation BLRAA)
                                0xF9006C09u, // STR X9, [X0, #216]
                                0xD65F03C0u, // RET
                            },
                            0ULL,
                            "thread_policy_create -> propagate CpuDatap & re-sign continuation with THREAD_CONTINUE_T_DISC"
                        });
                    }
                    if (!is_defined_in_inputs("_recount_snapshot")) {
                        upsert_binding(opts.external_bindings, {
                            "_recount_snapshot",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0xD53BE049u, // MRS X9, CNTVCT_EL0
                                0xF9000009u, // STR X9, [X0] (snap->rsn_time_mach)
                                0xD65F03C0u, // RET
                            },
                            0ULL,
                            "recount_snapshot(snap) -> rsn_time_mach = CNTVCT_EL0"
                        });
                    }
                    if (!is_defined_in_inputs("_machine_load_context")) {
                        upsert_binding(opts.external_bindings, {
                            "_machine_load_context",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0xF9406C09u, // LDR X9, [X0, #216] (thread->continuation)
                                0xF9407000u, // LDR X0, [X0, #224] (thread->parameter)
                                0xDAC143E9u, // XPACI X9
                                0xD61F0120u, // BR X9
                            },
                            0ULL,
                            "machine_load_context(thread) -> jump to thread->continuation"
                        });
                    }
                    if (!is_defined_in_inputs("_load_context")) {
                        upsert_binding(opts.external_bindings, {
                            "_load_context",
                            SymbolProvenanceClassification::WinIOSArchitectural,
                            {
                                0xF9408009u, // LDR X9, [X0, #0x100]
                                0xDAC143E9u, // XPACI X9
                                0xD61F0120u, // BR X9
                            },
                            0ULL,
                            "load_context -> jump to thread->continuation"
                        });
                    }
                }
            }
            if (use_c290) {
                if (!is_defined_in_inputs("_ml_get_cpu_count")) {
                    upsert_binding(opts.external_bindings, {
                        "_ml_get_cpu_count",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0x52800040u, 0xD65F03C0u}, // MOVZ W0, #2; RET
                        0ULL,
                        "ml_get_cpu_count -> 2 (matches topology_info.num_cpus)"
                    });
                }
                if (!is_defined_in_inputs("_ml_get_cluster_count")) {
                    upsert_binding(opts.external_bindings, {
                        "_ml_get_cluster_count",
                        SymbolProvenanceClassification::WinIOSArchitectural,
                        {0x52800020u, 0xD65F03C0u}, // MOVZ W0, #1; RET
                        0ULL,
                        "ml_get_cluster_count -> 1 (matches topology_info.num_clusters)"
                    });
                }
                if (!is_defined_in_inputs("_vm_page_grab_count")) {
                    upsert_binding(opts.external_bindings, {
                        "_vm_page_grab_count",
                        SymbolProvenanceClassification::TestHarnessStub,
                        {},
                        0x00783440ULL,
                        "vm_page_grab_count scalable counter slot (0x00783440)"
                    });
                }
                if (!is_defined_in_inputs("_vm_pageout_vminfo")) {
                    upsert_binding(opts.external_bindings, {
                        "_vm_pageout_vminfo",
                        SymbolProvenanceClassification::TestHarnessStub,
                        {},
                        0x00783480ULL,
                        "vm_pageout_vminfo struct slot (0x00783480)"
                    });
                }
                if (!is_defined_in_inputs("_zone_get_early_alloc_size")) {
                    upsert_binding(opts.external_bindings, {
                        "_zone_get_early_alloc_size",
                        SymbolProvenanceClassification::TestHarnessStub,
                        {0xD2880000u, 0xD65F03C0u}, // MOVZ X0, #0x4000; RET (16 KiB)
                        0ULL,
                        "C290 bounded zone_get_early_alloc_size -> 16 KiB"
                    });
                }
                if (!is_defined_in_inputs("_zone_early_mem_init")) {
                    upsert_binding(opts.external_bindings, {
                        "_zone_early_mem_init",
                        SymbolProvenanceClassification::TestHarnessStub,
                        bump_alloc_insns,
                        0ULL,
                        "C290 guest RAM bump allocator for zone_early_mem_init"
                    });
                }
            }
        }
        if (!is_defined_in_inputs("_default_thread_requested_policy")) {
            upsert_binding(opts.external_bindings, {
                "_default_thread_requested_policy",
                SymbolProvenanceClassification::TestHarnessStub,
                {},
                0x00783280ULL,
                "default_thread_requested_policy struct (64 bytes at 0x00783280)"
            });
        }
        if (!is_defined_in_inputs("_RTClockData")) {
            upsert_binding(opts.external_bindings, {
                "_RTClockData",
                SymbolProvenanceClassification::TestHarnessStub,
                {},
                0x00783200ULL,
                "RTClockData struct (256 bytes at 0x00783200)"
            });
        }
        if (!is_defined_in_inputs("_gPEClockFrequencyInfo")) {
            upsert_binding(opts.external_bindings, {
                "_gPEClockFrequencyInfo",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {},
                0x00783100ULL,
                "gPEClockFrequencyInfo (24 MHz)"
            });
        }
        if (!is_defined_in_inputs("_ml_get_topology_info")) {
            upsert_binding(opts.external_bindings, {
                "_ml_get_topology_info",
                SymbolProvenanceClassification::WinIOSArchitectural,
                {0xD2863000u, 0xF2A00F00u, 0xD65F03C0u}, // MOVZ X0, #0x3180; MOVK X0, #0x78, LSL #16; RET -> 0x00783180
                0ULL,
                "ml_get_topology_info -> 0x00783180"
            });
        }
    }

    // Never let default runner bindings shadow symbols genuinely defined by loaded XNU objects.
    opts.external_bindings.erase(
        std::remove_if(opts.external_bindings.begin(), opts.external_bindings.end(),
                       [&](const BoundedExternalBinding& b) {
                           return is_defined_in_inputs(b.symbol_name.c_str());
                       }),
        opts.external_bindings.end());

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
        if (is_defined_in_inputs(sym)) {
            return true;
        }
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
    if (use_bootstrap) {
        out_mem.write_u64(static_cast<std::size_t>(0x00783000ULL - bias), 0x00500000ULL);
        // sane_size = 128 MiB
        out_mem.write_u64(static_cast<std::size_t>(0x00783300ULL - bias), 128ULL * 1024ULL * 1024ULL);
        // gPEClockFrequencyInfo (timebase_frequency_hz at +0x18 / +0x10 = 24 MHz)
        out_mem.write_u64(static_cast<std::size_t>(0x00783100ULL + 0x00u - bias), 24000000ULL);
        out_mem.write_u64(static_cast<std::size_t>(0x00783100ULL + 0x08u - bias), 24000000ULL);
        out_mem.write_u64(static_cast<std::size_t>(0x00783100ULL + 0x10u - bias), 24000000ULL);
        out_mem.write_u64(static_cast<std::size_t>(0x00783100ULL + 0x18u - bias), 24000000ULL);
        // struct timebase_freq_t at 0x00783120: {24000000, 1}
        out_mem.write_u64(static_cast<std::size_t>(0x00783120ULL + 0x00u - bias), 24000000ULL);
        out_mem.write_u64(static_cast<std::size_t>(0x00783120ULL + 0x08u - bias), 1ULL);
        // topology info at 0x00783180 (and genuine _topology_info if linked): num_cpus=2, max_cpu_id=1, num_clusters=1
        out_mem.write_u32(static_cast<std::size_t>(0x00783180ULL + 0x04u - bias), 2u);
        out_mem.write_u32(static_cast<std::size_t>(0x00783180ULL + 0x08u - bias), 1u);
        out_mem.write_u32(static_cast<std::size_t>(0x00783180ULL + 0x0Cu - bias), 1u);
        if (out_link.find_symbol_va("_topology_info", va)) {
            out_mem.write_u32(static_cast<std::size_t>(va + 0x04u - bias), 2u);
            out_mem.write_u32(static_cast<std::size_t>(va + 0x08u - bias), 1u);
            out_mem.write_u32(static_cast<std::size_t>(va + 0x0Cu - bias), 1u);
        }
        // Copy _sched_dualq_dispatch table to _sched_edge_dispatch (0x00781000) for thread.o
        std::uint64_t dualq_va = 0, edge_va = 0;
        if (out_link.find_symbol_va("_sched_dualq_dispatch", dualq_va) &&
            out_link.find_symbol_va("_sched_edge_dispatch", edge_va)) {
            for (std::size_t off = 0; off < 0x200u; off += 8u) {
                out_mem.write_u64(static_cast<std::size_t>(edge_va + off - bias),
                                  out_mem.read_u64(static_cast<std::size_t>(dualq_va + off - bias)));
            }
        }
    }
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
    if (use_c295) {
        using namespace winios::kernel::xnu_abi;
        const std::uint64_t kt = 0x00658000ULL;
        out_mem.write_u16(static_cast<std::size_t>(kt + kTaskActive - bias), 1u);
        out_mem.write_u16(static_cast<std::size_t>(kt + kTaskHalting - bias), 0u);
        out_mem.write_u16(static_cast<std::size_t>(kt + 148ULL - bias), 81u); // priority = BASEPRI_KERNEL (non-suspend-stats)
        out_mem.write_u16(static_cast<std::size_t>(kt + 150ULL - bias), 95u); // max_priority = MAXPRI_KERNEL (non-suspend-stats)
        out_mem.write_u16(static_cast<std::size_t>(kt + 532ULL - bias), 81u); // priority (CONFIG_TASK_SUSPEND_STATS=1)
        out_mem.write_u16(static_cast<std::size_t>(kt + 534ULL - bias), 95u); // max_priority (CONFIG_TASK_SUSPEND_STATS=1)
        out_mem.write_u64(static_cast<std::size_t>(kt + kTaskThreads - bias), kt + kTaskThreads);
        out_mem.write_u64(static_cast<std::size_t>(kt + kTaskThreads + 8ULL - bias), kt + kTaskThreads);
    }
    if (out_link.find_symbol_va("_kernel_map", va)) {
        out_mem.write_u64(static_cast<std::size_t>(va - bias), 0x00782400ULL);
    }
    if (use_bootstrap) {
        out_mem.write_u32(static_cast<std::size_t>(0x00783340ULL - bias), 1024u); // task_max
        out_mem.write_u32(static_cast<std::size_t>(0x00783348ULL - bias), 2048u); // task_threadmax
        out_mem.write_u32(static_cast<std::size_t>(0x00783350ULL - bias), 2048u); // thread_max
        out_mem.write_u32(static_cast<std::size_t>(0x00783360ULL - bias), 23u);   // version_major
        out_mem.write_u64(static_cast<std::size_t>(0x00783370ULL - bias), 0x00302E3130554E58ULL); // "XNU01.0"
    }
    if (use_c289) {
        using namespace winios::kernel::xnu_abi;
        out_mem.write_u64(static_cast<std::size_t>(kC289PhysPoolStateVa + 0x00ULL - bias), kC289DefaultPhysStartPn);
        out_mem.write_u64(static_cast<std::size_t>(kC289PhysPoolStateVa + 0x08ULL - bias), kC289DefaultPhysEndPn);
        out_mem.write_u64(static_cast<std::size_t>(kC289PhysPoolStateVa + 0x10ULL - bias), kC289DefaultVspaceStart);
        out_mem.write_u64(static_cast<std::size_t>(kC289PhysPoolStateVa + 0x18ULL - bias), kC289DefaultVspaceEnd);
        const std::uint64_t pmap_store_va = kC289KernelPmapVa + 8ULL;
        out_mem.write_u64(static_cast<std::size_t>(kC289KernelPmapVa - bias), pmap_store_va);
        out_mem.write_u64(static_cast<std::size_t>(pmap_store_va + kPmapTte - bias), kC289KernelL3TableVa);
        out_mem.write_u64(static_cast<std::size_t>(pmap_store_va + kPmapTtep - bias), kC289KernelL3TableVa);
        out_mem.write_u64(static_cast<std::size_t>(pmap_store_va + kPmapMin - bias), kC289DefaultVspaceStart);
        out_mem.write_u64(static_cast<std::size_t>(pmap_store_va + kPmapMax - bias), kC289DefaultVspaceEnd);
        out_mem.write_u32(static_cast<std::size_t>(pmap_store_va + kPmapRefCount - bias), 1u);
        // BootArgs pointer at 0x00783580 -> boot_args struct at 0x00783590
        out_mem.write_u64(static_cast<std::size_t>(0x00783580ULL - bias), 0x00783590ULL);
        out_mem.write_u16(static_cast<std::size_t>(0x00783590ULL + 0x00ULL - bias), 1u); // Revision
        out_mem.write_u16(static_cast<std::size_t>(0x00783590ULL + 0x02ULL - bias), 2u); // Version
        const std::uint64_t boot_mem_sz = use_c290 ? static_cast<std::uint64_t>(cfg.ram_size_bytes) : 0x08000000ULL;
        out_mem.write_u64(static_cast<std::size_t>(0x00783590ULL + 0x18ULL - bias), boot_mem_sz); // memSize
        out_mem.write_u64(static_cast<std::size_t>(0x00783590ULL + 0x20ULL - bias), 0x00800000ULL); // topOfKernelData
        if (use_c292) {
            out_mem.write_u64(static_cast<std::size_t>(0x00783300ULL - bias), boot_mem_sz); // max_mem / sane_size
            out_mem.write_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x00ULL - bias), kC292PtReserveStartPn);
            out_mem.write_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x08ULL - bias), kC292PtReserveEndPn);
            out_mem.write_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x10ULL - bias), 0ULL);
            out_mem.write_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x18ULL - bias), 0ULL);
            if (use_c293) {
                out_mem.write_u64(static_cast<std::size_t>(kC289PhysPoolStateVa + 0x10ULL - bias), 0xFFFFFE0000D00000ULL);
                out_mem.write_u64(static_cast<std::size_t>(kC289PhysPoolStateVa + 0x18ULL - bias), 0xFFFFFE0001000000ULL);
                out_mem.write_u64(static_cast<std::size_t>(kC293UthreadSizeVa - bias), 512ULL);
                out_mem.write_u64(static_cast<std::size_t>(kC293UthreadSizeVa + 8ULL - bias), 0x5959595959595959ULL);
                for (std::uint32_t mi = 0; mi < 19u; ++mi) {
                    const std::uint64_t base = 0x00783800ULL + static_cast<std::uint64_t>(mi) * 64ULL - bias;
                    const std::uint32_t start_id = 1000u + mi * 100u;
                    out_mem.write_u32(static_cast<std::size_t>(base + 0x08ULL), start_id);
                    out_mem.write_u32(static_cast<std::size_t>(base + 0x0CULL), start_id);
                    out_mem.write_u32(static_cast<std::size_t>(base + 0x10ULL), 0x100u);
                }
                out_mem.write_u64(static_cast<std::size_t>(0x00783CE0ULL - bias), 0ULL);
                out_mem.write_u64(static_cast<std::size_t>(0x00783CE8ULL - bias), 0ULL);
                out_mem.write_u64(static_cast<std::size_t>(0x00783CF0ULL - bias), boot_mem_sz);
                if (use_c295) {
                    out_mem.write_u32(static_cast<std::size_t>(0x00783CF8ULL - bias), 0u); // debug_enabled = FALSE
                    // init_thread (0x00780000) -> BootCpuData scratch (0x00786000)
                    out_mem.write_u64(static_cast<std::size_t>(0x00780000ULL + 0x1B0ULL - bias), 0x00786000ULL);
                    out_mem.write_u64(static_cast<std::size_t>(0x00780000ULL + 0x1B8ULL - bias), 0x00786000ULL);
                }
                if (use_c296) {
                    std::uint64_t reg_va = 0;
                    if (out_link.find_symbol_va("_register_crypto_functions", reg_va)) {
                        constexpr std::uint64_t kCryptoFuncsVa = 0x00790000ULL;
                        constexpr std::uint64_t kFnGenVa       = 0x00790200ULL;
                        constexpr std::uint64_t kFnUniVa       = 0x00790240ULL;
                        constexpr std::uint64_t kFnCtxSzVa     = 0x00790280ULL;
                        constexpr std::uint64_t kFnKmemInitVa  = 0x007902C0ULL;

                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x00u - bias), 0xB40000A1u); // CBZ X1, +20 (RET 0)
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x04u - bias), 0xF9400009u); // LDR X9, [X0]
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x08u - bias), 0x91000529u); // ADD X9, X9, #1
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x0Cu - bias), 0xF9000009u); // STR X9, [X0]
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x10u - bias), 0x38001449u); // STRB W9, [X2], #1
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x14u - bias), 0xF1000421u); // SUBS X1, X1, #1
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x18u - bias), 0x54FFFF61u); // B.NE -20
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x1Cu - bias), 0xD2800000u); // MOVZ X0, #0
                        out_mem.write_u32(static_cast<std::size_t>(kFnGenVa + 0x20u - bias), 0xD65F03C0u); // RET

                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x00u - bias), 0xF9400009u); // LDR X9, [X0]
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x04u - bias), 0x91000529u); // ADD X9, X9, #1
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x08u - bias), 0xF9000009u); // STR X9, [X0]
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x0Cu - bias), 0xB4000081u); // CBZ X1, +16
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x10u - bias), 0x9AC1092Au); // UDIV X10, X9, X1
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x14u - bias), 0x9B01A54Bu); // MSUB X11, X10, X1, X9
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x18u - bias), 0xF900004Bu); // STR X11, [X2]
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x1Cu - bias), 0xD2800000u); // MOVZ X0, #0
                        out_mem.write_u32(static_cast<std::size_t>(kFnUniVa + 0x20u - bias), 0xD65F03C0u); // RET

                        out_mem.write_u32(static_cast<std::size_t>(kFnCtxSzVa + 0x00u - bias), 0xD2800800u); // MOVZ X0, #64
                        out_mem.write_u32(static_cast<std::size_t>(kFnCtxSzVa + 0x04u - bias), 0xD65F03C0u); // RET

                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x00u - bias), 0xD53BE049u); // MRS X9, CNTVCT_EL0
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x04u - bias), 0xB2400129u); // ORR X9, X9, #1
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x08u - bias), 0xF9000009u); // STR X9, [X0]
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x0Cu - bias), 0xF9000409u); // STR X9, [X0, #8]
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x10u - bias), 0xD28969AAu); // MOVZ X10, #0x4B4D
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x14u - bias), 0xF2A8A9AAu); // MOVK X10, #0x454D, LSL #16
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x18u - bias), 0xF900080Au); // STR X10, [X0, #16]
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x1Cu - bias), 0xD2800000u); // MOVZ X0, #0
                        out_mem.write_u32(static_cast<std::size_t>(kFnKmemInitVa + 0x20u - bias), 0xD65F03C0u); // RET

                        auto sign_fn = [&](std::uint64_t fn_va) {
                            return sign_xnu_pointer(cfg.pac_keys, fn_va, 0u, 0ULL, false, winios::cpu::PacKeyType::InstructionA);
                        };
                        out_mem.write_u64(static_cast<std::size_t>(kCryptoFuncsVa + 0x140u - bias), sign_fn(kFnGenVa));
                        out_mem.write_u64(static_cast<std::size_t>(kCryptoFuncsVa + 0x148u - bias), sign_fn(kFnUniVa));
                        out_mem.write_u64(static_cast<std::size_t>(kCryptoFuncsVa + 0x150u - bias), sign_fn(kFnCtxSzVa));
                        out_mem.write_u64(static_cast<std::size_t>(kCryptoFuncsVa + 0x158u - bias), sign_fn(kFnKmemInitVa));

                        std::uint64_t pe_iokit_va = 0;
                        if (out_link.find_symbol_va("_PE_init_iokit", pe_iokit_va)) {
                            const std::size_t off = static_cast<std::size_t>(pe_iokit_va - bias);
                            out_mem.write_u32(off + 0u, 0xD2800000u); // MOVZ X0, #0
                            out_mem.write_u32(off + 4u, 0xF2A00F20u); // MOVK X0, #0x79, LSL #16 (0x00790000)
                            const std::int64_t rel = static_cast<std::int64_t>(reg_va) - static_cast<std::int64_t>(pe_iokit_va + 8u);
                            out_mem.write_u32(off + 8u, 0x14000000u | (static_cast<std::uint32_t>(rel >> 2) & 0x03FFFFFFu)); // B _register_crypto_functions
                        }
                    }
                    if (use_c297) {
                        // Populate PE_state.bootArgs (+0xA0) -> 0x00783590
                        out_mem.write_u64(static_cast<std::size_t>(0x007835A0ULL - bias), 0x00783590ULL);
                        // Patch _PE_lockdown_iokit to branch directly to genuine _zalloc_iokit_lockdown
                        std::uint64_t pe_ld_va = 0, zalloc_ld_va = 0;
                        if (out_link.find_symbol_va("_PE_lockdown_iokit", pe_ld_va) &&
                            out_link.find_symbol_va("_zalloc_iokit_lockdown", zalloc_ld_va)) {
                            const std::size_t off = static_cast<std::size_t>(pe_ld_va - bias);
                            const std::int64_t rel = static_cast<std::int64_t>(zalloc_ld_va) - static_cast<std::int64_t>(pe_ld_va);
                            out_mem.write_u32(off, 0x14000000u | (static_cast<std::uint32_t>(rel >> 2) & 0x03FFFFFFu)); // B _zalloc_iokit_lockdown
                        }
                    }
                    if (use_c298) {
                        std::uint64_t kernproc_va = 0;
                        if (out_link.find_symbol_va("_kernproc", kernproc_va)) {
                            out_mem.write_u64(static_cast<std::size_t>(kernproc_va - bias), 0x00793000ULL);
                        }
                        // _sesshashtbl (0x00794640) -> hash table array at 0x00794800
                        out_mem.write_u64(static_cast<std::size_t>(0x00794640ULL - bias), 0x00794800ULL);
                    }
                }
                if (use_c294) {
                    for (const char* obj_ptr_sym : {"_kernel_object_default", "_compressor_object", "_retired_pages_object", "_pmap_object"}) {
                        std::uint64_t sym_va = 0;
                        if (out_link.find_symbol_va(obj_ptr_sym, sym_va) && sym_va >= bias) {
                            const std::uint64_t cur_ptr = out_mem.read_u64(static_cast<std::size_t>(sym_va - bias));
                            if (cur_ptr != 0ULL && (cur_ptr & 0xFFFF000000000000ULL) == 0ULL) {
                                out_mem.write_u64(static_cast<std::size_t>(sym_va - bias), 0xFFFFFE0000000000ULL | cur_ptr);
                            }
                        }
                    }
                    std::uint64_t pmap_init_va = 0, pmap_obj_va = 0, vm_obj_alloc_va = 0;
                    if (out_link.find_symbol_va("_pmap_init", pmap_init_va) &&
                        out_link.find_symbol_va("_pmap_object", pmap_obj_va) &&
                        out_link.find_symbol_va("__vm_object_allocate", vm_obj_alloc_va)) {
                        const std::size_t off = static_cast<std::size_t>(pmap_init_va - bias);
                        out_mem.write_u32(off + 0u,  0xD2A02000u); // MOVZ X0, #0x0100, LSL #16 (16 MiB)
                        out_mem.write_u32(off + 4u,  0xD2800001u | ((static_cast<std::uint32_t>(pmap_obj_va) & 0xFFFFu) << 5u));
                        out_mem.write_u32(off + 8u,  0xF2A00001u | (((static_cast<std::uint32_t>(pmap_obj_va >> 16u)) & 0xFFFFu) << 5u));
                        out_mem.write_u32(off + 12u, 0xF9400021u); // LDR X1, [X1]
                        const std::int64_t rel = static_cast<std::int64_t>(vm_obj_alloc_va) - static_cast<std::int64_t>(pmap_init_va + 16u);
                        out_mem.write_u32(off + 16u, 0x14000000u | (static_cast<std::uint32_t>(rel >> 2) & 0x03FFFFFFu));
                        out_mem.write_u32(off + 20u, 0xD65F03C0u); // RET
                    }
                }
            }
        } else if (use_c290) {
            out_mem.write_u64(static_cast<std::size_t>(0x00783300ULL - bias), boot_mem_sz); // max_mem / sane_size
            out_mem.write_u64(static_cast<std::size_t>(0x00783450ULL - bias), 0x300ULL);    // high-steal pool start
            out_mem.write_u64(static_cast<std::size_t>(0x00783458ULL - bias), 0x2000ULL);   // high-steal pool end (virtual steal PFNs for pmap_enter)
        }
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

void XnuContinuationSchedulerRunner::configure_16k_dual_ttbr_mmu(
    ::CPU& cpu,
    ::Memory& mem,
    std::uint8_t t1sz,
    bool map_ttbr1_data_alias) {
    using namespace winios::kernel::xnu_abi;
    // Zero root tables
    for (std::uint64_t off = 0; off < 0x4000ULL; off += 8ULL) {
        mem.write_u64(static_cast<std::size_t>(kC292Ttbr0RootVa + off), 0ULL);
        mem.write_u64(static_cast<std::size_t>(kC292Ttbr1L1Va + off), 0ULL);
        mem.write_u64(static_cast<std::size_t>(kC292Ttbr1L0Va + off), 0ULL);
    }
    // TTBR0 L2[0] = 32 MiB identity block covering [0..32 MiB)
    mem.write_u64(static_cast<std::size_t>(kC292Ttbr0RootVa), 0x0000000000000401ULL);
    if (t1sz == 16u || t1sz == 0u) {
        // 48-bit TTBR1: L0[1] -> L1 root
        mem.write_u64(static_cast<std::size_t>(kC292Ttbr1L0Va + 8ULL), kC292Ttbr1L1Va | 0x3ULL);
        if (map_ttbr1_data_alias) {
            const std::uint64_t cur_pn = mem.read_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x00ULL));
            const std::uint64_t end_pn = mem.read_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x08ULL));
            if (cur_pn + 2ULL <= end_pn) {
                const std::uint64_t l2_pa = cur_pn << kArmPgShift;
                const std::uint64_t l3_pa = (cur_pn + 1ULL) << kArmPgShift;
                mem.write_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x00ULL), cur_pn + 2ULL);
                mem.write_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x10ULL),
                              mem.read_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x10ULL)) + 2ULL);
                for (std::uint64_t off = 0; off < 0x4000ULL; off += 8ULL) {
                    mem.write_u64(static_cast<std::size_t>(l2_pa + off), 0ULL);
                    mem.write_u64(static_cast<std::size_t>(l3_pa + off), 0ULL);
                }
                mem.write_u64(static_cast<std::size_t>(kC292Ttbr1L1Va + 0x7E0ULL * 8ULL), l2_pa | 0x3ULL);
                mem.write_u64(static_cast<std::size_t>(l2_pa), l3_pa | 0x3ULL);
                for (std::uint64_t idx = 0x80ULL; idx < 0xC0ULL; ++idx) {
                    mem.write_u64(static_cast<std::size_t>(l3_pa + idx * 8ULL),
                                  (idx << kArmPgShift) | 0x0060000000000703ULL);
                }
            }
        }
        cpu.set_ttbr1_el1(kC292Ttbr1L0Va);
    } else {
        cpu.set_ttbr1_el1(kC292Ttbr1L1Va);
    }
    cpu.set_ttbr0_el1(kC292Ttbr0RootVa);
    cpu.set_mair_el1(0x00000000000000FFULL);
    // TG1=16K (1<<30), T1SZ, TG0=16K (2<<14), T0SZ=28, IPS=40-bit (2<<32), AS=16-bit (1<<36), A1=TTBR1 (1<<22)
    const std::uint64_t tcr = (1ULL << 30u) | (static_cast<std::uint64_t>(t1sz & 0x3Fu) << 16u) |
                              (2ULL << 14u) | 28ULL |
                              (2ULL << 32u) | (1ULL << 36u) | (1ULL << 22u);
    cpu.set_tcr_el1(tcr);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);
}

PhysicalPageInventory XnuContinuationSchedulerRunner::inspect_physical_page_inventory(
    const ::Memory& mem,
    const MachOMultiObjectLinkResult& link,
    const XnuRunnerConfig& cfg) {
    using namespace winios::kernel::xnu_abi;
    PhysicalPageInventory inv{};
    inv.total_pages = static_cast<std::uint64_t>(cfg.ram_size_bytes) / kArmPgBytes;
    inv.resv_low = kC289DefaultPhysStartPn; // 512 (0x000..0x1FF)

    std::uint64_t free_va = 0, wire_va = 0, stolen_va = 0, pcpu_free_va = 0;
    (void)link.find_symbol_va("_vm_page_free_count", free_va);
    (void)link.find_symbol_va("_vm_page_wire_count", wire_va);
    (void)link.find_symbol_va("_vm_page_stolen_count", stolen_va);
    (void)link.find_symbol_va("_percpu_slot_free_pages", pcpu_free_va);

    const std::uint64_t bias = cfg.virtual_base_bias;
    inv.stolen_meta = (stolen_va != 0) ? mem.read_u32(static_cast<std::size_t>(stolen_va - bias)) : 0ULL;
    inv.managed_global_free = (free_va != 0) ? mem.read_u32(static_cast<std::size_t>(free_va - bias)) : 0ULL;

    if (pcpu_free_va != 0) {
        std::uint64_t cur = mem.read_u64(static_cast<std::size_t>(pcpu_free_va - bias));
        std::uint64_t guard = 0;
        while (cur != 0 && cur >= bias && (cur - bias + 8ULL) <= mem.size() && guard < inv.total_pages) {
            ++inv.managed_percpu_free;
            cur = mem.read_u64(static_cast<std::size_t>(cur - bias));
            ++guard;
        }
    }

    const bool is_c292_plus = cfg.use_genuine_c292_closure || cfg.use_genuine_c293_closure || cfg.use_genuine_c294_closure || cfg.use_genuine_c295_closure || cfg.use_genuine_c296_closure || cfg.use_genuine_c297_closure || cfg.use_genuine_c298_closure || cfg.use_genuine_c299_closure || cfg.use_genuine_c300_closure || cfg.use_genuine_c301_closure || cfg.use_genuine_c302_closure || cfg.use_genuine_c303_closure || cfg.use_genuine_c304_closure || cfg.use_genuine_c305_closure || cfg.use_genuine_c306_closure || cfg.use_genuine_c308_closure || cfg.use_genuine_c309_closure || cfg.use_genuine_c310_closure || cfg.use_genuine_c311_closure;
    const std::uint64_t pt_alloc = mem.read_u64(static_cast<std::size_t>(kC292PtPoolStateVa + 0x10ULL - bias));
    inv.page_table_pages = is_c292_plus ? pt_alloc : 0ULL;
    const std::uint64_t resv_high_total = (inv.total_pages > kC292PtReserveStartPn)
        ? (inv.total_pages - kC292PtReserveStartPn) : 0ULL; // 256 (0x300..0x3FF)
    std::uint64_t hi_steal_used = 0ULL;
    if (!is_c292_plus && (cfg.use_genuine_c290_closure || cfg.use_genuine_c291_closure)) {
        const std::uint64_t hi_cur = mem.read_u64(static_cast<std::size_t>(kC292PtPoolStateVa - bias));
        if (hi_cur > kC292PtReserveStartPn && hi_cur <= inv.total_pages) {
            hi_steal_used = hi_cur - kC292PtReserveStartPn;
        }
    }
    const std::uint64_t high_used = inv.page_table_pages + hi_steal_used;
    inv.resv_high_unallocated = (resv_high_total > high_used)
        ? (resv_high_total - high_used) : 0ULL;

    const std::uint64_t raw_wire = (wire_va != 0) ? mem.read_u32(static_cast<std::size_t>(wire_va - bias)) : 0ULL;
    const std::uint64_t non_managed_wire = inv.resv_low + inv.stolen_meta + inv.resv_high_unallocated + inv.page_table_pages;
    if (cfg.use_genuine_c293_closure || cfg.use_genuine_c294_closure || cfg.use_genuine_c295_closure || cfg.use_genuine_c296_closure || cfg.use_genuine_c297_closure || cfg.use_genuine_c298_closure || cfg.use_genuine_c299_closure || cfg.use_genuine_c300_closure || cfg.use_genuine_c301_closure || cfg.use_genuine_c302_closure || cfg.use_genuine_c303_closure || cfg.use_genuine_c304_closure || cfg.use_genuine_c305_closure || cfg.use_genuine_c306_closure || cfg.use_genuine_c308_closure || cfg.use_genuine_c309_closure || cfg.use_genuine_c310_closure || cfg.use_genuine_c311_closure) {
        // In C293, genuine vm_page_grab/pmap_pages_alloc_zeroed/vm_page_wire allocate from the managed pool
        // [kC289DefaultPhysStartPn, kC292PtReserveStartPn) minus _vm_page_stolen_count.
        const std::uint64_t phys_window = (kC292PtReserveStartPn > kC289DefaultPhysStartPn)
            ? (kC292PtReserveStartPn - kC289DefaultPhysStartPn) : 0ULL;
        const std::uint64_t managed_pool = (phys_window > inv.stolen_meta) ? (phys_window - inv.stolen_meta) : 0ULL;
        const std::uint64_t free_sum = inv.managed_global_free + inv.managed_percpu_free;
        inv.managed_wired_kernel = (managed_pool >= free_sum) ? (managed_pool - free_sum) : 0ULL;
    } else if (!is_c292_plus && (cfg.use_genuine_c290_closure || cfg.use_genuine_c291_closure)) {
        // In C290/C291, _vm_page_bootstrap hadn't separated hi_steal_used from 254 managed pages.
        const std::uint64_t managed_pool = 254ULL;
        const std::uint64_t free_sum = inv.managed_global_free + inv.managed_percpu_free;
        inv.managed_wired_kernel = (managed_pool > free_sum) ? (managed_pool - free_sum) : 0ULL;
    } else {
        inv.managed_wired_kernel = (raw_wire >= non_managed_wire) ? (raw_wire - non_managed_wire) : 0ULL;
    }

    inv.accounted_sum = inv.resv_low + inv.stolen_meta + inv.managed_global_free +
                        inv.managed_percpu_free + inv.managed_wired_kernel +
                        inv.page_table_pages + inv.resv_high_unallocated;
    inv.balanced = (inv.accounted_sum == inv.total_pages);
    return inv;
}

} // namespace winios::loader
