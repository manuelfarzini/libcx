/** @file libcx/fmt/fmt.hh **/

#ifndef CX_FMT_FMT_HH
#define CX_FMT_FMT_HH

#include "libcx/arr/slice.hh"
#include "libcx/concept/relation.hh"
#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/io/file.hh"
#include "libcx/io/io.hh"
#include "libcx/io/stream.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/str/string.hh"
#include "libcx/trait/qualifier.hh"
#include "libcx/trait/relation.hh"
#include "libcx/trait/types.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace fmt {

onedef cons ErrorCode FmtErr_InvalidFormat      = 17;
onedef cons ErrorCode FmtErr_ArgumentMismatch   = 18;
onedef cons ErrorCode FmtErr_Unsupported        = 19;
onedef cons ErrorCode FmtErr_TooLarge            = 20;

/** Makes a `Rune` argument print as a Unicode scalar rather than as an integer. **/
struct FmtRune
{
    Rune value;
};

inln cons fn fmt_rune(Rune value) noexce -> FmtRune
{
    return {value};
}

// Internal argument representation shared by the template front end and compiled formatter.
#if CX_HAS_INT128
using FmtUInt = u128;
#else
using FmtUInt = u64;
#endif

enum FmtKind : u8
{
    FmtKind_Unsupported,
    FmtKind_Integer,
    FmtKind_Bool,
    FmtKind_Rune,
    FmtKind_Float,
    FmtKind_Pointer,
    FmtKind_Str8,
    FmtKind_Str16,
    FmtKind_CStr8,
    FmtKind_CStr16,
    FmtKind_CChar16,
    FmtKind_CWide,
    FmtKind_Custom,
};

using FmtCustomProc = proc (*)(Writer&, readptr) noexce -> Res<isize, ErrorCode>;

struct FmtCustom
{
    readptr        value;
    FmtCustomProc  call;
};

union FmtValue
{
    FmtUInt    number;
    f64        real;
    str8       text8;
    str16      text16;
    readptr    ptr;
    FmtCustom  custom;
};

struct FmtArg
{
    FmtKind   kind;
    b8        negative;
    FmtValue  value;
};

/** A custom formatter is found by ADL as `fmt_value(Writer&, T const&)`. **/
template<typename T>
concept CustomFormattable = requires (Writer& w, T const& value) {
    { fmt_value(w, value) } noexce -> SameAs<Res<isize, ErrorCode>>;
};

template<CustomFormattable T>
CX_HIDE fn cx__fmt_custom(Writer& w, readptr p) noexce -> Res<isize, ErrorCode>
{
    return fmt_value(w, *cast(T const*, p));
}

template<typename T>
inln CX_HIDE fn cx__fmt_arg(T const& v) noexce -> FmtArg
{
    if constexpr (same_as<T, str8>) {
        return {FmtKind_Str8, false, {.text8 = v}};
    } else if constexpr (same_as<T, str16>) {
        return {FmtKind_Str16, false, {.text16 = v}};
    } else if constexpr (is_raw_array<T> && Str8Unit<rm_extent<T>>) {
        return {FmtKind_Str8, false, {.text8 = str8_from(v)}};
    } else if constexpr (is_raw_array<T> && Str16Unit<rm_extent<T>>) {
        return {FmtKind_Str16, false, {.text16 = str16_from(v)}};
    } else if constexpr (same_as<T, bool>) {
        return {FmtKind_Bool, false, {.number = FmtUInt(v)}};
    } else if constexpr (same_as<T, FmtRune>) {
        return {FmtKind_Rune, false, {.number = FmtUInt(v.value)}};
    } else if constexpr (one_of<T, char, char8_t, char16_t, char32_t, wchar_t>) {
        if constexpr (same_as<T, char>) {
            return {FmtKind_Rune, false, {.number = FmtUInt(u8(v))}};
        }
        return {FmtKind_Rune, false, {.number = FmtUInt(v)}};
    } else if constexpr (is_integral<T>) {
        b8 negative = T(-1) < T(0) && v < T(0);
        FmtUInt n = FmtUInt(v);
        return {FmtKind_Integer, negative, {.number = negative ? FmtUInt(0) - n : n}};
    } else if constexpr (one_of<T, f32, f64> ||
                         (same_as<T, long double> && LDBL_MANT_DIG == DBL_MANT_DIG &&
                          LDBL_MAX_EXP == DBL_MAX_EXP))
    {
        return {FmtKind_Float, false, {.real = f64(v)}};
    } else if constexpr (same_as<T, declt(nullptr)> || same_as<T, ZeroType>) {
        return {FmtKind_Pointer, false, {.number = 0}};
    } else if constexpr (is_raw_ptr<T>) {
        using Unit = rm_ptr<T>;
        if constexpr (Str8Unit<Unit>) {
            return {FmtKind_CStr8, false, {.ptr = v}};
        } else if constexpr (Str16Unit<Unit>) {
            if constexpr (same_as<rm_cv<Unit>, u16>) {
                return {FmtKind_CStr16, false, {.ptr = v}};
            } else if constexpr (same_as<rm_cv<Unit>, char16_t>) {
                return {FmtKind_CChar16, false, {.ptr = v}};
            } else {
                return {FmtKind_CWide, false, {.ptr = v}};
            }
        } else {
            return {FmtKind_Pointer, false, {.number = FmtUInt(uptr(v))}};
        }
    } else if constexpr (CustomFormattable<T>) {
        return {FmtKind_Custom, false, {.custom = {__builtin_addressof(v), cx__fmt_custom<T>}}};
    } else {
        return {};
    }
}

struct FmtFile
{
    Io    io;
    File  file;
};

CX_HIDE proc cx__format(
    Writer& w, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> Res<isize, ErrorCode>;
CX_HIDE proc cx__format(
    FmtFile target, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> Res<isize, ErrorCode>;
CX_HIDE proc cx__format(
    Io io, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> Res<isize, ErrorCode>;
CX_HIDE proc cx__format(
    Slice<u8> buf, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> Res<str8, ErrorCode>;
CX_HIDE proc cx__format(
    Allocator a, str8 const* pattern, Slice<FmtArg const> args, b32 newline
) noexce -> Res<str8, ErrorCode>;

template<typename T>
concept FmtPattern = requires (T const& src) { str8_from(src); };

template<typename Dest, typename... Ts>
inln CX_HIDE fn cx__format_values(
    Dest& dest, str8 const* pattern, b32 newline, Ts const&... values
) noexce -> auto {
    if constexpr (sizeof...(Ts) == 0) {
        return cx__format(dest, pattern, {}, newline);
    } else {
        FmtArg args[]{cx__fmt_arg(values)...};
        return cx__format(dest, pattern, {args, sizeof...(Ts)}, newline);
    }
}

/**
    `print` families use one ASCII space between adjacent arguments and `%v` for each value.
    `printf` families use `%[flags][width][.precision]verb` fields. `%%` writes `%`.
    For grammar, type rules, error and ownership contracts, see `FMT.md`.
**/
#define CX__FMT_FAMILY(Print, PrintN, PrintF, PrintFN, Target, Result)                \
    template<typename... Ts>                                                          \
    inln fn Print(Target dest, Ts const&... values) noexce -> Res<Result, ErrorCode>  \
    {                                                                                 \
        return cx__format_values(dest, null, false, values...);                       \
    }                                                                                 \
    template<typename... Ts>                                                          \
    inln fn PrintN(Target dest, Ts const&... values) noexce -> Res<Result, ErrorCode> \
    {                                                                                 \
        return cx__format_values(dest, null, true, values...);                        \
    }                                                                                 \
    template<FmtPattern F, typename... Ts>                                            \
    inln fn PrintF(                                                                   \
        Target dest, F const& fmt_src, Ts const&... values                            \
    ) noexce -> Res<Result, ErrorCode> {                                              \
        auto pattern = str8_from(fmt_src);                                            \
        return cx__format_values(dest, &pattern, false, values...);                   \
    }                                                                                 \
    template<FmtPattern F, typename... Ts>                                            \
    inln fn PrintFN(                                                                  \
        Target dest, F const& fmt_src, Ts const&... values                            \
    ) noexce -> Res<Result, ErrorCode> {                                              \
        auto pattern = str8_from(fmt_src);                                            \
        return cx__format_values(dest, &pattern, true, values...);                    \
    }

CX__FMT_FAMILY(wprint, wprintn, wprintf, wprintfn, Writer&, isize)
CX__FMT_FAMILY(print, printn, printf, printfn, Io, isize)
CX__FMT_FAMILY(bprint, bprintn, bprintf, bprintfn, Slice<u8>, str8)
CX__FMT_FAMILY(aprint, aprintn, aprintf, aprintfn, Allocator, str8)

#undef CX__FMT_FAMILY

template<typename... Ts>
inln fn fprint(Io io, File file, Ts const&... values) noexce -> Res<isize, ErrorCode>
{
    FmtFile dest{io, file};
    return cx__format_values(dest, null, false, values...);
}

template<typename... Ts>
inln fn fprintn(Io io, File file, Ts const&... values) noexce -> Res<isize, ErrorCode>
{
    FmtFile dest{io, file};
    return cx__format_values(dest, null, true, values...);
}

template<FmtPattern F, typename... Ts>
inln fn fprintf(
    Io io, File file, F const& fmt_src, Ts const&... values
) noexce -> Res<isize, ErrorCode> {
    FmtFile dest{io, file};
    auto pattern = str8_from(fmt_src);
    return cx__format_values(dest, &pattern, false, values...);
}

template<FmtPattern F, typename... Ts>
inln fn fprintfn(
    Io io, File file, F const& fmt_src, Ts const&... values
) noexce -> Res<isize, ErrorCode> {
    FmtFile dest{io, file};
    auto pattern = str8_from(fmt_src);
    return cx__format_values(dest, &pattern, true, values...);
}

template<typename... Ts>
inln fn aprint(Ts const&... values) noexce -> Res<str8, ErrorCode>
{
    return aprint(heap_allocator(), values...);
}

template<typename... Ts>
inln fn aprintn(Ts const&... values) noexce -> Res<str8, ErrorCode>
{
    return aprintn(heap_allocator(), values...);
}

template<FmtPattern F, typename... Ts>
inln fn aprintf(F const& fmt_src, Ts const&... values) noexce -> Res<str8, ErrorCode>
{
    return aprintf(heap_allocator(), fmt_src, values...);
}

template<FmtPattern F, typename... Ts>
inln fn aprintfn(F const& fmt_src, Ts const&... values) noexce -> Res<str8, ErrorCode>
{
    return aprintfn(heap_allocator(), fmt_src, values...);
}

}       // namespace fmt
}       // namespace cx
#endif  // CX_FMT_FMT_HH
