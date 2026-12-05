// ============================================================================
// WinIOS Campaign 285: Mach-O Linker Security & Hardening Audit Tests
// - __AUTH_CONST (0x1 RO), __AUTH (0x3 RW), __TEXT_EXEC (0x5 RX) vm_prot
// - S_THREAD_LOCAL_ZEROFILL (0x12) zerofill parsing & staging
// - Empty (start == end) section$start$/end$ & segment$start$/end$ synthesis
// - r_extern == 0 PAGE21/PAGEOFF12 with target_sec_orig_addr != 0, cur_addend == 0
// - BoundedExternalBinding prebound_va + stub_instructions rejection &
//   provenance_regions recording for classify_va(prebound_va)
// - Malformed Mach-O rejection matrix
// - Expanded 15-object genuine XNU closure with W^X & provenance verification
// ============================================================================

#include "loader/guest_memory_map.h"
#include "loader/macho_object_integrator.h"
#include "memory/memory.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

int g_checks = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAIL: " << (msg) << " (" << #cond << ") at line "    \
                      << __LINE__ << "\n";                                     \
            return 1;                                                          \
        }                                                                      \
        ++g_checks;                                                            \
    } while (0)

struct SecSpec {
    std::string segname;
    std::string sectname;
    std::uint64_t addr{0};
    std::uint32_t align_log2{2};
    std::uint32_t flags{0};
    std::vector<std::uint8_t> bytes;
    std::uint64_t virtual_size{0}; // if non-zero, overrides bytes.size() for zerofill
    struct RelocSpec {
        std::int32_t r_address{0};
        std::uint32_t symbolnum{0};
        bool pcrel{false};
        std::uint8_t length{2};
        bool is_extern{true};
        std::uint8_t type{0};
    };
    std::vector<RelocSpec> relocs;
};

struct SymSpec {
    std::string name;
    std::uint8_t n_type{0x0F}; // N_SECT | N_EXT
    std::uint8_t n_sect{1};
    std::uint16_t n_desc{0};
    std::uint64_t n_value{0};
};

bool is_zerofill_flags(std::uint32_t flags) {
    const std::uint32_t t = flags & 0xFFu;
    return t == 0x1u || t == 0xCu || t == 0x12u;
}

std::vector<std::uint8_t> build_mh_object(const std::vector<SecSpec>& secs,
                                          const std::vector<SymSpec>& syms) {
    std::vector<std::uint8_t> out;
    auto push32 = [&](std::uint32_t v) {
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFF));
    };
    auto push64 = [&](std::uint64_t v) {
        for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFF));
    };
    auto push16_str = [&](const std::string& s) {
        for (std::size_t i = 0; i < 16; ++i) {
            out.push_back(i < s.size() ? static_cast<std::uint8_t>(s[i]) : 0);
        }
    };

    const std::uint32_t hdr_size = 32;
    const std::uint32_t seg_cmd_size = 72u + static_cast<std::uint32_t>(secs.size()) * 80u;
    const std::uint32_t sym_cmd_size = 24u;
    std::uint32_t cursor = hdr_size + seg_cmd_size + sym_cmd_size;

    std::vector<std::uint32_t> sec_offs(secs.size(), 0);
    std::vector<std::uint64_t> sec_sizes(secs.size(), 0);
    std::uint64_t vm_total = 0;
    std::uint64_t file_total = 0;
    for (std::size_t i = 0; i < secs.size(); ++i) {
        const bool is_zf = is_zerofill_flags(secs[i].flags);
        sec_sizes[i] = secs[i].virtual_size != 0u ? secs[i].virtual_size : secs[i].bytes.size();
        if (!is_zf && !secs[i].bytes.empty()) {
            sec_offs[i] = cursor;
            cursor += static_cast<std::uint32_t>(secs[i].bytes.size());
            file_total += secs[i].bytes.size();
        }
        vm_total = (std::max)(vm_total, secs[i].addr + sec_sizes[i]);
    }

    std::vector<std::uint32_t> rel_offs(secs.size(), 0);
    for (std::size_t i = 0; i < secs.size(); ++i) {
        if (!secs[i].relocs.empty()) {
            rel_offs[i] = cursor;
            cursor += static_cast<std::uint32_t>(secs[i].relocs.size()) * 8u;
        }
    }

    const std::uint32_t sym_off = cursor;
    cursor += static_cast<std::uint32_t>(syms.size()) * 16u;
    const std::uint32_t str_off = cursor;
    std::string strtab = "\0";
    std::vector<std::uint32_t> strx(syms.size(), 0);
    for (std::size_t i = 0; i < syms.size(); ++i) {
        strx[i] = static_cast<std::uint32_t>(strtab.size());
        strtab += syms[i].name;
        strtab.push_back('\0');
    }

    // mach_header_64
    push32(0xFEEDFACFu);
    push32(0x0100000Cu);
    push32(2u);
    push32(1u); // MH_OBJECT
    push32(2u); // ncmds
    push32(seg_cmd_size + sym_cmd_size);
    push32(0u);
    push32(0u);

    // LC_SEGMENT_64
    push32(0x19u);
    push32(seg_cmd_size);
    push16_str("");
    push64(0);
    push64(vm_total);
    push64(hdr_size + seg_cmd_size + sym_cmd_size);
    push64(file_total);
    push32(7);
    push32(7);
    push32(static_cast<std::uint32_t>(secs.size()));
    push32(0);

    for (std::size_t i = 0; i < secs.size(); ++i) {
        push16_str(secs[i].sectname);
        push16_str(secs[i].segname);
        push64(secs[i].addr);
        push64(sec_sizes[i]);
        push32(sec_offs[i]);
        push32(secs[i].align_log2);
        push32(rel_offs[i]);
        push32(static_cast<std::uint32_t>(secs[i].relocs.size()));
        push32(secs[i].flags);
        push32(0); push32(0); push32(0);
    }

    // LC_SYMTAB
    push32(2u);
    push32(sym_cmd_size);
    push32(sym_off);
    push32(static_cast<std::uint32_t>(syms.size()));
    push32(str_off);
    push32(static_cast<std::uint32_t>(strtab.size()));

    for (std::size_t i = 0; i < secs.size(); ++i) {
        if (!is_zerofill_flags(secs[i].flags)) {
            out.insert(out.end(), secs[i].bytes.begin(), secs[i].bytes.end());
        }
    }
    for (std::size_t i = 0; i < secs.size(); ++i) {
        for (const auto& r : secs[i].relocs) {
            push32(static_cast<std::uint32_t>(r.r_address));
            const std::uint32_t w =
                (r.symbolnum & 0x00FFFFFFu) |
                ((r.pcrel ? 1u : 0u) << 24) |
                ((r.length & 0x3u) << 25) |
                ((r.is_extern ? 1u : 0u) << 27) |
                ((r.type & 0xFu) << 28);
            push32(w);
        }
    }
    for (std::size_t i = 0; i < syms.size(); ++i) {
        push32(strx[i]);
        out.push_back(syms[i].n_type);
        out.push_back(syms[i].n_sect);
        out.push_back(static_cast<std::uint8_t>(syms[i].n_desc & 0xFF));
        out.push_back(static_cast<std::uint8_t>((syms[i].n_desc >> 8) & 0xFF));
        push64(syms[i].n_value);
    }
    for (char c : strtab) out.push_back(static_cast<std::uint8_t>(c));
    return out;
}

void write_le32(std::vector<std::uint8_t>& b, std::size_t off, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[off + i] = static_cast<std::uint8_t>((v >> (i * 8)) & 0xFF);
}

std::uint32_t read_le32(const std::vector<std::uint8_t>& b, std::size_t off) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(b[off + i]) << (i * 8);
    return v;
}

winios::loader::MachOMultiObjectOptions default_opts() {
    winios::loader::MachOMultiObjectOptions o{};
    o.text_base_va = 0x10000000ULL;
    o.rodata_base_va = 0x10020000ULL;
    o.data_base_va = 0x10040000ULL;
    o.stub_base_va = 0x10080000ULL;
    o.virtual_base_bias = 0x10000000ULL;
    o.require_all_relocations_resolved = true;
    return o;
}

fs::path locate_gen(const char* rel) {
    for (const fs::path& base : {fs::path("D:/WinISO26/xnu_probe_isolated/gen_build"),
                                 fs::path("../../xnu_probe_isolated/gen_build")}) {
        const fs::path full = base / rel;
        if (fs::exists(full)) return fs::weakly_canonical(full);
    }
    return {};
}

} // namespace

int main() {
    using namespace winios::loader;
    using namespace winios::cpu;

    // ------------------------------------------------------------------------
    // 1. classify_vm_prot: __AUTH_CONST (0x1), __AUTH (0x3), __TEXT_EXEC (0x5)
    //    and S_THREAD_LOCAL_ZEROFILL (0x12)
    // ------------------------------------------------------------------------
    {
        SecSpec text_exec{"__TEXT_EXEC", "__text", 0, 2, 0u, std::vector<std::uint8_t>(4, 0), 0u, {}};
        write_le32(text_exec.bytes, 0, 0xD65F03C0u); // RET (note: flags == 0, tests explicit __TEXT_EXEC)
        SecSpec auth_const{"__AUTH_CONST", "__auth_ptr", 4, 3, 0u, std::vector<std::uint8_t>(8, 0), 0u, {}};
        SecSpec auth_rw{"__AUTH", "__data", 12, 3, 0u, std::vector<std::uint8_t>(8, 0), 0u, {}};
        SecSpec tlv_zf{"__DATA", "__thread_bss", 20, 3, 0x12u, {}, 64u, {}}; // S_THREAD_LOCAL_ZEROFILL

        const auto obj = build_mh_object(
            {text_exec, auth_const, auth_rw, tlv_zf},
            {{"_entry_exec", 0x0F, 1, 0, 0},
             {"_tlv_sym", 0x0F, 4, 0, 20}});
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "Object with __AUTH_CONST, __AUTH, __TEXT_EXEC, S_THREAD_LOCAL_ZEROFILL parses");
        CHECK(parsed.sections[0].is_executable, "__TEXT_EXEC parsed as is_executable even with flags==0");
        CHECK(parsed.sections[3].is_zerofill && parsed.sections[3].size == 64u,
              "S_THREAD_LOCAL_ZEROFILL (0x12) parsed as zerofill");

        const auto link = MachOObjectIntegrator::link_objects({{"prot_tlv.o", parsed}}, default_opts());
        CHECK(link.is_success(), "Object with __AUTH_CONST/__AUTH/__TEXT_EXEC/TLV zerofill links: " + link.error_message);

        std::uint32_t prot_exec = 0, prot_auth_const = 0, prot_auth = 0, prot_tlv = 0;
        for (const auto& s : link.staged_sections) {
            CHECK((s.vm_prot & 0x6u) != 0x6u, "Strict W^X on every staged section");
            if (s.segname == "__TEXT_EXEC") prot_exec = s.vm_prot;
            if (s.segname == "__AUTH_CONST") prot_auth_const = s.vm_prot;
            if (s.segname == "__AUTH") prot_auth = s.vm_prot;
            if (s.sectname == "__thread_bss") {
                prot_tlv = s.vm_prot;
                CHECK(s.is_zerofill && s.bytes.size() == 64u, "TLV zerofill materialized as 64 zero bytes");
            }
        }
        CHECK(prot_exec == 0x5u, "__TEXT_EXEC classified as RX (0x5u)");
        CHECK(prot_auth_const == 0x1u, "__AUTH_CONST classified as RO (0x1u)");
        CHECK(prot_auth == 0x3u, "__AUTH classified as RW (0x3u)");
        CHECK(prot_tlv == 0x3u, "S_THREAD_LOCAL_ZEROFILL classified as RW (0x3u)");
    }

    // ------------------------------------------------------------------------
    // 2. Empty (start == end) section$start$/end$ & segment$start$/end$ synthesis
    //    for referenced absent sections when synthesize_section_boundary_symbols == true
    // ------------------------------------------------------------------------
    {
        SecSpec text{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(4, 0), 0u, {}};
        write_le32(text.bytes, 0, 0xD65F03C0u);
        SecSpec data{"__DATA", "__data", 4, 3, 0u, std::vector<std::uint8_t>(32, 0), 0u, {}};
        data.relocs = {
            {0,  0, false, 3, true, 0}, // section$start$__DATA$__absent
            {8,  1, false, 3, true, 0}, // section$end$__DATA$__absent
            {16, 2, false, 3, true, 0}, // segment$start$__ABSENT_SEG
            {24, 3, false, 3, true, 0}, // segment$end$__ABSENT_SEG
        };
        const auto obj = build_mh_object({text, data}, {
            {"section$start$__DATA$__absent", 0x01, 0, 0, 0},
            {"section$end$__DATA$__absent",   0x01, 0, 0, 0},
            {"segment$start$__ABSENT_SEG",    0x01, 0, 0, 0},
            {"segment$end$__ABSENT_SEG",      0x01, 0, 0, 0},
        });
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "Absent boundary symbol object parses");

        auto opts_on = default_opts();
        opts_on.synthesize_section_boundary_symbols = true;
        const auto res_on = MachOObjectIntegrator::link_objects({{"absent_bnd.o", parsed}}, opts_on);
        CHECK(res_on.is_success(), "Absent boundary symbols synthesize cleanly when enabled: " + res_on.error_message);

        std::uint64_t sec_s = 0, sec_e = 0, seg_s = 0, seg_e = 0;
        CHECK(res_on.find_symbol_va("section$start$__DATA$__absent", sec_s), "absent section$start$ found");
        CHECK(res_on.find_symbol_va("section$end$__DATA$__absent", sec_e), "absent section$end$ found");
        CHECK(sec_s != 0u && sec_s == sec_e, "absent section$start$ == section$end$");
        CHECK(res_on.find_symbol_va("segment$start$__ABSENT_SEG", seg_s), "absent segment$start$ found");
        CHECK(res_on.find_symbol_va("segment$end$__ABSENT_SEG", seg_e), "absent segment$end$ found");
        CHECK(seg_s != 0u && seg_s == seg_e, "absent segment$start$ == segment$end$");

        auto opts_off = default_opts();
        opts_off.synthesize_section_boundary_symbols = false;
        const auto res_off = MachOObjectIntegrator::link_objects({{"absent_bnd.o", parsed}}, opts_off);
        CHECK(!res_off.is_success() && res_off.status == ObjectIntegrationStatus::UnresolvedExternal,
              "Absent boundary symbols fail under strict resolution when synthesis is disabled");
    }

    // ------------------------------------------------------------------------
    // 3. r_extern == 0 PAGE21/PAGEOFF12 with target_sec_orig_addr != 0, cur_addend == 0
    // ------------------------------------------------------------------------
    {
        SecSpec text{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(12, 0), 0u, {}};
        write_le32(text.bytes, 0, 0x90000000u); // ADRP X0, sec2 (PAGE21)
        write_le32(text.bytes, 4, 0x91000000u); // ADD X0, X0, #0 (PAGEOFF12)
        write_le32(text.bytes, 8, 0xD65F03C0u); // RET
        text.relocs = {
            {0, 2u, true,  2, false, 3}, // r_extern==0 section 2 (__TEXT,__cstring), PAGE21, cur_addend==0
            {4, 2u, false, 2, false, 4}, // r_extern==0 section 2 (__TEXT,__cstring), PAGEOFF12, cur_addend==0
        };
        // Section 2 has non-zero addr = 0x240!
        SecSpec cstr{"__TEXT", "__cstring", 0x240, 2, 0u, {'o', 'k', '\0', '\0'}, 0u, {}};
        const auto obj = build_mh_object({text, cstr}, {{"_fn", 0x0F, 1, 0, 0}});
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "r_extern==0 PAGE21/PAGEOFF12 object parses");

        const auto res = MachOObjectIntegrator::link_objects({{"sec_rel_code.o", parsed}}, default_opts());
        CHECK(res.is_success(), "r_extern==0 PAGE21/PAGEOFF12 links: " + res.error_message);
        std::uint64_t cstr_va = 0;
        for (const auto& s : res.staged_sections) {
            if (s.sectname == "__cstring") cstr_va = s.va;
        }
        CHECK(cstr_va == default_opts().rodata_base_va, "__cstring placed at rodata_base_va");
        CHECK(res.relocations.size() == 2u && res.relocations[0].patched && res.relocations[1].patched,
              "Both PAGE21 and PAGEOFF12 patched");
        CHECK(res.relocations[0].target_va == cstr_va,
              "PAGE21 target_va equals cstr_va (did NOT under-shoot by sec.addr=0x240)");
        CHECK(res.relocations[1].target_va == cstr_va,
              "PAGEOFF12 target_va equals cstr_va (did NOT under-shoot by sec.addr=0x240)");
        const std::uint32_t patched_add = read_le32(res.staged_sections[0].bytes, 4);
        CHECK(((patched_add >> 10u) & 0xFFFu) == (cstr_va & 0xFFFu),
              "ADD immediate encodes exact page offset of cstr_va");
    }

    // ------------------------------------------------------------------------
    // 4. validate_binding_list / link_objects: prebound_va + stub_instructions
    //    rejection & provenance_regions recording for classify_va(prebound_va)
    // ------------------------------------------------------------------------
    {
        SecSpec text{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(8, 0), 0u, {}};
        write_le32(text.bytes, 0, 0x94000000u); // BL _ext_fn
        write_le32(text.bytes, 4, 0xD65F03C0u); // RET
        text.relocs = {{0, 0, true, 2, true, 2}};
        const auto obj = build_mh_object({text}, {{"_ext_fn", 0x01, 0, 0, 0}});
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "Prebound test object parses");

        auto bad_opts = default_opts();
        bad_opts.external_bindings = {
            {"_ext_fn", SymbolProvenanceClassification::WinIOSArchitectural,
             {0xD65F03C0u}, 0x10084000ULL, "invalid both prebound_va and stub_instructions"}
        };
        const auto bad_multi = MachOObjectIntegrator::link_objects({{"pre.o", parsed}}, bad_opts);
        CHECK(!bad_multi.is_success() && bad_multi.status == ObjectIntegrationStatus::MalformedSymbolTable,
              "link_objects rejects BoundedExternalBinding with both prebound_va!=0 and stub_instructions");

        MachOIntegrationOptions bad_single;
        bad_single.external_bindings = bad_opts.external_bindings;
        const auto bad_s = MachOObjectIntegrator::link_object(parsed, bad_single);
        CHECK(!bad_s.is_success() && bad_s.status == ObjectIntegrationStatus::MalformedSymbolTable,
              "link_object rejects BoundedExternalBinding with both prebound_va!=0 and stub_instructions");

        auto good_opts = default_opts();
        const std::uint64_t pre_va = 0x10090000ULL;
        good_opts.external_bindings = {
            {"_ext_fn", SymbolProvenanceClassification::WinIOSArchitectural,
             {}, pre_va, "prebound architectural handler"}
        };
        const auto good_multi = MachOObjectIntegrator::link_objects({{"pre.o", parsed}}, good_opts);
        CHECK(good_multi.is_success(), "Prebound-only binding links: " + good_multi.error_message);
        CHECK(good_multi.classify_va(pre_va) == SymbolProvenanceClassification::WinIOSArchitectural,
              "classify_va(prebound_va) returns WinIOSArchitectural");

        MachOIntegrationOptions good_single;
        good_single.external_bindings = {
            {"_ext_fn", SymbolProvenanceClassification::TestHarnessStub,
             {}, pre_va, "prebound test stub"}
        };
        const auto good_s = MachOObjectIntegrator::link_object(parsed, good_single);
        CHECK(good_s.is_success(), "Single-object prebound-only binding links");
        CHECK(good_s.classify_va(pre_va) == SymbolProvenanceClassification::TestHarnessStub,
              "Single-object classify_va(prebound_va) returns TestHarnessStub");
    }

    // ------------------------------------------------------------------------
    // 5. Malformed Mach-O rejection matrix
    // ------------------------------------------------------------------------
    {
        CHECK(MachOObjectIntegrator::parse_object({0x01, 0x02}).status ==
                  ObjectIntegrationStatus::TruncatedHeader,
              "Rejects truncated header");

        SecSpec t{"__TEXT", "__text", 0, 2, 0x80000400u, {0xC0, 0x03, 0x5F, 0xD6}, 0u, {}};
        auto valid = build_mh_object({t}, {{"_f", 0x0F, 1, 0, 0}});

        auto bad_magic = valid;
        write_le32(bad_magic, 0, 0xDEADBEEFu);
        CHECK(MachOObjectIntegrator::parse_object(bad_magic).status ==
                  ObjectIntegrationStatus::InvalidMagic,
              "Rejects invalid Mach-O magic");

        auto bad_cpu = valid;
        write_le32(bad_cpu, 4, 0x01000007u); // CPU_TYPE_X86_64
        CHECK(MachOObjectIntegrator::parse_object(bad_cpu).status ==
                  ObjectIntegrationStatus::UnsupportedCpuType,
              "Rejects non-ARM64 cputype");

        auto bad_type = valid;
        write_le32(bad_type, 12, 2u); // MH_EXECUTE
        CHECK(MachOObjectIntegrator::parse_object(bad_type).status ==
                  ObjectIntegrationStatus::NotObjectFile,
              "Rejects non-MH_OBJECT filetype");

        auto bad_cmds = valid;
        write_le32(bad_cmds, 20, 0x00FFFFFFu); // sizeofcmds > buffer
        CHECK(MachOObjectIntegrator::parse_object(bad_cmds).status ==
                  ObjectIntegrationStatus::CorruptedLoadCommands,
              "Rejects corrupted sizeofcmds");

        // Non-zerofill section extending past EOF
        auto bad_sec = valid;
        write_le32(bad_sec, 32 + 72 + 40, 0x100000u); // section[0].size = 1 MiB (lo)
        write_le32(bad_sec, 32 + 72 + 44, 0u);        // section[0].size = 1 MiB (hi)
        CHECK(MachOObjectIntegrator::parse_object(bad_sec).status ==
                  ObjectIntegrationStatus::InvalidSectionBounds,
              "Rejects section exceeding file bounds");

        // Scattered relocation (bit 31 set in r_address)
        SecSpec t_scat{"__TEXT", "__text", 0, 2, 0x80000400u, {0xC0, 0x03, 0x5F, 0xD6}, 0u, {}};
        t_scat.relocs = {{static_cast<std::int32_t>(0x80000000u), 0, true, 2, true, 2}};
        const auto scat_obj = build_mh_object({t_scat}, {{"_f", 0x0F, 1, 0, 0}});
        CHECK(MachOObjectIntegrator::parse_object(scat_obj).status ==
                  ObjectIntegrationStatus::UnsupportedRelocationType,
              "Rejects scattered relocations");
    }

    // ------------------------------------------------------------------------
    // 6. Expanded 15-object genuine XNU closure with W^X & provenance verification
    // ------------------------------------------------------------------------
    {
        const std::vector<std::pair<const char*, fs::path>> objs = {
            {"cswitch.o", locate_gen("RELEASE_ARM64_OUT/cswitch.o")},
            {"pcb.o", locate_gen("C282_XNU_DEPS/pcb.o")},
            {"cpu_common.o", locate_gen("C282_XNU_DEPS/cpu_common.o")},
            {"cpu.o", locate_gen("C282_XNU_DEPS/cpu.o")},
            {"machine_routines_common.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_arm_machine_routines_common.o")},
            {"machine_routines_VMAPPLE.o", locate_gen("C283_MIG_AND_DEPS/probes/osfmk_arm64_machine_routines_VMAPPLE.o")},
            {"ast.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_ast.o")},
            {"stack.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_stack.o")},
            {"thread_act.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_thread_act.o")},
            {"sched_prim.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sched_prim.o")},
            {"lock_ticket.o", locate_gen("C283_MIG_AND_DEPS/probes/osfmk_kern_lock_ticket.o")},
            {"lock_ptr.o", locate_gen("C283_MIG_AND_DEPS/probes/osfmk_kern_lock_ptr.o")},
            {"sched_dualq.o", locate_gen("C283_MIG_AND_DEPS/probes/osfmk_kern_sched_dualq.o")},
            {"priority.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_priority.o")},
            {"turnstile.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_turnstile.o")},
        };

        std::vector<MachOObjectInput> inputs;
        for (const auto& [label, p] : objs) {
            CHECK(!p.empty(), std::string("XNU closure object exists: ") + label);
            const auto parsed = MachOObjectIntegrator::parse_object_file(p.string());
            CHECK(parsed.is_success(), std::string("XNU closure object parses: ") + label + " (" + parsed.error_message + ")");
            inputs.push_back({label, parsed});
        }

        PacKeyRing keys{};
        keys.apia = {0x1122334455667788ULL, 0x99AABBCCDDEEFF00ULL};
        keys.apib = {0x1020304050607080ULL, 0x90A0B0C0D0E0F000ULL};
        keys.apda = {0xCAFEBABECAFED00DULL, 0xDEADBEEFDEADC0DEULL};
        keys.apdb = {0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL};

        MachOMultiObjectOptions opts;
        opts.text_base_va = 0x10000000ULL;
        opts.rodata_base_va = 0x10100000ULL;
        opts.data_base_va = 0x10200000ULL;
        opts.stub_base_va = 0x10400000ULL;
        opts.virtual_base_bias = 0x10000000ULL;
        opts.require_all_relocations_resolved = false;
        opts.enable_authenticated_pointer_signing = true;
        opts.authenticated_pointer_keys = keys;
        opts.external_bindings = {
            {"_get_preemption_level", SymbolProvenanceClassification::WinIOSArchitectural,
             {0xD538D080u, 0xB941C000u, 0xD65F03C0u}, 0ULL, "preemption_count accessor"}
        };

        const auto link = MachOObjectIntegrator::link_objects(inputs, opts);
        CHECK(link.is_success(), "15-object genuine XNU closure links: " + link.error_message);
        CHECK(!link.staged_sections.empty(), "15-object closure produced staged sections");
        CHECK(!link.provenance_regions.empty(), "15-object closure produced provenance regions");

        for (const auto& s : link.staged_sections) {
            CHECK((s.vm_prot & 0x6u) != 0x6u, "W^X invariant on staged section: " + s.segname + "," + s.sectname);
        }
        for (const auto& r : link.provenance_regions) {
            CHECK((r.vm_prot & 0x6u) != 0x6u, "W^X invariant on provenance region: " + r.label);
        }

        for (const auto* sym : {
                 "_Switch_context", "_Call_continuation", "_machine_switch_context",
                 "_machine_stack_handoff", "_call_continuation", "_ml_set_interrupts_enabled",
                 "_current_thread", "_thread_terminate", "_thread_block_reason",
                 "_thread_run", "_thread_dispatch", "_thread_continue",
                 "_ast_taken_kernel", "_stack_handoff",
                 "_lck_ticket_init", "_hw_lck_ptr_init",
                 "_turnstile_alloc", "_sched_dualq_init"}) {
            std::uint64_t va = 0;
            CHECK(link.find_symbol_va(sym, va) &&
                      link.classify_va(va) == SymbolProvenanceClassification::GenuineUpstream,
                  std::string("Symbol GenuineUpstream in 15-object closure: ") + sym);
        }

        std::uint64_t arch_va = 0;
        CHECK(link.find_symbol_va("_get_preemption_level", arch_va) &&
                  link.classify_va(arch_va) == SymbolProvenanceClassification::WinIOSArchitectural,
              "_get_preemption_level classified WinIOSArchitectural in 15-object closure");
    }

    std::cout << "Stage 285 Mach-O Linker Security Audit: " << g_checks << " checks passed.\n";
    return 0;
}
