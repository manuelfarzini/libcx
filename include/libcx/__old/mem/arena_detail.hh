/** @file libcx/mem/arena_detail.hh **/

#ifndef CX_MEM_ARENA_DETAIL_HH
#define CX_MEM_ARENA_DETAIL_HH

#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"

namespace cx {
inline namespace mem {

inln fn _arena_offset(byteptr buf, isize pos, isize cap, isize size, isize align) noexce -> isize
{
    uptr mask = uptr(align - 1);
    isize padding = isize((uptr(0) - (uptr(buf) + uptr(pos))) & mask);
    isize room = cap - pos;
    return padding <= room && size <= room - padding ? pos + padding : -1;
}

inln fn _arena_is_aligned(mutaptr ptr, isize align) noexce -> b32
{
    return (uptr(ptr) & uptr(align - 1)) == 0;
}

inln fn _arena_last_offset(byteptr buf, isize pos, mutaptr ptr, isize size) noexce -> isize
{
    return size <= pos && uptr(ptr) == uptr(buf) + uptr(pos - size) ? pos - size : -1;
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ARENA_DETAIL_HH
