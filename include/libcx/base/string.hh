/** @file libcx/base/string.hh **/

#ifndef CX_BASE_STRING_HH
#define CX_BASE_STRING_HH

#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/slice.hh"
#include "libcx/base/trait.hh"

namespace cx {

/** A read-only view of `len` bytes. No terminator is required. **/
struct string
{
    u8 const*  buf;
    ssize      len;
};

/** A read-only view of `len` UTF-16 code units. No terminator is required. **/
struct string16
{
    u16 const*  buf;
    ssize       len;
};

/** A pointer to a zero-terminated byte string. A null value is distinct from an empty string. **/
struct cstring
{
    char const* buf;
};

/** A pointer to a zero-terminated sequence of UTF-16 code units. **/
struct cstring16
{
    u16 const* buf;
};

cons fn len(string s) noexce -> ssize
{
    return s.len;
}

cons fn len(string16 s) noexce -> ssize
{
    return s.len;
}

/** Returns the byte length up to the terminator, or zero for a null C string. **/
fn len(cstring s) noexce -> ssize
{
    return s.buf ? ssize(::strlen(s.buf)) : 0;
}

/** Returns the number of code units up to the terminator, or zero for null. **/
cons fn len(cstring16 s) noexce -> ssize
{
    ssize count = 0;
    if (s.buf) {
        while (s.buf[count] != 0) {
            count += 1;
        }
    }
    return count;
}

cons fn raw_data(string s) noexce -> u8 const*
{
    return s.buf;
}

cons fn raw_data(string16 s) noexce -> u16 const*
{
    return s.buf;
}

cons fn raw_data(cstring s) noexce -> char const*
{
    return s.buf;
}

cons fn raw_data(cstring16 s) noexce -> u16 const*
{
    return s.buf;
}

/** Returns a view of `count` accessible bytes, including any embedded zero bytes. **/
fn string_from_ptr(char const* ptr, ssize count) noexce -> string
{
    cx_assert(count >= 0 && (ptr || count == 0));
    return {cast(u8 const*, ptr), count};
}

/** Obtains a view of the bytes preceding the C string's terminator. **/
fn as_string(cstring s) noexce -> string
{
    return {cast(u8 const*, s.buf), len(s)};
}

/** Obtains a view of the code units preceding the C string's terminator. **/
cons fn as_string(cstring16 s) noexce -> string16
{
    return {s.buf, len(s)};
}

/** Views the bytes of a string as a read-only slice. **/
cons fn as_bytes(string s) noexce -> slice<u8 const>
{
    return {s.buf, s.len};
}

/** Views the code units of a string as a read-only slice. **/
cons fn as_units(string16 s) noexce -> slice<u16 const>
{
    return {s.buf, s.len};
}

/** Returns a view of the half-open byte range `[lo, hi)`. **/
cons fn slice_of(string s, ssize lo, ssize hi) noexce -> string
{
    auto part = slice_of(as_bytes(s), lo, hi);
    return {part.buf, part.len};
}

/** Returns a view of the half-open code-unit range `[lo, hi)`. **/
cons fn slice_of(string16 s, ssize lo, ssize hi) noexce -> string16
{
    auto part = slice_of(as_units(s), lo, hi);
    return {part.buf, part.len};
}

/** Copies as many bytes as fit in `dst`. **/
fn copy(slice<u8> dst, string src) noexce -> ssize
{
    return copy(dst, as_bytes(src));
}

/** Copies as many UTF-16 code units as fit in `dst`. **/
fn copy(slice<u16> dst, string16 src) noexce -> ssize
{
    return copy(dst, as_units(src));
}

/** Compares two byte strings lexicographically. **/
fn compare(string a, string b) noexce -> s32
{
    s32 diff = mem_compare(a.buf, b.buf, min2(a.len, b.len));
    return diff ? diff : (a.len > b.len) - (a.len < b.len);
}

/** Compares UTF-16 strings lexicographically by code unit. **/
fn compare(string16 a, string16 b) noexce -> s32
{
    ssize count = min2(a.len, b.len);
    ssize i = 0;
    // Equal chunks are independent of byte order. Compare differing code units by value.
    for (; count - i >= 4; i += 4) {
        u64 left, right;
        ::memcpy(&left, a.buf + i, sizeof(left));
        ::memcpy(&right, b.buf + i, sizeof(right));
        if (left != right) {
            break;
        }
    }
    for (; i < count; i += 1) {
        if (a.buf[i] != b.buf[i]) {
            return a.buf[i] < b.buf[i] ? -1 : 1;
        }
    }
    return (a.len > b.len) - (a.len < b.len);
}

/** Compares terminated byte strings, ordering null before any nonnull string. **/
fn compare(cstring a, cstring b) noexce -> s32
{
    if (a.buf == b.buf) {
        return 0;
    }
    if (!a.buf || !b.buf) {
        return a.buf ? 1 : -1;
    }
    auto diff = ::strcmp(a.buf, b.buf);
    return (diff > 0) - (diff < 0);
}

/** Compares terminated UTF-16 strings, ordering null before any nonnull string. **/
cons fn compare(cstring16 a, cstring16 b) noexce -> s32
{
    if (a.buf == b.buf) {
        return 0;
    }
    if (!a.buf || !b.buf) {
        return a.buf ? 1 : -1;
    }
    ssize i = 0;
    while (a.buf[i] != 0 && a.buf[i] == b.buf[i]) {
        i += 1;
    }
    return (a.buf[i] > b.buf[i]) - (a.buf[i] < b.buf[i]);
}

template<typename T> concept SomeString = is_one_of<T, string, string16, cstring, cstring16>;

template<SomeString S>
cons fn operator==(S a, S b) noexce -> b32
{
    if constexpr (is_one_of<S, string, string16>) {
        return a.len == b.len && mem_equal(a.buf, b.buf, a.len * size_of(a.buf[0]));
    } else {
        return compare(a, b) == 0;
    }
}

template<SomeString S>
cons fn operator!=(S a, S b) noexce -> b32
{
    return !(a == b);
}

template<SomeString S>
cons fn operator<(S a, S b) noexce -> b32
{
    return compare(a, b) < 0;
}

template<SomeString S>
cons fn operator<=(S a, S b) noexce -> b32
{
    return compare(a, b) <= 0;
}

template<SomeString S>
cons fn operator>(S a, S b) noexce -> b32
{
    return compare(a, b) > 0;
}

template<SomeString S>
cons fn operator>=(S a, S b) noexce -> b32
{
    return compare(a, b) >= 0;
}

}       // namespace cx
#endif  // CX_BASE_STRING_HH
