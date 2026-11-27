#include "libcx/arr/growth.hh"
#include "libcx/mem/allocator.hh"

using namespace cx;

struct GrowthStats
{
    isize resizes;
    isize copy_bytes;
    isize peak;
    isize slack;
    u64   checksum;
};

intern fn clock_ns() noexce -> u64
{
#if CX_SYSTEM_WIN
    LARGE_INTEGER now;
    LARGE_INTEGER rate;
    ::QueryPerformanceCounter(&now);
    ::QueryPerformanceFrequency(&rate);
    return u64(f64(now.QuadPart) / f64(rate.QuadPart) * 1e9);
#else
    timespec now;
    ::clock_gettime(CLOCK_MONOTONIC, &now);
    return u64(now.tv_sec) * 1000000000 + u64(now.tv_nsec);
#endif
}

// Exercise the DynamicArray growth calculation and the native heap resize and copy path.
noinln intern fn grow_array(isize count, isize threshold, u64 seed) noexce -> GrowthStats
{
    Allocator a = default_allocator();
    GrowthStats stats{};
    u64* buf = null;
    isize cap = 0;
    isize len = 0;
    cons isize stride = size_of(u64);
    while (len < count) {
        isize next = len + cx_min2(1 + isize((seed + u64(len)) & 255), count - len);
        if (next > cap) {
            isize grown = _array_grown_capacity(cap, cx_max2(next, 16),
                                               ISIZE_MAX / stride, stride, threshold);
            auto old_addr = uptr(buf);
            auto [ptr, err] = mem_resize(a, buf, cap * stride, grown * stride,
                                         align_of(u64), AllocFlag_None);
            cx_assert_hard(!err, "Growth benchmark allocation failed");
            if (cap != 0) {
                ++stats.resizes;
            }
            if (uptr(ptr) != old_addr) {
                stats.copy_bytes += cap * stride;
                stats.peak = cx_max2(stats.peak, (cap + grown) * stride);
            }
            stats.peak = cx_max2(stats.peak, grown * stride);
            buf = cast(u64*, ptr);
            cap = grown;
        }
        for (; len < next; ++len) {
            buf[len] = seed + u64(len);
        }
    }
    stats.checksum = buf[0] + buf[count - 1];
    stats.slack = (cap - count) * stride;
    cx_assert_hard(!mem_free_size(a, buf, cap * stride).e1, "Growth benchmark release failed");
    return stats;
}

int main()
{
    cons isize lengths[]{9728, 41600, 101500, 197000, 795200};
    cons isize thresholds[]{64, 128, 256, 512, 1024};
    u64 checksum = 0;
    puts("Final B   Cutover KiB   Median us    Resizes    Copied B      Peak B      Slack B");
    for (auto count : lengths) {
        for (auto kib : thresholds) {
            isize threshold = kib * 1024;
            auto sample = grow_array(count, threshold, 61);
            isize iterations = cx_max2(12, 16 * 1024 * 1024 / (count * size_of(u64)));
            u64 trials[5];
            for (auto& trial : trials) {
                u64 start = clock_ns();
                for (isize i = 0; i < iterations; ++i) {
                    checksum += grow_array(count, threshold, u64(i)).checksum;
                }
                trial = clock_ns() - start;
            }
            for (isize i = 1; i < 5; ++i) {
                u64 t = trials[i];
                isize j = i;
                for (; j > 0 && trials[j - 1] > t; --j) {
                    trials[j] = trials[j - 1];
                }
                trials[j] = t;
            }
            ::printf("%8lld  %12lld  %10.2f  %9lld  %10lld  %10lld  %11lld\n",
                     cast(long long, count * size_of(u64)), cast(long long, kib),
                     f64(trials[2]) / f64(iterations) / 1000, cast(long long, sample.resizes),
                     cast(long long, sample.copy_bytes), cast(long long, sample.peak),
                     cast(long long, sample.slack));
        }
    }
    ::printf("checksum: %llu\n", cast(unsigned long long, checksum));
}
