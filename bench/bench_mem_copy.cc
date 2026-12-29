#include <errno.h>
#include <stdio.h>

#include "libcx/base/allocator.hh"
#include "libcx/base/memory.hh"
#include "libcx/bench/bench.hh"

using namespace cx;

cons ssize MIB = 1024 * 1024;
cons ssize HOT_SIZE = 8 * 1024;
cons ssize STREAM_SIZE = 32 * MIB;
cons ssize ROTATIONS = 2;
cons ssize RANDOM_ROTATIONS = 10;
cons ssize MIXED_COUNT = 16 * 1024;
cons ssize MIXED_SIZES[]{3, 8, 24, 64, 96, 129, 160, 256};

align_as(128) glob u8 input[STREAM_SIZE];
align_as(128) glob u8 output[STREAM_SIZE];

enum CopyMethod : u8
{
    CopyMethod_Libcx,
    CopyMethod_Memmove,
};

struct CopyReport
{
    FILE*  csv;
    u32    cooldown_ms;
    ssize  rotations;
    bool   overlap_only = false;
};

struct CopyWorkload
{
    byteptr  dst;
    byteptr  src;
    ssize    size;
    ssize    stride;
    ssize    span;
};

struct CopyOp
{
    ssize  dst;
    ssize  src;
    ssize  count;  // Bytes for mixed copies, elements for array shifts.
};

struct MixedCopyWorkload
{
    byteptr    dst;
    u8 const*  src;
    ssize      count;
    CopyOp     ops[MIXED_COUNT];
    u64        bytes[MIXED_COUNT + 1];
};

template<CopyMethod method>
cx_inline fn copy_bytes(byteptr dst, u8 const* src, ssize size) noexce -> void
{
    if constexpr (method == CopyMethod_Libcx) {
        mem_copy(mutaptr(dst), readptr(src), size);
    } else {
        ::memmove(dst, src, usize(size));
    }
}

template<CopyMethod method, ssize fixed_size>
cx_noinline fn copy_batch(mutaptr data, ssize calls) noexce -> u64
{
    auto const& work = *cast(CopyWorkload const*, data);
    ssize size = fixed_size != 0 ? fixed_size : work.size;
    ssize offset = 0;
    for (ssize i = 0; i < calls; ++i) {
        auto dst = work.dst + offset;
        copy_bytes<method>(dst, work.src + offset, size);
        cx_bench_dont_optimize(dst);
        offset += work.stride;
        if (offset >= work.span) {
            offset = 0;
        }
    }
    return u64(calls) * u64(size);
}

template<CopyMethod method, ssize step = 0>
cx_noinline fn copy_mixed_batch(mutaptr data, ssize calls) noexce -> u64
{
    auto const& work = *cast(MixedCopyWorkload const*, data);
    ssize count = work.count;
    cx_assert(is_power_of_two(count));
    for (ssize i = 0; i < calls; ++i) {
        auto const& op = work.ops[i & (count - 1)];
        auto dst = work.dst + op.dst;
        if constexpr (step != 0) {
            // As in inject_at / ordered_remove, the displacement is known at the call site.
            cons ssize width = step > 0 ? step : -step;
            copy_bytes<method>(dst, dst - step, op.count * width);
        } else {
            copy_bytes<method>(dst, work.src + op.src, op.count);
        }
        cx_bench_dont_optimize(dst);
    }
    return u64(calls / count) * work.bytes[count] + work.bytes[calls % count];
}

cx_intern fn fill_input(byteptr buf, ssize size) noexce -> void
{
    for (ssize i = 0; i < size; ++i) {
        buf[i] = u8(i ^ (i >> 8));
    }
}

cx_intern fn reset_overlap(mutaptr data, ssize calls) noexce -> void
{
    auto const& work = *cast(CopyWorkload const*, data);
    auto start = uptr(work.dst) < uptr(work.src) ? work.dst : work.src;
    fill_input(start, min2(calls, work.span / work.stride) * work.stride);
}

template<ssize count>
cx_intern fn report_copy(
    CopyReport           report,
    char const*          label,
    BenchVariant const (&variants)[count],
    mutaptr              data,
    BenchSetupProc       setup,
    bool                 throughput
) noexce -> void {
    BenchSample storage[bench_sample_count(count, RANDOM_ROTATIONS)];
    BenchOptions opts{.rotations = report.rotations, .cooldown_ms = report.cooldown_ms};
    auto samples = bench_run(slice_from(variants, count), data,
                             slice_from(storage, count_of(storage)), opts, setup);
    slice<BenchSample const> measured{samples.buf, samples.len};

    ::printf("%-36s", label);
    for (ssize i = 0; i < count; ++i) {
        auto stats = bench_stats(measured, i);
        if (throughput) {
            ::printf("  %s=%.2f", variants[i].name, stats.bytes_per_ns);
        } else {
            ::printf("  %s=%.2f [%.2f..%.2f]", variants[i].name, stats.ns_per_call,
                     stats.min_ns_per_call, stats.max_ns_per_call);
        }
    }
    ::putchar('\n');

    for (auto sample : samples) {
        ::fprintf(report.csv, "%s,%s,%lld,%lld,%lld,%llu,%llu\n", label,
                  variants[sample.variant].name, cast(long long, sample.round),
                  cast(long long, sample.position), cast(long long, sample.calls),
                  cast(unsigned long long, sample.bytes),
                  cast(unsigned long long, sample.elapsed_ns));
    }
}

template<ssize fixed_size = 0>
cx_intern fn bench_case(
    CopyReport   report,
    char const*  mode,
    byteptr      dst,
    byteptr      src,
    ssize        size,
    ssize        working_set,
    bool         overlap      =  false,
    bool         throughput   =  false
) noexce -> void {
    cons BenchVariant variants[]{
        {"mem_copy", copy_batch<CopyMethod_Libcx, fixed_size>},
        {"memmove", copy_batch<CopyMethod_Memmove, fixed_size>},
    };
    ssize stride = align_up(size + 128, ssize(128));
    CopyWorkload work{dst, src, size, stride, max2(stride, working_set / stride * stride)};
    if (throughput && !overlap) {
        for (auto method : variants) {
            method.run(&work, 1);
            cx_assert_hard(mem_equal(dst, src, size), "large copy did not match the source");
        }
    }
    char label[96];
    ::snprintf(label, sizeof(label), "%s_%lldB", mode, cast(long long, size));
    report_copy(report, label, variants, &work, overlap ? reset_overlap : nullptr, throughput);
}

template<ssize size>
cx_intern fn bench_constant(CopyReport report) noexce -> void
{
    bench_case<size>(report, "constant_hot_aligned", output, input, size, HOT_SIZE);
    bench_case<size>(report, "constant_hot_unaligned", output + 5, input + 3, size, HOT_SIZE);
}

cx_intern fn reset_mixed_overlap(mutaptr data, ssize) noexce -> void
{
    auto const& work = *cast(MixedCopyWorkload const*, data);
    fill_input(work.dst, HOT_SIZE);
}

template<ssize n>
cx_intern fn report_trace(
    CopyReport          report,
    char const*         label,
    MixedCopyWorkload&  work,
    BenchVariant const (&variants)[n],
    ssize               width
) noexce -> void {
    bool overlap = work.dst == work.src;
    u8 expected[HOT_SIZE];
    fill_input(expected, HOT_SIZE);
    auto src = overlap ? expected : work.src;
    for (ssize i = 0; i < work.count; ++i) {
        auto op = work.ops[i];
        ssize size = op.count * width;
        ::memmove(expected + op.dst, src + op.src, usize(size));
        work.bytes[i + 1] = work.bytes[i] + u64(size);
    }
    for (auto method : variants) {
        fill_input(work.dst, HOT_SIZE);
        method.run(&work, work.count);
        cx_assert_hard(mem_equal(work.dst, expected, HOT_SIZE), "mixed copy did not match memmove");
    }
    report_copy(report, label, variants, &work, overlap ? reset_mixed_overlap : nullptr, false);
}

template<ssize step = 0>
cx_intern
fn report_mixed(CopyReport report, char const* label, MixedCopyWorkload& work) noexce -> void
{
    cons BenchVariant variants[]{
        {"mem_copy", copy_mixed_batch<CopyMethod_Libcx, step>},
        {"memmove", copy_mixed_batch<CopyMethod_Memmove, step>},
    };
    cons ssize width = step == 0 ? 1 : step > 0 ? step : -step;
    report_trace(report, label, work, variants, width);
}

template<ssize step>
cx_intern fn bench_shift(CopyReport report, MixedCopyWorkload& work, u32 seed) noexce -> void
{
    cons ssize width = step > 0 ? step : -step;
    // Vary the array base as well as the index. Records can be word-aligned without
    // being vector-aligned. Each pair of directions uses the very same suffixes.
    cons ssize align = min2(width, ssize(8));
    cons ssize starts[]{2, 33};
    for (ssize first : starts) {
        ssize last = first == 2 ? 32 : 96;
        ssize slots = (HOT_SIZE - (last + 1) * width) / align + 1;
        u32 state = seed;
        for (auto& op : work.ops) {
            state = 1664525u * state + 1013904223u;
            ssize count = first + (state >> 16) % (last - first + 1);
            ssize pos = (state & 0xFFFF) % slots * align;
            op = step > 0 ? CopyOp{pos + width, pos, count} : CopyOp{pos, pos + width, count};
        }
        char label[96];
        auto action = step > 0 ? "inject_at" : "ordered_remove";
        ::snprintf(label, sizeof(label), "%s_%d-%d_elements_%dB_seed%u",
                   action, int(first), int(last), int(width), seed);
        report_mixed<step>(report, label, work);

        // Keep the same addresses, element stride and kernel. Only the suffix length changes.
        if (report.overlap_only && first <= 192 / width && 192 / width <= last) {
            for (auto& op : work.ops) {
                op.count = 192 / width;
            }
            ::snprintf(label, sizeof(label), "overlap_fixed_192_%s_%dB_seed%u",
                       step > 0 ? "insert" : "remove", int(width), seed);
            report_mixed<step>(report, label, work);
        }
    }
}

cx_intern fn bench_shifts(CopyReport report) noexce -> void
{
    sloc MixedCopyWorkload work{};
    work.dst = output;
    work.src = output;
    work.count = MIXED_COUNT;
    ::puts("Mean ns/shift [minimum..maximum batch mean]; sizes are bytes per element");
    for (u32 seed = 41; seed <= 43; ++seed) {
        bench_shift<1>(report, work, seed);
        bench_shift<-1>(report, work, seed);
        bench_shift<2>(report, work, seed);
        bench_shift<-2>(report, work, seed);
        bench_shift<4>(report, work, seed);
        bench_shift<-4>(report, work, seed);
        bench_shift<8>(report, work, seed);
        bench_shift<-8>(report, work, seed);
        bench_shift<16>(report, work, seed);
        bench_shift<-16>(report, work, seed);
        bench_shift<24>(report, work, seed);
        bench_shift<-24>(report, work, seed);
        bench_shift<32>(report, work, seed);
        bench_shift<-32>(report, work, seed);
        bench_shift<64>(report, work, seed);
        bench_shift<-64>(report, work, seed);
    }
}

cx_intern fn make_overlap_trace(MixedCopyWorkload& work, u32 seed) noexce -> void
{
    work.src = work.dst;
    work.count = MIXED_COUNT;
    for (ssize i = 0; i < MIXED_COUNT; ++i) {
        seed = 1664525u * seed + 1013904223u;
        ssize size = (2 + (seed >> 16) % 31) * size_of(u64);
        ssize pos = (i % (HOT_SIZE / 512)) * 512 + 256 - size;
        ssize next = pos + size_of(u64);
        work.ops[i] = (seed & 0x8000) ? CopyOp{next, pos, size} : CopyOp{pos, next, size};
    }
}

// Replay the same multiset of (dst, src, count) triples in three different orders.
cx_intern fn bench_overlap(CopyReport report) noexce -> void
{
    sloc MixedCopyWorkload work{};
    sloc CopyOp original[MIXED_COUNT];
    work.dst = output;
    ::puts("Mean ns/copy [minimum..maximum batch mean]; overlap controls");
    for (u32 seed = 41; seed <= 43; ++seed) {
        char label[64];
        make_overlap_trace(work, seed);
        mem_copy_no_over(original, work.ops, MIXED_COUNT);
        ::snprintf(label, sizeof(label), "overlap_original_order_seed%u", seed);
        report_mixed(report, label, work);

        // Sort by size, but place each copy back in a slot with its original direction.
        // This keeps the slot and direction at every trace position unchanged.
        cons ssize slots = HOT_SIZE / 512;
        ssize next[slots][2]{};
        for (ssize size = 16; size <= 256; size += size_of(u64)) {
            for (auto op : original) {
                if (op.count == size) {
                    ssize slot = op.dst / 512;
                    bool right = op.dst > op.src;
                    auto& i = next[slot][right];
                    while ((original[slot + i].dst > original[slot + i].src) != right) {
                        i += slots;
                    }
                    work.ops[slot + i] = op;
                    i += slots;
                }
            }
        }
        ::snprintf(label, sizeof(label), "overlap_grouped_by_slot_and_direction_seed%u", seed);
        report_mixed(report, label, work);

        ssize i = 0;
        for (ssize size = 16; size <= 256; size += size_of(u64)) {
            for (auto op : original) {
                if (op.count == size) {
                    work.ops[i++] = op;
                }
            }
        }
        ::snprintf(label, sizeof(label), "overlap_sorted_by_size_seed%u", seed);
        report_mixed(report, label, work);

        for (ssize j = 0; j < MIXED_COUNT; ++j) {
            ssize pos = j % slots * 512 + 256 - 192;
            ssize hi = pos + size_of(u64);
            bool right = original[j].dst > original[j].src;
            work.ops[j] = right ? CopyOp{hi, pos, 192} : CopyOp{pos, hi, 192};
        }
        ::snprintf(label, sizeof(label), "overlap_only_192_bytes_seed%u", seed);
        report_mixed(report, label, work);
    }

    cons ssize sizes[]{8, 24, 32, 64, 96, 128, 129, 160, 161, 176, 191, 192, 193, 224, 256, 257};
    for (ssize size : sizes) {
        bench_case(report, "overlap_dst_lt", input, input + 1, size, HOT_SIZE, true);
        bench_case(report, "overlap_dst_gt", output + 1, output, size, HOT_SIZE, true);
    }
    bench_shifts(report);
}

cx_intern fn make_random_trace(MixedCopyWorkload& work, u32 seed) noexce -> void
{
    for (ssize i = 0; i < MIXED_COUNT; ++i) {
        seed = 1664525u * seed + 1013904223u;
        ssize size = MIXED_SIZES[(seed >> 24) % count_of(MIXED_SIZES)];
        ssize offset = (i % (HOT_SIZE / 512)) * 512;
        work.ops[i] = {offset + ssize((seed >> 16) & 31), offset + ssize((seed >> 8) & 31),
                       size};
    }
}

cx_intern fn bench_random_controls(CopyReport report, MixedCopyWorkload& work) noexce -> void
{
    // Keep the full descriptor footprint while repeating only the short sequence.
    for (ssize i = 64; i < MIXED_COUNT; ++i) {
        work.ops[i] = work.ops[i % 64];
    }
    report_mixed(report, "mixed_hot_expanded_seed41", work);

    // Group whole operations, preserving every (dst, src, size) triple and the total payload.
    // When grouping just one size range, leave the other operations in their original slots.
    make_random_trace(work, 41);
    sloc CopyOp grouped[MIXED_COUNT];
    ssize next = 0;
    for (ssize size : MIXED_SIZES) {
        for (auto op : work.ops) {
            if (op.count == size) {
                grouped[next++] = op;
            }
        }
    }
    next = 0;
    for (auto& op : work.ops) {
        if (op.count <= 128) {
            op = grouped[next++];
        }
    }
    report_mixed(report, "mixed_group_small_seed41", work);

    // Keep this control to measure the effect of sharing a size class for 129 and 160 B.
    ssize medium = next;
    for (auto& op : work.ops) {
        if (op.count == 129 || op.count == 160) {
            op = grouped[next++];
        }
    }
    report_mixed(report, "mixed_group_small_and_129+160_seed41", work);
    make_random_trace(work, 41);
    next = medium;
    for (auto& op : work.ops) {
        if (op.count == 129 || op.count == 160) {
            op = grouped[next++];
        }
    }
    report_mixed(report, "mixed_group_129+160_seed41", work);

    make_random_trace(work, 41);
    next = medium;
    for (auto& op : work.ops) {
        if (op.count > 128) {
            op = grouped[next++];
        }
    }
    report_mixed(report, "mixed_group_medium_seed41", work);
    mem_copy_no_over(work.ops, grouped, count_of(grouped));
    report_mixed(report, "mixed_group_all_seed41", work);

    // For 129, 160 and 256 B, move aligned offsets by one byte. Change only the source
    // as a control, then only the destination to remove the alignment choice.
    make_random_trace(work, 41);
    for (auto& op : work.ops) {
        if (op.count > 128 && !(op.src & 7)) {
            ++op.src;
        }
    }
    report_mixed(report, "mixed_medium_unaligned_src_seed41", work);
    make_random_trace(work, 41);
    for (auto& op : work.ops) {
        if (op.count > 128 && !(op.dst & 7)) {
            ++op.dst;
        }
    }
    report_mixed(report, "mixed_medium_unaligned_dst_seed41", work);

    for (u32 seed = 42; seed <= 45; ++seed) {
        make_random_trace(work, seed);
        char label[48];
        ::snprintf(label, sizeof(label), "mixed_random_seed%u", seed);
        report_mixed(report, label, work);
    }
}

cx_intern fn bench_mixed(CopyReport report, bool random_only = false) noexce -> void
{
    sloc MixedCopyWorkload work{};
    work.dst = output;
    work.src = input;
    make_random_trace(work, 41);
    // Keep the original short trace as a prefix of the longer random one.
    work.count = 64;
    report_mixed(report, "mixed_hot_seed41", work);
    work.count = MIXED_COUNT;
    report_mixed(report, "mixed_random_seed41", work);
    if (random_only) {
        bench_random_controls(report, work);
        return;
    }

    // Shift an array suffix left or right by one u64, as in ordered removal or insertion.
    make_overlap_trace(work, 41);
    report_mixed(report, "mixed_overlap_seed41", work);

    work.src = input;
    u32 seed = 41;
    for (auto& op : work.ops) {
        seed = 1664525u * seed + 1013904223u;
        op = {ssize(seed & 4095), ssize((seed >> 12) & 4095), 1 + ssize(seed >> 24)};
    }
    report_mixed(report, "mixed_dense_seed41", work);
    for (auto& op : work.ops) {
        op.count = (op.count + 3) / 4;
    }
    report_mixed(report, "mixed_small_seed41", work);

    seed = 41;
    for (ssize i = 0; i < MIXED_COUNT; ++i) {
        seed = 1664525u * seed + 1013904223u;
        ssize size = 1 + (seed >> 20);
        ssize offset = (i % 4) * 1024;
        work.ops[i] = {offset + ssize((seed >> 10) & 1023), offset + ssize(seed & 1023), size};
    }
    report_mixed(report, "mixed_extended_seed41", work);
}

cx_intern fn bench_large(CopyReport report) noexce -> void
{
    cons ssize extent = 512 * MIB + 64 * 1024;
    Allocator alc = heap_allocator();
    auto [src_mem, src_err] = mem_alloc_non_zeroed(alc, extent, 128);
    cx_assert_hard(!src_err, "could not allocate the large copy source");
    auto [dst_mem, dst_err] = mem_alloc_non_zeroed(alc, extent, 128);
    cx_assert_hard(!dst_err, "could not allocate the large copy destination");
    auto src = byteptr(src_mem);
    auto dst = byteptr(dst_mem);

    // Touch both buffers before timing so first writes do not pay for page faults.
    fill_input(src, extent);
    mem_set(dst, 0xAA, extent);

    ::puts("Mean GB/s of payload");
    cons ssize sizes[]{4 * MIB, 16 * MIB, 64 * MIB, 256 * MIB, 512 * MIB};
    for (ssize size : sizes) {
        bench_case(report, "runtime_large_aligned", dst, src, size, extent, false, true);
        bench_case(report, "runtime_large_unaligned", dst + 5, src + 3, size, extent, false, true);
    }

    cons ssize overlap_sizes[]{4 * MIB, 64 * MIB, 512 * MIB};
    for (ssize size : overlap_sizes) {
        CopyWorkload forward{dst, dst + 1, size, size + 1, size + 1};
        CopyWorkload backward{dst + 1, dst, size, size + 1, size + 1};
        ::memcpy(dst, src, usize(size + 1));
        ::memmove(src, src + 1, usize(size));
        copy_batch<CopyMethod_Libcx, 0>(&forward, 1);
        cx_assert_hard(mem_equal(dst, src, size + 1), "forward overlap did not match memmove");
        ::memmove(src + 1, src, usize(size));
        copy_batch<CopyMethod_Libcx, 0>(&backward, 1);
        cx_assert_hard(mem_equal(dst, src, size + 1), "backward overlap did not match memmove");
        bench_case(report, "runtime_large_overlap_dst_lt", src, src + 1, size, extent, true, true);
        bench_case(report, "runtime_large_overlap_dst_gt", dst + 1, dst, size, extent, true, true);
    }

    cx_assert_hard(!mem_free_size(alc, dst_mem, extent), "could not free the copy destination");
    cx_assert_hard(!mem_free_size(alc, src_mem, extent), "could not free the copy source");
}

cx_intern fn bench_small(CopyReport report) noexce -> void
{
    fill_input(input, STREAM_SIZE);
    mem_set(output, 0xAA, STREAM_SIZE);

    ::puts("Mean ns/copy [minimum..maximum batch mean]");
    bench_constant<8>(report);
    bench_constant<24>(report);
    bench_constant<64>(report);
    bench_constant<128>(report);

    cons ssize sizes[]{
        3, 8, 24, 64, 96, 128, 129, 144, 145, 160, 192, 224, 256, 257, 512, 1024, 4096, 65536
    };
    for (ssize size : sizes) {
        bench_case(report, "runtime_hot_aligned", output, input, size, HOT_SIZE);
        bench_case(report, "runtime_hot_unaligned", output + 5, input + 3, size, HOT_SIZE);
    }

    cons ssize streaming_sizes[]{32768, 65536, 1048576};
    for (ssize size : streaming_sizes) {
        bench_case(report, "runtime_stream_aligned", output, input, size, STREAM_SIZE);
        bench_case(report, "runtime_stream_unaligned", output + 5, input + 3, size, STREAM_SIZE);
    }

    bench_mixed(report);

    cons ssize overlap_sizes[]{24, 64, 129, 192, 256, 257, 1024, 4096, 65536};
    for (ssize size : overlap_sizes) {
        bench_case(report, "runtime_overlap_dst_lt", input, input + 1, size, HOT_SIZE, true);
        bench_case(report, "runtime_overlap_dst_gt", output + 1, output, size, HOT_SIZE, true);
    }
}

int main(int argc, char** argv)
{
    enum Suite : u8
    {
        Small,
        Large,
        Random,
        Shifts,
        Overlap,
    };
    Suite suite = Small;
    char const* path = "bench_mem_copy.csv";
    u32 cooldown_ms = 25;
    for (int i = 1; i < argc; ++i) {
        if (suite == Small && ::strcmp(argv[i], "--large") == 0) {
            suite = Large;
        } else if (suite == Small && ::strcmp(argv[i], "--mixed-random") == 0) {
            suite = Random;
        } else if (suite == Small && ::strcmp(argv[i], "--shifts") == 0) {
            suite = Shifts;
        } else if (suite == Small && ::strcmp(argv[i], "--overlap") == 0) {
            suite = Overlap;
        } else if (::strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            path = argv[++i];
        } else if (::strcmp(argv[i], "--cooldown-ms") == 0 && i + 1 < argc) {
            char const* arg = argv[++i];
            char* end;
            errno = 0;
            auto millis = ::strtoull(arg, &end, 10);
            if (*arg < '0' || *arg > '9' || *end != '\0' || errno || millis >= u32(-1)) {
                ::fprintf(stderr, "Invalid cooldown: %s\n", arg);
                return 1;
            }
            cooldown_ms = u32(millis);
        } else {
            ::fprintf(stderr, "Usage: %s [--large | --mixed-random | --shifts | --overlap] "
                              "[--csv PATH] [--cooldown-ms MS]\n", argv[0]);
            return 1;
        }
    }

    FILE* csv = ::fopen(path, "w");
    if (!csv) {
        ::perror(path);
        return 1;
    }
    ::fputs("workload,variant,round,position,calls,bytes,elapsed_ns\n", csv);
    ssize rotations = suite == Random ? RANDOM_ROTATIONS : ROTATIONS;
    CopyReport report{csv, cooldown_ms, rotations, suite == Overlap};
    if (suite == Large) {
        bench_large(report);
    } else if (suite == Overlap) {
        bench_overlap(report);
    } else if (suite == Shifts) {
        bench_shifts(report);
    } else if (suite == Random) {
        fill_input(input, HOT_SIZE);
        bench_mixed(report, true);
    } else {
        bench_small(report);
    }
    bool failed = ::ferror(csv) != 0;
    if (::fclose(csv) != 0 || failed) {
        ::fprintf(stderr, "Could not write CSV: %s\n", path);
        return 1;
    }
    ::printf("Samples: %s\n", path);
}
