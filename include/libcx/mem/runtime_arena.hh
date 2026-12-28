/** @file libcx/mem/runtime_arena.hh **/

#ifndef CX_MEM_RUNTIME_ARENA_HH
#define CX_MEM_RUNTIME_ARENA_HH

#include "libcx/mem/allocator.hh"
#include "libcx/mem/arena_detail.hh"
#include "libcx/mem/arena_temp.hh"
#include "libcx/mem/pointer.hh"

namespace cx {
inline namespace mem {

odef cons isize RUNTIME_ARENA_BLOCK_SIZE = 4 * 1024 * 1024;

struct RuntimeArenaBlock
{
    RuntimeArenaBlock*  prev;
    byteptr             buf;
    isize               cap;
    isize               pos;
    isize               extent;
};

/**
    A lazy, linked-block arena with stable allocation addresses as it grows.
    @inv
    - The backing allocator supports sized release and outlives the arena.
    @inf
    - Zero initialization uses `default_allocator()` on first use. Bulk reset retains the
      oldest block for reuse. Explicit deinitialization releases all blocks.
    - Access to the stationary arena and its checkpoints is externally synchronized.
**/
struct RuntimeArena
{
    Allocator           backing;
    RuntimeArenaBlock*  head;
    isize               block_size;
    isize               temps;
};

/**
    Sets the backing allocator and minimum block size without allocating any storage.
    @req
    - `arena` has no blocks or active checkpoints and `block_size` [B] is positive.
**/
fn arena_init(
    RuntimeArena& arena,
    Allocator     backing     = default_allocator(),
    isize         block_size  = RUNTIME_ARENA_BLOCK_SIZE
) noexce -> void {
    cx_assert(block_size > 0);
    arena = {backing, null, block_size, 0};
}

fn _runtime_arena_pop(RuntimeArena& arena) noexce -> ErrorCode
{
    auto block = arena.head;
    auto prev = block->prev;
    auto err = mem_free_size(arena.backing, block, block->extent).e1
        or_return err;
    arena.head = prev;
    return none;
}

/**
    Releases all blocks. If release fails, the unreleased blocks remain in `arena`.
    @req
    - The arena has no active checkpoints.
**/
fn arena_deinit(RuntimeArena& arena) noexce -> ErrorCode
{
    cx_assert(arena.temps == 0);
    while (arena.head != null) {
        auto err = _runtime_arena_pop(arena)
            or_return err;
    }
    arena = {};
    return none;
}

fn _runtime_arena_alloc(
    RuntimeArena& arena, isize size, isize align, isize zero_from
) noexce -> Res<mutaptr, ErrorCode> {
    auto block = arena.head;
    isize off = block != null ? _arena_offset(block->buf, block->pos, block->cap, size, align) : -1;
    if (off < 0) {
        isize block_align = cx_max3(align, DEF_ALIGN, align_of(RuntimeArenaBlock));
        isize prefix = align_up(size_of(RuntimeArenaBlock), block_align);
        isize min_size = arena.block_size != 0 ? arena.block_size : RUNTIME_ARENA_BLOCK_SIZE;
        isize cap = cx_max2(size, min_size);
        if (cap > ISIZE_MAX - prefix) {
            return {null, AllocErr_Exhausted};
        }
        Allocator backing = arena.backing.call != null ? arena.backing : default_allocator();
        isize extent = prefix + cap;
        auto [storage, err] = mem_alloc_non_zeroed(backing, extent, block_align)
            or_return {null, err};
        RuntimeArenaBlock value{block, byteptr(storage) + prefix, cap, 0, extent};
        block = cast(RuntimeArenaBlock*, ::memcpy(storage, &value, sizeof(value)));
        arena.backing = backing;
        arena.head = block;
        off = 0;
    }
    auto ptr = block->buf + off;
    if (zero_from < size) {
        ::memset(ptr + zero_from, 0, usize(size - zero_from));
    }
    block->pos = off + size;
    return {ptr, none};
}

fn _runtime_arena_reset(RuntimeArena& arena) noexce -> ErrorCode
{
    while (arena.head != null && arena.head->prev != null) {
        auto err = _runtime_arena_pop(arena)
            or_return err;
    }
    if (arena.head != null) {
        arena.head->pos = 0;
    }
    return none;
}

fn _runtime_arena_proc(
    mutaptr data, AllocMode mode, isize size, isize align, mutaptr old, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& arena = *cast(RuntimeArena*, data);
    switch (mode) {
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
            return _runtime_arena_alloc(arena, size, align, mode == AllocMode_Alloc ? 0 : size);
        case AllocMode_QueryFeatures:
            *cast(BitSet<AllocMode>*, old) = ARENA_ALLOC_MODES;
            return {null, none};
        case AllocMode_QueryInfo:
        case AllocMode_Free:
            return {null, AllocErr_InvalidMode};
        case AllocMode_FreeAll:
            cx_assert(arena.temps == 0);
            return {null, _runtime_arena_reset(arena)};
        case AllocMode_Resize:
        case AllocMode_ResizeNonZeroed:
            break;
    }
    if (size <= 0 || old_size < 0) {
        return {old, Err_InvalidArg};
    }
    if (_arena_is_aligned(old, align)) {
        if (size <= old_size) {
            return {old, none};
        }
        auto block = arena.head;
        if (block != null) {
            isize off = _arena_last_offset(block->buf, block->pos, old, old_size);
            if (off >= 0 && size <= block->cap - off) {
                if (mode == AllocMode_Resize) {
                    auto err = mem_zero(byteptr(old) + old_size, size - old_size)
                        or_return {old, err};
                }
                block->pos = off + size;
                return {old, none};
            }
        }
    }
    auto [ptr, err] = _runtime_arena_alloc(
        arena, size, align, mode == AllocMode_Resize ? old_size : size
    ) or_return {old, err};
    mem_copy(ptr, old, cx_min2(size, old_size));
    return {ptr, none};
}

inln fn arena_allocator(RuntimeArena& arena) noexce -> Allocator
{
    return {_runtime_arena_proc, &arena};
}

fn _runtime_arena_rewind(mutaptr data, mutaptr block, isize pos) noexce -> ErrorCode
{
    auto& arena = *cast(RuntimeArena*, data);
    if (block == null) {
        return _runtime_arena_reset(arena);
    }
    while (arena.head != block) {
        auto err = _runtime_arena_pop(arena)
            or_return err;
    }
    arena.head->pos = pos;
    return none;
}

nodisc fn arena_temp_beg(RuntimeArena& arena) noexce -> ArenaTemp
{
    isize pos = arena.head != null ? arena.head->pos : 0;
    return {_runtime_arena_rewind, &arena, arena.head, pos, &arena.temps, ++arena.temps};
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_RUNTIME_ARENA_HH
