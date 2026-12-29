#include "runner.hh"

#include "libcx/io/file.hh"
#include "libcx/io/file_stream.hh"
#include "libcx/io/stream.hh"
#include "libcx/mem/common.hh"
#include "libcx/uti/defer.hh"

namespace cx {

intern fn native_file(TestState& state) noexce -> void
{
    auto io = native_io();
#if CX_SYSTEM_WIN
    wchar_t dir[MAX_PATH];
    DWORD dir_len = GetTempPathW(MAX_PATH, dir);
    CX_REQUIRE(state, dir_len > 0 && dir_len < MAX_PATH);
    wchar_t wide[MAX_PATH];
    CX_REQUIRE(state, GetTempFileNameW(dir, L"lcx", 0, wide) != 0);
    defer(DeleteFileW(wide));
    char path[3 * MAX_PATH];
    CX_REQUIRE(state, WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, sizeof(path), null, null));
#else
    char path[] = "/tmp/libcx-io-XXXXXX";
    int fd = ::mkstemp(path);
    CX_REQUIRE(state, fd >= 0);
    defer(::unlink(path));
    CX_REQUIRE(state, ::close(fd) == 0);
#endif

    CX_CHECK(state, create(io, path, FileCreateMode_Exclusive).e1 == IoErr_AlreadyExists);
    {
        auto [file, err] = create(io, path);
        CX_REQUIRE(state, !err);
        b32 closed = false;
        defer({
            if (!closed) {
                close(io, file);
            }
        });

#if !CX_SYSTEM_WIN
        CX_CHECK(state, (::fcntl(int(file.handle.i), F_GETFD) & FD_CLOEXEC) != 0);
#endif
        char data[8]{};
        auto [count, write_err] = write(io, file, "abcde", 5);
        CX_REQUIRE(state, !write_err && count == 5);
        auto [position, tell_err] = tell(io, file);
        CX_CHECK(state, !tell_err && position == 5);
        auto [at_written, write_at_err] = write_at(io, file, "XY", 2, 0);
        CX_CHECK(state, !write_at_err && at_written == 2);
        auto [at_read, read_at_err] = read_at(io, file, data, sizeof(data), 0);
        CX_CHECK(state, !read_at_err && at_read == 5);
        CX_CHECK(state, data[0] == 'X' && data[1] == 'Y' && data[4] == 'e');
        auto after_at = tell(io, file);
        CX_CHECK(state, !after_at.e1 && after_at.e0 == 5);
        auto eof = read(io, file, data, 1);
        CX_CHECK(state, !eof.e1 && eof.e0 == 0);
        auto at_eof = read_at(io, file, data, 1, 20);
        CX_CHECK(state, !at_eof.e1 && at_eof.e0 == 0);
        CX_CHECK(state, tell(io, file).e0 == 5);

        i64 large_offset = 1ll << 33;
        auto far_at_eof = read_at(io, file, data, 1, large_offset);
        CX_CHECK(state, !far_at_eof.e1 && far_at_eof.e0 == 0 && tell(io, file).e0 == 5);
        auto far_seek = seek(io, file, large_offset, SeekWhence_Begin);
        CX_CHECK(state, !far_seek.e1 && far_seek.e0 == large_offset);
        auto back = seek(io, file, 5 - large_offset, SeekWhence_Current);
        CX_CHECK(state, !back.e1 && back.e0 == 5);
        auto at_cursor = write_at(io, file, "z", 1, 5);
        CX_CHECK(state, !at_cursor.e1 && at_cursor.e0 == 1 && tell(io, file).e0 == 5);

        CX_REQUIRE(state, !resize(io, file, 2));
        auto after_resize = tell(io, file);
        CX_CHECK(state, !after_resize.e1 && after_resize.e0 == 5);
        auto length = file_size(io, file);
        CX_CHECK(state, !length.e1 && length.e0 == 2);
        CX_REQUIRE(state, !resize(io, file, 7));
        auto end = seek(io, file, -1, SeekWhence_End);
        CX_CHECK(state, !end.e1 && end.e0 == 6);
        auto [grown, grown_err] = read(io, file, data, 1);
        CX_CHECK(state, !grown_err && grown == 1);
#if !CX_SYSTEM_WIN
        CX_CHECK(state, data[0] == 0);
#endif
        CX_CHECK(state, !sync(io, file));
        closed = true;
        CX_CHECK(state, !close(io, file));
    }
    {
        auto [in, err] = open(io, path);
        CX_REQUIRE(state, !err);
        defer(close(io, in));
        char buf[2];
        auto [n, read_err] = read(io, in, buf, sizeof(buf));
        CX_CHECK(state, !read_err && n == 2 && buf[0] == 'X' && buf[1] == 'Y');
        CX_CHECK(state, write_at(io, in, "z", 1, 0).e1);
        auto after_error = tell(io, in);
        CX_CHECK(state, !after_error.e1 && after_error.e0 == 2);
    }
#if CX_SYSTEM_WIN
    CX_REQUIRE(state, DeleteFileW(wide));
#else
    CX_REQUIRE(state, ::unlink(path) == 0);
#endif
    CX_CHECK(state, open(io, path).e1 == IoErr_NotFound);
    auto [exclusive, err] = create(io, path, FileCreateMode_Exclusive);
    CX_REQUIRE(state, !err);
    defer(close(io, exclusive));

    u8 storage[4];
    {
        FileWriter out;
        init_file_writer(out, io, exclusive, slice(storage));
        auto accepted = write_all(out.writer, "abc", 3);
        CX_CHECK(state, !accepted.e1 && accepted.e0 == 3);
        CX_CHECK(state, buffered(out.writer).len == 3);
        CX_CHECK(state, file_size(io, exclusive).e0 == 0);
        CX_REQUIRE(state, !flush(out.writer));
        CX_CHECK(state, file_size(io, exclusive).e0 == 3);
        CX_CHECK(state, !sync(io, exclusive));
    }
    CX_REQUIRE(state, !seek(io, exclusive, 0, SeekWhence_Begin).e1);
    {
        FileReader in;
        init_file_reader(in, io, exclusive, slice(storage));
        char contents[4]{};
        auto first = read(in.reader, contents, 1);
        CX_CHECK(state, !first.e1 && first.e0 == 1 && contents[0] == 'a');
        CX_CHECK(state, buffered(in.reader).len == 2 && tell(io, exclusive).e0 == 3);
        auto rest = read_all(in.reader, contents + 1, 3);
        CX_CHECK(state, rest.e1 == IoErr_EndOfStream && rest.e0 == 2);
        CX_CHECK(state, contents[1] == 'b' && contents[2] == 'c');
    }
    {
        FileWriter out;
        init_file_writer(out, io, exclusive);
        auto written = write_all(out.writer, "d", 1);
        CX_CHECK(state, !written.e1 && written.e0 == 1 && file_size(io, exclusive).e0 == 4);
    }
}

struct ProbeIo
{
    TestState*  state;
    isize       calls;
};

intern fn probe_io(
    mutaptr data, IoMode mode, IoHandle handle, IoBuffer buf, isize size, mutaptr extra
) noexce -> Res<i64, ErrorCode> {
    auto& probe = *cast(ProbeIo*, data);
    ++probe.calls;
    switch (mode) {
        case IoMode_FileOpen: {
            auto& args = *cast(IoOpenArgs*, extra);
            CX_CHECK(*probe.state, args.mode == FileMode_Write && args.path[0] == 'x');
            CX_CHECK(*probe.state, size == 0);
            args.result = {{.p = data}};
            return {0, none};
        }
        case IoMode_FileWrite:
            CX_CHECK(*probe.state, handle.p == data && size == 3 && extra == null);
            CX_CHECK(*probe.state, cast(char const*, buf.src)[0] == 'a');
            return {1, none};
        case IoMode_FileReadAt:
            CX_CHECK(*probe.state, handle.p == data && size == 1);
            CX_CHECK(*probe.state, *cast(i64 const*, extra) == 1ll << 40);
            cast(char*, buf.dst)[0] = 'q';
            return {1, none};
        default:
            return {0, IoErr_Unsupported};
    }
}

intern fn dispatch_contract(TestState& state) noexce -> void
{
    ProbeIo probe{&state, 0};
    Io io{probe_io, &probe};
    auto [file, err] = open(io, "x", FileMode_Write);
    CX_REQUIRE(state, !err);
    auto short_write = write(io, file, "abc", 3);
    CX_CHECK(state, !short_write.e1 && short_write.e0 == 1);
    char byte = 0;
    auto [count, read_err] = read_at(io, file, &byte, 1, 1ll << 40);
    CX_CHECK(state, !read_err && count == 1 && byte == 'q');
    CX_CHECK(state, !read(io, file, null, 0).e1 && !write_at(io, file, null, 0, 0).e1);
    CX_CHECK(state, probe.calls == 3);
    CX_CHECK(state, file_size(io, file).e1 == IoErr_Unsupported);

    auto native = native_io();
    CX_CHECK(state, native.call(native.data, IoMode(50), {}, {}, 0, null).e1 == IoErr_Unsupported);
    auto input = standard_file(native, FileStandard_Input);
    auto output = standard_file(native, FileStandard_Output);
    auto error = standard_file(native, FileStandard_Error);
#if CX_SYSTEM_WIN
    CX_CHECK(state, input.e1 || input.e0.handle.p == GetStdHandle(STD_INPUT_HANDLE));
    CX_CHECK(state, output.e1 || output.e0.handle.p == GetStdHandle(STD_OUTPUT_HANDLE));
    CX_CHECK(state, error.e1 || error.e0.handle.p == GetStdHandle(STD_ERROR_HANDLE));
#else
    CX_CHECK(state, !input.e1 && input.e0.handle.i == STDIN_FILENO);
    CX_CHECK(state, !output.e1 && output.e0.handle.i == STDOUT_FILENO);
    CX_CHECK(state, !error.e1 && error.e0.handle.i == STDERR_FILENO);
#endif
}

#if CX_SYSTEM_WIN
intern fn native_pipe(TestState& state) noexce -> void
{
    HANDLE in;
    HANDLE out;
    CX_REQUIRE(state, CreatePipe(&in, &out, null, 0));
    auto io = native_io();
    File input{{.p = in}};
    File output{{.p = out}};
    defer(close(io, input));
    b32 closed = false;
    defer({
        if (!closed) {
            close(io, output);
        }
    });

    CX_CHECK(state, tell(io, input).e1 == IoErr_Unsupported);
    auto sent = write(io, output, "ok", 2);
    CX_REQUIRE(state, !sent.e1 && sent.e0 == 2);
    char data[4]{};
    auto received = read(io, input, data, sizeof(data));
    CX_CHECK(state, !received.e1 && received.e0 == 2 && data[0] == 'o' && data[1] == 'k');
    closed = true;
    CX_REQUIRE(state, !close(io, output));
    auto eof = read(io, input, data, sizeof(data));
    CX_CHECK(state, !eof.e1 && eof.e0 == 0);
}
#else
intern fn native_pipe(TestState& state) noexce -> void
{
    int descriptors[2];
    CX_REQUIRE(state, ::pipe(descriptors) == 0);
    auto io = native_io();
    File input{{.i = descriptors[0]}};
    File output{{.i = descriptors[1]}};
    defer(close(io, input));
    b32 closed = false;
    defer({
        if (!closed) {
            close(io, output);
        }
    });

    CX_REQUIRE(state, ::fcntl(descriptors[0], F_SETFL, O_NONBLOCK) == 0);
    char data[4]{};
    CX_CHECK(state, read(io, input, data, sizeof(data)).e1 == IoErr_WouldBlock);
    CX_CHECK(state, tell(io, input).e1 == IoErr_Unsupported);
    CX_CHECK(state, file_size(io, input).e1 == IoErr_Unsupported);
    auto sent = write(io, output, "ok", 2);
    CX_REQUIRE(state, !sent.e1 && sent.e0 == 2);
    auto received = read(io, input, data, sizeof(data));
    CX_CHECK(state, !received.e1 && received.e0 == 2 && data[0] == 'o' && data[1] == 'k');
    closed = true;
    CX_CHECK(state, !close(io, output));
    auto eof = read(io, input, data, sizeof(data));
    CX_CHECK(state, !eof.e1 && eof.e0 == 0);
}

intern volatile sig_atomic_t alarms = 0;
intern volatile sig_atomic_t alarm_fd = -1;

intern fn pipe_alarm(int) noexce -> void
{
    int saved_errno = errno;
    sig_atomic_t count = alarms + 1;
    alarms = count;
    if (count == 2) {
        auto result = ::write(alarm_fd, "x", 1);
        cx_unused(result);
    }
    errno = saved_errno;
}

intern fn native_interrupted_read(TestState& state) noexce -> void
{
    int descriptors[2];
    CX_REQUIRE(state, ::pipe(descriptors) == 0);
    defer(::close(descriptors[0]); ::close(descriptors[1]));
    struct sigaction action{};
    struct sigaction previous{};
    action.sa_handler = pipe_alarm;
    sigemptyset(&action.sa_mask);
    CX_REQUIRE(state, ::sigaction(SIGALRM, &action, &previous) == 0);
    defer(::sigaction(SIGALRM, &previous, null));
    alarms = 0;
    alarm_fd = descriptors[1];
    struct itimerval timer{{0, 20000}, {0, 20000}};
    struct itimerval stopped{};
    CX_REQUIRE(state, ::setitimer(ITIMER_REAL, &timer, null) == 0);
    defer(::setitimer(ITIMER_REAL, &stopped, null));
    char byte = 0;
    auto [n, err] = read(native_io(), File{{.i = descriptors[0]}}, &byte, 1);
    CX_CHECK(state, !err && n == 1 && byte == 'x' && alarms >= 2);
}
#endif

intern fn fixed_streams(TestState& state) noexce -> void
{
    u8 const data[]{1, 2, 3};
    auto r = memory_reader(slice(data));
    CX_CHECK(state, !fill(r, 2) && buffered(r).ptr == data);
    consume(r, 1);
    CX_CHECK(state, fill(r, 3) == IoErr_EndOfStream);
    CX_CHECK(state, buffered(r).len == 2);
    CX_CHECK(state, !read_all(r, null, 0).e1 && buffered(r).len == 2);
    u8 output[4]{};
    auto result = read_all(r, output, sizeof(output));
    CX_CHECK(state, result.e0 == 2 && result.e1 == IoErr_EndOfStream);
    CX_CHECK(state, output[0] == 2 && output[1] == 3 && output[2] == 0);
    CX_CHECK(state, !read(r, null, 0).e1);

    auto w = memory_writer(slice(output));
    auto space = writable(w);
    CX_REQUIRE(state, space.len == sizeof(output));
    space.ptr[0] = 4;
    commit(w, 1);
    CX_CHECK(state, !write(w, data, sizeof(data)).e1);
    CX_CHECK(state, !flush(w) && buffered(w).len == 4);
    CX_CHECK(state, output[0] == 4 && output[1] == 1 && output[3] == 3);
    auto full = write(w, data, sizeof(data));
    CX_CHECK(state, full.e0 == 0 && full.e1 == IoErr_NoSpace);

    w = memory_writer({output, 2});
    auto short_write = write_all(w, data, sizeof(data));
    CX_CHECK(state, short_write.e0 == 2 && short_write.e1 == IoErr_NoSpace);
    CX_CHECK(state, buffered(w).len == 2 && output[0] == 1 && output[1] == 2);
    auto empty = memory_writer({});
    CX_CHECK(state, !flush(empty) && !write_all(empty, null, 0).e1);
    CX_CHECK(state, write(empty, data, 1).e1 == IoErr_NoSpace);
}

struct ProbeReader
{
    Slice<u8 const>  input;
    isize            limit;
    isize            calls;
    mutaptr          last_dst;
    ErrorCode        next_err;
};

intern fn pull_bytes(mutaptr data, mutaptr dst, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& p = *cast(ProbeReader*, data);
    ++p.calls;
    p.last_dst = dst;
    ErrorCode err = p.next_err;
    p.next_err = none;
    if (p.input.len == 0) {
        return {0, err ? err : IoErr_EndOfStream};
    }
    isize n = size < p.limit ? size : p.limit;
    if (n > p.input.len) {
        n = p.input.len;
    }
    if (n != 0) {
        mem_move(dst, p.input.ptr, n);
        p.input.ptr += n;
        p.input.len -= n;
    }
    return {n, err};
}

intern fn buffered_read(TestState& state) noexce -> void
{
    u8 const input[]{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    u8 buf[4];
    u8 dst[8]{};
    ProbeReader p{slice(input), 3, 0, null, none};
    auto r = reader(pull_bytes, &p, slice(buf));
    auto first = read(r, dst, 1);
    CX_CHECK(state, !first.e1 && first.e0 == 1 && dst[0] == 1);
    CX_CHECK(state, p.calls == 1 && p.last_dst == buf && buffered(r).len == 2);
    CX_CHECK(state, !fill(r, 2) && p.calls == 1);
    auto buffered_only = read(r, dst, 1);
    CX_CHECK(state, !buffered_only.e1 && buffered_only.e0 == 1 && dst[0] == 2 && p.calls == 1);

    p.next_err = IoErr_WouldBlock;
    CX_CHECK(state, fill(r, 4) == IoErr_WouldBlock);
    auto pending = buffered(r);
    CX_REQUIRE(state, pending.ptr == buf && pending.len == 4);
    CX_CHECK(state, pending[0] == 3 && pending[1] == 4 && pending[3] == 6);
    CX_CHECK(state, !fill(r, 4) && p.calls == 2);
    consume(r, 4);

    auto bypass = read(r, dst, sizeof(dst));
    CX_CHECK(state, !bypass.e1 && bypass.e0 == 3 && p.last_dst == dst && dst[0] == 7);
    p.next_err = IoErr_WouldBlock;
    auto refill_error = read(r, dst, 1);
    CX_CHECK(state, refill_error.e1 == IoErr_WouldBlock && refill_error.e0 == 1 && dst[0] == 10);
    CX_CHECK(state, buffered(r).len == 1);
    auto end = read_all(r, dst, 2);
    CX_CHECK(state, end.e1 == IoErr_EndOfStream && end.e0 == 1 && dst[0] == 11);
}

intern fn direct_read(TestState& state) noexce -> void
{
    u8 const input[]{1, 2, 3, 4, 5};
    u8 dst[5]{};
    ProbeReader p{slice(input), 0, 0, null, none};
    auto r = reader(pull_bytes, &p);
    auto stalled = read_all(r, dst, sizeof(dst));
    CX_CHECK(state, stalled.e0 == 0 && stalled.e1 == IoErr_NoProgress && p.calls == 1);
    p.limit = 2;
    p.next_err = IoErr_WouldBlock;
    auto partial = read_all(r, dst, sizeof(dst));
    CX_CHECK(state, partial.e0 == 2 && partial.e1 == IoErr_WouldBlock);
    CX_CHECK(state, p.last_dst == dst && dst[0] == 1 && dst[1] == 2);
    auto rest = read_all(r, dst + 2, 3);
    CX_CHECK(state, rest.e0 == 3 && !rest.e1 && dst[4] == 5 && p.calls == 4);
    CX_CHECK(state, read(r, dst, 1).e1 == IoErr_EndOfStream);

    u8 buf[4];
    p = {slice(input), 0, 0, null, none};
    r = reader(pull_bytes, &p, slice(buf));
    CX_CHECK(state, fill(r, 2) == IoErr_NoProgress && p.calls == 1 && buffered(r).len == 0);
    p.input.len = 3;
    p.limit = 2;
    CX_CHECK(state, fill(r, 4) == IoErr_EndOfStream && p.calls == 4);
    auto unread = buffered(r);
    CX_REQUIRE(state, unread.len == 3);
    CX_CHECK(state, unread[0] == 1 && unread[2] == 3);
}

struct ProbeWriter
{
    u8       output[16];
    isize    len;
    isize    limit;
    isize    calls;
    isize    fail_call;
    readptr  last_src;
};

intern fn push_bytes(mutaptr data, readptr src, isize size) noexce -> Res<isize, ErrorCode>
{
    auto& p = *cast(ProbeWriter*, data);
    ++p.calls;
    p.last_src = src;
    isize n = size < p.limit ? size : p.limit;
    if (n > isize(sizeof(p.output)) - p.len) {
        return {0, IoErr_NoSpace};
    }
    if (n != 0) {
        mem_move(p.output + p.len, src, n);
    }
    p.len += n;
    if (p.calls == p.fail_call) {
        return {n, IoErr_WouldBlock};
    }
    return {n, none};
}

intern fn buffered_write(TestState& state) noexce -> void
{
    u8 storage[6];
    ProbeWriter p{{}, 0, 2, 0, 2, null};
    auto w = writer(push_bytes, &p, slice(storage));
    CX_CHECK(state, !write_all(w, "abcde", 5).e1 && p.calls == 0);
    CX_CHECK(state, !write(w, null, 0).e1 && p.calls == 0);
    auto blocked = write(w, "fg", 2);
    CX_CHECK(state, blocked.e0 == 0 && blocked.e1 == IoErr_WouldBlock);
    auto pending = buffered(w);
    CX_REQUIRE(state, pending.len == 1);
    CX_CHECK(state, pending[0] == 'e' && p.calls == 2 && p.len == 4);

    p.limit = 0;
    CX_CHECK(state, flush(w) == IoErr_NoProgress && buffered(w).len == 1);
    p.limit = 2;
    CX_CHECK(state, !write_all(w, "fg", 2).e1 && p.calls == 3);
    CX_REQUIRE(state, !flush(w));
    CX_CHECK(state, p.calls == 5 && p.len == 7 && buffered(w).len == 0);
    for (isize i = 0; i < p.len; ++i) {
        CX_CHECK(state, p.output[i] == 'a' + i);
    }

    CX_CHECK(state, !write(w, "h", 1).e1);
    p.fail_call = p.calls + 1;
    CX_CHECK(state, flush(w) == IoErr_WouldBlock && buffered(w).len == 0);
    CX_CHECK(state, !flush(w) && p.calls == p.fail_call && p.output[7] == 'h');

    char const msg[] = "ijklmno";
    auto bypass = write(w, msg, 7);
    CX_CHECK(state, bypass.e0 == 2 && !bypass.e1 && p.last_src == msg);
    CX_CHECK(state, buffered(w).len == 0);
}

intern fn direct_write(TestState& state) noexce -> void
{
    ProbeWriter p{{}, 0, 2, 0, 2, null};
    auto w = writer(push_bytes, &p);
    char const msg[] = "abcde";
    auto partial = write_all(w, msg, 5);
    CX_CHECK(state, partial.e0 == 4 && partial.e1 == IoErr_WouldBlock);
    CX_CHECK(state, p.last_src == msg + 2 && p.calls == 2);
    auto rest = write_all(w, msg + partial.e0, 5 - partial.e0);
    CX_CHECK(state, !rest.e1 && rest.e0 == 1 && p.last_src == msg + 4);
    CX_CHECK(state, !flush(w) && p.calls == 3 && p.len == 5);
    for (isize i = 0; i < p.len; ++i) {
        CX_CHECK(state, p.output[i] == msg[i]);
    }

    p.limit = 0;
    auto stalled = write_all(w, msg, 5);
    CX_CHECK(state, stalled.e0 == 0 && stalled.e1 == IoErr_NoProgress && p.calls == 4);
}

}  // namespace cx

int main()
{
    cx::TestState state{};
    cx::test_run(state, "native file", cx::native_file);
    cx::test_run(state, "dispatch contract", cx::dispatch_contract);
    cx::test_run(state, "native pipe", cx::native_pipe);
#if !CX_SYSTEM_WIN
    cx::test_run(state, "native interrupted read", cx::native_interrupted_read);
#endif
    cx::test_run(state, "fixed streams", cx::fixed_streams);
    cx::test_run(state, "buffered read", cx::buffered_read);
    cx::test_run(state, "direct read", cx::direct_read);
    cx::test_run(state, "buffered write", cx::buffered_write);
    cx::test_run(state, "direct write", cx::direct_write);
    return cx::test_result(state);
}
