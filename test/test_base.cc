#include "libcx/base/prelude.hh"

#if !CX_SYSTEM_WIN
#    include <pthread.h>
#    include <signal.h>
#    include <sys/wait.h>
#endif

#include "libcx/base/bit_set.hh"
#include "libcx/base/builtin.hh"
#include "libcx/base/concept.hh"
#include "libcx/base/trait.hh"
#include "libcx/base/tuple.hh"

namespace cx {

auto test_base_peer_context() noexce -> Context*;
auto test_base_peer_assert_failure_proc() noexce -> AssertFailureProc*;

fn _test_reporter(SourceLoc, char const*, char const*, char const*) noexce -> void {}

struct Defaults
{
    s32 value = 42;
};

static_assert(PassiveType<Defaults>);
static_assert(StorageType<Defaults>);
static_assert(!StorageType<s32 const>);
static_assert(!is_implicit_lifetime<void>);
static_assert(is_same<NoRef<s32 const&>, s32 const>);
static_assert(is_same<NoCV<u8 const volatile[3]>, u8[3]>);
static_assert(is_same<NoCV<s32 const&>, s32 const&>);
static_assert(is_same<Plain<s32 const volatile&&>, s32>);
static_assert(is_same<TypeAt<1, s32, u32&>, u32&>);
static_assert(len(array_static<s32, 0>{}) == 0);
static_assert(cap(array_inline<s32, 0>{}) == 0);
static_assert(SomeDynamicArray<array<s32> const&> && !is_dynamic_array<array<s32> const&>);
static_assert(SomeStaticArray<array_static<u8, 2> const&>);
static_assert(SomeInlineArray<array_inline<u8, 2> const&>);
static_assert(SomeSlice<slice<u8 const> const&>);
static_assert(is_cv<s32 const> && is_cv<s32 volatile> && is_cv<s32 const volatile>);
static_assert(!is_cv<s32> && !is_cv<s32 const&>);
static_assert(CV<s32 const> && Const<s32 const> && Volatile<s32 volatile>);
static_assert(SomeRawArray<s32[2]> && SomeIntegral<s32> && SomeFloating<f32>);
static_assert(OneOf<s32, u8, s32> && !OneOf<s32, u8, u32>);
static_assert(Constructible<s32> && NothrowConstructible<s32> && ValueInitable<s32>);

struct TestThrowingConstructor
{
    TestThrowingConstructor() noexcept(false);
};
static_assert(Constructible<TestThrowingConstructor> && !NothrowConstructible<TestThrowingConstructor>);

#define CX_TEST_ADD(x) + (x)
#define CX_TEST_ADD_WITH(factor, x) + (factor) * (x)
#define CX_TEST_ID(x) x
static_assert((0 CX_FOR_EACH(CX_TEST_ADD, 1, 2, 3, 4, 5)) == 15);
static_assert((0 CX_FOR_EACH_WITH_ARG(CX_TEST_ADD_WITH, 2, 1, 2, 3, 4, 5, 6, 7)) == 56);
static_assert((0 CX_FOR_EACH(CX_TEST_ADD)) == 0);
cons s32 test_macro_values[] = {CX_FOR_EACH_COMMA(CX_TEST_ID, 1, 2, 3, 4, 5, 6, 7)};
static_assert(count_of(test_macro_values) == 7 && test_macro_values[6] == 7);
static_assert((0 CX_FOR_EACH(CX_TEST_ADD,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1
)) == 86);
#undef CX_TEST_ADD
#undef CX_TEST_ADD_WITH
#undef CX_TEST_ID

template<typename E, typename S>
struct TestMemberTypes
{
    CX_DEF_MEMBER_TYPES(E, S);
};

cons fn _test_reverse() noexce -> bool
{
    array_static<s32, 3> values{{1, 2, 3}};
    s32 order = 0;
    for (auto& value : reverse(values)) {
        order = order * 10 + value;
        value += 1;
    }
    if (order != 321 || values[0] != 2 || values[2] != 4) {
        return false;
    }
    auto const& immutable = values;
    static_assert(is_same<decltype(*begin(reverse(immutable))), s32 const&>);
    static_assert(is_same<decltype(*begin(reverse(slice_of(values)))), s32&>);
    for (auto const& value : reverse(immutable)) {
        order += value;
    }
    for (auto& value : reverse(slice_of(values))) {
        value += 1;
    }
    for (auto value : reverse(slice<s32>{})) {
        order += value;
    }
    array_static<s32, 0> empty{};
    for (auto value : reverse(empty)) {
        order += value;
    }
    array_inline<s32, 0> inline_empty{};
    for (auto value : reverse(inline_empty)) {
        order += value;
    }
    array<s32> dynamic_empty{};
    for (auto value : reverse(dynamic_empty)) {
        order += value;
    }
    return order == 330 && values[0] == 3 && values[2] == 5;
}
static_assert(_test_reverse());

fn _test_defer_loop_return(s32& cleanups) noexce -> s32
{
    cx_defer_loop (s32 value = 7, cleanups += value) {
        return value;
    }
    return 0;
}

#if !CX_SYSTEM_WIN
sloc int _test_report_fd;
sloc s32 _test_failure_line;
sloc char const* _test_failure_kind;
sloc char const* _test_failure_expr;
sloc char const* _test_failure_message;

fn _test_assert_failure_proc(
    SourceLoc loc, char const* kind, char const* expr, char const* message
) noexce -> void {
    char result = loc.line == _test_failure_line && ::strstr(loc.file, "test_base.cc") &&
                  ::strcmp(loc.func, "_test_assert_failure") == 0 &&
                  ::strcmp(kind, _test_failure_kind) == 0 &&
                  ::strcmp(expr, _test_failure_expr) == 0 &&
                  ::strcmp(message, _test_failure_message) == 0 ? 'y' : 'n';
    cx_unused(::write(_test_report_fd, &result, 1));
}

fn _test_assert_failure(s32 mode) noexce -> void
{
    int channel[2];
    cx_assert_hard(::pipe(channel) == 0);
    auto child = ::fork();
    cx_assert_hard(child >= 0);
    if (child == 0) {
        ::close(channel[0]);
        _test_report_fd = channel[1];
        assert_failure_proc = _test_assert_failure_proc;
        if (mode == 0) {
            _test_failure_kind = "Assert Failure";
            _test_failure_expr = "false";
            _test_failure_message = "hard";
            _test_failure_line = __LINE__ + 1;
            cx_assert_hard(false, "hard");
        } else if (mode == 1) {
            _test_failure_kind = "Panic";
            _test_failure_expr = "";
            _test_failure_message = "panic";
            _test_failure_line = __LINE__ + 1;
            cx_panic("panic");
        } else if (mode == 2) {
            _test_failure_kind = "Assert Failure";
            _test_failure_expr = "false";
            _test_failure_message = "";
            _test_failure_line = __LINE__ + 1;
            cx_assert(false);
        } else {
            cx_unreachable();
        }
        ::_exit(100);
    }

    ::close(channel[1]);
    char result = 0;
    auto count = ::read(channel[0], &result, 1);
    ::close(channel[0]);
    int status;
    cx_assert_hard(::waitpid(child, &status, 0) == child);
    cx_assert_hard(WIFSIGNALED(status) && WTERMSIG(status) != SIGABRT);
    cx_assert_hard(mode == 3 ? count == 0 : count == 1 && result == 'y');
}

fn _test_default_assert_failure() noexce -> void
{
    int channel[2];
    cx_assert_hard(::pipe(channel) == 0);
    auto child = ::fork();
    cx_assert_hard(child >= 0);
    if (child == 0) {
        ::close(channel[0]);
        if (::dup2(channel[1], STDERR_FILENO) < 0) {
            ::_exit(100);
        }
        ::close(channel[1]);
        assert_failure_proc = nullptr;
        cx_panic("default reporter");
    }

    ::close(channel[1]);
    char text[1024];
    usize used = 0;
    for (;;) {
        auto count = ::read(channel[0], text + used, sizeof(text) - 1 - used);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            break;
        }
        used += usize(count);
        if (used == sizeof(text) - 1) {
            break;
        }
    }
    ::close(channel[0]);
    text[used] = '\0';
    int status;
    cx_assert_hard(::waitpid(child, &status, 0) == child);
    cx_assert_hard(WIFSIGNALED(status) && WTERMSIG(status) != SIGABRT);
    cx_assert_hard(::strstr(text, "test_base.cc") && ::strstr(text, "_test_default_assert_failure"));
    cx_assert_hard(::strstr(text, "Panic: default reporter"));
}
#endif

CX_TEST_DEFINE(base_assertions)
{
    s32 evaluated = 0;
    cx_assert_hard((evaluated += 1) == 1);
    cx_assert((evaluated += 1) == 2);
#if CX_ASSERT_ENABLED
    cx_assert_hard(evaluated == 2);
#else
    cx_assert_hard(evaluated == 1);
#endif
    cx_assert_hard(assert_failure_proc == nullptr);
    cx_assert_hard(test_base_peer_assert_failure_proc() == &assert_failure_proc);
#if !CX_SYSTEM_WIN
    _test_assert_failure(0);
    _test_assert_failure(1);
#    if CX_ASSERT_ENABLED
    _test_assert_failure(2);
#    endif
    _test_assert_failure(3);
    _test_default_assert_failure();
#endif
}

template<typename T, T... I>
struct TupleIndices {};

template<ssize... I>
comp fn _test_tuple_arity(TupleIndices<ssize, I...>) noexce -> bool
{
    auto t = tuple{I...};
    static_assert(SomeTuple<declt(t)> && PassiveType<declt(t)>);
    auto const& c = t;
    ((get<I>(t) += 1), ...);
    return len(c) == size_of...(I) && ((get<I>(c) == I + 1) && ...);
}

template<ssize... I>
comp fn _test_tuple_arities(TupleIndices<ssize, I...>) noexce -> bool
{
    return (_test_tuple_arity(__make_integer_seq<TupleIndices, ssize, I>{}) && ...);
}

static_assert(_test_tuple_arities(__make_integer_seq<TupleIndices, ssize, 33>{}));
static_assert(get<1>(Res<u32, ssize>{42, -1}) == -1);

using TupleFields = tuple<s32 const, u8 const[2], f32 volatile, s32 const&, u32&&, s32 const*>;
using TupleValues = tuple<s32, u8[2], f32, s32 const&, u32&&, s32 const*>;
static_assert(is_same<TupElemIn<1, TupleFields const&>, u8 const[2]>);
static_assert(is_same<TupElemIn<4, TupleFields const&>, u32&&>);
static_assert(is_same<TupNoCV<TupleFields const&>, TupleValues>);
static_assert(is_same<TupNoCV<tuple<>>, tuple<>>);

template<ssize I, typename T> concept HasTupleField = requires { typename TupElemIn<I, T>; };
static_assert(!HasTupleField<0, tuple<>> && !HasTupleField<-1, TupleFields>);
static_assert(HasTupleField<5, TupleFields> && !HasTupleField<6, TupleFields>);

// External C++ types: distinguish a deleted move from a move out of a borrowed object.
struct TupleCopyOnly
{
    s32 value = 42;
    TupleCopyOnly() = default;
    TupleCopyOnly(TupleCopyOnly const&) = default;
    TupleCopyOnly(TupleCopyOnly&&) = delete;
};

struct TupleMoveProbe
{
    s32 value = 7;
    TupleMoveProbe() = default;
    TupleMoveProbe(TupleMoveProbe const&) = default;
    cons TupleMoveProbe(TupleMoveProbe&& src) noexce : value(src.value) { src.value = 0; }
};

comp fn _test_tuple_extraction() noexce -> bool
{
    TupleMoveProbe x{};
    auto a = get<0>(tuple<TupleMoveProbe&>{x});
    auto b = get<0>(tuple<TupleMoveProbe&&>{static_cast<TupleMoveProbe&&>(x)});
    tuple<TupleMoveProbe> owned{};
    auto const& c = owned;
    static_assert(is_same<declt(get<0>(c)), TupleMoveProbe const&>);
    auto d = get<0>(static_cast<tuple<TupleMoveProbe>&&>(owned));
    return x.value == 7 && a.value == 7 && b.value == 7 && d.value == 7 && owned.e00.value == 0;
}

static_assert(get<0>(tuple<TupleCopyOnly>{}).value == 42);
static_assert(_test_tuple_extraction());

CX_TEST_DEFINE(base_foundation)
{
    using CX_DISTINCT(UserID, u64);
    using CX_DISTINCT(GroupID, u64);
    static_assert(!is_same<UserID, GroupID> && !is_enum<UserID>);
    static_assert(is_same<__underlying_type(AllocMode), u8>);
    static_assert(is_same<__underlying_type(AllocError), u8>);
    static_assert(AllocError_None == 0 && AllocError_Exhausted == 1);
    static_assert(AllocError_InvalidPointer == 2 && AllocError_InvalidArgument == 3);
    static_assert(AllocError_ModeNotImplemented == 4);
    TestMemberTypes<s32, ssize> const members{};
    CX_USE_MEMBER_TYPES(members);
    static_assert(is_same<Elem, s32> && is_same<Size, ssize>);
    static_assert(is_same<Iter, s32*> && is_same<Cter, s32 const*>);
    static_assert(is_same<Rter, RevIterator<s32*>> && is_same<CRter, RevIterator<s32 const*>>);
    static_assert(is_same<elem_in(members), Elem> && is_same<size_in(members), Size>);
    static_assert(is_same<iter_in(members), Iter> && is_same<cter_in(members), Cter>);
    static_assert(is_same<rter_in(members), Rter> && is_same<crter_in(members), CRter>);
    auto pair = tuple{7, 'a'};
    auto& [value, letter] = pair;
    get<0>(pair) = 2;
    cx_assert_hard(value == 2 && letter == 'a' && len(pair) == 2);
    tuple<s32[2], u8> native{{3, 5}, 7};
    auto& [items, tag] = native;
    static_assert(is_same<declt(get<0>(native)), s32 (&)[2]>);
    get<0>(native)[1] = 9;
    cx_assert_hard(items[1] == 9 && tag == native.e01);

    s32 order = 0;
    {
        defer { order = order * 10 + 1; };
        defer { order = order * 10 + 2; };
    }
    cx_assert_hard(order == 21);

    s32 cleanups = 0;
    cx_defer_loop (s32 count = 0, cleanups += count) {
        count += 1;
        if (count < 3) {
            continue;
        }
        cx_dl_stop();
    }
    cx_assert_hard(cleanups == 3);
    cx_defer_loop (s32 count = 4, cleanups += count) {
        break;
    }
    cx_assert_hard(cleanups == 7);
    cx_assert_hard(_test_defer_loop_return(cleanups) == 7 && cleanups == 14);

    AllocError err = AllocError_InvalidPointer;
    cx_assert_hard(err);
    err = none;
    s32* ptr = null;
    cx_assert_hard(!err && !ptr);
}

template<typename E, typename U>
concept TestBitSet = requires { typename bit_set<E, U>; };

template<typename E>
concept TestModeIndex = requires (bit_set<AllocMode>& set, E e) { insert(set, e); };

CX_TEST_DEFINE(base_bit_set)
{
    static_assert(TestBitSet<AllocMode, u8> && !TestBitSet<AllocMode, s32>);
    static_assert(!TestBitSet<u8, u8> && !TestBitSet<AllocMode, bool>);
    static_assert(TestModeIndex<AllocMode> && !TestModeIndex<AllocError> && !TestModeIndex<u8>);
    static_assert(PassiveType<bit_set<AllocMode>>);
    static_assert(size_of(bit_set<AllocMode, u8>) == 1);
    static_assert(AllocMode_Alloc == 0 && bit_set_of(AllocMode_Alloc).bits == 1);
    static_assert(bit_set_of<AllocMode, u8>(AllocMode_ResizeNonZeroed).bits == 0x80);
    cons auto a = bit_set_of(AllocMode_Alloc, AllocMode_Free);
    cons auto b = bit_set_of(AllocMode_Resize, AllocMode_Free);
    static_assert((a | b).bits == 11 && (a & b).bits == 2 && (a - b).bits == 1);
    static_assert(contains(a, AllocMode_Alloc) && !contains(a, AllocMode_Resize));

    bit_set<AllocMode, u8> modes = none;
    cx_assert_hard(!modes.bits && !contains(modes, AllocMode_Alloc));
    for (ssize i = 0; i < 8; i += 1) {
        insert(modes, AllocMode(i));
        insert(modes, AllocMode(i));
        cx_assert_hard(contains(modes, AllocMode(i)));
    }
    cx_assert_hard(modes.bits == 0xFF);
    remove(modes, AllocMode_Alloc);
    remove(modes, AllocMode_Alloc);
    insert(modes, AllocMode(8));
    remove(modes, AllocMode(255));
    cx_assert_hard(modes.bits == 0xFE && !contains(modes, AllocMode(8)));
    modes = none;
    cx_assert_hard(!modes.bits);

    enum Index : s64
    {
        Index_First,
        Index_Second,
    };
    static_assert(bit_set_of<Index, u32>(Index(31)).bits == 0x80000000u);
    static_assert(bit_set_of<Index, u64>(Index(63)).bits == 0x8000000000000000ull);
    static_assert(!bit_set_of<Index, u64>(Index(-1), Index(64), Index(MAX_SSIZE)).bits);
    auto wide = bit_set_of<Index, u64>(Index_First, Index_Second);
    for (ssize i = -1; i <= 64; i += 1) {
        insert(wide, Index(i));
        cx_assert_hard(contains(wide, Index(i)) == (i >= 0 && i < 64));
    }
    cx_assert_hard(wide.bits == u64(-1));
}

CX_TEST_DEFINE(base_memory)
{
    u8 bytes[49];
    for (ssize offset = 0; offset < 8; offset += 1) {
        for (ssize size = 0; size <= 40; size += 1) {
            mem_set(bytes, 0xAA, size_of(bytes));
            mem_zero_condition(bytes + offset, size);
            for (ssize i = 0; i < size_of(bytes); i += 1) {
                u8 expect = i >= offset && i < offset + size ? 0 : 0xAA;
                cx_assert_hard(bytes[i] == expect, "conditional zero touched the wrong byte");
            }
        }
    }
    u8 buf[]{1, 2, 3, 4};
    u8 out[4];
    mem_copy_no_over(out, buf, 4);
    cx_assert_hard(mem_equal(out, buf, 4) && mem_compare(out, buf, 4) == 0);
    mem_copy(buf + 1, buf, 3);
    cx_assert_hard(buf[0] == 1 && buf[1] == 1 && buf[2] == 2 && buf[3] == 3);
    mem_copy(buf, buf + 1, 3);
    cx_assert_hard(buf[0] == 1 && buf[1] == 2 && buf[2] == 3);
    cx_assert_hard(align_up(ssize(129), 64) == 192 && align_down(ssize(129), 64) == 128);
}

// Check each suffix in isolation: a long sequence of shifts can overwrite an earlier error.
// Keep the displacement constant at each call site, as it is for single-element edits.
template<ssize width>
fn _test_mem_copy_shifts(byteptr expected, byteptr actual) noexce -> void
{
    for (ssize count = 0; count <= 96; count += 1) {
        ssize size = width * count;
        for (ssize offset = 0; offset < 16; offset += min2(width, ssize(8))) {
            ssize lo = 16 + offset;
            ssize hi = lo + width;
            ssize extent = hi + size + 16;
            for (ssize i = 0; i < extent; i += 1) {
                expected[i] = u8(i ^ (i >> 8));
            }
            mem_copy_no_over(actual, expected, extent);
            ::memmove(expected + hi, expected + lo, usize(size));
            mem_copy(actual + hi, actual + lo, size);
            cx_assert_hard(mem_equal(actual, expected, extent));

            mem_set(expected + lo, 0xAA, width);
            mem_set(actual + lo, 0xAA, width);
            ::memmove(expected + lo, expected + hi, usize(size));
            mem_copy(actual + lo, actual + hi, size);
            cx_assert_hard(mem_equal(actual, expected, extent));
        }
    }
}

CX_TEST_DEFINE(base_mem_copy)
{
    u8 input[896];
    u8 expected[size_of(input)];
    u8 actual[size_of(input)];
    for (ssize i = 0; i < size_of(input); i += 1) {
        input[i] = u8(i ^ (i >> 8));
    }

    cons ssize shifts[]{
        -129, -128, -65, -64, -63, -32, -24, -17, -16, -8, -4, -2, -1,
        0, 1, 2, 3, 4, 8, 16, 17, 24, 32, 63, 64, 65, 128, 129
    };
    mem_copy(nullptr, nullptr, 0);
    for (ssize size = 0; size <= 600; size += 1) {
        for (ssize offset = 0; offset < 16; offset += 1) {
            ssize src = 144 + offset;
            for (ssize shift : shifts) {
                ssize dst = src + shift;
                mem_copy_no_over(expected, input, size_of(input));
                mem_copy_no_over(actual, input, size_of(input));
                ::memmove(expected + dst, expected + src, usize(size));
                mem_copy(actual + dst, actual + src, size);
                cx_assert_hard(mem_equal(expected, actual, size_of(input)));
            }
        }

        // Put both ranges against the end of their respective buffers.
        ssize start = size_of(input) - size;
        mem_copy(actual + start, input + start, size);
        cx_assert_hard(mem_equal(actual + start, input + start, size));
    }

    cons ssize stream_min = 32 * 1024;
    align_as(128) u8 large_src[2 * (stream_min + 1) + 1];
    align_as(128) u8 large_dst[size_of(large_src)];
    _test_mem_copy_shifts<1>(large_src, large_dst);
    _test_mem_copy_shifts<2>(large_src, large_dst);
    _test_mem_copy_shifts<3>(large_src, large_dst);
    _test_mem_copy_shifts<4>(large_src, large_dst);
    _test_mem_copy_shifts<8>(large_src, large_dst);
    _test_mem_copy_shifts<16>(large_src, large_dst);
    _test_mem_copy_shifts<24>(large_src, large_dst);
    _test_mem_copy_shifts<32>(large_src, large_dst);
    _test_mem_copy_shifts<64>(large_src, large_dst);
    _test_mem_copy_shifts<128>(large_src, large_dst);
    _test_mem_copy_shifts<129>(large_src, large_dst);

    for (ssize i = 0; i < size_of(large_src); i += 1) {
        large_src[i] = u8(i ^ (i >> 8));
    }
    for (ssize offset = 0; offset < 16; offset += 1) {
        ssize size = 2 * stream_min - offset;
        mem_copy(large_dst + offset, large_src, size);
        cx_assert_hard(mem_equal(large_dst + offset, large_src, size));
        mem_copy(large_dst, large_src + offset, size);
        cx_assert_hard(mem_equal(large_dst, large_src + offset, size));
    }

    // Cross each disjoint-copy threshold with a one-byte overlap, adjacency and a one-byte gap.
    cons ssize sizes[]{4095, 4096, 4097, stream_min - 1, stream_min, stream_min + 1};
    for (ssize size : sizes) {
        ssize start = size < stream_min - 1 ? 5 : 0;
        for (ssize gap = -1; gap <= 1; gap += 1) {
            ssize offset = size + gap;
            ssize extent = start + offset + size;
            ssize starts[]{start, start + offset};
            for (ssize src : starts) {
                ssize dst = src == start ? start + offset : start;
                for (ssize i = 0; i < extent; i += 1) {
                    large_src[i] = u8(i ^ (i >> 8));
                }
                mem_copy_no_over(large_dst, large_src, extent);
                ::memmove(large_src + dst, large_src + src, usize(size));
                mem_copy(large_dst + dst, large_dst + src, size);
                cx_assert_hard(mem_equal(large_dst, large_src, extent));
            }
        }
    }
}

struct TestAllocator
{
    b32    reject_alloc;
    b32    emulate_resize;
    b32    omit_free;
    ssize  free_size;
    ssize  free_count;
};

fn _test_allocator_proc(
    mutaptr    data,
    AllocMode  mode,
    ssize      size,
    ssize      align,
    mutaptr    ptr,
    ssize      old_size,
    SourceLoc  loc
) noexce -> Res<slice<u8>, AllocError> {
    auto& state = *cast(TestAllocator*, data);
    if (mode == AllocMode_QueryFeatures && state.emulate_resize) {
        cx_assert_hard(!size && !align && ptr && !old_size);
        auto& features = *cast(bit_set<AllocMode>*, ptr);
        cx_assert_hard(!features.bits);
        features = bit_set_of(AllocMode_Alloc, AllocMode_AllocNonZeroed, AllocMode_QueryFeatures);
        if (!state.omit_free) {
            insert(features, AllocMode_Free);
        }
        return {{}, none};
    }
    if (mode == AllocMode_Resize || mode == AllocMode_ResizeNonZeroed) {
        if (state.emulate_resize) {
            return {{}, AllocError_ModeNotImplemented};
        }
        if (state.reject_alloc) {
            return {{}, AllocError_Exhausted};
        }
    }
    if ((mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed) && state.reject_alloc) {
        return {{}, AllocError_Exhausted};
    }
    if (mode == AllocMode_Free) {
        state.free_count += 1;
        state.free_size = old_size;
    }
    Allocator heap = heap_allocator();
    auto [bytes, err] = heap.call(heap.data, mode, size, align, ptr, old_size, loc);
    if (!err && mode == AllocMode_AllocNonZeroed) {
        mem_set(bytes.buf, 0xAA, bytes.len);
    }
    if (!err && mode == AllocMode_ResizeNonZeroed && size > old_size) {
        mem_set(bytes.buf + old_size, 0xBB, size - old_size);
    }
    return {bytes, err};
}

CX_TEST_DEFINE(base_allocator_features)
{
    auto [heap, heap_err] = mem_query_features(heap_allocator());
    static_assert(is_same<declt(heap), bit_set<AllocMode>>);
    cx_assert_hard(!heap_err && contains(heap, AllocMode_Alloc) && contains(heap, AllocMode_Free));
    cx_assert_hard(contains(heap, AllocMode_Resize) && contains(heap, AllocMode_QueryFeatures));
    cx_assert_hard(contains(heap, AllocMode_AllocNonZeroed));
    cx_assert_hard(contains(heap, AllocMode_ResizeNonZeroed));
    cx_assert_hard(!contains(heap, AllocMode_QueryInfo) && !contains(heap, AllocMode_FreeAll));
    DefaultTempAllocator arena{};
    auto [temp, temp_err] = mem_query_features(default_temp_allocator(arena));
    cx_assert_hard(!temp_err && !arena.arena.block);
    remove(heap, AllocMode_Free);
    insert(heap, AllocMode_FreeAll);
    cx_assert_hard(temp.bits == heap.bits);
    auto [panic, panic_err] = mem_query_features(panic_allocator());
    cx_assert_hard(!panic_err && panic.bits == bit_set_of(AllocMode_QueryFeatures).bits);
    auto [empty, nil_err] = mem_query_features(nil_allocator());
    cx_assert_hard(nil_err == AllocError_ModeNotImplemented && !empty.bits);
    auto [missing, err] = mem_alloc_non_zeroed(nil_allocator(), 1);
    cx_assert_hard(!missing && err == AllocError_Exhausted);
}

CX_TEST_DEFINE(base_allocator_modes)
{
    TestAllocator state{};
    Allocator alc{_test_allocator_proc, &state};
    auto [zero, zero_err] = mem_alloc_bytes_non_zeroed(panic_allocator(), 0);
    cx_assert_hard(!zero_err && !zero.buf && !zero.len);
    auto [p, alloc_err] = mem_resize_non_zeroed(alc, null, 0, 8);
    cx_assert_hard(!alloc_err && byteptr(p)[0] == 0xAA);
    auto [q, resize_err] = mem_resize_bytes_non_zeroed(alc, p, 8, 24);
    cx_assert_hard(!resize_err && q[7] == 0xAA && q[8] == 0xBB && q[23] == 0xBB);

    state.emulate_resize = true;
    state.omit_free = true;
    auto [failed, failed_err] = mem_resize(alc, q.buf, 24, 32);
    cx_assert_hard(!failed && failed_err == AllocError_ModeNotImplemented && !state.free_count);
    state.omit_free = false;
    auto [r, grow_err] = mem_resize(alc, q.buf, 24, 32);
    cx_assert_hard(!grow_err && byteptr(r)[23] == 0xBB && !byteptr(r)[24] && !byteptr(r)[31]);
    auto [s, nonzero_err] = mem_resize_non_zeroed(alc, r, 32, 40);
    cx_assert_hard(!nonzero_err && !byteptr(s)[31] && byteptr(s)[32] == 0xAA);
    auto [released, free_err] = mem_resize_non_zeroed(alc, s, 40, 0);
    cx_assert_hard(!released && !free_err && state.free_count == 3 && state.free_size == 40);

    state.emulate_resize = false;
    auto [a, err] = cx_make_non_zeroed<array<u8>>(3, 10, alc);
    cx_assert_hard(!err && a.len == 3 && a.cap == 10 && a[0] == 0xAA && a.buf[9] == 0xAA);
    cx_assert_hard(!resize_non_zeroed(a, 12) && a[9] == 0xAA && a[11] == 0xBB);
    cx_assert_hard(!resize(a, 2) && !resize(a, 18));
    for (ssize i = 0; i < a.len; i += 1) {
        cx_assert_hard(a[i] == (i < 2 ? 0xAA : 0));
    }
    cx_assert_hard(!cx_delete(a));
    auto [items, items_err] = cx_make_non_zeroed<slice<u8>>(7, 64, alc);
    cx_assert_hard(!items_err && is_aligned(items.buf, 64) && items[6] == 0xAA);
    cx_assert_hard(!cx_delete(items, alc));
    auto [item, item_err] = cx_new_non_zeroed<u8>(alc);
    cx_assert_hard(!item_err && *item == 0xAA && !cx_free(item, alc));
}

CX_TEST_DEFINE(base_heap)
{
    Allocator heap = heap_allocator();
    auto [p, alloc_err] = mem_alloc(heap, 61, 256);
    cx_assert_hard(!alloc_err && is_aligned(p, 256));
    for (ssize i = 0; i < 61; i += 1) {
        cx_assert_hard(!byteptr(p)[i]);
    }
    mem_set(p, 0xCC, 61);

    auto [q, resize_err] = mem_resize(heap, p, 61, 76, PTR_ALIGN);
    cx_assert_hard(!resize_err && is_aligned(q, PTR_ALIGN));
    for (ssize i = 0; i < 76; i += 1) {
        cx_assert_hard(byteptr(q)[i] == (i < 61 ? 0xCC : 0));
    }
    auto [r, shrink_err] = mem_resize_non_zeroed(heap, q, 76, 48, PTR_ALIGN);
    cx_assert_hard(!shrink_err && is_aligned(r, PTR_ALIGN));

    auto [rejected, huge_err] = mem_resize(heap, r, 48, MAX_SSIZE, PTR_ALIGN);
    cx_assert_hard(!rejected && huge_err == AllocError_Exhausted);
    for (ssize i = 0; i < 48; i += 1) {
        cx_assert_hard(byteptr(r)[i] == 0xCC, "failed resize changed storage");
    }
    cx_assert_hard(!mem_free_size(heap, r, 48));

    TestAllocator state{};
    state.emulate_resize = true;
    Allocator emulate{_test_allocator_proc, &state};
    auto [original, original_err] = mem_alloc(emulate, 40);
    cx_assert_hard(!original_err);
    mem_set(original, 0xEE, 40);
    auto [clipped, clipped_err] = mem_resize_bytes(emulate, original, 40, 20, 64);
    cx_assert_hard(!clipped_err && clipped.len == 20 && is_aligned(clipped.buf, 64));
    cx_assert_hard(clipped[19] == 0xEE && state.free_count == 1 && state.free_size == 40);
    cx_assert_hard(!mem_free_bytes(emulate, clipped) && state.free_size == 20);
}

CX_TEST_DEFINE(base_temporary)
{
    TestAllocator state{};
    Allocator backing{_test_allocator_proc, &state};
    DefaultTempAllocator arena{};
    cx_assert_hard(!default_temp_allocator_init(arena, 4096, backing));
    Allocator alc = default_temp_allocator(arena);
    auto outer = default_temp_allocator_temp_begin(arena);
    auto [p, first_err] = mem_alloc_bytes(alc, 13, 64);
    cx_assert_hard(!first_err && is_aligned(p.buf, 64));
    mem_set(p.buf, 7, p.len);
    auto inner = default_temp_allocator_temp_begin(arena);

    auto [q, more_err] = mem_alloc_bytes(alc, 5000, 512);
    cx_assert_hard(!more_err && is_aligned(q.buf, 512));
    mem_set(q.buf, 8, q.len);
    cx_assert_hard(!default_temp_allocator_temp_end(inner) && state.free_count == 1);
    cx_assert_hard(p[0] == 7 && p[12] == 7);
    cx_assert_hard(mem_free_size(alc, p.buf, p.len) == AllocError_ModeNotImplemented);
    cx_assert_hard(!default_temp_allocator_temp_end(outer));
    auto [reused, reused_err] = mem_alloc_bytes(alc, 13, 64);
    cx_assert_hard(!reused_err && reused.buf == p.buf && reused[0] == 0 && reused[12] == 0);
    auto [grown, grown_err] = mem_resize_bytes(alc, reused.buf, reused.len, 41, 64);
    cx_assert_hard(!grown_err && grown.buf == reused.buf && grown[40] == 0);
    cx_assert_hard(!mem_free_all(alc));
    cx_assert_hard(!default_temp_allocator_destroy(arena) && state.free_count == 2);
}

CX_TEST_DEFINE(base_collections)
{
    auto [ptr, ptr_err] = cx_new<Defaults>();
    cx_assert_hard(!ptr_err && ptr->value == 0, "storage was value-initialized");
    cx_assert_hard(!cx_free(ptr));

    array_static<s32, 4> a{{1, 2, 3, 4}};
    cx_assert_hard(copy(slice_of(a, 1, 4), slice_of(a, 0, 3)) == 3);
    cx_assert_hard(a[0] == 1 && a[1] == 1 && a[2] == 2 && a[3] == 3);
    array_inline<s32, 4> fixed{};
    cx_assert_hard(append(fixed, slice_of(a, 1, 4)) == 3);
    cx_assert_hard(append(fixed, slice_of(a, 0, 2)) == 1 && !append(fixed, 7));
    cx_assert_hard(inject_at(fixed, 2, 9));
    cx_assert_hard(pop_front(fixed) == 1 && fixed[1] == 9);
    clear(fixed);
    cx_assert_hard(resize(fixed, 8) && fixed.len == 4 && fixed[1] == 0);
    array_inline<s32, 0> empty{};
    cx_assert_hard(append(empty, 1) == 0 && resize(empty, 10) && !get<1>(pop_safe(empty)));

    TestAllocator state{};
    Allocator alc{_test_allocator_proc, &state};
    auto [d, make_err] = cx_make<array<s32>>(0, 3, alc);
    cx_assert_hard(!make_err && d.len == 0 && d.cap == 3);
    cx_assert_hard(get<0>(append(d, 99)) == 1);
    state.reject_alloc = true;
    auto [count, append_err] = append(d, slice_of(a));
    cx_assert_hard(count == 2 && append_err == AllocError_Exhausted);
    cx_assert_hard(d.cap == 3 && d.len == 3 && d[0] == 99);
    cx_assert_hard(resize(d, 4) == AllocError_Exhausted && d.len == 3 && d[0] == 99);
    state.reject_alloc = false;
    auto [copied, copy_err] = append(d, slice_of(d, 0, 2));
    cx_assert_hard(!copy_err && copied == 2 && d[3] == 99 && d[4] == 1);
    cx_assert_hard(!get<0>(shrink(d, 2)) && d.len == 5);
    cx_assert_hard(get<0>(shrink(d)) && d.cap == 5 && d.len == 5);
    cx_assert_hard(!cx_delete(d) && state.free_size == 5 * size_of(s32));

    auto [s, slice_err] = cx_make<slice<s32>>(7, 64, alc);
    cx_assert_hard(!slice_err && is_aligned(s.buf, 64) && s[6] == 0);
    cx_assert_hard(!cx_delete(s, alc) && state.free_size == 7 * size_of(s32));
}

CX_TEST_DEFINE(base_strings)
{
    char text[]{'a', '\0', 'b', '\0'};
    auto s = string_from_ptr(text, 3);
    cx_assert_hard(len(s) == 3 && len(cstring{text}) == 1);
    cx_assert_hard(slice_of(s, 1, 3).buf[1] == 'b' && s != as_string(cstring{text}));
    cx_assert_hard((cstring{} < cstring{""}) && (cstring{"hello"} == cstring{"hello"}));
    u16 a[]{0x0100, 0xD83D, 0xDE3A, 0};
    u16 b[]{0x0001, 0xD83D, 0xDE3A, 0};
    cx_assert_hard(as_string(cstring16{a}) > as_string(cstring16{b}));
    u16 out[3];
    cx_assert_hard(copy(slice_from(out, 3), as_string(cstring16{a})) == 3 && out[2] == 0xDE3A);
}

#if CX_SYSTEM_WIN
fn WINAPI _test_base_thread(mutaptr parent) noexce -> DWORD
#else
fn _test_base_thread(mutaptr parent) noexce -> mutaptr
#endif
{
    cx_assert_hard(current_context().user_index == 0);
    cx_assert_hard(assert_failure_proc == nullptr);
    assert_failure_proc = _test_reporter;
    cx_assert_hard(*test_base_peer_assert_failure_proc() == _test_reporter);
    cx_assert_hard(current_temp_allocator().data != parent);
    cx_assert_hard(&current_context() == test_base_peer_context());
    current_context().user_index = 91;
    auto [bytes, err] = mem_alloc_bytes(current_temp_allocator(), 8);
    cx_assert_hard(!err && bytes[0] == 0);
    cx_assert_hard(!destroy_global_temporary_allocator());
#if CX_SYSTEM_WIN
    return 0;
#else
    return null;
#endif
}

CX_TEST_DEFINE(base_context)
{
    current_context().user_index = 27;
    cx_assert_hard(test_base_peer_context() == &current_context());
    mutaptr parent_temp = current_temp_allocator().data;
#if CX_SYSTEM_WIN
    HANDLE thread = ::CreateThread(nullptr, 0, _test_base_thread, parent_temp, 0, nullptr);
    cx_assert_hard(thread && ::WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    cx_assert_hard(::CloseHandle(thread));
#else
    pthread_t thread;
    cx_assert_hard(::pthread_create(&thread, nullptr, _test_base_thread, parent_temp) == 0);
    cx_assert_hard(::pthread_join(thread, nullptr) == 0);
#endif
    cx_assert_hard(current_context().user_index == 27);
    cx_assert_hard(assert_failure_proc == nullptr);
}

}  // namespace cx

int main()
{
    CX_TEST_CASE(base_assertions);
    CX_TEST_CASE(base_foundation);
    CX_TEST_CASE(base_bit_set);
    CX_TEST_CASE(base_memory);
    CX_TEST_CASE(base_mem_copy);
    CX_TEST_CASE(base_heap);
    CX_TEST_CASE(base_allocator_features);
    CX_TEST_CASE(base_allocator_modes);
    CX_TEST_CASE(base_temporary);
    CX_TEST_CASE(base_collections);
    CX_TEST_CASE(base_strings);
    CX_TEST_CASE(base_context);
}
