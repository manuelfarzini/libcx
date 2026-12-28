/** @file libcx/io/file_stream.hh **/

#ifndef CX_IO_FILE_STREAM_HH
#define CX_IO_FILE_STREAM_HH

#include "libcx/arr/slice.hh"
#include "libcx/conf/macro.hh"
#include "libcx/io/error.hh"
#include "libcx/io/file.hh"
#include "libcx/io/io.hh"
#include "libcx/io/stream.hh"

namespace cx {
inline namespace io {

/**
    A sequential reader borrowing an open `File`.
    @inv
    - After initialization, `reader.data` points to this object. Do not copy or relocate
      the live adapter or use its reader after the adapter, file or buffer expires.
    @inf
    - Read-ahead advances the file cursor. Do not interleave sequential access or seek
      outside the adapter while it is active. Abandoning the adapter discards unread data.
**/
struct FileReader
{
    Io      io;
    File    file;
    Reader  reader;
};

/**
    A sequential writer borrowing an open `File`.
    @inv
    - After initialization, `writer.data` points to this object. Do not copy or relocate
      the live adapter or use its writer after the adapter, file or buffer expires.
    @inf
    - Do not interleave sequential access or seek outside the adapter while it is active.
    - Flush explicitly before closing the file or switching to another access path.
**/
struct FileWriter
{
    Io      io;
    File    file;
    Writer  writer;
};

fn _file_reader_pull(mutaptr data, mutaptr dst, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& stream = *cast(FileReader*, data);
    auto [n, err] = read(stream.io, stream.file, dst, size)
        or_return {isize(n), err};
    if (n == 0) {
        return {0, IoErr_EndOfStream};
    }
    return {isize(n), none};
}

fn _file_writer_push(mutaptr data, readptr src, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& stream = *cast(FileWriter*, data);
    auto [n, err] = write(stream.io, stream.file, src, size);
    return {isize(n), err};
}

fn init_file_reader(FileReader& stream, Io io, File file, Slice<u8> buf = {}) noexce -> void
{
    stream = {io, file, reader(_file_reader_pull, &stream, buf)};
}

fn init_file_writer(FileWriter& stream, Io io, File file, Slice<u8> buf = {}) noexce -> void
{
    stream = {io, file, writer(_file_writer_push, &stream, buf)};
}

}       // namespace io
}       // namespace cx
#endif  // CX_IO_FILE_STREAM_HH
