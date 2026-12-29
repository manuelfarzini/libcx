/** @file libcx/base/slice.hh **/

#ifndef CX_BASE_SLICE_HH
#define CX_BASE_SLICE_HH

#include "libcx/base/concept.hh"
#include "libcx/base/iterator.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/trait.hh"

namespace cx {

/**
    A borrowed view of contiguous elements.
    @rep
    - `buf`: first element, or `null` for an empty slice.
    - `len`: number of accessible elements.
    @inv
    - `len` is nonnegative.
**/
template<typename E> with (PassiveType<NoCv<E>> && !is_volatile<E>)
struct slice
{
    CX_DEF_MEMBER_TYPES(E, ssize);
    E*     buf;
    ssize  len;

    cons fn operator[](ssize i) const noexce -> E&
    {
        cx_assert(i >= 0 && i < len);
        return buf[i];
    }
};

CX_DEF_CONCEPT(slice, is_slice, SomeSlice, (typename E), (E));

template<typename E>
cons fn len(slice<E> s) noexce -> ssize
{
    return s.len;
}

template<typename E>
cons fn cap(slice<E> s) noexce -> ssize
{
    return s.len;
}

template<typename E>
cons fn raw_data(slice<E> s) noexce -> E*
{
    return s.buf;
}

template<typename E>
cons fn begin(slice<E> s) noexce -> E*
{
    return s.buf;
}

template<typename E>
cons fn end(slice<E> s) noexce -> E*
{
    return s.buf + s.len;
}

template<typename E>
cons fn reverse(slice<E> s) noexce -> ReverseRange<E*>
{
    return {begin(s), end(s)};
}

/**
    Views `count` existing elements.
    @req
    - `count` is nonnegative and the range is accessible.
**/
template<typename E>
cons fn slice_from(E* ptr, ssize count) noexce -> slice<E>
{
    cx_assert(count >= 0 && (count == 0 || ptr));
    return {ptr, count};
}

/** Preserves an existing view when slicing the entire collection. **/
template<typename E>
cons fn slice_of(slice<E> s) noexce -> slice<E>
{
    return s;
}

/** Views `size` bytes without changing their lifetime or representation. **/
fn byte_slice(mutaptr ptr, ssize size) noexce -> slice<u8>
{
    return slice_from(byteptr(ptr), size);
}

/** Views `size` read-only bytes. **/
fn byte_slice(readptr ptr, ssize size) noexce -> slice<u8 const>
{
    return slice_from(cast(u8 const*, ptr), size);
}

/** Returns a view of `s[lo:hi]`, with an exclusive upper bound. **/
template<typename E>
cons fn slice_of(slice<E> s, ssize lo, ssize hi) noexce -> slice<E>
{
    cx_assert(lo >= 0 && lo <= hi && hi <= s.len);
    return {s.buf + lo, hi - lo};
}

/** Returns a view of the bytes of `s`. **/
template<typename E>
fn as_bytes(slice<E> s) noexce -> auto
{
    cx_assert(s.len <= MAX_SSIZE / size_of(E));
    if constexpr (is_const<E>) {
        return byte_slice(readptr(s.buf), s.len * size_of(E));
    } else {
        return byte_slice(mutaptr(s.buf), s.len * size_of(E));
    }
}

/** Copies as many elements as fit in both slices, allowing overlap. **/
template<typename E, typename F>
fn copy(slice<E> dst, slice<F> src) noexce -> ssize with (!is_const<E> && is_same<E, NoCv<F>>)
{
    ssize count = min2(dst.len, src.len);
    mem_copy(dst.buf, src.buf, count);
    return count;
}

}       // namespace cx
#endif  // CX_BASE_SLICE_HH
