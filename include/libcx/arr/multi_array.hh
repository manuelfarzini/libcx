#ifndef CX_ARR_MULTI_ARRAY_HH
#define CX_ARR_MULTI_ARRAY_HH

#include "libcx/concept/type.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/arr/macro.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/mem/multi.hh"
#include "libcx/uti/ownership.hh"
#include "libcx/uti/tuple.hh"
#include "libcx/uti/typeseq.hh"

namespace cx {
inline namespace arr {

/**
    A heterogeneous array with separate rows and shared length and capacity.
    @par
    - `Ts`: the passive element types stored in separate rows.
    @rep
    - `ptrs`: the row pointers into the shared allocation.
    - `len`: the number of live values in each row.
    - `cap`: the allocated capacity of each row.
    - `alc`: the allocator that owns the shared allocation.
    @inv
    - `0 <= len <= cap`.
    - A zero capacity has null row pointers.
    @inf
    - The rows share one allocation and each row stores values of one type.
    - The shared allocation is released only by calling `free`.
**/
template<PlainPassiveType... Ts> with (sizeof...(Ts) > 1)
struct MultiArray
{
    using Types = TypeSeq<Ts...>;
    using Size = isize;

    onedef glob cons isize rows = sizeof...(Ts);
    Tuple<Ts*...> ptrs;
    isize      len;
    isize      cap;
    Allocator  alc;
};

CX_CONCEPT_GEN_TEMPL(MultiArray, is_multi_array, SomeMultiArray, PlainPassiveType... Ts, Ts...);

template<PlainPassiveType... Ts, isize... I>
inln priv fn _rep_ok(MultiArray<Ts...> const& arr, IndexSeq<I...>) noexce -> b32
{
    if (arr.len < 0 || arr.cap < 0 || arr.len > arr.cap) {
        return false;
    }
    if (arr.cap == 0) {
        return ((get<I>(arr.ptrs) == null) && ...);
    }
    if (get<0>(arr.ptrs) == null || arr.alc.call == null ||
        uptr(get<0>(arr.ptrs)) % multi_align_of<Ts...>() != 0)
    {
        return false;
    }
    auto expected = multi_bind<Ts...>(get<0>(arr.ptrs), arr.cap);
    return ((get<I>(arr.ptrs) == get<I>(expected)) && ...);
}

/**
    Allocates shared storage for the rows of a multi-array.
    @par
    - `Ts`: the passive element types of the rows.
    @arg
    - `cap`: the requested capacity per row.
    - `alc`: the allocator that owns the shared storage.
    - `flags`: the allocation options.
    @ret
    - The array handle and `none` if allocation succeeds.
    - An empty array and `Err_InvalidArg` if `cap` is negative.
    - An empty array and the allocator error if allocation fails.
    @inf
    - A zero capacity produces an empty array without allocating storage.
**/
template<PlainPassiveType... Ts>
inln fn make_multi_array(
    isize      cap,
    Allocator  alc    = heap_allocator(),
    AllocFlag  flags  = AllocFlag_Zero
) noexce -> Res<MultiArray<Ts...>, ErrorCode> with (sizeof...(Ts) > 1) {
    if (cap < 0) {
        return {MultiArray<Ts...>{{}, 0, 0, alc}, Err_InvalidArg};
    }
    if (cap == 0) {
        return {MultiArray<Ts...>{{}, 0, 0, alc}, none};
    }
    auto [ptr, err] = multi_mem_alloc<Ts...>(alc, cap, flags)
        or_return {MultiArray<Ts...>{{}, 0, 0, alc}, err};
    auto arr = MultiArray<Ts...>{multi_bind<Ts...>(ptr, cap), 0, cap, alc};
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return {arr, none};
}

/**
    Grows every row to at least `new_cap` without changing the logical length.
    @arg
    - `arr`: the multi-array to grow.
    - `new_cap`: the requested capacity per row.
    @req
    - `new_cap` is nonnegative.
    @ret
    - `none` if the capacity is available.
    - The allocator error if growth fails.
    @inf
    - On failure, the array retains its original storage and metadata.
**/
template<PlainPassiveType... Ts>
fn reserve(MultiArray<Ts...>& arr, isize new_cap) noexce -> ErrorCode
{
    cx_assert(new_cap >= 0);
    if (new_cap <= arr.cap) {
        return none;
    }
    auto [ptr, err] = multi_mem_resize<Ts...>(arr.alc, get<0>(arr.ptrs), arr.cap, new_cap, arr.len)
        or_return err;
    arr.ptrs = multi_bind<Ts...>(ptr, new_cap);
    arr.cap = new_cap;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

/**
    Sets the shared logical length and zeroes newly exposed element bytes by default.
    @arg
    - `arr`: the multi-array to resize.
    - `new_len`: the requested logical length.
    - `flags`: whether newly exposed elements are zeroed.
    @ret
    - `none` if the length is changed.
    - `Err_InvalidArg` if `new_len` is negative.
    - The allocator error if storage growth fails.
    - The error returned by `mem_zero` if zeroing fails.
    @inf
    - `AllocFlag_None` leaves newly exposed element bytes unchanged.
    - Zero bytes do not necessarily represent a valid value of each element type.
**/
template<PlainPassiveType... Ts>
fn resize(
    MultiArray<Ts...>& arr,
    isize              new_len,
    AllocFlag          flags  = AllocFlag_Zero
) noexce -> ErrorCode
{
    if (new_len < 0) {
        return Err_InvalidArg;
    }
    auto err = reserve(arr, new_len)
        or_return err;
    if (new_len > arr.len) {
        if (flags & AllocFlag_Zero) {
            err = multi_init_zero<Ts...>(get<0>(arr.ptrs), arr.cap, arr.len, new_len - arr.len)
                or_return err;
        } else {
            multi_init_uninit<Ts...>(get<0>(arr.ptrs), arr.cap, arr.len, new_len - arr.len);
        }
    }
    arr.len = new_len;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

/**
    Reduces every row capacity to the shared logical length.
    @arg
    - `arr`: the multi-array to shrink.
    @ret
    - `none` if shrinking succeeds or no change is needed.
    - The allocator error if the storage cannot be released or resized.
    @inf
    - If the logical length is zero, the shared allocation is released.
**/
template<PlainPassiveType... Ts>
fn shrink(MultiArray<Ts...>& arr) noexce -> ErrorCode
{
    if (arr.len == arr.cap) {
        return none;
    }
    if (arr.len == 0) {
        auto [_, err] = mem_free(arr.alc, get<0>(arr.ptrs))
            or_return err;
        arr.ptrs = {};
        arr.cap = 0;
        return none;
    }
    auto [ptr, err] = multi_mem_resize<Ts...>(arr.alc, get<0>(arr.ptrs), arr.cap, arr.len, arr.len)
        or_return err;
    arr.ptrs = multi_bind<Ts...>(ptr, arr.len);
    arr.cap = arr.len;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

/**
    Releases the shared allocation and clears the array metadata.
    @arg
    - `arr`: the multi-array to release.
    @ret
    - `none` if release succeeds or the array has no allocation.
    - The allocator error if release fails.
    @inf
    - On failure, the array retains its storage and metadata.
**/
template<PlainPassiveType... Ts>
fn free(MultiArray<Ts...>& arr) noexce -> ErrorCode
{
    if (get<0>(arr.ptrs) != null) {
        auto [_, err] = mem_free(arr.alc, get<0>(arr.ptrs))
            or_return err;
    }
    arr.ptrs = {};
    arr.len = 0;
    arr.cap = 0;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

/**
    Returns a mutable pointer to row `Row`.
    @par
    - `Row`: the compile-time row index.
    @arg
    - `arr`: the multi-array containing the row.
    @ret
    - A pointer to the first element in the selected row.
**/
template<isize Row, PlainPassiveType... Ts>
inln fn get_row(MultiArray<Ts...>& arr) noexce -> auto* with (Row >= 0 && Row < sizeof...(Ts))
{
    return get<Row>(arr.ptrs);
}

/**
    Returns a read-only pointer to row `Row`.
    @par
    - `Row`: the compile-time row index.
    @arg
    - `arr`: the multi-array containing the row.
    @ret
    - A pointer to the first element in the selected row.
**/
template<isize Row, PlainPassiveType... Ts>
inln fn get_row(MultiArray<Ts...> const& arr) noexce -> auto const*
    with (Row >= 0 && Row < sizeof...(Ts))
{
    return get<Row>(arr.ptrs);
}

/**
    Returns a mutable reference to an element in row `Row`.
    @par
    - `Row`: the compile-time row index.
    @arg
    - `arr`: the multi-array containing the element.
    - `col`: the element index within the row.
    @ret
    - A mutable reference to the selected element.
    @req
    - `col` is in `[0, arr.len)`.
**/
template<isize Row, SomeMultiArray Arr>
inln fn get_elm(Arr& arr, isize col) noexce -> auto&
{
    cx_assert(col >= 0 && col < arr.len);
    return get_row<Row>(arr)[col];
}

/**
    Returns a read-only reference to an element in row `Row`.
    @par
    - `Row`: the compile-time row index.
    @arg
    - `arr`: the multi-array containing the element.
    - `col`: the element index within the row.
    @ret
    - A read-only reference to the selected element.
    @req
    - `col` is in `[0, arr.len)`.
**/
template<isize Row, SomeMultiArray Arr>
inln fn get_elm(Arr const& arr, isize col) noexce -> auto const&
{
    cx_assert(col >= 0 && col < arr.len);
    return get_row<Row>(arr)[col];
}

template<typename Ptr, typename Ptrs, isize... I>
inln priv fn _get_multi_elm(Ptrs const& ptrs, isize row, isize col, IndexSeq<I...>) noexce -> Ptr
{
    Ptr ptr = null;
    cx_unused(((row == I ? (ptr = get<I>(ptrs) + col, true) : false) || ...));
    return ptr;
}

/**
    Returns the address of an element selected by runtime row and column indices.
    @arg
    - `arr`: the multi-array containing the element.
    - `row`: the row index.
    - `col`: the element index within the row.
    @ret
    - A mutable pointer to the selected element.
    - `null` if `row` does not identify a row.
    @req
    - `col` is in `[0, arr.len)`.
**/
template<SomeMultiArray Arr>
inln fn get_elm(Arr& arr, isize row, isize col) noexce -> mutaptr
{
    cx_assert(col >= 0 && col < arr.len);
    return _get_multi_elm<mutaptr>(arr.ptrs, row, col, index_seq<Arr::rows>{});
}

/**
    Returns a read-only address to an element selected by runtime indices.
    @arg
    - `arr`: the multi-array containing the element.
    - `row`: the row index.
    - `col`: the element index within the row.
    @ret
    - A read-only pointer to the selected element.
    - `null` if `row` does not identify a row.
    @req
    - `col` is in `[0, arr.len)`.
**/
template<SomeMultiArray Arr>
inln fn get_elm(Arr const& arr, isize row, isize col) noexce -> readptr
{
    cx_assert(col >= 0 && col < arr.len);
    return _get_multi_elm<readptr>(arr.ptrs, row, col, index_seq<Arr::rows>{});
}

template<SomeMultiArray Arr, isize... I, typename... Ts>
inln priv fn _append_multi_rows(Arr& arr, IndexSeq<I...>, Ts&&... values) noexce -> void
{
    ((get<I>(arr.ptrs)[arr.len] = forward<Ts>(values)), ...);
}

/**
    Appends one value to every row and grows shared storage when needed.
    @par
    - `Arr`: the multi-array type.
    - `Ts`: the value types, one for each row.
    @arg
    - `arr`: the multi-array to modify.
    - `values`: the values to append in row order.
    @ret
    - `none` if all values are appended.
    - The allocator error if required growth fails.
**/
template<SomeMultiArray Arr, typename... Ts>
fn append(Arr& arr, Ts&&... values) noexce -> ErrorCode with (sizeof...(Ts) == Arr::rows)
{
    if (arr.len == arr.cap) {
        cx_assert(arr.cap <= ISIZE_MAX / 2);
        auto err = reserve(arr, arr.cap > 0 ? arr.cap * 2 : 1)
            or_return err;
    }
    _append_multi_rows(arr, index_seq<Arr::rows>{}, forward<Ts>(values)...);
    arr.len++;
    cx_assert(_rep_ok(arr, index_seq<Arr::rows>{}));
    return none;
}

// Testing

#if defined(CX_TEST_MULTI_ARRAY)
CX_TEST_DEFINE(multi_array_basic)
{
    auto [arr, err] = make_multi_array<i32, f64>(2);
    cx_assert_hard(!err, "Validation failed");
    cx_assert_hard(!append(arr, i32(10), f64(1.5)), "Validation failed");
    cx_assert_hard(!reserve(arr, 8), "Validation failed");
    cx_assert_hard(get_elm<0>(arr, 0) == 10 && get_elm<1>(arr, 0) == 1.5, "Validation failed");
    cx_assert_hard(!resize(arr, 3), "Validation failed");
    cx_assert_hard(get_elm<0>(arr, 2) == 0, "Validation failed");
    cx_assert_hard(!shrink(arr), "Validation failed");
    cx_assert_hard(arr.len == 3 && arr.cap == 3, "Validation failed");
    cx_assert_hard(!free(arr), "Validation failed");
}
#endif

}       // namespace arr
}       // namespace cx
#endif  // CX_ARR_MULTI_ARRAY_HH
