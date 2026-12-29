/** @file libcx/mem/arena.hh **/

#ifndef CX_MEM_ARENA_HH
#define CX_MEM_ARENA_HH

#include "libcx/arr/slice.hh"
#include "libcx/mem/allocator.hh"
#include "libcx/mem/arena_detail.hh"
#include "libcx/mem/arena_temp.hh"

namespace cx {
inline namespace mem {

/**
    A bump allocator borrowing a fixed buffer. It does not free individual allocations.
    @inv
    - `0 <= pos <= cap`. The buffer and stationary arena outlive their allocations.
    @inf
    - Access to the arena and its checkpoints is externally synchronized.
**/
struct Arena
{
    byteptr  buf;
    isize    cap;
    isize    pos;
    isize    temps;
};

inln fn arena_init(Arena& arena, Slice<u8> buf) noexce -> void
{
    arena = {buf.ptr, buf.len, 0, 0};
}

/**
    Stops borrowing the backing buffer.
    @req
    - The arena has no active checkpoints.
**/
inln fn arena_deinit(Arena& arena) noexce -> void
{
    cx_assert(arena.temps == 0);
    arena = {};
}

fn _arena_alloc(
    Arena& arena, isize size, isize align, isize zero_from
) noexce -> Res<mutaptr, ErrorCode> {
    isize off = _arena_offset(arena.buf, arena.pos, arena.cap, size, align);
    if (off < 0) {
        return {null, AllocErr_Exhausted};
    }
    auto ptr = arena.buf + off;
    if (zero_from < size) {
        auto err = mem_zero(ptr + zero_from, size - zero_from)
            or_return {null, err};
    }
    arena.pos = off + size;
    return {ptr, none};
}

fn _arena_allocator_proc(
    mutaptr data, AllocMode mode, isize size, isize align, mutaptr old, isize old_size
) noexce -> Res<mutaptr, ErrorCode> {
    auto& arena = *cast(Arena*, data);
    switch (mode) {
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
            return _arena_alloc(arena, size, align, mode == AllocMode_Alloc ? 0 : size);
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
        isize off = _arena_last_offset(arena.buf, arena.pos, old, old_size);
        if (off >= 0 && size <= arena.cap - off) {
            if (size > old_size && mode == AllocMode_Resize) {
                auto err = mem_zero(byteptr(old) + old_size, size - old_size)
                    or_return {old, err};
            }
            if (size >= old_size || arena.temps == 0) {
                arena.pos = off + size;
            }
            return {old, none};
        }
        if (size <= old_size) {
            return {old, none};
        }
    }
    auto [ptr, err] = _arena_alloc(arena, size, align, mode == AllocMode_Resize ? old_size : size)
        or_return {old, err};
    mem_copy(ptr, old, cx_min2(size, old_size));
    return {ptr, none};
}

inln fn arena_allocator(Arena& arena) noexce -> Allocator
{
    return {_arena_allocator_proc, &arena};
}

fn _arena_rewind(mutaptr data, mutaptr, isize pos) noexce -> ErrorCode
{
    auto& arena = *cast(Arena*, data);
    arena.pos = pos;
    return none;
}

nodisc fn arena_temp_beg(Arena& arena) noexce -> ArenaTemp
{
    return {_arena_rewind, &arena, null, arena.pos, &arena.temps, ++arena.temps};
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ARENA_HH
