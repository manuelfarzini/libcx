# libcx — I/O Architecture Specification

The implemented native backend is header-only. Include `libcx/io/io.hh` for
`native_io()`, `libcx/io/file.hh` for file operations, and
`libcx/io/file_stream.hh` for buffered file adapters.

## 1. Objective

Design and progressively implement a unified I/O abstraction for libcx, primarily inspired by:

- Zig's `std.Io` architecture and explicit execution environment.
- Odin's procedure-based dispatch mechanism.
- libcx's existing `Allocator` architecture.

The objective is not merely to abstract file operations, but to provide a unified, explicitly supplied backend for operations that interact with the external execution environment, potentially block execution, or introduce nondeterminism.

Eventually, this architecture should accommodate:

- File I/O.
- Filesystem and directory operations.
- Networking.
- Time and clocks.
- System entropy.
- Process management.
- Concurrency and synchronization.
- Asynchronous execution.

These are architectural goals, not requirements to implement all these functionalities immediately.

Read `AGENTS.md` and inspect the existing repository before proposing or implementing changes. Existing project conventions take precedence over illustrative syntax in this document.

## 2. Fundamental design principles

- Procedural programming.
- Plain structs and free functions.
- Explicit dependency injection.
- Explicit resource management.
- No implicit allocation.
- No implicit ownership or destruction.
- No exceptions or RTTI.
- No class-based polymorphism.
- Contract-based programming using `cx_assert`.
- Explicit error handling through `Res<T, ErrorCode>`.
- Use existing `or_return` and `or_else` macros wherever applicable.
- Prefer simplicity, semantic clarity and ergonomics alongside runtime efficiency.

Assume a 64-bit architecture for the initial design.

Odin and Zig are the primary architectural references, but their implementations must not be copied blindly.

## 3. Unified I/O backend

`Io` represents an explicitly supplied execution environment, similarly to how `Allocator` represents an explicitly supplied memory allocation strategy.

The intended representation is:

```cpp
struct Io
{
    IoProc   call;
    mutaptr  data;
};
```

- `call` points to the backend dispatch procedure.
- `data` points to optional backend-specific shared state.

`Io` should remain a lightweight, two-machine-word value, normally 16 bytes on 64-bit architectures.

Pass `Io` by value, consistently with the existing `Allocator` API.

Example:

```cpp
Io io = native_io();

write(io, file, buf, size);
time_now(io);
sleep(io, duration);
random_bytes(io, buf, size);
```

The same `Io` instance may provide operations belonging to entirely different domains.

Do not introduce separate public execution contexts for each family of operations.

## 4. Dispatch model: Common Arguments + Extra

The selected dispatch model is a single procedure with:

- A backend context.
- An operation discriminant.
- A small set of common, semantically typed arguments.
- An optional operation-specific payload.

The current candidate representation is:

```cpp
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

using IoProc = proc (*)(
    mutaptr   data,
    IoMode    mode,
    IoHandle  handle,
    IoBuffer  buf,
    isize     size,
    mutaptr   extra
) noexce -> Res<i64, ErrorCode>;

struct Io
{
    IoProc   call;
    mutaptr  data;
};
```

The six-argument signature is the current design baseline.

Its purpose is to:

- Keep the interface independent of the number of supported operations.
- Avoid a global tagged union whose size depends on its largest member.
- Avoid constructing temporary argument structures for common operations.
- Allow common arguments to be passed directly through registers where permitted by the target ABI.
- Support arbitrarily heterogeneous operations through operation-specific payloads.
- Preserve a single backend entry point.

Do not extend the common argument list without a concrete justification.

In particular, promoting `offset` to a common argument remains an open question, not a settled decision.

## 5. Common argument semantics

The common arguments must retain meaningful semantics.

`handle` identifies a resource interpreted by the backend.

`buf` represents either a read-only source buffer or a mutable destination buffer.

`size` represents the size of the buffer or data transfer, expressed in bytes.

`extra` points to additional operation-specific arguments and/or results.

Do not arbitrarily reinterpret `size` as a timestamp, duration, flags or unrelated integer.

Do not arbitrarily reinterpret `buf` as an unrelated object pointer simply to avoid an extra payload.

Some operations will use all common arguments, others only a subset, and others none.

This is intentional.

Unused arguments should be initialized appropriately and must not be inspected by the backend.

The active member of each union is determined by the operation and backend contract. Do not rely on reading inactive union members or on undefined union type-punning behavior.

## 6. Resource representation

Resource objects should be lightweight passive values.

For example:

```cpp
using FileHandle = IoHandle;

struct File
{
    FileHandle handle;
};
```

A native POSIX backend may store a file descriptor directly:

```cpp
file.handle.i = fd;
```

A Windows backend may store an appropriate native handle:

```cpp
file.handle.p = handle;
```

A custom backend may store a pointer to backend-specific resource state:

```cpp
file.handle.p = &state;
```

A backend may also use integer resource identifiers or indices into an internal resource table.

The representation does not require a dynamically allocated implementation object for every native file.

Resource types such as `File`, `Socket`, `Dir` and `Process` should remain semantically distinct, even when they share an underlying handle representation.

The backend owns the interpretation of the handle.

A resource must be used with the backend instance that created it, or another explicitly compatible backend.

Copying a resource value must not implicitly duplicate the underlying resource or transfer ownership.

Resource validity, invalidation and ownership contracts must be explicitly defined. Do not assume that a zero-initialized handle is invalid: POSIX descriptor zero is valid.

## 7. Operation discriminant

All backends share the same `IoMode` enumeration.

Illustrative example:

```cpp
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
    IoMode_FileSync,
    IoMode_FileSize,
    IoMode_FileResize,
    IoMode_FileStat,

    // Future operations:
    // IoMode_NetConnect,
    // IoMode_NetSend,
    // IoMode_NetReceive,
    // IoMode_TimeNow,
    // IoMode_TimeSleep,
    // IoMode_ProcessSpawn,
    // IoMode_RandomBytes,
};
```

The complete enumeration must be derived progressively from actual functionality.

Do not introduce speculative operations solely to reproduce Zig's API.

Prefer dense, consecutive enumerator values. Avoid artificial numeric ranges for operation families unless justified by a concrete requirement.

`IoMode` identifies an operation, not its configuration.

For example, opening a file for reading, writing or appending should use operation-specific modes or flags rather than separate dispatch entries for every possible configuration.

## 8. Operation-specific payloads

`extra` is a nullable pointer to an object whose type is determined by `IoMode`.

For example:

```cpp
struct IoOpenArgs
{
    cstring   path;
    FileMode  mode;
    File      result;
};

struct IoSeekArgs
{
    i64         offset;
    SeekWhence  whence;
};
```

There is no global union containing these payloads.

Each operation materializes only the payload it actually requires.

A payload may contain:

- Additional input arguments.
- Operation-specific modes and flags.
- Output values.
- References to larger objects.
- Both input and output arguments.

An extra payload does not necessarily require a struct. It may also be a single scalar value.

Do not add an `extra_size` argument initially. The operation discriminant already determines the expected type, size and alignment of the payload.

The correspondence between `IoMode` and the pointed-to type is an internal programming contract.

The backend must respect the lifetime, alignment, mutability and object type of the payload.

For synchronous dispatch, local payloads supplied by the caller remain valid for the duration of the call. The backend must not retain their addresses after returning.

Future asynchronous implementations must define appropriate lifetime and ownership mechanisms explicitly.

## 9. Three categories of operations

The dispatch model must support three categories of operations.

### A. Common arguments only

Examples:

```cpp
read(io, file, buf, size);
write(io, file, buf, size);
close(io, file);
```

These should not require an additional payload.

### B. Common arguments with an extension

Examples:

```cpp
write_at(io, file, buf, size, offset);
send_to(io, socket, buf, size, address);
```

These use common arguments and provide only the additional information through `extra`.

### C. Completely heterogeneous operations

Examples:

```cpp
process_spawn(io, options);
time_now(io, clock);
sleep(io, duration);
```

These may use only the operation discriminant and an appropriate payload.

Adding a large or complex operation must not increase the size of payloads used by unrelated operations.

## 10. Public API

The public API must remain strongly typed and ergonomic.

Callers should not manually construct dispatch arguments, select union members or reinterpret `extra`.

Example of a common operation:

```cpp
inln fn write(
    Io io, File file, readptr buf, isize size
) noexce -> Res<i64, ErrorCode> {
    cx_assert(size >= 0);

    return io.call(
        io.data,
        IoMode_FileWrite,
        file.handle,
        {.src = buf},
        size,
        null
    );
}
```

Example with an additional payload:

```cpp
inln fn write_at(
    Io io, File file, readptr buf, isize size, i64 offset
) noexce -> Res<i64, ErrorCode> {
    return io.call(
        io.data,
        IoMode_FileWriteAt,
        file.handle,
        {.src = buf},
        size,
        &offset
    );
}
```

Example of a heterogeneous operation:

```cpp
inln fn open(Io io, cstring path, FileMode mode) noexce -> Res<File, ErrorCode>
{
    IoOpenArgs args = {path, mode, {}};

    auto [n, err] = io.call(
        io.data, IoMode_FileOpen, {}, {}, 0, &args
    );
    cx_unused(n);

    return {args.result, err};
}
```

These examples illustrate the architecture. Adapt signatures, contracts and error propagation to existing libcx conventions.

## 11. Backend dispatch procedure

Each backend provides its own dispatch procedure.

For example:

```cpp
native_io_proc(...)
threaded_io_proc(...)
simulated_io_proc(...)
```

All procedures implement the same dispatch interface and share the same operation enumeration.

Use a single, flat switch inside each backend.

Illustrative native backend:

```cpp
fn native_io_proc(
    mutaptr   data,
    IoMode    mode,
    IoHandle  handle,
    IoBuffer  buf,
    isize     size,
    mutaptr   extra
) noexce -> Res<i64, ErrorCode> {
    cx_unused(data);

    switch (mode) {
    case IoMode_FileOpen:
        return {0, native_file_open(*cast(IoOpenArgs*, extra))};

    case IoMode_FileClose:
        return {0, native_file_close(handle)};

    case IoMode_FileRead:
        return native_file_read(handle, buf.dst, size);

    case IoMode_FileWrite:
        return native_file_write(handle, buf.src, size);

    case IoMode_FileWriteAt:
        return native_file_write_at(
            handle, buf.src, size, *cast(i64 const*, extra)
        );

    // Additional operations.
    }

    // Return the appropriate existing unsupported-operation error.
}
```

The dispatcher selects operations. It does not need to contain their complete implementations.

Keep complex platform-specific implementations in appropriately organized functions and source files.

Do not introduce nested switches or separate family dispatchers merely to reduce the length of the central switch.

A large, flat dispatcher is acceptable when it remains straightforward and has a single responsibility.

Dense enumeration values may allow the compiler to generate jump tables. This is an optimization opportunity, not a guarantee.

## 12. Backend initialization

The initial synchronous native backend may require no shared state.

```cpp
inln fn native_io() noexce -> Io
{
    return {native_io_proc, null};
}
```

Stateful backends can supply their context explicitly.

```cpp
struct CustomIo
{
    // Backend-specific state.
};

inln fn custom_io(CustomIo* ctx) noexce -> Io
{
    return {custom_io_proc, ctx};
}
```

Backend-specific initialization, allocation and destruction must remain explicit.

A backend need not support every possible operation, but unsupported operations must have clearly defined behavior.

## 13. Backend composition

The single-procedure architecture should allow backends to wrap other backends.

For example:

```cpp
struct CountingIo
{
    Io   parent;
    u64  calls;
};
```

```cpp
fn counting_io_proc(
    mutaptr   data,
    IoMode    mode,
    IoHandle  handle,
    IoBuffer  buf,
    isize     size,
    mutaptr   extra
) noexce -> Res<i64, ErrorCode> {
    auto& ctx = *cast(CountingIo*, data);

    ctx.calls += 1;

    return ctx.parent.call(
        ctx.parent.data, mode, handle, buf, size, extra
    );
}
```

Possible applications include:

- Profiling and instrumentation.
- Logging.
- Error injection.
- Testing.
- Simulated execution environments.
- Deterministic execution where supported.

The example is single-threaded; concurrent instrumentation requires appropriate synchronization.

Backend composition is an architectural advantage of maintaining a single dispatch entry point.

## 14. Reader and Writer abstractions

Reader and Writer must be separate from the underlying resource and backend abstractions.

Direct I/O should remain possible:

```cpp
write(io, file, buf, size);
```

Buffered I/O should introduce an additional generic interface only when required.

The current preliminary Writer design is:

```cpp
using WriterProc = proc (*)(
    mutaptr  data,
    readptr  buf,
    isize    size
) noexce -> Res<isize, ErrorCode>;

struct Writer
{
    WriterProc  call;
    mutaptr     data;
    Slice<u8>   buf;
    isize       len;
};
```

A concrete file writer may contain:

```cpp
struct FileWriter
{
    Io      io;
    File    file;
    Writer  writer;
};
```

The generic Writer must not depend directly on File or Io.

Buffer storage should be supplied explicitly by the caller.

The intended fast path is:

1. Check available buffer capacity.
2. Copy bytes into the buffer.
3. Update the buffered length.

This path should require no dynamic dispatch or system calls when sufficient capacity is available.

When draining the buffer:

```text
Writer API
    -> concrete writer procedure
    -> File API
    -> Io dispatcher
    -> native operation
```

Do not introduce buffering into the native File representation itself.

If `Writer.data` points to its enclosing `FileWriter`, initialization must occur at a stable address. Do not return a self-referential object by value and assume its internal pointer remains valid.

Reader and Writer contracts, initialization and callback signatures are still preliminary and must be refined separately.

## 15. Future formatting module

The future `fmt` module should build upon the generic Writer abstraction rather than depend directly on native files or platform APIs.

Potential public functions include:

```cpp
print(...)
printn(...)

fprint(...)
fprintn(...)

wprint(...)
wprintn(...)
```

Exact naming and formatting semantics must be designed separately.

Do not introduce external formatting dependencies or implement the formatting module as part of the initial I/O work.

## 16. Error handling and correctness

Follow the existing libcx error-handling architecture.

Use existing error codes whenever appropriate rather than inventing parallel error systems.

The eventual implementation must explicitly address:

- Partial reads and writes.
- End-of-file semantics.
- Interrupted system calls.
- Operations that make no progress.
- Sequential versus positional I/O.
- Native error translation.
- Unsupported operations.
- Resource ownership and validity.
- Buffer and payload lifetimes.
- Errors during flushing and closing.
- Concurrency contracts.

A successful write operation must not automatically be interpreted as having transferred the entire requested buffer.

Flushing a Writer buffer and synchronizing a file to persistent storage are distinct operations.

The proposed `Res<i64, ErrorCode>` dispatcher return type is intended to accommodate common numeric results, including byte counts and file offsets.

More complex results can be returned through operation-specific payloads.

Public return types may be more specific than the internal dispatcher return type.

Review the actual representation and ABI of `Res` before drawing conclusions about register usage or return costs.

## 17. Performance requirements

The architecture is intended to minimize unnecessary:

- Dynamic allocations.
- Temporary payload materialization.
- Memory indirections.
- Stack usage.
- Dynamic dispatch.
- Runtime argument conversions.

However, do not sacrifice meaningful semantics and ergonomics solely for hypothetical performance improvements.

The common argument path should generally require no additional argument payload.

The heterogeneous path should materialize only its specific payload.

Inspect generated assembly using optimized builds, particularly Clang with:

```sh
clang++ -std=c++23 -O2 -S example.cc -o -
```

Relevant targets:

- ARM64 macOS.
- x86-64 System V.
- Windows x64 when applicable.

Compare both statically known and dynamically selected backends.

Investigate:

- Register usage.
- Stack frames.
- Tail-call opportunities.
- Switch lowering.
- Jump-table generation.
- Inlining.
- Constant propagation.
- Actual `Res` return conventions.

Do not infer execution speed solely from instruction count or stack-frame size.

## 18. Previously considered architectures

Preserve the following alternatives as design references. They are not the selected implementation.

### A. Initial Odin/Zig hybrid

An explicit `Io` backend with a universal dispatcher restricted to file operations.

This remains a simpler alternative if the unified execution-environment architecture proves unnecessarily complex.

### B. Global tagged union

A universal `IoOperation` containing a discriminant and a union of all operation-specific payloads.

Rejected for now because the largest payload determines the size of every operation object.

### C. Dispatchers per family

Separate dispatch procedures for File, Network, Time and other domains.

Not preferred because it fragments the unified dispatch model.

### D. Vtable of dispatchers

A shared table containing one dispatcher for each operation family.

Not preferred because it combines table indirection with internal operation selection.

### E. Pure Zig-style vtable

A separate, strongly typed function pointer for each operation.

Retain as a comparison baseline for performance and architectural evaluation.

### F. Payload pointer only

```cpp
using IoProc = proc (*)(
    mutaptr data, IoMode mode, mutaptr args
) noexce -> ErrorCode;
```

Each operation supplies a specific argument structure.

Not selected because common operations would also need to materialize argument payloads.

### G. Generic common arguments

A potential variation of the selected architecture:

```cpp
union IoArg
{
    mutaptr  ptr;
    readptr  cptr;
    iptr     i;
    uptr     u;
};

using IoProc = proc (*)(
    mutaptr  data,
    IoMode   mode,
    IoArg    arg0,
    IoArg    arg1,
    IoArg    arg2,
    mutaptr  extra
) noexce -> Res<i64, ErrorCode>;
```

This would provide generic machine-word argument slots, similarly to a syscall interface.

It could reduce the number of operations requiring additional payloads.

Do not implement this variation now.

The current preference is to retain the semantic clarity of `handle`, `buf` and `size`.

### H. Indexed extra payload storage

Instead of a direct payload pointer, an operation could reference an index into backend-managed operation storage.

This may become relevant for asynchronous execution, batching or pending-operation queues.

Do not introduce it into the initial synchronous interface.

## 19. Initial implementation scope

Start with the smallest coherent implementation of the architecture.

The initial target is:

- Fundamental `Io` types.
- Resource handle representation.
- Operation enumeration.
- Native synchronous backend.
- File representation.
- Basic file opening and creation.
- Sequential reading and writing.
- Positional reading and writing.
- Explicit file closing.
- Appropriate error handling.

Inspect the existing experimental I/O and OS implementations before deciding what can be reused.

Do not implement networking, process management, asynchronous execution, scheduling, synchronization or other future functionality at this stage.

The architecture must accommodate those extensions without requiring their immediate implementation.

Reader, Writer and formatting should follow after the fundamental I/O layer is established.

Avoid speculative abstractions and unrelated refactoring.

## 20. Instructions for the coding agent

First, inspect the current repository and read its authoritative project instructions.

Then:

1. Identify existing types, primitives and implementations that can be reused.
2. Evaluate the proposed architecture against existing libcx conventions.
3. Identify any correctness, lifetime, ABI or portability issues.
4. Propose a minimal implementation plan, including affected files.
5. Explicitly identify unresolved design decisions.
6. Do not silently replace the selected dispatch architecture with another model.

Remain in planning mode until implementation is authorized.

The selected architectural baseline is:

**A unified explicit Io backend, represented by two machine words, using a single flat dispatcher with semantically typed common arguments and optional operation-specific extra payloads.**
