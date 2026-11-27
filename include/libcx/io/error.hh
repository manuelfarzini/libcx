/** @file libcx/io/error.hh **/

#ifndef CX_IO_ERROR_HH
#define CX_IO_ERROR_HH

#include "libcx/conf/prelude.hh"

namespace cx {
inline namespace io {

odef cons ErrorCode IoErr_Unsupported    = 6;
odef cons ErrorCode IoErr_NotFound       = 7;
odef cons ErrorCode IoErr_AlreadyExists  = 8;
odef cons ErrorCode IoErr_Permission     = 9;
odef cons ErrorCode IoErr_WouldBlock     = 10;
odef cons ErrorCode IoErr_NoSpace        = 11;
odef cons ErrorCode IoErr_InvalidHandle  = 12;
odef cons ErrorCode IoErr_BrokenPipe     = 13;
odef cons ErrorCode IoErr_Interrupted    = 14;
odef cons ErrorCode IoErr_EndOfStream    = 15;
odef cons ErrorCode IoErr_NoProgress     = 16;

}       // namespace io
}       // namespace cx
#endif  // CX_IO_ERROR_HH
