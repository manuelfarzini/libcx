/** @file libcx/str/string.hh **/
#ifndef CX_STR_STRING_HH
#define CX_STR_STRING_HH

#include "libcx/arr/slice.hh"
#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/conf/type.hh"
#include "libcx/mem/allocator.hh"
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
    - Short: bytes 0–14 hold up to 15 code units. Byte 15 holds the length.
    - Long: bytes 0–7 hold a `mutaptr`. Bytes 8–15 hold the length with bit 63 set.
    @inv
    - The representation is opaque. Zero initialization produces the empty string.
    @inf
    - Short strings copy by value. Long strings alias their storage when copied.
    - A long result from `str8_from` borrows. A clone or allocated format result is owned.
    - Do not modify the bytes through an alias during use. No terminator is required.
**/
struct str8
{
    align_as(mutaptr) u8 rep[16];

    /** Returns code unit `i`. The index must be in `[0, len(*this))`. **/
    inln fn operator[](isize i) const noexce -> u8;
};

/**
    An immutable UTF-16 code-unit sequence. Construction does not validate UTF-16.
    @rep
    - Short: units 0–6 hold up to seven code units. Unit 7 holds the length.
    - Long: the same pointer and tagged-length byte layout as `str8`, with length in code units.
    @inv
    - The representation is opaque. Zero initialization produces the empty string.
    @inf
    - The ownership, aliasing and termination rules are the same as for `str8`.
**/
struct str16
{
    align_as(mutaptr) u16 rep[8];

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
    if (s.rep[15] < 0x80) {
        return s.rep[15];
    }
    u64 n;
    ::memcpy(&n, s.rep + 8, sizeof(n));
    return isize(n & u64(ISIZE_MAX));
}

inln fn len(str16 const& s) noexce -> isize
{
    if (s.rep[7] < 0x8000) {
        return s.rep[7];
    }
    u64 n;
    ::memcpy(&n, s.rep + 4, sizeof(n));
    return isize(n & u64(ISIZE_MAX));
}

inln fn str8::operator[](isize i) const noexce -> u8
{
    cx_assert(i >= 0 && i < len(*this));
    if (rep[15] < 0x80) {
        return rep[i];
    }
    mutaptr ptr;
    ::memcpy(&ptr, rep, sizeof(ptr));
    return byteptr(ptr)[i];
}

inln fn str16::operator[](isize i) const noexce -> u16
{
    cx_assert(i >= 0 && i < len(*this));
    if (rep[7] < 0x8000) {
        return rep[i];
    }
    mutaptr ptr;
    ::memcpy(&ptr, rep, sizeof(ptr));
    u16 unit;
    ::memcpy(&unit, byteptr(ptr) + i * 2, sizeof(unit));
    return unit;
}

// Copy only accessible bytes. Fixed widths avoid a variable-sized copy on the SSO path.
inln CX_HIDE fn cx__str_copy_short(mutaptr dst, readptr src, isize n) noexce -> void
{
    auto to = byteptr(dst);
    auto from = cast(u8 const*, src);
    if (n >= 8) {
        ::memcpy(to, from, 8);
        ::memcpy(to + n - 8, from + n - 8, 8);
    } else if (n >= 4) {
        ::memcpy(to, from, 4);
        ::memcpy(to + n - 4, from + n - 4, 4);
    } else if (n >= 2) {
        ::memcpy(to, from, 2);
        to[n - 1] = from[n - 1];
    } else if (n == 1) {
        to[0] = from[0];
    }
}

/**
    Copies up to 15 bytes inline. Borrows longer input without copying it.
    @req
    - `n` is nonnegative and `src` is readable for `n` bytes when positive.
    - Borrowed storage remains readable and unchanged during use of the result.
**/
inln fn str8_from(readptr src, isize n) noexce -> str8
{
    cx_assert(n >= 0 && (n == 0 || src != null));
    str8 s{};
    if (n <= 15) {
        cx__str_copy_short(s.rep, src, n);
        s.rep[15] = u8(n);
    } else {
        mutaptr ptr = mutaptr(src);
        u64 encoded = u64(n) | (u64(1) << 63);
        ::memcpy(s.rep, &ptr, sizeof(ptr));
        ::memcpy(s.rep + 8, &encoded, sizeof(encoded));
    }
    return s;
}

/**
    Copies up to seven UTF-16 code units inline. Borrows longer input.
    @req
    - `n` is in `[0, ISIZE_MAX / 2]`. For positive `n`, `src` points to `n` accessible
      little-endian 16-bit code units.
    - Borrowed storage remains readable and unchanged during use of the result.
**/
inln fn str16_from(readptr src, isize n) noexce -> str16
{
    cx_assert(n >= 0 && n <= ISIZE_MAX / 2 && (n == 0 || src != null));
    str16 s{};
    if (n <= 7) {
        cx__str_copy_short(s.rep, src, n * 2);
        s.rep[7] = u16(n);
    } else {
        mutaptr ptr = mutaptr(src);
        u64 encoded = u64(n) | (u64(1) << 63);
        ::memcpy(s.rep, &ptr, sizeof(ptr));
        ::memcpy(s.rep + 4, &encoded, sizeof(encoded));
    }
    return s;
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
    Only a long result allocates. Its allocation extent [B] is its length.
    Release it with the same allocator using unsized `free`, the sized overload, or bulk reset.
**/
proc str8_clone_from(readptr src, isize n, Allocator a) noexce -> Res<str8, ErrorCode>;
proc str16_clone_from(readptr src, isize n, Allocator a) noexce -> Res<str16, ErrorCode>;

proc str8_clone_from(str8 const& s, Allocator a) noexce -> Res<str8, ErrorCode>;
proc str16_clone_from(str16 const& s, Allocator a) noexce -> Res<str16, ErrorCode>;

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
    Resets an inline `str8` or releases an owned `str8` without supplying its allocation extent.
    @req
    - A long `s` owns its storage through `a`. Do not free borrowed storage or aliases.
    @ret
    - `none` on success. An allocator error leaves `s` unchanged.
    @inf
    - After a successful release, all long copies and iterators into the allocation are invalid.
**/
proc free(str8& s, Allocator a) noexce -> ErrorCode;

/**
    Releases an owned `str8` with its known allocation extent. Resets an inline `str8`.
    @req
    - A long `s` owns its storage through `a`, allocated at byte alignment.
    - For a long `s`, `extent` [B] is the original allocation extent or the last successful
      resize extent. `len(s)` is exact for a clone but not necessarily for a formatted result.
    @ret
    - `none` on success. An allocator error leaves `s` unchanged.
**/
proc free(str8& s, Allocator a, isize extent) noexce -> ErrorCode;

/**
    Resets an inline `str16` or releases an owned `str16` using its exact byte extent.
    @req
    - A long `s` owns its storage through `a` and was allocated for exactly `2 * len(s)` bytes
      at UTF-16 code-unit alignment. Do not free borrowed storage or aliases.
    @ret
    - `none` on success. An allocator error leaves `s` unchanged.
**/
proc free(str16& s, Allocator a) noexce -> ErrorCode;

/**
    Starts iteration over Unicode scalar values. `s` and its storage must outlive the iterator
    and remain unchanged. Invalid sequences produce U+FFFD and consume one code unit.
**/
proc begin(str8 const& s) noexce -> RuneIterator<u8>;
proc begin(str16 const& s) noexce -> RuneIterator<u16>;
proc begin(str8 const&&) noexce -> RuneIterator<u8> = delete;
proc begin(str16 const&&) noexce -> RuneIterator<u16> = delete;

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

CX_HIDE proc cx__unicode_next(RuneIterator<u8>& it) noexce -> void;
CX_HIDE proc cx__unicode_next(RuneIterator<u16>& it) noexce -> void;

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
            cx__unicode_next(it);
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
            cx__unicode_next(it);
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
comp priv fn _zs_short_fpath_len() noexce -> usize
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
