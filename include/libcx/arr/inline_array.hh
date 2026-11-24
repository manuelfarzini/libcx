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
#include "libcx/arr/slice.hh"

namespace cx {
inline namespace arr {

/// Contiguous `buf`fer of `T` objects with a fixed `cap`acity `C`
/// and a `len`gth indicating current active elements.
/**
    Fixed-capacity inline storage with a runtime number of live elements.
    @par
    - `Tp`: passive element type.
    - `Cap`: positive element capacity.
    - `Sz`: length type.
    @inv
    - `0 <= len <= cap`.
**/
template<typename Tp, usize Cap, typename Sz = usize>
struct InlineArray
{
    static_assert(Cap > 0, "Array capacity must be greater than zero");
    static_assert(is_passive_value<Tp>, "Element type `T` must be passive");
    CX_DEFINE_MEMBER_TYPES(Tp, Sz);
    using Self = InlineArray<Elem, Cap, Size>;

    inline static cons Size  cap{Cap};
    Elem                     buf[Cap]{};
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

/// Equality operator.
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

/// Comparison operator.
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

/** Constructs an inline array from the supplied values. **/
template<typename E, typename... Es>
cons fn inline_array(E&& value, Es&&... values) noexce -> InlineArray<PlainT<E>, 1 + sizeof...(Es)>
    with (PassiveValue<PlainT<E>> && (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    return {{forward<E>(value), forward<Es>(values)...}, 1 + sizeof...(Es)};
}

/// Returns `true` if the array is empty.
/** Returns whether `arr` contains no live elements. **/
cons fn is_empty(SomeInlineArray auto arr) noexce -> b32
{
    return arr.len == 0;
}

/// Returns `true` if the array is full.
/** Returns whether `arr` has reached its fixed capacity. **/
cons fn is_full(SomeInlineArray auto arr) noexce -> b32
{
    return arr.len == arr.cap;
}

/// Shifts the `arr`'s elements to the right from `i` to `j` by `off` positions.
/// Returns `true` if the shift was successful.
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

/// Shifts the `arr`'s elements to the left from `i` to `j` by `off` positions.
/// Returns `true` if the shift was successful.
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

///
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

///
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

///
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

/// Find operation with `key` whose type may differ from the `ElemType`
/// in `arr` and using a custom comparator not provided by `cx::uti::`.
/// Assumes the array is sorted in ascending order.
/// Returns the insert position `-i - 1` if not found, otherwise `i`,
/// where `i` is the index.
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

///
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

/** Discards all live elements without changing storage or capacity. **/
template<SomeInlineArray Arr>
inln fn clear(Arr& arr) noexce -> void
{
    arr.len = 0;
}

/** Sets each live element to `value`. **/
template<SomeInlineArray Arr>
inln fn fill(Arr& arr, ElemIn<Arr> value) noexce -> void
{
    fill(slice(arr), value);
}

/** Copies up to the fixed array's live length; returns the number copied. **/
template<SomeInlineArray Arr, typename E>
inln fn copy(Arr& arr, Slice<E> src) noexce -> isize with same_as<ElemIn<Arr> const, E const>
{
    return copy(slice(arr), src);
}

/** Changes logical length within fixed capacity, value-initializing newly exposed elements. **/
template<SomeInlineArray Arr>
fn resize(Arr& arr, SizeIn<Arr> new_len) noexce -> ErrorCode
{
    if (new_len < 0 || new_len > arr.cap) {
        return Err_InvalidArg;
    }
    if (new_len > arr.len) {
        init_value<ElemIn<Arr>>(arr.buf + arr.len, new_len - arr.len);
    }
    arr.len = new_len;
    return none;
}

/**
    Inserts a range at `index`, supporting self-insertion without allocation.
    @req
    - For positive `count`, an external, non-null `src` provides that many live,
      aligned, accessible elements.
    @ret
    - Invalid bounds, internal source ranges, or insufficient capacity return `Err_InvalidArg`.
    - A null source with positive `count` returns `Err_NullPtr`; failures leave `arr` unchanged.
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

/** Appends one value, returning `Err_InvalidArg` when the fixed capacity is full. **/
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
