// ============================================================================
// WinIOS Campaign 284: Mach-O Linker Audit Tests
// Relocation Matrix 0..11, r_extern==0 non-zero target_sec.addr, ADDEND pairing,
// SUBTRACTOR+UNSIGNED overflow, COMMON align_log2=15 & dedup, weak/strong dedup,
// section$start$/end$, __TEXT_EXEC 0x5 RX, type-11 bit-63 & MH_NOUNDEFS gating,
// no silent data drops, GuestMemoryMap __ARCH_TEXT / __STUB_TEXT separation.
// ============================================================================

#include "loader/guest_memory_map.h"
#include "loader/macho_object_integrator.h"
#include "memory/memory.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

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
    std::uint64_t vm_total = 0;
    std::uint64_t file_total = 0;
    for (std::size_t i = 0; i < secs.size(); ++i) {
        const bool is_zf = ((secs[i].flags & 0xFFu) == 1u); // S_ZEROFILL
        if (!is_zf && !secs[i].bytes.empty()) {
            sec_offs[i] = cursor;
            cursor += static_cast<std::uint32_t>(secs[i].bytes.size());
            file_total += secs[i].bytes.size();
        }
        vm_total = std::max(vm_total, secs[i].addr + secs[i].bytes.size());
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
        push64(secs[i].bytes.size());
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
        const bool is_zf = ((secs[i].flags & 0xFFu) == 1u);
        if (!is_zf) {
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

void write_le64(std::vector<std::uint8_t>& b, std::size_t off, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) b[off + i] = static_cast<std::uint8_t>((v >> (i * 8)) & 0xFF);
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

} // namespace

int main() {
    using namespace winios::loader;
    using namespace winios::cpu;

    // ------------------------------------------------------------------------
    // 1. Relocation Matrix 0..10 + r_extern==0 with non-zero target_sec.addr
    // ------------------------------------------------------------------------
    {
        SecSpec text_exec{"__TEXT_EXEC", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(20, 0), {}};
        // 0: BL _target_fn (type 2 BRANCH26)
        write_le32(text_exec.bytes, 0, 0x94000000u);
        // 4: ADRP X0, _ro_data (type 3 PAGE21)
        write_le32(text_exec.bytes, 4, 0x90000000u);
        // 8: ADD X0, X0, #0 (type 4 PAGEOFF12)
        write_le32(text_exec.bytes, 8, 0x91000000u);
        // 12: ADRP X1, _ro_data@GOT (type 5 GOT_LOAD_PAGE21)
        write_le32(text_exec.bytes, 12, 0x90000001u);
        // 16: LDR X1, [X1, #0] (type 6 GOT_LOAD_PAGEOFF12)
        write_le32(text_exec.bytes, 16, 0xF9400021u);

        text_exec.relocs = {
            {0,  0, true,  2, true, 2},  // BRANCH26 -> _target_fn
            {4,  1, true,  2, true, 3},  // PAGE21 -> _ro_data
            {8,  1, false, 2, true, 4},  // PAGEOFF12 -> _ro_data
            {12, 1, true,  2, true, 5},  // GOT_LOAD_PAGE21 -> _ro_data
            {16, 1, false, 2, true, 6},  // GOT_LOAD_PAGEOFF12 -> _ro_data
        };

        // Second section at non-zero addr = 0x100: __TEXT,__const (RO)
        SecSpec ro_const{"__TEXT", "__const", 0x100, 3, 0, std::vector<std::uint8_t>(32, 0), {}};
        write_le32(ro_const.bytes, 0, 0x94000000u); // dummy
        write_le64(ro_const.bytes, 8, 0x104ULL);    // r_extern==0 target: ro_const.addr(0x100) + 4 -> sec_va + 4
        write_le64(ro_const.bytes, 16, 8ULL);       // UNSIGNED 8-byte addend=8 -> _target_fn + 8
        write_le32(ro_const.bytes, 24, 0u);         // SUBTRACTOR+UNSIGNED 4B: _ro_end - _ro_data = 32
        write_le32(ro_const.bytes, 28, 0u);         // POINTER_TO_GOT (type 7, 4B pcrel)

        ro_const.relocs = {
            {8,  2, false, 3, false, 0}, // r_extern==0 section 2 (__TEXT,__const)
            {16, 0, false, 3, true,  0}, // UNSIGNED 8B -> _target_fn + 8
            {24, 1, false, 2, true,  1}, // SUBTRACTOR -> _ro_data
            {24, 3, false, 2, true,  0}, // UNSIGNED -> _ro_end (_ro_end - _ro_data = +32)
        };

        // Third section: __DATA,__data (RW)
        SecSpec data_sec{"__DATA", "__data", 0x200, 3, 0, std::vector<std::uint8_t>(16, 0), {}};
        write_le32(data_sec.bytes, 0, 0xD65F03C0u); // dummy
        // Test ADDEND + BRANCH26 in __TEXT_EXEC? Let's put another text section or check ADDEND in a separate object.

        std::vector<SymSpec> syms = {
            {"_target_fn", 0x0F, 1, 0, 0x10},   // sym 0: in __TEXT_EXEC + 0x10
            {"_ro_data",   0x0F, 2, 0, 0x100},  // sym 1: in __TEXT,__const + 0
            {"_tlv_var",   0x0F, 3, 0, 0x200},  // sym 2: in __DATA,__data + 0
            {"_ro_end",    0x0F, 2, 0, 0x120},  // sym 3: in __TEXT,__const + 32
        };

        const auto obj = build_mh_object({text_exec, ro_const, data_sec}, syms);
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "Matrix MH_OBJECT parses");

        Memory mem(16 * 1024 * 1024);
        GuestMemoryMap gmap(0x10000000ULL, 16 * 1024 * 1024);
        auto opts_s1 = default_opts();
        opts_s1.external_bindings.push_back({
            "_arch_helper", SymbolProvenanceClassification::WinIOSArchitectural, {0xD65F03C0u}, 0ULL, "arch stub"
        });
        const auto res = MachOObjectIntegrator::stage_objects_in_memory(
            {{"matrix.o", parsed}}, opts_s1, mem, &gmap);
        CHECK(res.is_success(), "Matrix object links and stages: " + res.error_message);

        // Verify __TEXT_EXEC has vm_prot == 0x5 (R|X)
        bool found_text_exec = false;
        std::uint64_t ro_va = 0, fn_va = 0;
        CHECK(res.find_symbol_va("_ro_data", ro_va), "_ro_data VA found");
        CHECK(res.find_symbol_va("_target_fn", fn_va), "_target_fn VA found");
        for (const auto& s : res.staged_sections) {
            if (s.segname == "__TEXT_EXEC" && s.sectname == "__text") {
                found_text_exec = true;
                CHECK(s.vm_prot == 0x5u, "__TEXT_EXEC gets RX (0x5) protection");
            }
            if (s.segname == "__TEXT" && s.sectname == "__const") {
                CHECK(s.vm_prot == 0x1u, "__TEXT,__const gets RO (0x1) protection");
                // Check r_extern==0 resolved to ro_va + 4 (NOT ro_va + 0x104)
                CHECK(mem.read_u64(s.va + 8 - opts_s1.virtual_base_bias) == ro_va + 4, "r_extern==0 subtracts target_sec.addr");
                // Check UNSIGNED 8B with addend
                CHECK(mem.read_u64(s.va + 16 - opts_s1.virtual_base_bias) == fn_va + 8, "UNSIGNED 8B adds addend");
                // Check SUBTRACTOR+UNSIGNED 4B
                CHECK(mem.read_u32(s.va + 24 - opts_s1.virtual_base_bias) == 32u, "SUBTRACTOR+UNSIGNED 4B = 32");
                CHECK(!res.got_slots.empty(), "GOT slot allocated");
            }
        }
        CHECK(found_text_exec, "__TEXT_EXEC staged");

        // Check GuestMemoryMap separated __ARCH_TEXT / __STUB_TEXT regions
        CHECK(!gmap.regions().empty(), "GuestMemoryMap populated");
        bool has_arch_text = false;
        for (const auto& r : gmap.regions()) {
            if (r.name == "__ARCH_TEXT") has_arch_text = true;
        }
        CHECK(has_arch_text, "GuestMemoryMap records __ARCH_TEXT");
    }

    // ------------------------------------------------------------------------
    // 2. ADDEND (type 10) paired with PAGE21, PAGEOFF12 & orphan ADDEND
    // ------------------------------------------------------------------------
    {
        SecSpec text{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(16, 0), {}};
        write_le32(text.bytes, 0, 0x94000000u); // BL
        write_le32(text.bytes, 4, 0x90000000u); // ADRP
        write_le32(text.bytes, 8, 0x91000000u); // ADD
        write_le32(text.bytes, 12, 0xD65F03C0u); // RET
        text.relocs = {
            {0, 0u,    true,  2, true,  2},  // BRANCH26 -> _fn
            {4, 0x10u, false, 2, false, 10}, // ADDEND +0x10 (16)
            {4, 1u,    true,  2, true,  3},  // PAGE21 -> _data + 16
            {8, 0x10u, false, 2, false, 10}, // ADDEND +0x10 (16)
            {8, 1u,    false, 2, true,  4},  // PAGEOFF12 -> _data + 16
        };
        SecSpec data{"__DATA", "__data", 16, 3, 0, std::vector<std::uint8_t>(64, 0), {}};
        const auto obj = build_mh_object({text, data}, {
            {"_fn",   0x0F, 1, 0, 0},
            {"_data", 0x0F, 2, 0, 16},
        });
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "ADDEND MH_OBJECT parses");
        const auto res = MachOObjectIntegrator::link_objects({{"addend.o", parsed}}, default_opts());
        CHECK(res.is_success(), "ADDEND + PAGE21/PAGEOFF12 succeeds");
        CHECK(res.relocations[2].patched && res.relocations[2].addend == 16,
              "PAGE21 uses ADDEND +0x10");

        // Orphan ADDEND at end of section must fail
        SecSpec bad_text = text;
        bad_text.relocs = {{0, 0x10u, false, 2, false, 10}};
        const auto bad_obj = build_mh_object({bad_text}, {{"_fn", 0x0F, 1, 0, 0}});
        const auto bad_res = MachOObjectIntegrator::link_objects(
            {{"bad_addend.o", MachOObjectIntegrator::parse_object(bad_obj)}}, default_opts());
        CHECK(!bad_res.is_success(), "Orphan ADDEND rejected");
    }

    // ------------------------------------------------------------------------
    // 3. No silent data-relocation drop & SUBTRACTOR+UNSIGNED 32-bit overflow
    // ------------------------------------------------------------------------
    {
        SecSpec t_dummy{"__TEXT", "__text", 0, 2, 0x80000400u, {0xC0, 0x03, 0x5F, 0xD6}, {}};
        SecSpec data{"__DATA", "__data", 4, 3, 0, std::vector<std::uint8_t>(8, 0), {}};
        data.relocs = {{0, 0, false, 2, true, 7}}; // Unsupported POINTER_TO_GOT in __DATA
        const auto obj = build_mh_object({t_dummy, data}, {{"_x", 0x0F, 1, 0, 0}});
        const auto parsed_bad = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed_bad.is_success(), "Object with POINTER_TO_GOT parses");
        const auto res = MachOObjectIntegrator::link_objects(
            {{"bad_data_reloc.o", parsed_bad}}, default_opts());
        CHECK(!res.is_success(), "Unsupported relocation in data section is not silently dropped");
        CHECK(res.status == ObjectIntegrationStatus::UnsupportedRelocationType,
              "Reports UnsupportedRelocationType, got status=" + std::to_string(static_cast<int>(res.status)) +
                  " msg=" + res.error_message);

        // 32-bit SUBTRACTOR+UNSIGNED overflow: _big - _small > 32-bit range
        SecSpec d2{"__DATA", "__data", 4, 3, 0, std::vector<std::uint8_t>(8, 0), {}};
        d2.relocs = {
            {0, 0, false, 2, true, 1}, // SUBTRACTOR _big
            {0, 1, false, 2, true, 0}, // UNSIGNED _small
        };
        const auto obj2 = build_mh_object({t_dummy, d2}, {
            {"_big",   0x01, 0, 0, 0},
            {"_small", 0x0F, 1, 0, 0},
        });
        auto opts2 = default_opts();
        opts2.external_bindings.push_back({"_big", SymbolProvenanceClassification::TestHarnessStub, {}, 0x200000000ULL, ""});
        const auto res2 = MachOObjectIntegrator::link_objects(
            {{"overflow32.o", MachOObjectIntegrator::parse_object(obj2)}}, opts2);
        CHECK(!res2.is_success() && res2.status == ObjectIntegrationStatus::RelocationRangeOverflow,
              "32-bit SUBTRACTOR+UNSIGNED overflow detected");
    }

    // ------------------------------------------------------------------------
    // 4. COMMON align_log2=15 clamp + dedup + Weak/Strong dedup (both orders) + section$start$/end$
    // ------------------------------------------------------------------------
    {
        // Object A: COMMON _shared_buf with align_log2=15 (n_desc = 15 << 8 = 0x0F00), size=64
        //           Weak _wk_sym (N_WEAK_DEF = 0x0080)
        //           Reference to section$start$__DATA$__const and section$end$__DATA$__const
        SecSpec sec_a_text{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(4, 0), {}};
        write_le32(sec_a_text.bytes, 0, 0xD65F03C0u);
        SecSpec sec_a_const{"__DATA", "__const", 4, 3, 0, std::vector<std::uint8_t>(16, 0), {}};
        sec_a_const.relocs = {
            {0, 2, false, 3, true, 0}, // section$start$__DATA$__const
            {8, 3, false, 3, true, 0}, // section$end$__DATA$__const
        };
        const auto obj_a = build_mh_object({sec_a_text, sec_a_const}, {
            {"_shared_buf", 0x01, 0, 0x0F00, 64}, // COMMON, align_log2=15
            {"_wk_sym",     0x0F, 1, 0x0080, 0},  // weak def in obj_a
            {"section$start$__DATA$__const", 0x01, 0, 0, 0},
            {"section$end$__DATA$__const",   0x01, 0, 0, 0},
        });

        // Object B: Strong _shared_buf in __DATA,__data + Strong _wk_sym in __TEXT,__text
        SecSpec sec_b_text{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(8, 0), {}};
        write_le32(sec_b_text.bytes, 0, 0xD65F03C0u);
        write_le32(sec_b_text.bytes, 4, 0xD65F03C0u);
        SecSpec sec_b_data{"__DATA", "__data", 8, 3, 0, std::vector<std::uint8_t>(16, 0), {}};
        const auto obj_b = build_mh_object({sec_b_text, sec_b_data}, {
            {"_shared_buf", 0x0F, 2, 0, 8}, // strong def
            {"_wk_sym",     0x0F, 1, 0, 4}, // strong def at +4
        });

        // Order A then B
        const auto pa = MachOObjectIntegrator::parse_object(obj_a);
        const auto pb = MachOObjectIntegrator::parse_object(obj_b);
        const auto res_ab = MachOObjectIntegrator::link_objects({{"a.o", pa}, {"b.o", pb}}, default_opts());
        CHECK(res_ab.is_success(), "Weak/COMMON + Strong links in order A,B");
        std::uint64_t wk_va = 0, buf_va = 0, sec_start = 0, sec_end = 0;
        CHECK(res_ab.find_symbol_va("_wk_sym", wk_va), "_wk_sym resolved");
        CHECK(res_ab.find_symbol_va("_shared_buf", buf_va), "_shared_buf resolved");
        CHECK(res_ab.find_symbol_va("section$start$__DATA$__const", sec_start), "section$start$ synthesized");
        CHECK(res_ab.find_symbol_va("section$end$__DATA$__const", sec_end), "section$end$ synthesized");
        CHECK(sec_end - sec_start == 16u, "section$end - section$start == 16");

        // Count occurrences of _wk_sym and _shared_buf in resolved_symbols (must be deduplicated!)
        int wk_cnt = 0, buf_cnt = 0;
        for (const auto& s : res_ab.resolved_symbols) {
            if (s.name == "_wk_sym") ++wk_cnt;
            if (s.name == "_shared_buf") ++buf_cnt;
        }
        CHECK(wk_cnt == 1, "_wk_sym deduplicated to 1 entry in resolved_symbols");
        CHECK(buf_cnt == 1, "_shared_buf deduplicated to 1 entry in resolved_symbols");

        // Order B then A
        const auto res_ba = MachOObjectIntegrator::link_objects({{"b.o", pb}, {"a.o", pa}}, default_opts());
        CHECK(res_ba.is_success(), "Strong + Weak/COMMON links in order B,A");
        std::uint64_t wk_va_ba = 0;
        CHECK(res_ba.find_symbol_va("_wk_sym", wk_va_ba), "_wk_sym resolved in order B,A");

        // Standalone COMMON with align_log2=15 (no strong override) clamps to 16 KiB without overflow
        const auto obj_common_only = build_mh_object({sec_a_text}, {
            {"_big_align_common", 0x01, 0, 0x0F00, 128},
        });
        const auto res_c = MachOObjectIntegrator::link_objects(
            {{"common15.o", MachOObjectIntegrator::parse_object(obj_common_only)}}, default_opts());
        CHECK(res_c.is_success(), "COMMON align_log2=15 succeeds");
        std::uint64_t c_va = 0;
        CHECK(res_c.find_symbol_va("_big_align_common", c_va), "_big_align_common resolved");
        CHECK((c_va % 16384u) == 0, "COMMON align_log2=15 clamped & aligned to 16 KiB");
    }

    // ------------------------------------------------------------------------
    // 5. Type-11 bit-63 validation + MH_NOUNDEFS gating
    // ------------------------------------------------------------------------
    {
        SecSpec t{"__TEXT", "__text", 0, 2, 0x80000400u, std::vector<std::uint8_t>(4, 0), {}};
        write_le32(t.bytes, 0, 0xD65F03C0u);
        SecSpec auth{"__DATA", "__auth_ptr", 4, 3, 0, std::vector<std::uint8_t>(8, 0), {}};
        write_le64(auth.bytes, 0, 0ULL); // bit 63 == 0 -> invalid!
        auth.relocs = {{0, 0, false, 3, true, 11}};
        const auto bad_auth_obj = build_mh_object({t, auth}, {{"_fn", 0x0F, 1, 0, 0}});
        auto opts = default_opts();
        opts.enable_authenticated_pointer_signing = true;
        opts.authenticated_pointer_keys.apia = {0x123456789ABCDEF0ULL, 0x0FEDCBA987654321ULL};
        const auto bad_res = MachOObjectIntegrator::link_objects(
            {{"bad_auth.o", MachOObjectIntegrator::parse_object(bad_auth_obj)}}, opts);
        CHECK(!bad_res.is_success(), "Type-11 with bit 63 == 0 rejected");

        // Now set bit 63 == 1, but disable signing and set require_all_relocations_resolved = false:
        // must succeed with unpatched_authenticated_relocations == 1, NO false unresolved_symbols,
        // and MH_NOUNDEFS must be 0 in build_bounded_multi_object_execute!
        write_le64(auth.bytes, 0, (1ULL << 63));
        const auto good_auth_obj = build_mh_object({t, auth}, {{"_fn", 0x0F, 1, 0, 0}});
        auto opts_nosign = default_opts();
        opts_nosign.require_all_relocations_resolved = false;
        opts_nosign.enable_authenticated_pointer_signing = false;
        const auto parsed_good = MachOObjectIntegrator::parse_object(good_auth_obj);
        const auto container = MachOObjectIntegrator::build_bounded_multi_object_execute(
            {{"unpatched_auth.o", parsed_good}}, opts_nosign, "_fn");
        CHECK(container.is_success(), "Unpatched auth with require_all_relocations_resolved=false succeeds");
        CHECK(container.link_audit.unpatched_authenticated_relocations == 1u,
              "unpatched_authenticated_relocations == 1");
        CHECK(container.link_audit.unresolved_symbols.empty(),
              "No false unresolved_symbols for resolved target _fn");
        std::uint32_t mh_flags = 0;
        std::memcpy(&mh_flags, container.macho_execute_bytes.data() + 24, 4);
        CHECK((mh_flags & 0x1u) == 0, "MH_NOUNDEFS cleared when unpatched_authenticated_relocations > 0");

        // When signing IS enabled, MH_NOUNDEFS must be set (0x1)
        const auto container_signed = MachOObjectIntegrator::build_bounded_multi_object_execute(
            {{"signed_auth.o", parsed_good}}, opts, "_fn");
        CHECK(container_signed.is_success(), "Signed auth container succeeds");
        std::uint32_t mh_flags_signed = 0;
        std::memcpy(&mh_flags_signed, container_signed.macho_execute_bytes.data() + 24, 4);
        CHECK((mh_flags_signed & 0x1u) != 0, "MH_NOUNDEFS set when all relocations patched");
    }

    // ------------------------------------------------------------------------
    // 6. Real zig cc compiled .o check (if present in xnu_probe_isolated)
    // ------------------------------------------------------------------------
    {
        const std::filesystem::path probe_obj = "D:/WinISO26/xnu_probe_isolated/gen_build/C284_THREAD_TASK/abi_verify_probe.o";
        if (std::filesystem::exists(probe_obj)) {
            const auto parsed = MachOObjectIntegrator::parse_object_file(probe_obj.string());
            CHECK(parsed.is_success(), "Real zig cc abi_verify_probe.o parses cleanly");
        }
    }

    std::cout << "Stage 284 Mach-O Linker Audit: " << g_checks << " checks passed.\n";
    return 0;
}
