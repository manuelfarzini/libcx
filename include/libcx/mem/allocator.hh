/** @file libcx/mem/allocator.hh **/

#ifndef CX_MEM_ALLOCATOR_HH
#define CX_MEM_ALLOCATOR_HH

#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/conf/type.hh"
#include "libcx/mem/common.hh"
#include "libcx/mem/pointer.hh"

#if CX_SYSTEM_WIN
#    include <malloc.h>
#endif

namespace cx {
inline namespace mem {

// Allocator interface

using AllocFlag = u32;

onedef cons AllocFlag AllocFlag_None    = 0;
onedef cons AllocFlag AllocFlag_Zero    = BIT<0>;
onedef cons AllocFlag AllocFlag_Default = AllocFlag_Zero;

enum AllocMode : u8
{
    AllocMode_Alloc,
    AllocMode_Free,
    AllocMode_Resize,
    AllocMode_FreeAll,
};

using AllocProc = proc (*)(
    mutaptr    data,
    AllocMode  mode,
    isize      size,
    isize      align,
    mutaptr    old_ptr,
    isize      old_size,
    AllocFlag  flags
) noexce -> Res<mutaptr, ErrorCode>;

/**
    Stateless allocator interface handle with optional opaque allocator data.
    @rep
    - `call`: allocator procedure for explicit allocation, cleanup, and resize requests.
    - `data`: opaque state passed to `call`.
    @inf
    - Supported operations and failure-state guarantees are allocator-specific.
**/
struct Allocator
{
    AllocProc  call;
    mutaptr    data;
};

/**
    Allocates raw storage through `a`.
    @arg
    - `a`: allocator receiving the request.
    - `size`: requested byte count.
    - `align`: requested power-of-two alignment.
    - `flags`: allocation options, including optional byte-zeroing.
    @ret
    - The allocated pointer and `none`, or the allocator's recoverable error.
**/
inln fn mem_alloc(
    Allocator  a,
    isize      size,
    isize      align  =  DEF_ALIGN,
    AllocFlag  flags  =  AllocFlag_Default
) noexce -> Res<mutaptr, ErrorCode> {
    if (size <= 0) {
        return {null, Err_InvalidArg};
    }
    return a.call(a.data, AllocMode_Alloc, size, align, null, 0, flags);
}

/** Releases `ptr` through `a`; allocator limitations are returned as errors. **/
inln fn mem_free(Allocator a, mutaptr ptr) noexce -> Res<mutaptr, ErrorCode>
{
    return a.call(a.data, AllocMode_Free, 0, 0, ptr, 0, AllocFlag_None);
}

/**
    Resizes storage through `a`.
    @arg
    - `a`: allocator that owns `ptr`.
    - `ptr`: existing storage, or `null` to allocate.
    - `old_size`: existing byte size.
    - `new_size`: requested byte size.
    - `align`: required alignment.
    - `flags`: resize options.
    @ret
    - The resized pointer and `none`, or the allocator error. Failure preservation follows
      the allocator's resize contract.
**/
inln fn mem_resize(
    Allocator  a,
    mutaptr    ptr,
    isize      old_size,
    isize      new_size,
    isize      align  =  DEF_ALIGN,
    AllocFlag  flags  =  AllocFlag_Default
) noexce -> Res<mutaptr, ErrorCode> {
    if (ptr == null) {
        return mem_alloc(a, new_size, align, flags);
    }
    return a.call(a.data, AllocMode_Resize, new_size, align, ptr, old_size, flags);
}

/** Releases all storage managed by `a`, when supported. **/
inln fn mem_free_all(Allocator a) noexce -> Res<mutaptr, ErrorCode>
{
    return a.call(a.data, AllocMode_FreeAll, 0, 0, null, 0, AllocFlag_None);
}

// TODO:(manu) Integrate functionality.
// inln fn mem_free_size(Allocator a, mutaptr ptr, isize size) noexce -> Res<mutaptr, ErrorCode>
// {
//     cx_unused(size);
//     return mem_free(a, ptr);
// }

// Heap allocator

// Selects the portable manually aligned heap strategy instead of the native primitives.
#ifndef CX_MANUAL_HEAP_ALLOC
#    define CX_MANUAL_HEAP_ALLOC 0
#endif

#if CX_MANUAL_HEAP_ALLOC

/** Allocates unaligned heap storage, returning null on allocation failure. **/
inln fn heap_alloc(isize size, AllocFlag flags = AllocFlag_Default) noexce -> mutaptr
{
    if (flags & AllocFlag_Zero) {
        return ::calloc(1, usize(size));
    }
    return ::malloc(usize(size));
}

/** Resizes an unaligned heap block, returning null on failure. **/
inln fn heap_resize(mutaptr ptr, isize new_size) noexce -> mutaptr
{
    return ::realloc(ptr, usize(new_size));
}

/** Releases an unaligned heap block. **/
inln fn heap_free(mutaptr ptr) noexce -> void
{
    ::free(ptr);
}

#endif

/**
    Implements allocate, free, and resize requests for the process heap allocator.
    @arg
    - `data`: unused; the heap allocator keeps no state.
    - `mode`: requested operation.
    - `size`: requested byte count for allocation and resize.
    - `align`: requested alignment; values below `DEF_ALIGN` are raised to it.
    - `old_ptr`: existing block for free and resize, or null to allocate.
    - `old_size`: byte size of the existing block for resize.
    - `flags`: request options, including optional byte-zeroing.
    @req
    - `align` is a power of two.
    - For free and resize, `old_ptr` was returned by this allocator.
    - For resize, `old_size` matches the existing block's byte size.
    @ret
    - The allocated or resized pointer and `none`; free returns `null` and `none`.
    - `Err_InvalidArg` for non-positive `size` or negative `old_size`.
    - `AllocErr_Exhausted` when the underlying allocation fails.
    - `AllocErr_InvalidMode` for `AllocMode_FreeAll`.
    @inf
    - The platform strategy is selected at compile time: manual over-allocation,
      CRT aligned primitives, or `posix_memalign`.
    - Resize preserves the original block when the new allocation fails.
**/
fn heap_allocator_proc(
    mutaptr    data,
    AllocMode  mode,
    isize      size,
    isize      align,
    mutaptr    old_ptr,
    isize      old_size,
    AllocFlag  flags
) noexce -> Res<mutaptr, ErrorCode> {
    cx_unused(data);
    switch (mode) {
    case AllocMode_Alloc: {
        if (size <= 0) {
            return {null, Err_InvalidArg};
        }
        if (align < DEF_ALIGN) {
            align = DEF_ALIGN;
        }
        // XXX:(manu)
        // cx_assert(is_power_of_two(align) && "`align` must be a power of 2");
#if CX_MANUAL_HEAP_ALLOC
        // Manual heap allocation layout: [padding: 0..align-1][base_ptr][alloced_mem]
        isize space = PTR_SIZE + (align - 1) + size;
        mutaptr base = heap_alloc(space, flags);
        if (base == null) {
            return {null, AllocErr_Exhausted};
        }

        mutaptr ptr = align_up(ptr_add(base, PTR_SIZE), align);
        (cast(void**, ptr))[-1] = base;
        return {ptr, none};
#elif CX_SYSTEM_WIN
        // The CRT aligned allocator supports arbitrary power-of-two over-alignment and
        // has a matching `_aligned_free`
        mutaptr ptr = ::_aligned_malloc(usize(size), usize(align));
        if (ptr == null) {
            return {null, AllocErr_Exhausted};
        }
        if (flags & AllocFlag_Zero) {
            auto err = mem_zero(ptr, size) or_else {
                ::_aligned_free(ptr);
                return {null, err};
            }
        }
        return {ptr, none};
#else
        // `posix_memalign` is available on Linux, macOS, and the BSDs and, unlike C11
        // `aligned_alloc`, does not require `size` to be a multiple of `align`.
        mutaptr ptr = null;
        int err = ::posix_memalign(&ptr, usize(align), usize(size))
            or_return {null, AllocErr_Exhausted};
        if (flags & AllocFlag_Zero) {
            err = mem_zero(ptr, size) or_else {
                ::free(ptr);
                return {null, err};
            }
        }
        return {ptr, none};
#endif
    }
    case AllocMode_Free:
#if CX_MANUAL_HEAP_ALLOC
        if (old_ptr != null) {
            heap_free(cast(void**, old_ptr)[-1]);
        }
#elif CX_SYSTEM_WIN
        if (old_ptr != null) {
            ::_aligned_free(old_ptr);
        }
#else
        if (old_ptr != null) {
            ::free(old_ptr);
        }
#endif
        return {null, none};
    case AllocMode_Resize: {
        if (old_ptr == null) {
            return heap_allocator_proc(data, AllocMode_Alloc, size, align, null, 0, flags);
        }
        if (size <= 0 || old_size < 0) {
            return {old_ptr, Err_InvalidArg};
        }
        if (size <= old_size) {
            return {old_ptr, none};
        }
#if CX_MANUAL_HEAP_ALLOC
        auto [new_ptr, err] = heap_allocator_proc(
            data, AllocMode_Alloc, size, align, null, 0, flags & ~AllocFlag_Zero
        ) or_return {old_ptr, err};

        if (old_size > 0) {
            mem_copy(new_ptr, old_ptr, old_size);
        }
        if (flags & AllocFlag_Zero) {
            err = mem_zero(ptr_add(new_ptr, old_size), size - old_size) or_else {
                heap_allocator_proc(data, AllocMode_Free, 0, 0, new_ptr, 0, AllocFlag_None);
                return {old_ptr, err};
            }
        }

        heap_allocator_proc(data, AllocMode_Free, 0, 0, old_ptr, 0, AllocFlag_None);
        return {new_ptr, none};
#elif CX_SYSTEM_WIN
        if (align < DEF_ALIGN) {
            align = DEF_ALIGN;
        }

        mutaptr ptr = ::_aligned_realloc(old_ptr, usize(size), usize(align));
        if (ptr == null) {
            return {old_ptr, AllocErr_Exhausted};
        }
        if (flags & AllocFlag_Zero) {
            auto err = mem_zero(ptr_add(ptr, old_size), size - old_size) or_else {
                ::_aligned_free(ptr);
                return {null, err};
            }
        }
        return {ptr, none};
#else
        auto [new_ptr, err] = heap_allocator_proc(
            data, AllocMode_Alloc, size, align, null, 0, flags & ~AllocFlag_Zero
        ) or_return {old_ptr, err};

        if (old_size > 0) {
            mem_copy(new_ptr, old_ptr, old_size);
        }
        if (flags & AllocFlag_Zero) {
            err = mem_zero(ptr_add(new_ptr, old_size), size - old_size) or_else {
                heap_allocator_proc(data, AllocMode_Free, 0, 0, new_ptr, 0, AllocFlag_None);
                return {old_ptr, err};
            }
        }

        heap_allocator_proc(data, AllocMode_Free, 0, 0, old_ptr, 0, AllocFlag_None);
        return {new_ptr, none};
#endif
    }
    case AllocMode_FreeAll:
        return {null, AllocErr_InvalidMode};
    }
    cx_unreachable;
}

/** Returns the process heap allocator. **/
inln fn heap_allocator() noexce -> Allocator
{
    return {heap_allocator_proc, null};
}

// Arena allocator

// TODO:(manu) Extend functionality in relation with threads, virtual memory and context.

/**
    Fixed backing storage with a bump position used by `arena_allocator`.
    @rep
    - `data`: backing storage.
    - `cap`: backing-storage capacity in bytes.
    - `pos`: next allocation offset.
    @inv
    - `0 <= pos <= cap`; nonzero capacity requires non-null `data`.
    @inf
    - Individual frees are unsupported; only the latest allocation can resize in place.
**/
struct Arena
{
    byteptr  data{};
    isize    cap{};
    isize    pos{};
};

/** Allocates arena backing storage with capacity `cap`, propagating allocation failure. **/
fn arena_init(Arena& arena, isize cap) noexce -> ErrorCode
{
    auto [ptr, err] = mem_alloc(heap_allocator(), cap, DEF_ALIGN, AllocFlag_None) or_return err;
    arena.data = byteptr(ptr);
    arena.cap = cap;
    arena.pos = 0;
    return none;
}

/** Releases arena backing storage and resets its metadata. **/
fn arena_deinit(Arena& arena) noexce -> ErrorCode
{
    auto [_, err] = mem_free(heap_allocator(), arena.data);
    arena.data = null;
    arena.cap = 0;
    arena.pos = 0;
    return err;
}

/**
    Implements allocation, latest-block resizing, and bulk-reset requests for an arena.
    @arg
    - `data`: pointer to the `Arena` state.
    - `mode`: requested operation.
    - `size`: requested byte count for allocation and resize.
    - `align`: requested alignment; values below `DEF_ALIGN` are raised to it.
    - `old_ptr`: existing block for resize, or null to allocate.
    - `old_size`: byte size of the existing block for resize.
    - `flags`: request options, including optional byte-zeroing.
    @req
    - `data` points to a valid `Arena`.
    - `align` is a power of two.
    - For resize, `old_ptr` was returned by this arena and `old_size` matches its size.
    @ret
    - The allocated or resized pointer and `none`; bulk reset returns `null` and `none`.
    - `Err_InvalidArg` for non-positive `size`, negative `old_size`, or uninitialized storage.
    - `AllocErr_Exhausted` when the remaining capacity is insufficient.
    - `AllocErr_InvalidMode` for individual free.
    @inf
    - Only the latest allocation resizes in place; older blocks grow by allocate-copy.
    - Resize preserves the original block and bump position on failure.
**/
fn arena_allocator_proc(
    mutaptr    data,
    AllocMode  mode,
    isize      size,
    isize      align,
    mutaptr    old_ptr,
    isize      old_size,
    AllocFlag  flags
) noexce -> Res<mutaptr, ErrorCode> {
    Arena& arena = *cast(Arena*, data);
    switch (mode) {
    case AllocMode_Alloc: {
        if (size <= 0 || arena.data == null) {
            return {null, Err_InvalidArg};
        }
        if (align < DEF_ALIGN) {
            align = DEF_ALIGN;
        }
        // XXX:(manu)
        // cx_assert(is_power_of_two(align) && "`align` must be a power of 2");

        byteptr base = arena.data + arena.pos;
        uptr aligned = align_up(uptr(base), align);
        isize offset = isize(aligned - uptr(arena.data));
        if (offset > arena.cap || size > arena.cap - offset) {
            return {null, AllocErr_Exhausted};
        }

        mutaptr ptr = arena.data + offset;
        if (flags & AllocFlag_Zero) {
            auto err = mem_zero(ptr, size) or_return {null, err};
        }
        arena.pos = offset + size;
        return {ptr, none};
    }
    case AllocMode_Free:
        return {null, AllocErr_InvalidMode};
    case AllocMode_Resize: {
        if (old_ptr == null) {
            return arena_allocator_proc(data, AllocMode_Alloc, size, align, null, 0, flags);
        }
        if (size <= 0 || old_size < 0) {
            return {old_ptr, Err_InvalidArg};
        }

        // Resize the most recent allocation in place.
        if (byteptr(old_ptr) + old_size == arena.data + arena.pos) {
            if (size > old_size) {
                isize extra = size - old_size;
                if (extra > arena.cap - arena.pos) {
                    return {old_ptr, AllocErr_Exhausted};
                }
                if (flags & AllocFlag_Zero) {
                    auto err = mem_zero(ptr_add(old_ptr, old_size), extra) or_return {old_ptr, err};
                }
                arena.pos += extra;
            } else {
                arena.pos -= old_size - size;
            }
            return {old_ptr, none};
        }

        if (size <= old_size) {
            return {old_ptr, none};
        }

        isize prev_pos = arena.pos;
        auto [ptr, err] = arena_allocator_proc(
            data, AllocMode_Alloc, size, align, null, 0, flags & ~AllocFlag_Zero
        ) or_return {old_ptr, err};

        if (old_size > 0) {
            mem_copy(ptr, old_ptr, old_size);
        }
        if (flags & AllocFlag_Zero) {
            err = mem_zero(ptr_add(ptr, old_size), size - old_size) or_else {
                arena.pos = prev_pos;
                return {old_ptr, err};
            }
        }
        return {ptr, none};
    }
    case AllocMode_FreeAll:
        arena.pos = 0;
        return {null, none};
    }
    cx_unreachable;
}

/** Creates an allocator handle backed by `a`. **/
inln fn arena_allocator(Arena& a) noexce -> Allocator
{
    return {arena_allocator_proc, mutaptr(&a)};
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ALLOCATOR_HH
