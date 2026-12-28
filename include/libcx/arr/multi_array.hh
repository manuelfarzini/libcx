#ifndef CX_ARR_MULTI_ARRAY_HH
#define CX_ARR_MULTI_ARRAY_HH

#include "libcx/arr/growth.hh"
#include "libcx/arr/slice.hh"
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

    odef glob cons isize rows = sizeof...(Ts);
    Tuple<Ts*...> ptrs;
    isize      len;
    isize      cap;
    Allocator  alc;
};

CX_CONCEPT_GEN_TEMPL(MultiArray, is_multi_array, SomeMultiArray, PlainPassiveType... Ts, Ts...);

template<PlainPassiveType... Ts, isize... I>
inln fn _rep_ok(MultiArray<Ts...> const& arr, IndexSeq<I...>) noexce -> b32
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
    @ret
    - The array handle and `none` if allocation succeeds.
    - An empty array and `Err_InvalidArg` if `cap` is negative.
    - An empty array and the allocator error if allocation fails.
    @inf
    - A zero capacity produces an empty array without allocating storage.
**/
template<PlainPassiveType... Ts>
inln fn _make_multi_array(
    isize cap, Allocator alc, AllocMode mode
) noexce -> Res<MultiArray<Ts...>, ErrorCode> with (sizeof...(Ts) > 1) {
    if (cap < 0) {
        return {MultiArray<Ts...>{{}, 0, 0, alc}, Err_InvalidArg};
    }
    if (cap == 0) {
        return {MultiArray<Ts...>{{}, 0, 0, alc}, none};
    }
    auto [ptr, err] = _multi_mem_alloc<Ts...>(alc, cap, mode)
        or_return {MultiArray<Ts...>{{}, 0, 0, alc}, err};
    multi_init_uninit<Ts...>(ptr, cap, 0, cap);
    auto arr = MultiArray<Ts...>{multi_bind<Ts...>(ptr, cap), 0, cap, alc};
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return {arr, none};
}

template<PlainPassiveType... Ts>
inln fn make_multi_array(
    isize cap, Allocator alc = default_allocator()
) noexce -> Res<MultiArray<Ts...>, ErrorCode> with (sizeof...(Ts) > 1) {
    return _make_multi_array<Ts...>(cap, alc, AllocMode_Alloc);
}

template<PlainPassiveType... Ts>
inln fn make_multi_array_non_zeroed(
    isize cap, Allocator alc = default_allocator()
) noexce -> Res<MultiArray<Ts...>, ErrorCode> with (sizeof...(Ts) > 1) {
    return _make_multi_array<Ts...>(cap, alc, AllocMode_AllocNonZeroed);
}

template<typename... Ts>
odef cons isize _multi_row_stride = (size_of(Ts) + ...);

template<typename... Ts>
odef cons isize _multi_growth_limit =
    (ISIZE_MAX - ((align_of(Ts) - 1) + ...)) / _multi_row_stride<Ts...>;

template<PlainPassiveType... Ts>
fn _make_multi_with_length(
    TypeSeq<Ts...>, isize len, isize cap, Allocator a, AllocMode mode
) noexce -> Res<MultiArray<Ts...>, ErrorCode> {
    MultiArray<Ts...> empty{{}, 0, 0, a};
    if (len < 0 || cap < len || cap > _multi_growth_limit<Ts...>) {
        return {empty, Err_InvalidArg};
    }
    auto [arr, err] = _make_multi_array<Ts...>(cap, a, mode)
        or_return {empty, err};
    arr.len = len;
    return {arr, none};
}

/** Allocates and sets the shape of an owned multi-array without running C++ initializers. **/
template<SomeMultiArray Arr>
fn cx_make(isize len, isize cap, Allocator a = default_allocator()) noexce -> Res<Arr, ErrorCode>
{
    return _make_multi_with_length(typename Arr::Types{}, len, cap, a, AllocMode_Alloc);
}

template<SomeMultiArray Arr>
inln fn cx_make(isize len = 0, Allocator a = default_allocator()) noexce -> Res<Arr, ErrorCode>
{
    return cx_make<Arr>(len, len, a);
}

template<SomeMultiArray Arr>
fn cx_make_non_zeroed(
    isize len, isize cap, Allocator a = default_allocator()
) noexce -> Res<Arr, ErrorCode> {
    return _make_multi_with_length(typename Arr::Types{}, len, cap, a, AllocMode_AllocNonZeroed);
}

template<SomeMultiArray Arr>
fn cx_make_non_zeroed(
    isize len = 0, Allocator a = default_allocator()
) noexce -> Res<Arr, ErrorCode> {
    return cx_make_non_zeroed<Arr>(len, len, a);
}

/**
    Grows every row to at least `new_cap` without changing the logical length.
    @arg
    - `arr`: the multi-array to grow.
    - `new_cap`: the requested capacity per row.
    @req
    - `new_cap` is nonnegative and the combined layout is representable by `isize`.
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
    new_cap = _array_grown_capacity(arr.cap, new_cap,
                                    _multi_growth_limit<Ts...>, _multi_row_stride<Ts...>);
    Allocator a = arr.alc.call != null ? arr.alc : default_allocator();
    auto [ptr, err] = multi_mem_resize_non_zeroed<Ts...>(
        a, get<0>(arr.ptrs), arr.cap, new_cap, arr.len
    ) or_return err;
    multi_init_uninit<Ts...>(ptr, new_cap, 0, new_cap);
    arr.ptrs = multi_bind<Ts...>(ptr, new_cap);
    arr.cap = new_cap;
    arr.alc = a;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

/**
    Sets the shared logical length and zeroes newly exposed element bytes by default.
    @arg
    - `arr`: the multi-array to resize.
    - `new_len`: the requested logical length.
    @ret
    - `none` if the length is changed.
    - `Err_InvalidArg` if `new_len` is negative.
    - The allocator error if storage growth fails.
    - The error returned by `mem_zero` if zeroing fails.
    @inf
    - Zero bytes do not necessarily represent a valid value of each element type.
**/
template<PlainPassiveType... Ts>
fn resize(MultiArray<Ts...>& arr, isize new_len) noexce -> ErrorCode
{
    if (new_len < 0) {
        return Err_InvalidArg;
    }
    auto err = reserve(arr, new_len)
        or_return err;
    if (new_len > arr.len) {
        err = multi_init_zero<Ts...>(get<0>(arr.ptrs), arr.cap, arr.len, new_len - arr.len)
          or_return err;
    }
    arr.len = new_len;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

template<PlainPassiveType... Ts>
fn resize_non_zeroed(MultiArray<Ts...>& arr, isize new_len) noexce -> ErrorCode
{
    if (new_len < 0) {
        return Err_InvalidArg;
    }
    auto err = reserve(arr, new_len) or_return err;
    if (new_len > arr.len) {
        multi_init_uninit<Ts...>(get<0>(arr.ptrs), arr.cap, arr.len, new_len - arr.len);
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
        auto [_, err] = mem_free_size(arr.alc, get<0>(arr.ptrs), multi_size_of<Ts...>(arr.cap))
            or_return err;
        arr.ptrs = {};
        arr.cap = 0;
        return none;
    }
    auto [ptr, err] = multi_mem_resize_non_zeroed<Ts...>(
        arr.alc, get<0>(arr.ptrs), arr.cap, arr.len, arr.len
    ) or_return err;
    multi_init_uninit<Ts...>(ptr, arr.len, 0, arr.len);
    arr.ptrs = multi_bind<Ts...>(ptr, arr.len);
    arr.cap = arr.len;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
    return none;
}

/** Releases the shared allocation without modifying the descriptor or destroying elements. **/
template<PlainPassiveType... Ts>
inln fn cx_delete(MultiArray<Ts...> arr) noexce -> ErrorCode
{
    return mem_free_size(arr.alc, get<0>(arr.ptrs), multi_size_of<Ts...>(arr.cap)).e1;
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
    auto err = cx_delete(arr)
        or_return err;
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
inln fn _get_multi_elm(Ptrs const& ptrs, isize row, isize col, IndexSeq<I...>) noexce -> Ptr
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

template<PlainPassiveType... Ts, isize... I>
inln fn _append_multi_rows(
    MultiArray<Ts...>& arr, IndexSeq<I...>, Tuple<Ts...> const& values
) noexce -> void {
    (mem_copy(get<I>(arr.ptrs) + arr.len, &get<I>(values), 1), ...);
}

/**
    Appends one value to every row and grows shared storage when needed.
    @par
    - `Ts`: the row types.
    - `Us`: the value types, one for each row.
    @arg
    - `arr`: the multi-array to modify.
    - `values`: the values to append in row order.
    @ret
    - `none` if all values are appended.
    - The allocator error if required growth fails.
**/
template<PlainPassiveType... Ts, typename... Us>
fn append(MultiArray<Ts...>& arr, Us&&... values) noexce -> ErrorCode
    with (sizeof...(Ts) == sizeof...(Us))
{
    Tuple<Ts...> elems{Ts(forward<Us>(values))...};
    if (arr.len == arr.cap) {
        if (arr.len >= _multi_growth_limit<Ts...>) {
            return AllocErr_Exhausted;
        }
        auto err = reserve(arr, arr.len + 1)
            or_return err;
    }
    _append_multi_rows(arr, index_seq<sizeof...(Ts)>{}, elems);
    arr.len++;
    cx_assert(_rep_ok(arr, index_seq<sizeof...(Ts)>{}));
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
