/** @file libcx/io/native.hh **/

#ifndef CX_IO_NATIVE_HH
#define CX_IO_NATIVE_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"
#include "libcx/io/error.hh"
#include "libcx/io/io.hh"

namespace cx {
inline namespace io {

#if CX_SYSTEM_WIN

fn _win_error(DWORD code) noexce -> ErrorCode
{
    switch (code) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:      return IoErr_NotFound;
        case ERROR_FILE_EXISTS:
        case ERROR_ALREADY_EXISTS:      return IoErr_AlreadyExists;
        case ERROR_ACCESS_DENIED:
        case ERROR_WRITE_PROTECT:
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:      return IoErr_Permission;
        case ERROR_NO_DATA:
        case ERROR_PIPE_NOT_CONNECTED:
        case ERROR_BROKEN_PIPE:         return IoErr_BrokenPipe;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:    return IoErr_NoSpace;
        case ERROR_INVALID_HANDLE:      return IoErr_InvalidHandle;
        case ERROR_OPERATION_ABORTED:   return IoErr_Interrupted;
        case ERROR_INVALID_FUNCTION:
        case ERROR_NOT_SUPPORTED:       return IoErr_Unsupported;
        case ERROR_NEGATIVE_SEEK:
        case ERROR_INVALID_NAME:
        case ERROR_NO_UNICODE_TRANSLATION:
        case ERROR_FILENAME_EXCED_RANGE:
        case ERROR_INVALID_PARAMETER:   return Err_InvalidArg;
        default:                        return Err_OpFail;
    }
}

fn _win_open_wide(
    wchar_t const* path, DWORD access, DWORD disposition, File& file
) noexce -> ErrorCode {
    DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    auto handle = CreateFileW(path, access, share, null, disposition, FILE_ATTRIBUTE_NORMAL, null);
    if (handle == INVALID_HANDLE_VALUE) {
        return _win_error(GetLastError());
    }
    file = {{.p = handle}};
    return none;
}

noinln fn _win_open_long(
    cstring path, DWORD access, DWORD disposition, File& file
) noexce -> ErrorCode {
    wchar_t wide[32768];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 32768)) {
        return _win_error(GetLastError());
    }
    return _win_open_wide(wide, access, disposition, file);
}

noinln fn _win_open(
    cstring path, DWORD access, DWORD disposition, File& file
) noexce -> ErrorCode {
    wchar_t wide[MAX_PATH];
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, MAX_PATH)) {
        return _win_open_wide(wide, access, disposition, file);
    }
    DWORD code = GetLastError();
    if (code == ERROR_INSUFFICIENT_BUFFER) {
        return _win_open_long(path, access, disposition, file);
    }
    return _win_error(code);
}

fn _win_disk(HANDLE handle) noexce -> ErrorCode
{
    SetLastError(ERROR_SUCCESS);
    DWORD type = GetFileType(handle);
    if (type == FILE_TYPE_DISK) {
        return none;
    }
    DWORD code = GetLastError();
    if (type == FILE_TYPE_UNKNOWN && code != ERROR_SUCCESS) {
        return _win_error(code);
    }
    return IoErr_Unsupported;
}

fn _win_seek(HANDLE handle, i64 offset, DWORD whence) noexce -> Res<i64, ErrorCode>
{
    LARGE_INTEGER distance;
    distance.QuadPart = offset;
    LARGE_INTEGER position;
    if (!SetFilePointerEx(handle, distance, &position, whence)) {
        return {0, _win_error(GetLastError())};
    }
    return {position.QuadPart, none};
}

template<b32 reading>
fn _win_transfer(
    HANDLE handle, IoBuffer buf, isize size, OVERLAPPED* position
) noexce -> Res<i64, ErrorCode> {
    DWORD count = 0;
    DWORD limit = DWORD(size > I32_MAX ? I32_MAX : size);
    if constexpr (reading) {
        if (ReadFile(handle, buf.dst, limit, &count, position)) {
            if (count == 0 && GetFileType(handle) == FILE_TYPE_PIPE) {
                return {0, IoErr_NoProgress};
            }
            return {count, none};
        }
        DWORD code = GetLastError();
        if (code == ERROR_HANDLE_EOF || code == ERROR_BROKEN_PIPE) {
            return {0, none};
        }
        if (code == ERROR_MORE_DATA) {
            if (count == 0) {
                return {0, IoErr_NoProgress};
            }
            return {count, none};
        }
        if (code == ERROR_NO_DATA) {
            return {count, IoErr_WouldBlock};
        }
        return {count, _win_error(code)};
    } else {
        if (!WriteFile(handle, buf.src, limit, &count, position)) {
            return {count, _win_error(GetLastError())};
        }
        return {count, none};
    }
}

template<b32 reading>
fn _win_transfer_at(
    HANDLE handle, IoBuffer buf, isize size, i64 offset
) noexce -> Res<i64, ErrorCode> {
    ErrorCode err = _win_disk(handle)
        or_return {0, err};
    auto saved = _win_seek(handle, 0, FILE_CURRENT);
    err = saved.e1
        or_return {0, err};

    // An explicit offset on a synchronous handle still changes its sequential cursor.
    OVERLAPPED position{};
    position.Offset = DWORD(offset);
    position.OffsetHigh = DWORD(u64(offset) >> 32);
    auto [count, transfer_err] = _win_transfer<reading>(handle, buf, size, &position);
    err = _win_seek(handle, saved.e0, FILE_BEGIN).e1;
    return {count, transfer_err ? transfer_err : err};
}

fn _native_io_proc(
    mutaptr data, IoMode mode, IoHandle handle, IoBuffer buf, isize size, mutaptr extra
) noexce -> Res<i64, ErrorCode> {
    cx_unused(data);
    switch (mode) {
        case IoMode_FileOpen: {
            auto& args = *cast(IoOpenArgs*, extra);
            DWORD access = args.mode == FileMode_Read ? GENERIC_READ : GENERIC_WRITE;
            if (args.mode == FileMode_ReadWrite) {
                access |= GENERIC_READ;
            }
            return {0, _win_open(args.path, access, OPEN_EXISTING, args.result)};
        }
        case IoMode_FileCreate: {
            auto& args = *cast(IoCreateArgs*, extra);
            DWORD access = GENERIC_READ | GENERIC_WRITE;
            DWORD disposition = args.mode == FileCreateMode_Exclusive ? CREATE_NEW : CREATE_ALWAYS;
            return {0, _win_open(args.path, access, disposition, args.result)};
        }
        case IoMode_FileClose:
            if (!CloseHandle(handle.p)) {
                return {0, _win_error(GetLastError())};
            }
            return {0, none};
        case IoMode_FileRead:
            return _win_transfer<true>(handle.p, buf, size, null);
        case IoMode_FileWrite:
            return _win_transfer<false>(handle.p, buf, size, null);
        case IoMode_FileReadAt:
            return _win_transfer_at<true>(handle.p, buf, size, *cast(i64 const*, extra));
        case IoMode_FileWriteAt:
            return _win_transfer_at<false>(handle.p, buf, size, *cast(i64 const*, extra));
        case IoMode_FileSeek: {
            auto const& args = *cast(IoSeekArgs const*, extra);
            ErrorCode err = _win_disk(handle.p)
                or_return {0, err};
            DWORD whence = args.whence == SeekWhence_Begin ? FILE_BEGIN :
                           args.whence == SeekWhence_Current ? FILE_CURRENT : FILE_END;
            return _win_seek(handle.p, args.offset, whence);
        }
        case IoMode_FileSize: {
            LARGE_INTEGER length;
            if (!GetFileSizeEx(handle.p, &length)) {
                return {0, _win_error(GetLastError())};
            }
            return {length.QuadPart, none};
        }
        case IoMode_FileResize: {
            FILE_END_OF_FILE_INFO info;
            info.EndOfFile.QuadPart = *cast(i64 const*, extra);
            if (!SetFileInformationByHandle(handle.p, FileEndOfFileInfo, &info, sizeof(info))) {
                return {0, _win_error(GetLastError())};
            }
            return {0, none};
        }
        case IoMode_FileSync:
            if (!FlushFileBuffers(handle.p)) {
                return {0, _win_error(GetLastError())};
            }
            return {0, none};
        case IoMode_FileStandard: {
            auto& args = *cast(IoStandardArgs*, extra);
            DWORD stream = args.stream == FileStandard_Input ? STD_INPUT_HANDLE :
                           args.stream == FileStandard_Output ? STD_OUTPUT_HANDLE :
                                                                STD_ERROR_HANDLE;
            HANDLE standard = GetStdHandle(stream);
            if (standard == INVALID_HANDLE_VALUE) {
                return {0, _win_error(GetLastError())};
            }
            if (standard == null) {
                return {0, IoErr_InvalidHandle};
            }
            args.result = {{.p = standard}};
            return {0, none};
        }
    }
    return {0, IoErr_Unsupported};
}

#else

static_assert(sizeof(off_t) == sizeof(i64));

fn _posix_error(int code) noexce -> ErrorCode
{
    switch (code) {
        case ENOENT:
        case ENOTDIR:     return IoErr_NotFound;
        case EEXIST:      return IoErr_AlreadyExists;
        case EACCES:
        case EPERM:
        case EROFS:       return IoErr_Permission;
#if EAGAIN != EWOULDBLOCK
        case EWOULDBLOCK:
#endif
        case EAGAIN:      return IoErr_WouldBlock;
        case ENOSPC:
        case EDQUOT:      return IoErr_NoSpace;
        case EBADF:       return IoErr_InvalidHandle;
        case EPIPE:       return IoErr_BrokenPipe;
        case EINTR:       return IoErr_Interrupted;
        case ENOSYS:
        case EOPNOTSUPP:
        case ESPIPE:      return IoErr_Unsupported;
        case EINVAL:
        case ENAMETOOLONG:
        case EOVERFLOW:   return Err_InvalidArg;
        default:          return Err_OpFail;
    }
}

template<auto call, typename... Args>
fn _posix_retry(Args... args) noexce -> Res<i64, ErrorCode>
{
    for (;;) {
        i64 result = call(args...);
        if (result >= 0) {
            return {result, none};
        }
        int code = errno;
        if (code != EINTR) {
            return {0, _posix_error(code)};
        }
    }
}

fn _posix_open(cstring path, int flags, File& file) noexce -> ErrorCode
{
    auto [fd, err] = _posix_retry<::open>(path, flags | O_CLOEXEC, 0666)
        or_return err;
    file = {{.i = fd}};
    return none;
}

noinln fn _posix_size(int fd) noexce -> Res<i64, ErrorCode>
{
    struct stat info;
    ErrorCode err = _posix_retry<::fstat>(fd, &info).e1
        or_return {0, err};
    if (!S_ISREG(info.st_mode)) {
        return {0, IoErr_Unsupported};
    }
    return {info.st_size, none};
}

fn _native_io_proc(
    mutaptr data, IoMode mode, IoHandle handle, IoBuffer buf, isize size, mutaptr extra
) noexce -> Res<i64, ErrorCode> {
    cx_unused(data);
    // In particular, Darwin rejects transfers above INT_MAX.
    usize limit = usize(size > I32_MAX ? I32_MAX : size);
    switch (mode) {
        case IoMode_FileOpen: {
            auto& args = *cast(IoOpenArgs*, extra);
            int access = args.mode == FileMode_Read ? O_RDONLY :
                         args.mode == FileMode_Write ? O_WRONLY : O_RDWR;
            return {0, _posix_open(args.path, access, args.result)};
        }
        case IoMode_FileCreate: {
            auto& args = *cast(IoCreateArgs*, extra);
            int flags = args.mode == FileCreateMode_Exclusive ? O_EXCL : O_TRUNC;
            return {0, _posix_open(args.path, O_RDWR | O_CREAT | flags, args.result)};
        }
        case IoMode_FileClose:
            // Retrying close after EINTR can close an unrelated, reused descriptor.
            if (::close(int(handle.i)) != 0) {
                return {0, _posix_error(errno)};
            }
            return {0, none};
        case IoMode_FileRead:
            return _posix_retry<::read>(int(handle.i), buf.dst, limit);
        case IoMode_FileWrite:
            return _posix_retry<::write>(int(handle.i), buf.src, limit);
        case IoMode_FileReadAt:
            return _posix_retry<::pread>(int(handle.i), buf.dst, limit, *cast(i64 const*, extra));
        case IoMode_FileWriteAt:
            return _posix_retry<::pwrite>(int(handle.i), buf.src, limit, *cast(i64 const*, extra));
        case IoMode_FileSeek: {
            auto const& args = *cast(IoSeekArgs const*, extra);
            int whence = args.whence == SeekWhence_Begin ? SEEK_SET :
                         args.whence == SeekWhence_Current ? SEEK_CUR : SEEK_END;
            return _posix_retry<::lseek>(int(handle.i), args.offset, whence);
        }
        case IoMode_FileSize:
            return _posix_size(int(handle.i));
        case IoMode_FileResize:
            return _posix_retry<::ftruncate>(int(handle.i), *cast(i64 const*, extra));
        case IoMode_FileSync:
            return _posix_retry<::fsync>(int(handle.i));
        case IoMode_FileStandard: {
            auto& args = *cast(IoStandardArgs*, extra);
            int fd = args.stream == FileStandard_Input ? STDIN_FILENO :
                     args.stream == FileStandard_Output ? STDOUT_FILENO : STDERR_FILENO;
            args.result = {{.i = fd}};
            return {0, none};
        }
    }
    return {0, IoErr_Unsupported};
}

#endif

/** Returns the stateless synchronous native backend. **/
fn native_io() noexce -> Io
{
    return {_native_io_proc, null};
}

}       // namespace io
}       // namespace cx
#endif  // CX_IO_NATIVE_HH
