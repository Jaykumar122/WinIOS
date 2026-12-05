// ============================================================================
// WinIOS Campaign 284: ARM64e PAC, PSTATE.PAN, BRAAZ/BRABZ/BLRAAZ/BLRABZ,
// WFI/WFE FIQ Wake, DAIF/IRQ/ERET, TPIDR_*/PAN Snapshot v3 & ReplayStateHash,
// SmpCoreState & End-to-End Linker-Signed TYPE_11 Execution Verification
// ============================================================================

#include "cpu/cpu.h"
#include "cpu/gicv3.h"
#include "cpu/pointer_auth.h"
#include "cpu/smp_core_state.h"
#include "cpu/virtual_time.h"
#include "loader/macho_object_integrator.h"
#include "memory/memory.h"
#include "replay/replay_state_hash.h"
#include "snapshot/snapshot_manager.h"
#include "snapshot/snapshot_restore.h"
#include "snapshot/snapshot_serializer.h"

#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

int g_checks_passed = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "FAIL: " << (msg) << " (" << #cond << ") at line "    \
                      << __LINE__ << "\n";                                     \
            return 1;                                                          \
        }                                                                      \
        ++g_checks_passed;                                                     \
    } while (0)

constexpr std::uint32_t kInsnRet    = 0xD65F03C0u;
constexpr std::uint32_t kInsnRetaa  = 0xD65F0BFFu;
constexpr std::uint32_t kInsnPaciasp = 0xD503233Fu;
constexpr std::uint32_t kInsnEret   = 0xD69F03E0u;
constexpr std::uint32_t kInsnWfi    = 0xD503207Fu;
constexpr std::uint32_t kInsnWfe    = 0xD503205Fu;
// MSR PAN, #1: op1=0, CRn=4, CRm=1, op2=4 -> 0xD500419F
constexpr std::uint32_t kInsnMsrPan1 = 0xD500419Fu;
// MSR PAN, #0: op1=0, CRn=4, CRm=0, op2=4 -> 0xD500409F
constexpr std::uint32_t kInsnMsrPan0 = 0xD500409Fu;
// MRS X0, PAN: op0=3, op1=0, CRn=4, CRm=2, op2=3, Rt=0 -> 0xD5384260
constexpr std::uint32_t kInsnMrsX0Pan = 0xD5384260u;
// MSR PAN, X0: op0=3, op1=0, CRn=4, CRm=2, op2=3, Rt=0 -> 0xD5184260
constexpr std::uint32_t kInsnMsrPanX0 = 0xD5184260u;
// BRAAZ X0: 0xD61F081F
constexpr std::uint32_t kInsnBraazX0  = 0xD61F081Fu;
// BRABZ X0: 0xD61F0C1F
constexpr std::uint32_t kInsnBrabzX0  = 0xD61F0C1Fu;
// BLRAAZ X0: 0xD63F081F
constexpr std::uint32_t kInsnBlraazX0 = 0xD63F081Fu;
// BLRABZ X0: 0xD63F0C1F
constexpr std::uint32_t kInsnBlrabzX0 = 0xD63F0C1Fu;
// MOV X1, #0x42
constexpr std::uint32_t kInsnMovX1_42 = 0xD2800841u;

void write_u32(Memory& mem, std::uint64_t addr, std::uint32_t val) {
    mem.write_u32(addr, val);
}

void write_u64(Memory& mem, std::uint64_t addr, std::uint64_t val) {
    mem.write_u64(addr, val);
}

} // namespace

int main() {
    using namespace winios;
    using namespace winios::cpu;
    using namespace winios::loader;
    using namespace winios::replay;
    using namespace winios::snapshot;

    // ------------------------------------------------------------------------
    // 1. PSTATE.PAN: reset, MSR PAN #1/#0, MRS/MSR PAN Xt, SPSR.PAN & ERET, SPAN
    // ------------------------------------------------------------------------
    {
        Memory mem(2 * 1024 * 1024);
        CPU cpu;
        cpu.reset();
        CHECK(cpu.get_pstate_pan() == false, "PAN resets to false");

        constexpr std::uint64_t kCode = 0x10000ULL;
        write_u32(mem, kCode + 0, kInsnMsrPan1);
        write_u32(mem, kCode + 4, kInsnMrsX0Pan);
        write_u32(mem, kCode + 8, kInsnMsrPan0);
        write_u32(mem, kCode + 12, kInsnMrsX0Pan);
        cpu.set_program_counter(kCode);
        cpu.set_current_el(1);

        cpu.step(mem);
        CHECK(cpu.get_pstate_pan() == true, "MSR PAN #1 sets PAN");
        cpu.step(mem);
        CHECK((cpu.read_register(0) & (1ULL << 22)) != 0, "MRS PAN reads bit 22 = 1");
        cpu.step(mem);
        CHECK(cpu.get_pstate_pan() == false, "MSR PAN #0 clears PAN");
        cpu.step(mem);
        CHECK((cpu.read_register(0) & (1ULL << 22)) == 0, "MRS PAN reads bit 22 = 0");

        // MSR PAN, X0
        cpu.write_register(0, 1ULL << 22);
        write_u32(mem, kCode + 16, kInsnMsrPanX0);
        cpu.step(mem);
        CHECK(cpu.get_pstate_pan() == true, "MSR PAN X0 sets PAN");

        // ERET restores SPSR_EL1.PAN (bit 22)
        cpu.set_elr_el1(kCode + 0x100);
        cpu.set_spsr_el1(0x00000005u); // EL1h, PAN=0
        write_u32(mem, kCode + 20, kInsnEret);
        cpu.step(mem);
        CHECK(cpu.get_pstate_pan() == false, "ERET clears PAN when SPSR.PAN=0");
        CHECK(cpu.get_program_counter() == kCode + 0x100, "ERET jumps to ELR_EL1");

        cpu.set_elr_el1(kCode + 0x200);
        cpu.set_spsr_el1(0x00400005u); // EL1h, PAN=1 (bit 22)
        write_u32(mem, kCode + 0x100, kInsnEret);
        cpu.step(mem);
        CHECK(cpu.get_pstate_pan() == true, "ERET sets PAN when SPSR.PAN=1");

        // SCTLR_EL1.SPAN (bit 23): when SPAN==0, exception entry to EL1 sets PAN=1;
        // when SPAN==1, exception entry preserves PAN.
        cpu.set_vbar_el1(0x20000ULL);
        cpu.set_pstate_pan(false);
        cpu.set_sctlr_el1(0ULL); // SPAN=0
        cpu.raise_asynchronous_exception(false, 30);
        CHECK(cpu.get_pstate_pan() == true, "EL1 exception sets PAN=1 when SCTLR_EL1.SPAN==0");
        CHECK((cpu.get_spsr_el1() & (1u << 22)) == 0, "SPSR_EL1 saves prior PAN=0");

        cpu.set_pstate_pan(false);
        cpu.set_sctlr_el1(1ULL << 23); // SPAN=1
        cpu.raise_asynchronous_exception(false, 31);
        CHECK(cpu.get_pstate_pan() == false, "EL1 exception preserves PAN=0 when SCTLR_EL1.SPAN==1");
    }

    // ------------------------------------------------------------------------
    // 2. BRAAZ / BRABZ / BLRAAZ / BLRABZ (zero-modifier PAC indirect branches)
    // ------------------------------------------------------------------------
    {
        Memory mem(2 * 1024 * 1024);
        CPU cpu;
        cpu.reset();
        cpu.set_architectural_exceptions(true);
        cpu.set_current_el(1);

        PacKeyRing keys{};
        keys.apia = {0x1122334455667788ULL, 0x99AABBCCDDEEFF00ULL};
        keys.apib = {0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL};
        cpu.set_pac_keyring(keys);
        cpu.get_pac().set_fault_mode(PacFaultMode::TrapException);
        cpu.set_architectural_exceptions(true);
        cpu.set_vbar_el1(0x30000ULL);

        constexpr std::uint64_t kTargetA = 0x14000ULL;
        constexpr std::uint64_t kTargetB = 0x15000ULL;
        write_u32(mem, kTargetA, kInsnMovX1_42);
        write_u32(mem, kTargetB, kInsnRet);

        const std::uint64_t signed_a = cpu.get_pac().sign_pointer(kTargetA, 0ULL, PacKeyType::InstructionA);
        const std::uint64_t signed_b = cpu.get_pac().sign_pointer(kTargetB, 0ULL, PacKeyType::InstructionB);
        CHECK(signed_a != kTargetA, "sign_ia adds PAC bits with modifier 0");
        CHECK(signed_b != kTargetB, "sign_ib adds PAC bits with modifier 0");

        // BLRAAZ X0 -> jumps to kTargetA and sets X30 = PC + 4
        constexpr std::uint64_t kEntry = 0x12000ULL;
        write_u32(mem, kEntry, kInsnBlraazX0);
        cpu.write_register(0, signed_a);
        cpu.write_register(30, 0);
        cpu.set_program_counter(kEntry);
        cpu.step(mem);
        CHECK(cpu.get_program_counter() == kTargetA, "BLRAAZ jumps to authenticated target");
        CHECK(cpu.read_register(30) == kEntry + 4, "BLRAAZ writes return address to LR");

        // BRABZ X0 -> jumps to kTargetB without modifying LR
        write_u32(mem, kEntry + 16, kInsnBrabzX0);
        cpu.write_register(0, signed_b);
        cpu.write_register(30, 0xCAFEBABEULL);
        cpu.set_program_counter(kEntry + 16);
        cpu.step(mem);
        CHECK(cpu.get_program_counter() == kTargetB, "BRABZ jumps to authenticated target");
        CHECK(cpu.read_register(30) == 0xCAFEBABEULL, "BRABZ leaves LR unchanged");

        // BLRABZ X0 -> jumps to kTargetB and sets LR
        write_u32(mem, kEntry + 32, kInsnBlrabzX0);
        cpu.write_register(0, signed_b);
        cpu.set_program_counter(kEntry + 32);
        cpu.step(mem);
        CHECK(cpu.get_program_counter() == kTargetB, "BLRABZ jumps to authenticated target");
        CHECK(cpu.read_register(30) == kEntry + 36, "BLRABZ writes return address to LR");

        // BRAAZ X0 with forged PAC -> traps to VBAR_EL1 (exception taken)
        write_u32(mem, kEntry + 48, kInsnBraazX0);
        cpu.write_register(0, signed_a ^ (1ULL << 50));
        cpu.set_program_counter(kEntry + 48);
        cpu.step(mem);
        CHECK(cpu.exception_taken_in_step(), "Forged BRAAZ triggers PAC exception");
        CHECK((cpu.get_esr_el1() >> 26) == 0x1Cu, "PAC trap ESR EC == 0x1C");
    }

    // ------------------------------------------------------------------------
    // 3. WFI / WFE FIQ Wake Mask + DAIF Unmask GIC IRQ + ERET
    // ------------------------------------------------------------------------
    {
        Memory mem(2 * 1024 * 1024);
        CPU cpu;
        cpu.reset();
        cpu.set_architectural_exceptions(true);
        cpu.set_current_el(1);
        cpu.set_vbar_el1(0x40000ULL);
        cpu.set_daif(0xFu); // D,A,I,F all masked

        // Enable GICv3: Group 0 (INTID 29 -> FIQ) and Group 1 (INTID 28 -> IRQ; PPI 30 is overwritten by virtual_time)
        auto& gic = cpu.get_gic();
        gic.write_mmio(GICv3::kGicdBase + 0x0000ULL, 0x3u, 32); // GICD_CTLR: EnableGrp0 | EnableGrp1NS
        const std::uint64_t sgi_base = GICv3::kGicrBase + 0x10000ULL;
        gic.write_mmio(sgi_base + 0x0080ULL, (1u << 28), 32); // GICR_IGROUPR0: INTID 29=Grp0, INTID 28=Grp1
        gic.write_mmio(sgi_base + 0x0100ULL, (1u << 29) | (1u << 28), 32); // GICR_ISENABLER0
        gic.write_icc_pmr(0xFFu, 0);
        gic.write_icc_igrpen0(1u, 0);
        gic.write_icc_igrpen1(1u, 0);

        // WFI waits, then FIQ wakes it (F unmasked, I masked -> tests FIQ wake mask 0x1)
        cpu.set_daif(0xEu);
        write_u32(mem, 0x10000ULL, kInsnWfi);
        cpu.set_program_counter(0x10000ULL);
        cpu.step(mem);
        CHECK(cpu.is_waiting_for_interrupt(), "WFI enters waiting state");

        gic.set_ppi_level(29, true, 0);
        cpu.poll_wait_wakeup();
        CHECK(!cpu.is_waiting_for_interrupt(), "Pending FIQ wakes WFI");

        // WFE waits, then FIQ wakes it
        gic.set_ppi_level(29, false, 0);
        cpu.set_daif(0xEu);
        cpu.set_event_register(false);
        write_u32(mem, 0x10004ULL, kInsnWfe);
        cpu.set_program_counter(0x10004ULL);
        cpu.step(mem);
        CHECK(cpu.is_waiting_for_event(), "WFE enters waiting state");

        gic.set_ppi_level(29, true, 0);
        cpu.poll_wait_wakeup();
        CHECK(!cpu.is_waiting_for_event(), "Pending FIQ wakes WFE");
        gic.set_ppi_level(29, false, 0);

        // DAIF unmask + GIC IRQ delivery -> jumps to VBAR_EL1 + 0x280, ERET returns
        cpu.set_daif(0xDu); // I unmasked (bit 1 = 0)
        gic.set_ppi_level(28, true, 0);
        cpu.set_program_counter(0x10008ULL);
        write_u32(mem, 0x40280ULL, kInsnEret);
        const bool taken = cpu.check_pending_interrupts();
        CHECK(taken, "Unmasked GIC IRQ is delivered");
        CHECK(cpu.get_program_counter() == 0x40280ULL, "IRQ enters VBAR_EL1 + 0x280");
        CHECK(cpu.get_elr_el1() == 0x10008ULL, "ELR_EL1 captures interrupted PC");
        gic.set_ppi_level(28, false, 0);
        cpu.step(mem);
        CHECK(cpu.get_program_counter() == 0x10008ULL, "ERET returns from IRQ handler");
    }

    // ------------------------------------------------------------------------
    // 4. TPIDR_*/PAN in SnapshotSerializer v3, SnapshotManager .wsnap, ReplayStateHash
    // ------------------------------------------------------------------------
    {
        Memory mem(2 * 1024 * 1024);
        VirtualTime vt(1, 24000000);
        GICv3 gic;
        CPU cpu;
        cpu.reset();
        cpu.bind_virtual_time(&vt, 0);
        cpu.set_tpidr_el0(0xAAAA111122223333ULL);
        cpu.set_tpidr_el1(0xBBBB444455556666ULL);
        cpu.set_tpidrro_el0(0xCCCC777788889999ULL);
        cpu.set_pstate_pan(true);

        const auto v2 = serialize_cpu_state_v2(cpu);
        const auto v3 = serialize_cpu_state_v3(cpu);
        CHECK(v2.size() == 1224u, "serialize_cpu_state_v2 stays 1224 bytes");
        CHECK(v3.size() == 1260u, "serialize_cpu_state_v3 is 1260 bytes");

        CPU restored;
        restored.reset();
        const auto res = deserialize_cpu_state(v3.data(), v3.size(), restored);
        CHECK(res.success, "deserialize_cpu_state accepts v3");
        CHECK(restored.get_tpidr_el0() == 0xAAAA111122223333ULL, "v3 restores tpidr_el0");
        CHECK(restored.get_tpidr_el1() == 0xBBBB444455556666ULL, "v3 restores tpidr_el1");
        CHECK(restored.get_tpidrro_el0() == 0xCCCC777788889999ULL, "v3 restores tpidrro_el0");
        CHECK(restored.get_pstate_pan() == true, "v3 restores pstate_pan");

        // SnapshotManager .wsnap round-trip
        SnapshotRestoreContext cap_ctx{};
        cap_ctx.primary_cpu = &cpu;
        cap_ctx.memory = &mem;
        cap_ctx.virtual_time = &vt;
        cap_ctx.gic = &gic;
        std::vector<std::uint8_t> wsnap;
        CHECK(SnapshotManager::capture_to_buffer(cap_ctx, wsnap).success,
              "SnapshotManager::capture_to_buffer succeeds");

        CPU restored2;
        Memory mem2(2 * 1024 * 1024);
        VirtualTime vt2(1, 24000000);
        GICv3 gic2;
        SnapshotRestoreContext rst_ctx{};
        rst_ctx.primary_cpu = &restored2;
        rst_ctx.memory = &mem2;
        rst_ctx.virtual_time = &vt2;
        rst_ctx.gic = &gic2;
        CHECK(restore_snapshot_from_buffer(wsnap.data(), wsnap.size(), rst_ctx).success,
              "restore_snapshot_from_buffer succeeds");
        CHECK(restored2.get_tpidr_el1() == 0xBBBB444455556666ULL, ".wsnap preserves tpidr_el1");
        CHECK(restored2.get_pstate_pan() == true, ".wsnap preserves pstate_pan");

        // ReplayStateHash sensitivity to TPIDR_* and PAN
        const auto h1 = ReplayStateHash::compute_state_hashes(cpu, mem, &vt, &gic);
        const auto h2 = ReplayStateHash::compute_state_hashes(restored2, mem2, &vt2, &gic2);
        CHECK(h1.system_registers_hash == h2.system_registers_hash, "Restored CPU matches sysreg hash");

        restored2.set_pstate_pan(false);
        const auto h_pan = ReplayStateHash::compute_state_hashes(restored2, mem2, &vt2, &gic2);
        CHECK(h_pan.system_registers_hash != h1.system_registers_hash, "ReplayStateHash detects PAN flip");
        restored2.set_pstate_pan(true);
        restored2.set_tpidr_el1(0x1234ULL);
        const auto h_tpidr = ReplayStateHash::compute_state_hashes(restored2, mem2, &vt2, &gic2);
        CHECK(h_tpidr.system_registers_hash != h1.system_registers_hash, "ReplayStateHash detects TPIDR_EL1 flip");
    }

    // ------------------------------------------------------------------------
    // 5. SmpCoreState::apply_to_cpu clears stopped_ on active states
    // ------------------------------------------------------------------------
    {
        CPU cpu;
        cpu.reset();
        cpu.set_stopped(true);
        CHECK(cpu.is_stopped() == true, "CPU starts stopped in this test");

        SmpCoreState st{};
        st.reset(0, CoreLifecycleState::Runnable);
        st.apply_to_cpu(cpu);
        CHECK(cpu.is_stopped() == false, "apply_to_cpu clears stopped_ for Runnable");
    }

    // ------------------------------------------------------------------------
    // 6. SP Alignment + PACIASP/RETAA + FPCR & d8-d15
    // ------------------------------------------------------------------------
    {
        Memory mem(2 * 1024 * 1024);
        CPU cpu;
        cpu.reset();
        cpu.set_architectural_exceptions(true);
        cpu.set_current_el(1);
        cpu.set_sp_sel(true);
        cpu.set_sctlr_el1(1ULL << 31); // EnIA=1
        PacKeyRing keys{};
        keys.apia = {0x5555666677778888ULL, 0x1111222233334444ULL};
        cpu.set_pac_keyring(keys);
        cpu.set_stack_pointer(0x180000ULL); // 16-byte aligned
        cpu.set_cpacr_el1(3ULL << 20);
        cpu.set_fpcr(0x00000001u);
        cpu.write_d_register(8, 0x3FF0000000000000ULL);

        constexpr std::uint64_t kFn = 0x16000ULL;
        write_u32(mem, kFn + 0, kInsnPaciasp);
        write_u32(mem, kFn + 4, kInsnRetaa);
        cpu.write_register(30, 0x16100ULL);
        cpu.set_program_counter(kFn);
        cpu.step(mem);
        CHECK(cpu.read_register(30) != 0x16100ULL, "PACIASP signs LR with SP");
        cpu.step(mem);
        CHECK(cpu.get_program_counter() == 0x16100ULL, "RETAA authenticates and returns");
        CHECK(cpu.get_fpcr() == 0x00000001u, "FPCR preserved");
        CHECK(cpu.read_d_register(8) == 0x3FF0000000000000ULL, "d8 preserved");
    }

    // ------------------------------------------------------------------------
    // 7. End-to-End Linker-Signed ARM64_RELOC_AUTHENTICATED_POINTER (type 11)
    // ------------------------------------------------------------------------
    {
        // Build minimal MH_OBJECT with __DATA,__auth_ptr containing a type-11 reloc
        // targeting _helper_fn in __TEXT,__text, then link + execute LDR X0 + BRAA/BLRAAZ?
        // Here we verify the linker produces a valid PAC-signed 64-bit pointer in memory
        // and CPU PAC auth verifies it with the same keyring.
        std::vector<std::uint8_t> obj;
        auto push32 = [&](std::uint32_t v) {
            for (int i = 0; i < 4; ++i) obj.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFF));
        };
        auto push64 = [&](std::uint64_t v) {
            for (int i = 0; i < 8; ++i) obj.push_back(static_cast<std::uint8_t>((v >> (i * 8)) & 0xFF));
        };
        auto push_str16 = [&](const char* s) {
            for (int i = 0; i < 16; ++i) {
                char c = s[i];
                obj.push_back(static_cast<std::uint8_t>(c));
                if (c == '\0') {
                    for (int j = i + 1; j < 16; ++j) obj.push_back(0);
                    break;
                }
            }
        };

        // Header(32) + LC_SEGMENT_64(72 + 2*80 = 232) + LC_SYMTAB(24) = 288
        const std::uint32_t hdr_size = 32;
        const std::uint32_t seg_cmd_size = 72 + 2 * 80;
        const std::uint32_t sym_cmd_size = 24;
        const std::uint32_t data_off = hdr_size + seg_cmd_size + sym_cmd_size; // 288
        const std::uint32_t text_size = 4;
        const std::uint32_t auth_size = 8;
        const std::uint32_t reloc_off = data_off + text_size + auth_size; // 300
        const std::uint32_t sym_off = reloc_off + 8; // 308
        const std::uint32_t str_off = sym_off + 16;  // 324
        const std::string strtab("\0_helper_fn\0", 12);

        push32(0xFEEDFACFu); // MH_MAGIC_64
        push32(0x0100000Cu); // CPU_TYPE_ARM64
        push32(2u);          // CPU_SUBTYPE_ARM64E
        push32(1u);          // MH_OBJECT
        push32(2u);          // ncmds
        push32(seg_cmd_size + sym_cmd_size);
        push32(0u);
        push32(0u);

        // LC_SEGMENT_64 (0x19)
        push32(0x19u);
        push32(seg_cmd_size);
        push_str16("");
        push64(0);
        push64(text_size + auth_size);
        push64(data_off);
        push64(text_size + auth_size);
        push32(7);
        push32(7);
        push32(2); // nsects
        push32(0);

        // Section 1: __TEXT,__text
        push_str16("__text");
        push_str16("__TEXT");
        push64(0);
        push64(text_size);
        push32(data_off);
        push32(2);
        push32(0);
        push32(0);
        push32(0x80000400u); // PURE_INSTRUCTIONS | SOME_INSTRUCTIONS
        push32(0); push32(0); push32(0);

        // Section 2: __DATA,__auth_ptr
        push_str16("__auth_ptr");
        push_str16("__DATA");
        push64(text_size);
        push64(auth_size);
        push32(data_off + text_size);
        push32(3);
        push32(reloc_off);
        push32(1); // nreloc
        push32(0u);
        push32(0); push32(0); push32(0);

        // LC_SYMTAB (0x02)
        push32(2u);
        push32(sym_cmd_size);
        push32(sym_off);
        push32(1u);
        push32(str_off);
        push32(static_cast<std::uint32_t>(strtab.size()));

        // Section bytes: __text (RET), __auth_ptr (encoded authenticated pointer: bit63=1, key=0(IA), addr_div=0, disc=0x1234, addend=0)
        push32(kInsnRet);
        // Bit 63 = 1, key[61:60]=0 (IA), addr_div[62]=0, diversity[47:32]=0x1234, addend[31:0]=0
        const std::uint64_t raw_auth_slot = (1ULL << 63) | (0x1234ULL << 32);
        push64(raw_auth_slot);

        // Reloc: r_address=0, symbol=0, pcrel=0, length=3 (8B), extern=1, type=11
        push32(0);
        const std::uint32_t r_word = 0u | (0u << 24) | (3u << 25) | (1u << 27) | (11u << 28);
        push32(r_word);

        // Symbol 0: _helper_fn (N_SECT | N_EXT = 0x0F, n_sect=1, n_value=0)
        push32(1u);
        obj.push_back(0x0Fu);
        obj.push_back(1u);
        obj.push_back(0u); obj.push_back(0u);
        push64(0ULL);

        for (char c : strtab) obj.push_back(static_cast<std::uint8_t>(c));

        Memory mem(2 * 1024 * 1024);
        const auto parsed = MachOObjectIntegrator::parse_object(obj);
        CHECK(parsed.is_success(), "Type-11 MH_OBJECT parses");

        MachOMultiObjectOptions opts{};
        opts.text_base_va = 0x100000ULL;
        opts.rodata_base_va = 0x108000ULL;
        opts.data_base_va = 0x110000ULL;
        opts.stub_base_va = 0x120000ULL;
        opts.virtual_base_bias = 0x100000ULL;
        opts.require_all_relocations_resolved = true;
        opts.enable_authenticated_pointer_signing = true;
        opts.authenticated_pointer_keys.apia = {0xAABBCCDDEEFF0011ULL, 0x2233445566778899ULL};

        const auto integ = MachOObjectIntegrator::stage_objects_in_memory(
            {{"type11_test.o", parsed}}, opts, mem);
        CHECK(integ.is_success(), "Type-11 authenticated pointer object integrates");

        std::uint64_t helper_va = 0;
        CHECK(integ.find_symbol_va("_helper_fn", helper_va), "_helper_fn resolved");

        // Read signed pointer from __DATA,__auth_ptr in guest memory
        std::uint64_t auth_slot_va = 0;
        for (const auto& sec : integ.staged_sections) {
            if (sec.sectname == "__auth_ptr") {
                auth_slot_va = sec.va;
                break;
            }
        }
        CHECK(auth_slot_va != 0, "__auth_ptr VA found");
        const std::uint64_t signed_ptr = mem.read_u64(auth_slot_va - opts.virtual_base_bias);
        CHECK(signed_ptr != helper_va, "Type-11 slot contains PAC-signed pointer");

        // Authenticate on CPU with the same keyring
        CPU cpu;
        cpu.reset();
        cpu.set_pac_keyring(opts.authenticated_pointer_keys);
        cpu.get_pac().clear_fault();
        const std::uint64_t auth_ptr = cpu.get_pac().authenticate_pointer(signed_ptr, 0x1234ULL, PacKeyType::InstructionA);
        if (cpu.get_pac().has_fault() || auth_ptr != helper_va) {
            std::cerr << "[DIAG type11] helper_va=0x" << std::hex << helper_va
                      << " auth_slot_va=0x" << auth_slot_va
                      << " signed_ptr=0x" << signed_ptr
                      << " auth_ptr=0x" << auth_ptr
                      << " has_fault=" << std::dec << cpu.get_pac().has_fault() << "\n";
        }
        CHECK(!cpu.get_pac().has_fault() && auth_ptr == helper_va, "CPU authenticates linker-signed type-11 pointer");
    }

    std::cout << "Stage 284 ARM64e PAC & Exception Conformance: " << g_checks_passed
              << " checks passed.\n";
    return 0;
}
