/** @file libcx/io/io.hh **/

#ifndef CX_IO_IO_HH
#define CX_IO_IO_HH

#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"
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

/**
    A passive handle to an open byte stream or file.
    @inv
    - Use a successfully acquired handle only with its originating or a compatible `Io`.
    @inf
    - Copies alias the same resource and cursor. A zero-initialized value is not a sentinel.
    - The owner closes the resource once and only when no operations are in flight.
    - On native Windows, serialize positional transfers with other operations that use the
      same cursor, including use through other APIs or aliases.
**/
struct File
{
    IoHandle handle;
};

enum FileMode : u8
{
    FileMode_Read,
    FileMode_Write,
    FileMode_ReadWrite,
};

enum FileCreateMode : u8
{
    FileCreateMode_Truncate,
    FileCreateMode_Exclusive,
};

enum SeekWhence : u8
{
    SeekWhence_Begin,
    SeekWhence_Current,
    SeekWhence_End,
};

enum FileStandard : u8
{
    FileStandard_Input,
    FileStandard_Output,
    FileStandard_Error,
};

// Dispatcher payloads. Only open, create and standard write a File result.
// ReadAt and WriteAt take an i64 offset. Resize takes an i64 length.
// Other operations use no payload. Transfer counts, seek positions and sizes return in e0.

struct IoOpenArgs
{
    cstring   path;
    FileMode  mode;
    File      result;
};

struct IoCreateArgs
{
    cstring         path;
    FileCreateMode  mode;
    File            result;
};

struct IoSeekArgs
{
    i64         offset;
    SeekWhence  whence;
};

struct IoStandardArgs
{
    FileStandard  stream;
    File          result;
};

}  // namespace io
}  // namespace cx

#include "libcx/io/native.hh"

#endif  // CX_IO_IO_HH
