#include "runner.hh"
#include "libcx/arr/dynamic_array.hh"
#include "libcx/arr/inline_array.hh"
#include "libcx/arr/multi_array.hh"
#include "libcx/mem/arena.hh"
#include "libcx/arr/static_array.hh"
#include "libcx/uti/defer.hh"

using namespace cx;

struct FaultAllocator
{
    b32        fail_alloc;
    b32        fail_resize;
    b32        fail_free;
    AllocMode  last_alloc_mode;
    isize      resizes;
};

intern fn fault_proc(
    mutaptr data, AllocMode mode, isize size, isize align, mutaptr old_ptr, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& fault = *cast(FaultAllocator*, data);
    if (mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed) {
        fault.last_alloc_mode = mode;
        if (fault.fail_alloc) {
            return {null, AllocErr_Exhausted};
        }
    } else if (mode == AllocMode_Resize || mode == AllocMode_ResizeNonZeroed) {
        ++fault.resizes;
        if (fault.fail_resize) {
            return {old_ptr, AllocErr_Exhausted};
        }
    } else if (mode == AllocMode_Free && fault.fail_free) {
        return {old_ptr, AllocErr_InvalidMode};
    }
    auto a = heap_allocator();
    return a.call(a.data, mode, size, align, old_ptr, old_size);
}

intern fn empty_and_full(TestState& test) noexce -> void
{
    auto [arr, err] = make<i32>(0);
    CX_REQUIRE(test, !err);
    defer(CX_CHECK(test, !free(arr)));
    CX_CHECK(test, arr.len == 0 && arr.cap == DYNAMIC_ARRAY_MIN_CAP);
    CX_CHECK(test, arr.begin() == arr.end());
    CX_CHECK(test, slice(arr).len == 0);
    CX_CHECK(test, !append(arr, null, 0));
    CX_CHECK(test, append(arr, null, 1) == Err_NullPtr);

    CX_REQUIRE(test, !resize(arr, arr.cap));
    isize old_cap = arr.cap;
    auto old_address = uptr(arr.buf);
    for (isize i = 0; i < old_cap; ++i) {
        CX_CHECK(test, arr[i] == 0);
        arr[i] = i32(i + 1);
    }
    CX_REQUIRE(test, !append(arr, slice(arr)));
    CX_REQUIRE(test, arr.len == old_cap * 2 && arr.cap >= arr.len);
    CX_CHECK(test, uptr(arr.buf) != old_address);
    for (isize i = 0; i < arr.len; ++i) {
        CX_CHECK(test, arr[i] == i % old_cap + 1);
    }
    CX_REQUIRE(test, !resize(arr, 0) && !shrink(arr));
    CX_CHECK(test, arr.cap == DYNAMIC_ARRAY_MIN_CAP);
    CX_CHECK(test, !free(arr) && arr.buf == null && arr.len == 0 && arr.cap == 0);
}

intern fn allocator_failures(TestState& test) noexce -> void
{
    FaultAllocator fault{};
    Allocator alc{fault_proc, &fault};
    fault.fail_alloc = true;
    auto [empty, alloc_err] = make<i32>(0, alc);
    CX_CHECK(test, alloc_err == AllocErr_Exhausted);
    CX_CHECK(test, empty.buf == null && empty.len == 0 && empty.cap == 0);
    fault.fail_alloc = false;
    auto [arr, err] = make<i32>(0, alc);
    CX_REQUIRE(test, !err);
    defer(fault = {}; CX_CHECK(test, !free(arr)));
    CX_CHECK(test, fault.last_alloc_mode == AllocMode_Alloc);
    CX_REQUIRE(test, !resize(arr, arr.cap));
    arr[0] = 17;
    auto ptr = arr.buf;
    isize len = arr.len;
    isize cap = arr.cap;
    fault.fail_resize = true;
    CX_CHECK(test, reserve(arr, cap + 1) == AllocErr_Exhausted);
    CX_CHECK(test, resize(arr, cap + 1) == AllocErr_Exhausted);
    CX_CHECK(test, append(arr, slice(arr)) == AllocErr_Exhausted);
    CX_CHECK(test, push_tail(arr, arr[0]) == AllocErr_Exhausted);
    CX_CHECK(test, insert_at(arr, 0, arr.buf, 1) == AllocErr_Exhausted);
    CX_REQUIRE(test, arr.buf == ptr && arr.len == len && arr.cap == cap);
    CX_CHECK(test, arr[0] == 17);

    fault.fail_resize = false;
    CX_REQUIRE(test, !reserve(arr, cap * 3));
    ptr = arr.buf;
    cap = arr.cap;
    isize resizes = fault.resizes;
    CX_CHECK(test, !reserve(arr, cap) && fault.resizes == resizes);
    fault.fail_resize = true;
    CX_CHECK(test, shrink(arr) == AllocErr_Exhausted);
    fault.fail_free = true;
    CX_CHECK(test, free(arr) == AllocErr_InvalidMode);
    CX_REQUIRE(test, arr.buf == ptr && arr.len == len && arr.cap == cap);
    CX_CHECK(test, arr[0] == 17);
}

intern fn multi_shrink_rollback(TestState& test) noexce -> void
{
    FaultAllocator fault{};
    auto [arr, err] = make_multi_array<u8, i64, i32>(33, {fault_proc, &fault});
    CX_REQUIRE(test, !err);
    defer(fault = {}; CX_CHECK(test, !free(arr)));
    for (isize i = 0; i < 5; ++i) {
        CX_REQUIRE(test, !append(arr, u8(i + 1), i64(-i), i32(i * 17)));
    }
    auto first = get_row<0>(arr);
    auto second = get_row<1>(arr);
    auto third = get_row<2>(arr);
    fault.fail_resize = true;
    CX_REQUIRE(test, shrink(arr) == AllocErr_Exhausted);
    CX_CHECK(test, get_row<0>(arr) == first && get_row<1>(arr) == second &&
                   get_row<2>(arr) == third);
    CX_REQUIRE(test, arr.cap == 33 && arr.len == 5);
    for (isize i = 0; i < arr.len; ++i) {
        CX_CHECK(test, get_elm<0>(arr, i) == i + 1);
        CX_CHECK(test, get_elm<1>(arr, i) == -i);
        CX_CHECK(test, get_elm<2>(arr, i) == i * 17);
    }
    fault.fail_resize = false;
    CX_REQUIRE(test, !shrink(arr) && arr.cap == arr.len && arr.len == 5);
    CX_CHECK(test, get_elm<2>(arr, 4) == 68);
}

intern fn resize_and_alignment(TestState& test) noexce -> void
{
    struct alignas(128) Value
    {
        i32 value = 42;
    };
    FaultAllocator fault{};
    auto [arr, err] = make_non_zeroed<Value>(1, {fault_proc, &fault});
    CX_REQUIRE(test, !err);
    defer(CX_CHECK(test, !free(arr)));
    CX_CHECK(test, fault.last_alloc_mode == AllocMode_AllocNonZeroed);
    CX_CHECK(test, uptr(arr.buf) % align_of(Value) == 0);
    CX_REQUIRE(test, !resize(arr, 17));
    CX_CHECK(test, uptr(arr.buf) % align_of(Value) == 0);
    for (isize i = 0; i < 17; ++i) {
        CX_CHECK(test, arr[i].value == 0);
    }
    arr[0].value = 14;
    arr[16].value = 83;
    CX_REQUIRE(test, !resize(arr, 1) && !resize_non_zeroed(arr, 17));
    CX_CHECK(test, arr[0].value == 14 && arr[16].value == 83);
    CX_REQUIRE(test, !resize(arr, 1) && !resize(arr, 17));
    CX_CHECK(test, arr[0].value == 14 && arr[16].value == 0);
    CX_REQUIRE(test, !resize(arr, 1) && !shrink(arr));
    CX_CHECK(test, arr.cap == DYNAMIC_ARRAY_MIN_CAP && arr[0].value == 14);
    CX_CHECK(test, uptr(arr.buf) % align_of(Value) == 0);
}

intern fn array_slice_pipeline(TestState& test) noexce -> void
{
    auto input = static_array(i32(1), i32(2), i32(3), i32(4));
    InlineArray<i32, 4> fixed{};
    CX_REQUIRE(test, !append(fixed, slice(input)));
    CX_CHECK(test, append(fixed, slice(input, 0, 1)) == Err_InvalidArg);
    CX_REQUIRE(test, fixed.len == 4 && fixed[3] == 4);
    CX_CHECK(test, copy(slice(fixed, 1, 4), slice(fixed, 0, 3)) == 3);
    CX_CHECK(test, fixed[0] == 1 && fixed[1] == 1 && fixed[2] == 2 && fixed[3] == 3);

    u8 backing[4096];
    Arena arena{};
    arena_init(arena, slice(backing));
    defer(arena_deinit(arena));
    auto alc = arena_allocator(arena);
    auto [arr, err] = make<i32>(0, alc);
    CX_REQUIRE(test, !err && !append(arr, slice(fixed)));
    auto [barrier, barrier_err] = mem_alloc(alc, 32);
    CX_REQUIRE(test, !barrier_err && barrier != null);
    auto old_address = uptr(arr.buf);
    CX_REQUIRE(test, !reserve(arr, 32));
    CX_CHECK(test, uptr(arr.buf) != old_address);
    auto [rows, row_err] = make_multi_array<i32, i64>(1, alc);
    CX_REQUIRE(test, !row_err);
    for (isize i = 0; i < arr.len; ++i) {
        CX_REQUIRE(test, !append(rows, arr[i], i64(i)));
    }
    CX_REQUIRE(test, rows.len == 4);
    CX_CHECK(test, copy(slice(arr), slice(get_row<0>(rows), rows.len)) == arr.len);
    for (isize i = 0; i < rows.len; ++i) {
        CX_CHECK(test, arr[i] == fixed[i] && get_elm<1>(rows, i) == i);
    }
    CX_CHECK(test, free(arr) == AllocErr_InvalidMode);
    CX_CHECK(test, arr.len == 4);
}

intern fn self_insert_model(TestState& test) noexce -> void
{
    // Snapshot the source in the reference model before any insertion.
    constexpr isize capacity = DYNAMIC_ARRAY_MIN_CAP;
    for (isize len = capacity - 1; len <= capacity + 1; ++len) {
        for (isize index = 0; index <= len; ++index) {
            for (isize first = 0; first <= len; ++first) {
                for (isize count = 0; count <= len - first; ++count) {
                    auto [arr, err] = make<i32>(len);
                    CX_REQUIRE(test, !err);
                    defer(CX_CHECK(test, !free(arr)));
                    CX_REQUIRE(test, !resize(arr, len));
                    i32 expected[2 * (capacity + 1)];
                    for (isize i = 0; i < len; ++i) {
                        arr[i] = i32(i + 100);
                        expected[i < index ? i : i + count] = arr[i];
                    }
                    for (isize i = 0; i < count; ++i) {
                        expected[index + i] = arr[first + i];
                    }
                    CX_REQUIRE(test, !insert_at(arr, index, arr.buf + first, count));
                    CX_REQUIRE(test, arr.len == len + count);
                    for (isize i = 0; i < arr.len; ++i) {
                        if (!CX_CHECK(test, arr[i] == expected[i])) {
                            fprintf(stderr, "  len=%lld index=%lld first=%lld count=%lld at=%lld\n",
                                    cast(long long, len), cast(long long, index),
                                    cast(long long, first), cast(long long, count),
                                    cast(long long, i));
                            break;
                        }
                    }
                }
            }
        }
    }
}

intern fn slice_copy_model(TestState& test) noexce -> void
{
    constexpr isize len = 6;
    for (isize src = 0; src <= len; ++src) {
        for (isize dst = 0; dst <= len; ++dst) {
            for (isize src_len = 0; src_len <= len - src; ++src_len) {
                for (isize dst_len = 0; dst_len <= len - dst; ++dst_len) {
                    i32 buf[]{10, 11, 12, 13, 14, 15};
                    auto view = slice(buf);
                    auto from = slice(view, src, src + src_len);
                    auto into = slice(view, dst, dst + dst_len);
                    isize n = src_len < dst_len ? src_len : dst_len;
                    CX_CHECK(test, copy(into, from) == n);
                    for (isize i = 0; i < len; ++i) {
                        isize expected = 10 + (i >= dst && i < dst + n ? src + i - dst : i);
                        if (!CX_CHECK(test, buf[i] == expected)) {
                            fprintf(stderr, "  src=%lld dst=%lld src_len=%lld dst_len=%lld at=%lld\n",
                                    cast(long long, src), cast(long long, dst),
                                    cast(long long, src_len), cast(long long, dst_len),
                                    cast(long long, i));
                            break;
                        }
                    }
                }
            }
        }
    }
}

int main()
{
    TestState state{};
    test_run(state, "empty and full", empty_and_full);
    test_run(state, "allocator failures", allocator_failures);
    test_run(state, "resize and alignment", resize_and_alignment);
    test_run(state, "array and slice pipeline", array_slice_pipeline);
    test_run(state, "multi-row shrink rollback", multi_shrink_rollback);
    test_run(state, "self-insertion model", self_insert_model);
    test_run(state, "slice copy model", slice_copy_model);
    return test_result(state);
}
