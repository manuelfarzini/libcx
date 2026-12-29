/** @file libcx/base/array.hh **/

#ifndef CX_BASE_ARRAY_HH
#define CX_BASE_ARRAY_HH

#include "libcx/base/allocator.hh"
#include "libcx/base/concept.hh"
#include "libcx/base/context.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/slice.hh"
#include "libcx/base/string.hh"
#include "libcx/base/trait.hh"
#include "libcx/base/tuple.hh"

namespace cx {

/** An array containing exactly `n` inline elements. **/
template<PassiveType E, ssize n> with (n >= 0)
struct array_static
{
    CX_DEF_MEMBER_TYPES(E, ssize);
    glob cons ssize cap = n;
    Elem buf[cap];

    cons fn operator[](ssize i) noexce -> E&
    {
        cx_assert(i >= 0 && i < n);
        return buf[i];
    }

    cons fn operator[](ssize i) const noexce -> E const&
    {
        cx_assert(i >= 0 && i < n);
        return buf[i];
    }
};

template<PassiveType E>
struct array_static<E, 0>
{
    CX_DEF_MEMBER_TYPES(E, ssize);
    glob cons ssize cap = 0;
    glob cons E* buf = null;
};

/**
    A resizable array with inline storage and a fixed maximum length.
    @inv
    - `len` is in the range [0, `n`].
**/
template<PassiveType E, ssize n> with (n >= 0 && !is_cv<E>)
struct array_inline
{
    CX_DEF_MEMBER_TYPES(E, ssize);
    glob cons ssize cap = n;
    E      buf[n];
    ssize  len;

    cons fn operator[](ssize i) noexce -> E&
    {
        cx_assert(i >= 0 && i < len);
        return buf[i];
    }

    cons fn operator[](ssize i) const noexce -> E const&
    {
        cx_assert(i >= 0 && i < len);
        return buf[i];
    }
};

template<PassiveType E> with (!is_cv<E>)
struct array_inline<E, 0>
{
    CX_DEF_MEMBER_TYPES(E, ssize);
    glob cons ssize cap = 0;
    glob cons E* buf = null;
    ssize len;
};

/**
    A resizable array backed by an allocator.
    @rep
    - `buf`: allocated storage for `cap` elements.
    - `len`: logical length.
    - `cap`: allocated capacity.
    - `alc`: allocator used by the array; an empty handle selects the current allocator on growth.
    @inv
    - `0 <= len <= cap`; `buf` is null exactly when `cap` is zero.
    @inf
    - Copying the array aliases its storage. Release the storage once, through its allocator.
    - Changing capacity may invalidate all pointers and slices into the array.
**/
template<StorageType E>
struct array
{
    CX_DEF_MEMBER_TYPES(E, ssize);
    E*         buf;
    ssize      len;
    ssize      cap;
    Allocator  alc;

    cons fn operator[](ssize i) noexce -> E&
    {
        cx_assert(i >= 0 && i < len);
        return buf[i];
    }

    cons fn operator[](ssize i) const noexce -> E const&
    {
        cx_assert(i >= 0 && i < len);
        return buf[i];
    }
};

CX_DEF_CONCEPT(array_static, is_static_array, SomeStaticArray, (typename E, ssize n), (E, n));
CX_DEF_CONCEPT(array_inline, is_inline_array, SomeInlineArray, (typename E, ssize n), (E, n));
CX_DEF_CONCEPT(array, is_dynamic_array, SomeDynamicArray, (typename E), (E));

template<typename T> concept SomeFlexArray = SomeInlineArray<T> || SomeDynamicArray<T>;
template<typename T> concept SomeArray = SomeStaticArray<T> || SomeFlexArray<T>;

template<SomeStaticArray A>
cons fn len(A const&) noexce -> ssize
{
    return A::cap;
}

template<SomeFlexArray A>
cons fn len(A const& a) noexce -> ssize
{
    return a.len;
}

template<SomeArray A>
cons fn cap(A const& a) noexce -> ssize
{
    if constexpr (SomeDynamicArray<A>) {
        return a.cap;
    } else {
        return A::cap;
    }
}

template<SomeArray A>
cons fn raw_data(A& a) noexce -> ElemIn<A>* with (!is_const<A>)
{
    return a.buf;
}

template<SomeArray A>
cons fn raw_data(A const& a) noexce -> ElemIn<A> const*
{
    return a.buf;
}

template<SomeArray A>
cons fn begin(A& a) noexce -> auto*
{
    return raw_data(a);
}

template<SomeArray A>
cons fn end(A& a) noexce -> auto*
{
    return raw_data(a) + len(a);
}

template<SomeArray A>
cons fn reverse(A& a) noexce -> auto
{
    return ReverseRange{begin(a), end(a)};
}

/** Views all logical elements, preserving constness. **/
template<SomeArray A>
cons fn slice_of(A& a) noexce -> auto
{
    return slice_from(raw_data(a), len(a));
}

/** Views the half-open element range `[lo, hi)`. **/
template<SomeArray A>
cons fn slice_of(A& a, ssize lo, ssize hi) noexce -> auto
{
    return slice_of(slice_of(a), lo, hi);
}

template<SomeFlexArray A>
cons fn _rep_ok(A const& a) noexce -> b32
{
    if constexpr (SomeDynamicArray<A>) {
        return a.len >= 0 && a.len <= a.cap && ((a.cap == 0) == !a.buf) &&
               (a.cap == 0 || a.alc.call);
    } else {
        return a.len >= 0 && a.len <= cap(a);
    }
}

template<StorageType E>
fn _array_resize_cap(array<E>& a, ssize cap, AllocMode mode, SourceLoc loc) noexce -> AllocError
{
    if (cap > MAX_SSIZE / size_of(E)) {
        return AllocError_Exhausted;
    }
    Allocator alc = a.alc.call ? a.alc : current_allocator();
    auto [bytes, err] = _mem_resize_bytes(
        alc, mode, a.buf, a.cap * size_of(E), cap * size_of(E), align_of(E), loc
    ) or_return err;
    a.buf = _storage_as<E>(bytes.buf, cap);
    a.cap = cap;
    a.alc = alc;
    return none;
}

template<StorageType E>
fn _array_reserve(array<E>& arr, ssize cap, AllocMode mode, SourceLoc loc) noexce -> AllocError
{
    cx_assert(_rep_ok(arr));
    if (cap < 0) {
        return AllocError_InvalidArgument;
    }
    if (cap <= arr.cap) {
        return none;
    }
    return _array_resize_cap(arr, cap, mode, loc);
}

/** Grows capacity to at least `cap`, leaving the length unchanged. **/
template<StorageType E>
fn reserve(array<E>& arr, ssize cap, SourceLoc loc = source_location()) noexce -> AllocError
{
    return _array_reserve(arr, cap, AllocMode_Resize, loc);
}

template<StorageType E>
fn reserve_non_zeroed(
    array<E>& arr, ssize cap, SourceLoc loc = source_location()
) noexce -> AllocError {
    return _array_reserve(arr, cap, AllocMode_ResizeNonZeroed, loc);
}

/** Changes the length, treating a negative length as zero and zeroing newly exposed elements. **/
template<StorageType E>
fn resize(array<E>& arr, ssize new_len, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(arr));
    ssize old_cap = arr.cap;
    if (new_len > old_cap) {
        auto err = _array_resize_cap(arr, new_len, AllocMode_Resize, loc) or_return err;
    }
    ssize reused_end = min2(old_cap, new_len);
    if (reused_end > arr.len) {
        mem_zero(arr.buf + arr.len, (reused_end - arr.len) * size_of(E));
    }
    arr.len = max2(new_len, ssize(0));
    return none;
}

template<StorageType E>
fn resize_non_zeroed(
    array<E>& arr, ssize new_len, SourceLoc loc = source_location()
) noexce -> AllocError {
    new_len = max2(new_len, ssize(0));
    auto err = reserve_non_zeroed(arr, new_len, loc) or_return err;
    arr.len = new_len;
    return none;
}

/** Changes the length, clamping it to `[0, n]` and zeroing newly exposed elements. **/
template<PassiveType E, ssize n>
fn resize(array_inline<E, n>& arr, ssize new_len) noexce -> b32
{
    cx_assert(_rep_ok(arr));
    new_len = clamp(new_len, ssize(0), n);
    if (new_len > arr.len) {
        mem_zero(arr.buf + arr.len, (new_len - arr.len) * size_of(E));
    }
    arr.len = new_len;
    return true;
}

template<PassiveType E, ssize n>
fn resize_non_zeroed(array_inline<E, n>& arr, ssize new_len) noexce -> b32
{
    cx_assert(_rep_ok(arr));
    arr.len = clamp(new_len, ssize(0), n);
    return true;
}

/**
    Reduces capacity without changing the length. A negative `cap` uses the current length.
    @ret
    - `false, none` if the request would truncate the array or does not reduce its capacity.
    - `false, err` on allocation failure, leaving the array unchanged.
**/
template<StorageType E>
fn shrink(
    array<E>& a, ssize cap = -1, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> {
    cx_assert(_rep_ok(a));
    cap = cap < 0 ? a.len : cap;
    if (cap < a.len || cap >= a.cap) {
        return {false, none};
    }
    auto err = _array_resize_cap(a, cap, AllocMode_ResizeNonZeroed, loc) or_return {false, err};
    return {true, none};
}

/** Resets the length, retaining the storage and its bytes. **/
template<SomeFlexArray A>
cons fn clear(A& a) noexce -> void
{
    cx_assert(_rep_ok(a));
    a.len = 0;
}

odef cons ssize DEFAULT_ARRAY_CAP = 8;

template<StorageType E>
fn _array_grow(array<E>& a, ssize count, ssize extra, SourceLoc loc) noexce -> AllocError
{
    cons ssize limit = MAX_SSIZE / size_of(E);
    if (count > limit - a.len) {
        return AllocError_Exhausted;
    }
    ssize minimum = min2(DEFAULT_ARRAY_CAP, limit);
    ssize cap = a.len + count;
    if (extra <= limit && a.cap <= (limit - extra) / 2) {
        cap = max2(cap, max2(2 * a.cap + extra, minimum));
    }
    return reserve(a, cap, loc);
}

template<StorageType E>
fn _array_source_offset(array<E> const& a, E const* src, ssize count) noexce -> ssize
{
    uptr offset = uptr(src) - uptr(a.buf);
    if (offset >= uptr(a.len) * size_of(E)) {
        return -1;
    }
    cx_assert(offset % size_of(E) == 0 && count <= a.len - ssize(offset / size_of(E)));
    cx_unused(count);
    return ssize(offset / size_of(E));
}

/** Appends one element, growing capacity if needed. **/
template<StorageType E>
fn append(
    array<E>& a, E value, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> {
    cx_assert(_rep_ok(a));
    if (a.len == a.cap) {
        auto err = _array_grow(a, 1, 0, loc) or_return {0, err};
    }
    mem_copy_no_over(a.buf + a.len, &value, 1);
    a.len += 1;
    return {1, none};
}

/**
    Appends a range. A source subrange of the live elements survives reallocation.
    @ret
    - The number appended and an allocation error, if any. Even on error, unused capacity is filled.
**/
template<StorageType E, typename F>
fn append(
    array<E>& a, slice<F> values, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> with (is_same<E, NoCv<F>>) {
    cx_assert(_rep_ok(a));
    E const* src = values.buf;
    AllocError err = none;
    if (values.len > a.cap - a.len) {
        ssize offset = _array_source_offset(a, src, values.len);
        err = _array_grow(a, values.len, max2(DEFAULT_ARRAY_CAP, values.len), loc);
        if (offset >= 0) {
            src = a.buf + offset;
        }
    }
    ssize count = min2(values.len, a.cap - a.len);
    if (count > 0) {
        mem_copy(a.buf + a.len, src, count);
        a.len += count;
    }
    return {count, err};
}

/** Appends the elements that fit, returning their count. **/
template<PassiveType E, ssize n, typename F>
fn append(array_inline<E, n>& a, slice<F> values) noexce -> ssize with (is_same<E, NoCv<F>>)
{
    cx_assert(_rep_ok(a));
    ssize count = min2(values.len, n - a.len);
    mem_copy(a.buf + a.len, values.buf, count);
    a.len += count;
    return count;
}

/** Appends one element if it fits. **/
template<PassiveType E, ssize n>
fn append(array_inline<E, n>& a, E value) noexce -> ssize
{
    cx_assert(_rep_ok(a));
    if (a.len == n) {
        return 0;
    }
    mem_copy_no_over(a.buf + a.len, &value, 1);
    a.len += 1;
    return 1;
}

/** Appends the bytes of a string to a dynamic byte array. **/
fn append(
    array<u8>& a, string value, SourceLoc loc = source_location()
) noexce -> Res<ssize, AllocError> {
    return append(a, as_bytes(value), loc);
}

/** Appends the bytes of a string that fit in an inline byte array. **/
template<ssize n>
fn append(array_inline<u8, n>& a, string value) noexce -> ssize
{
    return append(a, as_bytes(value));
}

/** Extends the array by one zeroed element. **/
template<StorageType E>
fn append_nothing(array<E>& a, SourceLoc loc = source_location()) noexce -> Res<ssize, AllocError>
{
    if (a.len == MAX_SSIZE) {
        return {0, AllocError_Exhausted};
    }
    auto err = resize(a, a.len + 1, loc) or_return {0, err};
    return {1, none};
}

/** Appends a zeroed element if there is capacity. **/
template<PassiveType E, ssize n>
fn append_nothing(array_inline<E, n>& a) noexce -> ssize
{
    if (a.len == n) {
        return 0;
    }
    resize(a, a.len + 1);
    return 1;
}

/**
    Inserts a range and shifts the suffix right. Inserting past the end zeroes the gap.
    @req
    - `index` is nonnegative and `values` does not refer to storage in `a`.
**/
template<StorageType E, typename F>
fn inject_at(
    array<E>& a, ssize index, slice<F> values, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> with (is_same<E, NoCv<F>>) {
    cx_assert(index >= 0);
    if (values.len == 0) {
        return {true, none};
    }
    ssize old_len = a.len;
    ssize len = max2(old_len, index);
    if (values.len > MAX_SSIZE - len) {
        return {false, AllocError_Exhausted};
    }
    auto err = resize(a, len + values.len, loc) or_return {false, err};
    if (index < old_len) {
        mem_copy(a.buf + index + values.len, a.buf + index, old_len - index);
    }
    mem_copy_no_over(a.buf + index, values.buf, values.len);
    return {true, none};
}

/**
    Inserts a range if the inserted elements fit, discarding a suffix that no longer fits.
    @req
    - `index` is nonnegative and `values` does not refer to storage in `a`.
**/
template<PassiveType E, ssize n, typename F>
fn inject_at(
    array_inline<E, n>& a, ssize index, slice<F> values
) noexce -> b32 with (is_same<E, NoCv<F>>) {
    cx_assert(index >= 0);
    if (values.len == 0) {
        return true;
    }
    if (index > n || values.len > n - index) {
        return false;
    }
    ssize old_len = a.len;
    ssize len = max2(old_len, index);
    resize(a, len + min2(values.len, n - len));
    if (index < old_len) {
        ssize count = min2(old_len - index, n - index - values.len);
        mem_copy(a.buf + index + values.len, a.buf + index, count);
    }
    mem_copy_no_over(a.buf + index, values.buf, values.len);
    return true;
}

/**
    Assigns a range, extending the length and zeroing a gap if necessary.
    @ret
    - `false, none` for a negative index; `false, err` on allocation failure.
**/
template<StorageType E, typename F>
fn assign_at(
    array<E>& a, ssize index, slice<F> values, SourceLoc loc = source_location()
) noexce -> Res<b32, AllocError> with (is_same<E, NoCv<F>>) {
    if (index < 0) {
        return {false, none};
    }
    if (values.len == 0) {
        return {true, none};
    }
    if (values.len > MAX_SSIZE - index) {
        return {false, AllocError_Exhausted};
    }
    E const* src = values.buf;
    ssize new_len = index + values.len;
    if (new_len > a.len) {
        ssize offset = _array_source_offset(a, src, values.len);
        auto err = resize(a, new_len, loc) or_return {false, err};
        if (offset >= 0) {
            src = a.buf + offset;
        }
    }
    mem_copy(a.buf + index, src, values.len);
    return {true, none};
}

/** Assigns the elements that fit, extending the length if necessary. **/
template<PassiveType E, ssize n, typename F>
fn assign_at(
    array_inline<E, n>& a, ssize index, slice<F> values
) noexce -> b32 with (is_same<E, NoCv<F>>) {
    if (index < 0 || index > n) {
        return false;
    }
    ssize count = min2(values.len, n - index);
    if (count > 0) {
        if (index + count > a.len) {
            resize(a, index + count);
        }
        mem_copy(a.buf + index, values.buf, count);
    }
    return true;
}

template<SomeFlexArray A>
fn inject_at(A& a, ssize index, ElemIn<A> value) noexce -> auto
{
    return inject_at(a, index, slice_from(&value, 1));
}

template<SomeFlexArray A>
fn assign_at(A& a, ssize index, ElemIn<A> value) noexce -> auto
{
    if constexpr (SomeInlineArray<A>) {
        if (index == cap(a)) {
            return b32(false);
        }
    }
    return assign_at(a, index, slice_from(&value, 1));
}

/** Inserts the bytes of a string into a byte array. **/
template<SomeFlexArray A>
fn inject_at(A& a, ssize index, string value) noexce -> auto with (is_same<ElemIn<A>, u8>)
{
    return inject_at(a, index, as_bytes(value));
}

/** Assigns the bytes of a string into a byte array. **/
template<SomeFlexArray A>
fn assign_at(A& a, ssize index, string value) noexce -> auto with (is_same<ElemIn<A>, u8>)
{
    return assign_at(a, index, as_bytes(value));
}

/** Removes one element, filling its place with the last element. **/
template<SomeFlexArray A>
fn unordered_remove(A& a, ssize index) noexce -> void
{
    cx_assert(index >= 0 && index < a.len);
    a.len -= 1;
    if (index != a.len) {
        mem_copy_no_over(a.buf + index, a.buf + a.len, 1);
    }
}

/** Removes the half-open range `[lo, hi)`, retaining the order of the remaining elements. **/
template<SomeFlexArray A>
fn remove_range(A& a, ssize lo, ssize hi) noexce -> void
{
    cx_assert(lo >= 0 && lo <= hi && hi <= a.len);
    if (lo != hi) {
        mem_copy(a.buf + lo, a.buf + hi, a.len - hi);
        a.len -= hi - lo;
    }
}

/** Removes one element, retaining the order of the remaining elements. **/
template<SomeFlexArray A>
fn ordered_remove(A& a, ssize index) noexce -> void
{
    cx_assert(index >= 0 && index < a.len);
    remove_range(a, index, index + 1);
}

/** Removes and returns the last element of a nonempty array. **/
template<SomeFlexArray A>
cons fn pop(A& a) noexce -> ElemIn<A>
{
    cx_assert(a.len > 0);
    a.len -= 1;
    return a.buf[a.len];
}

/** Removes and returns the last element, reporting an empty array without a contract violation. **/
template<SomeFlexArray A>
cons fn pop_safe(A& a) noexce -> Res<ElemIn<A>, b32>
{
    if (a.len == 0) {
        return {{}, false};
    }
    return {pop(a), true};
}

/** Removes and returns the first element of a nonempty array. **/
template<SomeFlexArray A>
fn pop_front(A& a) noexce -> ElemIn<A>
{
    cx_assert(a.len > 0);
    auto value = a.buf[0];
    ordered_remove(a, 0);
    return value;
}

/** Removes and returns the first element if the array is nonempty. **/
template<SomeFlexArray A>
fn pop_front_safe(A& a) noexce -> Res<ElemIn<A>, b32>
{
    if (a.len == 0) {
        return {{}, false};
    }
    return {pop_front(a), true};
}

}       // namespace cx
#endif  // CX_BASE_ARRAY_HH
