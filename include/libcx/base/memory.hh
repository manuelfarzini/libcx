/** @file libcx/base/memory.hh **/

#ifndef CX_BASE_MEMORY_HH
#define CX_BASE_MEMORY_HH

#include "libcx/base/internal/memory.hh"
#include "libcx/base/concept.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/trait.hh"

namespace cx {

/** Returns whether `x` is a positive power of two. **/
template<SomeIntegral T>
cons fn is_power_of_two(T x) noexce -> b32
{
    return x > 0 && (x & (x - 1)) == 0;
}

/**
    Rounds an address or offset up to `align`.
    @req
    - `align` is a positive power of two.
    - `x` is nonnegative and the rounded result is representable by `T`.
**/
template<SomeIntegral T>
cons fn align_up(T x, ssize align) noexce -> T
{
    cx_assert(is_power_of_two(align));
    auto mask = uptr(align - 1);
    auto rounded = (uptr(x) + mask) & ~mask;
    cx_assert(x >= 0 && rounded >= uptr(x) && uptr(T(rounded)) == rounded && T(rounded) >= 0);
    return T(rounded);
}

/**
    Rounds an address or offset down to `align`.
    @req
    - `align` is a positive power of two and `x` is nonnegative.
**/
template<SomeIntegral I>
cons fn align_down(I x, ssize align) noexce -> I
{
    cx_assert(x >= 0 && is_power_of_two(align));
    return I(uptr(x) & ~uptr(align - 1));
}

/** Rounds `ptr` up to a power-of-two alignment without wrapping the address. **/
template<typename T>
fn align_up(T* ptr, ssize align) noexce -> T*
{
    return cast(T*, align_up(uptr(ptr), align));
}

/** Rounds `ptr` down to a power-of-two alignment. **/
template<typename T>
fn align_down(T* ptr, ssize align) noexce -> T*
{
    return cast(T*, align_down(uptr(ptr), align));
}

/** Returns whether `ptr` is aligned to the positive power of two `align`. **/
fn is_aligned(readptr ptr, ssize align) noexce -> b32
{
    cx_assert(is_power_of_two(align));
    return (uptr(ptr) & uptr(align - 1)) == 0;
}

/**
    Advances `ptr` by a byte offset.
    @req
    - The source and result are within the same storage or one past its end.
**/
template<typename T>
fn ptr_add(T* ptr, ssize offset) noexce -> T*
{
    if constexpr (is_const<T>) {
        return cast(T*, cast(u8 const*, ptr) + offset);
    } else {
        return cast(T*, cast(byteptr, ptr) + offset);
    }
}

/** Subtracts a byte offset subject to the same storage contract as `ptr_add`. **/
template<typename T>
fn ptr_sub(T* ptr, ssize offset) noexce -> T*
{
    cx_assert(offset >= -MAX_SSIZE);
    return ptr_add(ptr, -offset);
}

/**
    Returns the byte distance from `first` to `last`.
    @req
    - Both pointers refer to the same byte array or one past its end.
**/
fn ptr_diff(readptr first, readptr last) noexce -> ssize
{
    return cast(u8 const*, last) - cast(u8 const*, first);
}

/**
    Copies `size` bytes, allowing overlap.
    @req
    - `size` is nonnegative. For a positive size both ranges are accessible.
    - The caller is responsible for object lifetime in the destination storage.
**/
cx_inline fn mem_copy(mutaptr dst, readptr src, ssize size) noexce -> void
{
    cx_assert(size >= 0);
    _mem_copy_bytes(byteptr(dst), cast(u8 const*, src), size);
}

/** Copies `count` trivially copyable elements, with the same contract as the byte overload. **/
template<TrivCopyable T>
cx_inline fn mem_copy(
    T* dst, T const* src, ssize count
) noexce -> void with (!is_cv<T>) {
    cx_assert(count >= 0 && count <= MAX_SSIZE / size_of(T));
    mem_copy(mutaptr(dst), readptr(src), count * size_of(T));
}

/**
    Copies `size` bytes without overlap.
    @req
    - `size` is nonnegative. For a positive size both ranges are accessible and disjoint.
**/
cx_inline
fn mem_copy_no_over(mutaptr cx_restrict dst, readptr cx_restrict src, ssize size) noexce -> void
{
    cx_assert(size >= 0);
    if (size > 0) {
        auto d = uptr(dst);
        auto s = uptr(src);
        cx_assume(usize(size) <= (d < s ? s - d : d - s));
        ::memcpy(dst, src, usize(size));
    }
}

/**
    Copies `count` trivially copyable elements without overlap.
    @req
    - `count` is nonnegative, the byte size is representable, and both ranges are disjoint.
    - Both ranges are accessible for `count` elements.
**/
template<TrivCopyable T>
cx_inline fn mem_copy_no_over(
    T* cx_restrict dst, T const* cx_restrict src, ssize count
) noexce -> void with (!is_cv<T>) {
    cx_assert(count >= 0 && count <= MAX_SSIZE / size_of(T));
    auto d = uptr(dst);
    auto s = uptr(src);
    ssize size = count * size_of(T);
    cx_assume(usize(size) <= (d < s ? s - d : d - s));
    mem_copy_no_over(mutaptr(dst), readptr(src), size);
}

/** Sets `size` accessible bytes to `value`. A zero size does not access `ptr`. **/
fn mem_set(mutaptr ptr, u8 value, ssize size) noexce -> void
{
    cx_assert(size >= 0);
    if (size > 0) {
        ::memset(ptr, value, usize(size));
    }
}

/** Zeroes `size` accessible bytes. **/
fn mem_zero(mutaptr ptr, ssize size) noexce -> void
{
    mem_set(ptr, 0, size);
}

/**
    Zeroes nonzero bytes without writing to already-zero chunks.
    @req
    - `size` is nonnegative and all bytes in the range have readable, initialized values.
    - Nonzero bytes can be written.
**/
fn mem_zero_condition(mutaptr ptr, ssize size) noexce -> void
{
    cx_assert(size >= 0);
    auto bytes = byteptr(ptr);
    u64 words[4];
    while (size >= size_of(words)) {
        mem_copy_no_over(mutaptr(words), readptr(bytes), size_of(words));
#if CX__HAS_TEMPLATE_FOR
        u64 combined = 0;
        template for (u64 word : words) {
            combined |= word;
        }
#else
        u64 combined = words[0] | words[1] | words[2] | words[3];
#endif
        if (combined != 0) {
            mem_zero(bytes, size_of(words));
        }
        bytes += size_of(words);
        size -= size_of(words);
    }
    while (size >= size_of(u64)) {
        u64 word;
        mem_copy_no_over(mutaptr(&word), readptr(bytes), size_of(word));
        if (word != 0) {
            mem_zero(bytes, size_of(word));
        }
        bytes += size_of(u64);
        size -= size_of(u64);
    }
    for (ssize i = 0; i < size; i += 1) {
        if (bytes[i] != 0) {
            bytes[i] = 0;
        }
    }
}

/** Compares two accessible byte ranges lexicographically, returning -1, 0, or 1. **/
fn mem_compare(readptr a, readptr b, ssize size) noexce -> s32
{
    cx_assert(size >= 0);
    if (size == 0 || a == b) {
        return 0;
    }
    auto diff = ::memcmp(a, b, usize(size));
    return (diff > 0) - (diff < 0);
}

/** Checks two accessible byte ranges for equality. **/
fn mem_equal(readptr a, readptr b, ssize size) noexce -> b32
{
    cx_assert(size >= 0);
    return size == 0 || a == b || ::memcmp(a, b, usize(size)) == 0;
}

/**
    Obtains a pointer to implicit-lifetime objects in raw storage without changing the bytes.
    @req
    - A nonempty range is accessible and aligned for `T`.
    @inf
    - Implicit creation must also suffice for the subobjects that the caller uses.
**/
template<StorageType T>
cx_inline fn _storage_as(mutaptr ptr, ssize count) noexce -> T*
{
    cx_assert(count >= 0 && count <= MAX_SSIZE / size_of(T));
    if (count == 0) {
        return cast(T*, ptr);
    }
    return cast(T*, ::memmove(ptr, ptr, usize(count * size_of(T))));
}

}       // namespace cx
#endif  // CX_BASE_MEMORY_HH
