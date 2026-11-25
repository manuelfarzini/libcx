/** @file libcx/io/file.hh **/

#ifndef CX_IO_FILE_HH
#define CX_IO_FILE_HH

#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"
#include "libcx/io/io.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace io {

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

/**
    Opens an existing file without truncating it.
    @req
    - `path` is a valid NUL-terminated path (UTF-8 on Windows and native bytes on POSIX).
    - `mode` is a named `FileMode` enumerator.
    @ret
    - An owned file and `none` on success. The file result is unusable on failure.
**/
inln fn open(Io io, cstring path, FileMode mode = FileMode_Read) noexce -> Res<File, ErrorCode>
{
    cx_assert(path != null);
    cx_assert(mode == FileMode_Read || mode == FileMode_Write || mode == FileMode_ReadWrite);
    IoOpenArgs args{path, mode, {}};
    ErrorCode err = io.call(io.data, IoMode_FileOpen, {}, {}, 0, &args).e1
        or_return {File{}, err};
    return {args.result, none};
}

/**
    Creates a read/write file. Truncate mode replaces the contents of an existing file.
    Exclusive mode fails with `IoErr_AlreadyExists` if the path already exists.
    @req
    - `path` is a valid NUL-terminated path (UTF-8 on Windows and native bytes on POSIX).
    - `mode` is a named `FileCreateMode` enumerator.
    @ret
    - An owned file and `none` on success. The file result is unusable on failure.
    @inf
    - On POSIX the permissions for a new file are `0666` filtered by the process umask.
**/
inln fn create(
    Io io, cstring path, FileCreateMode mode = FileCreateMode_Truncate
) noexce -> Res<File, ErrorCode> {
    cx_assert(path != null);
    cx_assert(mode == FileCreateMode_Truncate || mode == FileCreateMode_Exclusive);
    IoCreateArgs args{path, mode, {}};
    ErrorCode err = io.call(io.data, IoMode_FileCreate, {}, {}, 0, &args).e1
        or_return {File{}, err};
    return {args.result, none};
}

/**
    Closes an owned file. The close attempt consumes it even on error.
    @req
    - `file` is owned and has not been closed.
    @inf
    - Do not retry close or use any aliases after the call.
**/
inln fn close(Io io, File file) noexce -> ErrorCode
{
    return io.call(io.data, IoMode_FileClose, file.handle, {}, 0, null).e1;
}

/**
    Reads up to `size` bytes from the current position and advances by the count read.
    @req
    - `size` is nonnegative and `buf` is writable for `size` bytes when positive.
    @ret
    - The number of bytes read and an error if one occurred. For a nonempty request,
      `0, none` indicates end of stream. An empty request does not dispatch.
**/
inln fn read(Io io, File file, mutaptr buf, isize size) noexce -> Res<i64, ErrorCode>
{
    cx_assert(size >= 0 && (size == 0 || buf != null));
    if (size == 0) {
        return {0, none};
    }
    return io.call(io.data, IoMode_FileRead, file.handle, {.dst = buf}, size, null);
}

/**
    Writes up to `size` bytes at the current position and advances by the count written.
    @req
    - `size` is nonnegative and `buf` is readable for `size` bytes when positive.
    @ret
    - The number of bytes written and an error if one occurred. Short writes are possible.
      An empty request does not dispatch.
    @inf
    - The native POSIX backend leaves `SIGPIPE` handling to the process.
**/
inln fn write(Io io, File file, readptr buf, isize size) noexce -> Res<i64, ErrorCode>
{
    cx_assert(size >= 0 && (size == 0 || buf != null));
    if (size == 0) {
        return {0, none};
    }
    return io.call(io.data, IoMode_FileWrite, file.handle, {.src = buf}, size, null);
}

/**
    Reads at a byte offset without advancing the sequential cursor.
    @req
    - `offset` and `size` are nonnegative. `buf` is writable for `size` bytes when positive.
    @ret
    - The same count and error convention as `read`.
    @inf
    - If cursor restoration fails on Windows, the cursor may change. The restore error is
      returned unless the transfer itself failed.
**/
inln fn read_at(
    Io io, File file, mutaptr buf, isize size, i64 offset
) noexce -> Res<i64, ErrorCode> {
    cx_assert(offset >= 0 && size >= 0 && (size == 0 || buf != null));
    if (size == 0) {
        return {0, none};
    }
    return io.call(io.data, IoMode_FileReadAt, file.handle, {.dst = buf}, size, &offset);
}

/**
    Writes at a byte offset without advancing the sequential cursor.
    @req
    - `offset` and `size` are nonnegative. `buf` is readable for `size` bytes when positive.
    @ret
    - The same count and error convention as `write`.
    @inf
    - If cursor restoration fails on Windows, the cursor may change. The restore error is
      returned unless the transfer itself failed.
**/
inln fn write_at(
    Io io, File file, readptr buf, isize size, i64 offset
) noexce -> Res<i64, ErrorCode> {
    cx_assert(offset >= 0 && size >= 0 && (size == 0 || buf != null));
    if (size == 0) {
        return {0, none};
    }
    return io.call(io.data, IoMode_FileWriteAt, file.handle, {.src = buf}, size, &offset);
}

/**
    Moves the sequential cursor and returns its absolute position [B] on success.
    @req
    - `whence` is a named `SeekWhence` enumerator.
**/
inln fn seek(Io io, File file, i64 offset, SeekWhence whence) noexce -> Res<i64, ErrorCode>
{
    cx_assert(whence == SeekWhence_Begin ||
              whence == SeekWhence_Current ||
              whence == SeekWhence_End);
    IoSeekArgs args{offset, whence};
    return io.call(io.data, IoMode_FileSeek, file.handle, {}, 0, &args);
}

inln fn tell(Io io, File file) noexce -> Res<i64, ErrorCode>
{
    return seek(io, file, 0, SeekWhence_Current);
}

/** Returns the length [B] of a regular file without changing the cursor. **/
inln fn file_size(Io io, File file) noexce -> Res<i64, ErrorCode>
{
    return io.call(io.data, IoMode_FileSize, file.handle, {}, 0, null);
}

/**
    Changes a regular file's length without changing its cursor.
    @req
    - `size` [B] is nonnegative.
**/
inln fn resize(Io io, File file, i64 size) noexce -> ErrorCode
{
    cx_assert(size >= 0);
    return io.call(io.data, IoMode_FileResize, file.handle, {}, 0, &size).e1;
}

/**
    Requests native synchronization of file data and metadata. This does not drain user-space
    writer buffers. Persistence guarantees depend on the filesystem and storage device.
**/
inln fn sync(Io io, File file) noexce -> ErrorCode
{
    return io.call(io.data, IoMode_FileSync, file.handle, {}, 0, null).e1;
}

/**
    Gets a borrowed standard stream. Do not close it or assume it is seekable.
    @req
    - `stream` is a named `FileStandard` enumerator.
    @inf
    - Native Windows standard handles must support synchronous I/O. POSIX standard stream
      access returns the descriptor number even when the process has closed that descriptor.
**/
inln fn standard_file(Io io, FileStandard stream) noexce -> Res<File, ErrorCode>
{
    cx_assert(stream == FileStandard_Input || stream == FileStandard_Output ||
              stream == FileStandard_Error);
    IoStandardArgs args{stream, {}};
    ErrorCode err = io.call(io.data, IoMode_FileStandard, {}, {}, 0, &args).e1
        or_return {File{}, err};
    return {args.result, none};
}

}       // namespace io
}       // namespace cx
#endif  // CX_IO_FILE_HH
