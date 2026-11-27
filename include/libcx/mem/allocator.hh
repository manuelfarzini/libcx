/** @file libcx/mem/allocator.hh **/

#ifndef CX_MEM_ALLOCATOR_HH
#define CX_MEM_ALLOCATOR_HH

#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/conf/type.hh"
#include "libcx/mem/common.hh"
#include "libcx/mem/pointer.hh"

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
    An allocator interface handle pairing a procedure with its context.
    @rep
    - `call`: the procedure implementing the supported operations.
    - `data`: the context passed to the procedure.
    @inf
    - Supported operations and failure behavior are allocator-specific.
    - Resize receives the previous allocation extent, not the logical length of an object.
    - For an unsized free, `old_size` and `align` are both zero. An allocator requiring
      this metadata rejects the operation without releasing the allocation.
**/
struct Allocator
{
    AllocProc  call;
    mutaptr    data;
};

/**
    Allocates aligned storage through the given allocator.
    @arg
    - `a`: the allocator.
    - `size`: the requested storage size [B].
    - `align`: the required alignment [B].
    - `flags`: the allocation options.
    @ret
    - `ptr, none` if the allocation succeeds.
    - `null, err` if the allocation fails.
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

/**
    Releases the storage at `ptr` without supplying its extent or alignment.
    @arg
    - `a`: the allocator that owns the storage.
    - `ptr`: the storage to release.
    @ret
    - `null, none` if the storage is released.
    - `null, err` if the release fails.
    @inf
    - The allocator must support release without size and alignment to accept this request.
      The heap supports it. Arenas only support bulk release.
**/
inln fn mem_free(Allocator a, mutaptr ptr) noexce -> Res<mutaptr, ErrorCode>
{
    return a.call(a.data, AllocMode_Free, 0, 0, ptr, 0, AllocFlag_None);
}

/**
    Releases storage with its known allocation extent and alignment.
    @req
    - `ptr`, `size` [B], and `align` [B] describe a live allocation belonging to `a`.
      `size` is the allocation extent, not the logical size of a shorter object in it.
**/
inln fn mem_free(
    Allocator a, mutaptr ptr, isize size, isize align
) noexce -> Res<mutaptr, ErrorCode> {
    return a.call(a.data, AllocMode_Free, 0, align, ptr, size, AllocFlag_None);
}

/**
    Resizes storage through the given allocator.
    @arg
    - `a`: the allocator that owns the storage.
    - `ptr`: the existing storage, or `null` to allocate new storage.
    - `old_size`: the existing allocation extent [B].
    - `new_size`: the requested storage size [B].
    - `align`: the required alignment [B].
    - `flags`: the resize options.
    @ret
    - `new_ptr, none` if the resize succeeds.
    - `ptr, err` if the resize fails and the allocator preserves the original storage.
    @inf
    - If `ptr` is `null`, this function allocates storage of `new_size` bytes.
    - Failure behavior depends on the allocator's resize contract.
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

/**
    Releases all storage managed by allocator `a` when the operation is supported.
    @arg
    - `a`: the allocator whose storage is released.
    @ret
    - `null, none` if all managed storage is released.
    - `null, err` if the operation fails or is unsupported.
**/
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

/**
    Allocates unaligned heap storage.
    @arg
    - `size`: the requested storage size [B].
    - `flags`: the allocation options.
    @ret
    - The allocated pointer if allocation succeeds.
    - `null` if allocation fails.
**/
inln fn heap_alloc(isize size, AllocFlag flags = AllocFlag_Default) noexce -> mutaptr
{
    if (flags & AllocFlag_Zero) {
        return ::calloc(1, usize(size));
    }
    return ::malloc(usize(size));
}

/**
    Resizes an unaligned heap block.
    @arg
    - `ptr`: the existing heap block.
    - `new_size`: the requested storage size [B].
    @ret
    - The resized block if the resize succeeds.
    - `null` if the resize fails.
**/
inln fn heap_resize(mutaptr ptr, isize new_size) noexce -> mutaptr
{
    return ::realloc(ptr, usize(new_size));
}

/**
    Releases an unaligned heap block.
    @arg
    - `ptr`: the heap block to release.
**/
inln fn heap_free(mutaptr ptr) noexce -> void
{
    ::free(ptr);
}

#endif

/**
    Handles allocation, release, and resize requests for the process heap.
    @arg
    - `data`: the context pointer, unused by the process heap.
    - `mode`: the requested allocator operation.
    - `size`: the requested storage size [B].
    - `align`: the required alignment [B].
    - `old_ptr`: the existing storage for release or resize, or `null` for allocation.
    - `old_size`: the existing storage size for resize [B].
    - `flags`: the allocation or resize options.
    @req
    - For allocation and resize, `align` is a power of two.
    - For release and resize, `old_ptr` points to storage returned by this allocator.
    - For resize, `old_size` is the size of the storage at `old_ptr`.
    @ret
    - `ptr, none` if allocation succeeds.
    - `null, none` if release succeeds.
    - `ptr, none` if resize succeeds.
    - `null, Err_InvalidArg` if allocation is requested with a non-positive `size`.
    - `old_ptr, Err_InvalidArg` if resize is requested with a non-positive `size`
      or a negative `old_size`.
    - `null, AllocErr_Exhausted` if allocation fails.
    - `old_ptr, AllocErr_Exhausted` if growing the existing storage fails.
    - `null, AllocErr_InvalidMode` if `mode` is `AllocMode_FreeAll`.
    - The error returned by `mem_zero` if zeroing fails.
    @inf
    - The platform selects manual over-allocation, CRT aligned functions, or `posix_memalign`.
    - Release needs only the pointer and ignores `old_size` and `align`.
    - Resize preserves the original storage if allocating a replacement fails.
    - If zeroing fails during resize, the manual and POSIX strategies preserve the original
      storage. The CRT strategy releases the resized block.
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
            cast(void**, ptr)[-1] = base;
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
            )
                or_return {old_ptr, err};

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
            )
                or_return {old_ptr, err};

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

/**
    Returns an allocator interface handle for the process heap.
    @ret
    - The process heap allocator.
**/
inln fn heap_allocator() noexce -> Allocator
{
    return {heap_allocator_proc, null};
}

// Arena allocator

// TODO:(manu) Extend functionality in relation with threads, virtual memory and context.

/**
    An arena over fixed backing storage with a bump position.
    @rep
    - `data`: the backing storage.
    - `cap`: the backing storage capacity [B].
    - `pos`: the offset of the next allocation [B].
    @inv
    - `0 <= pos <= cap`.
    - `data` is non-null when `cap` is nonzero.
    @inf
    - Individual frees are unsupported.
    - Only the latest allocation can resize in place.
**/
struct Arena
{
    byteptr  data{};
    isize    cap{};
    isize    pos{};
};

/**
    Allocates backing storage for an arena.
    @arg
    - `arena`: the arena to initialize.
    - `cap`: the requested backing storage capacity [B].
    @ret
    - `none` if the storage is allocated.
    - `Err_InvalidArg` if `cap` is non-positive.
    - The allocation error if the heap allocator cannot provide the storage.
    @req
    - `arena` does not currently own backing storage.
    @inf
    - On failure, the arena fields are unchanged.
**/
fn arena_init(Arena& arena, isize cap) noexce -> ErrorCode
{
    auto [ptr, err] = mem_alloc(heap_allocator(), cap, DEF_ALIGN, AllocFlag_None)
        or_return err;
    arena.data = byteptr(ptr);
    arena.cap = cap;
    arena.pos = 0;
    return none;
}

/**
    Releases the arena backing storage and resets its fields.
    @arg
    - `arena`: the arena to deinitialize.
    @ret
    - `none` if the storage is released.
    - The heap allocator error if releasing the storage fails.
    @inf
    - The arena fields are reset even when release fails.
**/
fn arena_deinit(Arena& arena) noexce -> ErrorCode
{
    auto [_, err] = mem_free(heap_allocator(), arena.data);
    arena.data = null;
    arena.cap = 0;
    arena.pos = 0;
    return err;
}

/**
    Handles allocation, release, resize, and bulk-reset requests for an arena.
    @arg
    - `data`: a pointer to the arena state.
    - `mode`: the requested allocator operation.
    - `size`: the requested storage size [B].
    - `align`: the required alignment [B].
    - `old_ptr`: the existing storage for resize, or `null` for allocation.
    - `old_size`: the existing storage size for resize [B].
    - `flags`: the allocation or resize options.
    @req
    - `data` points to a valid `Arena`.
    - `align` is a power of two.
    - For resize, `old_ptr` was returned by this arena and `old_size` matches its size.
    @ret
    - `ptr, none` if allocation or resize succeeds.
    - `null, none` if bulk reset succeeds.
    - `null, Err_InvalidArg` if allocation is requested with non-positive `size`
      or the arena is uninitialized.
    - `old_ptr, Err_InvalidArg` if resize is requested with non-positive `size`
      or negative `old_size`.
    - `null, AllocErr_Exhausted` if an allocation exceeds the remaining capacity.
    - `old_ptr, AllocErr_Exhausted` if a resize exceeds the remaining capacity.
    - `null, AllocErr_InvalidMode` if individual storage is released.
    - `null, err` if zeroing fails during allocation.
    - `old_ptr, err` if zeroing fails during manual or POSIX resize.
    - `null, err` if zeroing fails during CRT resize.
    @inf
    - The most recent allocation can resize in place.
    - An older allocation grows by allocating new storage and copying its live bytes.
    - A failed resize preserves the original allocation and arena position.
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
                auto err = mem_zero(ptr, size)
                    or_return {null, err};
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
                        auto err = mem_zero(ptr_add(old_ptr, old_size), extra)
                            or_return {old_ptr, err};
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
            )
                or_return {old_ptr, err};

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

/**
    Creates an allocator interface handle backed by an arena.
    @arg
    - `a`: the arena used to handle allocator requests.
    @ret
    - An allocator interface handle whose context points to `a`.
    @req
    - `a` remains alive while the allocator handle is in use.
**/
inln fn arena_allocator(Arena& a) noexce -> Allocator
{
    return {arena_allocator_proc, mutaptr(&a)};
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ALLOCATOR_HH
