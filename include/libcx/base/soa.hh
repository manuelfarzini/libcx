/** @file libcx/base/soa.hh **/

#ifndef CX_BASE_SOA_HH
#define CX_BASE_SOA_HH

#include "libcx/base/allocator.hh"
#include "libcx/base/array.hh"
#include "libcx/base/bit_set.hh"
#include "libcx/base/concept.hh"
#include "libcx/base/context.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/slice.hh"
#include "libcx/base/trait.hh"
#include "libcx/base/tuple.hh"

namespace cx {

// Adapted from Odin's core_builtin_soa.odin and types.cpp. See LICENSE.txt.

template<typename T, T... I>
struct SoaIndices {};

template<ssize K>
using SoaIndexSeq = __make_integer_seq<SoaIndices, ssize, K>;

template<ssize K>
struct SoaLayout
{
    array_static<ssize, K>  offsets;
    ssize                   size;
    ssize                   align;
};

/**
    Computes the column offsets and allocation extent, or a negative size on overflow.
    Allocated columns share the maximum field alignment. Inline columns use their own.
**/
template<typename... Ts>
cons fn _soa_layout(ssize count, bool fixed = false) noexce -> SoaLayout<size_of...(Ts)>
{
    cx_assert(count >= 0);
    cons ssize sizes[]{size_of(Ts)...};
    cons ssize aligns[]{align_of(Ts)...};
    cons ssize k = size_of...(Ts);
    cons ssize period = 4096;
    cons ssize slot = 128;
    SoaLayout<k> layout{};
    ((layout.align = max2(layout.align, align_of(Ts))), ...);
    if (!count) {
        return layout;
    }

    // Bound each column before narrowing, including the final alignment rounding.
    using Wide = __uint128_t;
    Wide total = 0;
    for (ssize i = 0; i < k; i += 1) {
        ssize align = fixed ? aligns[i] : layout.align;
        Wide mask = Wide(align - 1);
        Wide start = (total + mask) & ~mask;
        Wide offset = start;
        Wide size = Wide(count) * sizes[i];
        Wide step = Wide(max2(align, slot));

        // Avoid L1 set conflicts without changing field order or the requested capacity.
        // Each move can introduce a conflict with a column already visited.
        for (ssize j = 0; j < i && i < period / slot; j += 1) {
            Wide apart = offset - layout.offsets[j];
            Wide residue = apart % period;
            if (apart >= period - slot && (residue < slot || residue > period - slot)) {
                offset = (offset + step) & ~(step - 1);
                if (offset - start > size || offset - start > period) {
                    offset = start;
                    break;
                }
                j = -1;
            }
        }
        total = offset + size;
        if (total > Wide(MAX_SSIZE)) {
            layout.size = -1;
            return layout;
        }
        layout.offsets[i] = ssize(offset);
    }
    Wide mask = Wide(layout.align - 1);
    total = (total + mask) & ~mask;
    layout.size = total <= Wide(MAX_SSIZE) ? ssize(total) : -1;
    return layout;
}

// Leading padding belongs to the field being staggered. Trailing padding on the previous
// field would be rounded up to that field's alignment, which can exceed the stagger step.
template<PassiveType T, ssize N, ssize P>
struct SoaColumn
{
    u8                  padding[P];
    array_static<T, N>  buf;
};

template<PassiveType T, ssize N>
struct SoaColumn<T, N, 0>
{
    array_static<T, N> buf;
};

template<ssize N, typename... Ts>
comp fn _soa_padding() noexce -> array_static<ssize, size_of...(Ts)>
{
    cons auto layout = _soa_layout<Ts...>(N, true);
    static_assert(layout.size >= 0, "soa_static layout exceeds MAX_SSIZE");
    cons ssize sizes[]{size_of(Ts)...};
    cons ssize aligns[]{align_of(Ts)...};
    array_static<ssize, size_of...(Ts)> padding{};
    ssize end = 0;
    for (ssize i = 0; i < size_of...(Ts); i += 1) {
        padding[i] = layout.offsets[i] - align_up(end, aligns[i]);
        end = layout.offsets[i] + N * sizes[i];
    }
    return padding;
}

template<ssize N, typename... Ts, ssize... I>
comp fn _soa_columns(SoaIndices<ssize, I...>) noexce -> auto
{
    cons auto padding = _soa_padding<N, Ts...>();
    using Columns = tuple<SoaColumn<Ts, N, padding[I]>...>;
    static_assert(size_of(Columns) == _soa_layout<Ts...>(N, true).size);
    return Columns{};
}

/**
    One shared allocation with a typed pointer per column. `ptrs.e00` is its base.
    @inv
    - `0 <= len <= cap`. All pointers are null exactly when `cap` is zero.
    @inf
    - Copying the descriptor aliases the allocation. Release it once with `cx_delete`.
    - Any capacity change can invalidate all views, even if the base address is unchanged.
**/
template<StorageType... Ts> with (size_of...(Ts) >= 1 && size_of...(Ts) <= 32)
struct soa
{
    using Elem = tuple<Ts...>;
    using Size = ssize;
    glob cons ssize column_count = size_of...(Ts);

    tuple<Ts*...>  ptrs;
    ssize          len;
    ssize          cap;
    Allocator      alc;
};

/**
    A view of equally long columns, possibly from unrelated allocations.
    @inv
    - `len` is nonnegative. Every column has at least `len` accessible elements.
    @inf
    - Constness belongs to the individual fields, as for `slice`. Columns may alias.
**/
template<typename... Ts>
    with (size_of...(Ts) >= 1 && size_of...(Ts) <= 32 &&
          ((PassiveType<NoCV<Ts>> && !is_volatile<Ts>) && ...))
struct soa_slice
{
    using Elem = tuple<Ts...>;
    using Size = ssize;
    glob cons ssize column_count = size_of...(Ts);

    tuple<Ts*...>  ptrs;
    ssize          len;
};

/** Exactly `N` inline rows. Copying the aggregate copies every column. **/
template<ssize N, PassiveType... Ts>
    with (N >= 0 && size_of...(Ts) >= 1 && size_of...(Ts) <= 32 && (!is_volatile<Ts> && ...))
struct soa_static
{
    using Elem = tuple<Ts...>;
    using Size = ssize;
    glob cons ssize column_count = size_of...(Ts);
    glob cons ssize cap = N;

    using Columns = declt((_soa_columns<N, Ts...>(SoaIndexSeq<column_count>{})));
    Columns cols;
};

template<PassiveType... Ts>
struct soa_static<0, Ts...>
{
    using Elem = tuple<Ts...>;
    using Size = ssize;
    glob cons ssize column_count = size_of...(Ts);
    glob cons ssize cap = 0;
};

CX_DEF_CONCEPT(soa, is_dynamic_soa, SomeDynamicSoa, (typename... Ts), (Ts...));
CX_DEF_CONCEPT(soa_slice, is_soa_slice, SomeSoaSlice, (typename... Ts), (Ts...));
CX_DEF_CONCEPT(soa_static, is_static_soa, SomeStaticSoa, (ssize N, typename... Ts), (N, Ts...));

template<typename S> concept SomeSoa = SomeDynamicSoa<S> || SomeStaticSoa<S> || SomeSoaSlice<S>;
template<typename S> concept SomeMutableDynamicSoa = SomeDynamicSoa<S> && !is_const<NoRef<S>>;

template<SomeSoa S>
cons fn len(S const& s) noexce -> ssize
{
    if constexpr (SomeStaticSoa<S>) {
        return S::cap;
    } else {
        return s.len;
    }
}

template<SomeSoa S>
cons fn cap(S const& s) noexce -> ssize
{
    if constexpr (SomeSoaSlice<S>) {
        return s.len;
    } else {
        return s.cap;
    }
}

// Borrow only from lvalue containers. A temporary view can itself be sliced.
template<typename S>
concept SomeSoaSource = SomeSoa<S> && (is_ref<S> || SomeSoaSlice<S>);

/** Views the live elements of column `I`. **/
template<ssize I, SomeSoaSource S>
cons fn column(S&& s) noexce -> auto with (I >= 0 && I < Plain<S>::column_count)
{
    if constexpr (SomeStaticSoa<S>) {
        if constexpr (Plain<S>::cap == 0) {
            using T = TupElemIn<I, ElemIn<S>>;
            if constexpr (is_const<NoRef<S>>) {
                return slice<T const>{};
            } else {
                return slice<T>{};
            }
        } else {
            return slice_of(get<I>(s.cols).buf);
        }
    } else if constexpr (SomeDynamicSoa<S> && is_const<NoRef<S>>) {
        auto const* ptr = get<I>(s.ptrs);
        return slice_from(ptr, s.len);
    } else {
        return slice_from(get<I>(s.ptrs), s.len);
    }
}

/** Zips borrowed columns up to the shortest length, preserving each pointer's qualifiers. **/
template<typename... Ts>
cons fn soa_zip(slice<Ts>... fields) noexce -> soa_slice<Ts...>
{
    ssize count = MAX_SSIZE;
    ((count = min2(count, fields.len)), ...);
    return {{fields.buf...}, count};
}

template<SomeSoa S, ssize... I>
cons fn _soa_unzip(S& s, SoaIndices<ssize, I...>) noexce -> auto
{
    return tuple{column<I>(s)...};
}

/** Returns a tuple of ordinary slices sharing the view's length. **/
template<SomeSoaSource S>
cons fn soa_unzip(S&& s) noexce -> auto
{
    return _soa_unzip(s, SoaIndexSeq<Plain<S>::column_count>{});
}

template<SomeSoa S, ssize... I>
cons fn _soa_slice(S& s, ssize lo, ssize hi, SoaIndices<ssize, I...>) noexce -> auto
{
    return soa_slice{tuple{(column<I>(s).buf + lo)...}, hi - lo};
}

/**
    Views the half-open range `[lo, hi)` of the live rows.
    @req
    - `0 <= lo <= hi <= len(s)`.
**/
template<SomeSoaSource S>
cons fn slice_of(S&& s, ssize lo, ssize hi) noexce -> auto
{
    cx_assert(lo >= 0 && lo <= hi && hi <= len(s));
    return _soa_slice(s, lo, hi, SoaIndexSeq<Plain<S>::column_count>{});
}

/** Views all live rows without copying the elements. **/
template<SomeSoaSource S>
cons fn slice_of(S&& s) noexce -> auto
{
    return slice_of(s, 0, len(s));
}

template<SomeSoa S, ssize... I>
cons fn _soa_row_ptrs(S& s, ssize index, SoaIndices<ssize, I...>) noexce -> auto
{
    return tuple{(column<I>(s).buf + index)...};
}

/** Borrows the fields of a live row, `0 <= index < len(s)`. **/
template<SomeSoaSource S>
cons fn row_ptrs(S&& s, ssize index) noexce -> auto
{
    cx_assert(index >= 0 && index < len(s));
    return _soa_row_ptrs(s, index, SoaIndexSeq<Plain<S>::column_count>{});
}

template<typename T>
cx_inline cons fn _soa_store(T* dst, T const* src) noexce -> void
{
    if constexpr (__is_trivially_assignable(T&, T const&)) {
        *dst = *src;
    } else {
        // Native arrays and aggregates with const members need a representation copy.
        __builtin_memcpy(dst, src, size_of(T));
    }
}

template<typename... Ts, ssize... I>
cons fn _soa_row(tuple<Ts*...> ptrs, SoaIndices<ssize, I...>) noexce -> tuple<NoCV<Ts>...>
{
    if constexpr ((is_array<Ts> || ...)) {
        tuple<NoCV<Ts>...> result{};
        (_soa_store(&get<I>(result), get<I>(ptrs)), ...);
        return result;
    } else {
        return {NoCV<Ts>(*get<I>(ptrs))...};
    }
}

/** Gathers a row by value. Changes to the result do not write back to the columns. **/
template<SomeSoa S>
cons fn row(S const& s, ssize index) noexce -> TupNoCV<ElemIn<S>> with (
    is_constructible<TupNoCV<ElemIn<S>>, TupNoCV<ElemIn<S>> const&>
) {
    return _soa_row(row_ptrs(s, index), SoaIndexSeq<S::column_count>{});
}

template<typename... Ts, ssize... I>
cons fn _soa_set_row(
    tuple<Ts*...> const& ptrs, ssize index, tuple<Ts...> const& value, SoaIndices<ssize, I...>
) noexce -> void {
    (_soa_store(get<I>(ptrs) + index, &get<I>(value)), ...);
}

template<typename S>
concept SomeWritableSoa = SomeSoaSource<S> && is_same<ElemIn<S>, TupNoCV<ElemIn<S>>> &&
                         (SomeSoaSlice<S> || !is_const<NoRef<S>>);

/**
    Scatters a row to writable fields at `index`.
    @req
    - `0 <= index < len(s)` and the destination fields are disjoint.
**/
template<SomeWritableSoa S>
cons fn set_row(S&& s, ssize index, ElemIn<S> value) noexce -> void
{
    cx_assert(index >= 0 && index < len(s));
    _soa_set_row(slice_of(s).ptrs, index, value, SoaIndexSeq<Plain<S>::column_count>{});
}

/** Iteration yields pointers, since a logical row has no contiguous address. **/
template<SomeSoa S>
struct SoaIterator
{
    S*     source;
    ssize  index;
};

template<SomeSoa S>
cons fn begin(S& s) noexce -> SoaIterator<S>
{
    return {&s, 0};
}

template<SomeSoa S>
cons fn end(S& s) noexce -> SoaIterator<S>
{
    return {&s, len(s)};
}

template<SomeSoa S>
cons fn operator!=(SoaIterator<S> a, SoaIterator<S> b) noexce -> b32
{
    return a.index != b.index;
}

template<SomeSoa S>
cons fn operator++(SoaIterator<S>& it) noexce -> SoaIterator<S>&
{
    it.index += 1;
    return it;
}

template<SomeSoa S>
cons fn operator*(SoaIterator<S> it) noexce -> auto
{
    return row_ptrs(*it.source, it.index);
}

// Shared storage

template<typename... Ts, ssize... I>
cons fn _rep_ok(soa<Ts...> const& a, SoaIndices<ssize, I...>) noexce -> b32
{
    return a.len >= 0 && a.len <= a.cap && (a.cap == 0 || a.alc.call) &&
           (((a.cap == 0) == !get<I>(a.ptrs)) && ...);
}

template<typename... Ts>
cons fn _rep_ok(soa<Ts...> const& a) noexce -> b32
{
    return _rep_ok(a, SoaIndexSeq<size_of...(Ts)>{});
}

template<typename... Ts, ssize... I>
fn _soa_bind(
    tuple<Ts*...>& ptrs, byteptr base, ssize capacity,
    SoaLayout<size_of...(Ts)> const& layout, SoaIndices<ssize, I...>
) noexce -> void {
    ptrs = {_storage_as<Ts>(base + layout.offsets[I], capacity)...};
}

template<typename... Ts, ssize... I>
fn _soa_zero(
    tuple<Ts*...> const& ptrs, ssize start, ssize count, SoaIndices<ssize, I...>
) noexce -> void {
    (mem_zero(get<I>(ptrs) + start, count * size_of(Ts)), ...);
}

// Growth preserves the old capacity. Shrink rebuilds from live rows only. A successful
// Resize may invalidate all old pointers; nothing after it is allowed to fail.
template<typename... Ts>
cx_noinline fn _soa_change_cap(
    soa<Ts...>& a, ssize capacity, b32 zero, SourceLoc loc
) noexce -> AllocError {
    cons ssize k = size_of...(Ts);
    cons ssize sizes[]{size_of(Ts)...};
    cons SoaIndexSeq<k> indices{};
    auto next = _soa_layout<Ts...>(capacity);
    if (next.size < 0) {
        return AllocError_Exhausted;
    }

    Allocator alc = a.alc.call ? a.alc : current_allocator();
    auto old = _soa_layout<Ts...>(a.cap);
    auto base = cast(byteptr, get<0>(a.ptrs));
    byteptr data = null;
    if (base && capacity > a.cap && next.size >= old.size) {
        if (next.size == old.size) {
            data = base;
        } else {
            auto [bytes, err] = alc.call(
                alc.data, AllocMode_ResizeNonZeroed, next.size, next.align, base, old.size, loc
            );
            if (!err) {
                data = bytes.buf;
            } else if (err != AllocError_ModeNotImplemented) {
                return err;
            }
        }
    }

    if (data) {
        // Staggering can move some columns left even as others move right. Read the
        // old offsets relative to the returned base, not the pre-resize pointers.
        for (ssize i = k - 1; i >= 0; i -= 1) {
            if (next.offsets[i] > old.offsets[i]) {
                mem_copy(data + next.offsets[i], data + old.offsets[i], a.cap * sizes[i]);
            }
        }
        for (ssize i = 0; i < k; i += 1) {
            if (next.offsets[i] < old.offsets[i]) {
                mem_copy(data + next.offsets[i], data + old.offsets[i], a.cap * sizes[i]);
            }
        }
    } else {
        // Do not allocate a replacement we can neither release nor retire into an arena.
        b32 release = false;
        if (base) {
            auto [modes, err] = mem_query_features(alc, loc) or_return err;
            release = contains(modes, AllocMode_Free);
            if (!release && !contains(modes, AllocMode_FreeAll)) {
                return AllocError_ModeNotImplemented;
            }
        }
        auto mode = !base && zero ? AllocMode_Alloc : AllocMode_AllocNonZeroed;
        auto [bytes, err] = _mem_alloc_bytes(alc, mode, next.size, next.align, loc)
          or_return err;
        data = bytes.buf;
        ssize keep = capacity < a.cap ? a.len : a.cap;
        if (keep) {
            for (ssize i = 0; i < k; i += 1) {
                mem_copy_no_over(data + next.offsets[i], base + old.offsets[i], keep * sizes[i]);
            }
        }
        if (release) {
            err = mem_free_size(alc, base, old.size, loc) or_else {
                auto cleanup = mem_free_bytes(alc, bytes, loc);
                cx_assert_hard(!cleanup, "allocator could not release the replacement SOA");
                return err;
            }
        }
    }

    _soa_bind(a.ptrs, data, capacity, next, indices);
    if (zero && a.cap) {
        _soa_zero(a.ptrs, a.cap, capacity - a.cap, indices);
    }
    a.cap = capacity;
    a.alc = alc;
    return none;
}

/** Grows capacity, zeroing only the new slots in each column. **/
template<SomeMutableDynamicSoa S>
fn reserve(S& a, ssize capacity, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(a));
    if (capacity < 0) {
        return AllocError_InvalidArgument;
    }
    return capacity > a.cap ? _soa_change_cap(a, capacity, true, loc) : AllocError_None;
}

/** Grows capacity without initializing the new slots. **/
template<SomeMutableDynamicSoa S>
fn reserve_non_zeroed(
    S& a, ssize capacity, SourceLoc loc = source_location()
) noexce -> AllocError {
    cx_assert(_rep_ok(a));
    if (capacity < 0) {
        return AllocError_InvalidArgument;
    }
    return capacity > a.cap ? _soa_change_cap(a, capacity, false, loc) : AllocError_None;
}

/** Changes the length, treating negative lengths as zero and zeroing newly exposed rows. **/
template<SomeMutableDynamicSoa S>
fn resize(S& a, ssize length, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(a));
    ssize reused = min2(a.cap, length);
    if (length > a.cap) {
        auto err = _soa_change_cap(a, length, true, loc) or_return err;
    }
    if (reused > a.len) {
        _soa_zero(a.ptrs, a.len, reused - a.len, SoaIndexSeq<S::column_count>{});
    }
    a.len = max2(length, ssize(0));
    return none;
}

/** Changes the length, preserving the bytes of reused slots. **/
template<SomeMutableDynamicSoa S>
fn resize_non_zeroed(S& a, ssize length, SourceLoc loc = source_location()) noexce -> AllocError
{
    length = max2(length, ssize(0));
    auto err = reserve_non_zeroed(a, length, loc) or_return err;
    a.len = length;
    return none;
}

/**
    Reduces capacity without truncating. A negative capacity selects the current length.
    @ret
    - `false, none` if the request would truncate or would not reduce capacity.
    - `false, err` on failure, leaving the original storage intact.
    @inf
    - Only live rows survive. An arena retains the old allocation until reset.
**/
template<SomeMutableDynamicSoa S>
fn shrink(
    S& a, ssize capacity = -1, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> {
    cx_assert(_rep_ok(a));
    capacity = capacity < 0 ? a.len : capacity;
    if (capacity < a.len || capacity >= a.cap) {
        return {false, none};
    }
    auto err = _soa_change_cap(a, capacity, false, loc) or_return {false, err};
    return {true, none};
}

/** Resets the length, retaining the columns and their bytes. **/
template<SomeMutableDynamicSoa S>
cons fn clear(S& a) noexce -> void
{
    cx_assert(_rep_ok(a));
    a.len = 0;
}

// Contiguous column copies and AoS conversions

template<SomeSoa D, SomeSoa S, ssize... I>
fn _soa_copy(D& dst, S const& src, ssize n, SoaIndices<ssize, I...>) noexce -> void
{
    (mem_copy(column<I>(dst).buf, column<I>(src).buf, n), ...);
}

/**
    Copies the common prefix, allowing overlap between corresponding columns.
    @req
    - Each destination range is disjoint from all other columns, except its own source.
**/
template<SomeWritableSoa D, SomeSoa S>
fn copy(D&& dst, S const& src) noexce -> ssize with (is_same<ElemIn<D>, TupNoCV<ElemIn<S>>>)
{
    ssize n = min2(len(dst), len(src));
    if (n) {
        _soa_copy(dst, src, n, SoaIndexSeq<S::column_count>{});
    }
    return n;
}

template<typename F, typename R> proposition _soa_frame = is_same<F, R>;
template<typename T, ssize N, typename... Ts>
proposition _soa_frame<array_static<T, N>, tuple<Ts...>> =
    N == size_of...(Ts) && (is_same<T, Ts> && ...);

// A zero stride denotes a typed frame. Flat audio buffers are indexed as samples
// without treating them as arrays of objects of a different type.
template<ssize I, ssize stride, typename F>
cx_inline fn _soa_field(F* data, ssize i) noexce -> auto&
{
    if constexpr (stride) {
        return data[i * stride + I];
    } else if constexpr (SomeTuple<F>) {
        return get<I>(data[i]);
    } else {
        return data[i].buf[I];
    }
}

// Give Clang the individual no-alias regions, not just a pointer to a descriptor.
template<ssize stride, ssize... I, typename F, typename... Ts>
cx_inline fn _soa_scatter(
    SoaIndices<ssize, I...>, ssize n, F const* cx_restrict src, Ts* cx_restrict ... dst
) noexce -> void {
    for (ssize i = 0; i < n; i += 1) {
        (_soa_store(dst + i, &_soa_field<I, stride>(src, i)), ...);
    }
}

// Odin's 4x4 transpose. Keep the two groups in registers until both halves of each
// frame can be stored together. For six channels the two middle samples coincide.
template<ssize K> with (K == 6 || K == 8)
cx_noinline fn _soa_interleave4(
    f32* cx_restrict dst, f32 const* const (&planes)[K], ssize n
) noexce -> void {
    using V = f32 __attribute__((ext_vector_type(4)));
    ssize i = 0;
    for (; i + 4 <= n; i += 4) {
        V b[2][4];
        for (ssize g = 0; g < 2; g += 1) {
            V a[4];
            for (ssize j = 0; j < 4; j += 1) {
                __builtin_memcpy(&a[j], planes[g * (K - 4) + j] + i, size_of(V));
            }
            auto t0 = __builtin_shufflevector(a[0], a[1], 0, 4, 1, 5);
            auto t1 = __builtin_shufflevector(a[0], a[1], 2, 6, 3, 7);
            auto t2 = __builtin_shufflevector(a[2], a[3], 0, 4, 1, 5);
            auto t3 = __builtin_shufflevector(a[2], a[3], 2, 6, 3, 7);
            b[g][0] = __builtin_shufflevector(t0, t2, 0, 1, 4, 5);
            b[g][1] = __builtin_shufflevector(t0, t2, 2, 3, 6, 7);
            b[g][2] = __builtin_shufflevector(t1, t3, 0, 1, 4, 5);
            b[g][3] = __builtin_shufflevector(t1, t3, 2, 3, 6, 7);
        }
        for (ssize j = 0; j < 4; j += 1) {
            auto frame = dst + (i + j) * K;
            __builtin_memcpy(frame, &b[0][j], size_of(V));
            __builtin_memcpy(frame + K - 4, &b[1][j], size_of(V));
        }
    }
    for (; i < n; i += 1) {
        for (ssize j = 0; j < K; j += 1) {
            dst[i * K + j] = planes[j][i];
        }
    }
}

template<ssize stride, ssize... I, typename F, typename... Ts>
cx_inline fn _soa_gather(
    SoaIndices<ssize, I...>, ssize n, F* cx_restrict dst, Ts const* cx_restrict ... src
) noexce -> void {
    for (ssize i = 0; i < n; i += 1) {
        (_soa_store(&_soa_field<I, stride>(dst, i), src + i), ...);
    }
}

template<ssize stride, SomeSoa S, typename F, ssize... I>
fn _soa_from_frames(
    S& dst, slice<F> src, SoaIndices<ssize, I...> indices
) noexce -> ssize {
    ssize n = min2(len(dst), src.len / max2(stride, ssize(1)));
    _soa_scatter<stride>(indices, n, src.buf, column<I>(dst).buf...);
    return n;
}

template<ssize stride, typename F, SomeSoa S, ssize... I>
fn _soa_to_frames(
    slice<F> dst, S const& src, SoaIndices<ssize, I...> indices
) noexce -> ssize {
    ssize n = min2(dst.len / max2(stride, ssize(1)), len(src));
    if constexpr (CX_SYSTEM_OSX && CX__NEON && is_same<F, f32> && (stride == 6 || stride == 8)) {
        f32 const* planes[]{column<I>(src).buf...};
        _soa_interleave4<stride>(dst.buf, planes, n);
    } else {
        _soa_gather<stride>(indices, n, dst.buf, column<I>(src).buf...);
    }
    return n;
}

/**
    Converts tuple or homogeneous array_static frames to columns, returning the rows copied.
    @req
    - Destination columns are disjoint from each other and the input.
**/
template<SomeWritableSoa S, typename F>
fn copy(S&& dst, slice<F> src) noexce -> ssize with (_soa_frame<NoCV<F>, ElemIn<S>>)
{
    return _soa_from_frames<0>(dst, src, SoaIndexSeq<Plain<S>::column_count>{});
}

/** Gathers columns into disjoint tuple or array_static frames, returning the rows copied. **/
template<typename F, SomeSoa S>
fn copy(slice<F> dst, S const& src) noexce -> ssize with (_soa_frame<F, TupNoCV<ElemIn<S>>>)
{
    return _soa_to_frames<0>(dst, src, SoaIndexSeq<S::column_count>{});
}

/** Splits complete interleaved frames into disjoint columns. Returns the frame count. **/
template<SomeWritableSoa S, typename T>
fn deinterleave(S&& dst, slice<T> src) noexce -> ssize with (
    _soa_frame<array_static<NoCV<T>, Plain<S>::column_count>, ElemIn<S>>
) {
    cons ssize k = Plain<S>::column_count;
    return _soa_from_frames<k>(dst, src, SoaIndexSeq<k>{});
}

/** Writes complete interleaved frames to a disjoint buffer. Returns the frame count. **/
template<typename T, SomeSoa S>
fn interleave(slice<T> dst, S const& src) noexce -> ssize with (
    _soa_frame<array_static<T, S::column_count>, TupNoCV<ElemIn<S>>>
) {
    return _soa_to_frames<S::column_count>(dst, src, SoaIndexSeq<S::column_count>{});
}

// Append and insertion

template<SomeDynamicSoa S>
cx_noinline fn _soa_grow(
    S& a, ssize start, ssize count, ssize extra, b32 zero, SourceLoc loc
) noexce -> AllocError {
    if (count > MAX_SSIZE - start) {
        return AllocError_Exhausted;
    }
    ssize capacity = start + count;
    if (a.cap <= (MAX_SSIZE - extra) / 2) {
        capacity = max2(capacity, 2 * a.cap + extra);
    }
    return _soa_change_cap(a, capacity, zero, loc);
}

template<SomeDynamicSoa S>
cx_inline fn _soa_append(
    S& a, ElemIn<S> const& value, b32 zero, SourceLoc loc
) noexce -> Res<ssize, AllocError> {
    cx_assert(_rep_ok(a));
    if (a.len == a.cap) cx_unlike {
        auto err = _soa_grow(a, a.len, 1, DEFAULT_ARRAY_CAP, zero, loc) or_return {0, err};
    }
    _soa_set_row(a.ptrs, a.len, value, SoaIndexSeq<S::column_count>{});
    a.len += 1;
    return {1, none};
}

/** Appends a row by value. Its fields may come from the array itself. **/
template<SomeMutableDynamicSoa S>
fn append(
    S& a, ElemIn<S> value, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> {
    return _soa_append(a, value, true, loc);
}

template<SomeMutableDynamicSoa S>
fn append_non_zeroed(
    S& a, ElemIn<S> value, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> {
    return _soa_append(a, value, false, loc);
}

/** Appends the fields of one row. Use the tuple overload for native array fields. **/
template<typename... Ts>
fn append(
    soa<Ts...>& a, NoCV<Ts>... values, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> with (
    (!is_array<Ts> && ...) && requires { tuple<Ts...>{values...}; }
) {
    return _soa_append(a, tuple<Ts...>{values...}, true, loc);
}

template<typename... Ts>
fn append_non_zeroed(
    soa<Ts...>& a, NoCV<Ts>... values, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> with (
    (!is_array<Ts> && ...) && requires { tuple<Ts...>{values...}; }
) {
    return _soa_append(a, tuple<Ts...>{values...}, false, loc);
}

/** Appends one all-bits-zero row, including when reusing an existing slot. **/
template<SomeMutableDynamicSoa S>
fn append_nothing(S& a, SourceLoc loc = source_location()) noexce -> Res<ssize, AllocError>
{
    cx_assert(_rep_ok(a));
    if (a.len == a.cap) cx_unlike {
        auto err = _soa_grow(a, a.len, 1, DEFAULT_ARRAY_CAP, true, loc) or_return {0, err};
    } else {
        _soa_zero(a.ptrs, a.len, 1, SoaIndexSeq<S::column_count>{});
    }
    a.len += 1;
    return {1, none};
}

// The first pointer identifies a coherent subview. In assertion builds check every
// column: a zip may instead be reordered, mixed with external data, or strided apart.
template<typename... Ts, SomeSoaSlice V, ssize... I>
fn _soa_source_index(
    soa<Ts...> const& a, V const& src, SoaIndices<ssize, I...>
) noexce -> ssize {
    if (!a.cap) {
        return -1;
    }
    uptr base = uptr(get<0>(a.ptrs));
    uptr offset = uptr(get<0>(src.ptrs)) - base;
    cons ssize size = size_of(*get<0>(a.ptrs));
    if (offset >= uptr(a.len * size)) {
#if CX_ASSERT_ENABLED
        uptr extent = uptr(_soa_layout<Ts...>(a.cap).size);
        cx_assert(((uptr(get<I>(src.ptrs)) - base >= extent) && ...));
#endif
        return -1;
    }
    ssize from = ssize(offset / size);
    cx_assert(src.len <= a.len - from);
    cx_assert(((get<I>(src.ptrs) == get<I>(a.ptrs) + from) && ...));
    return from;
}

template<typename V, typename S>
concept SomeSoaRows = (SomeSoaSlice<V> || SomeSlice<V>) &&
    requires (V const& src, S& dst) { copy(dst, src); };

template<SomeDynamicSoa S, SomeSoaRows<S> V>
fn _soa_append_rows(
    S& a, V const& src, b32 zero, SourceLoc loc
) noexce -> Res<ssize, AllocError> {
    cx_assert(_rep_ok(a));
    ssize count = src.len;
    ssize from = -1;
    AllocError err = none;
    if (count > a.cap - a.len) {
        ssize extra = DEFAULT_ARRAY_CAP;
        if constexpr (SomeSoaSlice<V>) {
            from = _soa_source_index(a, src, SoaIndexSeq<S::column_count>{});
        } else {
            extra = max2(extra, count);
        }
        err = _soa_grow(a, a.len, count, extra, zero, loc);
        count = min2(count, a.cap - a.len);
    }
    if (count) {
        ssize start = a.len;
        a.len += count;
        auto dst = slice_of(a, start, a.len);
        if (from >= 0) {
            copy(dst, slice_of(a, from, from + count));
        } else {
            copy(dst, src);
        }
    }
    return {count, err};
}

/**
    Appends a SOA view or a slice of frames.
    @req
    - `src` is external to the allocation or a coherent subview of the live rows of `a`.
    @ret
    - The number appended and the growth error, if any. Even on error, spare slots are filled.
    @inf
    - As in Odin, appending a SOA view does not zero spare capacity.
**/
template<SomeMutableDynamicSoa S, SomeSoaRows<S> V>
fn append(S& a, V const& src, SourceLoc loc = source_location()) noexce -> Res<ssize, AllocError>
{
    return _soa_append_rows(a, src, SomeSlice<V>, loc);
}

template<SomeMutableDynamicSoa S, SomeSoaRows<S> V>
fn append_non_zeroed(
    S& a, V const& src, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> {
    return _soa_append_rows(a, src, false, loc);
}

/**
    Inserts rows before `index`, zeroing any gap beyond the end.
    @req
    - `index` is nonnegative. The source is external or a coherent subview as for `append`.
    @ret
    - `false, err` on growth failure, leaving the array unchanged.
**/
template<SomeMutableDynamicSoa S, SomeSoaRows<S> V>
fn inject_at(
    S& a, ssize index, V const& src, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> {
    cx_assert(_rep_ok(a) && index >= 0);
    ssize m = src.len;
    if (m == 0) {
        return {true, none};
    }
    ssize from = -1;
    if constexpr (SomeSoaSlice<V>) {
        from = _soa_source_index(a, src, SoaIndexSeq<S::column_count>{});
    }
    ssize n = max2(a.len, index);
    if (m > a.cap - n) {
        auto err = _soa_grow(a, n, m, DEFAULT_ARRAY_CAP, false, loc) or_return {false, err};
    }
    if (index > a.len) {
        _soa_zero(a.ptrs, a.len, index - a.len, SoaIndexSeq<S::column_count>{});
    }
    a.len = n + m;
    if (index < n) {
        copy(slice_of(a, index + m, a.len), slice_of(a, index, n));
    }
    auto dst = slice_of(a, index, index + m);
    if (from < 0) {
        copy(dst, src);
    } else if (from + m <= index) {
        copy(dst, slice_of(a, from, from + m));
    } else if (from >= index) {
        copy(dst, slice_of(a, from + m, from + m + m));
    } else {
        // The source straddles the insertion point. Only its suffix moved.
        ssize before = index - from;
        copy(slice_of(dst, 0, before), slice_of(a, from, index));
        copy(slice_of(dst, before, m), slice_of(a, index + m, from + m + m));
    }
    return {true, none};
}

/** Inserts a single row, capturing all fields before any growth or suffix shift. **/
template<SomeMutableDynamicSoa S>
fn inject_at(
    S& a, ssize index, ElemIn<S> value, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> {
    return inject_at(a, index, slice_from(&value, 1), loc);
}

// Removal

/** Fills the hole with the last row, without shifting the suffix. **/
template<SomeMutableDynamicSoa S>
fn unordered_remove(S& a, ssize index) noexce -> void
{
    cx_assert(index >= 0 && index < a.len);
    if (index != a.len - 1) {
        copy(slice_of(a, index, index + 1), slice_of(a, a.len - 1, a.len));
    }
    a.len -= 1;
}

/** Removes the half-open range `[lo, hi)` with one shift per column. **/
template<SomeMutableDynamicSoa S>
fn remove_range(S& a, ssize lo, ssize hi) noexce -> void
{
    cx_assert(lo >= 0 && lo <= hi && hi <= a.len);
    if (lo != hi) {
        copy(slice_of(a, lo, a.len), slice_of(a, hi, a.len));
        a.len -= hi - lo;
    }
}

/** Removes one row, preserving the order of the remaining rows. **/
template<SomeMutableDynamicSoa S>
fn ordered_remove(S& a, ssize index) noexce -> void
{
    cx_assert(index >= 0 && index < a.len);
    remove_range(a, index, index + 1);
}

/** Removes and gathers the last row of a nonempty SOA. **/
template<SomeMutableDynamicSoa S>
cons fn pop(S& a) noexce -> ElemIn<S> with (requires { row(a, 0); })
{
    cx_assert(a.len > 0);
    auto value = row(a, a.len - 1);
    a.len -= 1;
    return value;
}

template<SomeMutableDynamicSoa S>
cons fn pop_safe(S& a) noexce -> Res<ElemIn<S>, b32> with (
    is_value_initable<ElemIn<S>> && requires { pop(a); }
) {
    if (!a.len) {
        return {{}, false};
    }
    return {pop(a), true};
}

/** Removes and gathers the first row of a nonempty SOA. **/
template<SomeMutableDynamicSoa S>
fn pop_front(S& a) noexce -> ElemIn<S> with (requires { row(a, 0); })
{
    auto value = row(a, 0);
    ordered_remove(a, 0);
    return value;
}

template<SomeMutableDynamicSoa S>
fn pop_front_safe(S& a) noexce -> Res<ElemIn<S>, b32> with (
    is_value_initable<ElemIn<S>> && requires { pop_front(a); }
) {
    if (!a.len) {
        return {{}, false};
    }
    return {pop_front(a), true};
}

}       // namespace cx
#endif  // CX_BASE_SOA_HH
