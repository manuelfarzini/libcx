#ifndef CX_MEM_MULTI_HH
#define CX_MEM_MULTI_HH

#include "libcx/concept/lifetime.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/mem/common.hh"
#include "libcx/mem/pointer.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace mem {

/**
    Returns the alignment required by all row types.
    @par
    - `Ts`: the row element types.
    @ret
    - The maximum of `DEF_ALIGN` and the alignment of each row type [B].
**/
template<typename... Ts>
inln cons fn multi_align_of() noexce -> isize
{
    isize align = DEF_ALIGN;
    ((align = align < align_of(Ts) ? align_of(Ts) : align), ...);
    return align;
}

/**
    Returns the byte size of a shared allocation for `num` elements per row.
    @par
    - `Ts`: the row element types.
    @arg
    - `num`: the number of elements in each row.
    @ret
    - The total allocation size [B].
    @req
    - `num` is nonnegative and the resulting size is representable by `isize`.
**/
template<typename... Ts>
inln cons fn multi_size_of(isize num) noexce -> isize
{
    cx_assert(num >= 0);
    cons isize sizes[] = {size_of(Ts)..., 0};
    cons isize aligns[] = {align_of(Ts)..., 0};
    isize off = 0;
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        cx_assert(off <= ISIZE_MAX - (aligns[i] - 1));
        off = align_up(off, aligns[i]);
        cx_assert(num <= (ISIZE_MAX - off) / sizes[i]);
        off += num * sizes[i];
    }
    return off;
}

/**
    Returns the aligned offset of a row following `num` elements of type `T`.
    @par
    - `T`: the preceding row element type.
    - `U`: the next row element type.
    @arg
    - `off`: the offset of the preceding row [B].
    - `num`: the number of elements in the preceding row.
    @ret
    - The aligned offset of the next row [B].
**/
template<typename T, typename U>
inln cons fn multi_align_up_next(isize off, isize num) noexce -> isize
{
    return align_up(off + num * size_of(T), align_of(U));
}

template<typename T>
inln cons fn _multi_bind_row(mutaptr& ptr, isize cap) noexce -> T*
{
    T* row = cast(T*, align_up<T>(ptr));
    ptr = row + cap;
    return row;
}

/**
    Binds typed row pointers to a shared allocation.
    @par
    - `Ts`: the row element types.
    @arg
    - `ptr`: the shared allocation.
    - `cap`: the capacity of each row.
    @ret
    - A tuple containing the pointer to each row.
    @req
    - `ptr` refers to an allocation laid out for `Ts` with capacity `cap`.
**/
template<typename... Ts>
inln cons fn multi_bind(mutaptr ptr, isize cap) noexce -> Tuple<Ts*...>
{
    return {_multi_bind_row<Ts>(ptr, cap)...};
}

/**
    Copies `num` values per row between shared multi-row allocations.
    @par
    - `Ts`: the passive row element types.
    @arg
    - `dst`: the destination allocation.
    - `dst_cap`: the capacity of each destination row.
    - `src`: the source allocation.
    - `src_cap`: the capacity of each source row.
    - `num`: the number of values to copy per row.
    @req
    - Each allocation has the layout and capacity described by its arguments.
    - Source and destination storage do not overlap.
**/
template<PassiveType... Ts>
inln fn multi_mem_copy(
    mutaptr  dst,
    isize    dst_cap,
    readptr  src,
    isize    src_cap,
    isize    num
) noexce -> void {
    cx_assert(num >= 0 && num <= dst_cap && num <= src_cap);
    cons isize sizes[] = {size_of(Ts)..., 0};
    cons isize aligns[] = {align_of(Ts)..., 0};
    isize dst_off = 0;
    isize src_off = 0;
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        dst_off = align_up(dst_off, aligns[i]);
        src_off = align_up(src_off, aligns[i]);
        if (num > 0) {
            mem_copy(ptr_add(dst, dst_off), cast(u8 const*, src) + src_off, num * sizes[i]);
        }
        dst_off += dst_cap * sizes[i];
        src_off += src_cap * sizes[i];
    }
}

/**
    Copies `num` values per row between equally sized shared allocations.
    @par
    - `Ts`: the passive row element types.
    @arg
    - `dst`: the destination allocation.
    - `src`: the source allocation.
    - `num`: the capacity and number of values in each row.
    @req
    - Both allocations have the layout for `Ts` and capacity `num`.
    - Source and destination storage do not overlap.
**/
template<PassiveType... Ts>
inln fn multi_mem_copy(mutaptr dst, readptr src, isize num) noexce -> void
{
    multi_mem_copy<Ts...>(dst, num, src, num, num);
}

/**
    Relocates live rows in place when the shared layout changes capacity.
    @par
    - `Ts`: the passive row element types.
    @arg
    - `ptr`: the shared allocation.
    - `old_cap`: the current capacity of each row.
    - `new_cap`: the new capacity of each row.
    - `num`: the number of live values in each row.
    @req
    - The allocation contains `old_cap` elements per row and has room for the new layout.
    - `num` does not exceed either capacity.
**/
template<PassiveType... Ts>
inln fn _multi_relayout(mutaptr ptr, isize old_cap, isize new_cap, isize num) noexce -> void
{
    isize sizes[] = {size_of(Ts)...};
    isize aligns[] = {align_of(Ts)...};
    isize old_offsets[sizeof...(Ts)]{};
    isize new_offsets[sizeof...(Ts)]{};
    isize old_off = 0;
    isize new_off = 0;
    for (isize i = 0; i < isize(sizeof...(Ts)); i++) {
        old_offsets[i] = align_up(old_off, aligns[i]);
        new_offsets[i] = align_up(new_off, aligns[i]);
        old_off = old_offsets[i] + old_cap * sizes[i];
        new_off = new_offsets[i] + new_cap * sizes[i];
    }
    for (isize step = 0; step < isize(sizeof...(Ts)); step++) {
        isize i = new_cap > old_cap ? isize(sizeof...(Ts)) - step - 1 : step;
        if (num > 0) {
            mem_move(ptr_add(ptr, new_offsets[i]), ptr_add(ptr, old_offsets[i]), num * sizes[i]);
        }
    }
}

template<PassiveType T, bool zero>
inln fn _multi_init_row(
    mutaptr ptr, isize& off, isize cap, isize beg, isize num
) noexce -> ErrorCode {
    off = align_up(off, align_of(T));
    byteptr row = byteptr(ptr) + off + beg * size_of(T);
    off += cap * size_of(T);
    if constexpr (zero) {
        return init_zero<T>(row, num);
    } else {
        init_uninit<T>(row, num);
        return none;
    }
}

/**
    Zeroes the bytes of a range in every row and starts object lifetimes when permitted.
    @par
    - `Ts`: the passive row element types.
    @arg
    - `ptr`: the shared allocation.
    - `cap`: the capacity of each row.
    - `beg`: the first element index to initialize.
    - `num`: the number of elements to initialize in each row.
    @req
    - `ptr` has the shared layout for `Ts` and capacity `cap`.
    - `[beg, beg + num)` lies within each row.
    @ret
    - `none` if all ranges are zeroed.
    - The error returned by `mem_zero` otherwise.
**/
template<PassiveType... Ts>
inln fn multi_init_zero(mutaptr ptr, isize cap, isize beg, isize num) noexce -> ErrorCode
{
    cx_assert(ptr != null && beg >= 0 && num > 0 && beg <= cap && num <= cap - beg);
    isize off = 0;
    ErrorCode err = none;
    cx_unused((!(err = _multi_init_row<Ts, true>(ptr, off, cap, beg, num)) && ...));
    return err;
}

template<PassiveType... Ts>
inln fn multi_init_uninit(mutaptr ptr, isize cap, isize beg, isize num) noexce -> void
{
    cx_assert(ptr != null && beg >= 0 && num > 0 && beg <= cap && num <= cap - beg);
    isize off = 0;
    (_multi_init_row<Ts, false>(ptr, off, cap, beg, num), ...);
}

/**
    Zeroes a range in every row of a shared allocation.
    @par
    - `Ts`: the passive row element types.
    @arg
    - `ptr`: the shared allocation.
    - `cap`: the capacity of each row.
    - `beg`: the first element index to zero.
    - `num`: the number of elements to zero in each row.
    @req
    - `ptr` has the shared layout for `Ts` and capacity `cap`.
    - `[beg, beg + num)` lies within each row.
**/
template<PassiveType... Ts>
inln fn multi_mem_zero(mutaptr ptr, isize cap, isize beg, isize num) noexce -> void
{
    cx_assert(ptr != null && beg >= 0 && num > 0 && beg <= cap && num <= cap - beg);
    cons isize sizes[] = {size_of(Ts)..., 0};
    cons isize aligns[] = {align_of(Ts)..., 0};
    isize off = 0;
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        off = align_up(off, aligns[i]);
        auto err = mem_zero(byteptr(ptr) + off + beg * sizes[i], num * sizes[i]);
        cx_assert_hard(!err, "Validation failed");
        off += cap * sizes[i];
    }
}

/**
    Checks that the layout for `cap` elements per row is representable.
    @par
    - `Ts`: the row element types.
    @arg
    - `cap`: the capacity of each row.
    @req
    - `cap` is positive.
    - The combined row size is representable by `isize`.
    @inf
    - Violating a requirement triggers a soft assertion.
**/
template<typename... Ts>
inln fn _multi_assert_capacity(isize cap) noexce -> void
{
    cx_assert(cap > 0);
    cx_unused(multi_size_of<Ts...>(cap));
}

template<PassiveType... Ts>
inln fn _multi_mem_alloc(
    Allocator a, isize cap, AllocMode mode
) noexce -> Res<mutaptr, ErrorCode> {
    _multi_assert_capacity<Ts...>(cap);
    return _mem_alloc(a, mode, multi_size_of<Ts...>(cap), multi_align_of<Ts...>());
}

/**
    Allocates one aligned block containing `cap` elements per row.
    @par
    - `Ts`: the passive element types stored in the rows.
    @arg
    - `a`: the allocator that owns the shared block.
    - `cap`: the capacity of each row.
    @req
    - `cap` is positive.
    - The combined layout size is representable by `isize`.
    @ret
    - `ptr, none` if allocation succeeds.
    - `null, err` if allocation fails.
**/
template<PassiveType... Ts>
inln fn multi_mem_alloc(Allocator a, isize cap) noexce -> Res<mutaptr, ErrorCode>
{
    return _multi_mem_alloc<Ts...>(a, cap, AllocMode_Alloc);
}

template<PassiveType... Ts>
inln fn multi_mem_alloc_non_zeroed(Allocator a, isize cap) noexce -> Res<mutaptr, ErrorCode>
{
    return _multi_mem_alloc<Ts...>(a, cap, AllocMode_AllocNonZeroed);
}

/**
    Resizes shared row storage and preserves `len` values per row.
    @par
    - `Ts`: the passive element types stored in the rows.
    @arg
    - `a`: the allocator that owns the shared block.
    - `ptr`: the existing shared block, or `null` to allocate.
    - `old_cap`: the existing capacity of each row.
    - `new_cap`: the requested capacity of each row.
    - `len`: the number of live values to preserve in each row.
    @req
    - The combined layouts are representable by `isize`.
    @ret
    - `new_ptr, none` if resize succeeds.
    - `ptr, err` if resize fails.
    - `ptr, Err_InvalidArg` if `new_cap` is non-positive or `len` is outside
      `[0, old_cap]` or exceeds `new_cap`.
**/
template<PassiveType... Ts>
inln fn multi_mem_resize_non_zeroed(
    Allocator a, mutaptr ptr, isize old_cap, isize new_cap, isize len
) noexce -> Res<mutaptr, ErrorCode> {
    if (new_cap <= 0 || len < 0 || len > old_cap || len > new_cap) {
        return {ptr, Err_InvalidArg};
    }
    _multi_assert_capacity<Ts...>(new_cap);
    if (ptr != null) {
        _multi_assert_capacity<Ts...>(old_cap);
    }
    if (ptr == null) {
        return multi_mem_alloc_non_zeroed<Ts...>(a, new_cap);
    }
    b32 compact = new_cap < old_cap;
    if (compact) {
        _multi_relayout<Ts...>(ptr, old_cap, new_cap, len);
    }
    auto [buf, err] = mem_resize_non_zeroed(
        a, ptr, multi_size_of<Ts...>(old_cap), multi_size_of<Ts...>(new_cap),
        multi_align_of<Ts...>()
    ) or_else {
        if (compact) {
            _multi_relayout<Ts...>(ptr, new_cap, old_cap, len);
        }
        return {ptr, err};
    }
    if (!compact && new_cap != old_cap) {
        _multi_relayout<Ts...>(buf, old_cap, new_cap, len);
    }
    return {buf, none};
}

/** Zeroes the new tail of each row after moving the live values to their new offsets. **/
template<PassiveType... Ts>
inln fn multi_mem_resize(
    Allocator a, mutaptr ptr, isize old_cap, isize new_cap, isize len
) noexce -> Res<mutaptr, ErrorCode> {
    auto [buf, err] = multi_mem_resize_non_zeroed<Ts...>(a, ptr, old_cap, new_cap, len)
      or_return {ptr, err};
    if (new_cap > len) {
        multi_mem_zero<Ts...>(buf, new_cap, len, new_cap - len);
    }
    return {buf, none};
}

// Testing

#if defined(CX_TEST_MEM_MULTI)
CX_TEST_DEFINE(mem_multi_basic)
{
    auto a = heap_allocator();
    auto [ptr, err] = multi_mem_alloc<i32, f64>(a, 2);
    cx_assert_hard(!err, "Allocation failed");
    err = multi_init_zero<i32, f64>(ptr, 2, 0, 2);
    cx_assert_hard(!err, "Initialization failed");
    auto rows = multi_bind<i32, f64>(ptr, 2);
    get<0>(rows)[0] = 42;
    get<1>(rows)[0] = 3.5;
    auto [buf, resize_err] = multi_mem_resize_non_zeroed<i32, f64>(a, ptr, 2, 8, 2);
    cx_assert_hard(!resize_err, "Resize failed");
    rows = multi_bind<i32, f64>(buf, 8);
    cx_assert_hard(get<0>(rows)[0] == 42 && get<1>(rows)[0] == 3.5, "Live data changed");
    auto [_, free_err] = mem_free(a, buf);
    cx_assert_hard(!free_err, "Free failed");
}
#endif

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_MULTI_HH
