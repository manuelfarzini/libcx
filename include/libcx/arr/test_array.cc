#include <stdio.h>

#include "libcx/arr/dynamic_array.hh"
#include "libcx/arr/inline_array.hh"
#include "libcx/arr/multi_array.hh"
#include "libcx/arr/static_array.hh"
#include "libcx/arr/slice.hh"

namespace cx {

#if defined(CX_TEST_DYNAMIC_ARRAY) || defined(CX_TEST_INLINE_ARRAY)
template<typename Arr>
priv fn check_self_insert(Arr& arr) -> void
{
    for (isize len = 0; len <= 16; len++) {
        for (isize index = 0; index <= len; index++) {
            for (isize start = 0; start <= len; start++) {
                for (isize count = 0; count <= len - start; count++) {
                    cx_assert_hard(!resize(arr, SizeIn<Arr>(len)), "Resize failed");
                    if constexpr (SomeDynamicArray<Arr>) {
                        cx_assert_hard(!shrink(arr), "Shrink failed");
                    }
                    for (isize i = 0; i < len; i++) {
                        arr[i] = i32(i);
                    }
                    cx_assert_hard(!insert_at(arr, index, arr.buf + start, count), "Insert failed");
                    cx_assert_hard(isize(arr.len) == len + count, "Invalid length");
                    for (isize i = 0; i < isize(arr.len); i++) {
                        isize expected = i < index ? i :
                            i < index + count ? start + i - index : i - count;
                        cx_assert_hard(arr[i] == expected, "Self-insertion changed values");
                    }
                }
            }
        }
    }
}

template<typename Arr>
priv fn check_array_boundaries(Arr& arr) -> void
{
    clear(arr);
    i32 source[]{4, 5, 6};
    cx_assert_hard(!append(arr, source, 3), "External append failed");
    cx_assert_hard(!insert_at(arr, 0, i32(3)), "Front insertion failed");
    cx_assert_hard(!insert_at(arr, 4, slice(source, 1)), "End insertion failed");
    cx_assert_hard(arr.len == 5 && arr[0] == 3 && arr[4] == 4, "Invalid inserted values");
    cx_assert_hard(copy(arr, slice(source)) == 3 && arr.len == 5, "Copy changed length");
    cx_assert_hard(arr[0] == 4 && arr[2] == 6 && arr[4] == 4, "Copy exceeded source");
    fill(arr, i32(7));
    for (auto value : arr) {
        cx_assert_hard(value == 7, "Fill failed");
    }
    cx_assert_hard(!append(arr, null, 0), "Empty append failed");
    cx_assert_hard(append(arr, null, 1) == Err_NullPtr, "Accepted null source");
    if cons (SomeInlineArray<Arr>) {
        cx_assert_hard(append(arr, source, -1) == Err_InvalidArg, "Accepted negative count");
        cx_assert_hard(insert_at(arr, -1, source, 1) == Err_InvalidArg, "Accepted negative index");
        cx_assert_hard(insert_at(arr, 6, source, 1) == Err_InvalidArg, "Accepted invalid index");
    }
    cx_assert_hard(append(arr, arr.buf + 4, 2) == Err_InvalidArg, "Accepted nonlive source");
    cx_assert_hard(ordered_remove(arr, 0, -1) == Err_InvalidArg, "Accepted negative count");
    cx_assert_hard(unordered_remove(arr, 5) == Err_InvalidArg, "Accepted invalid index");
    cx_assert_hard(arr.len == 5 && arr[4] == 7, "Failure changed array");
    cx_assert_hard(!ordered_remove(arr, 1, 3) && arr.len == 2, "Middle removal failed");
    cx_assert_hard(!unordered_remove(arr, 1) && arr.len == 1, "Last removal failed");
    cx_assert_hard(!ordered_remove(arr, 0) && is_empty(arr), "Last removal failed");
    cx_assert_hard(!ordered_remove(arr, 0, 0), "Empty removal failed");
    cx_assert_hard(unordered_remove(arr, 0) == Err_InvalidArg, "Removed from empty array");
}
#endif

#if defined(CX_TEST_DYNAMIC_ARRAY)
struct ArrayTestAllocator
{
    b32    fail_alloc;
    b32    fail_resize;
    b32    fail_free;
    isize  calls;
};

struct ArrayTestKey
{
    i32  value;
    i32  padding[4];
};

fn operator==(ArrayTestKey const& a, ArrayTestKey const& b) noexce -> b32
{
    return a.value == b.value;
}

fn operator!=(ArrayTestKey const& a, ArrayTestKey const& b) noexce -> b32
{
    return !(a == b);
}

fn operator<=>(ArrayTestKey const& a, ArrayTestKey const& b) noexce -> i8
{
    return a.value < b.value ? -1 : a.value > b.value ? 1 : 0;
}

priv fn array_test_allocator_proc(
    mutaptr    data,
    AllocMode  mode,
    isize      size,
    isize      align,
    mutaptr    old_ptr,
    isize      old_size,
    AllocFlag  flags
) noexce -> Res<mutaptr, ErrorCode> {
    auto& state = *cast(ArrayTestAllocator*, data);
    state.calls++;
    if ((mode == AllocMode_Alloc && state.fail_alloc) ||
        (mode == AllocMode_Resize && state.fail_resize))
    {
        return {old_ptr, AllocErr_Exhausted};
    }
    if (mode == AllocMode_Free && state.fail_free) {
        return {old_ptr, AllocErr_InvalidMode};
    }
    return heap_allocator_proc(null, mode, size, align, old_ptr, old_size, flags);
}

CX_TEST_DEFINE(dynamic_array_operations)
{
    auto [arr, err] = make<i32>(0);
    cx_assert_hard(!err && arr.cap == 16 && arr.len == 0, "Invalid allocation");
    static_assert(same_as<declt(arr[0]), i32&>);
    static_assert(same_as<declt(static_cast<declt(arr) const&>(arr)[0]), i32 const&>);
    check_self_insert(arr);
    check_array_boundaries(arr);
    cx_assert_hard(!free(arr), "Free failed");

    // Force relocation on a self-append and on an aliased single-value append.
    auto [full, full_err] = make<i32>(16);
    cx_assert_hard(!full_err && !resize(full, isize(16)), "Resize failed");
    for (i32 i = 0; i < 16; i++) {
        full[i] = i;
    }
    auto old_ptr = full.buf;
    cx_assert_hard(!append(full, slice(full)) && full.len == 32, "Append failed");
    cx_assert_hard(full.buf != old_ptr, "Expected relocation");
    for (i32 i = 0; i < 32; i++) {
        cx_assert_hard(full[i] == i % 16, "Invalid value");
    }
    cx_assert_hard(!push_tail(full, full[7]) && full[32] == 7, "Aliased push failed");
    cx_assert_hard(!insert_at(full, 0, full[32]) && full[0] == 7, "Aliased insert failed");
    cx_assert_hard(!ordered_remove(full, 0, 2) && full.len == 32, "Remove failed");
    cx_assert_hard(!unordered_remove(full, 0) && full.len == 31 && full[0] == 7, "Remove failed");
    cx_assert_hard(ordered_remove(full, -1) == Err_InvalidArg, "Accepted negative index");
    cx_assert_hard(ordered_remove(full, full.len, 1) == Err_InvalidArg, "Accepted invalid range");
    cx_assert_hard(!ordered_remove(full, full.len, 0), "Empty removal failed");
    auto [duplicate, clone_err] = clone(full);
    cx_assert_hard(!clone_err && duplicate == full && duplicate.buf != full.buf, "Clone failed");
    duplicate[0] = -1;
    cx_assert_hard(full[0] == 7 && !free(duplicate), "Clone aliases source");
    clear(full);
    cx_assert_hard(is_empty(full) && full.cap > 0, "Clear changed capacity");
    auto [unused, pop_err] = pop_back(full);
    cx_assert_hard(pop_err == Err_OpFail, "Empty pop succeeded");
    cx_assert_hard(!free(full) && full.begin() == full.end(), "Invalid empty iterators");

    struct alignas(128) Value
    {
        i32 value = 73;
    };
    auto [values, value_err] = make<Value>(0, heap_allocator(), AllocFlag_None);
    cx_assert_hard(!value_err && uptr(values.buf) % align_of(Value) == 0, "Invalid alignment");
    cx_assert_hard(!resize(values, isize(17)) && values[16].value == 0, "Resize did not zero");
    values[0].value = 23;
    values[16].value = 41;
    cx_assert_hard(!resize(values, isize(1)), "Resize failed");
    cx_assert_hard(!resize(values, isize(17), AllocFlag_None) && values[16].value == 41,
                   "Resize changed bytes with AllocFlag_None");
    cx_assert_hard(!resize(values, isize(1)) && !resize(values, isize(17)), "Resize failed");
    cx_assert_hard(values[16].value == 0, "Resize did not zero re-exposed storage");
    cx_assert_hard(!resize(values, isize(1)) && !shrink(values), "Shrink failed");
    cx_assert_hard(values.cap == 16 && values[0].value == 23 && !free(values), "Invalid shrink");

    auto [sorted, sorted_err] = make<ArrayTestKey>(16);
    cx_assert_hard(!sorted_err, "Allocation failed");
    for (i32 i = 0; i < 16; i++) {
        cx_assert_hard(!push_tail(sorted, ArrayTestKey{i, {}}), "Push failed");
    }
    cx_assert_hard(insert(sorted, sorted[5]) == 6 && sorted[6].value == 5,
                   "Aliased sorted insertion failed");
    cx_assert_hard(sorted.len == 17 && sorted[7].value == 6, "Sorted insertion lost tail");
    cx_assert_hard(!free(sorted), "Free failed");

    auto [shifted, shift_err] = dynamic_array(i32(1), i32(2), i32(3));
    cx_assert_hard(!shift_err && shifted.cap == 16 && shifted.len == 3, "Factory failed");
    cx_assert_hard(!rshift(shifted, isize(13)) && shifted[15] == 3, "Right shift failed");
    cx_assert_hard(!lshift(shifted, isize(13), isize(16), isize(13)), "Left shift failed");
    cx_assert_hard(shifted[0] == 1 && shifted[2] == 3, "Shift lost data");
    cx_assert_hard(rshift(shifted, isize(14)) == Err_InvalidArg, "Shift exceeded capacity");
    cx_assert_hard(lshift(shifted, isize(-1)) == Err_InvalidArg, "Accepted negative shift");
    cx_assert_hard(!lshift(shifted, isize(3)) && is_empty(shifted), "Full removal failed");
    cx_assert_hard(!free(shifted) && !lshift(shifted, isize(0)), "Empty shift failed");
}

CX_TEST_DEFINE(dynamic_array_failures)
{
    ArrayTestAllocator state{};
    Allocator alc{array_test_allocator_proc, &state};
    state.fail_alloc = true;
    auto [failed, err] = make<i32>(16, alc);
    cx_assert_hard(err == AllocErr_Exhausted && failed.buf == null && failed.cap == 0, "Lost error");
    state.fail_alloc = false;
    auto [arr, make_err] = make<i32>(16, alc);
    cx_assert_hard(!make_err && !resize(arr, isize(16)), "Resize failed");
    arr[0] = 42;
    auto ptr = arr.buf;
    state.fail_resize = true;
    cx_assert_hard(reserve(arr, isize(17)) == AllocErr_Exhausted, "Lost reserve error");
    cx_assert_hard(resize(arr, isize(17)) == AllocErr_Exhausted, "Lost resize error");
    cx_assert_hard(push_tail(arr, arr[0]) == AllocErr_Exhausted, "Lost push error");
    cx_assert_hard(append(arr, slice(arr)) == AllocErr_Exhausted, "Lost append error");
    cx_assert_hard(insert_at(arr, 0, arr.buf, 1) == AllocErr_Exhausted, "Lost insert error");
    cx_assert_hard(insert(arr, i32(1)) == -1, "Lost sorted insertion error");
    cx_assert_hard(arr.buf == ptr && arr.len == 16 && arr.cap == 16 && arr[0] == 42,
                   "State changed");
    state.fail_resize = false;
    cx_assert_hard(!reserve(arr, isize(64)), "Reserve failed");
    ptr = arr.buf;
    state.fail_resize = true;
    cx_assert_hard(shrink(arr) == AllocErr_Exhausted && arr.cap == 64 && arr.buf == ptr,
                   "Failed shrink changed state");
    state.fail_alloc = true;
    auto [duplicate, clone_err] = clone(arr, alc);
    cx_assert_hard(clone_err == AllocErr_Exhausted && duplicate.buf == null && arr[0] == 42,
                   "Failed clone changed source");
    state.fail_free = true;
    cx_assert_hard(free(arr) == AllocErr_InvalidMode && arr.buf == ptr && arr.len == 16,
                   "Failed free lost ownership");
    state.fail_free = false;
    cx_assert_hard(!free(arr), "Free failed");
}

CX_TEST_DEFINE(dynamic_array_arena)
{
    Arena arena{};
    cx_assert_hard(!arena_init(arena, 4096), "Arena init failed");
    auto alc = arena_allocator(arena);
    auto [arr, err] = make<i32>(16, alc);
    cx_assert_hard(!err && !resize(arr, isize(16)), "Arena allocation failed");
    for (i32 i = 0; i < 16; i++) {
        arr[i] = i;
    }
    auto ptr = arr.buf;
    cx_assert_hard(!reserve(arr, isize(32)) && arr.buf == ptr, "In-place growth failed");
    auto [block, block_err] = mem_alloc(alc, 32);
    cx_assert_hard(!block_err && block != null, "Arena allocation failed");
    cx_assert_hard(!append(arr, arr.buf, 16) && arr.buf == ptr, "Append relocated unexpectedly");
    cx_assert_hard(!append(arr, arr.buf, 16) && arr.buf != ptr, "Arena relocation failed");
    cx_assert_hard(arr.len == 48 && arr[32] == 0 && arr[47] == 15, "Arena lost data");
    cx_assert_hard(!resize(arr, isize(1)) && !shrink(arr) && arr.cap == 16, "Arena shrink failed");
    cx_assert_hard(!reserve(arr, isize(64)), "Arena growth failed");
    auto [barrier, barrier_err] = mem_alloc(alc, 32);
    cx_assert_hard(!barrier_err && barrier != null, "Arena allocation failed");
    isize pos = arena.pos;
    cx_assert_hard(!shrink(arr) && arr.cap == 16 && arena.pos == pos,
                   "Nonlatest arena shrink reclaimed storage");
    ptr = arr.buf;
    cx_assert_hard(free(arr) == AllocErr_InvalidMode && arr.buf == ptr && arr.len == 1,
                   "Arena free lost ownership");
    cx_assert_hard(reserve(arr, isize(4096)) == AllocErr_Exhausted && arr.buf == ptr,
                   "Arena failure changed state");
    cx_assert_hard(!arena_deinit(arena), "Arena cleanup failed");
}
#endif

#if defined(CX_TEST_INLINE_ARRAY)
CX_TEST_DEFINE(inline_array_operations)
{
    InlineArray<i32, 32> arr{};
    check_self_insert(arr);
    check_array_boundaries(arr);
    clear(arr);
    cx_assert_hard(!resize(arr, usize(32)) && is_full(arr), "Inline resize failed");
    arr[0] = 77;
    cx_assert_hard(push_tail(arr, i32(3)) == Err_InvalidArg && arr[0] == 77 && arr.len == 32,
                   "Full array changed");
    cx_assert_hard(resize(arr, usize(33)) == Err_InvalidArg && arr.len == 32, "Capacity exceeded");
    cx_assert_hard(!ordered_remove(arr, 0, 32) && is_empty(arr), "Inline removal failed");
    cx_assert_hard(!push_tail(arr, i32(42)) && !push_tail(arr, i32(73)), "Inline push failed");
    cx_assert_hard(!unordered_remove(arr, 0) && arr[0] == 73 && arr.len == 1, "Removal failed");
    i32 popped = 0;
    cx_assert_hard(pop_back(arr, popped) && popped == 73 && !pop_back(arr, popped), "Pop failed");
    auto made = inline_array(i32(1), i32(2));
    cx_assert_hard(made.len == 2 && made.cap == 2 && made[1] == 2, "Invalid inline factory");
    struct Value
    {
        i32 value = 73;
    };
    InlineArray<Value, 4> values{};
    cx_assert_hard(!resize(values, usize(4)) && values[3].value == 0, "Resize did not zero");
    values[3].value = 9;
    cx_assert_hard(!resize(values, usize(1)), "Resize failed");
    cx_assert_hard(!resize(values, usize(4), AllocFlag_None) && values[3].value == 9,
                   "Resize changed bytes with AllocFlag_None");
    cx_assert_hard(!resize(values, usize(1)) && !resize(values, usize(4)), "Resize failed");
    cx_assert_hard(values[3].value == 0, "Resize did not zero re-exposed storage");
}
#endif

#if defined(CX_TEST_MULTI_ARRAY)
CX_TEST_DEFINE(multi_array_resize)
{
    struct Value
    {
        i32 value = 73;
    };
    auto [arr, err] = make_multi_array<Value, i32>(4);
    cx_assert_hard(!err && !resize(arr, 4), "Resize failed");
    cx_assert_hard(get_elm<0>(arr, 3).value == 0 && get_elm<1>(arr, 3) == 0,
                   "Resize did not zero rows");
    get_elm<0>(arr, 3).value = 9;
    get_elm<1>(arr, 3) = 11;
    cx_assert_hard(!resize(arr, 1) && !resize(arr, 4, AllocFlag_None), "Resize failed");
    cx_assert_hard(get_elm<0>(arr, 3).value == 9 && get_elm<1>(arr, 3) == 11,
                   "Resize changed bytes with AllocFlag_None");
    cx_assert_hard(!resize(arr, 1) && !resize(arr, 4), "Resize failed");
    cx_assert_hard(get_elm<0>(arr, 3).value == 0 && get_elm<1>(arr, 3) == 0,
                   "Resize did not zero re-exposed rows");
    cx_assert_hard(!free(arr), "Free failed");
}
#endif

#if defined(CX_TEST_STATIC_ARRAY)
CX_TEST_DEFINE(static_array_operations)
{
    StaticArray<i32, 4> arr{};
    static_assert(SomeStaticArray<declt(arr)>);
    cx_assert_hard(arr.end() - arr.begin() == 4 && arr[3] == 0, "Invalid static array");
    fill(arr, i32(7));
    for (auto value : arr) {
        cx_assert_hard(value == 7, "Fill failed");
    }
    i32 input[]{1, 2};
    cx_assert_hard(copy(arr, slice(input)) == 2 && arr[0] == 1 && arr[2] == 7, "Copy failed");
    auto duplicate = arr;
    cx_assert_hard(duplicate == arr && !(duplicate != arr), "Equality failed");
    duplicate[0] = 9;
    cx_assert_hard(duplicate != arr && arr[0] == 1, "Static copy aliases source");
    auto made = static_array(i32(1), i32(2));
    cx_assert_hard(made.cap == 2 && made[1] == 2, "Invalid static factory");
}
#endif

#if defined(CX_TEST_SLICE)
template<typename V>
concept ArrayTestWritableView = requires(V view, Slice<i32> src) { copy(view, src); };

template<typename T>
concept ArrayTestTemporaryView = requires { slice(T{}); };

CX_TEST_DEFINE(slice_operations)
{
    static_assert(ArrayTestWritableView<Slice<i32>>);
    static_assert(!ArrayTestWritableView<Slice<i32 const>>);
    static_assert(!ArrayTestTemporaryView<StaticArray<i32, 4>>);
    static_assert(!ArrayTestTemporaryView<InlineArray<i32, 4>>);
    static_assert(!ArrayTestTemporaryView<DynamicArray<i32>>);
    Slice<i32> empty{null, 0};
    cx_assert_hard(empty.begin() == empty.end() && is_empty(empty), "Invalid empty slice");
    cx_assert_hard(slice(empty, 0, 0).ptr == null, "Invalid empty subview");
    i32 data[]{0, 1, 2, 3, 4};
    auto view = slice(data);
    cx_assert_hard(view.ptr == data && view.len == 5, "Invalid view");
    auto middle = slice(view, 1, 4);
    middle[0] = 9;
    cx_assert_hard(data[1] == 9 && middle.len == 3, "View does not alias storage");
    cx_assert_hard(copy(slice(view, 1, 5), slice(view, 0, 4)) == 4, "Overlap copy failed");
    i32 expected[]{0, 0, 9, 2, 3};
    cx_assert_hard(view == slice(expected), "Overlap copy lost data");
    cx_assert_hard(copy(slice(view, 0, 4), slice(view, 1, 5)) == 4, "Overlap copy failed");
    cx_assert_hard(data[0] == 0 && data[1] == 9 && data[3] == 3, "Overlap copy lost data");
    fill(middle, i32(6));
    cx_assert_hard(data[1] == 6 && data[3] == 6, "Slice fill failed");
    auto end_view = slice(view, 5, 5);
    cx_assert_hard(is_empty(end_view) && end_view.ptr == data + 5, "Invalid end slice");
    cx_assert_hard(copy(empty, view) == 0 && copy(view, empty) == 0, "Empty copy failed");
    auto const& const_view = view;
    static_assert(same_as<declt(const_view[0]), i32 const&>);
    static_assert(same_as<declt(slice(const_view, 0, 1)), Slice<i32 const>>);
    i32 const read_only[]{8, 9};
    static_assert(same_as<declt(slice(read_only)), Slice<i32 const>>);
    cx_assert_hard(copy(view, slice(read_only)) == 2 && data[0] == 8, "Const source copy failed");

    StaticArray<i32, 3> fixed{};
    InlineArray<i32, 3> inlined{};
    cx_assert_hard(!resize(inlined, usize(2)), "Resize failed");
    auto fixed_view = slice(fixed);
    auto inline_view = slice(inlined);
    cx_assert_hard(fixed_view.len == 3 && inline_view.len == 2, "Invalid array slices");
    auto const& const_fixed = fixed;
    auto const& const_inline = inlined;
    static_assert(same_as<declt(slice(const_fixed)), Slice<i32 const>>);
    static_assert(same_as<declt(slice(const_inline)), Slice<i32 const>>);
    auto [dynamic, err] = make<i32>(0);
    cx_assert_hard(!err && !resize(dynamic, isize(2)), "Resize failed");
    auto dynamic_view = slice(dynamic);
    dynamic_view[0] = 19;
    cx_assert_hard(dynamic[0] == 19, "Dynamic view does not alias storage");
    auto const& const_dynamic = dynamic;
    static_assert(same_as<declt(slice(const_dynamic)), Slice<i32 const>>);
    cx_assert_hard(!free(dynamic), "Free failed");
}
#endif

CX_TEST_DEFINE(array_validation)
{
#if defined(CX_TEST_DYNAMIC_ARRAY)
    CX_TEST_CASE(dynamic_array_basic);
    CX_TEST_CASE(dynamic_array_operations);
    CX_TEST_CASE(dynamic_array_failures);
    CX_TEST_CASE(dynamic_array_arena);
#endif
#if defined(CX_TEST_INLINE_ARRAY)
    CX_TEST_CASE(inline_array_compare);
    CX_TEST_CASE(inline_array_operations);
#endif
#if defined(CX_TEST_STATIC_ARRAY)
    CX_TEST_CASE(static_array_operations);
#endif
#if defined(CX_TEST_SLICE)
    CX_TEST_CASE(slice_operations);
#endif
}

}  // namespace cx

int main()
{
    CX_TEST_RUN(array_validation);
#if defined(CX_TEST_MULTI_ARRAY)
    CX_TEST_RUN(multi_array_basic);
    CX_TEST_RUN(multi_array_resize);
#endif
}
