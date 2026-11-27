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

odef cons AllocFlag AllocFlag_None    = 0;
odef cons AllocFlag AllocFlag_Zero    = BIT<0>;
odef cons AllocFlag AllocFlag_Default = AllocFlag_Zero;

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
    - For free, `align` is zero. `old_size` is zero for an unsized free and the allocation
      extent for a sized free. An allocator may reject unsupported requests.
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
    @req
    - `align` is a positive power of two.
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
    cx_assert(align > 0 && (align & (align - 1)) == 0);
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
    if (ptr == null) {
        return {null, none};
    }
    return a.call(a.data, AllocMode_Free, 0, 0, ptr, 0, AllocFlag_None);
}

/**
    Releases storage with its known allocation extent.
    @req
    - A non-null `ptr` belongs to `a`. `size` [B] is its positive allocation extent.
**/
inln fn mem_free_size(Allocator a, mutaptr ptr, isize size) noexce -> Res<mutaptr, ErrorCode>
{
    if (ptr == null) {
        return {null, none};
    }
    cx_assert(size > 0);
    return a.call(a.data, AllocMode_Free, 0, 0, ptr, size, AllocFlag_None);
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
    @req
    - `align` is a positive power of two.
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
    cx_assert(align > 0 && (align & (align - 1)) == 0);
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
fn _heap_allocator_proc(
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
            if (align - 1 > ISIZE_MAX - PTR_SIZE - size) {
                return {null, AllocErr_Exhausted};
            }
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
                return _heap_allocator_proc(data, AllocMode_Alloc, size, align, null, 0, flags);
            }
            if (size <= 0 || old_size < 0) {
                return {old_ptr, Err_InvalidArg};
            }
            if (size <= old_size) {
                return {old_ptr, none};
            }
#if CX_MANUAL_HEAP_ALLOC
            auto [new_ptr, err] = _heap_allocator_proc(
                data, AllocMode_Alloc, size, align, null, 0, flags & ~AllocFlag_Zero
            )
                or_return {old_ptr, err};

            if (old_size > 0) {
                mem_copy(new_ptr, old_ptr, old_size);
            }
            if (flags & AllocFlag_Zero) {
                err = mem_zero(ptr_add(new_ptr, old_size), size - old_size) or_else {
                    _heap_allocator_proc(data, AllocMode_Free, 0, 0, new_ptr, 0, AllocFlag_None);
                    return {old_ptr, err};
                }
            }

            _heap_allocator_proc(data, AllocMode_Free, 0, 0, old_ptr, 0, AllocFlag_None);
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
            auto [new_ptr, err] = _heap_allocator_proc(
                data, AllocMode_Alloc, size, align, null, 0, flags & ~AllocFlag_Zero
            )
                or_return {old_ptr, err};

            if (old_size > 0) {
                mem_copy(new_ptr, old_ptr, old_size);
            }
            if (flags & AllocFlag_Zero) {
                err = mem_zero(ptr_add(new_ptr, old_size), size - old_size) or_else {
                    _heap_allocator_proc(data, AllocMode_Free, 0, 0, new_ptr, 0, AllocFlag_None);
                    return {old_ptr, err};
                }
            }

            _heap_allocator_proc(data, AllocMode_Free, 0, 0, old_ptr, 0, AllocFlag_None);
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
    return {_heap_allocator_proc, null};
}

inln fn default_allocator() noexce -> Allocator
{
    return heap_allocator();
}

/** Allocates storage for one passive value without running C++ initializers. **/
template<PassiveType T>
fn cx_new(
    Allocator a = default_allocator(), AllocFlag flags = AllocFlag_Default
) noexce -> Res<T*, ErrorCode> {
    auto [ptr, err] = mem_alloc(a, size_of(T), align_of(T), flags)
        or_return {null, err};
    return {cast(T*, ::memmove(ptr, ptr, sizeof(T))), none};
}

/** Releases raw storage without destroying the object it may contain. **/
inln fn cx_free(mutaptr ptr, Allocator a = default_allocator()) noexce -> ErrorCode
{
    return mem_free(a, ptr).e1;
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ALLOCATOR_HH
