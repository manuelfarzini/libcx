# Memory, context, and threading

Include `libcx/libcx.hh` for the foundation, or the specific module headers
under `libcx/mem`, `libcx/arr`, and `libcx/thread`.

## Allocation and lifetime

`Allocator` is a procedure plus a data pointer. `default_allocator()` currently
returns `heap_allocator()`. Allocation and growth zero new bytes by default
unless the caller passes `AllocFlag_None`. Zeroing bytes does not run C++
initializers, and zero is not a valid representation for every passive type.
Use `init_value`, `init_args`, or the other explicit initialization procedures
when needed. The allocation procedures neither acquire nested resources nor
destroy any objects on release.

| Procedure | Contract |
| --- | --- |
| `cx_new<T>(a)` | Allocates aligned storage for one passive `T`. |
| `cx_make<Slice<T>>(len, a)` | Allocates storage and returns a slice covering it. |
| `cx_make<DynamicArray<T>>(len, cap, a)` | Allocates exactly `cap` elements and records `len`. The same forms work for `MultiArray`. Omit `cap` to use `len`. |
| `cx_free(ptr, a)` | Releases raw storage without supplying an extent. |
| `cx_delete(value, a)` | Releases the whole allocation described by an owned slice or exactly sized string. For dynamic and multi-arrays, omit `a` because the descriptor stores it. The passed descriptor is not reset. |

`mem_free(a, ptr)` dispatches `AllocMode_Free` with zero size, alignment, and
old extent. `mem_free_size(a, ptr, extent)` sets only the old extent. Both
accept null without dispatching. Supply the exact allocation extent [B], not
the live element count or shortened view. For example, only use sized string
release on an exactly sized clone or when you independently know the extent.
When an allocator rejects a release, the caller retains ownership.

```cpp
struct Point { i32 x = 3; i32 y = 4; };

auto a = cx::default_allocator();
auto [point, err] = cx::cx_new<Point>(a);
if (!err) {
    cx::init_value<Point>(point, 1);  // Copies Point{}, rather than zeroing.
    // Use point.
    err = cx::cx_free(point, a);
}
```

The older `make<T>(cap, a)` for `DynamicArray` still starts with zero length
and allocates at least 16 elements. `reserve` can grow beyond the request:
normally it doubles small capacities and adds one quarter starting at
512 KiB. Multi-array growth uses the combined row element sizes. Changing
length never shrinks capacity automatically. Use `shrink` explicitly and
check its allocator-dependent result.

## Arenas and temporary memory

| Type | Backing and limits |
| --- | --- |
| `Arena` (`mem/arena.hh`) | Borrows a `Slice<u8>` and bumps within it. Reset or deinitialization never releases the buffer. |
| `RuntimeArena` (`mem/runtime_arena.hh`) | Lazily allocates linked blocks through a backing allocator that supports sized release. Growth does not move older allocations. Reset retains the oldest block. |
| `VirtualArena` (`mem/virtual_arena.hh`) | Reserves one fixed address range and commits pages as needed. `arena_trim` decommits unused whole pages and `arena_deinit` releases the reservation. |

All three supply `arena_allocator(arena)` and support bulk reset via
`mem_free_all`. Individual release is unsupported. While an allocator is in
use, keep its arena at a stable address and synchronize concurrent access
externally.

`ArenaTemp` is a separate checkpoint token. `arena_temp_beg(arena)` takes a
snapshot. `arena_temp_end(token)` rolls back allocations made after it, while
`arena_temp_ignore(token)` keeps them. Finish tokens in reverse order. Do not
reset, relocate, or deinitialize an arena with active checkpoints.

```cpp
align_as(64) u8 backing[4096];
cx::Arena arena{};
cx::arena_init(arena, cx::slice(backing));
auto scratch = cx::arena_temp_beg(arena);
auto [bytes, err] = cx::cx_make<cx::Slice<u8>>(128, cx::arena_allocator(arena));
if (!err) {
    // Use bytes only until the checkpoint ends.
}
cx::arena_temp_end(scratch);
cx::arena_deinit(arena);
```

`mem/virtual.hh` also exposes reserve, commit, decommit, protect, and release
directly. Subranges supplied to commit, decommit, and protect must consist of
whole pages in a live reservation. Decommit preserves the addresses but
discards their contents. The next commit provides zeroed pages.

## Context, threads, and pools

Pass `Context` explicitly. `default_context()` supplies the default allocator
and the calling thread's temporary arena. There is one lazy `RuntimeArena`
per thread. `temp_arena()` lets the calling thread checkpoint it directly.
Do not pass its allocator to another thread. `thread_start` gives the
callback its own context and releases that thread's temporary arena when the
callback exits. The main thread and threads started outside libcx can release
their blocks with `temp_allocator_deinit()`.

`thread/thread.hh` provides native start, join, and yield. Initialize and
deinitialize the mutexes, read/write locks, and condition variables in
`thread/sync.hh` explicitly, and keep them at stable addresses while live.
`ThreadPool` uses caller-owned worker records and bounded FIFO storage.
`thread_pool_submit` reports a full queue instead of allocating or blocking.
Deinitialization drains queued work and joins the workers.

`MemoryPool` provides synchronized fixed-size raw slots. `ObjectPool<T>`
gives the same slots a passive type without running constructors or
destructors. Both reuse returned slots and keep their addresses stable as
the pool grows. Return outstanding slots before destroying the pool.

## Odin implementation references

The implementation was checked against the local `odin__novers` sources:

| Area | Reference and libcx decision |
| --- | --- |
| Allocation | `base/runtime/internal.odin`, `core_builtin.odin`, and `core_builtin_soa.odin`: separate Odin's raw `free` from descriptor-based `delete` and use the sized dispatch when the exact extent is available. libcx keeps its existing heap paths and one allocation mode with a zeroing flag, rather than separate zeroed and nonzeroed modes. Multi-arrays retain the extent in their local row layout and use sized release even though Odin's SOA delete uses unsized `free`. |
| Arenas and VM | `core/mem/allocators.odin`, `base/runtime/default_temp_allocator_arena.odin`, `core/mem/virtual/{virtual,virtual_posix,virtual_darwin,virtual_linux,virtual_windows,arena}.odin`, and `src/common_memory.cpp`: borrowed bumps, linked runtime blocks, and page-backed bumps use separate representations. libcx implements the static reservation variant of the virtual arena and leaves synchronization to the caller. POSIX decommit replaces the reserved pages with a fresh inaccessible anonymous mapping rather than relying on lazy `MADV_FREE` reclamation. |
| Context and synchronization | `base/runtime/{core,core_builtin,default_temporary_allocator}.odin`, `src/llvm_backend_proc.cpp`, `src/threading.cpp`, and `core/{sync/primitives,thread/thread_unix,thread/thread_windows}.odin`: one thread-local temporary arena and a native entry trampoline. libcx passes `Context` explicitly and uses pthread synchronization on POSIX instead of implementing Odin's futex primitives. Windows uses native SRW locks and condition variables. |
| Pools | `core/container/pool/pool.odin` and `pool_arena_{virtual,others}.odin` use a mutex-protected free list and arena storage. libcx stores free links in returned slots instead of requiring a field on `T`, and uses smaller lazy runtime-backed blocks. `core/thread/thread_pool.odin` and `src/thread_pool.cpp` informed the worker loop and drain operation. libcx uses a caller-sized FIFO without work stealing, cancellation, or a completed-task queue. |
| Arrays and strings | `base/runtime/dynamic_array_internal.odin`, `core_builtin.odin`, `core.odin`, `core/strings/{strings,builder}.odin`: resize uses byte extents derived from capacity. Strings are pointer/length descriptors. libcx switches to slower array growth at a measured threshold and distinguishes exactly sized string clones from grown formatter results. |

The local reference tests included `tests/core/mem/test_mem_dynamic_arena.odin`,
`test_mem_virtual_arena.odin`, `tests/core/thread/test_core_thread.odin`, and
`tests/internal/test_dynamic_array.odin`; the runtime memory benchmark harness
is in `tests/benchmark/runtime/benchmark_runtime.odin`. The libcx capacity
measurements and reproduction command are in [bench/README.md](bench/README.md).
