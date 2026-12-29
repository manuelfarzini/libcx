/** @file conf/prelude.hh **/

#ifndef CX_CONF_PRELUDE_HH
#define CX_CONF_PRELUDE_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"

namespace cx {

// The legacy modules share one error domain, including the I/O callbacks.
enum ErrorCode : i32
{
    ErrorCode_None        = 0,
    Err_OpFail            = 1,
    Err_NullPtr           = 2,
    Err_InvalidArg        = 3,
    AllocErr_Exhausted    = 4,
    AllocErr_InvalidMode  = 5,
    IoErr_Unsupported     = 6,
    IoErr_NotFound        = 7,
    IoErr_AlreadyExists   = 8,
    IoErr_Permission      = 9,
    IoErr_WouldBlock      = 10,
    IoErr_NoSpace         = 11,
    IoErr_InvalidHandle   = 12,
    IoErr_BrokenPipe      = 13,
    IoErr_Interrupted     = 14,
    IoErr_EndOfStream     = 15,
    IoErr_NoProgress      = 16,
};

}       // namespace cx

#endif  // CX_CONF_PRELUDE_HH
