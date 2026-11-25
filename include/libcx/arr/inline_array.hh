/** @file libcx/arr/inline_array.hh **/

#ifndef CX_ARR_INLINE_ARRAY_HH
#define CX_ARR_INLINE_ARRAY_HH

#include "libcx/trait/lifetime.hh"
#include "libcx/conf/macro.hh"
#include "libcx/uti/utilities.hh"
#include "libcx/uti/iterator.hh"
#include "libcx/uti/members.hh"
#include "libcx/uti/compare.hh"
#include "libcx/mem/common.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/arr/slice.hh"

namespace cx {
inline namespace arr {

/**
    An inline array with fixed capacity and a runtime number of live elements.
    @par
    - `Tp`: the passive element type.
    - `Cap`: the fixed element capacity.
    - `Sz`: the type used for the live length.
    @rep
    - `buf`: the inline element storage.
    - `len`: the number of live elements.
    - `cap`: the fixed capacity.
    @inv
    - `0 <= len <= cap`.
    @inf
    - The element storage is part of the array object and is not separately allocated.
**/
template<typename Tp, usize Cap, typename Sz = usize>
struct InlineArray
{
    static_assert(Cap > 0, "Array capacity must be greater than zero");
    static_assert(is_passive_type<Tp>, "Element type `T` must be passive");
    CX_DEFINE_MEMBER_TYPES(Tp, Sz);
    using Self = InlineArray<Elem, Cap, Size>;

    inline static cons Size  cap{Cap};
    Elem                     buf[Cap];
    Size                     len{};

    inln cons fn operator[](usize const i) noexce -> Elem& { return buf[i]; }
    inln cons fn operator[](usize const i) const noexce -> Elem const& { return buf[i]; }

    inln cons fn begin() noexce -> Iter { return buf; }
    inln cons fn end() noexce -> Iter { return buf + len; }
    inln cons fn begin() const noexce -> Kter { return buf; }
    inln cons fn end() const noexce -> Kter { return buf + len; }
};

CX_CONCEPT_GEN_TEMPL(InlineArray, is_inline_array, SomeInlineArray,
                     VA_(typename Tp, usize Cap, typename Sz), VA_(Tp, Cap, Sz));

/**
    Compares two inline arrays for element-wise equality.
    @arg
    - `a`: the first array.
    - `b`: the second array.
    @ret
    - `true` if the arrays have equal lengths and corresponding elements compare equal.
    - `false` otherwise.
**/
cons fn operator==(SomeInlineArray auto const& a, SomeInlineArray auto const& b) noexce -> b32
{
    if (readptr(&a) == readptr(&b)) {
        return true;
    }
    if (a.len != b.len) {
        return false;
    }

    for (usize i = 0; i < a.len; i++) {
        if (a[i] != b[i]) {
            return false;
        }
    }

    return true;
}

cons fn operator!=(SomeInlineArray auto const& a, SomeInlineArray auto const& b) noexce -> b32
{
    return !(a == b);
}

/**
    Compares two inline arrays lexicographically.
    @arg
    - `a`: the first array.
    - `b`: the second array.
    @ret
    - A negative value if `a` precedes `b`.
    - Zero if the arrays are equal.
    - A positive value if `a` follows `b`.
**/
cons fn operator<=>(SomeInlineArray auto const& a, SomeInlineArray auto const& b) noexce -> i8
{
    if (a.len < b.len) {
        return -1;
    }
    if (a.len > b.len) {
        return 1;
    }
    for (usize i = 0; i < a.len; i++) {
        if (a[i] < b[i]) {
            return -1;
        }
        if (a[i] > b[i]) {
            return 1;
        }
    }
    return 0;
}

// Inline Array public API

/**
    Constructs an inline array containing the supplied values.
    @par
    - `E`: the type of the supplied values.
    - `Es`: the types of any additional supplied values.
    @arg
    - `value`: the first value.
    - `values`: the remaining values.
    @ret
    - An inline array whose capacity and length equal the number of supplied values.
**/
template<typename E, typename... Es>
cons fn inline_array(E&& value, Es&&... values) noexce -> InlineArray<PlainT<E>, 1 + sizeof...(Es)>
    with (PassiveType<PlainT<E>> && (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    return {{forward<E>(value), forward<Es>(values)...}, 1 + sizeof...(Es)};
}

/**
    Determines whether the array contains no live elements.
    @arg
    - `arr`: the array to inspect.
    @ret
    - `true` if `arr.len` is zero and `false` otherwise.
**/
cons fn is_empty(SomeInlineArray auto arr) noexce -> b32
{
    return arr.len == 0;
}

/**
    Determines whether the array has reached its fixed capacity.
    @arg
    - `arr`: the array to inspect.
    @ret
    - `true` if `arr.len` equals `arr.cap` and `false` otherwise.
**/
cons fn is_full(SomeInlineArray auto arr) noexce -> b32
{
    return arr.len == arr.cap;
}

/**
    Moves the elements in `[i, j]` right by `off` positions.
    @arg
    - `arr`: the array to modify.
    - `i`: the first element index.
    - `j`: the last element index.
    - `off`: the number of positions to move the range.
    @ret
    - `true` if the range is moved.
    - `false` if the requested range cannot be moved.
**/
template<SomeInlineArray Arr, typename Size = SizeIn<Arr>>
inln cons fn shift_right(Arr& arr, Size i, Size j, Size off) noexce -> b32
{
    if (off == 0 || j >= arr.cap || i >= j || i + off > j) {
        return false;
    }

    for (; j >= i; j--) {
        arr[j] = arr[j - off];
    }

    return true;
}

/**
    Moves the elements in `[i, j)` left by `off` positions.
    @arg
    - `arr`: the array to modify.
    - `i`: the first element index.
    - `j`: the end index of the range.
    - `off`: the number of positions to move the range.
    @ret
    - `true` if the range is moved.
    - `false` if the requested range cannot be moved.
**/
template<SomeInlineArray Arr, typename Size = SizeIn<Arr>>
inln cons fn shift_left(Arr& arr, Size i, Size j, Size off) noexce -> b32
{
    if (off == 0 || j >= arr.cap || i >= j || i + off > j) {
        return false;
    }
    for (; i < j - off; i++) {
        arr[i] = arr[i + off];
    }
    return true;
}

/**
    Appends `num` copies of a value to the array.
    @par
    - `Arr`: the inline array type.
    - `Size`: the count type.
    - `Args`: the supplied value types.
    @arg
    - `arr`: the array to modify.
    - `num`: the number of copies to append.
    - `args`: the arguments used to initialize the appended elements.
    @ret
    - `none` if the values are appended.
    - `Err_InvalidArg` if `num` is negative or exceeds the remaining capacity.
    @inf
    - One value is initialized from `args` and copied into each appended element.
**/
template<SomeInlineArray Arr, typename Size = SizeIn<Arr>, typename... Args>
cons fn push_back(Arr& arr, Size num, Args&&... args) noexce -> ErrorCode
    with (same_or_cvref<ElemIn<Arr>, Args> && ...)
{
    if (num == 0) {
        return none;
    }
    if (num < 0 || num > arr.cap - arr.len) {
        return Err_InvalidArg;
    }
    init_args<ElemIn<Arr>>(&arr.buf[arr.len], num, args...);
    arr.len += num;
    return none;
}

/**
    Appends values from an initializer list.
    @par
    - `Arr`: the inline array type.
    - `Elm`: the initializer-list element type.
    @arg
    - `arr`: the array to modify.
    - `lst`: the values to append.
    @ret
    - `true` if all values are appended.
    - `false` if the list exceeds the remaining capacity.
**/
template<SomeInlineArray Arr, typename Elm = ElemIn<Arr>>
fn push_back(Arr& arr, initls<Elm> lst) noexce -> b32
{
    if (lst.size() > arr.cap - arr.len) {
        return false;
    }
    if (lst.size() == 0) {
        return true;
    }
    init_list<ElemIn<Arr>>(&arr.buf[arr.len], lst);
    arr.len += lst.size();
    return true;
}

/**
    Removes the last element and stores it in `res`.
    @par
    - `Arr`: the inline array type.
    - `Elm`: the result element type.
    @arg
    - `arr`: the array to modify.
    - `res`: the location for the removed value.
    @ret
    - `true` if an element is removed.
    - `false` if the array is empty.
**/
template<SomeInlineArray Arr, typename Elm = ElemIn<Arr>>
fn pop_back(Arr& arr, Elm& res) noexce -> b32
{
    if (arr.len == 0) {
        return false;
    }
    res = arr[arr.len - 1];
    arr.len--;
    return true;
}

/**
    Finds `elm` in an ordered array.
    @par
    - `Arr`: the inline array type.
    - `Elm`: the lookup value type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the ordered array to search.
    - `elm`: the value to find.
    - `cmp`: the ordering relation used by the search.
    @ret
    - The index of an equal element if found.
    - The encoded insertion position `-i - 1` if no equal element exists.
    @req
    - `arr` is ordered according to `cmp`.
**/
template<SomeInlineArray Arr, typename Elm, OrderType Cmp = Lne>
cons fn find(Arr& arr, Elm&& elm, Cmp cmp = lne) noexce -> isize
    with is_total_ordered<ElemIn<Arr>> && same_or_cvref<ElemIn<Arr>, Elm>
{
    isize i;
    if constexpr (same_as<Cmp, Lne>) {
        i = 0;
        while (i < arr.len && cmp(arr[i], elm)) {
            i++;
        }
        if (i < arr.len && eq(arr[i], elm)) {
            return i;
        }

    } else if constexpr (same_as<Cmp, Gne>) {
        i = arr.len;
        while (i > 0 && cmp(arr[i - 1], elm)) {
            i--;
        }
        if (i > 0 && eq(arr[i - 1], elm)) {
            return i - 1;
        }
    }

    return -i - 1;
}

/**
    Finds `key` in an ascending array using a custom comparator.
    @par
    - `Arr`: the inline array type.
    - `Key`: the lookup key type.
    - `Cmp`: the comparator type.
    @arg
    - `arr`: the ordered array to search.
    - `key`: the value to find.
    - `cmp`: the comparator used to order elements and keys.
    @ret
    - The index of `key` if an equal element is found.
    - The encoded insertion position `-i - 1` otherwise.
    @req
    - `arr` is sorted in ascending order according to `cmp`.
**/
// FIX:(manu) custom is_callable with parameters to add in the requires
// is_callable<Cmp, ElemIn<Arr>, PlainT<Key>>
template<SomeInlineArray Arr, typename Key, typename Cmp>
cons fn find(Arr& arr, Key&& key, Cmp cmp) noexce -> isize
    with (!SomeComparator<Cmp> &&
          is_total_ordered<ElemIn<Arr>> &&
          is_total_ordered_w<ElemIn<Arr>, PlainT<Key>>)
{
    usize i = 0;
    while (i < arr.len && cmp(arr[i], key)) {
        i++;
    }
    if (i < arr.len && !cmp(arr[i], key) && eq(arr[i], key)) {
        return (isize)i;
    }
    return -i - 1;
}

/**
    Inserts `elm` into the ordered array.
    @par
    - `Arr`: the inline array type.
    - `Elm`: the element type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the array to modify.
    - `elm`: the value to insert.
    - `cmp`: the ordering relation used to find the insertion position.
    @ret
    - The insertion index if insertion succeeds.
    - `-1` if the array is full or an equal value already exists.
    @req
    - `arr` is ordered according to `cmp`.
**/
template<SomeInlineArray Arr, typename Elm, OrderType Cmp = Lne>
cons fn insert(Arr& arr, Elm&& elm, Cmp cmp = lne) noexce -> isize
    with is_total_ordered<ElemIn<Arr>> && same_or_cvref<ElemIn<Arr>, Elm>
{
    if (arr.len == arr.cap) {
        return -1;
    }

    ElemIn<Arr> value = elm;

    isize i = arr::find(arr, elm, cmp);
    if (i >= 0) {
        return -1;
    }
    i = -i - 1;

    for (isize j = arr.len; j > i; j--) {
        arr[j] = arr[j - 1];
    }

    mem_copy(arr.buf + i, &value, 1);
    arr.len++;
    return i;
}

template<SomeInlineArray Arr>
inln cons fn slice(Arr& arr) noexce -> Slice<rm_ptr<declt(arr.begin())>>
{
    return {arr.begin(), isize(arr.len)};
}

template<SomeInlineArray Arr>
inln cons fn slice(Arr& arr, isize lo, isize hi) noexce -> declt(slice(arr))
{
    return slice(slice(arr), lo, hi);
}

/**
    Discards all live elements without changing storage or capacity.
    @par
    - `Arr`: the inline array type.
    @arg
    - `arr`: the array to clear.
    @inf
    - The element values remain in storage but are outside the logical range.
**/
template<SomeInlineArray Arr>
inln fn clear(Arr& arr) noexce -> void
{
    arr.len = 0;
}

/**
    Sets each live element to `value`.
    @arg
    - `arr`: the array whose elements are set.
    - `value`: the value copied to each live element.
**/
template<SomeInlineArray Arr>
inln fn fill(Arr& arr, ElemIn<Arr> value) noexce -> void
{
    fill(slice(arr), value);
}

/**
    Copies values from `src` up to the live length of `arr`.
    @par
    - `Arr`: the inline array type.
    - `E`: the source element type.
    @arg
    - `arr`: the destination array.
    - `src`: the source view.
    @ret
    - The number of elements copied.
**/
template<SomeInlineArray Arr, typename E>
inln fn copy(Arr& arr, Slice<E> src) noexce -> isize with same_as<ElemIn<Arr> const, E const>
{
    return copy(slice(arr), src);
}

/**
    Changes the logical length within the fixed capacity.
    @par
    - `Arr`: the inline array type.
    @arg
    - `arr`: the array to resize.
    - `new_len`: the requested logical length.
    - `flags`: whether newly exposed elements are zeroed.
    @ret
    - `none` if the length is changed.
    - `Err_InvalidArg` if `new_len` is outside `[0, arr.cap]`.
    - The error returned by `mem_zero` if zeroing fails.
    @inf
    - Newly exposed element bytes are zeroed by default.
    - `AllocFlag_None` leaves newly exposed element bytes unchanged.
    - Zero bytes do not necessarily represent a valid value of the element type.
**/
template<SomeInlineArray Arr>
fn resize(Arr& arr, SizeIn<Arr> new_len, AllocFlag flags = AllocFlag_Zero) noexce -> ErrorCode
{
    if (new_len < 0 || new_len > arr.cap) {
        return Err_InvalidArg;
    }
    if (new_len > arr.len) {
        if (flags & AllocFlag_Zero) {
            auto err = init_zero<ElemIn<Arr>>(arr.buf + arr.len, new_len - arr.len) or_return err;
        } else {
            init_uninit<ElemIn<Arr>>(arr.buf + arr.len, new_len - arr.len);
        }
    }
    arr.len = new_len;
    return none;
}

/**
    Inserts a range at `index` without allocating storage.
    @par
    - `Arr`: the inline array type.
    @arg
    - `arr`: the array to modify.
    - `index`: the insertion position.
    - `src`: the first source element.
    - `count`: the number of source elements.
    @req
    - `index` is in `[0, arr.len]`.
    - For positive `count`, an external `src` provides that many live and accessible elements.
    @ret
    - `none` if the elements are inserted.
    - `Err_InvalidArg` if bounds, source range, or capacity are invalid.
    - `Err_NullPtr` if `src` is null and `count` is positive.
    @inf
    - The source may refer to a live range within `arr`.
    - Failure leaves `arr` unchanged.
**/
template<SomeInlineArray Arr>
fn insert_at(Arr& arr, isize index, ElemIn<Arr> const* src, isize count) noexce -> ErrorCode
{
    using Elem = ElemIn<Arr>;
    if (index < 0 || index > isize(arr.len) || count < 0 || count > isize(arr.cap - arr.len)) {
        return Err_InvalidArg;
    }
    if (count == 0) {
        return none;
    }
    if (src == null) {
        return Err_NullPtr;
    }
    isize source_offset = -1;
    if (uptr(src) >= uptr(arr.buf) &&
        uptr(src) - uptr(arr.buf) < uptr(arr.cap) * size_of(Elem))
    {
        source_offset = isize((uptr(src) - uptr(arr.buf)) / size_of(Elem));
        if (source_offset > isize(arr.len) || count > isize(arr.len) - source_offset) {
            return Err_InvalidArg;
        }
    }
    insert_elements(arr.buf, isize(arr.len), index, src, count, source_offset);
    arr.len += count;
    return none;
}

template<SomeInlineArray Arr>
inln fn insert_at(Arr& arr, isize index, ElemIn<Arr> value) noexce -> ErrorCode
{
    return insert_at(arr, index, &value, 1);
}

template<SomeInlineArray Arr, typename E>
inln fn insert_at(Arr& arr, isize index, Slice<E> src) noexce -> ErrorCode
    with same_as<ElemIn<Arr> const, E const>
{
    return insert_at(arr, index, src.ptr, src.len);
}

template<SomeInlineArray Arr, typename E>
inln fn append(Arr& arr, E const* src, isize count) noexce -> ErrorCode
    with same_as<ElemIn<Arr>, E>
{
    return insert_at(arr, isize(arr.len), src, count);
}

template<SomeInlineArray Arr>
inln fn append(Arr& arr, ZeroType, isize count) noexce -> ErrorCode
{
    return insert_at(arr, isize(arr.len), cast(ElemIn<Arr> const*, null), count);
}

template<SomeInlineArray Arr, typename E>
inln fn append(Arr& arr, Slice<E> src) noexce -> ErrorCode with same_as<ElemIn<Arr> const, E const>
{
    return append(arr, src.ptr, src.len);
}

/**
    Appends one value to the array.
    @par
    - `Arr`: the inline array type.
    @arg
    - `arr`: the array to modify.
    - `value`: the value to append.
    @ret
    - `none` if the value is appended.
    - `Err_InvalidArg` if the array is full.
**/
template<SomeInlineArray Arr>
inln fn push_tail(Arr& arr, ElemIn<Arr> value) noexce -> ErrorCode
{
    return insert_at(arr, isize(arr.len), &value, 1);
}

template<SomeInlineArray Arr>
fn ordered_remove(Arr& arr, isize index, isize count = 1) noexce -> ErrorCode
{
    if (index < 0 || index > isize(arr.len) || count < 0 || count > isize(arr.len) - index) {
        return Err_InvalidArg;
    }
    if (count > 0 && index + count < isize(arr.len)) {
        mem_move(arr.buf + index, arr.buf + index + count, arr.len - index - count);
    }
    arr.len -= count;
    return none;
}

template<SomeInlineArray Arr>
fn unordered_remove(Arr& arr, isize index) noexce -> ErrorCode
{
    if (index < 0 || index >= isize(arr.len)) {
        return Err_InvalidArg;
    }
    arr.len--;
    if (index < isize(arr.len)) {
        mem_move(arr.buf + index, arr.buf + arr.len, 1);
    }
    return none;
}

// Testing

#if defined(CX_TEST_INLINE_ARRAY)

CX_TEST_DEFINE(inline_array_compare)
{
    using namespace cx;
    InlineArray<i32, 8> a{};
    static_assert(same_as<declt(a == a), b32>);
    static_assert(same_as<declt(a != a), b32>);
    cx_assert_hard(a == a && !(a != a), "Invalid equality comparison");
    cx_assert_hard(!push_back(a, usize(1), i32(42)), "Validation failed");
    InlineArray<i32, 6> b{};
    b32 x = a > b;
    cx_assert_hard(x, "Validation failed");
}

#endif

}       // namespace arr
}       // namespace cx
#endif  // CX_ARR_INLINE_ARRAY_HH
