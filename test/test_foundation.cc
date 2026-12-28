#include "runner.hh"

#include "libcx/arr/dynamic_array.hh"
#include "libcx/arr/multi_array.hh"
#include "libcx/libcx.hh"
#include "libcx/uti/defer.hh"

using namespace cx;

struct AllocProbe
{
    isize     live;
    isize     extent;
    isize     align;
    b32       fail_free;
    AllocMode mode;
};

intern fn probe_alloc(
    mutaptr data, AllocMode mode, isize size, isize align, mutaptr old, isize extent
) noexce -> Res<mutaptr, ErrorCode> {
    auto& probe = *cast(AllocProbe*, data);
    if (mode == AllocMode_Free) {
        if (probe.fail_free) {
            return {null, Err_OpFail};
        }
        if (align != 0 || size != 0) {
            return {null, Err_InvalidArg};
        }
        probe.extent = extent;
        --probe.live;
    } else if (mode == AllocMode_Alloc || mode == AllocMode_AllocNonZeroed) {
        ++probe.live;
        probe.align = align;
        probe.mode = mode;
    }
    auto a = default_allocator();
    return a.call(a.data, mode, size, align, old, extent);
}

struct AlignedValue
{
    align_as(128) int value = 42;
};

intern fn typed_allocation(TestState& test) noexce -> void
{
    AllocProbe probe{};
    Allocator a{probe_alloc, &probe};
    auto [ptr, err] = cx_new<AlignedValue>(a);
    CX_REQUIRE(test, !err && uptr(ptr) % 128 == 0 && probe.align == 128);
    CX_CHECK(test, probe.mode == AllocMode_Alloc && ptr->value == 0);
    init_value<AlignedValue>(ptr, 1);
    CX_CHECK(test, ptr->value == 42 && !cx_free(ptr, a) && probe.extent == 0);

    auto [items, slice_err] = cx_make_non_zeroed<Slice<AlignedValue>>(2, a);
    CX_REQUIRE(test, !slice_err && items.len == 2 && probe.mode == AllocMode_AllocNonZeroed);
    init_args<AlignedValue>(items.ptr, items.len, 17);
    CX_CHECK(test, items[1].value == 17);
    CX_CHECK(test, !cx_delete(items, a) && probe.extent == 2 * size_of(AlignedValue));
    CX_CHECK(test, !cx_delete(Slice<AlignedValue>{}, {}) && probe.live == 0);
    CX_CHECK(test, cx_make<Slice<u64>>(ISIZE_MAX, a).e1 == Err_InvalidArg);

    auto [array, arr_err] = cx_make<DynamicArray<u64>>(2, 8, a);
    CX_REQUIRE(test, !arr_err && array.len == 2 && array.cap == 8);
    CX_CHECK(test, array[0] == 0 && array[1] == 0);
    CX_CHECK(test, !cx_delete(array) && probe.extent == array.cap * size_of(u64));

    DynamicArray<int, i8> tiny{};
    CX_REQUIRE(test, !reserve(tiny, i8(80)) && !reserve(tiny, i8(81)));
    CX_CHECK(test, tiny.cap == 81);
    CX_REQUIRE(test, !resize(tiny, i8(127)));
    CX_CHECK(test, push_tail(tiny, 5) == AllocErr_Exhausted && tiny.len == 127);
    CX_CHECK(test, !free(tiny));

    auto [rows, row_err] = make_multi_array<i32, i64>(1, a);
    CX_REQUIRE(test, !row_err && !append(rows, i32(3), i64(7)));
    CX_REQUIRE(test, !append(rows, get_elm<0>(rows, 0), get_elm<1>(rows, 0)));
    CX_CHECK(test, get_elm<0>(rows, 1) == 3 && get_elm<1>(rows, 1) == 7);
    CX_CHECK(test, !free(rows) && probe.live == 0);
    auto [soa, soa_err] = cx_make<MultiArray<i32, i64>>(2, 3, a);
    CX_REQUIRE(test, !soa_err && soa.len == 2 && soa.cap == 3);
    CX_CHECK(test, get_elm<0>(soa, 0) == 0 && get_elm<1>(soa, 1) == 0);
    CX_CHECK(test, !cx_delete(soa) && probe.live == 0);
}

intern fn arena_checkpoints(TestState& test) noexce -> void
{
    align_as(64) u8 backing[256];
    Arena fixed{};
    arena_init(fixed, slice(backing));
    auto a = arena_allocator(fixed);
    auto outer = arena_temp_beg(fixed);
    auto [ptr, err] = mem_alloc(a, 8, 64);
    CX_REQUIRE(test, !err && ptr == backing);
    cast(byteptr, ptr)[0] = 7;
    auto inner = arena_temp_beg(fixed);
    CX_REQUIRE(test, !mem_alloc(a, 4, 16).e1);
    arena_temp_ignore(inner);
    CX_CHECK(test, fixed.pos == 20 && fixed.temps == 1);
    CX_REQUIRE(test, !arena_temp_end(outer));
    CX_CHECK(test, fixed.pos == 0 && fixed.temps == 0);
    auto [same, same_err] = mem_alloc_non_zeroed(a, 8, 64);
    CX_CHECK(test, !same_err && same == ptr && byteptr(same)[0] == 7);
    arena_deinit(fixed);

    AllocProbe probe{};
    RuntimeArena runtime{};
    arena_init(runtime, {probe_alloc, &probe}, 64);
    a = arena_allocator(runtime);
    CX_CHECK(test, runtime.head == null && probe.live == 0);
    auto [first, first_err] = mem_alloc(a, 32, 128);
    CX_REQUIRE(test, !first_err && uptr(first) % 128 == 0 && probe.live == 1);
    cast(byteptr, first)[31] = 9;
    outer = arena_temp_beg(runtime);
    auto [last, last_err] = mem_alloc(a, 160, 256);
    CX_REQUIRE(test, !last_err && uptr(last) % 256 == 0 && probe.live == 2);
    cast(byteptr, last)[0] = 17;
    inner = arena_temp_beg(runtime);
    auto [moved, move_err] = mem_resize(a, last, 160, 512, 256);
    CX_REQUIRE(test, !move_err && moved != last && probe.live == 3);
    CX_CHECK(test, byteptr(moved)[0] == 17 && byteptr(moved)[511] == 0);
    CX_REQUIRE(test, !arena_temp_end(inner) && probe.live == 2);

    probe.fail_free = true;
    CX_CHECK(test, arena_temp_end(outer) == Err_OpFail && probe.live == 2 && runtime.temps == 1);
    probe.fail_free = false;
    CX_REQUIRE(test, !arena_temp_end(outer) && probe.live == 1);
    CX_CHECK(test, byteptr(first)[31] == 9 && !mem_free_all(a).e1 && probe.live == 1);
    CX_CHECK(test, !arena_deinit(runtime) && probe.live == 0);
}

intern fn virtual_memory(TestState& test) noexce -> void
{
    isize page = cx::vm_page_size();
    auto [ptr, err] = vm_reserve(page * 2);
    CX_REQUIRE(test, !err && uptr(ptr) % uptr(page) == 0);
    {
        defer(CX_CHECK(test, !vm_release(ptr, page * 2)));
        CX_REQUIRE(test, !vm_commit(ptr, page * 2));
        auto bytes = byteptr(ptr);
        bytes[0] = 99;
        bytes[page] = 17;
        CX_REQUIRE(test, !vm_protect(ptr, page, none));
        CX_REQUIRE(test, !vm_protect(ptr, page, bit_set(VmProtect_Read)) && bytes[0] == 99);
        CX_REQUIRE(test, !vm_protect(ptr, page, bit_set(VmProtect_Read, VmProtect_Write)));
        bytes[0] = 77;
        CX_REQUIRE(test, !vm_decommit(ptr, page) && !vm_commit(ptr, page));
        CX_CHECK(test, bytes[0] == 0 && bytes[page] == 17);
    }

    VirtualArena arena{};
    CX_REQUIRE(test, !arena_init(arena, page * 5 - 1, page));
    defer(CX_CHECK(test, !arena_deinit(arena)));
    auto a = arena_allocator(arena);
    CX_CHECK(test, arena.committed == 0 && arena.reserved == page * 5);
    auto [first, first_err] = mem_alloc(a, 7, 1);
    CX_REQUIRE(test, !first_err && arena.committed == page);
    cast(byteptr, first)[0] = 4;
    auto temp = arena_temp_beg(arena);
    auto [large, large_err] = mem_alloc(a, 2 * page, page);
    CX_REQUIRE(test, !large_err && arena.committed >= 3 * page);
    cast(byteptr, large)[0] = 37;
    auto [rejected, reject_err] = mem_alloc(a, arena.reserved);
    CX_CHECK(test, rejected == null && reject_err == AllocErr_Exhausted);
    CX_REQUIRE(test, !arena_temp_end(temp) && !arena_trim(arena));
    CX_CHECK(test, arena.pos == 7 && arena.committed == page && byteptr(first)[0] == 4);
    auto [again, again_err] = mem_alloc_non_zeroed(a, 2 * page, page);
    CX_CHECK(test, !again_err && again == large && byteptr(again)[0] == 0);
}

struct WorkerCheck
{
    mutaptr main_arena;
    b32     passed;
};

intern fn check_worker(Context& ctx, mutaptr data) noexce -> void
{
    auto& check = *cast(WorkerCheck*, data);
    auto tmp = temp_allocator();
    auto [ptr, err] = cx_new<int>(ctx.temp_allocator);
    check.passed = tmp.data == ctx.temp_allocator.data && tmp.data != check.main_arena &&
                   !err && *ptr == 0;
}

struct TaskGate
{
    Mutex  mutex;
    Cond   cond;
    b32    entered;
    b32    open;
    isize  completed;
};

intern fn gated_task(Context&, mutaptr data) noexce -> void
{
    auto& gate = *cast(TaskGate*, data);
    mutex_lock(gate.mutex);
    gate.entered = true;
    cond_signal(gate.cond);
    while (!gate.open) {
        cond_wait(gate.cond, gate.mutex);
    }
    ++gate.completed;
    mutex_unlock(gate.mutex);
}

intern fn pools_and_thread_context(TestState& test) noexce -> void
{
    auto ctx = default_context();
    CX_CHECK(test, temp_arena().head == null && ctx.temp_allocator.data == temp_allocator().data);
    WorkerCheck check{ctx.temp_allocator.data, false};
    Thread one{};
    CX_REQUIRE(test, !thread_start(one, check_worker, &check));
    CX_REQUIRE(test, !thread_join(one));
    CX_CHECK(test, check.passed && temp_arena().head == null);

    RwMutex rw{};
    CX_REQUIRE(test, !rw_mutex_init(rw));
    rw_mutex_lock_shared(rw);
    rw_mutex_unlock_shared(rw);
    rw_mutex_lock(rw);
    rw_mutex_unlock(rw);
    rw_mutex_deinit(rw);

    ObjectPool<AlignedValue> objects{};
    CX_REQUIRE(test, !pool_init(objects));
    defer(CX_CHECK(test, !pool_deinit(objects)));
    auto [obj, err] = pool_get(objects);
    CX_REQUIRE(test, !err && uptr(obj) % 128 == 0 && obj->value == 0);
    obj->value = 25;
    pool_put(objects, obj);
    auto [reused, reuse_err] = pool_get(objects);
    CX_REQUIRE(test, !reuse_err);
    CX_CHECK(test, reused == obj && reused->value == 0);
    pool_put(objects, reused);

    TaskGate gate{};
    CX_REQUIRE(test, !mutex_init(gate.mutex));
    defer(mutex_deinit(gate.mutex));
    CX_REQUIRE(test, !cond_init(gate.cond));
    defer(cond_deinit(gate.cond));
    Thread workers[1]{};
    ThreadTask queue[1];
    ThreadPool pool{};
    CX_REQUIRE(test, !thread_pool_init(pool, slice(workers), slice(queue)));
    defer(CX_CHECK(test, !thread_pool_deinit(pool)));
    CX_REQUIRE(test, !thread_pool_submit(pool, {gated_task, &gate}));
    mutex_lock(gate.mutex);
    while (!gate.entered) {
        cond_wait(gate.cond, gate.mutex);
    }
    CX_CHECK(test, !thread_pool_submit(pool, {gated_task, &gate}));
    CX_CHECK(test, thread_pool_submit(pool, {gated_task, &gate}) == AllocErr_Exhausted);
    gate.open = true;
    cond_signal(gate.cond);
    mutex_unlock(gate.mutex);
    thread_pool_wait(pool);
    CX_CHECK(test, gate.completed == 2);
    CX_REQUIRE(test, !thread_pool_submit(pool, {gated_task, &gate}));
    CX_CHECK(test, !thread_pool_deinit(pool) && gate.completed == 3);
    CX_CHECK(test, !temp_allocator_deinit());
}

int main()
{
    TestState test{};
    test_run(test, "typed allocation and release", typed_allocation);
    test_run(test, "arena checkpoints", arena_checkpoints);
    test_run(test, "virtual memory", virtual_memory);
    test_run(test, "pools and thread context", pools_and_thread_context);
    return test_result(test);
}
