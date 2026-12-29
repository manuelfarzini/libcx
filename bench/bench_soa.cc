#include <stdio.h>

#include "libcx/base/builtin.hh"
#include "libcx/bench/bench.hh"

using namespace cx;

template<usize N>
fn measure(
    char const* name, ssize k, ssize n, mutaptr data, BenchVariant const (&variants)[N]
) noexce -> void {
    cons BenchOptions opts{2, 2'000'000};
    BenchSample samples[bench_sample_count(N, opts.rotations)];
    bench_run(slice_from(variants, N), data, slice_from(samples, count_of(samples)), opts);
    ::printf("%-13s %2d x %5d ", name, s32(k), s32(n));
    for (ssize i = 0; i < ssize(N); i += 1) {
        auto stats = bench_stats({samples, count_of(samples)}, i);
        ::printf("  %s %7.3f", variants[i].name, stats.ns_per_call / f64(n));
    }
    ::puts(" ns/row");
}

template<ssize> using FloatField = f32;

template<ssize... I>
struct Workload
{
    slice<f32>                   samples;
    soa_slice<FloatField<I>...>  packed;
    soa_slice<FloatField<I>...>  staggered;
};

// Both SOA layouts enter the same kernel with exactly the same alias information.
template<typename... Ts>
cx_noinline fn advance(ssize n, Ts* cx_restrict ... fields) noexce -> void
{
    for (ssize i = 0; i < n; i += 1) {
        ((fields[i] += 1.0f), ...);
    }
}

template<ssize... I>
cx_noinline fn update_aos(mutaptr data, ssize calls) noexce -> u64
{
    auto& w = *cast(Workload<I...>*, data);
    for (ssize j = 0; j < calls; j += 1) {
        for (ssize i = 0; i < w.samples.len; i += 1) {
            w.samples.buf[i] += 1.0f;
        }
        cx_bench_dont_optimize(w.samples.buf);
    }
    return 0;
}

template<bool stagger, ssize... I>
cx_noinline fn update_soa(mutaptr data, ssize calls) noexce -> u64
{
    auto& w = *cast(Workload<I...>*, data);
    auto& s = stagger ? w.staggered : w.packed;
    for (ssize j = 0; j < calls; j += 1) {
        advance(len(s), column<I>(s).buf...);
        cx_bench_dont_optimize(&s);
    }
    return 0;
}

// Odin's 4x4 transpose, used for comparison on complete 4-channel groups.
template<bool split, ssize K>
cx_noinline fn transpose(
    f32* cx_restrict frames, f32* const (&planes)[K], ssize n
) noexce -> void {
    using V = f32 __attribute__((ext_vector_type(4)));
    ssize i = 0;
    for (; i + 4 <= n; i += 4) {
        for (ssize w = 0; w < K; w += 4) {
            ssize f = min2(w, K - 4);
            V a[4];
            for (ssize j = 0; j < 4; j += 1) {
                auto input = split ? frames + (i + j) * K + f : planes[f + j] + i;
                __builtin_memcpy(&a[j], input, size_of(V));
            }
            auto t0 = __builtin_shufflevector(a[0], a[1], 0, 4, 1, 5);
            auto t1 = __builtin_shufflevector(a[0], a[1], 2, 6, 3, 7);
            auto t2 = __builtin_shufflevector(a[2], a[3], 0, 4, 1, 5);
            auto t3 = __builtin_shufflevector(a[2], a[3], 2, 6, 3, 7);
            V b[]{
                __builtin_shufflevector(t0, t2, 0, 1, 4, 5),
                __builtin_shufflevector(t0, t2, 2, 3, 6, 7),
                __builtin_shufflevector(t1, t3, 0, 1, 4, 5),
                __builtin_shufflevector(t1, t3, 2, 3, 6, 7),
            };
            for (ssize j = 0; j < 4; j += 1) {
                auto output = split ? planes[f + j] + i : frames + (i + j) * K + f;
                __builtin_memcpy(output, &b[j], size_of(V));
            }
        }
    }
    for (; i < n; i += 1) {
        for (ssize f = 0; f < K; f += 1) {
            if constexpr (split) {
                planes[f][i] = frames[i * K + f];
            } else {
                frames[i * K + f] = planes[f][i];
            }
        }
    }
}

template<ssize... I, typename... Ts>
cx_inline fn auto_interleave(
    SoaIndices<ssize, I...>, ssize n, f32* cx_restrict dst, Ts const* cx_restrict ... src
) noexce -> void {
    for (ssize i = 0; i < n; i += 1) {
        ((dst[i * size_of...(I) + I] = src[i]), ...);
    }
}

template<bool split, ssize mode, ssize... I>
cx_noinline fn audio(mutaptr data, ssize calls) noexce -> u64
{
    auto& w = *cast(Workload<I...>*, data);
    auto& s = w.staggered;
    cons ssize k = size_of...(I);
    for (ssize j = 0; j < calls; j += 1) {
        if constexpr (mode == 0) {
#pragma clang loop vectorize(disable) interleave(disable)
            for (ssize i = 0; i < len(s); i += 1) {
                if constexpr (split) {
                    ((column<I>(s).buf[i] = w.samples.buf[i * k + I]), ...);
                } else {
                    ((w.samples.buf[i * k + I] = column<I>(s).buf[i]), ...);
                }
            }
        } else if constexpr (mode == 1) {
            if constexpr (split) {
                deinterleave(s, w.samples);
            } else {
                interleave(w.samples, s);
            }
        } else if constexpr (mode == 2) {
            f32* planes[]{column<I>(s).buf...};
            transpose<split, k>(w.samples.buf, planes, s.len);
        } else {
            auto_interleave(SoaIndexSeq<k>{}, s.len, w.samples.buf, column<I>(s).buf...);
        }
        cx_bench_dont_optimize(&w);
    }
    return 0;
}

template<ssize... I>
fn homogeneous(ssize n, SoaIndices<ssize, I...>) noexce -> void
{
    cons ssize k = size_of...(I);
    auto [aos, ae] = cx_make<slice<f32>>(k * n);
    auto [plain, pe] = cx_make<slice<f32>>(k * n);
    auto [s, se] = cx_make<soa_slice<FloatField<I>...>>(n);
    cx_assert_hard(!ae && !pe && !se);
    auto packed = soa_zip(slice_from(plain.buf + I * n, n)...);
    Workload<I...> w{aos, packed, s};
    measure("all fields", k, n, &w, {
        {"AoS", update_aos<I...>},
        {"packed", update_soa<false, I...>},
        {"staggered", update_soa<true, I...>},
    });
    if constexpr (k <= 8) {
        for (ssize i = 0; i < len(aos); i += 1) {
            aos[i] = f32(i);
        }
        if constexpr (k >= 4) {
            audio<true, 2, I...>(&w, 1);
            for (ssize i = 0; i < n; i += 1) {
                cx_assert_hard(((column<I>(s)[i] == f32(i * k + I)) && ...));
            }
            mem_zero(aos.buf, len(aos) * size_of(f32));
            audio<false, 2, I...>(&w, 1);
            for (ssize i = 0; i < len(aos); i += 1) {
                cx_assert_hard(aos[i] == f32(i));
            }
            measure("deinterleave", k, n, &w, {
                {"scalar", audio<true, 0, I...>}, {"libcx", audio<true, 1, I...>},
                {"4x4", audio<true, 2, I...>},
            });
            measure("interleave", k, n, &w, {
                {"scalar", audio<false, 0, I...>}, {"libcx", audio<false, 1, I...>},
                {"auto", audio<false, 3, I...>}, {"4x4", audio<false, 2, I...>},
            });
        } else {
            measure("deinterleave", k, n, &w, {
                {"scalar", audio<true, 0, I...>}, {"libcx", audio<true, 1, I...>},
            });
            measure("interleave", k, n, &w, {
                {"scalar", audio<false, 0, I...>}, {"libcx", audio<false, 1, I...>},
            });
        }
    }
    cx_assert_hard(!cx_delete(s) && !cx_delete(plain) && !cx_delete(aos));
}

using Particle = tuple<f32, f32, f32, f32, f32, f32, u32, u8>;
using Particles = soa_slice<f32, f32, f32, f32, f32, f32, u32, u8>;

struct Simulation
{
    slice<Particle>  aos;
    Particles        packed;
    Particles        staggered;
};

cx_noinline fn integrate(
    ssize n, f32* cx_restrict x, f32* cx_restrict y, f32* cx_restrict z,
    f32 const* cx_restrict dx, f32 const* cx_restrict dy, f32 const* cx_restrict dz
) noexce -> void {
    for (ssize i = 0; i < n; i += 1) {
        x[i] += dx[i] * 0.1f;
        y[i] += dy[i] * 0.1f;
        z[i] += dz[i] * 0.1f;
    }
}

template<ssize mode>
cx_noinline fn step(mutaptr data, ssize calls) noexce -> u64
{
    auto& w = *cast(Simulation*, data);
    for (ssize j = 0; j < calls; j += 1) {
        if constexpr (mode == 0) {
            for (auto& p : w.aos) {
                get<0>(p) += get<3>(p) * 0.1f;
                get<1>(p) += get<4>(p) * 0.1f;
                get<2>(p) += get<5>(p) * 0.1f;
            }
        } else {
            auto& s = mode == 1 ? w.packed : w.staggered;
            integrate(s.len, column<0>(s).buf, column<1>(s).buf, column<2>(s).buf,
                      column<3>(s).buf, column<4>(s).buf, column<5>(s).buf);
        }
        cx_bench_dont_optimize(&w);
    }
    return 0;
}

fn particles(ssize n) noexce -> void
{
    auto [aos, ae] = cx_make<slice<Particle>>(n);
    auto [packed, pe] = mem_alloc_bytes(heap_allocator(), 29 * n, align_of(Particle));
    auto [s, se] = cx_make<Particles>(n);
    cx_assert_hard(!ae && !pe && !se);
    f32* p = _storage_as<f32>(packed.buf, 6 * n);
    auto ids = _storage_as<u32>(packed.buf + 24 * n, n);
    Particles flat{{p, p + n, p + 2*n, p + 3*n, p + 4*n, p + 5*n, ids, packed.buf + 28*n}, n};
    for (ssize i = 0; i < n; i += 1) {
        aos[i] = {1, 2, 3, 4, 5, 6, u32(i), 1};
    }
    copy(flat, aos);
    copy(s, aos);
    Simulation w{aos, flat, s};
    measure("particles", 8, n, &w, {{"AoS", step<0>}, {"packed", step<1>}, {"staggered", step<2>}});
    cx_assert_hard(!cx_delete(aos) && !cx_delete(s) && !mem_free_bytes(heap_allocator(), packed));
}

struct Growth
{
    DefaultTempAllocator  arena;
    ssize                 n;
};

template<ssize mode>
cx_noinline fn grow(mutaptr data, ssize calls) noexce -> u64
{
    auto& w = *cast(Growth*, data);
    auto alc = mode == 0 ? heap_allocator() : default_temp_allocator(w.arena);
    for (ssize j = 0; j < calls; j += 1) {
        auto [a, err] = cx_make_non_zeroed<soa<f32, f32, f64>>(w.n / 4, w.n, alc);
        cx_assert_hard(!err);
        if constexpr (mode == 2) {
            cx_assert_hard(!get<1>(mem_alloc(alc, 64)));
        }
        cx_assert_hard(!reserve_non_zeroed(a, w.n * 2));
        cx_bench_dont_optimize(&a);
        if constexpr (mode == 0) {
            cx_assert_hard(!cx_delete(a));
        } else {
            cx_assert_hard(!mem_free_all(alc));
        }
    }
    return 0;
}

int main()
{
    cons ssize lengths[]{128, 1024, 1152, 4096};
    for (ssize n : lengths) {
        particles(n);
        homogeneous(n, SoaIndexSeq<2>{});
        homogeneous(n, SoaIndexSeq<3>{});
        homogeneous(n, SoaIndexSeq<4>{});
        homogeneous(n, SoaIndexSeq<6>{});
        homogeneous(n, SoaIndexSeq<8>{});
        homogeneous(n, SoaIndexSeq<12>{});
        homogeneous(n, SoaIndexSeq<16>{});
        homogeneous(n, SoaIndexSeq<24>{});
        homogeneous(n, SoaIndexSeq<32>{});
    }
    Growth w{{}, 65536};
    cx_assert_hard(!default_temp_allocator_init(w.arena, 64 * w.n, heap_allocator()));
    measure("grow + reset", 3, w.n, &w, {
        {"heap", grow<0>}, {"arena last", grow<1>}, {"arena middle", grow<2>},
    });
    cx_assert_hard(!default_temp_allocator_destroy(w.arena));
}
