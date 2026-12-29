#include "runner.hh"

#include "libcx/fmt/fmt.hh"
#include "libcx/io/error.hh"
#include "libcx/mem/arena.hh"
#include "libcx/uti/defer.hh"

namespace cx {

intern fn equal_text(str8 const& s, cstring text) noexce -> b32
{
    isize n = len(s);
    if (n != isize(::strlen(text))) {
        return false;
    }
    for (isize i = 0; i < n; ++i) {
        if (s[i] != u8(text[i])) {
            return false;
        }
    }
    return true;
}

intern fn primitives(TestState& state) noexce -> void
{
    u8 bytes[512];
    auto out = slice(bytes);
    auto p = bprintf(out, "%d %d %d %d %d %d", i8(-128), i16(-32768), I32_MIN,
                     i64(I64_MIN), u32(U32_MAX), u64(U64_MAX));
    CX_CHECK(state, equal_text(p, "-128 -32768 -2147483648 -9223372036854775808 "
                                  "4294967295 18446744073709551615"));
#if CX_HAS_INT128
    i128 min128 = i128(u128(1) << 127);
    auto wide = bprintf(out, "%d %d", min128, ~u128(0));
    CX_CHECK(state, equal_text(wide, "-170141183460469231731687303715884105728 "
                                     "340282366920938463463374607431768211455"));
#endif
    auto fields = bprintf(out, "%+08d|%-6.4d|% 4d|%#b|%#o|%#08X|%x|%.0d|%%",
                          -42, 7, 2, 5u, 9u, 0xcafeu, 0xcafeu, 0);
    CX_CHECK(state, equal_text(fields, "-0000042|0007  |   2|0b101|0o11|0X00CAFE|cafe||%"));
    auto booleans = bprintn(out, true, false, 'Z', fmt_rune(0x20ac), i32(0x20ac));
    CX_CHECK(state, equal_text(booleans, "true false Z € 8364\n"));
    auto changed = bprintf(out, "%t %c %c %p", b32(0), 0x1f600, -1, null);
    CX_CHECK(state, equal_text(changed, "false 😀 � 0x0"));
    u8 unterminated = 5;
    auto ptr = bprintf(out, "%p %p", &unterminated, mutaptr(&unterminated));
    CX_CHECK(state, len(ptr) % 2 == 1);
    isize half = len(ptr) / 2;
    CX_REQUIRE(state, half >= 3 && ptr[half] == ' ');
    for (isize i = 0; i < half; ++i) {
        CX_CHECK(state, ptr[i] == ptr[half + 1 + i]);
    }
    char expected[32];
    for (u64 power = 1;; power *= 10) {
        for (u64 n : {power - 1, power, power + 1}) {
            ::snprintf(expected, sizeof(expected), "%llu", cast(unsigned long long, n));
            auto digits = bprintf(out, "%d", n);
            CX_CHECK(state, equal_text(digits, expected));
        }
        if (power > U64_MAX / 10) {
            break;
        }
    }
}

intern fn unicode_output(TestState& state) noexce -> void
{
    u8 buf[128];
    u8 bad8[]{'A', 0x80, 0xed, 0xa0, 0x80, 'B'};
    u16 bad16[]{0xd800, 'X', 0xdc00, 0};
    cstr16 c16 = bad16;
    u8 cbytes[]{'o', 'k', 0};
    cstr8 c8 = cbytes;
    auto s = bprintfn(slice(buf), "%5.2s|%-4s|%s|%s|%s",
                      u"é😀z", u8"界", str8_from(slice(bad8)), c16, c8);
    CX_CHECK(state, equal_text(s, "   é😀|界   |A����B|�X�|ok\n"));
    auto with_nul = bprintf(slice(buf), str8_from("a\0%s"), str16_from(u"b\0c"));
    CX_REQUIRE(state, len(with_nul) == 5);
    CX_CHECK(state, with_nul[0] == 'a' && with_nul[1] == 0 &&
                    with_nul[2] == 'b' && with_nul[3] == 0 && with_nul[4] == 'c');
    u8 too_short[2];
    auto cut = bprintfn(slice(too_short), "%s", u"€");
    CX_REQUIRE(state, len(cut) == 2);
    CX_CHECK(state, cut[0] == 0xe2 && cut[1] == 0x82);

    u16 chunked[256];
    for (isize i = 0; i < 253; ++i) {
        chunked[i] = 'a';
    }
    chunked[253] = 0xd83d;
    chunked[254] = 0xde00;
    chunked[255] = 'b';
    u8 chunked_out[258];
    auto transcoded = bprintf(slice(chunked_out), "%s", str16_from(slice(chunked)));
    CX_REQUIRE(state, len(transcoded) == 258);
    CX_CHECK(state, transcoded[252] == 'a' && transcoded[253] == 0xf0 &&
                    transcoded[256] == 0x80 && transcoded[257] == 'b');
#if CX_SYSTEM_WIN
    wchar_t const* wide = L"wide 😀";
    CX_CHECK(state, equal_text(bprintf(slice(buf), "%s", wide), "wide 😀"));
#endif
}

intern fn floats(TestState& state) noexce -> void
{
    u8 out[1400];
    char expected[1400];
    auto fmt = bprintf(slice(out), "%.0f %.0f %.2f %+.1f %#.0f %.0e %.3g %.3g",
                       2.5, 3.5, 1.125, -0.0, 3.0, 99.0, 999.9, 0.0001);
    CX_CHECK(state, equal_text(fmt, "2 4 1.12 -0.0 3. 1e+02 1e+03 0.0001"));
    f64 inf = __builtin_inf();
    f64 nan = __builtin_nan("");
    auto specials = bprintf(slice(out), "%08f %+F %E %g", inf, inf, nan, -inf);
    CX_CHECK(state, equal_text(specials, "     inf +INF NAN -inf"));

    // Compare binary64 across its exponent range under the default rounding mode.
    u64 rng = 0x123456789abcdef0ull;
    for (isize i = 0; i < 1024; ++i) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        u64 bits = rng;
        if (i < 4) {
            cons u64 edges[]{1, 0x000fffffffffffffull, 0x0010000000000000ull,
                             0x7fefffffffffffffull};
            bits = edges[i];
        }
        bits &= (bits & 0x7ff0000000000000ull) == 0x7ff0000000000000ull
            ? ~0x0010000000000000ull
            : U64_MAX;
        f64 value;
        ::memcpy(&value, &bits, sizeof(value));
        char const* patterns[]{"%.0f", "%.6f", "%.17g", "%.12e", "%#.6g", "%.1024f", "%.1024e"};
        for (cstring pattern : patterns) {
            ::snprintf(expected, sizeof(expected), pattern, value);
            auto actual = bprintf(slice(out), pattern, value);
            CX_REQUIRE(state, equal_text(actual, expected));
        }
    }
}

struct Position
{
    i32     x;
    i32     y;
    isize*  calls;
};

fn fmt_value(Writer& w, Position const& p) noexce -> isize
{
    ++*p.calls;
    return wprintf(w, "(%d,%d)", p.x, p.y);
}

struct SplitOutput {};

fn fmt_value(Writer& w, SplitOutput const&) noexce -> isize
{
    isize n = wprintf(w, "%s", "first");
    return n + wprintf(w, "%s", "second");
}

intern fn buffer_output(TestState& state) noexce -> void
{
    u8 small[4];
    auto short_output = bprintfn(slice(small), "[%s]", "abcdef");
    CX_CHECK(state, equal_text(short_output, "[abc") && short_output.ptr == small);

    u8 large[17];
    auto long_output = bprint(slice(large), "abcdefghijklmnoqrstuv");
    CX_CHECK(state, equal_text(long_output, "abcdefghijklmnoqr"));
    CX_CHECK(state, begin(long_output).next == large);
    CX_CHECK(state, equal_text(bprint({}, 1), "") && equal_text(bprint({}), ""));
    CX_CHECK(state, equal_text(bprintn(slice(small), "full"), "full"));
    CX_CHECK(state, equal_text(bprintn(slice(small)), "\n"));

    u8 bytes[64];
    isize calls = 0;
    auto custom = bprintf(slice(bytes), "p=%v", Position{1, -2, &calls});
    CX_CHECK(state, equal_text(custom, "p=(1,-2)") && calls == 1);
    CX_CHECK(state, equal_text(bprintfn(slice(small), "%v!", SplitOutput{}), "firs"));
}

#if !CX_ASSERT_ENABLED
struct MalformedOutput {};

fn fmt_value(Writer& w, MalformedOutput const&) noexce -> isize
{
    return wprintf(w, "x%");
}

intern fn format_contracts(TestState& state) noexce -> void
{
    u8 bytes[64];
    auto out = slice(bytes);
    CX_CHECK(state, equal_text(bprintf(out, "%"), ""));
    CX_CHECK(state, equal_text(bprintfn(out, "x%q", 1), "x"));
    CX_CHECK(state, equal_text(bprintfn(out, "x%99999999999999999999999d", 1), "x"));
    CX_CHECK(state, equal_text(bprintfn(out, "x%.1025f", 1.0), "x"));
    CX_CHECK(state, equal_text(bprintfn(out, "x%d!", "not an integer"), "x"));
    CX_CHECK(state, equal_text(bprintfn(out, "x%+s", "x"), "x"));
    CX_CHECK(state, equal_text(bprintfn(out, "x%d"), "x"));
    CX_CHECK(state, equal_text(bprintfn(out, "prefix", 1), "prefix"));
    CX_CHECK(state, equal_text(bprintfn(out, "%20d %s", 12, true), "                  12 "));
    CX_CHECK(state, equal_text(bprintfn(out, "xx%9223372036854775807d", 1), "xx"));
    CX_CHECK(state, equal_text(bprintfn(out, str8_from("x%\0!"), 1), "x"));
    isize calls = 0;
    CX_CHECK(state, equal_text(bprintfn(out, "%2v", Position{1, 2, &calls}), "") && calls == 0);
    CX_CHECK(state, equal_text(bprintfn(out, "[%v]", MalformedOutput{}), "[x"));
    auto partial = aprintfn("1234567890123456%q", 1);
    CX_CHECK(state, equal_text(partial, "1234567890123456"));
    CX_CHECK(state, !free(partial, heap_allocator()));
}
#endif

struct FmtAllocation
{
    Allocator  backing;
    isize      allocations;
    isize      resizes;
    isize      shrinks;
    isize      frees;
    isize      extent;
    mutaptr    ptr;
    b32        fail_alloc;
    isize      fail_resize_at;
    ErrorCode  grow_err;
    b32        matched;
    b32        sized_free_only;
    isize      requests[32];
};

intern fn tracking_allocator(
    mutaptr data, AllocMode mode, isize size, isize align,
    mutaptr ptr, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& a = *cast(FmtAllocation*, data);
    if (mode == AllocMode_AllocNonZeroed) {
        ++a.allocations;
        a.matched &= old_size == 0 && ptr == null && align == 1;
        if (a.fail_alloc) {
            return {null, AllocErr_Exhausted};
        }
    } else if (mode == AllocMode_ResizeNonZeroed) {
        if (a.resizes < isize(sizeof(a.requests) / sizeof(a.requests[0]))) {
            a.requests[a.resizes] = size;
        }
        ++a.resizes;
        a.matched &= ptr == a.ptr && old_size == a.extent && align == 1;
        if (!a.matched) {
            return {ptr, Err_InvalidArg};
        }
        if (size < old_size) {
            ++a.shrinks;
            return {ptr, AllocErr_InvalidMode};
        }
        if (a.grow_err && (a.fail_resize_at == 0 || a.resizes == a.fail_resize_at)) {
            return {ptr, a.grow_err};
        }
    } else if (mode == AllocMode_Free) {
        if (a.sized_free_only && old_size == 0 && align == 0) {
            return {null, AllocErr_InvalidMode};
        }
        ++a.frees;
        a.matched &= ptr == a.ptr &&
                     (a.sized_free_only ? old_size == a.extent && align == 0 :
                                          old_size == 0 && align == 0);
        if (!a.matched) {
            return {null, Err_InvalidArg};
        }
    }
    auto [result, err] = a.backing.call(a.backing.data, mode, size, align, ptr, old_size);
    if (!err && (mode == AllocMode_AllocNonZeroed || mode == AllocMode_ResizeNonZeroed)) {
        a.extent = size;
        a.ptr = result;
    }
    return {result, err};
}

intern fn allocated_output(TestState& state) noexce -> void
{
    FmtAllocation probe{};
    probe.backing = heap_allocator();
    probe.matched = true;
    Allocator a{tracking_allocator, &probe};
    probe.fail_alloc = true;
    CX_CHECK(state, equal_text(aprint(a), "") && probe.allocations == 0);
    auto small = aprint(a, "123456789012345");
    CX_CHECK(state, small.ptr == null && len(small) == 0);
    CX_CHECK(state, probe.allocations == 1 && probe.resizes == 0 && probe.frees == 0);
    auto failure = aprintfn(a, "123%s!", "4567890123456789");
    CX_CHECK(state, failure.ptr == null && len(failure) == 0);
    CX_CHECK(state, probe.allocations == 2 && probe.resizes == 0 && probe.frees == 0);

    cons isize size = 4097;
    char text[size + 1];
    ::memset(text, 'a', size);
    text[size] = 0;
    isize calls = 0;
    failure = aprintfn(a, "%s%v", cstring(text), Position{1, 2, &calls});
    CX_CHECK(state, failure.ptr == null && len(failure) == 0 &&
                    probe.allocations == 3 && calls == 0);
    probe.fail_alloc = false;
    auto long_s = aprintfn(a, "1234567890123456 %v", Position{3, 4, &calls});
    CX_CHECK(state, equal_text(long_s, "1234567890123456 (3,4)\n"));
    CX_CHECK(state, calls == 1 && probe.extent == len(long_s) && probe.resizes == 0);
    CX_CHECK(state, !free(long_s, a) && probe.frees == 1 && probe.matched && len(long_s) == 0);

    probe.grow_err = AllocErr_Exhausted;
    auto grow = aprintfn(a, "%s%s%v", cstring(text), cstring(text), Position{1, 2, &calls});
    CX_CHECK(state, equal_text(grow, text) && calls == 1 && probe.extent == len(grow));
    CX_CHECK(state, probe.resizes == 1 && probe.frees == 1);
    CX_CHECK(state, !free(grow, a) && probe.frees == 2 && probe.matched);
    grow = aprintfn(a, "%s%d", cstring(text), 1);
    CX_CHECK(state, equal_text(grow, text) && probe.extent == len(grow));
    CX_CHECK(state, !free(grow, a) && probe.resizes == 2 && probe.frees == 3 && probe.matched);

    probe.grow_err = none;
    auto grown = aprintfn(a, "%s%d", cstring(text), 1);
    char expected[size + 3];
    ::snprintf(expected, sizeof(expected), "%s1\n", text);
    CX_CHECK(state, equal_text(grown, expected) && probe.extent == 2 * size);
    CX_CHECK(state, !free(grown, a) && probe.resizes == 3 && probe.shrinks == 0 &&
                    probe.frees == 4 && probe.matched);

    probe.grow_err = AllocErr_Exhausted;
    probe.fail_resize_at = probe.resizes + 2;
    auto spare = aprintfn(a, "%s!!%s%v", cstring(text), cstring(text), Position{3, 4, &calls});
    CX_REQUIRE(state, len(spare) == 2 * size && probe.extent == 2 * size && calls == 1);
    CX_CHECK(state, spare[size - 1] == 'a' && spare[size] == '!' && spare[size + 1] == '!' &&
                    spare[len(spare) - 1] == 'a' && begin(spare).next == probe.ptr);
    CX_CHECK(state, !free(spare, a) && probe.resizes == 5 && probe.shrinks == 0 &&
                    probe.frees == 5 && probe.matched);

    probe.sized_free_only = true;
    probe.grow_err = none;
    auto sized = aprintfn(a, "%s%d", cstring(text), 1);
    CX_CHECK(state, equal_text(sized, expected) && probe.extent > len(sized));
    CX_CHECK(state, free(sized, a) == AllocErr_InvalidMode && equal_text(sized, expected));
    CX_CHECK(state, !free(sized, a, probe.extent) && probe.frees == 6 && probe.matched);
    auto plain = aprint("x", 1);
    auto plain_n = aprintn(2);
    auto plain_f = aprintf("%s", "ok");
    auto plain_fn = aprintfn("%d", 7);
    CX_CHECK(state, equal_text(plain, "x 1") && equal_text(plain_n, "2\n"));
    CX_CHECK(state, equal_text(plain_f, "ok") && equal_text(plain_fn, "7\n"));
    auto def = default_allocator();
    CX_CHECK(state, !free(plain, def));
    CX_CHECK(state, !free(plain_n, def));
    CX_CHECK(state, !free(plain_f, def));
    CX_CHECK(state, !free(plain_fn, def));
    auto heap = aprintfn("123456789012345%d", 6);
    CX_CHECK(state, equal_text(heap, "1234567890123456\n"));
    CX_CHECK(state, !free(heap, heap_allocator()));
}

intern fn geometric_growth(TestState& state) noexce -> void
{
    FmtAllocation probe{};
    probe.backing = heap_allocator();
    probe.matched = true;
    Allocator a{tracking_allocator, &probe};
    auto result = aprintf(a, "%1573000d", 42);
    defer(CX_CHECK(state, !free(result, a) && probe.frees == 1));
    CX_REQUIRE(state, len(result) == 1573000);
    CX_CHECK(state, result[0] == ' ' && result[4096] == ' ' && result[len(result) - 2] == '4' &&
                    result[len(result) - 1] == '2' && begin(result).next == probe.ptr);
    CX_REQUIRE(state, probe.allocations == 1 && probe.resizes >= 2 && probe.resizes < 32);
    CX_CHECK(state, probe.matched && probe.frees == 0 && probe.shrinks == 0);
    isize cap = 4096;
    b32 conservative = false;
    for (isize i = 0; i < probe.resizes; ++i) {
        conservative = cap >= 512 * 1024;
        CX_CHECK(state, probe.requests[i] == (conservative ? cap + cap / 4 : 2 * cap));
        cap = probe.requests[i];
    }
    CX_CHECK(state, conservative && cap == probe.extent && cap > len(result));

    FmtAllocation bulk_probe{};
    bulk_probe.backing = heap_allocator();
    bulk_probe.matched = true;
    Allocator bulk_allocator{tracking_allocator, &bulk_probe};
    u8 bytes[12288];
    ::memset(bytes, 'x', sizeof(bytes));
    auto bulk = aprintf(bulk_allocator, "%s%s",
                        str8_from(bytes, 4097), str8_from(bytes, sizeof(bytes)));
    defer(CX_CHECK(state, !free(bulk, bulk_allocator) && bulk_probe.frees == 1));
    CX_CHECK(state, len(bulk) == 4097 + isize(sizeof(bytes)) && bulk_probe.extent == len(bulk));
    CX_CHECK(state, bulk_probe.allocations == 1 && bulk_probe.resizes == 1 &&
                    bulk_probe.shrinks == 0 && bulk_probe.matched);
}

intern fn arena_output(TestState& state) noexce -> void
{
    cons isize size = 4097;
    u8 backing[2 * size + 32];
    Arena arena{};
    arena_init(arena, slice(backing));
    defer(arena_deinit(arena));
    auto a = arena_allocator(arena);
    auto small = aprint(a, "small");
    CX_CHECK(state, equal_text(small, "small") && arena.pos == len(small));
    CX_REQUIRE(state, !mem_free_all(a).e1 && arena.pos == 0);
    auto result = aprintfn(a, "arena: %d %s", 42, "no individual free");
    CX_CHECK(state, equal_text(result, "arena: 42 no individual free\n"));
    CX_CHECK(state, arena.pos == len(result));
    CX_CHECK(state, free(result, a) == AllocErr_InvalidMode &&
                    equal_text(result, "arena: 42 no individual free\n"));
    CX_REQUIRE(state, !mem_free_all(a).e1 && arena.pos == 0);

    char text[size + 1];
    ::memset(text, 'z', size);
    text[size] = 0;
    auto grown = aprintfn(a, "%s!", cstring(text));
    CX_REQUIRE(state, arena.pos == 2 * size && len(grown) == size + 2);
    CX_CHECK(state, grown[size - 1] == 'z' && grown[size] == '!' && grown[size + 1] == '\n');
    CX_REQUIRE(state, !mem_free_all(a).e1 && arena.pos == 0);

    FmtAllocation probe{};
    probe.backing = a;
    probe.matched = true;
    Allocator custom{tracking_allocator, &probe};
    auto partial = aprintfn(custom, "%s%s%s", cstring(text), cstring(text), cstring(text));
    CX_REQUIRE(state, len(partial) == 2 * size && probe.extent == 2 * size &&
                      arena.pos == 2 * size);
    CX_CHECK(state, partial[0] == 'z' && partial[len(partial) - 1] == 'z');
    CX_CHECK(state, probe.allocations == 1 && probe.resizes == 2 &&
                    probe.frees == 0 && probe.matched);
    CX_CHECK(state, !mem_free_all(custom).e1 && arena.pos == 0);
    probe.grow_err = AllocErr_InvalidMode;
    auto no_resize = aprintfn(custom, "%s!", cstring(text));
    CX_CHECK(state, equal_text(no_resize, text) && arena.pos == size && probe.frees == 0);
    CX_CHECK(state, !mem_free_all(custom).e1 && arena.pos == 0);
}

struct TestSink
{
    u8     bytes[4096];
    isize  len;
    isize  calls;
    isize  limit;
    isize  fail_after;
    isize  error_call = 0;
};

intern fn sink_write(mutaptr data, readptr bytes, isize n) noexce -> Res<isize, ErrorCode>
{
    auto& sink = *cast(TestSink*, data);
    ++sink.calls;
    if (sink.len >= sink.fail_after) {
        return {0, IoErr_WouldBlock};
    }
    if (n > sink.limit) {
        n = sink.limit;
    }
    if (n > sink.fail_after - sink.len) {
        n = sink.fail_after - sink.len;
    }
    if (n != 0) {
        mem_move(sink.bytes + sink.len, bytes, n);
    }
    sink.len += n;
    if (sink.calls == sink.error_call) {
        return {n, IoErr_WouldBlock};
    }
    return {n, none};
}

intern fn fmt_io(
    mutaptr data, IoMode mode, IoHandle file, IoBuffer buf, isize size, mutaptr extra
) noexce -> Res<i64, ErrorCode> {
    if (mode == IoMode_FileStandard) {
        auto& args = *cast(IoStandardArgs*, extra);
        if (args.stream == FileStandard_Output) {
            args.result = {{.p = data}};
            return {0, none};
        }
    }
    if (mode == IoMode_FileWrite && file.p == data) {
        auto [n, err] = sink_write(data, buf.src, size);
        return {i64(n), err};
    }
    return {0, IoErr_Unsupported};
}

intern fn writers_and_io(TestState& state) noexce -> void
{
    TestSink sink{{}, 0, 0, 3, 4096};
    auto w = writer(sink_write, &sink);
    CX_CHECK(state, wprint(w, "A", 10) == 4);
    CX_CHECK(state, wprintn(w, "B") == 2);
    CX_CHECK(state, wprintf(w, "%c", '!') == 1);
    CX_CHECK(state, wprintfn(w, "%s", "C") == 2);
    CX_CHECK(state, equal_text(str8_from(sink.bytes, sink.len), "A 10B\n!C\n"));
    isize offset = sink.len;
    sink.fail_after = sink.len + 2;
    CX_CHECK(state, wprintfn(w, "%s!", "long") == 2);
    CX_CHECK(state, equal_text(str8_from(sink.bytes + offset, sink.len - offset), "lo"));
    sink.fail_after = 4096;
    sink.limit = 0;
    isize calls = sink.calls;
    CX_CHECK(state, wprintfn(w, "%d", 1) == 0 && sink.calls == calls + 1);

    sink = {{}, 0, 0, 2, 4096, 1};
    CX_CHECK(state, wprintfn(w, "%v!", SplitOutput{}) == 2 && sink.calls == 1);
    CX_CHECK(state, equal_text(str8_from(sink.bytes, sink.len), "fi"));
    CX_CHECK(state, wprint(w, "ok") == 2 && sink.calls == 2);

    sink = {{}, 0, 0, 4096, 4096};
    u8 user_buffer[32];
    auto buffered_writer = writer(sink_write, &sink, slice(user_buffer));
    CX_CHECK(state, wprintfn(buffered_writer, "%s %d", "test", 5) == 7 && sink.calls == 0);
    CX_CHECK(state, !flush(buffered_writer) && sink.calls == 1);
    CX_CHECK(state, equal_text(str8_from(sink.bytes, sink.len), "test 5\n"));
    CX_CHECK(state, wprint(buffered_writer, "previous") == 8);
    sink.error_call = 2;
    sink.limit = 2;
    CX_CHECK(state, wprintfn(buffered_writer, "%40d", 1) == 0 && sink.calls == 2);
    CX_CHECK(state, equal_text(str8_from(buffered(buffered_writer)), "evious"));
    CX_CHECK(state, !flush(buffered_writer));

    sink = {{}, 0, 0, 4096, 4096};
    Io io{fmt_io, &sink};
    File file{{.p = &sink}};
    CX_CHECK(state, print(io, 1, "a") == 3);
    CX_CHECK(state, printn(io, 2) == 2);
    CX_CHECK(state, printf(io, "%c", 'b') == 1);
    CX_CHECK(state, printfn(io, "%d", 3) == 2);
    CX_CHECK(state, fprint(io, file, 4) == 1);
    CX_CHECK(state, fprintn(io, file, 5) == 2);
    CX_CHECK(state, fprintf(io, file, "%s", "c") == 1);
    CX_CHECK(state, fprintfn(io, file, "%d", 6) == 2);
    CX_CHECK(state, sink.calls == 8 &&
                    equal_text(str8_from(sink.bytes, sink.len), "1 a2\nb3\n45\nc6\n"));
    sink.len = sink.calls = 0;
    CX_CHECK(state, fprintfn(io, file, "%2049d", 1) == 2050 && sink.calls == 3);
#if !CX_ASSERT_ENABLED
    sink.len = sink.calls = 0;
    CX_CHECK(state, fprintfn(io, file, "%2049d%q", 1) == 2048 &&
                    sink.len == 2048 && sink.calls == 2);
#endif
    sink.len = sink.calls = 0;
    sink.fail_after = 2;
    CX_CHECK(state, fprintfn(io, file, "12345") == 2 && sink.calls == 2);
    CX_CHECK(state, equal_text(str8_from(sink.bytes, sink.len), "12"));
    sink.len = sink.calls = 0;
    CX_CHECK(state, printfn(io, "%2049d", 1) == 2 && sink.calls == 2);
}

intern fn native_file_output(TestState& state) noexce -> void
{
    auto io = native_io();
#if CX_SYSTEM_WIN
    wchar_t dir[MAX_PATH];
    DWORD count = GetTempPathW(MAX_PATH, dir);
    CX_REQUIRE(state, count > 0 && count < MAX_PATH);
    wchar_t wide[MAX_PATH];
    CX_REQUIRE(state, GetTempFileNameW(dir, L"fmt", 0, wide) != 0);
    defer(DeleteFileW(wide));
    char path[3 * MAX_PATH];
    CX_REQUIRE(state, WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, sizeof(path), null, null));
#else
    char path[] = "/tmp/libcx-fmt-XXXXXX";
    int fd = ::mkstemp(path);
    CX_REQUIRE(state, fd >= 0);
    defer(::unlink(path));
    CX_REQUIRE(state, ::close(fd) == 0);
#endif
    auto [file, err] = create(io, path);
    CX_REQUIRE(state, !err);
    defer(close(io, file));
    CX_REQUIRE(state, fprintfn(io, file, "%s %.2f", u"é😀", 3.25) == 12);
    u8 bytes[24];
    auto [n, read_err] = read_at(io, file, bytes, sizeof(bytes), 0);
    CX_CHECK(state, !read_err && equal_text(str8_from(bytes, n), "é😀 3.25\n"));
}

#if !CX_SYSTEM_WIN
intern fn native_partial(TestState& state) noexce -> void
{
    int fds[2];
    CX_REQUIRE(state, ::pipe(fds) == 0);
    auto io = native_io();
    File input{{.i = fds[0]}};
    File output{{.i = fds[1]}};
    defer(close(io, input));
    defer(close(io, output));
    CX_REQUIRE(state, ::fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    CX_REQUIRE(state, ::fcntl(fds[1], F_SETFL, O_NONBLOCK) == 0);
    isize accepted = fprintfn(io, output, "%4194304s", "");
    CX_REQUIRE(state, accepted > 0 && accepted < 4194304);
    CX_CHECK(state, fprintf(io, output, "%1024s", "") == 0);

    u8 data[1024];
    isize read_count = 0;
    for (;;) {
        auto [n, err] = read(io, input, data, sizeof(data));
        if (err == IoErr_WouldBlock) {
            break;
        }
        CX_REQUIRE(state, !err && n > 0);
        for (isize i = 0; i < n; ++i) {
            CX_REQUIRE(state, data[i] == ' ');
        }
        read_count += isize(n);
    }
    CX_CHECK(state, read_count == accepted);
}
#endif

}  // namespace cx

int main(int argc, char** argv)
{
    if (argc == 2 && ::strcmp(argv[1], "--assert-invalid-format") == 0) {
        u8 bytes[8];
        return cx::len(cx::bprintf(cx::slice(bytes), "%d")) != 0;
    }
    cx::TestState state{};
    cx::test_run(state, "primitives", cx::primitives);
    cx::test_run(state, "Unicode output", cx::unicode_output);
    cx::test_run(state, "floating conversion", cx::floats);
    cx::test_run(state, "buffer output", cx::buffer_output);
#if !CX_ASSERT_ENABLED
    cx::test_run(state, "format contracts without assertions", cx::format_contracts);
#endif
    cx::test_run(state, "allocated output", cx::allocated_output);
    cx::test_run(state, "geometric growth", cx::geometric_growth);
    cx::test_run(state, "arena output", cx::arena_output);
    cx::test_run(state, "writers and I/O", cx::writers_and_io);
    cx::test_run(state, "native file output", cx::native_file_output);
#if !CX_SYSTEM_WIN
    cx::test_run(state, "native partial output", cx::native_partial);
#endif
    return cx::test_result(state);
}
