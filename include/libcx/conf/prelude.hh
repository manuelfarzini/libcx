/** @file conf/prelude.hh **/

#ifndef CX_CONF_PRELUDE_HH
#define CX_CONF_PRELUDE_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"

namespace cx {

template<usize bit>
onedef cons usize BIT = 1ull << bit;

using ErrorCode = i32;
onedef cons ErrorCode Err_OpFail = 1;
onedef cons ErrorCode Err_NullPtr = 2;
onedef cons ErrorCode Err_InvalidArg = 3;
onedef cons ErrorCode AllocErr_Exhausted = 4;
onedef cons ErrorCode AllocErr_InvalidMode = 5;

}       // namespace cx

#endif  // CX_CONF_PRELUDE_HH
