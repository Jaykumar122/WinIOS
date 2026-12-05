#include "memory/xnu_typed_allocator.h"

#include <algorithm>
#include <cstring>

namespace winios::memory {

namespace {

char granule_char(std::uint8_t g) noexcept {
    switch (g) {
        case 0u: return '0'; // Padding
        case 1u: return '1'; // Pointer
        case 2u: return '2'; // Data
        case 4u: return '4'; // Dual
        case 8u: return '8'; // PAC
        default: return 'X'; // Overlap
    }
}

std::size_t atomic_op_width(ZroAtomicOp op) noexcept {
    return static_cast<std::size_t>(static_cast<std::uint8_t>(op) & 0x0Fu);
}

} // namespace

std::uint32_t XnuTypedAllocator::summarize_type(const KtTypeDescriptor& desc) {
    if (desc.size_bytes == 0u) {
        return 1u << static_cast<std::uint32_t>(KtGranule::Padding);
    }
    const std::size_t num_granules = (desc.size_bytes + 7u) / 8u;
    std::vector<std::uint8_t> granules(num_granules, 0u);
    for (const auto& f : desc.fields) {
        if (f.size_bytes == 0u || f.offset_bytes >= desc.size_bytes) {
            continue;
        }
        const std::uint32_t end_byte = (std::min)(desc.size_bytes, f.offset_bytes + f.size_bytes);
        const std::size_t g_start = f.offset_bytes / 8u;
        const std::size_t g_end = (end_byte - 1u) / 8u;
        for (std::size_t g = g_start; g <= g_end && g < num_granules; ++g) {
            granules[g] |= static_cast<std::uint8_t>(f.granule);
        }
    }
    std::uint32_t summary = 0u;
    for (std::uint8_t g : granules) {
        summary |= (1u << (g & kKtGranuleMax));
    }
    return summary & kKtSummaryMaskTypeBits;
}

std::string XnuTypedAllocator::emit_signature(const KtTypeDescriptor& desc) {
    if (desc.size_bytes == 0u) {
        return "";
    }
    const std::size_t num_granules = (desc.size_bytes + 7u) / 8u;
    std::vector<std::uint8_t> granules(num_granules, 0u);
    for (const auto& f : desc.fields) {
        if (f.size_bytes == 0u || f.offset_bytes >= desc.size_bytes) {
            continue;
        }
        const std::uint32_t end_byte = (std::min)(desc.size_bytes, f.offset_bytes + f.size_bytes);
        const std::size_t g_start = f.offset_bytes / 8u;
        const std::size_t g_end = (end_byte - 1u) / 8u;
        for (std::size_t g = g_start; g <= g_end && g < num_granules; ++g) {
            granules[g] |= static_cast<std::uint8_t>(f.granule);
        }
    }
    std::string sig;
    sig.reserve(num_granules);
    for (std::uint8_t g : granules) {
        sig.push_back(granule_char(g));
    }
    return sig;
}

bool XnuTypedAllocator::is_data_only_summary(std::uint32_t summary) noexcept {
    const std::uint32_t bits = summary & kKtSummaryMaskTypeBits;
    return bits != 0u && (bits & ~kKtSummaryMaskData) == 0u;
}

bool XnuTypedAllocator::is_ptr_array_summary(std::uint32_t summary) noexcept {
    const std::uint32_t bits = summary & kKtSummaryMaskTypeBits;
    return bits != 0u && (bits & ~kKtSummaryMaskPtr) == 0u &&
           ((bits & ((1u << 1) | (1u << 8))) != 0u);
}

bool XnuTypedAllocator::has_overlaps_summary(std::uint32_t summary) noexcept {
    const std::uint32_t bits = summary & kKtSummaryMaskTypeBits;
    return (bits & ~kKtSummaryMaskValid) != 0u;
}

bool XnuTypedAllocator::signatures_prefix_compatible(const std::string& a, const std::string& b) noexcept {
    if (a.empty() || b.empty()) {
        return a.empty() && b.empty();
    }
    const std::size_t min_len = (std::min)(a.size(), b.size());
    return a.compare(0u, min_len, b, 0u, min_len) == 0;
}

std::uint16_t XnuTypedAllocator::jenkins_type_hash(const std::string& sig, std::uint32_t seed) noexcept {
    std::uint32_t hash = seed;
    for (unsigned char c : sig) {
        hash += c;
        hash += (hash << 10u);
        hash ^= (hash >> 6u);
    }
    hash += (hash << 3u);
    hash ^= (hash >> 11u);
    hash += (hash << 15u);
    return static_cast<std::uint16_t>((hash ^ (hash >> 16u)) & 0xFFFFu);
}

std::uint32_t XnuTypedAllocator::assign_sig_eq_class(const std::string& sig, KallocHeapId heap) {
    if (heap == KallocHeapId::DataBuffers) {
        return 0u; // Data-only views share KHEAP_DATA_BUFFERS without signature isolation.
    }
    for (const auto& entry : sig_classes_) {
        if (entry.second.first == heap && signatures_prefix_compatible(entry.first, sig)) {
            return entry.second.second;
        }
    }
    const std::uint32_t cls = next_sig_eq_class_++;
    sig_classes_.push_back({sig, {heap, cls}});
    return cls;
}

TypedAllocResult XnuTypedAllocator::register_fixed_view(const KtTypeDescriptor& desc,
                                                        std::uint32_t raw_flags,
                                                        KallocTypeView& out_view) {
    if ((raw_flags & (kKtChanged | kKtChanged2)) != (kKtChanged | kKtChanged2)) {
        return {TypedAllocStatus::InvalidViewFlags, 0u,
                "kalloc_type_view missing KT_CHANGED | KT_CHANGED2 flags"};
    }
    if (desc.size_bytes == 0u) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, 0u, "kalloc_type_view size must be > 0"};
    }

    const std::uint32_t summary = summarize_type(desc);
    const bool data_only = is_data_only_summary(summary);
    std::uint32_t adj_flags = raw_flags | kKtProcessed;
    KallocHeapId heap = KallocHeapId::Default;
    std::string sig;
    if (data_only) {
        adj_flags |= kKtDataOnly;
        heap = KallocHeapId::DataBuffers;
    } else {
        sig = emit_signature(desc);
        if (is_ptr_array_summary(summary)) {
            adj_flags |= kKtPtrArray;
        }
    }
    const std::uint16_t thash = jenkins_type_hash(sig);
    adj_flags = (adj_flags & 0x0000FFFFu) | (static_cast<std::uint32_t>(thash) << kKtHashShift);

    out_view.name = desc.name;
    out_view.flags = adj_flags;
    out_view.size_bytes = desc.size_bytes;
    out_view.summary = summary;
    out_view.signature = sig;
    out_view.type_hash = thash;
    out_view.assigned_heap = heap;
    out_view.sig_eq_class = assign_sig_eq_class(sig, heap);
    out_view.initialized = true;
    return {TypedAllocStatus::Ok, 0u, "ok"};
}

TypedAllocResult XnuTypedAllocator::register_var_view(const std::string& name,
                                                      const KtTypeDescriptor* hdr_desc,
                                                      const KtTypeDescriptor& elem_desc,
                                                      std::uint32_t raw_flags,
                                                      KallocTypeVarView& out_view) {
    if ((raw_flags & (kKtChanged | kKtChanged2)) != (kKtChanged | kKtChanged2)) {
        return {TypedAllocStatus::InvalidViewFlags, 0u,
                "kalloc_type_var_view missing KT_CHANGED | KT_CHANGED2 flags"};
    }
    if (elem_desc.size_bytes == 0u) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, 0u, "kalloc_type_var_view elem_size must be > 0"};
    }

    const std::uint32_t hdr_sum = hdr_desc ? summarize_type(*hdr_desc) : 0u;
    const std::uint32_t elem_sum = summarize_type(elem_desc);

    // KALLOC_TYPE_TRAILING_DATA_CHECK: pointer-bearing header cannot precede data-only elements.
    if (hdr_desc && !is_data_only_summary(hdr_sum) && is_data_only_summary(elem_sum)) {
        return {TypedAllocStatus::TrailingDataViolation, 0u,
                "KALLOC_TYPE_TRAILING_DATA_CHECK violated: pointer header with data-only array"};
    }

    const bool data_only = (!hdr_desc || is_data_only_summary(hdr_sum)) && is_data_only_summary(elem_sum);
    std::uint32_t adj_flags = raw_flags | kKtProcessed;
    KallocHeapId heap = KallocHeapId::Default;
    std::string hdr_sig;
    std::string elem_sig;
    if (data_only) {
        adj_flags |= kKtDataOnly;
        heap = KallocHeapId::DataBuffers;
    } else {
        hdr_sig = hdr_desc ? emit_signature(*hdr_desc) : "";
        elem_sig = emit_signature(elem_desc);
        if ((!hdr_desc || is_ptr_array_summary(hdr_sum)) && is_ptr_array_summary(elem_sum)) {
            adj_flags |= kKtPtrArray;
            heap = KallocHeapId::PtrArray;
        }
    }
    const std::string combined = hdr_sig + "|" + elem_sig;
    const std::uint16_t thash = jenkins_type_hash(combined);
    adj_flags = (adj_flags & 0x0000FFFFu) | (static_cast<std::uint32_t>(thash) << kKtHashShift);

    out_view.name = name;
    out_view.flags = adj_flags;
    out_view.hdr_size = hdr_desc ? hdr_desc->size_bytes : 0u;
    out_view.elem_size = elem_desc.size_bytes;
    out_view.hdr_summary = hdr_sum;
    out_view.elem_summary = elem_sum;
    out_view.hdr_signature = hdr_sig;
    out_view.elem_signature = elem_sig;
    out_view.type_hash = thash;
    out_view.assigned_heap = heap;
    out_view.sig_eq_class = assign_sig_eq_class(combined, heap);
    out_view.initialized = true;
    return {TypedAllocStatus::Ok, 0u, "ok"};
}

TypedAllocResult XnuTypedAllocator::kalloc_fixed(const KallocTypeView& view, bool zero_init) {
    if (!view.initialized || (view.flags & (kKtChanged | kKtChanged2)) != (kKtChanged | kKtChanged2)) {
        return {TypedAllocStatus::InvalidViewFlags, 0u, "Uninitialized or invalid kalloc_type_view"};
    }
    const std::uint64_t alloc_sz = (view.size_bytes + 15ULL) & ~15ULL;
    const std::uint64_t va = next_typed_va_;
    next_typed_va_ += alloc_sz + 16ULL;

    TypedAllocRecord rec;
    rec.va = va;
    rec.size = view.size_bytes;
    rec.heap = view.assigned_heap;
    rec.sig_eq_class = view.sig_eq_class;
    rec.is_var = false;
    rec.data.assign(view.size_bytes, zero_init ? 0u : 0xAAu);
    typed_allocs_[va] = std::move(rec);
    return {TypedAllocStatus::Ok, va, "ok"};
}

TypedAllocResult XnuTypedAllocator::kfree_fixed(const KallocTypeView& view, std::uint64_t va) {
    if (va == 0u) {
        return {TypedAllocStatus::Ok, 0u, "null free"};
    }
    auto it = typed_allocs_.find(va);
    if (it == typed_allocs_.end()) {
        return {TypedAllocStatus::UnknownAllocation, va, "kfree_type unknown VA"};
    }
    if (it->second.freed) {
        return {TypedAllocStatus::DoubleFree, va, "kfree_type double free"};
    }
    if (it->second.is_var) {
        return {TypedAllocStatus::HeapConfusion, va, "kfree_type fixed called on variable allocation"};
    }
    if (it->second.heap != view.assigned_heap) {
        return {TypedAllocStatus::HeapConfusion, va, "kfree_type heap mismatch"};
    }
    if (it->second.sig_eq_class != view.sig_eq_class) {
        return {TypedAllocStatus::SignatureMismatch, va, "kfree_type z_sig_eq type confusion detected"};
    }
    if (it->second.size != view.size_bytes) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, va, "kfree_type element size mismatch"};
    }
    it->second.freed = true;
    return {TypedAllocStatus::Ok, va, "ok"};
}

TypedAllocResult XnuTypedAllocator::kalloc_var(const KallocTypeVarView& view, std::uint64_t count, bool zero_init) {
    if (!view.initialized || (view.flags & (kKtChanged | kKtChanged2)) != (kKtChanged | kKtChanged2)) {
        return {TypedAllocStatus::InvalidViewFlags, 0u, "Uninitialized or invalid kalloc_type_var_view"};
    }
    if (count > 0x01000000ULL) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, 0u, "kalloc_type var count overflow"};
    }
    const std::uint64_t total_sz = static_cast<std::uint64_t>(view.hdr_size) +
                                   count * static_cast<std::uint64_t>(view.elem_size);
    if (total_sz == 0u || total_sz > 0x04000000ULL) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, 0u, "kalloc_type var size out of bounds"};
    }
    const std::uint64_t alloc_sz = (total_sz + 15ULL) & ~15ULL;
    const std::uint64_t va = next_typed_va_;
    next_typed_va_ += alloc_sz + 16ULL;

    TypedAllocRecord rec;
    rec.va = va;
    rec.size = total_sz;
    rec.heap = view.assigned_heap;
    rec.sig_eq_class = view.sig_eq_class;
    rec.is_var = true;
    rec.data.assign(static_cast<std::size_t>(total_sz), zero_init ? 0u : 0xAAu);
    typed_allocs_[va] = std::move(rec);
    return {TypedAllocStatus::Ok, va, "ok"};
}

TypedAllocResult XnuTypedAllocator::kfree_var(const KallocTypeVarView& view, std::uint64_t va, std::uint64_t count) {
    if (va == 0u) {
        return {TypedAllocStatus::Ok, 0u, "null free"};
    }
    auto it = typed_allocs_.find(va);
    if (it == typed_allocs_.end()) {
        return {TypedAllocStatus::UnknownAllocation, va, "kfree_type var unknown VA"};
    }
    if (it->second.freed) {
        return {TypedAllocStatus::DoubleFree, va, "kfree_type var double free"};
    }
    if (!it->second.is_var) {
        return {TypedAllocStatus::HeapConfusion, va, "kfree_type var called on fixed allocation"};
    }
    if (it->second.heap != view.assigned_heap) {
        return {TypedAllocStatus::HeapConfusion, va, "kfree_type var heap mismatch"};
    }
    if (it->second.sig_eq_class != view.sig_eq_class) {
        return {TypedAllocStatus::SignatureMismatch, va, "kfree_type var z_sig_eq mismatch"};
    }
    const std::uint64_t expected_sz = static_cast<std::uint64_t>(view.hdr_size) +
                                      count * static_cast<std::uint64_t>(view.elem_size);
    if (it->second.size != expected_sz) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, va, "kfree_type var size mismatch"};
    }
    it->second.freed = true;
    return {TypedAllocStatus::Ok, va, "ok"};
}

void XnuTypedAllocator::configure_valid_source_ranges(std::uint64_t stack_base, std::uint64_t stack_size,
                                                      std::uint64_t const_base, std::uint64_t const_size) noexcept {
    stack_base_ = stack_base;
    stack_size_ = stack_size;
    const_base_ = const_base;
    const_size_ = const_size;
}

TypedAllocResult XnuTypedAllocator::create_ro_zone(std::uint32_t zone_id, std::uint32_t elem_size) {
    if (elem_size == 0u) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, 0u, "RO zone elem_size must be > 0"};
    }
    RoZone rz;
    rz.zone_id = zone_id;
    rz.elem_size = elem_size;
    rz.base_va = next_ro_va_;
    rz.end_va = next_ro_va_;
    ro_zones_[zone_id] = rz;
    return {TypedAllocStatus::Ok, rz.base_va, "ok"};
}

TypedAllocResult XnuTypedAllocator::zalloc_ro(std::uint32_t zone_id) {
    auto zit = ro_zones_.find(zone_id);
    if (zit == ro_zones_.end()) {
        return {TypedAllocStatus::ReadOnlyViolation, 0u, "Unknown RO zone_id"};
    }
    const std::uint64_t va = next_ro_va_;
    const std::uint64_t stride = (static_cast<std::uint64_t>(zit->second.elem_size) + 15ULL) & ~15ULL;
    next_ro_va_ += stride;
    zit->second.end_va = next_ro_va_;

    RoElemRecord rec;
    rec.zone_id = zone_id;
    rec.elem_size = zit->second.elem_size;
    rec.data.assign(zit->second.elem_size, 0u);
    ro_elems_[va] = std::move(rec);
    return {TypedAllocStatus::Ok, va, "ok"};
}

TypedAllocResult XnuTypedAllocator::zfree_ro(std::uint32_t zone_id, std::uint64_t elem_va) {
    auto it = ro_elems_.find(elem_va);
    if (it == ro_elems_.end() || it->second.freed) {
        return {TypedAllocStatus::UnknownAllocation, elem_va, "zfree_ro invalid or double free"};
    }
    if (it->second.zone_id != zone_id) {
        return {TypedAllocStatus::ReadOnlyViolation, elem_va, "zfree_ro zone_require_ro mismatch"};
    }
    it->second.freed = true;
    return {TypedAllocStatus::Ok, elem_va, "ok"};
}

TypedAllocResult XnuTypedAllocator::zone_require_ro(std::uint32_t zone_id, std::uint64_t elem_va) const {
    auto it = ro_elems_.find(elem_va);
    if (it == ro_elems_.end() || it->second.freed) {
        return {TypedAllocStatus::UnknownAllocation, elem_va, "zone_require_ro element not active"};
    }
    if (it->second.zone_id != zone_id) {
        return {TypedAllocStatus::ReadOnlyViolation, elem_va, "zone_require_ro zone_id mismatch"};
    }
    return {TypedAllocStatus::Ok, elem_va, "ok"};
}

TypedAllocResult XnuTypedAllocator::check_guest_store(std::uint64_t va) const {
    for (const auto& [va_start, rec] : ro_elems_) {
        if (!rec.freed && va >= va_start && va < va_start + rec.elem_size) {
            return {TypedAllocStatus::ReadOnlyViolation, va,
                    "EL1 direct store to ZC_READONLY page blocked"};
        }
    }
    return {TypedAllocStatus::Ok, va, "ok"};
}

bool XnuTypedAllocator::is_valid_ro_source(std::uint32_t zone_id, std::uint64_t src_va, std::size_t size) const noexcept {
    if (size == 0u) return true;
    if (src_va >= stack_base_ && src_va + size <= stack_base_ + stack_size_) {
        return true;
    }
    if (src_va >= const_base_ && src_va + size <= const_base_ + const_size_) {
        return true;
    }
    for (const auto& [eva, rec] : ro_elems_) {
        if (!rec.freed && rec.zone_id == zone_id && src_va >= eva && src_va + size <= eva + rec.elem_size) {
            return true;
        }
    }
    return false;
}

TypedAllocResult XnuTypedAllocator::zalloc_ro_mut(std::uint32_t zone_id,
                                                  std::uint64_t elem_va,
                                                  std::uint32_t field_offset,
                                                  std::uint64_t src_va,
                                                  const void* src_bytes,
                                                  std::size_t size) {
    const auto req = zone_require_ro(zone_id, elem_va);
    if (!req.is_ok()) {
        return req;
    }
    auto& rec = ro_elems_.at(elem_va);
    if (static_cast<std::uint64_t>(field_offset) + size > rec.elem_size) {
        return {TypedAllocStatus::BoundsExceeded, elem_va, "zalloc_ro_mut field bounds exceeded"};
    }
    if (!src_bytes && size > 0u) {
        return {TypedAllocStatus::InvalidSourceOrigin, src_va, "zalloc_ro_mut null source buffer"};
    }
    if (!is_valid_ro_source(zone_id, src_va, size)) {
        return {TypedAllocStatus::InvalidSourceOrigin, src_va,
                "zalloc_ro_mut_validate_src rejected untrusted source VA"};
    }
    if (size > 0u) {
        std::memcpy(rec.data.data() + field_offset, src_bytes, size);
    }
    return {TypedAllocStatus::Ok, elem_va + field_offset, "ok"};
}

TypedAllocResult XnuTypedAllocator::zalloc_ro_mut_atomic(std::uint32_t zone_id,
                                                         std::uint64_t elem_va,
                                                         std::uint32_t field_offset,
                                                         ZroAtomicOp op,
                                                         std::uint64_t value,
                                                         std::uint64_t& out_prev_or_new) {
    const auto req = zone_require_ro(zone_id, elem_va);
    if (!req.is_ok()) {
        return req;
    }
    const std::size_t width = atomic_op_width(op);
    if (width != 1u && width != 2u && width != 4u && width != 8u) {
        return {TypedAllocStatus::InvalidSizeOrAlignment, elem_va, "Invalid atomic width"};
    }
    auto& rec = ro_elems_.at(elem_va);
    if (static_cast<std::uint64_t>(field_offset) + width > rec.elem_size ||
        (field_offset & (width - 1u)) != 0u) {
        return {TypedAllocStatus::BoundsExceeded, elem_va, "zalloc_ro_mut_atomic bounds or alignment error"};
    }
    std::uint64_t cur = 0u;
    for (std::size_t i = 0; i < width; ++i) {
        cur |= static_cast<std::uint64_t>(rec.data[field_offset + i]) << (i * 8u);
    }
    const std::uint8_t kind = static_cast<std::uint8_t>(op) >> 4u;
    std::uint64_t next = cur;
    switch (kind) {
        case 0u: next = cur | value; break;
        case 1u: next = cur ^ value; break;
        case 2u: next = cur & value; break;
        case 3u: next = cur + value; break;
        case 4u: next = value;       break;
        default: return {TypedAllocStatus::InvalidSizeOrAlignment, elem_va, "Unknown atomic op"};
    }
    const std::uint64_t mask = (width == 8u) ? ~0ULL : ((1ULL << (width * 8u)) - 1ULL);
    next &= mask;
    for (std::size_t i = 0; i < width; ++i) {
        rec.data[field_offset + i] = static_cast<std::uint8_t>((next >> (i * 8u)) & 0xFFu);
    }
    out_prev_or_new = (kind == 4u) ? cur : next;
    return {TypedAllocStatus::Ok, elem_va + field_offset, "ok"};
}

TypedAllocResult XnuTypedAllocator::zalloc_ro_clear(std::uint32_t zone_id,
                                                    std::uint64_t elem_va,
                                                    std::uint32_t field_offset,
                                                    std::size_t size) {
    const auto req = zone_require_ro(zone_id, elem_va);
    if (!req.is_ok()) {
        return req;
    }
    auto& rec = ro_elems_.at(elem_va);
    if (static_cast<std::uint64_t>(field_offset) + size > rec.elem_size) {
        return {TypedAllocStatus::BoundsExceeded, elem_va, "zalloc_ro_clear bounds exceeded"};
    }
    std::memset(rec.data.data() + field_offset, 0, size);
    return {TypedAllocStatus::Ok, elem_va + field_offset, "ok"};
}

bool XnuTypedAllocator::read_ro_bytes(std::uint64_t elem_va, std::uint32_t offset, void* out, std::size_t size) const {
    auto it = ro_elems_.find(elem_va);
    if (it == ro_elems_.end() || it->second.freed || !out) {
        return false;
    }
    if (static_cast<std::uint64_t>(offset) + size > it->second.elem_size) {
        return false;
    }
    if (size > 0u) {
        std::memcpy(out, it->second.data.data() + offset, size);
    }
    return true;
}

std::size_t XnuTypedAllocator::active_typed_allocations() const noexcept {
    std::size_t n = 0;
    for (const auto& [_, r] : typed_allocs_) {
        if (!r.freed) ++n;
    }
    return n;
}

std::size_t XnuTypedAllocator::active_ro_allocations() const noexcept {
    std::size_t n = 0;
    for (const auto& [_, r] : ro_elems_) {
        if (!r.freed) ++n;
    }
    return n;
}

} // namespace winios::memory
