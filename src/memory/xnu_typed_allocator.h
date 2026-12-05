#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "memory/memory.h"

namespace winios::memory {

// XNU kalloc_type 8-byte granule classifications (osfmk/kern/kalloc.h).
enum class KtGranule : std::uint8_t {
    Padding = 0u,
    Pointer = 1u,
    Data    = 2u,
    Dual    = 4u,
    Pac     = 8u,
};

inline constexpr std::uint32_t kKtGranuleMax          = 0xFu;
inline constexpr std::uint32_t kKtSummaryMaskTypeBits = 0x0000FFFFu;
inline constexpr std::uint32_t kKtSummaryMaskData     = (1u << 0) | (1u << 2);
inline constexpr std::uint32_t kKtSummaryMaskPtr      = (1u << 0) | (1u << 1) | (1u << 8);
inline constexpr std::uint32_t kKtSummaryMaskValid    = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 4) | (1u << 8);

// XNU kalloc_type_flags_t (osfmk/kern/kalloc.h).
inline constexpr std::uint32_t kKtDefault    = 0x0001u;
inline constexpr std::uint32_t kKtPrivAcct   = 0x0002u;
inline constexpr std::uint32_t kKtSharedAcct = 0x0004u;
inline constexpr std::uint32_t kKtDataOnly   = 0x0008u;
inline constexpr std::uint32_t kKtVm         = 0x0010u;
inline constexpr std::uint32_t kKtChanged    = 0x0020u;
inline constexpr std::uint32_t kKtChanged2   = 0x0040u;
inline constexpr std::uint32_t kKtPtrArray   = 0x0080u;
inline constexpr std::uint32_t kKtNoshared   = 0x2000u;
inline constexpr std::uint32_t kKtSlid       = 0x4000u;
inline constexpr std::uint32_t kKtProcessed  = 0x8000u;
inline constexpr std::uint32_t kKtHashShift  = 16u;

enum class KallocHeapId : std::uint8_t {
    Default     = 0,
    DataBuffers = 1,
    Kext        = 2,
    PtrArray    = 3,
};

enum class ZroAtomicOp : std::uint8_t {
    Or8   = 0x01, Or16   = 0x02, Or32   = 0x04, Or64   = 0x08,
    Xor8  = 0x11, Xor16  = 0x12, Xor32  = 0x14, Xor64  = 0x18,
    And8  = 0x21, And16  = 0x22, And32  = 0x24, And64  = 0x28,
    Add8  = 0x31, Add16  = 0x32, Add32  = 0x34, Add64  = 0x38,
    Xchg8 = 0x41, Xchg16 = 0x42, Xchg32 = 0x44, Xchg64 = 0x48,
};

struct KtFieldDescriptor {
    std::uint32_t offset_bytes{0};
    std::uint32_t size_bytes{0};
    KtGranule     granule{KtGranule::Data};
};

struct KtTypeDescriptor {
    std::string name;
    std::uint32_t size_bytes{0};
    std::uint32_t align_bytes{8};
    std::vector<KtFieldDescriptor> fields;
};

struct KallocTypeView {
    std::string   name;
    std::uint32_t flags{0};
    std::uint32_t size_bytes{0};
    std::uint32_t summary{0};
    std::string   signature;
    std::uint16_t type_hash{0};
    KallocHeapId  assigned_heap{KallocHeapId::Default};
    std::uint32_t sig_eq_class{0};
    bool          initialized{false};
};

struct KallocTypeVarView {
    std::string   name;
    std::uint32_t flags{0};
    std::uint32_t hdr_size{0};
    std::uint32_t elem_size{0};
    std::uint32_t hdr_summary{0};
    std::uint32_t elem_summary{0};
    std::string   hdr_signature;
    std::string   elem_signature;
    std::uint16_t type_hash{0};
    KallocHeapId  assigned_heap{KallocHeapId::Default};
    std::uint32_t sig_eq_class{0};
    bool          initialized{false};
};

enum class TypedAllocStatus {
    Ok,
    InvalidViewFlags,
    InvalidSizeOrAlignment,
    TrailingDataViolation,
    SignatureMismatch,
    HeapConfusion,
    UnknownAllocation,
    DoubleFree,
    OutOfMemory,
    ReadOnlyViolation,
    InvalidSourceOrigin,
    BoundsExceeded,
};

struct TypedAllocResult {
    TypedAllocStatus status{TypedAllocStatus::Ok};
    std::uint64_t    va{0};
    std::string      message;

    [[nodiscard]] bool is_ok() const noexcept { return status == TypedAllocStatus::Ok; }
};

// Faithful C++20 model of XNU's kalloc_type granule summarizer, signature equivalence
// segregation, Jenkins KT_HASH, and zalloc_ro / zalloc_ro_mut enforcement.
class XnuTypedAllocator {
public:
    static constexpr std::uint64_t kDefaultTypedBaseVa = 0xFFFFFF8010000000ULL;
    static constexpr std::uint64_t kDefaultRoBaseVa    = 0xFFFFFF8020000000ULL;
    static constexpr std::uint64_t kDefaultStackBase   = 0xFFFFFF8030000000ULL;
    static constexpr std::uint64_t kDefaultStackSize   = 0x00010000ULL; // 64 KiB
    static constexpr std::uint64_t kDefaultConstBase   = 0xFFFFFF8040000000ULL;
    static constexpr std::uint64_t kDefaultConstSize   = 0x00010000ULL;

    XnuTypedAllocator() = default;

    // 1. Granule summarization & signature engine
    [[nodiscard]] static std::uint32_t summarize_type(const KtTypeDescriptor& desc);
    [[nodiscard]] static std::string emit_signature(const KtTypeDescriptor& desc);
    [[nodiscard]] static bool is_data_only_summary(std::uint32_t summary) noexcept;
    [[nodiscard]] static bool is_ptr_array_summary(std::uint32_t summary) noexcept;
    [[nodiscard]] static bool has_overlaps_summary(std::uint32_t summary) noexcept;
    [[nodiscard]] static bool signatures_prefix_compatible(const std::string& a, const std::string& b) noexcept;
    [[nodiscard]] static std::uint16_t jenkins_type_hash(const std::string& sig, std::uint32_t seed = 0x9E3779B9u) noexcept;

    // 2. View registration & prefix-collapsible equivalence assignment
    [[nodiscard]] TypedAllocResult register_fixed_view(const KtTypeDescriptor& desc,
                                                       std::uint32_t raw_flags,
                                                       KallocTypeView& out_view);
    [[nodiscard]] TypedAllocResult register_var_view(const std::string& name,
                                                     const KtTypeDescriptor* hdr_desc,
                                                     const KtTypeDescriptor& elem_desc,
                                                     std::uint32_t raw_flags,
                                                     KallocTypeVarView& out_view);

    // 3. Typed allocation & fail-closed deallocation
    [[nodiscard]] TypedAllocResult kalloc_fixed(const KallocTypeView& view, bool zero_init = true);
    [[nodiscard]] TypedAllocResult kfree_fixed(const KallocTypeView& view, std::uint64_t va);
    [[nodiscard]] TypedAllocResult kalloc_var(const KallocTypeVarView& view, std::uint64_t count, bool zero_init = true);
    [[nodiscard]] TypedAllocResult kfree_var(const KallocTypeVarView& view, std::uint64_t va, std::uint64_t count);

    // 4. Read-only zone (zalloc_ro / zalloc_ro_mut / zalloc_ro_clear) enforcement
    void configure_valid_source_ranges(std::uint64_t stack_base, std::uint64_t stack_size,
                                       std::uint64_t const_base, std::uint64_t const_size) noexcept;
    [[nodiscard]] TypedAllocResult create_ro_zone(std::uint32_t zone_id, std::uint32_t elem_size);
    [[nodiscard]] TypedAllocResult zalloc_ro(std::uint32_t zone_id);
    [[nodiscard]] TypedAllocResult zfree_ro(std::uint32_t zone_id, std::uint64_t elem_va);
    [[nodiscard]] TypedAllocResult zone_require_ro(std::uint32_t zone_id, std::uint64_t elem_va) const;

    // Guest direct store guard: EL1 normal stores to RO-zone VAs always fail.
    [[nodiscard]] TypedAllocResult check_guest_store(std::uint64_t va) const;

    // Validated PPL-equivalent RO mutation (source must be kernel stack, const, or same RO zone).
    [[nodiscard]] TypedAllocResult zalloc_ro_mut(std::uint32_t zone_id,
                                                 std::uint64_t elem_va,
                                                 std::uint32_t field_offset,
                                                 std::uint64_t src_va,
                                                 const void* src_bytes,
                                                 std::size_t size);

    [[nodiscard]] TypedAllocResult zalloc_ro_mut_atomic(std::uint32_t zone_id,
                                                        std::uint64_t elem_va,
                                                        std::uint32_t field_offset,
                                                        ZroAtomicOp op,
                                                        std::uint64_t value,
                                                        std::uint64_t& out_prev_or_new);

    [[nodiscard]] TypedAllocResult zalloc_ro_clear(std::uint32_t zone_id,
                                                   std::uint64_t elem_va,
                                                   std::uint32_t field_offset,
                                                   std::size_t size);

    [[nodiscard]] bool read_ro_bytes(std::uint64_t elem_va, std::uint32_t offset, void* out, std::size_t size) const;
    [[nodiscard]] std::size_t active_typed_allocations() const noexcept;
    [[nodiscard]] std::size_t active_ro_allocations() const noexcept;

private:
    struct TypedAllocRecord {
        std::uint64_t va{0};
        std::uint64_t size{0};
        KallocHeapId  heap{KallocHeapId::Default};
        std::uint32_t sig_eq_class{0};
        bool          is_var{false};
        bool          freed{false};
        std::vector<std::uint8_t> data;
    };

    struct RoZone {
        std::uint32_t zone_id{0};
        std::uint32_t elem_size{0};
        std::uint64_t base_va{0};
        std::uint64_t end_va{0};
    };

    struct RoElemRecord {
        std::uint32_t zone_id{0};
        std::uint32_t elem_size{0};
        bool          freed{false};
        std::vector<std::uint8_t> data;
    };

    std::uint32_t assign_sig_eq_class(const std::string& sig, KallocHeapId heap);
    bool is_valid_ro_source(std::uint32_t zone_id, std::uint64_t src_va, std::size_t size) const noexcept;

    std::uint64_t next_typed_va_{kDefaultTypedBaseVa};
    std::uint64_t next_ro_va_{kDefaultRoBaseVa};
    std::uint64_t stack_base_{kDefaultStackBase};
    std::uint64_t stack_size_{kDefaultStackSize};
    std::uint64_t const_base_{kDefaultConstBase};
    std::uint64_t const_size_{kDefaultConstSize};

    std::uint32_t next_sig_eq_class_{1};
    std::vector<std::pair<std::string, std::pair<KallocHeapId, std::uint32_t>>> sig_classes_;
    std::unordered_map<std::uint64_t, TypedAllocRecord> typed_allocs_;
    std::map<std::uint32_t, RoZone> ro_zones_;
    std::unordered_map<std::uint64_t, RoElemRecord> ro_elems_;
};

} // namespace winios::memory
