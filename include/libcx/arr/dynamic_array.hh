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
#include "libcx/arr/slice.hh"

namespace cx {
inline namespace arr {

onedef cons isize DYNAMIC_ARRAY_MIN_CAP = 16;

/**
    Explicitly allocated, resizable contiguous storage for passive values.
    @par
    - `E`: element type.
    - `S`: length and capacity type.
    @rep
    - `buf`: allocated element storage.
    - `len`: number of live elements.
    - `cap`: allocated element capacity.
    - `alc`: allocator responsible for `buf`.
    @inv
    - `0 <= len <= cap`; null storage has zero length and capacity.
    @inf
    - Storage is released only by explicit `free`; growing may invalidate pointers and slices.
**/
template<PassiveValue E, typename S = isize>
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

/** Equality operator. **/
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

/** Comparison operator. **/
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
// inln priv cons fn to_string(SomeDynamicArray auto const& arr) noexce -> String;

inln priv cons fn rep_ok(SomeDynamicArray auto const& arr) noexce -> b32
{
    using Elem = ElemIn<declt(arr)>;

    if (arr.len < 0 || arr.cap < 0 || arr.len > arr.cap) {
        return false;
    }
    if (arr.buf == null) {
        return arr.len == 0 && arr.cap == 0;
    }
    if (arr.alc.call == null || arr.cap < DYNAMIC_ARRAY_MIN_CAP) {
        return false;
    }
    if (uptr(arr.buf) % uptr(align_of(Elem)) != 0) {
        return false;
    }
    return true;
}

/**
    Allocates raw storage for at least `cap` elements without constructing them.
    @arg
    - `cap`: requested element capacity; values below the minimum are raised to 16.
    - `alc`: allocator that owns the returned storage.
    @req
    - `cap` is nonnegative, its byte size is representable by `isize`, and the capacity
      is representable by `S`.
    @ret
    - The initialized empty array and `none`, `Err_InvalidArg` for negative `cap`, or the
      allocator's recoverable error.
**/
template<PassiveValue E, typename S = isize>
cons fn make(
    isize      cap,
    Allocator  alc    = heap_allocator(),
    AllocFlag  flags  = AllocFlag_Zero
) noexce -> Res<DynamicArray<E, S>, ErrorCode> {
    if (cap < 0) {
        return {DynamicArray<E, S>{null, 0, 0, alc}, Err_InvalidArg};
    }
    if (cap < DYNAMIC_ARRAY_MIN_CAP) {
        cap = DYNAMIC_ARRAY_MIN_CAP;
    }
    cx_assert(cap <= ISIZE_MAX / size_of(E));
    cx_assert(isize(S(cap)) == cap);

    auto [buf, err] = mem_alloc(alc, cap * size_of(E), align_of(E), flags)
        or_return {DynamicArray<E, S>{null, 0, 0, alc}, err};

    auto arr = DynamicArray<E, S>{cast(E*, buf), S(0), S(cap), alc};
    cx_assert(rep_ok(arr));
    return {arr, none};
}

/** Creates an allocated array containing copies of the supplied values. **/
template<typename S = isize, typename E, typename... Es>
cons fn dynamic_array(
    Allocator a, E&& e, Es&&... es
) noexce -> Res<DynamicArray<PlainT<E>, S>, ErrorCode>
    with (PassiveValue<PlainT<E>, PlainT<Es>...> && (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    using Elem = PlainT<E>;

    isize n = 1 + isize(sizeof...(Es));
    auto [arr, err] = make<Elem, S>(n, a, AllocFlag_None)
        or_return {DynamicArray<Elem, S>{null, 0, 0, a}, err};

    Elem vals[]{forward<E>(e), forward<Es>(es)...};
    mem_copy(arr.buf, vals, n);
    arr.len = n;

    cx_assert(rep_ok(arr));
    return {arr, none};
}

template<typename S = isize, typename E, typename... Es>
inln cons fn dynamic_array(E&& e, Es&&... es) noexce -> Res<DynamicArray<PlainT<E>, S>, ErrorCode>
    with (not same_as<PlainT<E>, Allocator> &&
          PassiveValue<PlainT<E>, PlainT<Es>...> &&
          (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    return dynamic_array<S>(heap_allocator(), forward<E>(e), forward<Es>(es)...);
}

/**
    Grows storage to at least `new_cap` without changing the array length.
    @req
    - `new_cap` and its byte size are representable by the array size type and `isize`.
    @ret
    - `none`, or the allocator error; a recoverable failure preserves the array state.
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
    isize max_cap = ISIZE_MAX / size_of(Elem);
    isize grown = arr.cap > 0 && isize(arr.cap) <= max_cap / 2
        ? isize(arr.cap) * 2
        : requested;
    if (requested < grown) {
        requested = grown;
    }
    cx_assert(isize(Size(requested)) == requested);
    new_cap = Size(requested);

    auto [buf, err] = mem_resize(arr.alc, arr.buf, arr.cap * size_of(Elem), new_cap * size_of(Elem),
                                 align_of(Elem), AllocFlag_None)
        or_return err;

    arr.buf = cast(Elem*, buf);
    arr.cap = new_cap;
    cx_assert(rep_ok(arr));
    return none;
}

/**
    Sets the logical length and value-initializes any newly exposed elements.
    @ret
    - `Err_InvalidArg` for a negative length, or the allocator error if growth fails.
    @inf
    - Shrinking changes only the logical length and does not release storage.
**/
template<SomeDynamicArray Arr>
cons fn resize(Arr& arr, SizeIn<Arr> new_len) noexce -> ErrorCode
{
    using Elem = ElemIn<Arr>;

    if (new_len < 0) {
        return Err_InvalidArg;
    }
    if (new_len > arr.cap) {
        auto err = reserve(arr, new_len) or_return err;
    }
    if (new_len > arr.len) {
        init_value<Elem>(arr.buf + arr.len, new_len - arr.len);
    }

    arr.len = new_len;
    cx_assert(rep_ok(arr));
    return none;
}

/**
    Reduces capacity to the live length, subject to the minimum capacity of 16.
    @ret
    - `none`, or the allocator error; a recoverable failure preserves the array state.
    @inf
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
    auto [buf, err] = mem_resize(arr.alc, arr.buf, arr.cap * size_of(Elem), new_cap * size_of(Elem),
                                 align_of(Elem), AllocFlag_None) or_return err;

    arr.buf = cast(Elem*, buf);
    arr.cap = new_cap;
    cx_assert(rep_ok(arr));
    return none;
}

/**
    Explicitly releases array storage.
    @ret
    - `none`, or the allocator error; a recoverable failure preserves ownership and metadata.
**/
template<SomeDynamicArray Arr>
cons fn free(Arr& arr) noexce -> ErrorCode
{
    if (arr.buf == null) {
        arr.len = 0;
        arr.cap = 0;
        return none;
    }

    // NOTE:(manu)
    // Allocators without individual frees report an error here; keep the
    // storage owned by `arr` in that case.
    auto [_, err] = mem_free(arr.alc, arr.buf) or_return err;

    arr.buf = null;
    arr.len = 0;
    arr.cap = 0;
    cx_assert(rep_ok(arr));
    return none;
}

// XXX:(manu) Forwarding, do I want to do that?
/** Appends one value, growing storage as needed. **/
cons fn push_tail(SomeDynamicArray auto& arr, auto&& elm) noexce -> ErrorCode
    with same_or_cvref<elem_in(arr), declt(elm)>
{
    using Elem = elem_in(arr);
    cx_assert(uptr(arr.len) < uptr(ISIZE_MAX / size_of(Elem)));
    cx_assert(size_in(arr)(arr.len + 1) > arr.len);
    Elem value = forward<declt(elm)>(elm);
    if (arr.len == arr.cap) unlike {
        auto err = reserve(arr, arr.len + 1) or_return err;
    }
    mem_copy(arr.buf + arr.len, &value, 1);
    arr.len++;
    return none;
}

// Now always returns a copy
/** Removes and returns the last value, or `Err_OpFail` when empty. **/
inln cons fn pop_back(SomeDynamicArray auto& arr) noexce -> Res<elem_in(arr), ErrorCode>
{
    if (arr.len == 0) unlike {
        return {elem_in(arr){}, Err_OpFail};
    }
    arr.len--;
    return {arr.buf[arr.len], none};
}

/** Removes the first `off` elements while preserving the remaining order. **/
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

/** Moves all live elements right by `off` positions within existing capacity. **/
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
    Finds the insertion point after the last element ordered before or equal to `key`.
    With duplicates, the insertion point is after the existing equal range.
    @arg
    - `arr`: the array to search
    - `key`: the key to compare against
    - `cmp`: the ordering proposition
    @ret
    - the encoded insertion point `-i - 1`, where `i` is after the last matching key
    @req
    - `arr` is ordered according to `cmp`
    @inf
    - This overload is for large keys, passed by reference.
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
    Finds the insertion point after the last element ordered before or equal to `key`.
    With duplicates, the insertion point is after the existing equal range.
    @arg
    - `arr`: the array to search
    - `key`: the key to compare against
    - `cmp`: the ordering proposition
    @ret
    - the encoded insertion point `-i - 1`, where `i` is after the last matching key
    @req
    - `arr` is ordered according to `cmp`
    @inf
    - This overload is for small keys, passed by value.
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

/** Inserts `key` into an ordered array and returns its insertion index, or `-1` on failure. **/
template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
cons fn insert(Arr& arr, Key const& key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) > 16)
{
    cx_assert(uptr(arr.len) < uptr(ISIZE_MAX / size_of(ElemIn<Arr>)));
    cx_assert(SizeIn<Arr>(arr.len + 1) > arr.len);
    ElemIn<Arr> value = key;
    isize i = -find_last(arr, key, cmp) - 1;
    if (arr.len >= arr.cap) {
        auto err = reserve(arr, arr.len + 1) or_return -1;
    }
    rshift<Arr, isize>(arr, i, isize(arr.len), 1);
    mem_copy(arr.buf + i, &value, 1);
    arr.len += 1;
    return i;
}

template<SomeDynamicArray Arr, typename Key, OrderType Cmp = Lne>
cons fn insert(Arr& arr, Key key, Cmp cmp = lne) noexce -> isize
    with (is_total_ordered_w<ElemIn<Arr>, PlainT<Key>> && size_of(Key) <= 16)
{
    cx_assert(uptr(arr.len) < uptr(ISIZE_MAX / size_of(ElemIn<Arr>)));
    cx_assert(SizeIn<Arr>(arr.len + 1) > arr.len);
    if (arr.len >= arr.cap) {
        auto err = reserve(arr, arr.len + 1) or_return -1;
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
    Inserts existing elements at `index`, preserving order and supporting self-insertion.
    @req
    - `index` is in `[0, arr.len]`; `count` is nonnegative and representable in the array size type.
    - For positive `count`, an external, non-null `src` provides that many live,
      aligned, accessible elements.
    @ret
    - A null source with positive `count` returns `Err_NullPtr`.
    - Allocation failure leaves the array unchanged; allocator errors are propagated.
    @inf
    - Successful growth can invalidate pointers and slices into `arr`.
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
    cx_assert(count <= ISIZE_MAX / size_of(Elem) - isize(arr.len));
    isize new_len = isize(arr.len) + count;
    cx_assert(isize(Size(new_len)) == new_len);
    isize source_offset = -1;
    if (arr.buf != null && uptr(src) >= uptr(arr.buf) &&
        uptr(src) - uptr(arr.buf) < uptr(arr.cap) * size_of(Elem))
    {
        source_offset = isize((uptr(src) - uptr(arr.buf)) / size_of(Elem));
        if (source_offset > isize(arr.len) || count > isize(arr.len) - source_offset) {
            return Err_InvalidArg;
        }
    }
    auto err = reserve(arr, Size(new_len)) or_return err;
    if (source_offset >= 0) {
        src = arr.buf + source_offset;
    }
    insert_elements(arr.buf, isize(arr.len), index, src, count, source_offset);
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
fn clone(Arr const& arr, Allocator alc = heap_allocator()) noexce -> Res<Arr, ErrorCode>
{
    auto [out, err] = make<ElemIn<Arr>, SizeIn<Arr>>(arr.len, alc, AllocFlag_None)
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
