/** @file libcx/base/builtin.hh **/

#ifndef CX_BASE_BUILTIN_HH
#define CX_BASE_BUILTIN_HH

#include "libcx/base/allocator.hh"
#include "libcx/base/array.hh"
#include "libcx/base/bit_set.hh"
#include "libcx/base/concept.hh"
#include "libcx/base/context.hh"
#include "libcx/base/map.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/slice.hh"
#include "libcx/base/string.hh"
#include "libcx/base/trait.hh"
#include "libcx/base/tuple.hh"

namespace cx {

/**
    Allocates storage for one value with an explicit alignment.
    @req
    - `align` is a power of two at least as large as `align_of(T)`.
    @inf
    - The bytes are zeroed by default; no C++ value initialization takes place.
**/
template<StorageType T>
fn cx_new(
    ssize align, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<T*, AllocError> {
    cx_assert(align >= align_of(T));
    auto [ptr, err] = mem_alloc(alc, size_of(T), align, loc) or_return {null, err};
    return {_storage_as<T>(ptr, 1), none};
}

/** Allocates storage for one value, with its natural alignment. **/
template<StorageType T>
fn cx_new(
    Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<T*, AllocError> {
    return cx_new<T>(align_of(T), alc, loc);
}

template<StorageType T>
fn cx_new_non_zeroed(
    ssize align, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<T*, AllocError> {
    cx_assert(align >= align_of(T));
    auto [ptr, err] = mem_alloc_non_zeroed(alc, size_of(T), align, loc) or_return {null, err};
    return {_storage_as<T>(ptr, 1), none};
}

template<StorageType T>
fn cx_new_non_zeroed(
    Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<T*, AllocError> {
    return cx_new_non_zeroed<T>(align_of(T), alc, loc);
}

/** Allocates storage for a copy of `value`. **/
template<StorageType T>
fn new_clone(
    T const& value, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<T*, AllocError> {
    auto [ptr, err] = mem_alloc_non_zeroed(alc, size_of(T), align_of(T), loc)
      or_return {null, err};
    mem_copy_no_over(ptr, readptr(&value), size_of(T));
    return {_storage_as<T>(ptr, 1), none};
}

/** Releases an allocation without providing its size. **/
fn cx_free(
    mutaptr ptr, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    return mem_free(alc, ptr, loc);
}

template<SomeSlice S>
fn _make_slice(
    ssize len, ssize align, Allocator alc, AllocMode mode, SourceLoc loc
) noexce -> Res<S, AllocError> with (StorageType<ElemIn<S>>) {
    using E = ElemIn<S>;
    cx_assert(len >= 0 && align >= align_of(E));
    if (len > MAX_SSIZE / size_of(E)) {
        return {{}, AllocError_Exhausted};
    }
    auto [bytes, err] = _mem_alloc_bytes(alc, mode, len * size_of(E), align, loc)
      or_return {{}, err};
    return {{_storage_as<E>(bytes.buf, len), len}, none};
}

/**
    Allocates a slice of `len` elements with an explicit alignment.
    @req
    - `len` is nonnegative, and `align` is a power of two at least as large as the element's.
**/
template<SomeSlice S>
fn cx_make(
    ssize len, ssize align, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<S, AllocError> with (StorageType<ElemIn<S>>) {
    return _make_slice<S>(len, align, alc, AllocMode_Alloc, loc);
}

/** Allocates a slice of `len` elements, using the element's natural alignment. **/
template<SomeSlice S>
fn cx_make(
    ssize len, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<S, AllocError> with (StorageType<ElemIn<S>>) {
    return cx_make<S>(len, align_of(ElemIn<S>), alc, loc);
}

template<SomeSlice S>
fn cx_make_non_zeroed(
    ssize len, ssize align, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<S, AllocError> with (StorageType<ElemIn<S>>) {
    return _make_slice<S>(len, align, alc, AllocMode_AllocNonZeroed, loc);
}

template<SomeSlice S>
fn cx_make_non_zeroed(
    ssize len, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<S, AllocError> with (StorageType<ElemIn<S>>) {
    return cx_make_non_zeroed<S>(len, align_of(ElemIn<S>), alc, loc);
}

/**
    Allocates an array with the requested length and capacity.
    @req
    - `0 <= len <= cap`.
    @ret
    - The array and `none` on success.
    - An empty array retaining `alc`, and an error, on failure.
**/
template<SomeDynamicArray A>
fn cx_make(
    ssize len, ssize cap, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    cx_assert(len >= 0 && len <= cap);
    A arr{null, 0, 0, alc};
    auto err = reserve(arr, cap, loc) or_return {arr, err};
    arr.len = len;
    return {arr, none};
}

/** Allocates an array whose initial length and capacity are both `len`. **/
template<SomeDynamicArray A>
fn cx_make(
    ssize len = 0, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    return cx_make<A>(len, len, alc, loc);
}

template<SomeDynamicArray A>
fn cx_make_non_zeroed(
    ssize len, ssize cap, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    cx_assert(len >= 0 && len <= cap);
    A arr{null, 0, 0, alc};
    auto err = reserve_non_zeroed(arr, cap, loc) or_return {arr, err};
    arr.len = len;
    return {arr, none};
}

template<SomeDynamicArray A>
fn cx_make_non_zeroed(
    ssize len = 0, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    return cx_make_non_zeroed<A>(len, len, alc, loc);
}

/** Releases an array's full allocation using its stored allocator. **/
template<StorageType E>
fn cx_delete(Array<E> arr, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(arr));
    return mem_free_size(arr.alc, arr.buf, arr.cap * size_of(E), loc);
}

/** Selects an allocator for an empty map without allocating storage. **/
template<SomeMap M>
fn cx_make(Allocator alc = current_allocator()) noexce -> M
{
    return {{0, 0, alc}};
}

/**
    Allocates a map with at least `cap` slots.
    @req
    - `cap` is nonnegative.
    @ret
    - On failure, an empty map retaining `alc` and the allocation error.
**/
template<SomeMap M>
fn cx_make(
    ssize cap, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<M, AllocError> {
    cx_assert(cap >= 0);
    M m = cx_make<M>(alc);
    auto err = reserve(m, cap, loc);
    return {m, err};
}

template<SomeMap M>
fn cx_make_non_zeroed(
    ssize cap, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<M, AllocError> {
    cx_assert(cap >= 0);
    M m = cx_make<M>(alc);
    auto err = reserve_non_zeroed(m, cap, loc);
    return {m, err};
}

/**
    Releases the map allocation through its stored allocator.
    @inf
    - As in Odin, individual release is a successful no-op for allocators without it.
**/
template<SomeMap M>
fn cx_delete(M m, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(m));
    return _map_free(m.raw, _map_layout(usize(cap(m)), _map_info<M>).size, loc);
}

/** Releases a slice that describes an entire allocation from `alc`. **/
template<typename E>
fn cx_delete(
    Slice<E> slc, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    cx_assert(slc.len >= 0 && slc.len <= MAX_SSIZE / size_of(E));
    return mem_free_size(alc, cast(mutaptr, slc.buf), slc.len * size_of(E), loc);
}

/** Releases a string that describes an entire allocation from `alc`. **/
fn cx_delete(
    string str, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    return mem_free_size(alc, cast(mutaptr, str.buf), str.len, loc);
}

/** Releases a UTF-16 string that describes an entire allocation from `alc`. **/
fn cx_delete(
    string16 str, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    cx_assert(str.len >= 0 && str.len <= MAX_SSIZE / size_of(u16));
    return mem_free_size(alc, cast(mutaptr, str.buf), str.len * size_of(u16), loc);
}

/** Releases an allocated C string without providing its extent. **/
fn cx_delete(
    cstring str, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    return mem_free(alc, cast(mutaptr, str.buf), loc);
}

/** Releases an allocated UTF-16 C string without providing its extent. **/
fn cx_delete(
    cstring16 str, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    return mem_free(alc, cast(mutaptr, str.buf), loc);
}

}       // namespace cx
#endif  // CX_BASE_BUILTIN_HH
