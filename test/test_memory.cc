#include "runner.hh"
#include "libcx/mem/arena.hh"
#include "libcx/mem/multi.hh"
#include "libcx/uti/defer.hh"

using namespace cx;

intern fn overlapping_moves(TestState& test) noexce -> void
{
    constexpr isize capacity = 12;
    for (isize src = 0; src <= capacity; ++src) {
        for (isize dst = 0; dst <= capacity; ++dst) {
            for (isize count = 0; count <= capacity - src && count <= capacity - dst; ++count) {
                u8 buf[capacity];
                u8 before[capacity];
                for (isize i = 0; i < capacity; ++i) {
                    before[i] = buf[i] = u8(i + 1);
                }
                mem_move(buf + dst, buf + src, count);
                for (isize i = 0; i < capacity; ++i) {
                    u8 expected = i >= dst && i < dst + count ? before[src + i - dst] : before[i];
                    if (!CX_CHECK(test, buf[i] == expected)) {
                        fprintf(stderr, "  src=%d dst=%d count=%d at=%d\n",
                                int(src), int(dst), int(count), int(i));
                    }
                }
            }
        }
    }
}

intern fn byte_ranges(TestState& test) noexce -> void
{
    u8 buf[67];
    u8 src[]{3, 1, 4};
    for (isize start = 0; start < 8; ++start) {
        for (isize count = 0; count <= 59; ++count) {
            CX_REQUIRE(test, !mem_set(buf, 0xA5, size_of(buf)));
            CX_REQUIRE(test, !mem_zero(buf + start, count));
            for (isize i = 0; i < isize(size_of(buf)); ++i) {
                CX_CHECK(test, buf[i] == (i >= start && i < start + count ? 0 : 0xA5));
            }
        }
    }
    CX_REQUIRE(test, !mem_set(buf, 0xA5, size_of(buf)));
    mem_copy(buf + 1, src, 3);
    CX_CHECK(test, buf[0] == 0xA5 && buf[4] == 0xA5);
    CX_CHECK(test, buf[1] == 3 && buf[2] == 1 && buf[3] == 4);
}

intern fn heap_resize_boundaries(TestState& test) noexce -> void
{
    auto alc = heap_allocator();
    auto [modes, query_err] = mem_query_features(alc);
    CX_REQUIRE(test, !query_err);
    CX_CHECK(test, contains(modes, AllocMode_Alloc) && contains(modes, AllocMode_Free));
    CX_CHECK(test, contains(modes, AllocMode_ResizeNonZeroed));
    CX_CHECK(test, !contains(modes, AllocMode_FreeAll));
    auto [empty, empty_err] = mem_alloc(alc, 0);
    CX_CHECK(test, empty == null && empty_err == Err_InvalidArg);
    for (isize align = 1; align <= 256; align *= 2) {
        auto [ptr, err] = mem_alloc(alc, 17, align);
        CX_REQUIRE(test, !err && ptr != null);
        defer(CX_CHECK(test, !get<1>(mem_free(alc, ptr))));
        CX_CHECK(test, uptr(ptr) % align == 0);
        for (isize i = 0; i < 17; ++i) {
            CX_CHECK(test, byteptr(ptr)[i] == 0);
            cast(byteptr, ptr)[i] = u8(i + 1);
        }
        auto [grown, grow_err] = mem_resize(alc, ptr, 17, 65, align);
        CX_REQUIRE(test, !grow_err && grown != null);
        ptr = grown;
        CX_CHECK(test, uptr(ptr) % align == 0);
        for (isize i = 0; i < 65; ++i) {
            CX_CHECK(test, byteptr(ptr)[i] == (i < 17 ? i + 1 : 0));
        }
        auto [small, shrink_err] = mem_resize(alc, ptr, 65, 1, align);
        CX_REQUIRE(test, !shrink_err && small != null);
        ptr = small;
        CX_CHECK(test, uptr(ptr) % align == 0 && byteptr(ptr)[0] == 1);
    }
}

intern fn arena_boundaries(TestState& test) noexce -> void
{
    Arena arena{};
    auto alc = arena_allocator(arena);
    auto [uninitialized, init_err] = mem_alloc(alc, 1);
    CX_CHECK(test, uninitialized == null && init_err == AllocErr_Exhausted);
    align_as(DEF_ALIGN) u8 backing[4096];
    ::memset(backing, 0xCD, sizeof(backing));
    arena_init(arena, slice(backing));
    defer(arena_deinit(arena));
    auto [modes, query_err] = mem_query_features(alc);
    CX_REQUIRE(test, !query_err);
    CX_CHECK(test, contains(modes, AllocMode_FreeAll) && !contains(modes, AllocMode_Free));
    auto [raw, raw_err] = mem_alloc_non_zeroed(alc, 1);
    CX_REQUIRE(test, !raw_err && byteptr(raw)[0] == 0xCD);
    auto [more, more_err] = mem_resize_non_zeroed(alc, raw, 1, 16);
    CX_REQUIRE(test, !more_err && more == raw && byteptr(more)[15] == 0xCD);
    CX_REQUIRE(test, !mem_free_all(alc).e1);
    auto [ptr, err] = mem_alloc(alc, 1);
    CX_REQUIRE(test, !err && ptr == raw && byteptr(ptr)[0] == 0);
    cast(byteptr, ptr)[0] = 7;
    isize remaining = arena.cap - arena.pos;
    auto [full, grow_err] = mem_resize(alc, ptr, 1, 1 + remaining, DEF_ALIGN);
    CX_REQUIRE(test, !grow_err && full == ptr && arena.pos == arena.cap);
    CX_CHECK(test, byteptr(ptr)[0] == 7);
    for (isize i = 1; i <= remaining; ++i) {
        CX_CHECK(test, byteptr(ptr)[i] == 0);
    }
    auto [overflow, overflow_err] = mem_alloc(alc, 1);
    CX_CHECK(test, overflow == null && overflow_err == AllocErr_Exhausted);
    auto [failed, resize_err] = mem_resize(alc, ptr, remaining + 1, remaining + 2, DEF_ALIGN);
    CX_CHECK(test, failed == ptr && resize_err == AllocErr_Exhausted);
    CX_CHECK(test, arena.pos == arena.cap && byteptr(ptr)[0] == 7);
    auto [ignored, free_err] = mem_free(alc, ptr);
    CX_CHECK(test, free_err == AllocErr_InvalidMode);
    auto [reset, reset_err] = mem_free_all(alc);
    CX_REQUIRE(test, !reset_err && reset == null && arena.pos == 0);
    auto [reused, reuse_err] = mem_alloc(alc, 1);
    CX_REQUIRE(test, !reuse_err && reused == ptr);
    CX_CHECK(test, byteptr(reused)[0] == 0);
}

intern fn multi_row_layout(TestState& test) noexce -> void
{
    struct alignas(128) Wide
    {
        i32 value;
    };
    auto alc = heap_allocator();
    auto [ptr, err] = multi_mem_alloc<u8, Wide, u16>(alc, 3);
    CX_REQUIRE(test, !err && ptr != null);
    defer(CX_CHECK(test, !get<1>(mem_free(alc, ptr))));
    CX_REQUIRE(test, !(multi_init_zero<u8, Wide, u16>(ptr, 3, 0, 3)));
    auto [bytes, wide, shorts] = multi_bind<u8, Wide, u16>(ptr, 3);
    bytes[0] = 1;
    wide[0].value = 128;
    shorts[0] = 1024;

    isize old_cap = 3;
    for (isize cap : {isize(17), isize(1), isize(9)}) {
        auto [next, resize_err] = multi_mem_resize<u8, Wide, u16>(alc, ptr, old_cap, cap, 1);
        CX_REQUIRE(test, !resize_err && next != null);
        ptr = next;
        old_cap = cap;
        auto [a, b, c] = multi_bind<u8, Wide, u16>(ptr, cap);
        CX_CHECK(test, uptr(b) % align_of(Wide) == 0 && uptr(c) % align_of(u16) == 0);
        CX_CHECK(test, a[0] == 1 && b[0].value == 128 && c[0] == 1024);
        for (isize i = 1; i < cap; ++i) {
            CX_CHECK(test, a[i] == 0 && b[i].value == 0 && c[i] == 0);
        }
    }
}

int main()
{
    TestState state{};
    test_run(state, "overlapping moves", overlapping_moves);
    test_run(state, "byte ranges", byte_ranges);
    test_run(state, "heap resize boundaries", heap_resize_boundaries);
    test_run(state, "arena boundaries", arena_boundaries);
    test_run(state, "multi-row layout", multi_row_layout);
    return test_result(state);
}
