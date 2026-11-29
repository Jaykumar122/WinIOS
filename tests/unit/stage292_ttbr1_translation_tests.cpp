#include <cstdint>
#include <iostream>
#include <vector>

#include "cpu/cpu.h"
#include "cpu/mmu.h"
#include "memory/memory.h"

namespace {

using namespace winios::cpu;
using namespace mmu;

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

// 16 KiB descriptor helpers
constexpr std::uint64_t kDescTable = 0x3ULL;
constexpr std::uint64_t kDescBlock = 0x1ULL;
constexpr std::uint64_t kDescPage  = 0x3ULL;
constexpr std::uint64_t kAttrAF    = (1ULL << 10u);
constexpr std::uint64_t kAttrSH_IS = (3ULL << 8u);
constexpr std::uint64_t kAttrAP_RW_EL1 = (0ULL << 6u);
constexpr std::uint64_t kAttrAP_RO_EL1 = (2ULL << 6u);
constexpr std::uint64_t kAttrAP_RW_EL0 = (1ULL << 6u);
constexpr std::uint64_t kAttrPXN   = (1ULL << 53u);
constexpr std::uint64_t kAttrUXN   = (1ULL << 54u);
constexpr std::uint64_t kAttrNG    = (1ULL << 11u);

// Table descriptor hierarchical attributes
constexpr std::uint64_t kTablePXN  = (1ULL << 59u);
constexpr std::uint64_t kTableUXN  = (1ULL << 60u);
constexpr std::uint64_t kTableAP_USER_NA = (2ULL << 61u); // APTable[1] = 1 -> no EL0
constexpr std::uint64_t kTableAP_RO      = (1ULL << 61u); // APTable[0] = 1 -> RO

constexpr std::uint64_t kTcrTg1_16KB   = (1ULL << 30u);
constexpr std::uint64_t kTcrTg0_16KB   = (2ULL << 14u);
constexpr std::uint64_t kTcrIps40Bit    = (2ULL << 32u);
constexpr std::uint64_t kTcrIps32Bit    = (0ULL << 32u);
constexpr std::uint64_t kTcrAs16Bit     = (1ULL << 36u);
constexpr std::uint64_t kTcrTbi1        = (1ULL << 38u);
constexpr std::uint64_t kTcrTbid1       = (1ULL << 52u);
constexpr std::uint64_t kTcrA1_TTBR1    = (1ULL << 22u);

void test_48bit_ttbr1_l0_l1_l2_l3_walk_and_cpu_access() {
    Memory mem(0x01000000ULL); // 16 MiB
    CPU cpu;
    auto& m = cpu.get_mmu();

    // 48-bit TTBR1: T1SZ=16, TG1=16KB, IPS=40-bit, AS=16-bit, A1=TTBR1
    const std::uint64_t tcr = kTcrTg1_16KB | (16ULL << 16u) | kTcrTg0_16KB | 16ULL |
                              kTcrIps40Bit | kTcrAs16Bit | kTcrA1_TTBR1;
    m.set_mair_el1(0x00000000000000FFULL); // Attr0 = Normal WB
    m.set_tcr_el1(tcr);

    // L0 table at 0x00100000 (64B aligned, 16KB page also fine), L1 at 0x00104000, L2 at 0x00108000, L3 at 0x0010C000
    constexpr std::uint64_t kL0 = 0x00100000ULL;
    constexpr std::uint64_t kL1 = 0x00104000ULL;
    constexpr std::uint64_t kL2 = 0x00108000ULL;
    constexpr std::uint64_t kL3 = 0x0010C000ULL;
    constexpr std::uint64_t kDataPa = 0x00200000ULL;
    constexpr std::uint64_t kCodePa = 0x00204000ULL;

    // High 48-bit kernel VA: 0xFFFF8000_02004000ULL -> L0=1, L1=0, L2=1, L3=1
    constexpr std::uint64_t kHighDataVa = 0xFFFF800002004010ULL;
    constexpr std::uint64_t kHighCodeVa = 0xFFFF800002008000ULL; // L0=1, L1=0, L2=1, L3=2

    mem.write_u64(kL0 + 1u * 8u, kL1 | kDescTable);
    mem.write_u64(kL1 + 0u * 8u, kL2 | kDescTable);
    mem.write_u64(kL2 + 1u * 8u, kL3 | kDescTable);
    mem.write_u64(kL3 + 1u * 8u, kDataPa | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1 | kAttrPXN | kAttrUXN);
    mem.write_u64(kL3 + 2u * 8u, kCodePa | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RO_EL1 | kAttrUXN);

    // Write guest data and guest code (MOVZ X0, #0x42; RET)
    mem.write_u64(kDataPa + 0x10ULL, 0xCAFEBABE12345678ULL);
    mem.write_u32(kCodePa + 0x00ULL, 0xD2800840u); // MOVZ X0, #0x42
    mem.write_u32(kCodePa + 0x04ULL, 0xD65F03C0u); // RET

    cpu.set_architectural_exceptions(true);
    cpu.set_ttbr1_el1((0x0123ULL << 48u) | kL0);
    cpu.set_ttbr0_el1(0x00110000ULL);
    cpu.set_sctlr_el1(cpu.get_sctlr_el1() | 1ULL);

    TranslationFault fault{};
    auto pa = m.translate(mem, kHighDataVa, AccessKind::Read, 1u, &fault);
    check(pa.has_value() && pa.value() == (kDataPa + 0x10ULL), "48-bit TTBR1 L0->L1->L2->L3 walk resolves PA");

    // Actual guest CPU load/store through 48-bit TTBR1 mapping
    // LDR X1, [X2]; ADD X1, X1, #1; STR X1, [X2]
    constexpr std::uint64_t kRetVa = 0xFFFF800002008020ULL;
    mem.write_u32(kCodePa + 0x08ULL, 0xF9400041u); // LDR X1, [X2]
    mem.write_u32(kCodePa + 0x0CULL, 0x91000421u); // ADD X1, X1, #1
    mem.write_u32(kCodePa + 0x10ULL, 0xF9000041u); // STR X1, [X2]
    mem.write_u32(kCodePa + 0x14ULL, 0xD65F03C0u); // RET

    cpu.write_register(2u, kHighDataVa);
    cpu.write_register(30u, kRetVa);
    cpu.set_program_counter(kHighCodeVa + 0x08ULL);
    for (int i = 0; i < 4; ++i) {
        cpu.step(mem);
    }
    check(cpu.read_register(1u) == 0xCAFEBABE12345679ULL, "CPU LDR/ADD/STR via 48-bit TTBR1 succeeds");
    check(mem.read_u64(kDataPa + 0x10ULL) == 0xCAFEBABE12345679ULL, "Physical memory updated through 48-bit TTBR1");
    check(cpu.get_program_counter() == kRetVa, "CPU RET via 48-bit TTBR1 succeeds");

    // Non-canonical 48-bit TTBR1 VA (bit 48 == 0 while bit 63 == 1) -> AddressSize fault at level 0
    TranslationFault bad_canon{};
    auto bad_res = m.translate(mem, 0xFFFE000002004000ULL, AccessKind::Read, 1u, &bad_canon);
    check(!bad_res.has_value() && bad_canon.type == MmuFaultType::AddressSize && bad_canon.level == 0u,
          "Non-canonical 48-bit TTBR1 VA raises AddressSize fault at level 0");

    // Unmapped L0[0] canonical 48-bit TTBR1 VA -> Translation fault at level 0
    TranslationFault unmapped_l0{};
    auto l0_res = m.translate(mem, 0xFFFF000002004000ULL, AccessKind::Read, 1u, &unmapped_l0);
    check(!l0_res.has_value() && unmapped_l0.type == MmuFaultType::Translation && unmapped_l0.level == 0u,
          "Unmapped L0[0] 48-bit TTBR1 VA raises Translation fault at level 0");
}

void test_t1sz_47bit_39bit_and_0_consistency() {
    Memory mem(0x01000000ULL);
    MMU m;
    m.set_mair_el1(0x00000000000000FFULL);

    // 47-bit (T1SZ=17): L1 -> L2 -> L3
    m.set_tcr_el1(kTcrTg1_16KB | (17ULL << 16u) | kTcrIps40Bit);
    constexpr std::uint64_t kL1 = 0x00100000ULL;
    constexpr std::uint64_t kL2 = 0x00104000ULL;
    constexpr std::uint64_t kL3 = 0x00108000ULL;
    constexpr std::uint64_t kPa = 0x00200000ULL;
    // 0xFFFFC000_00004000 -> L1=0x400 (1024), L2=0, L3=1
    mem.write_u64(kL1 + 1024u * 8u, kL2 | kDescTable);
    mem.write_u64(kL2 + 0u * 8u, kL3 | kDescTable);
    mem.write_u64(kL3 + 1u * 8u, kPa | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1);
    m.set_ttbr1_el1(kL1);
    m.set_sctlr_el1(m.get_sctlr_el1() | 1ULL);

    TranslationFault f{};
    auto r47 = m.translate(mem, 0xFFFFC00000004020ULL, AccessKind::Read, 1u, &f);
    check(r47.has_value() && r47.value() == (kPa + 0x20ULL), "47-bit TTBR1 (T1SZ=17) L1->L2->L3 succeeds");

    // 39-bit (T1SZ=25): L1 -> L2 -> L3 (L1 masked to 3 bits)
    m.set_tcr_el1(kTcrTg1_16KB | (25ULL << 16u) | kTcrIps40Bit);
    // 0xFFFFFF80_00004020 -> L1=0, L2=0, L3=1
    mem.write_u64(kL1 + 0u * 8u, kL2 | kDescTable);
    auto r39 = m.translate(mem, 0xFFFFFF8000004020ULL, AccessKind::Read, 1u, &f);
    check(r39.has_value() && r39.value() == (kPa + 0x20ULL), "39-bit TTBR1 (T1SZ=25) L1->L2->L3 succeeds");

    // T1SZ=0 consistency (both canonical check and walk treat 0 as 48-bit)
    m.set_tcr_el1(kTcrTg1_16KB | (0ULL << 16u) | kTcrIps40Bit);
    constexpr std::uint64_t kL0_0 = 0x0010C000ULL;
    mem.write_u64(kL0_0 + 1u * 8u, kL1 | kDescTable);
    m.set_ttbr1_el1(kL0_0);
    auto r0 = m.translate(mem, 0xFFFF800000004020ULL, AccessKind::Read, 1u, &f);
    check(r0.has_value() && r0.value() == (kPa + 0x20ULL), "T1SZ=0 treats TTBR1 as 48-bit consistently");
}

void test_hierarchical_table_attrs_and_blocks() {
    Memory mem(0x01000000ULL);
    MMU m;
    m.set_mair_el1(0x00000000000000FFULL);
    m.set_tcr_el1(kTcrTg1_16KB | (25ULL << 16u) | kTcrIps40Bit);

    constexpr std::uint64_t kL1 = 0x00100000ULL;
    constexpr std::uint64_t kL2 = 0x00104000ULL;
    constexpr std::uint64_t kL3 = 0x00108000ULL;
    constexpr std::uint64_t kPa = 0x00200000ULL;

    // L1[0] -> L2 with PXNTable and APTable_USER_NA
    mem.write_u64(kL1 + 0u * 8u, kL2 | kDescTable | kTablePXN | kTableAP_USER_NA);
    // L2[0] -> L3 with APTable_RO
    mem.write_u64(kL2 + 0u * 8u, kL3 | kDescTable | kTableAP_RO);
    // L3[1] has EL0 RW and executable in leaf, but hierarchical table attrs must restrict it!
    mem.write_u64(kL3 + 1u * 8u, kPa | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL0);
    // L1[1] = 64 GiB Block descriptor
    mem.write_u64(kL1 + 1u * 8u, 0x0000001000000000ULL | kDescBlock | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1);

    m.set_ttbr1_el1(kL1);
    m.set_sctlr_el1(m.get_sctlr_el1() | 1ULL);

    TranslationFault f{};
    // EL0 read must fail due to kTableAP_USER_NA
    auto el0_r = m.translate(mem, 0xFFFFFF8000004000ULL, AccessKind::Read, 0u, &f);
    check(!el0_r.has_value() && f.type == MmuFaultType::Permission, "APTable_USER_NA denies EL0 read in 16K walk");

    // EL1 write must fail due to kTableAP_RO
    auto el1_w = m.translate(mem, 0xFFFFFF8000004000ULL, AccessKind::Write, 1u, &f);
    check(!el1_w.has_value() && f.type == MmuFaultType::Permission, "APTable_RO denies EL1 write in 16K walk");

    // EL1 execute must fail due to kTablePXN
    auto el1_x = m.translate(mem, 0xFFFFFF8000004000ULL, AccessKind::Execute, 1u, &f);
    check(!el1_x.has_value() && f.type == MmuFaultType::Permission, "PXNTable denies EL1 execute in 16K walk");

    // 64 GiB L1 Block mapping (L1=1 -> 0xFFFFFF90_00001234ULL -> PA 0x00000010_00001234ULL)
    auto l1_blk = m.translate(mem, 0xFFFFFF9000001234ULL, AccessKind::Read, 1u, &f);
    check(l1_blk.has_value() && l1_blk.value() == 0x0000001000001234ULL, "16K L1 64GiB Block descriptor translates");
}

void test_tbid1_ips_asid_and_tlbi() {
    Memory mem(0x01000000ULL);
    CPU cpu;
    auto& m = cpu.get_mmu();
    m.set_mair_el1(0x00000000000000FFULL);

    constexpr std::uint64_t kL1 = 0x00100000ULL;
    constexpr std::uint64_t kL2 = 0x00104000ULL;
    constexpr std::uint64_t kL3 = 0x00108000ULL;
    constexpr std::uint64_t kPa1 = 0x00200000ULL;
    constexpr std::uint64_t kPa2 = 0x00204000ULL;

    mem.write_u64(kL1 + 0u * 8u, kL2 | kDescTable);
    mem.write_u64(kL2 + 0u * 8u, kL3 | kDescTable);
    mem.write_u64(kL3 + 1u * 8u, kPa1 | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1 | kAttrNG);

    // TBI1=1, TBID1=1, AS=0 (8-bit ASID), IPS=40-bit, A1=TTBR1
    m.set_tcr_el1(kTcrTg1_16KB | (25ULL << 16u) | kTcrIps40Bit | kTcrTbi1 | kTcrTbid1 | kTcrA1_TTBR1);
    m.set_ttbr1_el1((0x0105ULL << 48u) | kL1); // 8-bit ASID = 0x05
    m.set_sctlr_el1(m.get_sctlr_el1() | 1ULL);

    TranslationFault f{};
    // Tagged data access (top byte 0xAB) succeeds with TBI1
    auto d_res = m.translate(mem, 0xABFFFF8000004010ULL, AccessKind::Read, 1u, &f);
    check(d_res.has_value() && d_res.value() == (kPa1 + 0x10ULL), "TBI1+TBID1 ignores top byte on data access");

    // Tagged execute access (top byte 0xAB) must FAIL AddressSize when TBID1=1
    auto x_res = m.translate(mem, 0xABFFFF8000004010ULL, AccessKind::Execute, 1u, &f);
    check(!x_res.has_value() && f.type == MmuFaultType::AddressSize, "TBID1 rejects non-canonical top byte on Execute");

    // 8-bit ASID (AS=0) aliases 0x0105 and 0x0205; 16-bit ASID (AS=1) isolates them
    mem.write_u64(kL3 + 1u * 8u, kPa2 | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1 | kAttrNG);
    m.set_ttbr1_el1((0x0205ULL << 48u) | kL1);
    auto as8_hit = m.translate(mem, 0xFFFFFF8000004010ULL, AccessKind::Read, 1u, &f);
    check(as8_hit.has_value() && as8_hit.value() == (kPa1 + 0x10ULL), "AS=0 masks ASID to 8 bits (0x0105 == 0x0205)");

    // Switch to AS=1 (16-bit ASID): 0x0205 misses TLB and sees kPa2
    m.set_tcr_el1(kTcrTg1_16KB | (25ULL << 16u) | kTcrIps40Bit | kTcrAs16Bit | kTcrA1_TTBR1);
    auto as16_miss = m.translate(mem, 0xFFFFFF8000004010ULL, AccessKind::Read, 1u, &f);
    check(as16_miss.has_value() && as16_miss.value() == (kPa2 + 0x10ULL), "AS=1 isolates 16-bit ASIDs (0x0205 != 0x0105)");

    // TLBI VAE1IS evicts high VA
    mem.write_u64(kL3 + 1u * 8u, kPa1 | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1 | kAttrNG);
    m.invalidate_tlb_va(0xFFFFFF8000004000ULL, 0x0205u, true);
    auto after_tlbi = m.translate(mem, 0xFFFFFF8000004010ULL, AccessKind::Read, 1u, &f);
    check(after_tlbi.has_value() && after_tlbi.value() == (kPa1 + 0x10ULL), "TLBI VAE1 evicts high TTBR1 VA");

    // IPS=36-bit rejects PA >= 64 GiB with AddressSize fault
    m.set_tcr_el1(kTcrTg1_16KB | (25ULL << 16u) | (1ULL << 32u));
    mem.write_u64(kL3 + 2u * 8u, 0x0000002000000000ULL | kDescPage | kAttrAF | kAttrSH_IS | kAttrAP_RW_EL1);
    auto ips_fault = m.translate(mem, 0xFFFFFF8000008000ULL, AccessKind::Read, 1u, &f);
    check(!ips_fault.has_value() && f.type == MmuFaultType::AddressSize && f.level == 3u,
          "IPS=36-bit rejects PA >= 64 GiB with AddressSize fault");
}

} // namespace

int main() {
    test_48bit_ttbr1_l0_l1_l2_l3_walk_and_cpu_access();
    test_t1sz_47bit_39bit_and_0_consistency();
    test_hierarchical_table_attrs_and_blocks();
    test_tbid1_ips_asid_and_tlbi();

    std::cout << "[stage292_ttbr1_translation_tests] passed=" << g_pass << " failed=" << g_fail << "\n";
    return g_fail == 0 ? 0 : 1;
}
