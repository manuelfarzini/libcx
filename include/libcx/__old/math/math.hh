/** @file libcx/math/math.hh **/

#ifndef CX_MATH_MATH_HH
#define CX_MATH_MATH_HH

#include "libcx/conf.hh"
#include "libcx/uti/typeseq.hh"

namespace cx {
inline namespace math {

/**
    Returns the greatest of the supplied values.
    @par
    - `Head`: the value type.
    - `Rest`: the types of the remaining values.
    @arg
    - `head`: the first value.
    - `rest`: the remaining values.
    @ret
    - The greatest supplied value.
**/
template<typename Head, typename... Rest>
inln cons fn max(Head head, Rest... rest) noexce -> Head
    with (va_size(Rest) > 0 && va_is_homo<Head, Rest...> && size_of(Head) <= 8)
{
    Head max = head;
    ((max = max < rest ? rest : max), ...);
    return max;
}

/**
    Returns a reference to the greatest of the supplied values.
    @par
    - `Head`: the value type.
    - `Rest`: the types of the remaining values.
    @arg
    - `head`: the first value.
    - `rest`: the remaining values.
    @ret
    - A mutable reference to the greatest supplied value.
    @inf
    - The arguments are compared without copying their values.
**/
template<typename Head, typename... Rest>
inln cons fn max(Head& head, Rest&... rest) noexce -> Head&
    with (va_size(Rest) > 0 && va_is_homo<Head, Rest...> && size_of(Head) > 8)
{
    Head const* max = &head;
    ((max = *max < rest ? &rest : max), ...);
    return *max;
}

}       // namespace math
}       // namespace cx
#endif  // CX_MATH_MATH_HH
