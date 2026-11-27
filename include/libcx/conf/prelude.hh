/** @file conf/prelude.hh **/

#ifndef CX_CONF_PRELUDE_HH
#define CX_CONF_PRELUDE_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"

namespace cx {

template<usize bit>
odef cons usize BIT = 1ull << bit;

using ErrorCode = i32;
odef cons ErrorCode Err_OpFail = 1;
odef cons ErrorCode Err_NullPtr = 2;
odef cons ErrorCode Err_InvalidArg = 3;
odef cons ErrorCode AllocErr_Exhausted = 4;
odef cons ErrorCode AllocErr_InvalidMode = 5;

}       // namespace cx

#endif  // CX_CONF_PRELUDE_HH
