/** @file libcx/bench/bench.hh **/

#ifndef CX_BENCH_BENCH_HH
#define CX_BENCH_BENCH_HH

#include "libcx/base/prelude.hh"
#include "libcx/base/slice.hh"

namespace cx {
inline namespace bench {

/** Runs `calls` operations and returns the total payload bytes, or zero if not applicable. **/
using BenchProc = proc (*)(mutaptr data, ssize calls) noexce -> u64;
using BenchSetupProc = proc (*)(mutaptr data, ssize calls) noexce -> void;

struct BenchVariant
{
    char const*  name;
    BenchProc    run;
};

struct BenchOptions
{
    ssize  rotations    = 2;  // Each rotation runs every variant in every position.
    u64    target_ns    = 10'000'000;
    ssize  max_calls    = 16'777'216;
    u32    cooldown_ms  = 0;
};

struct BenchSample
{
    ssize  variant;
    ssize  round;
    ssize  position;
    ssize  calls;
    u64    bytes;
    u64    elapsed_ns;
};

struct BenchStats
{
    f64  ns_per_call;
    f64  min_ns_per_call;
    f64  max_ns_per_call;
    f64  bytes_per_ns;
};

fn _bench_ticks() noexce -> u64
{
#if CX_SYSTEM_WIN
    LARGE_INTEGER tick;
    ::QueryPerformanceCounter(&tick);
    return u64(tick.QuadPart);
#else
    timespec tick;
    cx_assert_hard(::clock_gettime(CLOCK_MONOTONIC, &tick) == 0);
    return u64(tick.tv_sec) * 1'000'000'000 + u64(tick.tv_nsec);
#endif
}

fn _bench_cooldown(u32 millis) noexce -> void
{
    if (millis == 0) {
        return;
    }
#if CX_SYSTEM_WIN
    ::Sleep(millis);
#else
    timespec delay{millis / 1000, (millis % 1000) * 1'000'000};
    while (::nanosleep(&delay, &delay) != 0 && errno == EINTR) {
    }
#endif
}

fn _bench_measure(
    BenchProc run, BenchSetupProc setup, mutaptr data, ssize calls, u64 frequency
) noexce -> BenchSample {
    if (setup) {
        setup(data, calls);
    }
    u64 start = _bench_ticks();
    u64 bytes = run(data, calls);
    u64 elapsed = _bench_ticks() - start;
#if CX_SYSTEM_WIN
    cons u64 nanos_per_second = 1'000'000'000;
    elapsed = elapsed / frequency * nanos_per_second +
              elapsed % frequency * nanos_per_second / frequency;
#else
    cx_unused(frequency);
#endif
    return {0, 0, 0, calls, bytes, elapsed};
}

/** Returns the required sample storage for `variants` implementations of one workload. **/
cons fn bench_sample_count(ssize variants, ssize rotations) noexce -> ssize
{
    cx_assert(variants > 0 && rotations > 0 && variants <= MAX_SSIZE / rotations / variants);
    return variants * variants * rotations;
}

/**
    Benchmarks variants of one workload in balanced rounds.
    @req
    - `samples` has room for `bench_sample_count(variants.len, opts.rotations)` samples.
    - Each variant performs the same workload for a given call count. `setup`, when supplied,
      prepares equivalent inputs before each batch and is not timed.
    - `opts.target_ns` and `opts.max_calls` are positive. `opts.cooldown_ms` is less than `u32(-1)`.
    @ret
    - The samples written, in measurement order. Warm-up batches are excluded.
**/
fn bench_run(
    slice<BenchVariant const>  variants,
    mutaptr                    data,
    slice<BenchSample>         samples,
    BenchOptions               opts      =  {},
    BenchSetupProc             setup     =  null
) noexce -> slice<BenchSample> {
    ssize count = bench_sample_count(variants.len, opts.rotations);
    cx_assert(samples.len >= count && opts.target_ns > 0 && opts.max_calls > 0);
    cx_assert(opts.cooldown_ms != u32(-1));

    u64 frequency = 0;
#if CX_SYSTEM_WIN
    LARGE_INTEGER rate;
    cx_assert_hard(::QueryPerformanceFrequency(&rate));
    frequency = u64(rate.QuadPart);
#endif

    // Warm up all variants and grow their shared batch to the target for the slowest variant.
    ssize calls = 1;
    for (;;) {
        u64 longest = 0;
        for (auto variant : variants) {
            auto sample = _bench_measure(variant.run, setup, data, calls, frequency);
            if (sample.elapsed_ns > longest) {
                longest = sample.elapsed_ns;
            }
        }
        if (longest >= opts.target_ns || calls == opts.max_calls) {
            break;
        }
        calls += calls <= opts.max_calls - calls ? calls : opts.max_calls - calls;
    }

    ssize rounds = opts.rotations * variants.len;
    for (ssize round = 0; round < rounds; ++round) {
        _bench_cooldown(opts.cooldown_ms);
        ssize start = round % variants.len;
        bool reverse = (round / variants.len) % 2 != 0;
        for (ssize position = 0; position < variants.len; ++position) {
            ssize offset = reverse ? variants.len - 1 - position : position;
            ssize variant = (start + offset) % variants.len;
            auto sample = _bench_measure(variants[variant].run, setup, data, calls, frequency);
            sample.variant = variant;
            sample.round = round;
            sample.position = position;
            samples.buf[round * variants.len + position] = sample;
        }
    }
    return slice_from(samples.buf, count);
}

/**
    Computes the arithmetic mean per operation, throughput and range of batch means.
    @req
    - `samples` contains measured operations for `variant`, with positive total elapsed time.
**/
fn bench_stats(slice<BenchSample const> samples, ssize variant) noexce -> BenchStats
{
    f64 calls = 0;
    f64 elapsed = 0;
    f64 bytes = 0;
    f64 fastest = 0;
    f64 slowest = 0;
    for (auto sample : samples) {
        if (sample.variant != variant) {
            continue;
        }
        f64 time = f64(sample.elapsed_ns) / f64(sample.calls);
        if (calls == 0 || time < fastest) {
            fastest = time;
        }
        if (time > slowest) {
            slowest = time;
        }
        calls += f64(sample.calls);
        elapsed += f64(sample.elapsed_ns);
        bytes += f64(sample.bytes);
    }
    cx_assert(calls > 0 && elapsed > 0);
    return {elapsed / calls, fastest, slowest, bytes / elapsed};
}

}  // namespace bench
}  // namespace cx

// Makes the value visible to opaque code. Pass the destination pointer for memory-writing kernels.
#ifndef cx_bench_dont_optimize
#    define cx_bench_dont_optimize(value) __asm__ volatile("" : : "g"(value) : "memory")
#endif

#endif  // CX_BENCH_BENCH_HH
