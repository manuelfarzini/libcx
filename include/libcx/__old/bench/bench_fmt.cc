#include "libcx/fmt/fmt.hh"

#if CX_BENCH_REFERENCES
extern "C" {
isize gb_snprintf(char*, isize, char const*, ...);
int stbsp_snprintf(char*, int, char const*, ...);
}
#endif

namespace cx {

enum Load : u8
{
    Load_Parse,
    Load_Integer,
    Load_Fixed,
    Load_Scientific,
    Load_Long,
};

using BenchProc = proc (*)(u8*, isize, Load, i32, cstring) noexce -> isize;

intern fn clock_ns() noexce -> u64
{
#if CX_SYSTEM_WIN
    LARGE_INTEGER tick;
    LARGE_INTEGER rate;
    QueryPerformanceCounter(&tick);
    QueryPerformanceFrequency(&rate);
    return u64(f64(tick.QuadPart) / f64(rate.QuadPart) * 1e9);
#else
    struct timespec tick;
    ::clock_gettime(CLOCK_MONOTONIC, &tick);
    return u64(tick.tv_sec) * 1000000000 + u64(tick.tv_nsec);
#endif
}

intern fn bench_cx(u8* dst, isize cap, Load load, i32 n, cstring text) noexce -> isize
{
    Slice<u8> buf{dst, cap};
    f64 value = f64((n & 1023) + 1) / 2;
    str8 result;
    switch (load) {
        case Load_Parse:
            result = bprintf(buf, "literal + %% / tail");
            break;
        case Load_Integer:
            result = bprintf(buf, "%d %d", n, n >> 1);
            break;
        case Load_Fixed:
            result = bprintf(buf, "%.3f", value);
            break;
        case Load_Scientific:
            result = bprintf(buf, "%.6e", value);
            break;
        case Load_Long:
            result = bprintf(buf, "[%s] %d %.3f", text, n, value);
            break;
    }
    return len(result);
}

template<auto format, typename Count, isize adjust>
intern fn bench_external(u8* dst, isize cap, Load load, i32 n, cstring text) noexce -> isize
{
    auto buf = cast(char*, dst);
    f64 value = f64((n & 1023) + 1) / 2;
    switch (load) {
        case Load_Parse:
            return format(buf, Count(cap), "literal + %% / tail") - adjust;
        case Load_Integer:
            return format(buf, Count(cap), "%d %d", n, n >> 1) - adjust;
        case Load_Fixed:
            return format(buf, Count(cap), "%.3f", value) - adjust;
        case Load_Scientific:
            return format(buf, Count(cap), "%.6e", value) - adjust;
        case Load_Long:
            return format(buf, Count(cap), "[%s] %d %.3f", text, n, value) - adjust;
    }
    cx_unreachable;
}

struct BenchTarget
{
    cstring    name;
    BenchProc  call;
};

intern fn bench_formats(cstring text) noexce -> u64
{
    BenchTarget targets[]{
        {"libcx", bench_cx},
        {"snprintf", bench_external<::snprintf, usize, 0>},
#if CX_BENCH_REFERENCES
        {"gb", bench_external<gb_snprintf, isize, 1>},
        {"stb", bench_external<stbsp_snprintf, int, 0>},
#endif
    };
    cstring names[]{"parse-only", "two integers", "fixed .3f", "scientific .6e", "1.8 KiB mixed"};
    u8 buf[4096];
    u8 reference[4096];
    u64 checksum = 0;
    for (i32 i = 0; i < 5; ++i) {
        auto load = Load(i);
        i32 iterations = load == Load_Long ? 20000 : 200000;
        for (auto target : targets) {
            i32 differences = 0;
            for (i32 sample = 1; sample <= 128; ++sample) {
                i32 input = sample ^ 0x01234567;
                isize n = target.call(buf, sizeof(buf), load, input, text);
                isize r = bench_external<::snprintf, usize, 0>(
                    reference, sizeof(reference), load, input, text
                );
                differences += (n != r || (n >= 0 && ::memcmp(buf, reference, usize(n)) != 0));
            }
            u64 start = clock_ns();
            for (i32 j = 0; j < iterations; ++j) {
                isize n = target.call(buf, sizeof(buf), load, j ^ 0x01234567, text);
                checksum += u64(n) + buf[0];
            }
            f64 ns = f64(clock_ns() - start) / iterations;
            ::printf("%-15s %-10s %8.1f ns/call  (%d/128 byte mismatches)\n",
                     names[i], target.name, ns, differences);
        }
    }
    return checksum;
}

template<typename T>
using MakeBenchString = proc (*)(readptr, isize) noexce -> T;

template<typename T, MakeBenchString<T> make>
noinln intern fn bench_string_ops(readptr text, cstring label, isize size) noexce -> u64
{
    cons isize iterations = 500000;
    u64 checksum = 0;
    u64 start = clock_ns();
    for (isize i = 0; i < iterations; ++i) {
        auto value = make(text, size - (i & 1));
        checksum += u64(len(value)) + value[i & 3];
    }
    f64 ns = f64(clock_ns() - start) / iterations;
    ::printf("%-15s %8.1f ns/construct+len+index\n", label, ns);
    return checksum;
}

template<typename T>
noinln intern fn bench_iteration(T const& text, cstring label) noexce -> u64
{
    cons isize iterations = 20000;
    u64 checksum = 0;
    u64 units = 0;
    u64 start = clock_ns();
    for (isize i = 0; i < iterations; ++i) {
        for (Rune r : text) {
            checksum += u64(r);
            ++units;
        }
    }
    f64 ns = f64(clock_ns() - start) / f64(units);
    ::printf("%-15s %8.1f ns/rune\n", label, ns);
    return checksum;
}

struct BenchAlloc
{
    isize  allocs;
    isize  resizes;
    isize  frees;
};

intern fn count_alloc(
    mutaptr data, AllocMode mode, isize size, isize align,
    mutaptr ptr, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& count = *cast(BenchAlloc*, data);
    count.allocs += mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed;
    count.resizes += mode == AllocMode_Resize || mode == AllocMode_ResizeNonZeroed;
    count.frees += mode == AllocMode_Free;
    auto a = heap_allocator();
    return a.call(a.data, mode, size, align, ptr, old_size);
}

intern fn bench_allocated(cstring text) noexce -> u64
{
    cstring patterns[]{"%s", "%s", "[%s] %d"};
    cstring inputs[]{"123456789012345", "1234567890123456", text};
    u64 sum = 0;
    for (i32 i = 0; i < 3; ++i) {
        BenchAlloc count{};
        Allocator a{count_alloc, &count};
        isize min_len = isize(::strlen(inputs[i])) + (i == 2 ? 4 : 0);
        u64 start = clock_ns();
        for (i32 j = 0; j < 20000; ++j) {
            auto result = i == 2 ? aprintf(a, patterns[i], inputs[i], j)
                                 : aprintf(a, patterns[i], inputs[i]);
            cx_assert_hard(len(result) >= min_len, "Benchmark short result");
            sum += u64(len(result));
            cx_assert_hard(!free(result, a), "Benchmark release failed");
        }
        f64 ns = f64(clock_ns() - start) / 20000;
        ::printf("allocated %d     %8.1f ns/call  (%ld alloc, %ld resize, %ld free / 20000)\n",
                 i, ns, cast(long, count.allocs), cast(long, count.resizes),
                 cast(long, count.frees));
    }
    return sum;
}

intern fn bench_padding() noexce -> u64
{
    cstring patterns[]{"%4096d", "%65536d"};
    isize widths[]{4096, 65536};
    auto a = heap_allocator();
    u64 sum = 0;
    for (isize i = 0; i < 2; ++i) {
        isize iterations = i == 0 ? 20000 : 200;
        u64 start = clock_ns();
        for (isize value = 0; value < iterations; ++value) {
            auto text = aprintf(a, patterns[i], value);
            cx_assert_hard(len(text) == widths[i], "Benchmark short result");
            sum += u64(len(text));
            cx_assert_hard(!free(text, a), "Benchmark release failed");
        }
        f64 ns = f64(clock_ns() - start) / iterations;
        ::printf("allocated pad %-6ld %8.1f ns/call\n", cast(long, widths[i]), ns);
    }
    return sum;
}

struct GrowthStats
{
    isize  allocs;
    isize  resizes;
    isize  frees;
    isize  cap;
    isize  moved_bytes;
    isize  peak_bytes;
};

intern fn measure_growth(
    mutaptr data, AllocMode mode, isize size, isize align,
    mutaptr ptr, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& stats = *cast(GrowthStats*, data);
    uptr old_addr = uptr(ptr);
    auto heap = heap_allocator();
    auto [result, err] = heap.call(heap.data, mode, size, align, ptr, old_size)
        or_return {result, err};
    if (mode == AllocMode_Free) {
        ++stats.frees;
    } else if (mode != AllocMode_QueryFeatures) {
        b32 resizing = mode == AllocMode_Resize || mode == AllocMode_ResizeNonZeroed;
        stats.allocs += mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed;
        stats.resizes += resizing;
        stats.cap = size;
        isize moved = resizing && old_addr != uptr(result) ? old_size : 0;
        stats.moved_bytes += moved;
        isize peak = size + moved;
        if (peak > stats.peak_bytes) {
            stats.peak_bytes = peak;
        }
    }
    return {result, none};
}

intern fn bench_large_growth() noexce -> u64
{
    auto heap = heap_allocator();
    cons isize size = 1573000;
    auto [data, err] = mem_alloc_non_zeroed(heap, size, align_of(u8));
    cx_assert_hard(!err, "Benchmark input allocation failed");
    ::memset(data, 'a', size);
    auto input = str8_from(data, size);
    cstring patterns[]{"%98304d", "%327680d", "%786432d", "%1573000d", "%s"};
    isize widths[]{98304, 327680, 786432, size, size};
    isize rounds[]{200, 48, 16, 8, 200};
    u64 sum = 0;
    for (isize i = 0; i < 5; ++i) {
        b32 contiguous = i == 4;
        u64 start = clock_ns();
        for (isize j = 0; j < rounds[i]; ++j) {
            auto text = contiguous ? aprintf(heap, patterns[i], input)
                                   : aprintf(heap, patterns[i], j);
            cx_assert_hard(len(text) == widths[i], "Benchmark short result");
            sum += u64(len(text)) + text[0] + text[len(text) - 1];
            cx_assert_hard(!free(text, heap), "Benchmark release failed");
        }
        f64 ns = f64(clock_ns() - start) / f64(rounds[i]);
        GrowthStats stats{};
        Allocator meter{measure_growth, &stats};
        auto sample = contiguous ? aprintf(meter, patterns[i], input)
                                 : aprintf(meter, patterns[i], 7);
        cx_assert_hard(len(sample) == widths[i] && !free(sample, meter), "Benchmark sample failed");
        ::printf("growth %s %-7lld %10.1f ns/call"
                 "  (%lld alloc, %lld resize, %lld free, %lld moved B, %lld slack B,"
                 " %lld peak B)\n",
                 contiguous ? "bulk" : "pad ", cast(long long, widths[i]), ns,
                 cast(long long, stats.allocs), cast(long long, stats.resizes),
                 cast(long long, stats.frees), cast(long long, stats.moved_bytes),
                 cast(long long, stats.cap - widths[i]), cast(long long, stats.peak_bytes));
    }
    cx_assert_hard(!mem_free(heap, data).e1, "Benchmark input release failed");
    return sum;
}

struct BenchSink
{
    isize  calls;
    u64    sum;
};

intern fn count_sink(mutaptr data, readptr src, isize n) noexce -> Res<isize, ErrorCode>
{
    auto& sink = *cast(BenchSink*, data);
    ++sink.calls;
    sink.sum += u64(n) + cast(u8 const*, src)[0];
    return {n, none};
}

intern fn bench_writer() noexce -> u64
{
    cons i32 iterations = 20000;
    u64 sum = 0;
    for (b32 buffered : {false, true}) {
        BenchSink sink{};
        u8 storage[1024];
        auto w = buffered ? writer(count_sink, &sink, slice(storage)) : writer(count_sink, &sink);
        u64 start = clock_ns();
        for (i32 i = 0; i < iterations; ++i) {
            auto result = wprintfn(w, "[%s] %d", "text", i);
            cx_assert_hard(result >= 9, "Benchmark short write");
        }
        cx_assert_hard(!flush(w), "Benchmark flush failed");
        f64 ns = f64(clock_ns() - start) / iterations;
        ::printf("writer %-8s %8.1f ns/call  (%ld callbacks / %d)\n",
                 buffered ? "buffered" : "direct", ns, cast(long, sink.calls), iterations);
        sum += sink.sum;
    }
    return sum;
}

struct BenchFile
{
    Io     native;
    isize  writes;
};

intern fn count_write(
    mutaptr data, IoMode mode, IoHandle handle, IoBuffer buf, isize size, mutaptr extra
) noexce -> Res<i64, ErrorCode> {
    auto& count = *cast(BenchFile*, data);
    count.writes += mode == IoMode_FileWrite;
    return count.native.call(count.native.data, mode, handle, buf, size, extra);
}

intern fn bench_file(cstring text) noexce -> u64
{
    BenchFile count{native_io(), 0};
    Io io{count_write, &count};
#if CX_SYSTEM_WIN
    cstring path = "NUL";
#else
    cstring path = "/dev/null";
#endif
    auto [file, err] = open(io, path, FileMode_Write);
    cx_assert_hard(!err, "Benchmark file open failed");
    u64 sum = 0;
    for (b32 small : {true, false}) {
        count.writes = 0;
        cstring src = small ? "text" : text;
        u64 start = clock_ns();
        for (i32 i = 0; i < 20000; ++i) {
            auto result = fprintfn(io, file, "[%s] %d", src, i);
            cx_assert_hard(result >= (small ? 9 : 1805), "Benchmark short write");
            sum += u64(result);
        }
        f64 ns = f64(clock_ns() - start) / 20000;
        ::printf("native %-8s %8.1f ns/call  (%ld writes / 20000)\n",
                 small ? "short" : "long", ns, cast(long, count.writes));
    }
    cx_assert_hard(!close(io, file), "Benchmark file close failed");
    return sum;
}

}  // namespace cx

int main()
{
    using namespace cx;
    char more[1801];
    u16 wide16[256];
    ::memset(more, 'a', sizeof(more) - 1);
    more[1800] = 0;
    for (isize i = 0; i < 256; ++i) {
        wide16[i] = u16('a' + (i & 7));
    }
    u64 checksum = bench_string_ops<str8, str8_from>(more, "str8 short", 15);
    checksum += bench_string_ops<str8, str8_from>(more, "str8 long", 32);
    checksum += bench_string_ops<str16, str16_from>(wide16, "str16 short", 7);
    checksum += bench_string_ops<str16, str16_from>(wide16, "str16 long", 32);
    checksum += bench_iteration(str8_from(more, 256), "UTF-8 ASCII");
    checksum += bench_iteration(str8_from(u8"ASCII é € 😀 UTF-8"), "UTF-8 mixed");
    checksum += bench_iteration(str16_from(wide16, 256), "UTF-16 BMP");
    checksum += bench_iteration(str16_from(u"ASCII é € 😀 UTF-16"), "UTF-16 mixed");
    checksum += bench_formats(more);
    checksum += bench_allocated(more);
    checksum += bench_padding();
    checksum += bench_large_growth();
    checksum += bench_writer();
    checksum += bench_file(more);
    ::printf("checksum %llu\n", cast(unsigned long long, checksum));
}
