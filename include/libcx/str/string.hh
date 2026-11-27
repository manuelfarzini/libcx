/** @file libcx/str/string.hh **/
#ifndef CX_STR_STRING_HH
#define CX_STR_STRING_HH

#include "libcx/arr/slice.hh"
#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/conf/type.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/str/decode.hh"
#include "libcx/str/zero_string.hh"
#include "libcx/trait/qualifier.hh"
#include "libcx/trait/relation.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace str {

using cstr8  = u8*;
using cstr16 = u16*;

static_assert(CX_ARCH_64 && !CX_IS_BIG_ENDIAN && sizeof(mutaptr) == 8 && sizeof(isize) == 8,
              "libcx strings require 64-bit little-endian targets");
static_assert(alignof(mutaptr) == 8);
static_assert(same_as<u8, unsigned char> && sizeof(u16) == 2 && sizeof(char16_t) == 2);

/**
    An immutable length-delimited UTF-8 byte sequence. Construction does not validate UTF-8.
    @rep
    - `ptr`: the first code unit.
    - `num`: the length in code units.
    @inv
    - `num` is nonnegative. `ptr` addresses `num` readable bytes when `num` is positive.
    @inf
    - Copies alias the same storage. `str8_from` borrows. A clone or allocated format result
      owns its storage through the supplied allocator.
    - Do not modify the bytes through an alias during use. No terminator is required.
**/
struct str8
{
    u8 const*  ptr;
    isize      num;

    /** Returns code unit `i`. The index must be in `[0, len(*this))`. **/
    inln fn operator[](isize i) const noexce -> u8;
};

/**
    An immutable UTF-16 code-unit sequence. Construction does not validate UTF-16.
    @rep
    - `ptr`: the byte address of the first little-endian code unit.
    - `num`: the length in 16-bit code units.
    @inv
    - `num` is in `[0, ISIZE_MAX / 2]`. `ptr` addresses `num * 2` readable bytes if nonempty.
    @inf
    - The ownership, aliasing and termination rules are the same as for `str8`.
**/
struct str16
{
    u8 const*  ptr;
    isize      num;

    /** Returns code unit `i`. The index must be in `[0, len(*this))`. **/
    inln fn operator[](isize i) const noexce -> u16;
};

static_assert(sizeof(str8) == 16 && sizeof(str16) == 16);
static_assert(alignof(str8) == alignof(mutaptr) && alignof(str16) == alignof(mutaptr));

template<typename T>
concept Str8Unit = !is_vola<T> && one_of<rm_cv<T>, u8, char, char8_t>;
template<typename T>
concept Str16Unit = !is_vola<T> &&
                    (one_of<rm_cv<T>, u16, char16_t> ||
                     (sizeof(wchar_t) == 2 && same_as<rm_cv<T>, wchar_t>));

template<typename Unit>
struct RuneIterator
{
    u8 const*  next;
    isize      left;
    Rune       value;
    u8         width;
};

struct RuneEnd {};

/** Counts the bytes in a NUL-terminated string. A null pointer has length zero. **/
inln fn len(cstr8 s) noexce -> isize
{
    return s == null ? 0 : isize(::strlen(cast(char const*, s)));
}

/** Counts the code units in a NUL-terminated string. A null pointer has length zero. **/
inln fn len(cstr16 s) noexce -> isize
{
    if (s == null) {
        return 0;
    }
    isize n = 0;
    while (s[n] != 0) {
        ++n;
    }
    return n;
}

inln fn len(str8 const& s) noexce -> isize
{
    return s.num;
}

inln fn len(str16 const& s) noexce -> isize
{
    return s.num;
}

inln fn str8::operator[](isize i) const noexce -> u8
{
    cx_assert(i >= 0 && i < len(*this));
    return ptr[i];
}

inln fn str16::operator[](isize i) const noexce -> u16
{
    cx_assert(i >= 0 && i < len(*this));
    u16 unit;
    ::memcpy(&unit, ptr + i * 2, sizeof(unit));
    return unit;
}

/**
    Borrows a sequence of UTF-8 code units without copying it.
    @req
    - `n` is nonnegative and `src` is readable for `n` bytes when positive.
    - Borrowed storage remains readable and unchanged during use of the result.
**/
inln fn str8_from(readptr src, isize n) noexce -> str8
{
    cx_assert(n >= 0 && (n == 0 || src != null));
    return {n == 0 ? null : cast(u8 const*, src), n};
}

/**
    Borrows a sequence of UTF-16 code units without copying it.
    @req
    - `n` is in `[0, ISIZE_MAX / 2]`. For positive `n`, `src` points to `n` accessible
      little-endian 16-bit code units.
    - Borrowed storage remains readable and unchanged during use of the result.
**/
inln fn str16_from(readptr src, isize n) noexce -> str16
{
    cx_assert(n >= 0 && n <= ISIZE_MAX / 2 && (n == 0 || src != null));
    return {n == 0 ? null : cast(u8 const*, src), n};
}

template<Str8Unit T>
inln fn str8_from(T* const& src) noexce -> str8
{
    return str8_from(src, len(cast(cstr8, src)));
}

template<Str16Unit T>
inln fn str16_from(T* const& src) noexce -> str16
{
    isize n = 0;
    if (src != null) {
        while (src[n] != 0) {
            ++n;
        }
    }
    return str16_from(src, n);
}

// Character arrays include a final NUL. Use a slice for an array with no final terminator.
template<Str8Unit T, usize N>
inln fn str8_from(T (&src)[N]) noexce -> str8
{
    cx_assert(src[N - 1] == 0);
    return str8_from(src, isize(N - 1));
}

template<Str16Unit T, usize N>
inln fn str16_from(T (&src)[N]) noexce -> str16
{
    cx_assert(src[N - 1] == 0);
    return str16_from(src, isize(N - 1));
}

template<Str8Unit T>
inln fn str8_from(Slice<T> src) noexce -> str8
{
    return str8_from(src.ptr, src.len);
}

template<Str16Unit T>
inln fn str16_from(Slice<T> src) noexce -> str16
{
    return str16_from(src.ptr, src.len);
}

inln fn str8_from(str8 s) noexce -> str8
{
    return s;
}

inln fn str16_from(str16 s) noexce -> str16
{
    return s;
}

/**
    Creates an independent string from `src`. The input contract is that of `str8_from`.
    A nonempty result owns exactly `n` bytes and an empty result does not allocate.
**/
fn str8_clone_from(readptr src, isize n, Allocator a) noexce -> Res<str8, ErrorCode>
{
    cx_assert(n >= 0 && (n == 0 || src != null));
    if (n == 0) {
        return {{}, none};
    }
    auto [ptr, err] = mem_alloc(a, n, align_of(u8), AllocFlag_None)
        or_return {str8{}, err};
    mem_move(ptr, src, n);
    return {str8_from(ptr, n), none};
}

fn str16_clone_from(readptr src, isize n, Allocator a) noexce -> Res<str16, ErrorCode>
{
    cx_assert(n >= 0 && n <= ISIZE_MAX / 2 && (n == 0 || src != null));
    if (n == 0) {
        return {{}, none};
    }
    auto [ptr, err] = mem_alloc(a, n * 2, align_of(u16), AllocFlag_None)
        or_return {str16{}, err};
    mem_move(ptr, src, n * 2);
    return {str16_from(ptr, n), none};
}

fn str8_clone_from(str8 const& s, Allocator a) noexce -> Res<str8, ErrorCode>
{
    return str8_clone_from(s.ptr, len(s), a);
}

fn str16_clone_from(str16 const& s, Allocator a) noexce -> Res<str16, ErrorCode>
{
    return str16_clone_from(s.ptr, len(s), a);
}

template<typename T>
inln fn str8_clone_from(T const& src, Allocator a) noexce -> Res<str8, ErrorCode>
    with requires { str8_from(src); }
{
    return str8_clone_from(str8_from(src), a);
}

template<typename T>
inln fn str16_clone_from(T const& src, Allocator a) noexce -> Res<str16, ErrorCode>
    with requires { str16_from(src); }
{
    return str16_clone_from(str16_from(src), a);
}

/**
    Releases an owned `str8` without supplying its allocation extent and resets it.
    @req
    - A nonempty `s` owns its storage through `a`. Do not free borrowed storage or aliases.
    @ret
    - `none` on success. An allocator error leaves `s` unchanged.
    @inf
    - After a successful release, all copies and iterators into the allocation are invalid.
**/
fn free(str8& s, Allocator a) noexce -> ErrorCode
{
    auto err = cx_free(mutaptr(s.ptr), a)
        or_return err;
    s = {};
    return none;
}

/**
    Releases an owned `str8` with its known allocation extent and resets it.
    @req
    - A nonempty `s` owns its storage through `a`.
    - For a nonempty `s`, `extent` [B] is the original allocation extent or the last successful
      resize extent. `len(s)` is exact for a clone but not necessarily for a formatted result.
    @ret
    - `none` on success. An allocator error leaves `s` unchanged.
**/
fn free(str8& s, Allocator a, isize extent) noexce -> ErrorCode
{
    cx_assert(extent >= len(s));
    auto err = mem_free_size(a, mutaptr(s.ptr), extent).e1
        or_return err;
    s = {};
    return none;
}

/**
    Releases an owned `str16` using its exact byte extent and resets it.
    @req
    - A nonempty `s` owns its storage through `a` and was allocated for exactly
      `2 * len(s)` bytes. Do not free borrowed storage or aliases.
    @ret
    - `none` on success. An allocator error leaves `s` unchanged.
**/
fn free(str16& s, Allocator a) noexce -> ErrorCode
{
    auto err = mem_free_size(a, mutaptr(s.ptr), len(s) * 2).e1
        or_return err;
    s = {};
    return none;
}

/**
    Releases an owned `str8` without modifying the passed handle.
    @req
    - A nonempty `s` owns exactly `len(s)` allocated bytes through `a`. For a grown allocation
      whose capacity is not stored in `s`, use the unsized `free` overload or bulk reclaim.
**/
inln fn cx_delete(str8 s, Allocator a = default_allocator()) noexce -> ErrorCode
{
    return mem_free_size(a, mutaptr(s.ptr), len(s)).e1;
}

/** Releases an exactly sized owned `str16` without modifying the passed handle. **/
inln fn cx_delete(str16 s, Allocator a = default_allocator()) noexce -> ErrorCode
{
    return mem_free_size(a, mutaptr(s.ptr), len(s) * 2).e1;
}

/**
    Starts iteration over Unicode scalar values. `s` and its storage must outlive the iterator
    and remain unchanged. Invalid sequences produce U+FFFD and consume one code unit.
**/
fn begin(str8 const& s) noexce -> RuneIterator<u8>
{
    auto [r, w] = len(s) == 0 ? Res<Rune, u8>{} : _decode_utf8(s.ptr, len(s));
    return {s.ptr, len(s), r, w};
}

fn begin(str16 const& s) noexce -> RuneIterator<u16>
{
    auto [r, w] = len(s) == 0 ? Res<Rune, u8>{} : _decode_utf16(s.ptr, len(s));
    return {s.ptr, len(s), r, w};
}

fn begin(str8 const&&) noexce -> RuneIterator<u8> = delete;
fn begin(str16 const&&) noexce -> RuneIterator<u16> = delete;

inln fn begin(str8& s) noexce -> RuneIterator<u8>
{
    return begin(cast(str8 const&, s));
}

inln fn begin(str16& s) noexce -> RuneIterator<u16>
{
    return begin(cast(str16 const&, s));
}

inln fn end(str8 const&) noexce -> RuneEnd
{
    return {};
}

inln fn end(str16 const&) noexce -> RuneEnd
{
    return {};
}

inln fn end(str8&) noexce -> RuneEnd
{
    return {};
}

inln fn end(str16&) noexce -> RuneEnd
{
    return {};
}

template<typename T>
inln fn operator!=(RuneIterator<T> const& it, RuneEnd) noexce -> b32
{
    return it.left != 0;
}

template<typename T>
inln fn operator*(RuneIterator<T> const& it) noexce -> Rune
{
    cx_assert(it.left > 0);
    return it.value;
}

CX_HIDE fn _unicode_next(RuneIterator<u8>& it) noexce -> void
{
    auto [r, w] = _decode_utf8(it.next, it.left);
    it.value = r;
    it.width = w;
}

CX_HIDE fn _unicode_next(RuneIterator<u16>& it) noexce -> void
{
    auto [r, w] = _decode_utf16(it.next, it.left);
    it.value = r;
    it.width = w;
}

inln fn operator++(RuneIterator<u8>& it) noexce -> RuneIterator<u8>&
{
    cx_assert(it.left > 0);
    it.next += it.width;
    it.left -= it.width;
    if (it.left != 0) {
        u8 byte = *it.next;
        if (byte < 0x80) {
            it.value = Rune(byte);
            it.width = 1;
        } else {
            _unicode_next(it);
        }
    }
    return it;
}

inln fn operator++(RuneIterator<u16>& it) noexce -> RuneIterator<u16>&
{
    cx_assert(it.left > 0);
    it.next += it.width * 2;
    it.left -= it.width;
    if (it.left != 0) {
        u16 unit;
        ::memcpy(&unit, it.next, sizeof(unit));
        if (unit < 0xd800 || unit > 0xdfff) {
            it.value = Rune(unit);
            it.width = 1;
        } else {
            _unicode_next(it);
        }
    }
    return it;
}

/**
    Computes the compile-time suffix length of a zero string path.
    @par
    - `Z`: the source zero string.
    @ret
    - The number of characters from the fourth slash found from the end through
      the terminator.
    - `Z.len` if fewer than four slashes are present.
**/
template<ZeroString Z>
comp fn _zs_short_fpath_len() noexce -> usize
{
    cons auto& Src = Z.buf;
    cons usize N = Z.len;
    usize count = 0;
    for (usize i = N - 1; i > 0; i--) {
        if (Src[i] == '/') {
            count++;
            if (count == 4) {
                return N - i;
            }
        }
    }
    return N;
}

/**
    Creates a zero string containing a shortened path suffix.
    @par
    - `Z`: the source path.
    - `M`: the result size including the terminator.
    @ret
    - A zero string containing the selected path suffix.
    @inf
    - The suffix begins at the fourth slash from the end when that slash exists.
    - Otherwise the full source string is retained.
**/
template<ZeroString Z, usize M = _zs_short_fpath_len<Z>()>
comp fn zs_short_fpath() noexce -> ZeroString<M> with (M <= Z.len)
{
    ZeroString<M> res{};
    usize i = 0;
    for (usize j = Z.len - M; j < Z.len - 1; j++) {
        res[i++] = Z[j];
    }
    res[i] = '\0';
    return res;
}

}       // namespace str
}       // namespace cx
#endif  // CX_STR_STRING_HH
