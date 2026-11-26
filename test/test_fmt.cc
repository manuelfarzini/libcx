#include "runner.hh"

#include "libcx/fmt/fmt.hh"
#include "libcx/io/error.hh"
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
    auto [p, err] = bprintf(out, "%d %d %d %d %d %d", i8(-128), i16(-32768), I32_MIN,
                            i64(I64_MIN), u32(U32_MAX), u64(U64_MAX));
    CX_CHECK(state, !err && equal_text(p, "-128 -32768 -2147483648 -9223372036854775808 "
                                         "4294967295 18446744073709551615"));
#if CX_HAS_INT128
    i128 min128 = i128(u128(1) << 127);
    auto wide = bprintf(out, "%d %d", min128, ~u128(0));
    CX_CHECK(state, !wide.e1 && equal_text(wide.e0, "-170141183460469231731687303715884105728 "
                                                   "340282366920938463463374607431768211455"));
#endif
    auto fields = bprintf(out, "%+08d|%-6.4d|% 4d|%#b|%#o|%#08X|%x|%.0d|%%",
                          -42, 7, 2, 5u, 9u, 0xcafeu, 0xcafeu, 0);
    CX_CHECK(state, !fields.e1 &&
                    equal_text(fields.e0, "-0000042|0007  |   2|0b101|0o11|0X00CAFE|cafe||%"));
    auto booleans = bprintn(out, true, false, 'Z', fmt_rune(0x20ac), i32(0x20ac));
    CX_CHECK(state, !booleans.e1 && equal_text(booleans.e0, "true false Z € 8364\n"));
    auto changed = bprintf(out, "%t %c %c %p", b32(0), 0x1f600, -1, null);
    CX_CHECK(state, !changed.e1 && equal_text(changed.e0, "false 😀 � 0x0"));
    u8 unterminated = 5;
    auto ptr = bprintf(out, "%p %p", &unterminated, mutaptr(&unterminated));
    CX_CHECK(state, !ptr.e1 && len(ptr.e0) % 2 == 1);
    isize half = len(ptr.e0) / 2;
    CX_REQUIRE(state, half >= 3 && ptr.e0[half] == ' ');
    for (isize i = 0; i < half; ++i) {
        CX_CHECK(state, ptr.e0[i] == ptr.e0[half + 1 + i]);
    }
    char expected[32];
    for (u64 power = 1;; power *= 10) {
        for (u64 n : {power - 1, power, power + 1}) {
            ::snprintf(expected, sizeof(expected), "%llu", cast(unsigned long long, n));
            auto digits = bprintf(out, "%d", n);
            CX_CHECK(state, !digits.e1 && equal_text(digits.e0, expected));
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
    auto [s, err] = bprintfn(slice(buf), "%5.2s|%-4s|%s|%s|%s",
                            u"é😀z", u8"界", str8_from(slice(bad8)), c16, c8);
    CX_CHECK(state, !err && equal_text(s, "   é😀|界   |A����B|�X�|ok\n"));
    auto with_nul = bprintf(slice(buf), str8_from("a\0%s"), str16_from(u"b\0c"));
    CX_CHECK(state, !with_nul.e1 && len(with_nul.e0) == 5 &&
                    with_nul.e0[0] == 'a' && with_nul.e0[1] == 0 &&
                    with_nul.e0[2] == 'b' && with_nul.e0[3] == 0 && with_nul.e0[4] == 'c');
    u8 too_short[2];
    auto cut = bprintfn(slice(too_short), "%s", u"€");
    CX_REQUIRE(state, cut.e1 == IoErr_NoSpace && len(cut.e0) == 2);
    CX_CHECK(state, cut.e0[0] == 0xe2 && cut.e0[1] == 0x82);

    u16 chunked[256];
    for (isize i = 0; i < 253; ++i) {
        chunked[i] = 'a';
    }
    chunked[253] = 0xd83d;
    chunked[254] = 0xde00;
    chunked[255] = 'b';
    u8 chunked_out[258];
    auto transcoded = bprintf(slice(chunked_out), "%s", str16_from(slice(chunked)));
    CX_REQUIRE(state, !transcoded.e1 && len(transcoded.e0) == 258);
    CX_CHECK(state, transcoded.e0[252] == 'a' && transcoded.e0[253] == 0xf0 &&
                    transcoded.e0[256] == 0x80 && transcoded.e0[257] == 'b');
#if CX_SYSTEM_WIN
    wchar_t const* wide = L"wide 😀";
    CX_CHECK(state, equal_text(bprintf(slice(buf), "%s", wide).e0, "wide 😀"));
#endif
}

intern fn floats(TestState& state) noexce -> void
{
    u8 out[1400];
    char expected[1400];
    auto fmt = bprintf(slice(out), "%.0f %.0f %.2f %+.1f %#.0f %.0e %.3g %.3g",
                       2.5, 3.5, 1.125, -0.0, 3.0, 99.0, 999.9, 0.0001);
    CX_CHECK(state, !fmt.e1 && equal_text(fmt.e0, "2 4 1.12 -0.0 3. 1e+02 1e+03 0.0001"));
    f64 inf = __builtin_inf();
    f64 nan = __builtin_nan("");
    auto specials = bprintf(slice(out), "%08f %+F %E %g", inf, inf, nan, -inf);
    CX_CHECK(state, !specials.e1 && equal_text(specials.e0, "     inf +INF NAN -inf"));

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
            CX_REQUIRE(state, !actual.e1 && equal_text(actual.e0, expected));
        }
    }
}

struct Position
{
    i32     x;
    i32     y;
    isize*  calls;
};

fn fmt_value(Writer& w, Position const& p) noexce -> Res<isize, ErrorCode>
{
    ++*p.calls;
    return wprintf(w, "(%d,%d)", p.x, p.y);
}

struct Unsupported {};

intern fn format_errors(TestState& state) noexce -> void
{
    u8 bytes[64];
    auto out = slice(bytes);
    CX_CHECK(state, bprintf(out, "%").e1 == FmtErr_InvalidFormat);
    CX_CHECK(state, bprintf(out, "%q", 1).e1 == FmtErr_InvalidFormat);
    CX_CHECK(state, bprintf(out, "%99999999999999999999999d", 1).e1 == FmtErr_InvalidFormat);
    CX_CHECK(state, bprintf(out, "%.1025f", 1.0).e1 == FmtErr_InvalidFormat);
    CX_CHECK(state, bprintf(out, "%d", "not an integer").e1 == FmtErr_ArgumentMismatch);
    CX_CHECK(state, bprintf(out, "%+s", "x").e1 == FmtErr_ArgumentMismatch);
    CX_CHECK(state, bprintf(out, "%d").e1 == FmtErr_ArgumentMismatch);
    auto extra = bprintfn(out, "prefix", 1);
    CX_CHECK(state, extra.e1 == FmtErr_ArgumentMismatch && equal_text(extra.e0, "prefix"));
    CX_CHECK(state, bprint(out, Unsupported{}).e1 == FmtErr_Unsupported);
    u8 small[4];
    auto short_output = bprintfn(slice(small), "[%s]", "abcdef");
    CX_CHECK(state, short_output.e1 == IoErr_NoSpace && equal_text(short_output.e0, "[abc"));
    CX_CHECK(state, bprint({}, 1).e1 == IoErr_NoSpace && !bprint({}).e1);
    auto partial = bprintfn(out, "%20d %s", 12, true);
    CX_CHECK(state, partial.e1 == FmtErr_ArgumentMismatch && len(partial.e0) == 21);
    isize calls = 0;
    auto custom = bprintf(out, "p=%v", Position{1, -2, &calls});
    CX_CHECK(state, !custom.e1 && equal_text(custom.e0, "p=(1,-2)") && calls == 1);
    CX_CHECK(state, bprintf(out, "%2v", Position{1, 2, &calls}).e1 == FmtErr_ArgumentMismatch);
    CX_CHECK(state, calls == 1);
}

struct FmtAllocation
{
    isize   allocations;
    isize   resizes;
    isize   frees;
    isize   extent;
    b32     fail_alloc;
    b32     fail_grow;
    b32     fail_shrink;
    b32     matched;
};

intern fn tracking_allocator(
    mutaptr data, AllocMode mode, isize size, isize align,
    mutaptr ptr, isize old_size, AllocFlag flags
) noexce -> Res<mutaptr, ErrorCode> {
    auto& a = *cast(FmtAllocation*, data);
    if (mode == AllocMode_Alloc) {
        ++a.allocations;
        if (a.fail_alloc) {
            return {null, AllocErr_Exhausted};
        }
        a.extent = size;
    } else if (mode == AllocMode_Resize) {
        ++a.resizes;
        if ((size > old_size && a.fail_grow) || (size < old_size && a.fail_shrink)) {
            return {ptr, AllocErr_Exhausted};
        }
        a.extent = size;
    } else if (mode == AllocMode_Free) {
        ++a.frees;
        a.matched = old_size == a.extent && align == 1;
    }
    auto heap = heap_allocator();
    return heap.call(heap.data, mode, size, align, ptr, old_size, flags);
}

intern fn allocated_output(TestState& state) noexce -> void
{
    FmtAllocation probe{};
    Allocator a{tracking_allocator, &probe};
    probe.fail_alloc = true;
    auto small = aprint(a, "123456789012345");
    CX_CHECK(state, !small.e1 && len(small.e0) == 15 && probe.allocations == 0);
    auto failure = aprintn(a, "123456789012345");
    CX_CHECK(state, failure.e1 == AllocErr_Exhausted && probe.allocations == 1);
    CX_CHECK(state, !aprintn(a, "x").e1 && equal_text(aprintn(a, "x").e0, "x\n"));
    probe.fail_alloc = false;
    isize calls = 0;
    auto [long_s, err] = aprintfn(a, "1234567890123456 %v", Position{3, 4, &calls});
    CX_REQUIRE(state, !err && equal_text(long_s, "1234567890123456 (3,4)\n"));
    CX_CHECK(state, calls == 1 && probe.extent == len(long_s));
    CX_CHECK(state, !free(long_s, a) && probe.frees == 1 && probe.matched);
    probe.fail_grow = true;
    auto grow = aprintf(a, "1234567890123456%d", 1);
    CX_CHECK(state, grow.e1 == AllocErr_Exhausted && len(grow.e0) == 0);
    CX_CHECK(state, probe.frees == 2 && probe.matched);
    probe.fail_grow = false;
    probe.fail_shrink = true;
    auto shrink_result = aprintf(a, "1234567890123456%d", 1);
    CX_CHECK(state, shrink_result.e1 == AllocErr_Exhausted && probe.frees == 3 && probe.matched);
    auto invalid = aprintf(a, "1234567890123456%");
    CX_CHECK(state, invalid.e1 == FmtErr_InvalidFormat && probe.frees == 4 && probe.matched);
    auto plain = aprint("x", 1);
    CX_CHECK(state, !plain.e1 && equal_text(plain.e0, "x 1"));
    CX_CHECK(state, equal_text(aprintn(2).e0, "2\n"));
    CX_CHECK(state, equal_text(aprintf("%s", "ok").e0, "ok"));
    CX_CHECK(state, equal_text(aprintfn("%d", 7).e0, "7\n"));
}

struct TestSink
{
    u8     bytes[4096];
    isize  len;
    isize  calls;
    isize  limit;
    isize  fail_after;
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
    CX_CHECK(state, wprint(w, "A", 10).e0 == 4);
    CX_CHECK(state, wprintn(w, "B").e0 == 2);
    CX_CHECK(state, wprintf(w, "%c", '!').e0 == 1);
    CX_CHECK(state, wprintfn(w, "%s", "C").e0 == 2);
    CX_CHECK(state, equal_text(str8_from(sink.bytes, sink.len), "A 10B\n!C\n"));
    sink.fail_after = sink.len + 2;
    auto partial = wprintf(w, "%s", "long");
    CX_CHECK(state, partial.e0 == 2 && partial.e1 == IoErr_WouldBlock);
    sink.fail_after = 4096;
    sink.limit = 0;
    CX_CHECK(state, wprintf(w, "%d", 1).e1 == IoErr_NoProgress);

    sink = {{}, 0, 0, 4096, 4096};
    u8 user_buffer[32];
    auto buffered_writer = writer(sink_write, &sink, slice(user_buffer));
    auto buffered_result = wprintfn(buffered_writer, "%s %d", "test", 5);
    CX_CHECK(state, !buffered_result.e1 && buffered_result.e0 == 7 && sink.calls == 0);
    CX_CHECK(state, !flush(buffered_writer) && sink.calls == 1);

    sink = {{}, 0, 0, 4096, 4096};
    Io io{fmt_io, &sink};
    File file{{.p = &sink}};
    CX_CHECK(state, !print(io, 1, "a").e1);
    CX_CHECK(state, !printn(io, 2).e1);
    CX_CHECK(state, !printf(io, "%c", 'b').e1);
    CX_CHECK(state, !printfn(io, "%d", 3).e1);
    CX_CHECK(state, !fprint(io, file, 4).e1);
    CX_CHECK(state, !fprintn(io, file, 5).e1);
    CX_CHECK(state, !fprintf(io, file, "%s", "c").e1);
    CX_CHECK(state, !fprintfn(io, file, "%d", 6).e1);
    CX_CHECK(state, sink.calls == 8 &&
                    equal_text(str8_from(sink.bytes, sink.len), "1 a2\nb3\n45\nc6\n"));
    sink.len = sink.calls = 0;
    auto chunked = fprintfn(io, file, "%2049d", 1);
    CX_CHECK(state, !chunked.e1 && chunked.e0 == 2050 && sink.calls == 3);
    sink.len = sink.calls = 0;
    auto bad_pattern = fprintfn(io, file, "%2049d%q", 1);
    CX_CHECK(state, bad_pattern.e1 == FmtErr_InvalidFormat && bad_pattern.e0 == 2048 &&
                    sink.len == 2048 && sink.calls == 2);
    sink.len = sink.calls = 0;
    sink.fail_after = 2;
    auto flush_error = fprintf(io, file, "12345");
    CX_CHECK(state, flush_error.e1 == IoErr_WouldBlock && flush_error.e0 == 2);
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
    auto result = fprintfn(io, file, "%s %.2f", u"é😀", 3.25);
    CX_REQUIRE(state, !result.e1 && result.e0 == 12);
    u8 bytes[24];
    auto [n, read_err] = read_at(io, file, bytes, sizeof(bytes), 0);
    CX_CHECK(state, !read_err && equal_text(str8_from(bytes, n), "é😀 3.25\n"));
}

}  // namespace cx

int main()
{
    cx::TestState state{};
    cx::test_run(state, "primitives", cx::primitives);
    cx::test_run(state, "Unicode output", cx::unicode_output);
    cx::test_run(state, "floating conversion", cx::floats);
    cx::test_run(state, "format requests", cx::format_errors);
    cx::test_run(state, "allocated output", cx::allocated_output);
    cx::test_run(state, "writers and I/O", cx::writers_and_io);
    cx::test_run(state, "native file output", cx::native_file_output);
    return cx::test_result(state);
}
