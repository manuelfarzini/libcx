/** @file libcx/io/stream.hh **/

#ifndef CX_IO_STREAM_HH
#define CX_IO_STREAM_HH

#include "libcx/arr/slice.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"
#include "libcx/io/error.hh"
#include "libcx/mem/common.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace io {

/**
    Reads into a nonempty destination. Returns a count in `[0, size]` and an optional error.
    `0, IoErr_EndOfStream` indicates EOF. `0, none` indicates no progress, not EOF.
    The callback does not retain `dst` or reenter the same reader.
**/
using ReaderProc = proc (*)(mutaptr data, mutaptr dst, isize size) noexce -> Res<isize, ErrorCode>;

/**
    Consumes a prefix of a nonempty source. Returns a count in `[0, size]` and an optional error.
    The count includes progress made before an error. `0, none` indicates no progress.
    The callback does not retain `src` or reenter the same writer.
**/
using WriterProc = proc (*)(mutaptr data, readptr src, isize size) noexce -> Res<isize, ErrorCode>;

/**
    A byte source with an optional refill buffer.
    @rep
    - `buf`: caller-provided writable storage for refills.
    - `pending`: unread bytes in `buf` or in the source of a fixed memory reader.
    - A null `call` denotes a fixed memory reader.
    @inf
    - The context and all referenced storage outlive use. No storage is owned.
    - A stream is mutable state. Do not copy it to use as an independent cursor over a
      shared context or buffer, and serialize access to it and its storage.
**/
struct Reader
{
    ReaderProc       call;
    mutaptr          data;
    Slice<u8>        buf;
    Slice<u8 const>  pending;
};

/**
    A byte sink with an optional drain buffer.
    @rep
    - `buf`: caller-provided writable storage.
    - `len`: the number of accepted bytes in `buf` not yet drained.
    - A null `call` denotes a fixed memory writer whose buffer is the final destination.
    @inv
    - `0 <= len <= buf.len`.
    @inf
    - The context and all referenced storage outlive use. No storage is owned.
    - Do not copy a live writer to use as a separate writer or access it concurrently.
    - Nothing is flushed implicitly.
**/
struct Writer
{
    WriterProc  call;
    mutaptr     data;
    Slice<u8>   buf;
    isize       len;
};

/**
    Creates a reader. Use an empty `buf` for direct reads into the destination.
    @req
    - `call` is not null. The callback context and `buf` remain valid while in use.
**/
inln fn reader(ReaderProc call, mutaptr data, Slice<u8> buf = {}) noexce -> Reader
{
    cx_assert(call != null);
    return {call, data, buf, {}};
}

/**
    Creates a writer. Use an empty `buf` for direct writes from the source.
    @req
    - `call` is not null. The callback context and `buf` remain valid while in use.
**/
inln fn writer(WriterProc call, mutaptr data, Slice<u8> buf = {}) noexce -> Writer
{
    cx_assert(call != null);
    return {call, data, buf, 0};
}

/** Reads from caller-owned memory without needing refill storage or a callback. **/
inln fn memory_reader(Slice<u8 const> src) noexce -> Reader
{
    return {null, null, {}, src};
}

/** Writes into caller-owned memory. The bytes produced are available through `buffered`. **/
inln fn memory_writer(Slice<u8> dst) noexce -> Writer
{
    return {null, null, dst, 0};
}

/** Returns the unread bytes. Do not retain the view across a mutable reader operation. **/
inln fn buffered(Reader const& r) noexce -> Slice<u8 const>
{
    return r.pending;
}

/**
    Advances within the reader's buffered bytes without calling the source.
    @req
    - `size` [B] is between zero and the unread buffered length.
**/
inln fn consume(Reader& r, isize size) noexce -> void
{
    cx_assert(size >= 0 && size <= r.pending.len);
    if (size != 0) {
        r.pending.ptr += size;
        r.pending.len -= size;
    }
}

/**
    Makes at least `size` bytes available through `buffered` without consuming them.
    @req
    - `size` [B] is nonnegative. For a refillable reader it does not exceed the buffer capacity.
    @ret
    - `none` on success. On EOF, no progress, or a source error, all unread bytes remain
      available, including any bytes produced before the error.
**/
fn fill(Reader& r, isize size) noexce -> ErrorCode
{
    cx_assert(size >= 0 && (r.call == null || size <= r.buf.len));
    if (size <= r.pending.len) {
        return none;
    }
    if (r.call == null) {
        return IoErr_EndOfStream;
    }

    if (r.pending.len == 0) {
        r.pending.ptr = r.buf.ptr;
    }
    isize head = r.pending.ptr - r.buf.ptr;
    if (size > r.buf.len - head) {
        mem_move(r.buf.ptr, r.pending.ptr, r.pending.len);
        r.pending.ptr = r.buf.ptr;
        head = 0;
    }

    isize tail = head + r.pending.len;
    while (r.pending.len < size) {
        auto [n, err] = r.call(r.data, r.buf.ptr + tail, r.buf.len - tail);
        cx_assert(n >= 0 && n <= r.buf.len - tail);
        r.pending.len += n;
        if (err) {
            return err;
        }
        if (n == 0) {
            return IoErr_NoProgress;
        }
        tail += n;
    }
    return none;
}

/**
    Reads up to `size` bytes. If buffered bytes are available, reads only from those bytes.
    @req
    - `size` is nonnegative. For positive `size`, `dst` is writable for `size` bytes and
      does not overlap reader storage.
    @ret
    - The number of bytes read and any error. `IoErr_EndOfStream` reports EOF and
      `IoErr_NoProgress` reports a stalled source. An empty request leaves the reader unchanged.
    @inf
    - A refill can report an error along with progress. Any unread part stays buffered.
**/
inln fn read(Reader& r, mutaptr dst, isize size) noexce -> Res<isize, ErrorCode>
{
    cx_assert(size >= 0 && (size == 0 || dst != null));
    if (size == 0) {
        return {0, none};
    }
    ErrorCode refill_err = none;
    if (r.pending.len == 0) {
        if (r.call == null) {
            return {0, IoErr_EndOfStream};
        }
        b32 refill = size < r.buf.len;
        isize extent = refill ? r.buf.len : size;
        auto [n, err] = r.call(r.data, refill ? r.buf.ptr : dst, extent);
        cx_assert(n >= 0 && n <= extent);
        if (n == 0) {
            return {0, err ? err : IoErr_NoProgress};
        }
        if (!refill) {
            return {n, err};
        }
        r.pending = {r.buf.ptr, n};
        refill_err = err;
    }
    isize n = size < r.pending.len ? size : r.pending.len;
    mem_move(dst, r.pending.ptr, n);
    consume(r, n);
    return {n, refill_err};
}

/** Fills `dst` or returns the first error with the count already read. See `read`. **/
fn read_all(Reader& r, mutaptr dst, isize size) noexce -> Res<isize, ErrorCode>
{
    cx_assert(size >= 0 && (size == 0 || dst != null));
    isize done = 0;
    while (done < size) {
        auto [n, err] = read(r, byteptr(dst) + done, size - done)
            or_return {done + n, err};
        done += n;
    }
    return {done, none};
}

/** Returns the pending bytes or the entire output of a fixed memory writer. **/
inln fn buffered(Writer const& w) noexce -> Slice<u8 const>
{
    return {w.buf.ptr, w.len};
}

/**
    Returns the currently unused buffer without draining it.
    The view is valid until the next mutable writer operation. Use `commit` to accept bytes.
**/
inln fn writable(Writer& w) noexce -> Slice<u8>
{
    return {w.len == 0 ? w.buf.ptr : w.buf.ptr + w.len, w.buf.len - w.len};
}

/**
    Accepts bytes at the start of the unused buffer without copying them.
    @req
    - `size` [B] is between zero and the unused capacity and those bytes are initialized.
**/
inln fn commit(Writer& w, isize size) noexce -> void
{
    cx_assert(size >= 0 && size <= w.buf.len - w.len);
    w.len += size;
}

/**
    Drains pending bytes to the sink. A failed flush retains the unwritten suffix for retry.
    This is a no-op for an unbuffered writer or a fixed memory writer. It does not synchronize
    a file to persistent storage.
**/
noinln fn flush(Writer& w) noexce -> ErrorCode
{
    if (w.call == null) {
        return none;
    }
    isize done = 0;
    while (done < w.len) {
        auto [n, err] = w.call(w.data, w.buf.ptr + done, w.len - done);
        cx_assert(n >= 0 && n <= w.len - done);
        done += n;
        if (n == 0 && !err) {
            err = IoErr_NoProgress;
        }
        if (err) {
            w.len -= done;
            if (done != 0 && w.len != 0) {
                mem_move(w.buf.ptr, w.buf.ptr + done, w.len);
            }
            return err;
        }
    }
    w.len = 0;
    return none;
}

/**
    Accepts up to `size` bytes by buffering them or passing them to the sink.
    @req
    - `size` is nonnegative. For positive `size`, `src` is readable for `size` bytes and
      does not overlap writer storage.
    @ret
    - The accepted count and any error. The count excludes bytes from earlier calls.
    - A fixed memory writer accepts what fits and reports `IoErr_NoSpace` if it runs out.
    @inf
    - If a drain fails before accepting new bytes, retry only after handling the error.
    - An empty request leaves the writer unchanged.
**/
inln fn write(Writer& w, readptr src, isize size) noexce -> Res<isize, ErrorCode>
{
    cx_assert(size >= 0 && (size == 0 || src != null));
    if (size == 0) {
        return {0, none};
    }
    auto space = writable(w);
    if (size <= space.len) {
        mem_move(space.ptr, src, size);
        commit(w, size);
        return {size, none};
    }
    if (w.call == null) {
        if (space.len != 0) {
            mem_move(space.ptr, src, space.len);
        }
        w.len = w.buf.len;
        return {space.len, IoErr_NoSpace};
    }

    if (w.len != 0) {
        ErrorCode err = flush(w)
            or_return {0, err};
    }
    if (size < w.buf.len) {
        mem_move(w.buf.ptr, src, size);
        w.len = size;
        return {size, none};
    }
    auto [n, write_err] = w.call(w.data, src, size);
    cx_assert(n >= 0 && n <= size);
    return {n, n == 0 && !write_err ? IoErr_NoProgress : write_err};
}

/** Accepts all of `src` or returns the first error with the count accepted. Does not flush. **/
fn write_all(Writer& w, readptr src, isize size) noexce -> Res<isize, ErrorCode>
{
    cx_assert(size >= 0 && (size == 0 || src != null));
    isize done = 0;
    while (done < size) {
        auto [n, err] = write(w, cast(u8 const*, src) + done, size - done)
            or_return {done + n, err};
        done += n;
    }
    return {done, none};
}

}       // namespace io
}       // namespace cx
#endif  // CX_IO_STREAM_HH
