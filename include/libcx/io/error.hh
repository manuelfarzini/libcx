/** @file libcx/io/error.hh **/

#ifndef CX_IO_ERROR_HH
#define CX_IO_ERROR_HH

#include "libcx/conf/prelude.hh"

namespace cx {
inline namespace io {

onedef cons ErrorCode IoErr_Unsupported    = 6;
onedef cons ErrorCode IoErr_NotFound       = 7;
onedef cons ErrorCode IoErr_AlreadyExists  = 8;
onedef cons ErrorCode IoErr_Permission     = 9;
onedef cons ErrorCode IoErr_WouldBlock     = 10;
onedef cons ErrorCode IoErr_NoSpace        = 11;
onedef cons ErrorCode IoErr_InvalidHandle  = 12;
onedef cons ErrorCode IoErr_BrokenPipe     = 13;
onedef cons ErrorCode IoErr_Interrupted    = 14;
onedef cons ErrorCode IoErr_EndOfStream    = 15;
onedef cons ErrorCode IoErr_NoProgress     = 16;

}       // namespace io
}       // namespace cx
#endif  // CX_IO_ERROR_HH
