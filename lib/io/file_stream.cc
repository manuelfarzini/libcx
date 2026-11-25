/** @file lib/io/file_stream.cc **/

#include "libcx/arr/slice.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"
#include "libcx/io/error.hh"
#include "libcx/io/file.hh"
#include "libcx/io/file_stream.hh"
#include "libcx/io/io.hh"
#include "libcx/io/stream.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace io {

priv fn _file_reader_pull(mutaptr data, mutaptr dst, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& stream = *cast(FileReader*, data);
    auto [n, err] = read(stream.io, stream.file, dst, size)
        or_return {isize(n), err};
    return {isize(n), n == 0 ? IoErr_EndOfStream : none};
}

priv fn _file_writer_push(mutaptr data, readptr src, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& stream = *cast(FileWriter*, data);
    auto [n, err] = write(stream.io, stream.file, src, size);
    return {isize(n), err};
}

proc init_file_reader(FileReader& stream, Io io, File file, Slice<u8> buf) noexce -> void
{
    stream = {io, file, reader(_file_reader_pull, &stream, buf)};
}

proc init_file_writer(FileWriter& stream, Io io, File file, Slice<u8> buf) noexce -> void
{
    stream = {io, file, writer(_file_writer_push, &stream, buf)};
}

}  // namespace io
}  // namespace cx
