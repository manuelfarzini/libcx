/** @file libcx/mem/virtual_arena.hh **/

#ifndef CX_MEM_VIRTUAL_ARENA_HH
#define CX_MEM_VIRTUAL_ARENA_HH

#include "libcx/mem/allocator.hh"
#include "libcx/mem/arena_detail.hh"
#include "libcx/mem/arena_temp.hh"
#include "libcx/mem/virtual.hh"

namespace cx {
inline namespace mem {

/**
    A bump arena over one fixed virtual address reservation with incremental commit.
    @inv
    - `0 <= pos <= committed <= reserved`. The commit and reservation sizes are page multiples.
    @inf
    - Access to the stationary arena and its checkpoints is externally synchronized.
    - Bulk reset retains the reservation and pages. `arena_trim` can decommit the unused tail.
**/
struct VirtualArena
{
    byteptr  buf;
    isize    pos;
    isize    committed;
    isize    reserved;
    isize    page_size;
    isize    commit_step;
    isize    temps;
};

/**
    Reserves `size` [B] without committing pages. `step` [B] is the preferred minimum chunk.
    @req
    - `arena` does not already own a reservation.
**/
fn arena_init(VirtualArena& arena, isize size, isize step = 64 * 1024) noexce -> ErrorCode
{
    isize page = vm_page_size();
    if (size <= 0 || step <= 0 || size > ISIZE_MAX - (page - 1)) {
        return Err_InvalidArg;
    }
    isize reserved = (size + page - 1) / page * page;
    auto [ptr, err] = vm_reserve(reserved)
        or_return err;
    arena = {byteptr(ptr), 0, 0, reserved, page, cx_min2(step, reserved), 0};
    return none;
}

/**
    Releases the reservation.
    @req
    - The arena has no active checkpoints.
**/
fn arena_deinit(VirtualArena& arena) noexce -> ErrorCode
{
    cx_assert(arena.temps == 0);
    if (arena.buf != null) {
        auto err = vm_release(arena.buf, arena.reserved)
            or_return err;
    }
    arena = {};
    return none;
}

fn _virtual_arena_commit(VirtualArena& arena, isize end) noexce -> ErrorCode
{
    if (end <= arena.committed) {
        return none;
    }
    isize extra = cx_max3(end - arena.committed, arena.commit_step, arena.committed / 2);
    isize target = arena.committed + cx_min2(extra, arena.reserved - arena.committed);
    target = ((target - 1) / arena.page_size + 1) * arena.page_size;
    auto err = vm_commit(arena.buf + arena.committed, target - arena.committed)
        or_return err;
    arena.committed = target;
    return none;
}

/**
    Decommits whole unused pages above `max(pos, keep)`.
    @req
    - `keep` [B] is nonnegative and the arena has no active checkpoints.
**/
fn arena_trim(VirtualArena& arena, isize keep = 0) noexce -> ErrorCode
{
    cx_assert(keep >= 0 && arena.temps == 0);
    isize end = cx_max2(keep, arena.pos);
    if (end >= arena.committed) {
        return none;
    }
    isize page = arena.page_size;
    isize target = end == 0 ? 0 : ((end - 1) / page + 1) * page;
    if (target != arena.committed) {
        auto err = vm_decommit(arena.buf + target, arena.committed - target)
            or_return err;
        arena.committed = target;
    }
    return none;
}

fn _virtual_arena_alloc(
    VirtualArena& arena, isize size, isize align, isize zero_from
) noexce -> Res<mutaptr, ErrorCode> {
    isize off = _arena_offset(arena.buf, arena.pos, arena.reserved, size, align);
    if (off < 0) {
        return {null, AllocErr_Exhausted};
    }
    auto err = _virtual_arena_commit(arena, off + size)
        or_return {null, err};
    auto ptr = arena.buf + off;
    if (zero_from < size) {
        ::memset(ptr + zero_from, 0, usize(size - zero_from));
    }
    arena.pos = off + size;
    return {ptr, none};
}

fn _virtual_arena_proc(
    mutaptr data, AllocMode mode, isize size, isize align, mutaptr old, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& arena = *cast(VirtualArena*, data);
    switch (mode) {
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
            return _virtual_arena_alloc(arena, size, align, mode == AllocMode_Alloc ? 0 : size);
        case AllocMode_QueryFeatures:
            *cast(BitSet<AllocMode>*, old) = ARENA_ALLOC_MODES;
            return {null, none};
        case AllocMode_QueryInfo:
        case AllocMode_Free:
            return {null, AllocErr_InvalidMode};
        case AllocMode_FreeAll:
            cx_assert(arena.temps == 0);
            arena.pos = 0;
            return {null, none};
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
        isize off = _arena_last_offset(arena.buf, arena.pos, old, old_size);
        if (off >= 0 && size <= arena.reserved - off) {
            auto err = _virtual_arena_commit(arena, off + size)
                or_return {old, err};
            if (mode == AllocMode_Resize) {
                err = mem_zero(byteptr(old) + old_size, size - old_size)
                    or_return {old, err};
            }
            arena.pos = off + size;
            return {old, none};
        }
    }
    auto [ptr, err] = _virtual_arena_alloc(
        arena, size, align, mode == AllocMode_Resize ? old_size : size
    ) or_return {old, err};
    mem_copy(ptr, old, cx_min2(size, old_size));
    return {ptr, none};
}

inln fn arena_allocator(VirtualArena& arena) noexce -> Allocator
{
    return {_virtual_arena_proc, &arena};
}

fn _virtual_arena_rewind(mutaptr data, mutaptr, isize pos) noexce -> ErrorCode
{
    auto& arena = *cast(VirtualArena*, data);
    arena.pos = pos;
    return none;
}

nodisc fn arena_temp_beg(VirtualArena& arena) noexce -> ArenaTemp
{
    return {_virtual_arena_rewind, &arena, null, arena.pos, &arena.temps, ++arena.temps};
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_VIRTUAL_ARENA_HH
