// ============================================================================
// WinIOS Campaign 284: XNU Typed Allocator, Granule Summary/Signature Engine,
// Read-Only Zone (zalloc_ro_mut) & Compiler Capability Probe Tests
// Stages 284.2 - 284.3
// ============================================================================

#include "memory/xnu_typed_allocator.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace winios::memory;
namespace fs = std::filesystem;

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& label) {
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::cerr << "[FAIL] " << label << std::endl;
    }
}

void test_granule_summary_and_signatures() {
    // 1. Pure data-only struct -> KT_DATA_ONLY, empty signature
    KtTypeDescriptor data_desc{
        "struct data_hdr",
        16u,
        8u,
        {{0u, 8u, KtGranule::Data}, {8u, 4u, KtGranule::Data}}
    };
    const std::uint32_t data_sum = XnuTypedAllocator::summarize_type(data_desc);
    check(XnuTypedAllocator::is_data_only_summary(data_sum), "Data-only summary check");
    check(!XnuTypedAllocator::is_ptr_array_summary(data_sum), "Data-only is not ptr_array");
    check(!XnuTypedAllocator::has_overlaps_summary(data_sum), "Data-only has no overlaps");

    // 2. Pointer array struct -> KT_PTR_ARRAY
    KtTypeDescriptor ptr_desc{
        "struct ptr_arr_elem",
        16u,
        8u,
        {{0u, 8u, KtGranule::Pointer}, {8u, 8u, KtGranule::Pac}}
    };
    const std::uint32_t ptr_sum = XnuTypedAllocator::summarize_type(ptr_desc);
    check(XnuTypedAllocator::is_ptr_array_summary(ptr_sum), "Pointer+PAC summary is ptr_array");
    check(!XnuTypedAllocator::is_data_only_summary(ptr_sum), "Pointer+PAC is not data_only");
    check(XnuTypedAllocator::emit_signature(ptr_desc) == "18", "Pointer+PAC signature == '18'");

    // 3. Union/packed overlap in same 8B granule -> HAS_OVERLAPS
    KtTypeDescriptor overlap_desc{
        "union overlap_u",
        8u,
        8u,
        {{0u, 8u, KtGranule::Pointer}, {0u, 4u, KtGranule::Data}}
    };
    const std::uint32_t ov_sum = XnuTypedAllocator::summarize_type(overlap_desc);
    check(XnuTypedAllocator::has_overlaps_summary(ov_sum), "Pointer+Data in same 8B granule detects overlap");
    check(XnuTypedAllocator::emit_signature(overlap_desc) == "X", "Overlap granule emits 'X'");

    // 4. Prefix-collapsible signatures & Jenkins hash determinism
    check(XnuTypedAllocator::signatures_prefix_compatible("12", "128"), "Prefix-compatible '12' vs '128'");
    check(!XnuTypedAllocator::signatures_prefix_compatible("12", "218"), "Prefix-incompatible '12' vs '218'");
    const std::uint16_t h1 = XnuTypedAllocator::jenkins_type_hash("128");
    const std::uint16_t h2 = XnuTypedAllocator::jenkins_type_hash("128");
    const std::uint16_t h3 = XnuTypedAllocator::jenkins_type_hash("218");
    check(h1 == h2 && h1 != h3, "Jenkins KT_HASH deterministic & distinct");
}

void test_typed_views_and_segregation() {
    XnuTypedAllocator alloc;

    KtTypeDescriptor d_a{"struct task_mini", 24u, 8u, {{0u, 8u, KtGranule::Pointer}, {8u, 8u, KtGranule::Data}, {16u, 8u, KtGranule::Pac}}};
    KtTypeDescriptor d_b{"struct thread_mini", 24u, 8u, {{0u, 8u, KtGranule::Data}, {8u, 8u, KtGranule::Pointer}, {16u, 8u, KtGranule::Data}}};
    KtTypeDescriptor d_c{"struct pure_buf", 32u, 8u, {{0u, 32u, KtGranule::Data}}};

    // Missing KT_CHANGED | KT_CHANGED2 rejected
    KallocTypeView bad_view{};
    check(alloc.register_fixed_view(d_a, kKtDefault, bad_view).status == TypedAllocStatus::InvalidViewFlags,
          "Reject view missing KT_CHANGED|KT_CHANGED2");

    KallocTypeView va{}, vb{}, vc{};
    check(alloc.register_fixed_view(d_a, kKtDefault | kKtChanged | kKtChanged2, va).is_ok(), "Register view A");
    check(alloc.register_fixed_view(d_b, kKtDefault | kKtChanged | kKtChanged2, vb).is_ok(), "Register view B");
    check(alloc.register_fixed_view(d_c, kKtDefault | kKtChanged | kKtChanged2, vc).is_ok(), "Register view C");

    check(kKtNoshared == 0x2000u && kKtSlid == 0x4000u && kKtProcessed == 0x8000u,
          "XNU kalloc.h:278-280 flags aligned (KT_NOSHARED=0x2000, KT_SLID=0x4000, KT_PROCESSED=0x8000)");
    check((va.flags & kKtProcessed) == 0x8000u && va.assigned_heap == KallocHeapId::Default, "View A default heap");
    check((vc.flags & kKtDataOnly) != 0u && vc.assigned_heap == KallocHeapId::DataBuffers, "View C redirected to KHEAP_DATA_BUFFERS");
    check(va.sig_eq_class != vb.sig_eq_class, "Distinct signatures assigned distinct z_sig_eq classes");

    // Prefix-compatible view joins same z_sig_eq class
    KtTypeDescriptor d_a_ext{"struct task_ext", 32u, 8u,
        {{0u, 8u, KtGranule::Pointer}, {8u, 8u, KtGranule::Data}, {16u, 8u, KtGranule::Pac}, {24u, 8u, KtGranule::Data}}};
    KallocTypeView va_ext{};
    check(alloc.register_fixed_view(d_a_ext, kKtDefault | kKtChanged | kKtChanged2, va_ext).is_ok(), "Register prefix-compatible view");
    check(va_ext.sig_eq_class == va.sig_eq_class, "Prefix-compatible view shares z_sig_eq class");

    // Allocate & free checks (positive + negative type confusion + double free)
    const auto a1 = alloc.kalloc_fixed(va);
    check(a1.is_ok() && a1.va != 0u, "kalloc_fixed A succeeds");
    check(alloc.kfree_fixed(vb, a1.va).status == TypedAllocStatus::SignatureMismatch,
          "kfree_fixed with mismatched view B rejected (SignatureMismatch)");
    check(alloc.kfree_fixed(vc, a1.va).status == TypedAllocStatus::HeapConfusion,
          "kfree_fixed with data-only view C rejected (HeapConfusion)");
    check(alloc.kfree_fixed(va, a1.va).is_ok(), "kfree_fixed with matching view A succeeds");
    check(alloc.kfree_fixed(va, a1.va).status == TypedAllocStatus::DoubleFree,
          "kfree_fixed double-free rejected");

    // Variable view + KALLOC_TYPE_TRAILING_DATA_CHECK
    KtTypeDescriptor hdr_ptr{"struct var_hdr", 8u, 8u, {{0u, 8u, KtGranule::Pointer}}};
    KtTypeDescriptor elem_data{"uint64_t", 8u, 8u, {{0u, 8u, KtGranule::Data}}};
    KtTypeDescriptor elem_ptr{"void*", 8u, 8u, {{0u, 8u, KtGranule::Pointer}}};
    KallocTypeVarView v_bad{}, v_ptr{};
    check(alloc.register_var_view("bad_var", &hdr_ptr, elem_data, kKtDefault | kKtChanged | kKtChanged2, v_bad).status ==
              TypedAllocStatus::TrailingDataViolation,
          "KALLOC_TYPE_TRAILING_DATA_CHECK rejects pointer header + data elements");
    check(alloc.register_var_view("ptr_var", &hdr_ptr, elem_ptr, kKtDefault | kKtChanged | kKtChanged2, v_ptr).is_ok() &&
              v_ptr.assigned_heap == KallocHeapId::PtrArray,
          "Pointer header + pointer elements routed to PtrArray");

    const auto pv = alloc.kalloc_var(v_ptr, 4u);
    check(pv.is_ok(), "kalloc_var succeeds");
    check(alloc.kfree_var(v_ptr, pv.va, 3u).status == TypedAllocStatus::InvalidSizeOrAlignment,
          "kfree_var count mismatch rejected");
    check(alloc.kfree_fixed(va, pv.va).status == TypedAllocStatus::HeapConfusion,
          "kfree_fixed on var allocation rejected");
    check(alloc.kfree_var(v_ptr, pv.va, 4u).is_ok(), "kfree_var matching count succeeds");
}

void test_zalloc_ro_mut_enforcement() {
    XnuTypedAllocator alloc;
    constexpr std::uint32_t kZoneThreadRo = 10u;
    constexpr std::uint32_t kZoneTaskRo   = 11u;
    check(alloc.create_ro_zone(kZoneThreadRo, 96u).is_ok(), "Create thread_ro RO zone");
    check(alloc.create_ro_zone(kZoneTaskRo, 64u).is_ok(), "Create task_ro RO zone");

    const auto elem1 = alloc.zalloc_ro(kZoneThreadRo);
    const auto elem2 = alloc.zalloc_ro(kZoneTaskRo);
    check(elem1.is_ok() && elem2.is_ok(), "zalloc_ro allocations succeed");

    // EL1 direct store guard rejects writes to RO element VA
    check(alloc.check_guest_store(elem1.va + 32u).status == TypedAllocStatus::ReadOnlyViolation,
          "Direct EL1 guest store to ZC_READONLY VA rejected");
    check(alloc.zone_require_ro(kZoneTaskRo, elem1.va).status == TypedAllocStatus::ReadOnlyViolation,
          "zone_require_ro rejects wrong zone_id");

    // zalloc_ro_mut validates source origin (stack/const/same-RO-zone allowed; heap/other-zone rejected)
    const std::uint64_t task_ptr = 0xFFFFFF8055550000ULL;
    const std::uint64_t stack_src = XnuTypedAllocator::kDefaultStackBase + 0x100ULL;
    const std::uint64_t rogue_heap_src = 0xFFFFFF8099990000ULL;
    check(alloc.zalloc_ro_mut(kZoneThreadRo, elem1.va, 32u, rogue_heap_src, &task_ptr, sizeof(task_ptr)).status ==
              TypedAllocStatus::InvalidSourceOrigin,
          "zalloc_ro_mut rejects untrusted heap source VA");
    check(alloc.zalloc_ro_mut(kZoneThreadRo, elem1.va, 32u, elem2.va, &task_ptr, sizeof(task_ptr)).status ==
              TypedAllocStatus::InvalidSourceOrigin,
          "zalloc_ro_mut rejects source from different RO zone");
    check(alloc.zalloc_ro_mut(kZoneThreadRo, elem1.va, 92u, stack_src, &task_ptr, sizeof(task_ptr)).status ==
              TypedAllocStatus::BoundsExceeded,
          "zalloc_ro_mut rejects out-of-bounds field write");
    check(alloc.zalloc_ro_mut(kZoneThreadRo, elem1.va, 32u, stack_src, &task_ptr, sizeof(task_ptr)).is_ok(),
          "zalloc_ro_mut from kernel stack succeeds");

    std::uint64_t readback = 0;
    check(alloc.read_ro_bytes(elem1.va, 32u, &readback, sizeof(readback)) && readback == task_ptr,
          "read_ro_bytes verifies mutated tro_task");

    // Atomic RO ops & clear
    std::uint64_t atomic_out = 0;
    check(alloc.zalloc_ro_mut_atomic(kZoneThreadRo, elem1.va, 40u, ZroAtomicOp::Or32, 0x15u, atomic_out).is_ok() &&
              atomic_out == 0x15u,
          "zalloc_ro_mut_atomic Or32");
    check(alloc.zalloc_ro_mut_atomic(kZoneThreadRo, elem1.va, 41u, ZroAtomicOp::Add32, 1u, atomic_out).status ==
              TypedAllocStatus::BoundsExceeded,
          "zalloc_ro_mut_atomic unaligned offset rejected");
    check(alloc.zalloc_ro_clear(kZoneThreadRo, elem1.va, 32u, 8u).is_ok() &&
              alloc.read_ro_bytes(elem1.va, 32u, &readback, sizeof(readback)) && readback == 0ULL,
          "zalloc_ro_clear zeroes field");
    check(alloc.zfree_ro(kZoneThreadRo, elem1.va).is_ok() &&
              alloc.zfree_ro(kZoneThreadRo, elem1.va).status == TypedAllocStatus::UnknownAllocation,
          "zfree_ro succeeds once and rejects double free");
}

void test_honest_clang_builtin_probe() {
    // Verify honestly that stock Zig/Clang 22.1.8 lacks AppleClang __builtin_xnu_type_* and xnu_usage_semantics
    // without faking macros.
    const fs::path tmp_pos = fs::temp_directory_path() / "winios_c285_builtin_probe_pos.c";
    const fs::path obj_pos = fs::temp_directory_path() / "winios_c285_builtin_probe_pos.o";
    {
        std::ofstream ofs(tmp_pos);
        ofs << "#if __has_builtin(__builtin_xnu_type_summary) || "
               "__has_builtin(__builtin_xnu_type_signature) || "
               "__has_builtin(__builtin_xnu_types_compatible) || "
               "__has_attribute(xnu_usage_semantics)\n"
               "#error unexpected_appleclang_builtin\n"
               "#endif\n"
               "#if !__has_builtin(__builtin_offsetof)\n"
               "#error missing_standard_builtin\n"
               "#endif\n"
               "int probe_ok(void) { return 0; }\n";
    }
    const std::string cmd_pos = "zig cc -c -target aarch64-macos -arch arm64e \"" +
                                tmp_pos.string() + "\" -o \"" + obj_pos.string() + "\"";
    const int rc_pos = std::system(cmd_pos.c_str());

    // Negative probe: using __builtin_xnu_type_summary directly must fail without macro faking.
    const fs::path tmp_neg = fs::temp_directory_path() / "winios_c285_builtin_probe_neg.c";
    const fs::path obj_neg = fs::temp_directory_path() / "winios_c285_builtin_probe_neg.o";
    {
        std::ofstream ofs(tmp_neg);
        ofs << "#ifdef __builtin_xnu_type_summary\n"
               "#error fake_macro_detected\n"
               "#endif\n"
               "struct probe_s { void *p; };\n"
               "unsigned probe_fail(void) { return __builtin_xnu_type_summary(struct probe_s); }\n";
    }
    const std::string cmd_neg = "zig cc -c -target aarch64-macos -arch arm64e \"" +
                                tmp_neg.string() + "\" -o \"" + obj_neg.string() + "\" 2>nul";
    const int rc_neg = std::system(cmd_neg.c_str());

    std::error_code ec;
    fs::remove(tmp_pos, ec);
    fs::remove(obj_pos, ec);
    fs::remove(tmp_neg, ec);
    fs::remove(obj_neg, ec);
    check(rc_pos == 0, "Positive probe: stock Zig/Clang 22.1.8 reports 0 for __builtin_xnu_type_* & xnu_usage_semantics");
    check(rc_neg != 0, "Negative probe: __builtin_xnu_type_summary fails honestly without faking macros");
}

} // namespace

int main() {
    test_granule_summary_and_signatures();
    test_typed_views_and_segregation();
    test_zalloc_ro_mut_enforcement();
    test_honest_clang_builtin_probe();

    std::cout << "[INFO] stage284_xnu_typed_allocator_and_ro_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0 || g_pass < 25) {
        return 1;
    }
    std::cout << "[PASS] stage284_xnu_typed_allocator_and_ro_tests (" << g_pass << " checks)\n";
    return 0;
}
