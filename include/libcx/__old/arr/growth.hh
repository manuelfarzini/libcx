/** @file libcx/arr/growth.hh **/

#ifndef CX_ARR_GROWTH_HH
#define CX_ARR_GROWTH_HH

#include "libcx/conf/macro.hh"

namespace cx {
inline namespace arr {

odef cons isize ARRAY_GROWTH_THRESHOLD = 512 * 1024;

cons fn _array_grown_capacity(
    isize cap, isize required, isize limit, isize stride, isize threshold = ARRAY_GROWTH_THRESHOLD
) noexce -> isize {
    isize step = cap <= (threshold - 1) / stride ? cap : cap / 4;
    if (step > limit - cap) {
        return required;
    }
    return cx_max2(cap + step, required);
}

}       // namespace arr
}       // namespace cx
#endif  // CX_ARR_GROWTH_HH
