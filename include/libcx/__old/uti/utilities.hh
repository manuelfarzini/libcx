/** @file libcx/uti/utilities.hh **/

#ifndef CX_UTI_UTILITIES_HH
#define CX_UTI_UTILITIES_HH

#include "libcx/uti/ownership.hh"
#include "libcx/uti/defer.hh"
#include "libcx/uti/iterator.hh"
#include "libcx/uti/sfinae.hh"
#include "libcx/uti/members.hh"
#include "libcx/uti/container.hh"
#include "libcx/uti/compare.hh"
#include "libcx/uti/rvalue.hh"
#include "libcx/uti/typeseq.hh"

namespace cx {
inline namespace uti {

/**
    Determines whether `x` is a positive power of two.
    @arg
    - `x`: the integer to test.
    @ret
    - `true` if `x` is positive and has exactly one bit set.
    - `false` otherwise.
**/
inln cons fn is_power_of_two(isize const x) noexce -> b32
{
    return !(x <= 0) && !(x & (x - 1));
}

/**
    Determines whether the compile-time value `x` is a power of two.
    @par
    - `x`: the integer value to test.
    @ret
    - `true` if `x` is a positive power of two and `false` otherwise.
**/
template<isize x> proposition is_power2 = is_power_of_two(x);

}       // namespace uti
}       // namespace cx
#endif  // CX_UTI_UTILITIES_HH
