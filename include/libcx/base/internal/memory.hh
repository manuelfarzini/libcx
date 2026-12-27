/** @file libcx/base/internal/memory.hh **/

#ifndef CX_BASE_MEMORY_INTERN_HH
#define CX_BASE_MEMORY_INTERN_HH

#include "libcx/base/prelude.hh"

namespace cx {

#if CX__NEON
using _MemCopyLane = uint8x16_t;
#elif CX__SSE2
using _MemCopyLane = __m128i_u;
#else
struct _MemCopyLane
{
    u8 bytes[16];
};
#endif
static_assert(size_of(_MemCopyLane) == 16);

// Scalar transfers through local words need neither alignment nor an aliasing cast.
template<typename Word>
cx_inline fn _mem_copy_load(u8 const* src) noexce -> Word
{
#if CX__NEON
    if constexpr (size_of(Word) == 16) {
        return vld1q_u8(src);
    }
#elif CX__SSE2
    if constexpr (size_of(Word) == 16) {
        return _mm_loadu_si128(cast(_MemCopyLane const*, src));
    }
#endif
    Word word;
    ::memcpy(&word, src, size_of(Word));
    return word;
}

template<typename Word>
cx_inline fn _mem_copy_store(byteptr dst, Word word) noexce -> void
{
#if CX__NEON
    if constexpr (size_of(Word) == 16) {
        vst1q_u8(dst, word);
        return;
    }
#elif CX__SSE2
    if constexpr (size_of(Word) == 16) {
        _mm_storeu_si128(cast(_MemCopyLane*, dst), word);
        return;
    }
#endif
    ::memcpy(dst, &word, size_of(Word));
}

template<typename Word, ssize... indices>
cx_inline fn _mem_copy_ends(byteptr dst, u8 const* src, ssize size) noexce -> void
{
    cons ssize width = size_of(Word);
    ssize offset = size - size_of...(indices) * width;
    Word head[]{_mem_copy_load<Word>(src + indices * width)...};
    Word tail[]{_mem_copy_load<Word>(src + offset + indices * width)...};
    (_mem_copy_store(dst + indices * width, head[indices]), ...);
    (_mem_copy_store(dst + offset + indices * width, tail[indices]), ...);
}

cx_inline fn _mem_copy_small(byteptr dst, u8 const* src, ssize size) noexce -> void
{
    // Load both ends before writing either one, as in Odin's small-copy lowering.
    if (size > 64) {
        _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3>(dst, src, size);
    } else if (size > 32) {
        _mem_copy_ends<_MemCopyLane, 0, 1>(dst, src, size);
    } else if (size > 16) {
        _mem_copy_ends<_MemCopyLane, 0>(dst, src, size);
    } else if (size >= 8) {
        _mem_copy_ends<u64, 0>(dst, src, size);
    } else if (size >= 4) {
        _mem_copy_ends<u32, 0>(dst, src, size);
    } else {
        ssize mid = ssize(usize(size) / 2);
        u8 first = src[0];
        u8 middle = src[mid];
        u8 last = src[size - 1];
        dst[0] = first;
        dst[mid] = middle;
        dst[size - 1] = last;
    }
}

cx_inline fn _mem_copy_block(byteptr dst, u8 const* src) noexce -> void
{
    _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3>(dst, src, 128);
}

template<bool four_words>
cx_inline fn _mem_copy_shift_short(byteptr to, u8 const* from, ssize size) noexce -> void
{
    if (size >= 8) {
        if constexpr (four_words) {
            // Four words cover 8–32 bytes. Clamp the inside pair to the range.
            ssize end = size - size_of(u64);
            ssize step = min2(end, size_of(u64));
            auto a = _mem_copy_load<u64>(from);
            auto b = _mem_copy_load<u64>(from + step);
            auto c = _mem_copy_load<u64>(from + end - step);
            auto d = _mem_copy_load<u64>(from + end);
            _mem_copy_store(to, a);
            _mem_copy_store(to + step, b);
            _mem_copy_store(to + end - step, c);
            _mem_copy_store(to + end, d);
        } else {
            _mem_copy_ends<u64, 0>(to, from, size);
        }
    } else if (size >= 4) {
        _mem_copy_ends<u32, 0>(to, from, size);
    } else if (size >= 2) {
        _mem_copy_ends<u16, 0>(to, from, size);
    } else if (size == 1) {
        *to = *from;
    }
}

// For copies above 192 B with a short displacement, save one edge around the block loop.
cx_inline fn _mem_copy_shift_large(byteptr to, u8 const* from, ssize size) noexce -> void
{
    if (size > 256) {
        if (to == from) {
            return;
        }

        // Save the unaligned edge before any overlapping store. Writing the entire lane
        // last avoids a separate dispatch for the 0–15 bytes skipped by alignment.
        cons ssize width = size_of(_MemCopyLane);
        cons uptr mask = width - 1;
        _MemCopyLane edge;
        byteptr edge_dst;
        uptr delta = uptr(to) - uptr(from);
        if (delta < uptr(size)) {
            edge_dst = to + size - width;
            edge = _mem_copy_load<_MemCopyLane>(from + size - width);
            size -= ssize(uptr(to + size) & mask);
            if (delta >= 64) {
                // Each 64 B step is disjoint even though the entire suffix overlaps.
                while (size > 256) {
                    size -= 64;
                    _mem_copy_ends<_MemCopyLane, 0, 1>(to + size, from + size, 64);
                }
            } else {
                while (size > 256) {
                    size -= 128;
                    _mem_copy_block(to + size, from + size);
                }
            }
        } else {
            edge_dst = to;
            edge = _mem_copy_load<_MemCopyLane>(from);
            ssize head = ssize(-uptr(to) & mask);
            to += head;
            from += head;
            size -= head;
            while (size > 256) {
                _mem_copy_block(to, from);
                to += 128;
                from += 128;
                size -= 128;
            }
        }
        // Both directions leave 129–256 bytes. Load both ends before committing either.
        _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4, 5, 6, 7>(to, from, size);
        _mem_copy_store(edge_dst, edge);
        return;
    }

    _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4, 5, 6, 7>(to, from, size);
}

// The interior has an odd number of lanes at its widest. Save the last one separately.
template<ssize... indices>
cx_inline fn _mem_copy_body(byteptr dst, u8 const* src, ssize size) noexce -> void
{
    cons ssize width = size_of(_MemCopyLane);
    auto last = _mem_copy_load<_MemCopyLane>(src + size - width);
    _mem_copy_ends<_MemCopyLane, indices...>(dst, src, size - width);
    _mem_copy_store(dst + size - width, last);
}

// General copies above 64 B retain the alignment-aware dispatch.
cx_inline fn _mem_copy_large(byteptr to, u8 const* from, ssize size) noexce -> void
{
    auto dst = to;
    cons ssize width = size_of(_MemCopyLane);
    cons uptr mask = width - 1;
    if (size <= 256) {
        if (size <= 96) {
            _mem_copy_ends<_MemCopyLane, 0, 1, 2>(to, from, size);
        } else if (size <= 128) {
            _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3>(to, from, size);
        } else if (uptr(to) & (size_of(u64) - 1)) {
            // Each edge covers 1–16 bytes outside the aligned interior. For 129–160 B
            // one nine-lane copy covers all three possible interiors (112, 128, 144 B).
            auto first = _mem_copy_load<_MemCopyLane>(from);
            auto last = _mem_copy_load<_MemCopyLane>(from + size - width);
            ssize head = width - ssize(uptr(to) & mask);
            ssize body = (size - head - 1) & -width;
            to += head;
            from += head;
            if (size <= 160) {
                _mem_copy_body<0, 1, 2, 3>(to, from, body);
            } else if (size <= 192) {
                _mem_copy_body<0, 1, 2, 3, 4>(to, from, body);
            } else if (size <= 224) {
                _mem_copy_body<0, 1, 2, 3, 4, 5>(to, from, body);
            } else {
                _mem_copy_body<0, 1, 2, 3, 4, 5, 6>(to, from, body);
            }
            _mem_copy_store(dst, first);
            _mem_copy_store(dst + size - width, last);
        } else if (size <= 160) {
            _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4>(to, from, size);
        } else if (size <= 192) {
            _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4, 5>(to, from, size);
        } else {
            _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4, 5, 6, 7>(to, from, size);
        }
        return;
    }
    if (to == from) {
        return;
    }

    // Only an overlapping right shift needs to walk backwards.
    if (uptr(to) - uptr(from) < uptr(size)) {
        ssize tail = ssize(uptr(to + size) & mask);
        if (tail) {
            size -= tail;
            _mem_copy_small(to + size, from + size, tail);
        }
        auto write_end = to + size;
        auto read_end = from + size;
        do {
            write_end -= 128;
            read_end -= 128;
            _mem_copy_block(write_end, read_end);
            size -= 128;
        } while (size >= 128);
        if (size) {
            _mem_copy_small(to, from, size);
        }
        return;
    }

    // Right overlap returned above. Rule out left overlap before using the system copy.
    ssize threshold = (uptr(to) & mask) ? 4096 : 32 * 1024;
    if (size >= threshold && uptr(from) - uptr(to) >= uptr(size)) {
        ::memcpy(to, from, usize(size));
        return;
    }

    // Whole blocks need neither saved edges nor a separate tail.
    if (!(size & 127) && !(uptr(to) & mask)) {
        do {
            _mem_copy_block(to, from);
            to += 128;
            from += 128;
            size -= 128;
        } while (size);
        return;
    }

    // Save both edges before an overlapping store can clobber either source lane.
    auto first = _mem_copy_load<_MemCopyLane>(from);
    auto last = _mem_copy_load<_MemCopyLane>(from + size - width);
    auto end = to + size;
    ssize head = ssize(-uptr(to) & mask);
    ssize tail = ssize(uptr(end) & mask);
    to += head;
    from += head;
    size -= head + tail;
    while (size > 256) {
        _mem_copy_block(to, from);
        to += 128;
        from += 128;
        size -= 128;
    }
    // The loop leaves 129–256 bytes, with both ends aligned.
    _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4, 5, 6, 7>(to, from, size);
    _mem_copy_store(dst, first);
    _mem_copy_store(end - width, last);
}

cx_inline fn _mem_copy_bytes(byteptr to, u8 const* from, ssize size) noexce -> void
{
    cons ssize width = size_of(_MemCopyLane);
    uptr delta = uptr(to) - uptr(from);
    // Both paths allow overlap. Fold the shift test at the call site.
    bool shift = __builtin_constant_p(delta) && delta + 128 <= 256 && !__builtin_constant_p(size);
    if (shift) {
        if (size > 192) {
            // Two 128 B ends, with one saved edge around the directional loop above 256 B.
            _mem_copy_shift_large(to, from, size);
        } else if (delta + 1 <= 2 && size <= 32) {
            // Keep the four-word path through 32 B for single-byte edits.
            _mem_copy_shift_short<true>(to, from, size);
        } else if (size < 16) {
            _mem_copy_shift_short<false>(to, from, size);
        } else if ((delta == 8 || delta == uptr(-8)) && size >= 48) {
            // Four 48 B blocks cover 48–192 B for word shifts. Clamp the inner pair.
            ssize end = size - 48;
            ssize step = min2(end, ssize(48));
            auto a = _mem_copy_load<_MemCopyLane>(from + step);
            auto b = _mem_copy_load<_MemCopyLane>(from + step + width);
            auto c = _mem_copy_load<_MemCopyLane>(from + step + 2 * width);
            auto d = _mem_copy_load<_MemCopyLane>(from + end - step);
            auto e = _mem_copy_load<_MemCopyLane>(from + end - step + width);
            auto f = _mem_copy_load<_MemCopyLane>(from + end - step + 2 * width);
            _mem_copy_ends<_MemCopyLane, 0, 1, 2>(to, from, size);
            _mem_copy_store(to + step, a);
            _mem_copy_store(to + step + width, b);
            _mem_copy_store(to + step + 2 * width, c);
            _mem_copy_store(to + end - step, d);
            _mem_copy_store(to + end - step + width, e);
            _mem_copy_store(to + end - step + 2 * width, f);
        } else if (size <= 96) {
            // Three pairs cover 16–96 B. Below 32 B each pair is just the two ends.
            ssize end = size - width;
            ssize step = min2(end, width);
            ssize mid = (end - step) / 2;
            auto a = _mem_copy_load<_MemCopyLane>(from + step);
            auto b = _mem_copy_load<_MemCopyLane>(from + mid);
            auto c = _mem_copy_load<_MemCopyLane>(from + mid + step);
            auto d = _mem_copy_load<_MemCopyLane>(from + end - step);
            _mem_copy_ends<_MemCopyLane, 0>(to, from, size);
            _mem_copy_store(to + step, a);
            _mem_copy_store(to + mid, b);
            _mem_copy_store(to + mid + step, c);
            _mem_copy_store(to + end - step, d);
        } else if (delta & (size_of(u64) - 1)) {
            // Align the interior. For 97–192 B it spans 80–176 B:
            // two 80 B ends suffice except at 176 B, where the middle lane fills the gap.
            auto first = _mem_copy_load<_MemCopyLane>(from);
            auto last = _mem_copy_load<_MemCopyLane>(from + size - width);
            ssize head = width - ssize(uptr(to) & (width - 1));
            ssize body = (size - head - 1) & -width;
            ssize mid = head + (body - width) / 2;
            auto center = _mem_copy_load<_MemCopyLane>(from + mid);
            _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4>(to + head, from + head, body);
            _mem_copy_store(to + mid, center);
            _mem_copy_store(to, first);
            _mem_copy_store(to + size - width, last);
        } else {
            _mem_copy_ends<_MemCopyLane, 0, 1, 2, 3, 4, 5>(to, from, size);
        }
        return;
    }

    // For a runtime displacement three words cover 8–24 B, including overlapping ends.
    if (size >= 8 && size <= 24) {
        ssize mid = (size - 8) / 2;
        auto center = _mem_copy_load<u64>(from + mid);
        _mem_copy_ends<u64, 0>(to, from, size);
        _mem_copy_store(to + mid, center);
        return;
    }
    if (size <= 64) {
        if (size > 32) {
            _mem_copy_ends<_MemCopyLane, 0, 1>(to, from, size);
        } else if (size > 24) {
            _mem_copy_ends<_MemCopyLane, 0>(to, from, size);
        } else if (size >= 2 && size < 4) {
            _mem_copy_ends<u16, 0>(to, from, size);
        } else if (size >= 4) {
            _mem_copy_ends<u32, 0>(to, from, size);
        } else if (size == 1) {
            *to = *from;
        }
        return;
    }
    _mem_copy_large(to, from, size);
}

}       // namespace cx
#endif  // CX_BASE_MEMORY_INTERN_HH
