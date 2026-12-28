/** @file libcx/arr/dynamic_array.hh **/

#ifndef CX_ARR_DYNAMIC_ARRAY_HH
#define CX_ARR_DYNAMIC_ARRAY_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/trait.hh"
#include "libcx/concept.hh"
#include "libcx/uti/compare.hh"
#include "libcx/uti/iterator.hh"
#include "libcx/uti/members.hh"
#include "libcx/uti/tuple.hh"
#include "libcx/mem/common.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/arr/growth.hh"
#include "libcx/arr/slice.hh"

namespace cx {
inline namespace arr {

odef cons isize DYNAMIC_ARRAY_MIN_CAP = 16;

/**
    A dynamically allocated array of passive values.
    @par
    - `E`: the element type.
    - `S`: the type used for the array length and capacity.
    @rep
    - `buf`: the allocated element storage.
    - `len`: the number of live elements.
    - `cap`: the allocated element capacity.
    - `alc`: the allocator that owns `buf`.
    @inv
    - `0 <= len <= cap`.
    - Null storage has zero length and capacity.
    - Non-null storage has positive capacity.
    - Non-null storage is aligned for `E`.
    @inf
    - Storage is released only by calling `free`.
    - Growing the array may invalidate pointers and slices into its storage.
**/
template<PassiveType E, typename S = isize>
struct DynamicArray
{
    CX_DEFINE_MEMBER_TYPES(E, S);
    using Self = DynamicArray<E, S>;

    Iter       buf;
    Size       len;
    Size       cap;
    Allocator  alc;

    inln cons fn operator[](isize i) noexce -> Elem& { return buf[i]; }
    inln cons fn operator[](isize i) const noexce -> Elem const& { return buf[i]; }

    inln cons fn begin() noexce -> Iter { return buf; }
    inln cons fn end() noexce -> Iter { return len == 0 ? buf : buf + len; }
    inln cons fn begin() const noexce -> Kter { return buf; }
    inln cons fn end() const noexce -> Kter { return len == 0 ? buf : buf + len; }
};

template<typename E> DynamicArray(E) -> DynamicArray<E>;
template<typename E, typename... Es> DynamicArray(E, Es...) -> DynamicArray<enable_if<(same_as<E, Es> && ...), E>>;

CX_CONCEPT_GEN_TEMPL(DynamicArray, is_array, SomeDynamicArray, VA_(typename E, typename S),
                     VA_(E, S));

/**
    Compares two arrays for element-wise equality.
    @arg
    - `a`: the first array.
    - `b`: the second array.
    @ret
    - `true` if both arrays have equal lengths and corresponding elements compare equal.
    - `false` otherwise.
**/
cons fn operator==(SomeDynamicArray auto const& a, SomeDynamicArray auto const& b) noexce -> b32
{
    if (readptr(&a) == readptr(&b)) {
        return true;
    }
    if (a.len != b.len) {
        return false;
    }

    for (isize i = 0; i < isize(a.len); i++) {
        if (a[i] != b[i]) {
            return false;
        }
    }

    return true;
}

cons fn operator!=(SomeDynamicArray auto const& a, SomeDynamicArray auto const& b) noexce -> b32
{
    return !(a == b);
}

/**
    Compares two arrays lexicographically.
    @arg
    - `a`: the first array.
    - `b`: the second array.
    @ret
    - A negative value if `a` precedes `b`.
    - Zero if the arrays are equal.
    - A positive value if `a` follows `b`.
**/
cons fn operator<=>(SomeDynamicArray auto const& a, SomeDynamicArray auto const& b) noexce -> i8
{
    if (a.len < b.len) {
        return -1;
    }
    if (a.len > b.len) {
        return 1;
    }
    for (isize i = 0; i < isize(a.len); i++) {
        if (a[i] < b[i]) {
            return -1;
        }
        if (a[i] > b[i]) {
            return 1;
        }
    }
    return 0;
}

// TODO:(manu) To be implemented.
// inln cons fn _to_string(SomeDynamicArray auto const& arr) noexce -> String;

inln cons fn _rep_ok(SomeDynamicArray auto const& arr) noexce -> b32
{
    using Elem = ElemIn<declt(arr)>;

    if (arr.len < 0 || arr.cap < 0 || arr.len > arr.cap) {
        return false;
    }
    if (arr.buf == null) {
        return arr.len == 0 && arr.cap == 0;
    }
    if (arr.alc.call == null || arr.cap <= 0) {
        return false;
    }
    if (uptr(arr.buf) % uptr(align_of(Elem)) != 0) {
        return false;
    }
    return true;
}

template<SomeDynamicArray Arr>
inln cons fn _array_can_add(Arr const& arr, isize num) noexce -> b32
{
    isize len = isize(arr.len);
    if (num > ISIZE_MAX / size_of(ElemIn<Arr>) - len) {
        return false;
    }
    return isize(SizeIn<Arr>(len + num)) == len + num;
}

template<SomeDynamicArray Arr>
cons fn _make_dynamic_array(
    isize len, isize cap, Allocator a, AllocMode mode
) noexce -> Res<Arr, ErrorCode> {
    using E = ElemIn<Arr>;
    using S = SizeIn<Arr>;
    Arr empty{null, 0, 0, a};
    if (len < 0 || cap < len || cap > ISIZE_MAX / size_of(E) || isize(S(cap)) != cap) {
        return {empty, Err_InvalidArg};
    }
    if (cap == 0) {
        return {empty, none};
    }
    auto [buf, err] = _mem_alloc(a, mode, cap * size_of(E), align_of(E)) or_return {empty, err};
    init_uninit<E>(buf, cap);
    Arr arr{cast(E*, buf), S(len), S(cap), a};
    cx_assert(_rep_ok(arr));
    return {arr, none};
}

/**
    Allocates storage for at least `cap` elements without initializing the elements.
    @par
    - `E`: the passive element type.
    - `S`: the array length and capacity type.
    @arg
    - `cap`: the requested element capacity.
    - `alc`: the allocator that owns the array storage.
    @req
    - `cap` is nonnegative, its byte size is representable by `isize`, and the capacity
      is representable by `S`.
    @ret
    - The allocated empty array and `none` if allocation succeeds.
    - An empty array and `Err_InvalidArg` if `cap` is negative.
    - An empty array and the allocator error if allocation fails.
    @inf
    - Capacities below `DYNAMIC_ARRAY_MIN_CAP` are raised to that minimum.
**/
template<PassiveType E, typename S = isize>
cons fn make(
    isize cap, Allocator alc = default_allocator()
) noexce -> Res<DynamicArray<E, S>, ErrorCode> {
    if (cap >= 0 && cap < DYNAMIC_ARRAY_MIN_CAP) {
        cap = DYNAMIC_ARRAY_MIN_CAP;
    }
    return _make_dynamic_array<DynamicArray<E, S>>(0, cap, alc, AllocMode_Alloc);
}

template<PassiveType E, typename S = isize>
cons fn make_non_zeroed(
    isize cap, Allocator alc = default_allocator()
) noexce -> Res<DynamicArray<E, S>, ErrorCode> {
    if (cap >= 0 && cap < DYNAMIC_ARRAY_MIN_CAP) {
        cap = DYNAMIC_ARRAY_MIN_CAP;
    }
    return _make_dynamic_array<DynamicArray<E, S>>(0, cap, alc, AllocMode_AllocNonZeroed);
}

/** Allocates an array with an explicit length and capacity without running C++ initializers. **/
template<SomeDynamicArray Arr>
fn cx_make(isize len, isize cap, Allocator a = default_allocator()) noexce -> Res<Arr, ErrorCode>
{
    return _make_dynamic_array<Arr>(len, cap, a, AllocMode_Alloc);
}

template<SomeDynamicArray Arr>
inln fn cx_make(isize len = 0, Allocator a = default_allocator()) noexce -> Res<Arr, ErrorCode>
{
    return cx_make<Arr>(len, len, a);
}

template<SomeDynamicArray Arr>
fn cx_make_non_zeroed(
    isize len, isize cap, Allocator a = default_allocator()
) noexce -> Res<Arr, ErrorCode> {
    return _make_dynamic_array<Arr>(len, cap, a, AllocMode_AllocNonZeroed);
}

template<SomeDynamicArray Arr>
fn cx_make_non_zeroed(
    isize len = 0, Allocator a = default_allocator()
) noexce -> Res<Arr, ErrorCode> {
    return cx_make_non_zeroed<Arr>(len, len, a);
}

/**
    Creates an allocated array containing copies of the supplied values.
    @par
    - `S`: the array length and capacity type.
    - `E`: the type of the supplied values.
    - `Es`: the types of any additional supplied values.
    @arg
    - `a`: the allocator that owns the array storage.
    - `e`: the first value.
    - `es`: the remaining values.
    @ret
    - The populated array and `none` if allocation succeeds.
    - An empty array and the allocator error if allocation fails.
**/
template<typename S = isize, typename E, typename... Es>
cons fn dynamic_array(
    Allocator a, E&& e, Es&&... es
) noexce -> Res<DynamicArray<PlainT<E>, S>, ErrorCode>
    with (PassiveType<PlainT<E>, PlainT<Es>...> && (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    using Elem = PlainT<E>;

    isize n = 1 + isize(sizeof...(Es));
    auto [arr, err] = make_non_zeroed<Elem, S>(n, a)
        or_return {DynamicArray<Elem, S>{null, 0, 0, a}, err};

    Elem vals[]{forward<E>(e), forward<Es>(es)...};
    mem_copy(arr.buf, vals, n);
    arr.len = n;

    cx_assert(_rep_ok(arr));
    return {arr, none};
}

template<typename S = isize, typename E, typename... Es>
inln cons fn dynamic_array(E&& e, Es&&... es) noexce -> Res<DynamicArray<PlainT<E>, S>, ErrorCode>
    with (not same_as<PlainT<E>, Allocator> &&
          PassiveType<PlainT<E>, PlainT<Es>...> &&
          (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    return dynamic_array<S>(default_allocator(), forward<E>(e), forward<Es>(es)...);
}

/**
    Grows the array storage to at least `new_cap` without changing its length.
    @arg
    - `arr`: the array to grow.
    - `new_cap`: the requested element capacity.
    @req
    - `new_cap` is representable by the array size type.
    - The storage size for `new_cap` elements is representable by `isize`.
    @ret
    - `none` if the requested capacity is available.
    - The allocator error if storage cannot be grown.
    @inf
    - On allocation failure, the array retains its original storage and metadata.
**/
template<SomeDynamicArray Arr>
cons fn reserve(Arr& arr, SizeIn<Arr> new_cap) noexce -> ErrorCode
{
    using Elem = ElemIn<Arr>;
    using Size = SizeIn<Arr>;

    cx_assert(uptr(new_cap) <= uptr(ISIZE_MAX / size_of(Elem)));
    if (new_cap <= arr.cap) {
        return none;
    }
    // Capacity and byte-size representability are caller preconditions; allocator failure
    // remains recoverable and leaves the original array state intact.
    isize requested = isize(new_cap);
    if (requested < DYNAMIC_ARRAY_MIN_CAP) {
        requested = DYNAMIC_ARRAY_MIN_CAP;
    }
    isize grown = _array_grown_capacity(isize(arr.cap), requested,
                                       ISIZE_MAX / size_of(Elem), size_of(Elem));
    if (isize(Size(grown)) == grown) {
        requested = grown;
    }
    if (isize(Size(requested)) != requested) {
        return Err_InvalidArg;
    }
    new_cap = Size(requested);

    Allocator a = arr.alc.call != null ? arr.alc : default_allocator();
    auto [buf, err] = mem_resize_non_zeroed(
        a, arr.buf, isize(arr.cap) * size_of(Elem), requested * size_of(Elem), align_of(Elem)
    ) or_return err;

    init_uninit<Elem>(buf, requested);
    arr.buf = cast(Elem*, buf);
    arr.cap = new_cap;
    arr.alc = a;
    cx_assert(_rep_ok(arr));
    return none;
}

/**
    Sets the logical length and zeroes the bytes of newly exposed elements.
    @arg
    - `arr`: the array to resize.
    - `new_len`: the requested logical length.
    @ret
    - `none` if the length is changed.
    - `Err_InvalidArg` if `new_len` is negative.
    - The allocator error if growing storage fails.
    - The error returned by `mem_zero` if zeroing fails.
    @inf
    - Shrinking changes the logical length without releasing storage.
    - Zero bytes do not necessarily represent a valid value of the element type.
**/
template<SomeDynamicArray Arr>
cons fn resize(Arr& arr, SizeIn<Arr> new_len) noexce -> ErrorCode
{
    using Elem = ElemIn<Arr>;

    if (new_len < 0) {
        return Err_InvalidArg;
    }
    if (new_len > arr.cap) {
        auto err = reserve(arr, new_len)
            or_return err;
    }
    if (new_len > arr.len) {
        auto err = init_zero<Elem>(arr.buf + arr.len, new_len - arr.len) or_return err;
    }

    arr.len = new_len;
    cx_assert(_rep_ok(arr));
    return none;
}

template<SomeDynamicArray Arr>
cons fn resize_non_zeroed(Arr& arr, SizeIn<Arr> new_len) noexce -> ErrorCode
{
    if (new_len < 0) {
        return Err_InvalidArg;
    }
    auto err = reserve(arr, new_len) or_return err;
    if (new_len > arr.len) {
        init_uninit<ElemIn<Arr>>(arr.buf + arr.len, new_len - arr.len);
    }
    arr.len = new_len;
    cx_assert(_rep_ok(arr));
    return none;
}

/**
    Reduces capacity to the live length, subject to the minimum capacity of 16.
    @arg
    - `arr`: the array to shrink.
    @ret
    - `none` if the capacity is reduced or no change is needed.
    - The allocator error if shrinking fails.
    @inf
    - The minimum capacity is `DYNAMIC_ARRAY_MIN_CAP`.
    - Some allocators cannot reclaim or move storage when shrinking.
**/
template<SomeDynamicArray Arr>
cons fn shrink(Arr& arr) noexce -> ErrorCode
{
    using Elem = ElemIn<Arr>;
    using Size = SizeIn<Arr>;

    Size new_cap = arr.len > DYNAMIC_ARRAY_MIN_CAP ? arr.len : DYNAMIC_ARRAY_MIN_CAP;
    if (new_cap >= arr.cap) {
        return none;
    }

    // Allocators may keep the old block when asked to shrink. The returned
    // storage is still valid for `new_cap`, and ownership remains with `arr`.
    auto [buf, err] = mem_resize_non_zeroed(
        arr.alc, arr.buf, arr.cap * size_of(Elem), new_cap * size_of(Elem), align_of(Elem)
    ) or_return err;

    arr.buf = cast(Elem*, buf);
    arr.cap = new_cap;
    cx_assert(_rep_ok(arr));
    return none;
}

/** Releases an owned array without modifying its descriptor or destroying elements. **/
template<SomeDynamicArray Arr>
inln fn cx_delete(Arr arr) noexce -> ErrorCode
{
    return mem_free_size(arr.alc, arr.buf, isize(arr.cap) * size_of(ElemIn<Arr>)).e1;
}

/**
    Releases the array storage through its allocator and resets the array metadata.
    @arg
    - `arr`: the array to release.
    @ret
    - `none` if the storage is released or the array is already empty.
    - The allocator error if release fails.
    @inf
    - If release fails, the array retains its storage and metadata.
**/
template<SomeDynamicArray Arr>
fn free(Arr& arr) noexce -> ErrorCode
{
    auto err = cx_delete(arr)
        or_return err;

    arr.buf = null;
    arr.len = 0;
    arr.cap = 0;
    cx_assert(_rep_ok(arr));
    return none;
}

// XXX:(manu) Forwarding, do I want to do that?
/**
    Appends one value to the array and grows storage when needed.
    @arg
    - `arr`: the array to modify.
    - `elm`: the value to append.
    @ret
    - `none` if the value is appended.
    - `AllocErr_Exhausted` if adding the element would exceed the representable capacity.
    - The allocator error if the required growth fails.
**/
cons fn push_tail(SomeDynamicArray auto& arr, auto&& elm) noexce -> ErrorCode
    with same_or_cvref<elem_in(arr), declt(elm)>
{
    using Elem = elem_in(arr);
    Elem value = forward<declt(elm)>(elm);
    if (arr.len == arr.cap) unlike {
        if (!_array_can_add(arr, 1)) {
            return AllocErr_Exhausted;
        }
        auto err = reserve(arr, arr.len + 1)
            or_return err;
    }
    mem_copy(arr.buf + arr.len, &value, 1);
    arr.len++;
    return none;
}

// Now always returns a copy
/**
    Removes and returns the last value.
    @arg
    - `arr`: the array to modify.
    @ret
    - The removed value and `none` if the array is nonempty.
    - A value-initialized element and `Err_OpFail` if the array is empty.
**/
inln cons fn pop_back(SomeDynamicArray auto& arr) noexce -> Res<elem_in(arr), ErrorCode>
    with ValueInitble<elem_in(arr)>
{
    if (arr.len == 0) unlike {
        return {elem_in(arr){}, Err_OpFail};
    }
    arr.len--;
    return {arr.buf[arr.len], none};
}

/**
    Removes the first `off` elements while preserving the order of the remaining elements.
    @arg
    - `arr`: the array to modify.
    - `off`: the number of leading elements to remove.
    @ret
    - `none` if the elements are removed.
    - `Err_InvalidArg` if `off` is outside `[0, arr.len]`.
**/
inln cons fn lshift(SomeDynamicArray auto& arr, size_in(arr) off) noexce -> ErrorCode
{
    if (off < 0 || off > arr.len) unlike {
        return Err_InvalidArg;
    }
    if (off < arr.len) {
        mem_move(arr.buf, arr.buf + off, arr.len - off);
    }
    arr.len -= off;
    return none;
}

/**
    Moves the live elements right by `off` positions within the existing capacity.
    @arg
    - `arr`: the array to modify.
    - `off`: the number of positions to move the elements.
    @ret
    - `none` if the elements are moved.
    - `Err_InvalidArg` if the elements would exceed the capacity.
**/
inln cons fn rshift(SomeDynamicArray auto& arr, size_in(arr) off) noexce -> ErrorCode
{
    if (off < 0 || off > arr.cap - arr.len) unlike {
        return Err_InvalidArg;
    }
    if (arr.len > 0 && off > 0) {
        mem_move(arr.buf + off, arr.buf, arr.len);
    }
    return none;
}

template<SomeDynamicArray Arr, typename Size = SizeIn<Arr>>
inln cons fn lshift(Arr& arr, Size beg, Size end, Size off) noexce -> ErrorCode
{
    if (beg < 0 || off < 0 || beg > end || end > arr.cap || off > beg) unlike {
        return Err_InvalidArg;
    }
    if (beg < end) {
        mem_move(arr.buf + beg - off, arr.buf + beg, end - beg);
    }
    return none;
}

template<SomeDynamicArray Arr, typename Size = SizeIn<Arr>>
inln cons fn rshift(Arr& arr, Size beg, Size end, Size off) noexce -> b32
{
    if (beg < 0 || off < 0 || beg > end || end > arr.cap || off > arr.cap - end) unlike {
        return false;
    }

    if (beg < end) {
        mem_move(arr.buf + beg + off, arr.buf + beg, end - beg);
    }
    return true;
}

/**
    Finds the insertion position after the last element ordered before or equal to `key`.
    @par
    - `Arr`: the dynamic array type.
    - `Key`: the lookup key type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the sorted array to search.
    - `key`: the value to compare against.
    - `cmp`: the ordering relation used by the search.
    @ret
    - The encoded insertion position `-i - 1` where `i` follows the last matching value.
    @req
    - `arr` is ordered according to `cmp`.
    @inf
    - This overload accepts keys larger than 16 bytes by reference.
**/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
inln cons fn find_last(Arr const& arr, Key const& key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) > 16)
{
    if (arr.len <= 0) unlike {
        return -1;  // XXX:(manu)
    }
    isize i = 0;
    isize mid = arr.len / 2;
    if (!cmp(key, arr[mid])) {
        i = mid + 1;
    }
    for (; i < arr.len && !cmp(key, arr[i]);) {
        i = i + 1;
    }
    return -i - 1;
}

/**
    Finds the insertion position after the last element ordered before or equal to `key`.
    @par
    - `Arr`: the dynamic array type.
    - `Key`: the lookup key type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the sorted array to search.
    - `key`: the value to compare against.
    - `cmp`: the ordering relation used by the search.
    @ret
    - The index of the first equal element if one is found.
    - The encoded insertion position `-i - 1` otherwise.
    @req
    - `arr` is ordered according to `cmp`.
    @inf
    - This overload accepts keys of at most 16 bytes by value.
**/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
inln cons fn find_last(Arr const& arr, Key key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) <= 16)
{
    if (arr.len <= 0) unlike {
        return -1;  // XXX:(manu)
    }
    isize i = 0;
    isize mid = arr.len / 2;
    if (!cmp(key, arr[mid])) {
        i = mid + 1;
    }
    for (; i < arr.len && !cmp(key, arr[i]);) {
        i = i + 1;
    }
    return -i - 1;
}

/**
    Finds the first element ordered equal to or after `key`.
    @par
    - `Arr`: the dynamic array type.
    - `Key`: the lookup key type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the sorted array to search.
    - `key`: the value to compare against.
    - `cmp`: the ordering relation used by the search.
    @ret
    - The index of the first equal element if one is found.
    - The encoded insertion position `-i - 1` otherwise.
    @req
    - `arr` is ordered according to `cmp`.
    @inf
    - This overload accepts keys of at most 16 bytes by value.
**/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
inln cons fn find_first(Arr const& arr, Key const& key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) > 16)
{
    if (arr.len <= 0) unlike {
        return -1;
    }
    isize i = 0;
    isize mid = arr.len / 2;
    if (cmp(arr[mid], key)) {
        i = mid + 1;
    }
    for (; i < arr.len && cmp(arr[i], key);) {
        i = i + 1;
    }
    if (i < arr.len && eq(arr[i], key)) {
        return i;
    }
    return -i - 1;
}

/**
    Finds the first element ordered equal to or after `key`.
    @par
    - `Arr`: the dynamic array type.
    - `Key`: the lookup key type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the sorted array to search.
    - `key`: the value to compare against.
    - `cmp`: the ordering relation used by the search.
    @ret
    - The index of the first equal element if one is found.
    - The encoded insertion position `-i - 1` otherwise.
    @req
    - `arr` is ordered according to `cmp`.
    @inf
    - This overload accepts keys of at most 16 bytes by value.
**/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
inln cons fn find_first(Arr const& arr, Key key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) <= 16)
{
    if (arr.len <= 0) unlike {
        return -1;
    }
    isize i = 0;
    isize mid = arr.len / 2;
    if (cmp(arr[mid], key)) {
        i = mid + 1;
    }
    for (; i < arr.len && cmp(arr[i], key);) {
        i = i + 1;
    }
    if (i < arr.len && eq(arr[i], key)) {
        return i;
    }
    return -i - 1;
}

/**
    Inserts `key` into an ordered array.
    @par
    - `Arr`: the dynamic array type.
    - `Key`: the key type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the sorted array to modify.
    - `key`: the value to insert.
    - `cmp`: the ordering relation used to find the insertion position.
    @ret
    - The insertion index if insertion succeeds.
    - `-1` if the array is full and cannot grow.
    @req
    - `arr` is ordered according to `cmp`.
**/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
cons fn insert(Arr& arr, Key const& key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) > 16)
{
    ElemIn<Arr> value = key;
    isize i = -find_last(arr, key, cmp) - 1;
    if (arr.len >= arr.cap) {
        if (!_array_can_add(arr, 1)) {
            return -1;
        }
        auto err = reserve(arr, arr.len + 1)
            or_return -1;
    }
    rshift<Arr, isize>(arr, i, isize(arr.len), 1);
    mem_copy(arr.buf + i, &value, 1);
    arr.len += 1;
    return i;
}

/**
    Inserts `key` into an ordered array.
    @par
    - `Arr`: the dynamic array type.
    - `Key`: the key type.
    - `Cmp`: the ordering relation.
    @arg
    - `arr`: the sorted array to modify.
    - `key`: the value to insert.
    - `cmp`: the ordering relation used to find the insertion position.
    @ret
    - The insertion index if insertion succeeds.
    - `-1` if the array cannot grow.
    @req
    - `arr` is ordered according to `cmp`.
    @inf
    - This overload accepts keys of at most 16 bytes by value.
**/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
cons fn insert(Arr& arr, Key key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) <= 16)
{
    if (arr.len >= arr.cap) {
        if (!_array_can_add(arr, 1)) {
            return -1;
        }
        auto err = reserve(arr, arr.len + 1)
            or_return -1;
    }
    isize i = -find_last(arr, key, cmp) - 1;
    rshift<Arr, isize>(arr, i, isize(arr.len), 1);
    arr[i] = key;
    arr.len += 1;
    return i;
}

template<SomeDynamicArray Arr>
inln cons fn slice(Arr& arr) noexce -> Slice<rm_ptr<declt(arr.begin())>>
{
    return {arr.begin(), isize(arr.len)};
}

template<SomeDynamicArray Arr>
inln cons fn slice(Arr& arr, isize lo, isize hi) noexce -> declt(slice(arr))
{
    return slice(slice(arr), lo, hi);
}

template<SomeDynamicArray Arr>
inln cons fn is_empty(Arr const& arr) noexce -> b32
{
    return arr.len == 0;
}

template<SomeDynamicArray Arr>
inln cons fn is_full(Arr const& arr) noexce -> b32
{
    return arr.len == arr.cap;
}

template<SomeDynamicArray Arr>
inln fn clear(Arr& arr) noexce -> void
{
    arr.len = 0;
}

template<SomeDynamicArray Arr>
inln fn fill(Arr& arr, ElemIn<Arr> value) noexce -> void
{
    fill(slice(arr), value);
}

template<SomeDynamicArray Arr, typename E>
inln fn copy(Arr& arr, Slice<E> src) noexce -> isize with same_as<ElemIn<Arr> const, E const>
{
    return copy(slice(arr), src);
}

/**
    Inserts `count` elements at `index` and preserves their order.
    @par
    - `Arr`: the dynamic array type.
    @arg
    - `arr`: the array to modify.
    - `index`: the insertion position.
    - `src`: the first source element.
    - `count`: the number of source elements.
    @req
    - `index` is in `[0, arr.len]`.
    - `count` is nonnegative and representable by the array size type.
    - For positive `count`, `src` points to that many live and accessible elements.
    @ret
    - `none` if insertion succeeds.
    - `Err_NullPtr` if `src` is null and `count` is positive.
    - `Err_InvalidArg` if an internal source range is invalid.
    - `AllocErr_Exhausted` if the resulting length would exceed the representable capacity.
    - The allocator error if growing the array fails.
    @inf
    - `src` may refer to a live range within `arr`.
    - Successful growth can invalidate pointers and slices into `arr`.
    - Failure leaves the array unchanged.
**/
template<SomeDynamicArray Arr>
fn insert_at(Arr& arr, isize index, ElemIn<Arr> const* src, isize count) noexce -> ErrorCode
{
    using Elem = ElemIn<Arr>;
    using Size = SizeIn<Arr>;
    cx_assert(index >= 0 && index <= isize(arr.len));
    cx_assert(count >= 0);
    if (count == 0) {
        return none;
    }
    if (src == null) {
        return Err_NullPtr;
    }
    if (!_array_can_add(arr, count)) {
        return AllocErr_Exhausted;
    }
    isize new_len = isize(arr.len) + count;
    isize source_offset = -1;
    if (arr.buf != null && uptr(src) >= uptr(arr.buf) &&
        uptr(src) - uptr(arr.buf) < uptr(arr.cap) * size_of(Elem))
    {
        source_offset = isize((uptr(src) - uptr(arr.buf)) / size_of(Elem));
        if (source_offset > isize(arr.len) || count > isize(arr.len) - source_offset) {
            return Err_InvalidArg;
        }
    }
    auto err = reserve(arr, Size(new_len))
        or_return err;
    if (source_offset >= 0) {
        src = arr.buf + source_offset;
    }
    _insert_elements(arr.buf, isize(arr.len), index, src, count, source_offset);
    arr.len = Size(new_len);
    return none;
}

template<SomeDynamicArray Arr>
inln fn insert_at(Arr& arr, isize index, ElemIn<Arr> value) noexce -> ErrorCode
{
    return insert_at(arr, index, &value, 1);
}

template<SomeDynamicArray Arr, typename E>
inln fn insert_at(Arr& arr, isize index, Slice<E> src) noexce -> ErrorCode
    with same_as<ElemIn<Arr> const, E const>
{
    return insert_at(arr, index, src.ptr, src.len);
}

template<SomeDynamicArray Arr, typename E>
inln fn append(Arr& arr, E const* src, isize count) noexce -> ErrorCode
    with same_as<ElemIn<Arr>, E>
{
    return insert_at(arr, isize(arr.len), src, count);
}

template<SomeDynamicArray Arr>
inln fn append(Arr& arr, ZeroType, isize count) noexce -> ErrorCode
{
    return insert_at(arr, isize(arr.len), cast(ElemIn<Arr> const*, null), count);
}

template<SomeDynamicArray Arr, typename E>
inln fn append(Arr& arr, Slice<E> src) noexce -> ErrorCode with same_as<ElemIn<Arr> const, E const>
{
    return append(arr, src.ptr, src.len);
}

template<SomeDynamicArray Arr>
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

template<SomeDynamicArray Arr>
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

template<SomeDynamicArray Arr>
fn clone(Arr const& arr, Allocator alc = default_allocator()) noexce -> Res<Arr, ErrorCode>
{
    auto [out, err] = make_non_zeroed<ElemIn<Arr>, SizeIn<Arr>>(arr.len, alc)
        or_return {Arr{null, 0, 0, alc}, err};
    if (arr.len > 0) {
        mem_copy(out.buf, arr.buf, arr.len);
    }
    out.len = arr.len;
    return {out, none};
}

// Testing

#if defined(CX_TEST_DYNAMIC_ARRAY)

CX_TEST_DEFINE(dynamic_array_basic)
{
    auto [arr, err] = make<isize>(16);
    static_assert(same_as<declt(arr == arr), b32>);
    static_assert(same_as<declt(arr != arr), b32>);
    cx_assert_hard(!err, "Array allocation failed");
    cx_assert_hard(arr == arr && !(arr != arr), "Invalid equality comparison");
    for (isize i = 0; i < 10; i++) {
        cx_assert_hard(!push_tail(arr, i), "Append failed");
    }
    cx_assert_hard(arr.len == 10 && arr.buf[9] == 9, "Invalid appended values");
    cx_assert_hard(!reserve(arr, 64), "Reserve failed");
    cx_assert_hard(arr.len == 10 && arr.buf[9] == 9, "Reserve changed live data");
    cx_assert_hard(!resize(arr, 12), "Resize failed");
    cx_assert_hard(arr.buf[10] == 0 && arr.buf[11] == 0, "Invalid value initialization");
    cx_assert_hard(!free(arr), "Free failed");
}

#endif

// NOTE:(manu) facendo partire la capacita' da un minimo, come 16 o 16, risparmio le prime
// reallocazioni, inoltre posso anche fare in modo di taggare il puntatore per avere
// la capacita' in multipli di 2 usando pochi bit, cosi' entro una certa lunghezza e
// capacita' e' addirittura possibile taggare nel puntatore entrambe!

}       // namespace arr
}       // namespace cx
#endif  // CX_ARR_DYNAMIC_ARRAY_HH
