/** @file libcx/base/alloc_mode.hh **/

#ifndef CX_BASE_ALLOC_MODE_HH
#define CX_BASE_ALLOC_MODE_HH

#include "libcx/base/bit_set.hh"

namespace cx {

enum AllocMode : u8
{
    AllocMode_Alloc = 0,
    AllocMode_Free,
    AllocMode_FreeAll,
    AllocMode_Resize,
    AllocMode_QueryFeatures,
    AllocMode_QueryInfo,
    AllocMode_AllocNonZeroed,
    AllocMode_ResizeNonZeroed,
};

static_assert(bit_set_of(AllocMode_ResizeNonZeroed).bits != 0);

odef cons auto HEAP_ALLOC_MODES = bit_set_of(
    AllocMode_Alloc, AllocMode_AllocNonZeroed, AllocMode_Free,
    AllocMode_Resize, AllocMode_ResizeNonZeroed, AllocMode_QueryFeatures
);
odef cons auto ARENA_ALLOC_MODES = bit_set_of(
    AllocMode_Alloc, AllocMode_AllocNonZeroed, AllocMode_FreeAll,
    AllocMode_Resize, AllocMode_ResizeNonZeroed, AllocMode_QueryFeatures
);

}       // namespace cx
#endif  // CX_BASE_ALLOC_MODE_HH
