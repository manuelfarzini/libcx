/** @file libcx/base/prelude.hh **/

#ifndef CX_BASE_PRELUDE_HH
#define CX_BASE_PRELUDE_HH

#if !defined(__clang__)
#    error "libcx requires Clang."
#endif

// Syntax and keywords

#ifndef fn
#    define fn inline auto
#endif
#ifndef proc
#    define proc auto
#endif
#ifndef odef
#    define odef inline
#endif
#ifndef tloc
#    define tloc thread_local
#endif
#ifndef sloc
#    define sloc static
#endif
#ifndef glob
#    define glob static
#endif
#ifndef cons
#    define cons constexpr
#endif
#ifndef comp
#    define comp consteval
#endif
#ifndef noexce
#    define noexce noexcept
#endif
#ifndef with
#    define with requires
#endif
#ifndef declt
#    define declt(x) decltype(x)
#endif
#ifndef proposition
#    define proposition inline constexpr bool
#endif
#ifndef none
#    define none {}
#endif
#ifndef cast
#    define cast(Type, x) ((Type)(x))
#endif
#ifndef size_of
#    define size_of (::cx::ssize)sizeof
#endif
#ifndef count_of
#    define count_of(x) (size_of(::cx::_as_array(x)) / size_of((x)[0]))
#endif
#ifndef align_of
#    define align_of(T) (::cx::ssize(alignof(T)))
#endif
#ifndef align_as
#    define align_as(T) alignas(T)
#endif
#ifndef offset_of
#    define offset_of(T, field) (::cx::ssize(offsetof(T, field)))
#endif

#ifndef or_return
#    define or_return ; if (err) cx_unlike return
#endif
#ifndef or_else
#    define or_else ; if (err) cx_unlike
#endif
#ifndef or_continue
#    define or_continue ; if (err) cx_unlike continue
#endif
#ifndef or_break
#    define or_break ; if (err) cx_unlike break
#endif
#ifndef or_goto
#    define or_goto ; if (err) cx_unlike goto
#endif

// System

#ifndef CX_SYSTEM_WIN
#    if defined(_WIN32)
#        define CX_SYSTEM_WIN 1
#    else
#        define CX_SYSTEM_WIN 0
#    endif
#endif

#ifndef CX_SYSTEM_OSX
#    if defined(__APPLE__) && defined(__MACH__)
#        define CX_SYSTEM_OSX 1
#    else
#        define CX_SYSTEM_OSX 0
#    endif
#endif

#ifndef CX_SYSTEM_LINUX
#    if defined(__linux__) && !defined(__ANDROID__)
#        define CX_SYSTEM_LINUX 1
#    else
#        define CX_SYSTEM_LINUX 0
#    endif
#endif

#if CX_SYSTEM_WIN + CX_SYSTEM_OSX + CX_SYSTEM_LINUX != 1
#    error "libcx requires a Windows, Linux, or macOS target."
#endif

// Clang targets the Microsoft ABI when _MSC_VER is defined.
#ifndef CX_ABI_MSVC
#    if defined(_MSC_VER)
#        define CX_ABI_MSVC 1
#    else
#        define CX_ABI_MSVC 0
#    endif
#endif

// Headers

#include <stddef.h>
#include <string.h>

#if CX_SYSTEM_WIN
#    pragma push_macro("NOMINMAX")
#    pragma push_macro("WIN32_LEAN_AND_MEAN")
#    ifndef NOMINMAX
#        define NOMINMAX 1
#    endif
#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN 1
#    endif
#    include <windows.h>
#    pragma pop_macro("WIN32_LEAN_AND_MEAN")
#    pragma pop_macro("NOMINMAX")
#    if CX_ABI_MSVC
#        include <intrin.h>
#    endif
#else
#    if CX_SYSTEM_OSX
#        include <TargetConditionals.h>
#        if !TARGET_OS_OSX
#            error "libcx supports macOS on Apple platforms."
#        endif
#    endif
#    include <errno.h>
#    include <time.h>
#    include <unistd.h>
#endif

// SIMD

#ifndef CX__NEON
#    if defined(__ARM_NEON)
#        define CX__NEON 1
#    else
#        define CX__NEON 0
#    endif
#endif

#ifndef CX__SSE2
#    if defined(__SSE2__)
#        define CX__SSE2 1
#    else
#        define CX__SSE2 0
#    endif
#endif

#if CX__NEON
#    include <arm_neon.h>
#elif CX__SSE2
#    include <emmintrin.h>
#endif

// Attributes and decorators

#ifndef cx_inline
#    if CX_ABI_MSVC
#        define cx_inline __forceinline
#    else
#        define cx_inline __attribute__((always_inline))
#    endif
#endif

#ifndef cx_noinline
#    if CX_ABI_MSVC
#        define cx_noinline __declspec(noinline)
#    else
#        define cx_noinline __attribute__((noinline))
#    endif
#endif

#ifndef cx_restrict
#    if CX_ABI_MSVC
#        define cx_restrict __restrict
#    else
#        define cx_restrict __restrict__
#    endif
#endif

#ifndef cx_hide
#    if CX_SYSTEM_WIN
#        define cx_hide
#    else
#        define cx_hide __attribute__((visibility("hidden")))
#    endif
#endif

#ifndef cx_noreturn
#    define cx_noreturn [[noreturn]]
#endif

#ifndef cx_intern
#    define cx_intern static
#endif

#ifndef cx_inline_clos
#    define cx_inline_clos __attribute__((always_inline, hot))
#endif

#ifndef cx_noinline_clos
#    define cx_noinline_clos __attribute__((noinline, cold))
#endif

#ifndef cx_printf_args
#    define cx_printf_args(fmt) __attribute__((format(printf, fmt, (fmt + 1))))
#endif

#ifndef cx_like
#    define cx_like [[likely]]
#endif
#ifndef cx_unlike
#    define cx_unlike [[unlikely]]
#endif

// The body runs inside a lambda; return exits that lambda, not the surrounding function.
#ifndef cx_often
#    define cx_often(...)                            \
        cx_like {                                    \
            [&]() cx_inline_clos { __VA_ARGS__; }(); \
        }
#endif
#ifndef cx_rare
#    define cx_rare(...)                               \
        cx_unlike {                                    \
            [&]() cx_noinline_clos { __VA_ARGS__; }(); \
        }
#endif
#ifndef cx_often_if
#    define cx_often_if(cond, ...) if (cond) cx_often(__VA_ARGS__)
#endif
#ifndef cx_rare_if
#    define cx_rare_if(cond, ...) if (cond) cx_rare(__VA_ARGS__)
#endif

#ifndef cx_no_uniq_addr
#    if CX_ABI_MSVC
#        define cx_no_uniq_addr [[msvc::no_unique_address]]
#    else
#        define cx_no_uniq_addr [[no_unique_address]]
#    endif
#endif

#ifndef cx_assume
#    if __has_cpp_attribute(assume)
#        define cx_assume(...) [[assume(__VA_ARGS__)]]
#    else
#        define cx_assume(...) __builtin_assume(__VA_ARGS__)
#    endif
#endif

// Language latest features

// XXX:(manu) To be removed once the compiler support becomes more extensive.
#ifndef CX__HAS_TEMPLATE_FOR
#    if defined(__cpp_expansion_statements) || \
        (!defined(__apple_build_version__) && __clang_major__ >= 23 && __cplusplus > 202302L)
#        define CX__HAS_TEMPLATE_FOR 1
#    else
#        define CX__HAS_TEMPLATE_FOR 0
#    endif
#endif

// Debugger trap

#ifndef cx_debug_trap
#    if CX_ABI_MSVC
#        define cx_debug_trap() __debugbreak()
#    else
#        define cx_debug_trap() __builtin_debugtrap()
#    endif
#endif

// Macro utilities

#ifndef CX__JOIN2
#    define CX__JOIN2(a, b) a##b
#endif
#ifndef CX_JOIN2
#    define CX_JOIN2(a, b) CX__JOIN2(a, b)
#endif
#ifndef CX_JOIN3
#    define CX_JOIN3(a, b, c) CX_JOIN2(CX_JOIN2(a, b), c)
#endif
#ifndef CX_JOIN4
#    define CX_JOIN4(a, b, c, d) CX_JOIN2(CX_JOIN3(a, b, c), d)
#endif
#ifndef CX__STR
#    define CX__STR(x) #x
#endif
#ifndef CX_STR
#    define CX_STR(x) CX__STR(x)
#endif
#ifndef CX_VA
#    define CX_VA(...) __VA_ARGS__
#endif
#ifndef CX_UNIQ
#    if __has_warning("-Wc2y-extensions")
#        define CX_UNIQ(base)                                         \
            _Pragma("clang diagnostic push")                          \
            _Pragma("clang diagnostic ignored \"-Wc2y-extensions\"")  \
            CX_JOIN2(base, __COUNTER__)                               \
            _Pragma("clang diagnostic pop")
#    else
#        define CX_UNIQ(base) CX_JOIN2(base, __COUNTER__)
#    endif
#endif

// For each macros

#ifndef CX__EXPAND1
#    define CX__EXPAND1(...) __VA_ARGS__
#endif
#ifndef CX__EXPAND4
#    define CX__EXPAND4(...) CX__EXPAND1(CX__EXPAND1(CX__EXPAND1(CX__EXPAND1(__VA_ARGS__))))
#endif
#ifndef CX__EXPAND16
#    define CX__EXPAND16(...) CX__EXPAND4(CX__EXPAND4(CX__EXPAND4(CX__EXPAND4(__VA_ARGS__))))
#endif
#ifndef CX__EXPAND64
#    define CX__EXPAND64(...) \
        CX__EXPAND16(CX__EXPAND16(CX__EXPAND16(CX__EXPAND16(__VA_ARGS__))))
#endif
#ifndef CX__EMPTY
#    define CX__EMPTY()
#endif
#ifndef CX__COMMA
#    define CX__COMMA() ,
#endif
#ifndef CX__FOR_EACH_APPLY
#    define CX__FOR_EACH_APPLY(M, arg, item) M(item)
#endif
#ifndef CX__FOR_EACH_APPLY_ARG
#    define CX__FOR_EACH_APPLY_ARG(M, arg, item) M(arg, item)
#endif
#ifndef CX__FOR_EACH_NEXT
#    define CX__FOR_EACH_NEXT() CX__FOR_EACH_STEP
#endif
#ifndef CX__FOR_EACH_STEP
#    define CX__FOR_EACH_STEP(apply, sep, M, arg, item, ...) \
        apply(M, arg, item)                                  \
        __VA_OPT__(sep() CX__FOR_EACH_NEXT CX__EMPTY() ()(apply, sep, M, arg, __VA_ARGS__))
#endif
#ifndef CX_FOR_EACH
#    define CX_FOR_EACH(M, ...)                                                  \
        __VA_OPT__(CX__EXPAND64(                                                 \
            CX__FOR_EACH_STEP(CX__FOR_EACH_APPLY, CX__EMPTY, M, (), __VA_ARGS__) \
        ))
#endif
#ifndef CX_FOR_EACH_COMMA
#    define CX_FOR_EACH_COMMA(M, ...)                                            \
        __VA_OPT__(CX__EXPAND64(                                                 \
            CX__FOR_EACH_STEP(CX__FOR_EACH_APPLY, CX__COMMA, M, (), __VA_ARGS__) \
        ))
#endif
#ifndef CX_FOR_EACH_WITH_ARG
#    define CX_FOR_EACH_WITH_ARG(M, arg, ...)                                         \
        __VA_OPT__(CX__EXPAND64(                                                      \
            CX__FOR_EACH_STEP(CX__FOR_EACH_APPLY_ARG, CX__EMPTY, M, arg, __VA_ARGS__) \
        ))
#endif

namespace cx {

// Primitive types

using s8 = __INT8_TYPE__;
using u8 = __UINT8_TYPE__;
using s16 = __INT16_TYPE__;
using u16 = __UINT16_TYPE__;
using s32 = __INT32_TYPE__;
using u32 = __UINT32_TYPE__;
using s64 = __INT64_TYPE__;
using u64 = __UINT64_TYPE__;
using sptr = __INTPTR_TYPE__;
using uptr = __UINTPTR_TYPE__;
using ssize = __PTRDIFF_TYPE__;
using usize = __SIZE_TYPE__;
using b8 = u8;
using b16 = u16;
using b32 = u32;
using f32 = float;
using f64 = double;
using mutaptr = void*;
using readptr = void const*;
using byteptr = u8*;
using null_ptr = declt(nullptr);

static_assert(size_of(mutaptr) == 8 && size_of(ssize) == 8 && size_of(usize) == 8,
              "libcx requires a 64-bit target.");
static_assert(u8(256) == 0, "libcx requires 8-bit bytes.");
static_assert(size_of(s8) == 1 && size_of(u8) == 1 && size_of(s16) == 2 && size_of(u16) == 2);
static_assert(size_of(s32) == 4 && size_of(u32) == 4 && size_of(s64) == 8 && size_of(u64) == 8);
static_assert(size_of(sptr) == 8 && size_of(uptr) == 8 && size_of(f32) == 4 && size_of(f64) == 8);

odef cons ssize MAX_SSIZE = ssize(usize(-1) >> 1);
odef cons ssize PTR_SIZE = size_of(mutaptr);
odef cons ssize PTR_ALIGN = align_of(mutaptr);
odef cons ssize DEF_ALIGN = 2 * PTR_ALIGN;

// Language extensions

struct ZeroType
{
    cons operator ssize() const noexce { return 0; }
    cons operator null_ptr() const noexce { return nullptr; }

    template<typename T>
    cons operator T*() const noexce { return nullptr; }
};

odef cons ZeroType null{};

template<typename T, typename Tag>
struct Distinct
{
    T val;
    cons Distinct() noexce = default;
    cons Distinct(T v) noexce : val{v} {}
    cons operator T() const noexce { return val; }
};

#ifndef CX_DISTINCT
#    define CX_DISTINCT(Name, T) Name = ::cx::Distinct<T, struct Name##Tag>
#endif

template<typename F>
struct _Defer
{
    F call;
    ~_Defer() noexce { call(); }
};

struct _DeferTag {};

template<typename F>
fn operator+(_DeferTag, F call) noexce -> _Defer<F>
{
    return {call};
}

#ifndef defer
#    define defer auto CX_UNIQ(cx__defer_) = ::cx::_DeferTag{} + [&]() noexce
#endif

// Keep init alive for cleanup, including when the body breaks or returns.
#ifndef cx_defer_loop
#    define cx_defer_loop(init, ...)                                       \
        for (bool cx__dl_more_ = true; cx__dl_more_; cx__dl_more_ = false) \
            for (init; cx__dl_more_; cx__dl_more_ = false)                 \
                for (defer { __VA_ARGS__; }; cx__dl_more_; )
#endif
#ifndef cx_dl_stop
#    define cx_dl_stop() (cx__dl_more_ = false)
#endif

// Native basic output

#if CX_SYSTEM_WIN
using _NativeFileHandle = HANDLE;
#else
using _NativeFileHandle = int;
#endif

// Writes at most len bytes to a borrowed synchronous handle. Returns -1 on error.
fn _file_write(_NativeFileHandle fd, readptr buf, ssize len) noexce -> ssize
{
#if CX_SYSTEM_WIN
    cons ssize max_write = 1 << 30;
    DWORD written = 0;
    auto amount = DWORD(len < max_write ? len : max_write);
    if (!::WriteFile(fd, buf, amount, &written, nullptr)) {
        return -1;
    }
    return ssize(written);
#else
    ssize written;
    do {
        written = ::write(fd, buf, usize(len));
    } while (written < 0 && errno == EINTR);
    return written;
#endif
}

fn _file_write_all(_NativeFileHandle fd, char const* buf, ssize len) noexce -> bool
{
    while (len > 0) {
        ssize written = _file_write(fd, buf, len);
        if (written <= 0) {
            return false;
        }
        buf += written;
        len -= written;
    }
    return true;
}

cx_inline fn _stdout_write(char const* buf, ssize len) noexce -> void
{
#if CX_SYSTEM_WIN
    _file_write_all(::GetStdHandle(STD_OUTPUT_HANDLE), buf, len);
#else
    _file_write_all(STDOUT_FILENO, buf, len);
#endif
}

// Diagnostics

/** Identifies the call site for diagnostics. **/
struct SourceLoc
{
    char const*  file;
    char const*  func;
    s32          line;
};

cons fn source_location(
    char const*  file  =  __builtin_FILE(),
    char const*  func  =  __builtin_FUNCTION(),
    s32          line  =  __builtin_LINE()
) noexce -> SourceLoc {
    return {file, func, line};
}

using AssertFailureProc = proc (*)(
    SourceLoc loc, char const* kind, char const* expr, char const* message
) noexce -> void;

fn _default_assert_failure_proc(
    SourceLoc loc, char const* kind, char const* expr, char const* message
) noexce -> void {
    char decimal[12];
    auto first = decimal + size_of(decimal);
    first -= 1;
    *first = '\0';
    u32 num = loc.line < 0 ? 0u - u32(loc.line) : u32(loc.line);
    do {
        first -= 1;
        *first = char('0' + num % 10);
        num /= 10;
    } while (num != 0);
    if (loc.line < 0) {
        first -= 1;
        *first = '-';
    }

#if CX_SYSTEM_WIN
    auto fd = ::GetStdHandle(STD_ERROR_HANDLE);
#else
    auto fd = STDERR_FILENO;
#endif
    char const* parts[] = {
        loc.file, ":", first, ": ", loc.func, ": ", kind,
        *expr ? ": " : "", expr, *message ? ": " : "", message, "\n",
    };
    for (auto part : parts) {
        if (!_file_write_all(fd, part, ssize(::strlen(part)))) {
            break;
        }
    }
}

/** This thread's assertion reporter; null selects the default reporter. **/
odef tloc AssertFailureProc assert_failure_proc = nullptr;

cx_noreturn fn cx_unreachable() noexce -> void
{
    __builtin_trap();
}

cx_noreturn cx_noinline
fn _assert_failure(
    SourceLoc loc, char const* kind, char const* expr, char const* message = ""
) noexce -> void {
    auto report = assert_failure_proc ? assert_failure_proc : _default_assert_failure_proc;
    report(loc, kind, expr, message);
    cx_unreachable();
}

// Fundamental utilities

#ifndef cx_unused
#    define cx_unused(x) ((void)(x))
#endif

struct EmptyType {};
odef cons EmptyType EMPTY{};

template<usize I> with (I < size_of(usize) * 8)
odef cons usize BIT = usize(1) << I;

template<typename E, usize N>
cx_inline cons fn _as_array(E const (&arr)[N]) noexce -> E const (&)[N]
{
    return arr;
}

template<typename T>
cx_inline cons fn min2(T a, T b) noexce -> T
{
    return b < a ? b : a;
}

template<typename T>
cx_inline cons fn max2(T a, T b) noexce -> T
{
    return a < b ? b : a;
}

template<typename T>
cx_inline cons fn clamp(T x, T lo, T hi) noexce -> T
{
    return min2(max2(x, lo), hi);
}

}

// Assertions and diagnostics

#ifndef cx_panic
#    define cx_panic(message) \
        ::cx::_assert_failure(::cx::source_location(), "Panic", "", (message))
#endif

#ifndef CX__ASSERT
#    define CX__ASSERT(expr, text, ...)                            \
        do {                                                       \
            if (!(expr)) cx_unlike {                               \
                ::cx::_assert_failure(                             \
                    ::cx::source_location(), "Assert Failure",     \
                    text __VA_OPT__(, ) __VA_ARGS__                \
                );                                                 \
            }                                                      \
        } while (false)
#endif

#ifndef cx_assert_hard
#    define cx_assert_hard(expr, ...) \
        CX__ASSERT(expr, #expr __VA_OPT__(, ) __VA_ARGS__)
#endif

#ifndef CX_DEBUG_ENABLED
#    if defined(NDEBUG)
#        define CX_DEBUG_ENABLED 0
#    else
#        define CX_DEBUG_ENABLED 1
#    endif
#endif

#ifndef CX_ASSERT_ENABLED
#    if defined(NDEBUG)
#        define CX_ASSERT_ENABLED 0
#    else
#        define CX_ASSERT_ENABLED 1
#    endif
#endif

#ifndef cx_debug
#    if CX_DEBUG_ENABLED
#        define cx_debug(...) __VA_ARGS__
#    else
#        define cx_debug(...)
#    endif
#endif

#ifndef cx_assert
#    if CX_ASSERT_ENABLED
#        define cx_assert(expr, ...) CX__ASSERT(expr, #expr __VA_OPT__(, ) __VA_ARGS__)
#    else
#        define cx_assert(...) ((void)0)
#    endif
#endif

// Bit operations

#ifndef cx_splat_8_32
#    define cx_splat_8_32(x) ((::cx::u32(-1) / 255) * ::cx::u8(x))
#endif
#ifndef cx_splat_8_64
#    define cx_splat_8_64(x) ((::cx::u64(-1) / 255) * ::cx::u8(x))
#endif
#ifndef cx_splat_32_64
#    define cx_splat_32_64(x) (::cx::u64(::cx::u32(x)) * ::cx::u64(0x100000001ull))
#endif

#ifndef cx_mask_set
#    define cx_mask_set(var, set, mask) \
        do {                            \
            if (set) {                  \
                (var) |= (mask);        \
            } else {                    \
                (var) &= ~(mask);       \
            }                           \
        } while (false)
#endif

// Testing

#ifndef CX_TEST_DEFINE
#    define CX_TEST_DEFINE(name) fn test_##name() noexce -> void
#endif
#ifndef CX_TEST_RUN
#    define CX_TEST_RUN(name) ::cx::test_##name()
#endif
#ifndef CX_TEST_CASE
#    define CX_TEST_CASE(name)                                                             \
        do {                                                                               \
            ::cx::_stdout_write("Testing " #name "\n", size_of("Testing " #name "\n") - 1); \
            CX_TEST_RUN(name);                                                             \
        } while (false)
#endif

#endif  // CX_BASE_PRELUDE_HH
