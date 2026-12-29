/** @file libcx/mem/pool.hh **/

#ifndef CX_MEM_POOL_HH
#define CX_MEM_POOL_HH

#include "libcx/mem/runtime_arena.hh"
#include "libcx/thread/sync.hh"

namespace cx {
inline namespace mem {

/**
    A synchronized pool of fixed-size raw slots with stable addresses.
    @inf
    - When a slot is returned, the pool reuses its first bytes for the free list.
    - Do not move or copy a live pool. Initialize and deinitialize it without concurrent use.
    - Return all checked-out slots before deinitialization. No values are destroyed.
**/
struct MemoryPool
{
    RuntimeArena  arena;
    Mutex         mutex;
    mutaptr       ready;
    isize         size;
    isize         align;
    isize         outstanding;
};

template<PassiveType T>
struct ObjectPool
{
    MemoryPool slots;
};

fn pool_init(
    MemoryPool& pool, isize size, isize align, Allocator a = default_allocator()
) noexce -> ErrorCode {
    if (size <= 0 || align <= 0 || (align & (align - 1)) != 0) {
        return Err_InvalidArg;
    }
    auto err = mutex_init(pool.mutex)
        or_return err;
    // Each ordinary block should hold several slots without eagerly reserving 4 MiB.
    arena_init(pool.arena, a, 64 * 1024);
    pool.ready = null;
    pool.size = size;
    pool.align = align;
    pool.outstanding = 0;
    return none;
}

/** Releases backing blocks. If release fails, retry deinitialization before using the pool. **/
fn pool_deinit(MemoryPool& pool) noexce -> ErrorCode
{
    cx_assert(pool.outstanding == 0);
    // Deinitialization can partially release backing blocks. Do not reuse the free list.
    pool.ready = null;
    auto err = arena_deinit(pool.arena)
        or_return err;
    mutex_deinit(pool.mutex);
    pool = {};
    return none;
}

fn pool_get_non_zeroed(MemoryPool& pool) noexce -> Res<mutaptr, ErrorCode>
{
    mutex_lock(pool.mutex);
    auto ptr = pool.ready;
    if (ptr == null) {
        auto [slot, err] = mem_alloc_non_zeroed(
            arena_allocator(pool.arena), cx_max2(pool.size, PTR_SIZE), pool.align
        );
        if (err) {
            mutex_unlock(pool.mutex);
            return {null, err};
        }
        ptr = slot;
    } else {
        mem_copy(&pool.ready, ptr, PTR_SIZE);
    }
    ++pool.outstanding;
    mutex_unlock(pool.mutex);
    return {ptr, none};
}

fn pool_get(MemoryPool& pool) noexce -> Res<mutaptr, ErrorCode>
{
    auto [ptr, err] = pool_get_non_zeroed(pool) or_return {null, err};
    ::memset(ptr, 0, usize(pool.size));
    return {ptr, none};
}

/** Returns a checked-out slot to its originating pool without destroying its contents. **/
fn pool_put(MemoryPool& pool, mutaptr ptr) noexce -> void
{
    mutex_lock(pool.mutex);
    cx_assert(ptr != null && pool.outstanding > 0);
    mem_copy(ptr, &pool.ready, PTR_SIZE);
    pool.ready = ptr;
    --pool.outstanding;
    mutex_unlock(pool.mutex);
}

template<PassiveType T>
inln fn pool_init(ObjectPool<T>& pool, Allocator a = default_allocator()) noexce -> ErrorCode
{
    return pool_init(pool.slots, size_of(T), align_of(T), a);
}

template<PassiveType T>
inln fn pool_deinit(ObjectPool<T>& pool) noexce -> ErrorCode
{
    return pool_deinit(pool.slots);
}

template<PassiveType T>
fn pool_get(ObjectPool<T>& pool) noexce -> Res<T*, ErrorCode>
{
    auto [ptr, err] = pool_get(pool.slots) or_return {null, err};
    return {cast(T*, ::memmove(ptr, ptr, sizeof(T))), none};
}

template<PassiveType T>
fn pool_get_non_zeroed(ObjectPool<T>& pool) noexce -> Res<T*, ErrorCode>
{
    auto [ptr, err] = pool_get_non_zeroed(pool.slots) or_return {null, err};
    return {cast(T*, ::memmove(ptr, ptr, sizeof(T))), none};
}

template<PassiveType T>
inln fn pool_put(ObjectPool<T>& pool, T* ptr) noexce -> void
{
    pool_put(pool.slots, mutaptr(ptr));
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_POOL_HH
