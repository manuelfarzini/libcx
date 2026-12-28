#include <stdio.h>

#include "libcx/base/builtin.hh"
#include "libcx/base/map.hh"
#include "libcx/bench/bench.hh"

using namespace cx;

using Table = Map<u64, u64>;

struct Workload
{
    Table  map;
    u64    count;
};

// Each benchmark call visits the entire key set once. Even keys are present, odd keys absent.
template<bool hit>
cx_noinline fn lookup_batch(mutaptr data, ssize calls) noexce -> u64
{
    auto& work = *cast(Workload*, data);
    u64 sum = 0;
    for (ssize i = 0; i < calls; i += 1) {
        cx_bench_dont_optimize(&work.map);
        for (u64 j = 0; j < work.count; j += 1) {
            auto ptr = get(work.map, 2 * j + !hit);
            sum += ptr ? *ptr : 0;
        }
    }
    cx_bench_dont_optimize(sum);
    return 0;
}

cx_noinline fn churn_batch(mutaptr data, ssize calls) noexce -> u64
{
    auto& work = *cast(Workload*, data);
    for (ssize i = 0; i < calls; i += 1) {
        u64 parity = u64(i) & 1;
        for (u64 j = 0; j < work.count; j += 1) {
            auto [key, val] = remove(work.map, 2 * j + parity);
            cx_assert_hard(val);
            cx_assert_hard(!get<1>(insert(work.map, key ^ 1, val)));
        }
    }
    return 0;
}

fn populate(mutaptr data, ssize) noexce -> void
{
    auto& work = *cast(Workload*, data);
    clear(work.map);
    for (u64 j = 0; j < work.count; j += 1) {
        cx_assert_hard(!get<1>(insert(work.map, 2 * j, j + 1)));
    }
}

template<bool grow>
cx_noinline fn fill_batch(mutaptr data, ssize calls) noexce -> u64
{
    auto& work = *cast(Workload*, data);
    for (ssize i = 0; i < calls; i += 1) {
        populate(data, 0);
        cx_bench_dont_optimize(&work.map);
        if constexpr (grow) {
            cx_assert_hard(!cx_delete(work.map));
            work.map = {};
        }
    }
    return 0;
}

fn measure(Workload& work, BenchVariant variant, BenchSetupProc setup = null) noexce -> void
{
    cons BenchOptions opts{5};
    BenchSample samples[bench_sample_count(1, opts.rotations)];
    bench_run({&variant, 1}, &work, {samples, count_of(samples)}, opts, setup);
    auto stats = bench_stats({samples, count_of(samples)}, 0);
    ::printf("%6u keys  %-16s %6.2f ns/", u32(work.count), variant.name,
             stats.ns_per_call / f64(work.count));
    if (variant.run == churn_batch) {
        u64 slots = u64(cap(work.map));
        ::printf("pair  (%u%% of %u slots)\n", u32(work.count * 100 / slots), u32(slots));
    } else {
        ::puts("key");
    }
}

int main()
{
    cons ssize capacities[]{1024, 65536};
    for (ssize capacity : capacities) {
        Workload work{{}, u64(capacity) * 3 / 4};
        measure(work, {"grow + release", fill_batch<true>});
        cx_assert_hard(!reserve(work.map, capacity));
        measure(work, {"clear + fill", fill_batch<false>});
        measure(work, {"hit", lookup_batch<true>}, populate);
        measure(work, {"miss", lookup_batch<false>}, populate);
        // Keep the slot count fixed while varying the live load. One operation is a pair.
        cons u64 loads[]{25, 50, 75};
        for (u64 load : loads) {
            work.count = u64(capacity) * load / 100;
            measure(work, {"remove + insert", churn_batch}, populate);
            cx_assert_hard(cap(work.map) == capacity && len(work.map) == ssize(work.count));
        }
        cx_assert_hard(!cx_delete(work.map));
    }
}
