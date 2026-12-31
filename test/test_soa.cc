#include "libcx/base/builtin.hh"
#include "libcx/base/soa.hh"

#if !CX_SYSTEM_WIN
#    include <sys/mman.h>
#    include <unistd.h>
#endif

namespace cx {

using Particles = soa<f32, f32, u32>;
using Fields = soa_slice<f32, f32 const, u32>;
using Fixed = soa_static<4, f32, f32, u32>;

static_assert(SomeDynamicSoa<Particles const&> && SomeSoaSlice<Fields> && SomeStaticSoa<Fixed>);
static_assert(PassiveType<Particles> && PassiveType<Fields> && PassiveType<Fixed>);
static_assert(is_same<ElemIn<Particles>, tuple<f32, f32, u32>>);
static_assert(!SomeWritableSoa<Fields&> && !SomeWritableSoa<Particles const&>);
static_assert(!SomeSoaSource<Fixed> && SomeSoaSource<Fields>);
template<typename T> concept CanPop = requires (T& t) { pop(t); };
static_assert(CanPop<Particles> && !CanPop<Particles const> && !CanPop<Fixed> && !CanPop<Fields>);
static_assert(CanPop<soa<u8[4], s32>>);
static_assert(sizeof(Particles) == 3 * sizeof(void*) + 2 * sizeof(ssize) + sizeof(Allocator));
static_assert(sizeof(Fields) == 3 * sizeof(void*) + sizeof(ssize));
static_assert(sizeof(Fixed) == 4 * (2 * sizeof(f32) + sizeof(u32)));

comp fn _test_soa_static() noexce -> bool
{
    soa_static<0, u8[4], f32> empty{};
    static_assert(is_same<declt(column<0>(empty)), slice<u8[4]>>);
    static_assert(len(empty) == 0 && cap(empty) == 0);
    if (column<1>(slice_of(empty)).buf) {
        return false;
    }
    Fixed a{};
    set_row(a, 2, {2.0f, 4.0f, 10});
    Fixed b = a;
    Fixed const& c = a;
    static_assert(is_same<declt(column<2>(c)), slice<u32 const>>);
    static_assert(is_same<declt(slice_of(c)), soa_slice<f32 const, f32 const, u32 const>>);
    for (auto [x, y, id] : slice_of(b, 1, 4)) {
        *x += *y;
        *id += 1;
    }
    auto [x, y, id] = row(c, 2);
    return x == 2 && y == 4 && id == 10 && column<0>(b)[2] == 6 &&
           column<2>(b)[2] == 11 && *get<2>(row_ptrs(b, 0)) == 0;
}

static_assert(_test_soa_static());

struct align_as(256) Wide
{
    u8 bytes[256];
};

using Staggered = soa_static<1024, f32, f32, f32, f32, f32, f32>;
using Packed = soa_static<1152, f32, f32, f32, f32, f32, f32>;
using Aligned = soa_static<128, Wide, u8>;
using Mixed = soa_static<422, u8, f64, u16, f32>;

static_assert(size_of(Staggered) == 25216 && size_of(Packed) == 1152 * 24);
static_assert(__builtin_offsetof(Staggered, cols.e05.buf) == 21120);
static_assert(__builtin_offsetof(Aligned, cols.e01.buf) == 32896 && size_of(Aligned) == 33024);
static_assert(__builtin_offsetof(Mixed, cols.e03.buf) == 4736 && size_of(Mixed) == 6424);
static_assert(_soa_layout<u8, f64, u16, f32>(422).offsets[3] == 4648);
static_assert(_soa_layout<u8, f64, u16, f32>(422).size == 6336);
static_assert(_soa_layout<u64>(MAX_SSIZE).size < 0);
static_assert(_soa_layout<u8, u8>(MAX_SSIZE / 2 + 1).size < 0);
// The columns fit exactly, but the final alignment rounding does not.
static_assert(_soa_layout<u64[6], u8>(MAX_SSIZE / 49).size < 0);

template<ssize N, typename... Ts, ssize... I>
fn _test_soa_offsets(soa_static<N, Ts...>& s, SoaIndices<ssize, I...>) noexce -> void
{
    cons auto layout = _soa_layout<Ts...>(N, true);
    cx_assert_hard(((uptr(column<I>(s).buf) - uptr(&s) == uptr(layout.offsets[I])) && ...));
}

template<ssize> using FloatField = f32;

template<ssize... I>
fn _test_soa_wide(SoaIndices<ssize, I...> indices) noexce -> void
{
    soa_static<1024, FloatField<I>...> fixed{};
    _test_soa_offsets(fixed, indices);
    set_row(fixed, 999, {f32(I)...});
    auto fields = soa_unzip(fixed);
    cx_assert_hard(((get<I>(fields)[999] == f32(I)) && ...));
    auto [a, err] = cx_make<soa<FloatField<I>...>>(1024);
    cx_assert_hard(!err && copy(a, fixed) == 1024);
    cx_assert_hard(!reserve(a, 1056));
    auto values = row(a, 999);
    cx_assert_hard(((get<I>(values) == f32(I)) && ...));
    cx_assert_hard(!cx_delete(a));
}

CX_TEST_DEFINE(soa_layout)
{
    Staggered s{};
    _test_soa_offsets(s, SoaIndexSeq<6>{});
    Mixed m{};
    _test_soa_offsets(m, SoaIndexSeq<4>{});
    _test_soa_wide(SoaIndexSeq<32>{});

    auto [a, err] = cx_make<soa<u8, Wide, u16>>(129);
    cx_assert_hard(!err && is_aligned(column<0>(a).buf, 256));
    cx_assert_hard(is_aligned(column<1>(a).buf, 256) && is_aligned(column<2>(a).buf, 256));
    column<1>(a)[128].bytes[67] = 15;
    cx_assert_hard(!reserve(a, 154) && column<1>(a)[128].bytes[67] == 15);
    cx_assert_hard(!cx_delete(a));
}

CX_TEST_DEFINE(soa_views)
{
    f32 x[]{1, 2, 3, 4, 5};
    f32 const y[]{11, 12, 13};
    u32 id[]{6, 7, 8, 9};
    auto const v = soa_zip(slice_from(x, 5), slice_from(y, 3), slice_from(id, 4));
    static_assert(is_same<declt(v), Fields const>);
    static_assert(is_same<declt(row(v, 0)), ElemIn<Particles>>);
    auto [xs, ys, ids] = soa_unzip(v);
    static_assert(is_same<declt(xs), slice<f32>> && is_same<declt(ys), slice<f32 const>>);
    cx_assert_hard(slice_of(xs).buf == x && ys.buf == y && ids.buf == id);
    cx_assert_hard(len(xs) == 3 && len(ys) == 3 && len(ids) == 3 && cap(v) == 3);
    for (auto [a, b, c] : v) {
        *a += *b;
        *c += 1;
    }
    cx_assert_hard(x[2] == 16 && id[2] == 9 && x[3] == 4 && id[3] == 9);
    Fixed fixed{};
    cx_assert_hard(copy(fixed, v) == 3);
    cx_assert_hard(copy(slice_of(fixed, 1, 4), slice_of(fixed, 0, 3)) == 3);
    cx_assert_hard(column<0>(fixed)[3] == 16 && column<1>(fixed)[2] == 12);
    cx_assert_hard(copy(slice_of(fixed, 0, 3), slice_of(fixed, 1, 4)) == 3);
    cx_assert_hard(column<2>(fixed)[1] == 8);

    Particles a{};
    Particles const& c = a;
    static_assert(is_same<declt(column<1>(c)), slice<f32 const>>);
    cx_assert_hard(!len(slice_of(a)) && !column<0>(a).buf && !cx_delete(a));
    cx_assert_hard(get<0>(append(a, v)) == 3);
    cx_assert_hard(get<0>(append(a, slice_of(c))) == 3);
    cx_assert_hard(column<1>(a)[4] == 12);
    cx_assert_hard(!cx_delete(a));

    soa<u8[4], s32> arrays{};
    cx_assert_hard(get<0>(append(arrays, {{7, 2, 1, 8}, 3})) == 1);
    cx_assert_hard(!reserve(arrays, 30));
    auto [bytes, tag] = pop(arrays);
    cx_assert_hard(bytes[3] == 8 && tag == 3 && !cx_delete(arrays));
}

// An external type may allow copying its representation but forbid copy construction.
struct TransferOnly
{
    s32 value;
    TransferOnly() = default;
    TransferOnly(TransferOnly const&) = delete;
    TransferOnly& operator=(TransferOnly const&) = default;
};

template<typename E>
comp fn _test_transfer_constraints() noexce -> bool
{
    using S = soa<E>;
    return StorageType<E> && !requires (S& s) { row(s, 0); } && !CanPop<S> &&
           !requires (S& s) { pop_front(s); } && !requires (S& s) { pop_safe(s); } &&
           !requires (S& s) { pop_front_safe(s); } && !requires (S& s) { append(s, E{}); } &&
           !requires (S& s) { append_non_zeroed(s, E{}); };
}

static_assert(_test_transfer_constraints<TransferOnly>());

CX_TEST_DEFINE(soa_transfers)
{
    using S = soa<TransferOnly, TransferOnly>;
    auto [src, e1] = cx_make<S>(2);
    auto [dst, e2] = cx_make<S>(2);
    cx_assert_hard(!e1 && !e2);
    TransferOnly input[4]{};
    for (ssize i = 0; i < 4; i += 1) {
        input[i].value = s32(i + 1);
    }
    cx_assert_hard(deinterleave(src, slice_from(input, 4)) == 2);
    cx_assert_hard(copy(dst, src) == 2 && column<1>(dst)[1].value == 4);
    S const& c = dst;
    ElemIn<S> frames[2]{};
    cx_assert_hard(copy(slice_from(frames, 2), slice_of(c)) == 2);
    cx_assert_hard(frames[0].e01.value == 2 && frames[1].e00.value == 3);
    cx_assert_hard(get<0>(append(dst, slice_of(c))) == 2);
    ordered_remove(dst, 0);
    TransferOnly output[4]{};
    cx_assert_hard(interleave(slice_from(output, 4), slice_of(c)) == 2);
    cx_assert_hard(output[0].value == 3 && output[1].value == 4);
    cx_assert_hard(output[2].value == 1 && output[3].value == 2);
    cx_assert_hard(!cx_delete(src) && !cx_delete(dst));
}

// Keep a recognizable pattern in uninitialized storage, and force Resize to move.
struct SoaAllocator
{
    mutaptr  reject_free;
    b32      reject_alloc;
    b32      no_resize;
    b32      no_query;
    b32      no_free;
    ssize    allocated;
    ssize    released;
    ssize    last_free;
    ssize    resizes;
};

fn _test_soa_allocator(
    mutaptr    data,
    AllocMode  mode,
    ssize      size,
    ssize      align,
    mutaptr    ptr,
    ssize      old_size,
    SourceLoc  loc
) noexce -> Res<slice<u8>, AllocError> {
    auto& state = *cast(SoaAllocator*, data);
    if (mode == AllocMode_QueryFeatures) {
        if (state.no_query) {
            return {{}, AllocError_ModeNotImplemented};
        }
        auto& modes = *cast(bit_set<AllocMode>*, ptr);
        modes = HEAP_ALLOC_MODES;
        if (state.no_resize) {
            remove(modes, AllocMode_ResizeNonZeroed);
        }
        if (state.no_free) {
            remove(modes, AllocMode_Free);
        }
        return {{}, none};
    }
    if (mode == AllocMode_Free) {
        if (state.no_free) {
            return {{}, AllocError_ModeNotImplemented};
        }
        if (ptr == state.reject_free) {
            return {{}, AllocError_InvalidPointer};
        }
        state.last_free = old_size;
        state.released += old_size;
        return {{}, mem_free_size(heap_allocator(), ptr, old_size, loc)};
    }
    if (mode == AllocMode_ResizeNonZeroed) {
        state.resizes += 1;
        if (state.no_resize) {
            return {{}, AllocError_ModeNotImplemented};
        }
        cx_assert_hard(size > old_size);
    } else {
        cx_assert_hard(mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed);
    }
    if (state.reject_alloc) {
        return {{}, AllocError_Exhausted};
    }
    auto [bytes, err] = mem_alloc_bytes_non_zeroed(heap_allocator(), size, align, loc);
    cx_assert_hard(!err);
    state.allocated += size;
    mem_set(bytes.buf, mode == AllocMode_Alloc ? 0 : 0xAA, bytes.len);
    if (ptr) {
        mem_copy_no_over(mutaptr(bytes.buf), readptr(ptr), old_size);
        cx_assert_hard(!mem_free_size(heap_allocator(), ptr, old_size, loc));
        state.released += old_size;
    }
    return {bytes, none};
}

CX_TEST_DEFINE(soa_relocation)
{
    SoaAllocator state{};
    Allocator alc{_test_soa_allocator, &state};
    auto [a, err] = cx_make<soa<u8, f64, u16, f32>>(421, alc);
    cx_assert_hard(!err && state.allocated == 6424);
    for (ssize i = 0; i < a.len; i += 1) {
        set_row(a, i, {u8(i), f64(i), u16(i + 100), f32(i + 1)});
    }
    cx_assert_hard(!resize(a, 2));
    cx_assert_hard(!reserve(a, 422) && a.len == 2 && state.last_free == 6424);
    cx_assert_hard(state.allocated - state.released == 6336 && !state.resizes);
    cx_assert_hard(!resize_non_zeroed(a, 422));
    for (ssize i = 0; i < 421; i += 1) {
        auto [b, d, n, f] = row(a, i);
        cx_assert_hard(b == u8(i) && d == i && n == i + 100 && f == i + 1);
    }
    cx_assert_hard(column<2>(a)[421] == 0 && column<3>(a)[421] == 0);
    cx_assert_hard(!cx_delete(a) && state.last_free == 6336);

    using Equal = soa<u32, u8, f64, u16, u16, u8>;
    auto [e, make_err] = cx_make<Equal>(1039, alc);
    cx_assert_hard(!make_err);
    for (ssize i = 0; i < e.len; i += 1) {
        set_row(e, i, {u32(i), u8(i), f64(i), u16(i + 3), u16(i + 7), u8(i + 11)});
    }
    auto base = column<0>(e).buf;
    cx_assert_hard(uptr(column<3>(e).buf) - uptr(base) == 13696);
    cx_assert_hard(!reserve(e, 1040) && !state.resizes && column<0>(e).buf == base);
    cx_assert_hard(uptr(column<3>(e).buf) - uptr(base) == 13584);
    cx_assert_hard(!reserve(e, 4096) && state.resizes == 1);
    for (ssize i = 0; i < e.len; i += 1) {
        auto [x, y, z, p, q, r] = row(e, i);
        cx_assert_hard(x == u32(i) && y == u8(i) && z == i);
        cx_assert_hard(p == i + 3 && q == i + 7 && r == u8(i + 11));
    }
    cx_assert_hard(!cx_delete(e) && state.allocated == state.released);

    // Cross multiple stagger boundaries one element at a time using the native heap.
    Equal h{};
    for (ssize i = 0; i < 2048; i += 1) {
        cx_assert_hard(!resize_non_zeroed(h, i + 1));
        set_row(h, i, {u32(i), u8(i), f64(i), u16(i + 3), u16(i + 7), u8(i + 11)});
    }
    for (ssize i = 0; i < h.len; i += 1) {
        auto [x, y, z, p, q, r] = row(h, i);
        cx_assert_hard(x == u32(i) && y == u8(i) && z == i);
        cx_assert_hard(p == i + 3 && q == i + 7 && r == u8(i + 11));
    }
    cx_assert_hard(!cx_delete(h));
}

CX_TEST_DEFINE(soa_storage)
{
    SoaAllocator state{};
    Allocator alc{_test_soa_allocator, &state};
    using A = soa<u8, u32>;
    auto [a, err] = cx_make_non_zeroed<A>(3, 5, alc);
    cx_assert_hard(!err && column<0>(a)[1] == 0xAA && column<1>(a)[2] == 0xAAAAAAAA);
    set_row(a, 0, {3, 12});
    cx_assert_hard(!resize_non_zeroed(a, 10) && column<1>(a)[4] == 0xAAAAAAAA);
    cx_assert_hard(!resize(a, 1) && !resize(a, 20));
    cx_assert_hard(column<0>(a)[0] == 3 && column<1>(a)[0] == 12);
    for (ssize i = 1; i < len(a); i += 1) {
        cx_assert_hard(!column<0>(a)[i] && !column<1>(a)[i]);
    }
    clear(a);
    cx_assert_hard(!resize_non_zeroed(a, 1) && column<1>(a)[0] == 12);
    clear(a);
    cx_assert_hard(get<0>(append_nothing(a)) == 1 && !column<0>(a)[0] && !column<1>(a)[0]);
    cx_assert_hard(!get<0>(shrink(a, 0)) && !get<0>(shrink(a, 20)) && a.cap == 20);
    cx_assert_hard(get<0>(shrink(a, 7)) && a.cap == 7 && a.len == 1);
    cx_assert_hard(!resize_non_zeroed(a, 7) && column<0>(a)[1] == 0xAA);
    clear(a);
    cx_assert_hard(get<0>(shrink(a)) && !a.cap && !get<0>(a.ptrs) && !get<1>(a.ptrs));
    cx_assert_hard(a.alc.data == &state && !cx_delete(a));

    using V = soa_slice<u8, f64, u16, f32>;
    auto [v, ve] = cx_make<V>(422, alc);
    cx_assert_hard(!ve && !column<3>(v)[421] && !cx_delete(v, alc) && state.last_free == 6336);
    auto [raw, re] = cx_make_non_zeroed<V>(10, alc);
    cx_assert_hard(!re && column<0>(raw)[1] == 0xAA && !cx_delete(raw, alc));
    auto [empty, ee] = cx_make<V>(0, alc);
    cx_assert_hard(!ee && !column<1>(empty).buf && !cx_delete(empty, alc));
    cx_assert_hard(state.allocated == state.released);
}

CX_TEST_DEFINE(soa_failures)
{
    SoaAllocator state{};
    Allocator alc{_test_soa_allocator, &state};
    using A = soa<s32, f64>;
    auto [a, err] = cx_make<A>(2, 3, alc);
    cx_assert_hard(!err && reserve(a, -2) == AllocError_InvalidArgument);
    set_row(a, 0, {9, 19.0});
    set_row(a, 1, {7, 17.0});
    auto before = a;
    cx_assert_hard(reserve(a, MAX_SSIZE) == AllocError_Exhausted && !state.resizes);
    cx_assert_hard(get<1>(inject_at(a, MAX_SSIZE, row(a, 1))) == AllocError_Exhausted);
    state.reject_alloc = true;
    auto [failed, make_err] = cx_make<A>(2, 12, alc);
    cx_assert_hard(make_err == AllocError_Exhausted && !failed.cap && failed.alc.data == &state);
    cx_assert_hard(get<1>(shrink(a)) == AllocError_Exhausted);
    cx_assert_hard(get<1>(inject_at(a, 0, slice_of(a))) == AllocError_Exhausted);
    cx_assert_hard(len(a) == 2 && column<1>(a)[1] == 17);
    auto [count, partial] = append(a, slice_of(a));
    cx_assert_hard(count == 1 && partial == AllocError_Exhausted && column<0>(a)[2] == 9);
    cx_assert_hard(!get<0>(append(a, 2, 4.0)) && len(a) == 3);
    state.reject_alloc = false;
    state.no_resize = true;
    state.no_free = true;
    ssize old_bytes = state.allocated;
    cx_assert_hard(reserve(a, 40) == AllocError_ModeNotImplemented);
    cx_assert_hard(cx_delete(a) == AllocError_ModeNotImplemented);
    state.no_free = false;
    state.no_query = true;
    cx_assert_hard(reserve(a, 40) == AllocError_ModeNotImplemented && state.allocated == old_bytes);
    state.no_query = false;
    state.reject_free = get<0>(a.ptrs);
    cx_assert_hard(reserve(a, 40) == AllocError_InvalidPointer);
    cx_assert_hard(!resize(a, 2) && get<1>(shrink(a)) == AllocError_InvalidPointer);
    cx_assert_hard(a.cap == 3 && column<0>(a).buf == column<0>(before).buf);
    cx_assert_hard(column<1>(a).buf == column<1>(before).buf && column<1>(a)[1] == 17);
    cx_assert_hard(state.allocated - state.released == old_bytes);
    state.reject_free = null;
    cx_assert_hard(!reserve(a, 40) && column<1>(a)[0] == 19);
    cx_assert_hard(get<0>(shrink(a)) && a.cap == 2 && column<0>(a)[1] == 7);
    cx_assert_hard(!cx_delete(a) && state.allocated == state.released);
}

CX_TEST_DEFINE(soa_arena)
{
    DefaultTempAllocator arena{};
    cx_assert_hard(!default_temp_allocator_init(arena, 65536, heap_allocator()));
    auto alc = default_temp_allocator(arena);
    auto [a, err] = cx_make<soa<u8, f64, u16, f32>>(2, 10, alc);
    cx_assert_hard(!err);
    set_row(a, 1, {1, 2.0, 3, 4.0f});
    auto base = get<0>(a.ptrs);
    cx_assert_hard(!reserve(a, 100) && get<0>(a.ptrs) == base);
    cx_assert_hard(!get<1>(mem_alloc(alc, 64)));
    cx_assert_hard(!reserve(a, 421) && get<0>(a.ptrs) != base);
    cx_assert_hard(!reserve(a, 422) && column<3>(a)[1] == 4);
    cx_assert_hard(get<0>(shrink(a)) && a.cap == 2 && column<1>(a)[1] == 2);
    cx_assert_hard(cx_delete(a) == AllocError_ModeNotImplemented);
    clear(a);
    cx_assert_hard(get<0>(shrink(a)) && !a.cap && !get<0>(a.ptrs));
    cx_assert_hard(!mem_free_all(alc) && !default_temp_allocator_destroy(arena));
}

CX_TEST_DEFINE(soa_mutations)
{
    SoaAllocator state{};
    Allocator alc{_test_soa_allocator, &state};
    auto [a, err] = cx_make<Particles>(0, 2, alc);
    cx_assert_hard(!err && !get<1>(append(a, 1.0f, 2.0f, 3u)));
    cx_assert_hard(!get<1>(append_non_zeroed(a, tuple{4.0f, 5.0f, 6u})));
    cx_assert_hard(!get<1>(append(a, column<1>(a)[0], column<0>(a)[1], column<2>(a)[0])));
    cx_assert_hard(column<0>(a)[2] == 2 && column<1>(a)[2] == 4 && a.cap == 12);
    cx_assert_hard(get<0>(shrink(a)) && get<0>(append(a, slice_of(a))) == 3);
    cx_assert_hard(get<0>(append(a, slice_of(a, 1, 4))) == 3 && column<2>(a)[6] == 6);
    unordered_remove(a, 1);
    cx_assert_hard(column<0>(a)[1] == 1 && column<0>(a)[2] == 2);
    ordered_remove(a, 1);
    cx_assert_hard(column<0>(a)[1] == 2 && column<0>(a)[2] == 1);
    remove_range(a, 2, 7);
    cx_assert_hard(get<0>(pop_front(a)) == 1 && get<0>(pop(a)) == 2);
    cx_assert_hard(!get<1>(pop_safe(a)) && !get<1>(pop_front_safe(a)));
    cx_assert_hard(!cx_delete(a));

    // Compare every relative position of source and insertion against an AoS snapshot,
    // both with spare capacity and with a resize that always moves the allocation.
    using Pair = tuple<s32, f64>;
    Pair rows[7]{};
    for (ssize i = 0; i < 7; i += 1) {
        rows[i] = {s32(i + 1), f64(i + 20)};
    }
    for (ssize spare = 0; spare <= 1; spare += 1) {
        for (ssize lo = 0; lo < 7; lo += 1) {
            for (ssize hi = lo; hi <= 7; hi += 1) {
                for (ssize at = 0; at <= 9; at += 1) {
                    auto [s, se] = cx_make<soa<s32, f64>>(0, spare ? 18 : 7, alc);
                    cx_assert_hard(!se && get<0>(append(s, slice_from(rows, 7))) == 7);
                    cx_assert_hard(get<0>(inject_at(s, at, slice_of(s, lo, hi))));
                    ssize m = hi - lo;
                    cx_assert_hard(len(s) == (m ? max2(at, ssize(7)) + m : 7));
                    for (ssize i = 0; i < len(s); i += 1) {
                        Pair expected{};
                        if (i < at) {
                            if (i < 7) {
                                expected = rows[i];
                            }
                        } else {
                            expected = rows[i < at + m ? lo + i - at : i - m];
                        }
                        auto [x, y] = row(s, i);
                        cx_assert_hard(x == expected.e00 && y == expected.e01);
                    }
                    cx_assert_hard(!cx_delete(s));
                }
            }
        }
    }
    cx_assert_hard(state.allocated == state.released);
}

template<ssize... I>
fn _test_audio(SoaIndices<ssize, I...>) noexce -> void
{
    cons ssize k = size_of...(I);
    soa_static<34, FloatField<I>...> channels{};
    array_static<f32, k * 34> samples{};
    array_static<f32, k * 34> output{};
    array_static<array_static<f32, k>, 34> frames{};
    for (ssize i = 0; i < len(samples); i += 1) {
        samples[i] = f32(1 + i);
    }
    for (ssize n = 0; n <= 33; n += 1) {
        auto src = slice_of(samples, 0, n * k + k - 1);
        output[n * k] = -1;
        ((column<I>(channels)[n] = -2), ...);
        cx_assert_hard(deinterleave(channels, src) == n);
        cx_assert_hard(((column<I>(channels)[n] == -2) && ...));
        cx_assert_hard(interleave(slice_of(output, 0, n * k + k - 1), channels) == n);
        cx_assert_hard(output[n * k] == -1);
        cx_assert_hard(copy(slice_of(frames, 0, n), channels) == n);
        for (ssize i = 0; i < n; i += 1) {
            cx_assert_hard(((frames[i][I] == samples[i * k + I]) && ...));
            cx_assert_hard(((output[i * k + I] == samples[i * k + I]) && ...));
        }
        cx_assert_hard(copy(channels, slice_of(frames, 0, n)) == n);
    }
}

CX_TEST_DEFINE(soa_conversion)
{
    _test_audio(SoaIndexSeq<1>{});
    _test_audio(SoaIndexSeq<2>{});
    _test_audio(SoaIndexSeq<3>{});
    _test_audio(SoaIndexSeq<4>{});
    _test_audio(SoaIndexSeq<6>{});
    _test_audio(SoaIndexSeq<8>{});
    _test_audio(SoaIndexSeq<16>{});
    f32 mono[]{1, 2, 3};
    f32 stereo[6]{};
    auto channel = slice_from(mono, 3);
    cx_assert_hard(interleave(slice_from(stereo, 6), soa_zip(channel, channel)) == 3);
    cx_assert_hard(stereo[2] == 2 && stereo[3] == 2 && stereo[5] == 3);

    using Frame = tuple<u8, f64, u16>;
    Frame const input[]{{7, 11, 5}, {8, 15, 3}};
    Frame output[3]{};
    soa<u8, f64, u16> a{};
    cx_assert_hard(get<0>(append_non_zeroed(a, slice_from(input, 2))) == 2);
    cx_assert_hard(get<0>(inject_at(a, 1, Frame{3, 4, 5})));
    cx_assert_hard(copy(slice_from(output, 3), a) == 3);
    cx_assert_hard(output[0].e01 == 11 && output[1].e00 == 3 && output[2].e02 == 3);
    cx_assert_hard(!cx_delete(a));
}

#if !CX_SYSTEM_WIN
template<ssize... I>
fn _guard_audio(byteptr end, SoaIndices<ssize, I...>) noexce -> void
{
    cons ssize k = size_of...(I);
    soa_static<33, FloatField<I>...> channels{};
    for (ssize n = 1; n <= 33; n += 1) {
        auto p = _storage_as<f32>(end - n * k * size_of(f32), n * k);
        auto samples = slice_from(p, k * n);
        for (ssize i = 0; i < len(samples); i += 1) {
            samples[i] = f32(i);
        }
        cx_assert_hard(deinterleave(channels, samples) == n);
        column<k - 1>(channels)[n - 1] += 1;
        cx_assert_hard(interleave(samples, channels) == n && p[n * k - 1] == n * k);
    }
}

// As in Odin's runtime tests, the last frame ends exactly at an inaccessible page.
CX_TEST_DEFINE(soa_guard_page)
{
    ssize page = ::sysconf(_SC_PAGESIZE);
    auto base = cast(byteptr, ::mmap(null, 2 * page, PROT_READ | PROT_WRITE,
                                     MAP_PRIVATE | MAP_ANON, -1, 0));
    cx_assert_hard(base != MAP_FAILED && !::mprotect(base + page, page, PROT_NONE));
    _guard_audio(base + page, SoaIndexSeq<3>{});
    _guard_audio(base + page, SoaIndexSeq<6>{});
    _guard_audio(base + page, SoaIndexSeq<8>{});
    cx_assert_hard(!::munmap(base, 2 * page));
}
#endif

}  // namespace cx

int main()
{
    CX_TEST_CASE(soa_layout);
    CX_TEST_CASE(soa_views);
    CX_TEST_CASE(soa_transfers);
    CX_TEST_CASE(soa_relocation);
    CX_TEST_CASE(soa_storage);
    CX_TEST_CASE(soa_failures);
    CX_TEST_CASE(soa_arena);
    CX_TEST_CASE(soa_mutations);
    CX_TEST_CASE(soa_conversion);
#if !CX_SYSTEM_WIN
    CX_TEST_CASE(soa_guard_page);
#endif
}
