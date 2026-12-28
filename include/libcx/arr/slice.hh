/** @file libcx/arr/slice.hh **/

#ifndef CX_ARR_SLICE_HH
#define CX_ARR_SLICE_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/trait/qualifier.hh"
#include "libcx/trait/logic.hh"
#include "libcx/concept/lifetime.hh"
#include "libcx/uti/iterator.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/mem/common.hh"

namespace cx {
inline namespace arr {

/**
    A passive descriptor of contiguous elements.
    @rep
    - `ptr`: the first viewed element.
    - `len`: the number of viewed elements.
    @par
    - `E`: the viewed element type.
    @inv
    - `0 <= len <= ISIZE_MAX / size_of(E)`.
    - `ptr` is non-null when `len` is positive.
    - The viewed elements are live and accessible for the lifetime of each use.
    @inf
    - `Slice<E const>` is read-only.
    - Copying a `Slice<E>` descriptor does not make its backing storage const.
    - Slicing borrows storage. Only an owning slice, such as the result of `cx_make`,
      may release its backing storage.
    - Relocation, destruction, or shortening of backing storage can invalidate the view.
**/
template<typename E>
struct Slice
{
    CX_DEFINE_MEMBER_TYPES(E, isize);
    using Self = Slice<E>;

    E*     ptr;
    isize  len;

    inln cons fn operator[](isize i) noexce -> E& { return ptr[i]; }
    inln cons fn operator[](isize i) const noexce -> E const& { return ptr[i]; }

    inln cons fn begin() noexce -> Iter { return ptr; }
    inln cons fn end() noexce -> Iter { return len == 0 ? ptr : ptr + len; }
    inln cons fn begin() const noexce -> Kter { return ptr; }
    inln cons fn end() const noexce -> Kter { return len == 0 ? ptr : ptr + len; }
};

template<typename E>
Slice(E*, isize) -> Slice<E>;

template<typename S>
fn _make_slice(isize num, Allocator a, AllocMode mode) noexce -> Res<S, ErrorCode>
    with (same_as<S, Slice<typename S::Elem>> && PassiveType<typename S::Elem>)
{
    using E = typename S::Elem;
    if (num < 0 || num > ISIZE_MAX / size_of(E)) {
        return {{}, Err_InvalidArg};
    }
    if (num == 0) {
        return {{}, none};
    }
    isize size = num * size_of(E);
    auto [ptr, err] = _mem_alloc(a, mode, size, align_of(E))
        or_return {S{}, err};
    return {{cast(E*, ::memmove(ptr, ptr, usize(size))), num}, none};
}

/** Allocates a slice of passive elements without running C++ initializers. **/
template<typename S>
fn cx_make(isize num, Allocator a = default_allocator()) noexce -> Res<S, ErrorCode>
    with (same_as<S, Slice<typename S::Elem>> && PassiveType<typename S::Elem>)
{
    return _make_slice<S>(num, a, AllocMode_Alloc);
}

template<typename S>
fn cx_make_non_zeroed(isize num, Allocator a = default_allocator()) noexce -> Res<S, ErrorCode>
    with (same_as<S, Slice<typename S::Elem>> && PassiveType<typename S::Elem>)
{
    return _make_slice<S>(num, a, AllocMode_AllocNonZeroed);
}

/** Releases a slice that describes the entire allocation. Does not destroy its elements. **/
template<typename E>
inln fn cx_delete(Slice<E> s, Allocator a = default_allocator()) noexce -> ErrorCode
{
    return mem_free_size(a, mutaptr(s.ptr), s.len * size_of(E)).e1;
}

template<typename E, typename U>
cons fn operator==(Slice<E> const& a, Slice<U> const& b) noexce -> b32
{
    if (a.len != b.len) {
        return false;
    }
    for (isize i = 0; i < a.len; i++) {
        if (a.ptr[i] != b.ptr[i]) {
            return false;
        }
    }
    return true;
}

template<typename E, typename U>
cons fn operator!=(Slice<E> const& a, Slice<U> const& b) noexce -> b32
{
    return !(a == b);
}

/**
    Creates a view of existing storage.
    @par
    - `E`: the element type.
    @arg
    - `ptr`: the first element in the storage.
    - `len`: the number of elements in the view.
    @ret
    - A view containing `ptr` and `len`.
    @req
    - `0 <= len <= ISIZE_MAX / size_of(E)`.
    - For positive `len`, `ptr` refers to at least `len` live and accessible elements.
**/
template<typename E>
inln cons fn slice(E* ptr, isize len) noexce -> Slice<E>
{
    cx_assert(len >= 0 && len <= ISIZE_MAX / size_of(E));
    cx_assert(len == 0 || ptr != null);
    return {ptr, len};
}

template<typename E, usize N>
inln cons fn slice(E (&buf)[N]) noexce -> Slice<E>
{
    return {buf, isize(N)};
}

/**
    Creates a subview of the half-open range `[lo, hi)`.
    @par
    - `E`: the element type.
    @arg
    - `view`: the source view.
    - `lo`: the first element index in the subview.
    - `hi`: the end index of the subview.
    @ret
    - A view of the selected elements.
    @req
    - `0 <= lo <= hi <= view.len`.
**/
template<typename E>
inln cons fn slice(Slice<E>& view, isize lo, isize hi) noexce -> Slice<E>
{
    cx_assert(lo >= 0 && lo <= hi && hi <= view.len);
    return {lo == 0 ? view.ptr : view.ptr + lo, hi - lo};
}

template<typename E>
inln cons fn slice(Slice<E> const& view, isize lo, isize hi) noexce -> Slice<E const>
{
    cx_assert(lo >= 0 && lo <= hi && hi <= view.len);
    return {lo == 0 ? view.ptr : view.ptr + lo, hi - lo};
}

template<typename E>
inln cons fn slice(Slice<E>&& view, isize lo, isize hi) noexce -> Slice<E>
{
    return slice(view, lo, hi);
}

/**
    Determines whether `view` contains no elements.
    @par
    - `E`: the element type.
    @arg
    - `view`: the view to inspect.
    @ret
    - `true` if `view.len` is zero and `false` otherwise.
**/
template<typename E>
inln cons fn is_empty(Slice<E> const& view) noexce -> b32
{
    return view.len == 0;
}

/**
    Copies elements from `src` up to the shorter view length.
    @par
    - `E`: the destination element type.
    - `U`: the source element type.
    @arg
    - `dst`: the destination view.
    - `src`: the source view.
    @ret
    - The number of elements copied.
    @req
    - Both views describe live and accessible elements.
    - The destination elements are writable.
    @inf
    - Overlapping ranges are supported.
**/
template<typename E, typename U>
inln fn copy(Slice<E> dst, Slice<U> src) noexce -> isize
    with (same_as<E, rm_cv<E>> && PassiveType<E> && same_as<E const, U const>)
{
    isize n = dst.len < src.len ? dst.len : src.len;
    if (n > 0) {
        mem_move(dst.ptr, src.ptr, n);
    }
    return n;
}

/**
    Sets every viewed element to `value`.
    @par
    - `E`: the element type.
    @arg
    - `dst`: the view whose elements are set.
    - `value`: the value copied to each element.
**/
template<PassiveType E>
inln fn fill(Slice<E> dst, E value) noexce -> void with (same_as<E, rm_cv<E>>)
{
    for (isize i = 0; i < dst.len; i++) {
        mem_copy(dst.ptr + i, &value, 1);
    }
}

// After shifting the tail, internal sources are split around the insertion point.
// The inserted region cannot overwrite either surviving source segment.
template<PassiveType E>
fn _insert_elements(
    E*        buf,
    isize     len,
    isize     index,
    E const*  src,
    isize     count,
    isize     source_offset
) noexce -> void {
    if (len > index) {
        mem_move(buf + index + count, buf + index, len - index);
    }
    if (source_offset < 0) {
        mem_move(buf + index, src, count);
    } else {
        isize prefix = source_offset < index ? index - source_offset : 0;
        if (prefix > count) {
            prefix = count;
        }
        if (prefix > 0) {
            mem_move(buf + index, buf + source_offset, prefix);
        }
        if (prefix < count) {
            mem_move(buf + index + prefix, buf + source_offset + prefix + count,
                     count - prefix);
        }
    }
}

}       // namespace arr
}       // namespace cx
#endif  // CX_ARR_SLICE_HH
