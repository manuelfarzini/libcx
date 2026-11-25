/** @file libcx/io/io.hh **/

#ifndef CX_IO_IO_HH
#define CX_IO_IO_HH

#include "libcx/conf/macro.hh"
#include "libcx/io/error.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace io {

union IoHandle
{
    mutaptr  p;
    iptr     i;
    uptr     u;
};

union IoBuffer
{
    readptr  src;
    mutaptr  dst;
};

enum IoMode : u32
{
    IoMode_FileOpen,
    IoMode_FileCreate,
    IoMode_FileClose,
    IoMode_FileRead,
    IoMode_FileWrite,
    IoMode_FileReadAt,
    IoMode_FileWriteAt,
    IoMode_FileSeek,
    IoMode_FileSize,
    IoMode_FileResize,
    IoMode_FileSync,
    IoMode_FileStandard,
};

/**
    Dispatches a synchronous operation. `handle` identifies a resource, `buf` holds the
    transfer buffer, `size` is the transfer extent [B] and `extra` holds a typed payload.
    @inf
    - The operation determines which arguments are used and the type of `extra`.
    - The backend determines the active handle member. Transfers use `dst` for reads
      and `src` for writes.
    - The backend does not inspect unused arguments or retain buffer or payload pointers.
    - An unimplemented operation returns `0, IoErr_Unsupported`.
**/
using IoProc = proc (*)(
    mutaptr   data,
    IoMode    mode,
    IoHandle  handle,
    IoBuffer  buf,
    isize     size,
    mutaptr   extra
) noexce -> Res<i64, ErrorCode>;

/**
    A borrowed execution environment.
    @inv
    - `call` is non-null and the backend context, if any, outlives every call.
**/
struct Io
{
    IoProc   call;
    mutaptr  data;
};

static_assert(sizeof(isize) == 8);
static_assert(sizeof(IoHandle) == 8 && sizeof(IoBuffer) == 8 && sizeof(Io) == 16);

/** Returns the stateless synchronous native backend. **/
proc native_io() noexce -> Io;

}       // namespace io
}       // namespace cx
#endif  // CX_IO_IO_HH
