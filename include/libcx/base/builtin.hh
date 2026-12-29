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
#include "libcx/base/soa.hh"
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
    Allocates a dynamic array or SOA with the requested length and capacity.
    @req
    - `0 <= len <= cap`.
    @ret
    - The array and `none` on success.
    - An empty array retaining `alc`, and an error, on failure.
**/
template<typename A> with (SomeDynamicArray<A> || SomeDynamicSoa<A>)
fn cx_make(
    ssize len, ssize cap, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    cx_assert(len >= 0 && len <= cap);
    A arr{};
    arr.alc = alc;
    auto err = reserve(arr, cap, loc) or_return {arr, err};
    arr.len = len;
    return {arr, none};
}

/** Allocates an array whose initial length and capacity are both `len`. **/
template<typename A> with (SomeDynamicArray<A> || SomeDynamicSoa<A>)
fn cx_make(
    ssize len = 0, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    return cx_make<A>(len, len, alc, loc);
}

template<typename A> with (SomeDynamicArray<A> || SomeDynamicSoa<A>)
fn cx_make_non_zeroed(
    ssize len, ssize cap, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    cx_assert(len >= 0 && len <= cap);
    A arr{};
    arr.alc = alc;
    auto err = reserve_non_zeroed(arr, cap, loc) or_return {arr, err};
    arr.len = len;
    return {arr, none};
}

template<typename A> with (SomeDynamicArray<A> || SomeDynamicSoa<A>)
fn cx_make_non_zeroed(
    ssize len = 0, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<A, AllocError> {
    return cx_make_non_zeroed<A>(len, len, alc, loc);
}

/** Releases an array's full allocation using its stored allocator. **/
template<StorageType E>
fn cx_delete(array<E> arr, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(arr));
    return mem_free_size(arr.alc, arr.buf, arr.cap * size_of(E), loc);
}

/** Releases the entire allocation through the dynamic SOA's stored allocator. **/
template<typename... Ts>
fn cx_delete(soa<Ts...> const& a, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(a));
    return mem_free_size(a.alc, get<0>(a.ptrs), _soa_layout<Ts...>(a.cap).size, loc);
}

template<StorageType... Ts>
fn _make_soa_slice(
    soa_slice<Ts...>& s, ssize len, Allocator alc, AllocMode mode, SourceLoc loc
) noexce -> AllocError {
    cx_assert(len >= 0);
    auto layout = _soa_layout<Ts...>(len);
    if (layout.size < 0) {
        return AllocError_Exhausted;
    }
    auto [bytes, err] = _mem_alloc_bytes(alc, mode, layout.size, layout.align, loc)
      or_return err;
    _soa_bind(s.ptrs, bytes.buf, len, layout, SoaIndexSeq<size_of...(Ts)>{});
    s.len = len;
    return none;
}

template<typename S> proposition _soa_allocatable = false;
template<typename... Ts> proposition _soa_allocatable<soa_slice<Ts...>> = (StorageType<Ts> && ...);

/** Allocates all columns in one block. Retain `alc` for the matching `cx_delete`. **/
template<SomeSoaSlice S>
fn cx_make(
    ssize len, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<S, AllocError> with (_soa_allocatable<S>) {
    S s{};
    auto err = _make_soa_slice(s, len, alc, AllocMode_Alloc, loc);
    return {s, err};
}

template<SomeSoaSlice S>
fn cx_make_non_zeroed(
    ssize len, Allocator alc = current_allocator(), SourceLoc loc = source_location()
) noexce -> Res<S, AllocError> with (_soa_allocatable<S>) {
    S s{};
    auto err = _make_soa_slice(s, len, alc, AllocMode_AllocNonZeroed, loc);
    return {s, err};
}

/**
    Releases an allocated SOA slice.
    @req
    - `s` describes the entire original allocation from `alc`, not a subview or zipped columns.
**/
template<typename... Ts>
fn cx_delete(
    soa_slice<Ts...> const&  s,
    Allocator                alc  =  current_allocator(),
    SourceLoc                loc  =  source_location()
) noexce -> AllocError {
    auto layout = _soa_layout<Ts...>(s.len);
    cx_assert(layout.size >= 0);
    return mem_free_size(alc, cast(mutaptr, get<0>(s.ptrs)), layout.size, loc);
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

/** Releases the map allocation, reporting unsupported individual release to the caller. **/
template<SomeMap M>
fn cx_delete(M m, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(_rep_ok(m));
    ssize size = _map_layout(usize(cap(m)), _map_info<M>).size;
    return mem_free_size(m.raw.alc, _map_data(m.raw), size, loc);
}

/** Releases a slice that describes an entire allocation from `alc`. **/
template<typename E>
fn cx_delete(
    slice<E> slc, Allocator alc = current_allocator(), SourceLoc loc = source_location()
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
