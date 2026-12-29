/** @file libcx/mem/arena_temp.hh **/

#ifndef CX_MEM_ARENA_TEMP_HH
#define CX_MEM_ARENA_TEMP_HH

#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"

namespace cx {
inline namespace mem {

/**
    A standalone checkpoint of an arena's allocation position.
    @inf
    - Finish active checkpoints on a given arena in reverse order. Do not copy an active
      token, relocate its arena or perform a bulk reset while the token is active.
    - Ending invalidates allocations and any extended allocation tails made since begin.
      It does not restore bytes edited in earlier allocations.
**/
struct ArenaTemp
{
    proc (*rewind)(mutaptr, mutaptr, isize) noexce -> ErrorCode;
    mutaptr  arena;
    mutaptr  block;
    isize    pos;
    isize*   depth;
    isize    level;
};

/**
    Rolls back the checkpoint.
    @inf
    - If releasing a block fails, blocks already released stay released. The checkpoint
      remains active and may be ended again to continue the rollback.
**/
fn arena_temp_end(ArenaTemp& temp) noexce -> ErrorCode
{
    if (temp.arena == null) {
        return none;
    }
    cx_assert(*temp.depth == temp.level);
    auto err = temp.rewind(temp.arena, temp.block, temp.pos)
        or_return err;
    --*temp.depth;
    temp = {};
    return none;
}

/** Consumes the checkpoint without rolling back allocations. **/
fn arena_temp_ignore(ArenaTemp& temp) noexce -> void
{
    if (temp.arena != null) {
        cx_assert(*temp.depth == temp.level);
        --*temp.depth;
        temp = {};
    }
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ARENA_TEMP_HH
