/** @file libcx/base/allocator.hh **/

#ifndef CX_BASE_ALLOCATOR_HH
#define CX_BASE_ALLOCATOR_HH

#include "libcx/base/alloc_mode.hh"
#include "libcx/base/bit_set.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/slice.hh"
#include "libcx/base/tuple.hh"

#if !CX_SYSTEM_WIN
#    include <stdlib.h>
#endif

namespace cx {

enum AllocError : u8
{
    AllocError_None                = 0,
    AllocError_Exhausted           = 1,
    AllocError_InvalidPointer      = 2,
    AllocError_InvalidArgument     = 3,
    AllocError_ModeNotImplemented  = 4,
};

/** Describes an allocation; `-1` denotes an unknown size or alignment. **/
struct AllocQueryInfo
{
    mutaptr  ptr;
    ssize    size;
    ssize    align;
};

/**
    Implements one allocator operation.
    @req
    - Alloc and Resize receive a positive `size` and a positive power-of-two `align`.
    - Resize receives the pointer and exposed size of a live allocation.
    @inf
    - Alloc and Resize return exactly `size` exposed bytes on success.
    - Resize preserves the first `min(old_size, size)` bytes and preserves the old block on error.
    - The zeroing modes zero new bytes. Free receives zero for `old_size` on unsized release.
    - QueryFeatures and QueryInfo write a `bit_set<AllocMode>` or `AllocQueryInfo` through `old_ptr`.
**/
using AllocProc = proc (*)(
    mutaptr    data,
    AllocMode  mode,
    ssize      size,
    ssize      align,
    mutaptr    old_ptr,
    ssize      old_size,
    SourceLoc  loc
) noexce -> Res<Slice<u8>, AllocError>;

/** A handle pairing an allocator procedure and its state. **/
struct Allocator
{
    AllocProc  call;
    mutaptr    data;
};

fn _mem_alloc_bytes(
    Allocator alc, AllocMode mode, ssize size, ssize align, SourceLoc loc
) noexce -> Res<Slice<u8>, AllocError> {
    cx_assert(size >= 0 && is_power_of_two(align));
    if (size == 0) {
        return {{}, none};
    }
    cx_assert(alc.call);
    return alc.call(alc.data, mode, size, align, null, 0, loc);
}

/** Allocates an aligned, zeroed region. **/
fn mem_alloc_bytes(
    Allocator alc, ssize size, ssize align = DEF_ALIGN, SourceLoc loc = source_location()
) noexce -> Res<Slice<u8>, AllocError> {
    return _mem_alloc_bytes(alc, AllocMode_Alloc, size, align, loc);
}

/** Allocates an aligned region without requesting zeroing. **/
fn mem_alloc_bytes_non_zeroed(
    Allocator alc, ssize size, ssize align = DEF_ALIGN, SourceLoc loc = source_location()
) noexce -> Res<Slice<u8>, AllocError> {
    return _mem_alloc_bytes(alc, AllocMode_AllocNonZeroed, size, align, loc);
}

/** Allocates an aligned, zeroed region and returns its address. **/
fn mem_alloc(
    Allocator alc, ssize size, ssize align = DEF_ALIGN, SourceLoc loc = source_location()
) noexce -> Res<mutaptr, AllocError> {
    auto [bytes, err] = mem_alloc_bytes(alc, size, align, loc);
    return {bytes.buf, err};
}

fn mem_alloc_non_zeroed(
    Allocator alc, ssize size, ssize align = DEF_ALIGN, SourceLoc loc = source_location()
) noexce -> Res<mutaptr, AllocError> {
    auto [bytes, err] = mem_alloc_bytes_non_zeroed(alc, size, align, loc);
    return {bytes.buf, err};
}

/**
    Releases `ptr` through its allocator without providing its size.
    @req
    - A nonnull `ptr` refers to a live allocation from `alc`.
**/
fn mem_free(Allocator alc, mutaptr ptr, SourceLoc loc = source_location()) noexce -> AllocError
{
    if (!ptr) {
        return none;
    }
    cx_assert(alc.call);
    return get<1>(alc.call(alc.data, AllocMode_Free, 0, 0, ptr, 0, loc));
}

/**
    Releases `ptr` through its allocator.
    @req
    - A nonnull `ptr` refers to a live allocation of exactly `size` exposed bytes from `alc`.
**/
fn mem_free_size(
    Allocator alc, mutaptr ptr, ssize size, SourceLoc loc = source_location()
) noexce -> AllocError {
    if (!ptr) {
        return none;
    }
    cx_assert(alc.call && size > 0);
    return get<1>(alc.call(alc.data, AllocMode_Free, 0, 0, ptr, size, loc));
}

/** Releases an entire allocation represented by `bytes`. **/
fn mem_free_bytes(
    Allocator alc, Slice<u8> bytes, SourceLoc loc = source_location()
) noexce -> AllocError {
    return mem_free_size(alc, bytes.buf, bytes.len, loc);
}

/** Releases or resets all allocations if the allocator supports it. **/
fn mem_free_all(Allocator alc, SourceLoc loc = source_location()) noexce -> AllocError
{
    cx_assert(alc.call);
    return get<1>(alc.call(alc.data, AllocMode_FreeAll, 0, 0, null, 0, loc));
}

/** Queries the modes advertised by `alc`. **/
fn mem_query_features(
    Allocator alc, SourceLoc loc = source_location()
) noexce -> Res<bit_set<AllocMode>, AllocError> {
    cx_assert(alc.call);
    bit_set<AllocMode> modes = none;
    auto [bytes, err] = alc.call(alc.data, AllocMode_QueryFeatures, 0, 0, &modes, 0, loc);
    return {modes, err};
}

/** Queries the size and alignment of a live allocation. **/
fn mem_query_info(
    Allocator alc, mutaptr ptr, SourceLoc loc = source_location()
) noexce -> Res<AllocQueryInfo, AllocError> {
    cx_assert(alc.call);
    AllocQueryInfo info{ptr, -1, -1};
    auto [bytes, err] = alc.call(alc.data, AllocMode_QueryInfo, 0, 0, &info, 0, loc);
    return {info, err};
}

fn _mem_resize_bytes(
    Allocator  alc,
    AllocMode  mode,
    mutaptr    ptr,
    ssize      old_size,
    ssize      new_size,
    ssize      align,
    SourceLoc  loc
) noexce -> Res<Slice<u8>, AllocError> {
    cx_assert(new_size >= 0 && is_power_of_two(align));
    auto alloc_mode = mode == AllocMode_Resize ? AllocMode_Alloc : AllocMode_AllocNonZeroed;
    if (!ptr) {
        return _mem_alloc_bytes(alc, alloc_mode, new_size, align, loc);
    }
    if (new_size == 0) {
        return {{}, mem_free_size(alc, ptr, old_size, loc)};
    }
    if (new_size == old_size && is_aligned(ptr, align)) {
        return {byte_slice(ptr, old_size), none};
    }

    cx_assert(alc.call && old_size > 0);
    auto [bytes, err] = alc.call(alc.data, mode, new_size, align, ptr, old_size, loc);
    if (err != AllocError_ModeNotImplemented) {
        return {bytes, err};
    }

    // The fallback needs individual release, including if it must release the replacement.
    auto [modes, query_err] = mem_query_features(alc, loc);
    if (query_err || !contains(modes, AllocMode_Free)) {
        return {{}, err};
    }

    auto [replacement, alloc_err] = _mem_alloc_bytes(alc, alloc_mode, new_size, align, loc);
    if (alloc_err) {
        return {{}, alloc_err};
    }
    mem_copy_no_over(mutaptr(replacement.buf), readptr(ptr), min2(old_size, new_size));
    err = mem_free_size(alc, ptr, old_size, loc) or_else {
        AllocError cleanup_err = mem_free_bytes(alc, replacement, loc);
        cx_assert_hard(!cleanup_err, "allocator could not release the replacement");
        return {{}, err};
    }
    return {replacement, none};
}

/**
    Changes the size or alignment of an allocation, preserving its prefix and zeroing growth.
    @req
    - `new_size` is nonnegative and `align` is a positive power of two.
    - A nonnull `ptr` refers to a live allocation of exactly `old_size` exposed bytes from `alc`.
    @ret
    - The new allocation and `none` on success. A zero new size releases the allocation.
    - An empty slice and an error on failure; the old allocation remains valid.
**/
fn mem_resize_bytes(
    Allocator  alc,
    mutaptr    ptr,
    ssize      old_size,
    ssize      new_size,
    ssize      align     =  DEF_ALIGN,
    SourceLoc  loc       =  source_location()
) noexce -> Res<Slice<u8>, AllocError> {
    return _mem_resize_bytes(alc, AllocMode_Resize, ptr, old_size, new_size, align, loc);
}

/** Like `mem_resize_bytes`, without requesting zeroing of newly exposed bytes. **/
fn mem_resize_bytes_non_zeroed(
    Allocator  alc,
    mutaptr    ptr,
    ssize      old_size,
    ssize      new_size,
    ssize      align     =  DEF_ALIGN,
    SourceLoc  loc       =  source_location()
) noexce -> Res<Slice<u8>, AllocError> {
    return _mem_resize_bytes(alc, AllocMode_ResizeNonZeroed, ptr, old_size, new_size, align, loc);
}

/** Resizes an aligned region and returns its address. **/
fn mem_resize(
    Allocator  alc,
    mutaptr    ptr,
    ssize      old_size,
    ssize      new_size,
    ssize      align     =  DEF_ALIGN,
    SourceLoc  loc       =  source_location()
) noexce -> Res<mutaptr, AllocError> {
    auto [bytes, err] = mem_resize_bytes(alc, ptr, old_size, new_size, align, loc);
    return {bytes.buf, err};
}

fn mem_resize_non_zeroed(
    Allocator  alc,
    mutaptr    ptr,
    ssize      old_size,
    ssize      new_size,
    ssize      align     =  DEF_ALIGN,
    SourceLoc  loc       =  source_location()
) noexce -> Res<mutaptr, AllocError> {
    auto [bytes, err] = mem_resize_bytes_non_zeroed(alc, ptr, old_size, new_size, align, loc);
    return {bytes.buf, err};
}

// Native heap operations use the platform's natural alignment.

fn _heap_alloc(ssize size, b32 zero) noexce -> mutaptr
{
#if CX_SYSTEM_WIN
    return ::HeapAlloc(::GetProcessHeap(), zero ? HEAP_ZERO_MEMORY : 0, usize(size));
#else
    if (zero) {
        return ::calloc(1, usize(size));
    }
    return ::malloc(usize(size));
#endif
}

fn _heap_resize(mutaptr ptr, ssize size) noexce -> mutaptr
{
#if CX_SYSTEM_WIN
    return ::HeapReAlloc(::GetProcessHeap(), 0, ptr, usize(size));
#else
    return ::realloc(ptr, usize(size));
#endif
}

fn _heap_free(mutaptr ptr) noexce -> AllocError
{
#if CX_SYSTEM_WIN
    if (!::HeapFree(::GetProcessHeap(), 0, ptr)) {
        return AllocError_InvalidPointer;
    }
#else
    ::free(ptr);
#endif
    return none;
}

fn _heap_alloc_aligned(ssize size, ssize align, b32 zero) noexce -> Res<Slice<u8>, AllocError>
{
    align = max2(align, PTR_ALIGN);
    ssize overhead = PTR_SIZE + (align - 1);
    if (size > MAX_SSIZE - overhead) {
        return {{}, AllocError_Exhausted};
    }
    mutaptr base = _heap_alloc(size + overhead, zero);
    if (!base) {
        return {{}, AllocError_Exhausted};
    }
    auto ptr = align_up(ptr_add(base, PTR_SIZE), align);
    mem_copy_no_over(ptr_sub(ptr, PTR_SIZE), readptr(&base), PTR_SIZE);
    return {byte_slice(ptr, size), none};
}

fn _heap_free_aligned(mutaptr ptr) noexce -> AllocError
{
    mutaptr base;
    mem_copy_no_over(mutaptr(&base), ptr_sub(ptr, PTR_SIZE), PTR_SIZE);
    return _heap_free(base);
}

fn _heap_resize_aligned(
    mutaptr ptr, ssize old_size, ssize size, ssize align, b32 zero
) noexce -> Res<Slice<u8>, AllocError> {
    mutaptr base;
    mem_copy_no_over(mutaptr(&base), ptr_sub(ptr, PTR_SIZE), PTR_SIZE);

    Slice<u8> bytes;
    if (align <= PTR_ALIGN && uptr(ptr) - uptr(base) == uptr(PTR_SIZE)) {
        // The payload stays at a fixed offset even if the native heap moves the block.
        if (size > MAX_SSIZE - PTR_SIZE) {
            return {{}, AllocError_Exhausted};
        }
        base = _heap_resize(base, size + PTR_SIZE);
        if (!base) {
            return {{}, AllocError_Exhausted};
        }
        mem_copy_no_over(base, readptr(&base), PTR_SIZE);
        bytes = byte_slice(ptr_add(base, PTR_SIZE), size);
    } else {
        auto [replacement, err] = _heap_alloc_aligned(size, align, false) or_return {{}, err};
        bytes = replacement;
        mem_copy_no_over(mutaptr(bytes.buf), readptr(ptr), min2(size, old_size));
        err = _heap_free(base) or_else {
            AllocError cleanup_err = _heap_free_aligned(bytes.buf);
            cx_assert_hard(!cleanup_err, "heap could not release the replacement");
            return {{}, err};
        }
    }
    if (zero && size > old_size) {
        mem_zero(bytes.buf + old_size, size - old_size);
    }
    return {bytes, none};
}

fn _heap_allocator_proc(
    mutaptr, AllocMode mode, ssize size, ssize align, mutaptr ptr, ssize old_size, SourceLoc
) noexce -> Res<Slice<u8>, AllocError> {
    switch (mode) {
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
            return _heap_alloc_aligned(size, align, mode == AllocMode_Alloc);
        case AllocMode_Free:
            if (!ptr) {
                return {{}, none};
            }
            return {{}, _heap_free_aligned(ptr)};
        case AllocMode_Resize:
        case AllocMode_ResizeNonZeroed:
            return _heap_resize_aligned(ptr, old_size, size, align, mode == AllocMode_Resize);
        case AllocMode_QueryFeatures:
            *cast(bit_set<AllocMode>*, ptr) = HEAP_ALLOC_MODES;
            return {{}, none};
        default:
            return {{}, AllocError_ModeNotImplemented};
    }
}

/** Returns the aligned process-heap allocator. **/
cons fn heap_allocator() noexce -> Allocator
{
    return {_heap_allocator_proc, null};
}

/** Returns the allocator used in a fresh context. **/
cons fn default_allocator() noexce -> Allocator
{
    return heap_allocator();
}

fn _nil_allocator_proc(
    mutaptr, AllocMode mode, ssize size, ssize, mutaptr, ssize, SourceLoc
) noexce -> Res<Slice<u8>, AllocError> {
    switch (mode) {
        case AllocMode_Free:
            return {{}, none};
        case AllocMode_Resize:
        case AllocMode_ResizeNonZeroed:
            if (size == 0) {
                return {{}, none};
            }
            [[fallthrough]];
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
            return {{}, AllocError_Exhausted};
        default:
            return {{}, AllocError_ModeNotImplemented};
    }
}

/** Returns an allocator that supplies no storage and treats release as a no-op. **/
cons fn nil_allocator() noexce -> Allocator
{
    return {_nil_allocator_proc, null};
}

fn _panic_allocator_proc(
    mutaptr, AllocMode mode, ssize size, ssize, mutaptr ptr, ssize, SourceLoc loc
) noexce -> Res<Slice<u8>, AllocError> {
    switch (mode) {
        case AllocMode_QueryFeatures:
            *cast(bit_set<AllocMode>*, ptr) = bit_set_of(AllocMode_QueryFeatures);
            break;
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
        case AllocMode_Resize:
        case AllocMode_ResizeNonZeroed:
            if (size > 0) {
                _assert_failure(loc, "Panic", "", "panic allocator: allocation or resize");
            }
            break;
        case AllocMode_Free:
            if (ptr) {
                _assert_failure(loc, "Panic", "", "panic allocator: release");
            }
            break;
        default:
            _assert_failure(loc, "Panic", "", "panic allocator: unsupported operation");
    }
    return {{}, none};
}

/** Returns an allocator that traps on storage operations. **/
cons fn panic_allocator() noexce -> Allocator
{
    return {_panic_allocator_proc, null};
}

// The runtime arena belongs to the default temporary allocator.

odef cons ssize DEFAULT_TEMP_ALLOCATOR_BACKING_SIZE = 4 * 1024 * 1024;

struct _MemoryBlock
{
    _MemoryBlock*  prev;
    Allocator      backing;
    byteptr        base;
    ssize          used;
    ssize          cap;
};

struct _Arena
{
    Allocator      backing;
    _MemoryBlock*  block;
    usize          total_used;
    usize          total_cap;
    ssize          min_block_size;
    ssize          temp_count;
};

/** State for the growing temporary allocator. An empty aggregate can be used immediately. **/
struct DefaultTempAllocator
{
    _Arena arena;
};

/** A temporary allocation checkpoint. Checkpoints on the same arena nest in LIFO order. **/
struct ArenaTemp
{
    _Arena*        arena;
    _MemoryBlock*  block;
    ssize          used;
};

fn _arena_new_block(_Arena& arena, ssize cap, ssize align, SourceLoc loc) noexce -> AllocError
{
    align = max2(align, max2(align_of(_MemoryBlock), DEF_ALIGN));
    ssize offset = align_up(size_of(_MemoryBlock), align);
    if (cap > MAX_SSIZE - offset) {
        return AllocError_Exhausted;
    }
    Allocator backing = arena.backing.call ? arena.backing : default_allocator();
    auto [data, err] = mem_alloc_bytes(backing, cap + offset, align, loc) or_return err;
    auto block = _storage_as<_MemoryBlock>(data.buf, 1);
    *block = {arena.block, backing, data.buf + offset, 0, data.len - offset};
    arena.backing = backing;
    arena.block = block;
    arena.total_cap += usize(block->cap);
    return none;
}

fn _arena_release_block(_Arena& arena, SourceLoc loc) noexce -> AllocError
{
    auto block = arena.block;
    auto prev = block->prev;
    ssize cap = block->cap;
    ssize used = block->used;
    ssize offset = ptr_diff(block, block->base);
    auto err = mem_free_size(block->backing, block, offset + cap, loc) or_return err;
    arena.block = prev;
    arena.total_cap -= usize(cap);
    arena.total_used -= usize(used);
    return none;
}

fn _arena_alloc(
    _Arena& arena, ssize size, ssize align, SourceLoc loc
) noexce -> Res<Slice<u8>, AllocError> {
    auto block = arena.block;
    auto padding = block ? ssize(-uptr(block->base + block->used) & uptr(align - 1)) : 0;
    if (!block || padding > block->cap - block->used ||
        size > block->cap - block->used - padding)
    {
        if (size > MAX_SSIZE - (align - 1)) {
            return {{}, AllocError_Exhausted};
        }
        ssize minimum = arena.min_block_size ? arena.min_block_size :
                                               DEFAULT_TEMP_ALLOCATOR_BACKING_SIZE;
        auto err = _arena_new_block(arena, max2(align_up(size, align), minimum), align, loc)
          or_return {{}, err};
        block = arena.block;
        padding = 0;
    }
    auto ptr = block->base + block->used + padding;
    block->used += padding + size;
    arena.total_used += usize(padding + size);
    return {{ptr, size}, none};
}

fn _arena_resize(
    _Arena& arena, mutaptr ptr, ssize old_size, ssize size, ssize align, SourceLoc loc
) noexce -> Res<Slice<u8>, AllocError> {
    if (is_aligned(ptr, align)) {
        if (size <= old_size) {
            return {byte_slice(ptr, size), none};
        }
        auto block = arena.block;
        if (block) {
            uptr start = uptr(ptr) - uptr(block->base);
            if (start <= uptr(block->used) && uptr(old_size) == uptr(block->used) - start &&
                uptr(size) <= uptr(block->cap) - start)
            {
                block->used += size - old_size;
                arena.total_used += usize(size - old_size);
                return {byte_slice(ptr, size), none};
            }
        }
    }
    auto [bytes, err] = _arena_alloc(arena, size, align, loc) or_return {{}, err};
    mem_copy_no_over(mutaptr(bytes.buf), readptr(ptr), min2(old_size, size));
    return {bytes, none};
}

fn _arena_reset(_Arena& arena, SourceLoc loc) noexce -> AllocError
{
    while (arena.block && arena.block->prev) {
        auto err = _arena_release_block(arena, loc) or_return err;
    }
    if (arena.block) {
        mem_zero(arena.block->base, arena.block->used);
        arena.block->used = 0;
    }
    arena.total_used = 0;
    return none;
}

fn _default_temp_allocator_proc(
    mutaptr    data,
    AllocMode  mode,
    ssize      size,
    ssize      align,
    mutaptr    ptr,
    ssize      old_size,
    SourceLoc  loc
) noexce -> Res<Slice<u8>, AllocError> {
    auto& arena = cast(DefaultTempAllocator*, data)->arena;
    switch (mode) {
        case AllocMode_Alloc:
        case AllocMode_AllocNonZeroed:
            return _arena_alloc(arena, size, align, loc);
        case AllocMode_Resize:
        case AllocMode_ResizeNonZeroed:
            return _arena_resize(arena, ptr, old_size, size, align, loc);
        case AllocMode_FreeAll:
            cx_assert(arena.temp_count == 0);
            return {{}, _arena_reset(arena, loc)};
        case AllocMode_QueryFeatures:
            *cast(bit_set<AllocMode>*, ptr) = ARENA_ALLOC_MODES;
            return {{}, none};
        default:
            return {{}, AllocError_ModeNotImplemented};
    }
}

/**
    Initializes the first block of a temporary allocator.
    @req
    - `state` is empty, and `backing` supports individual sized release.
**/
fn default_temp_allocator_init(
    DefaultTempAllocator& state, ssize size, Allocator backing, SourceLoc loc = source_location()
) noexce -> AllocError {
    cx_assert(!state.arena.block && state.arena.temp_count == 0 && backing.call && size >= 0);
    _Arena arena{};
    arena.backing = backing;
    arena.min_block_size = max2(size, ssize(4096));
    auto err = _arena_new_block(arena, arena.min_block_size, DEF_ALIGN, loc) or_return err;
    state.arena = arena;
    return none;
}

/** Releases all backing blocks. `state` must have no outstanding checkpoints. **/
fn default_temp_allocator_destroy(
    DefaultTempAllocator& state, SourceLoc loc = source_location()
) noexce -> AllocError {
    auto& arena = state.arena;
    cx_assert(arena.temp_count == 0);
    while (arena.block) {
        auto err = _arena_release_block(arena, loc) or_return err;
    }
    state = {};
    return none;
}

/** Returns a handle to temporary storage in `state`. Individual release is unsupported. **/
cons fn default_temp_allocator(DefaultTempAllocator& state) noexce -> Allocator
{
    return {_default_temp_allocator_proc, &state};
}

/** Records a checkpoint in `state`. **/
fn default_temp_allocator_temp_begin(DefaultTempAllocator& state) noexce -> ArenaTemp
{
    auto& arena = state.arena;
    arena.temp_count += 1;
    return {&arena, arena.block, arena.block ? arena.block->used : 0};
}

/** Rolls back the last checkpoint. A failed release can be retried with the same checkpoint. **/
fn default_temp_allocator_temp_end(
    ArenaTemp tmp, SourceLoc loc = source_location()
) noexce -> AllocError {
    if (!tmp.arena) {
        return none;
    }
    auto& arena = *tmp.arena;
    cx_assert(arena.temp_count > 0);
    if (tmp.block) {
        while (arena.block != tmp.block) {
            cx_assert(arena.block);
            auto err = _arena_release_block(arena, loc) or_return err;
        }
        cx_assert(tmp.used <= tmp.block->used);
        ssize released = tmp.block->used - tmp.used;
        mem_zero(tmp.block->base + tmp.used, released);
        tmp.block->used = tmp.used;
        arena.total_used -= usize(released);
    } else {
        auto err = _arena_reset(arena, loc) or_return err;
    }
    arena.temp_count -= 1;
    return none;
}

/** Discards the last checkpoint without reclaiming its allocations. **/
fn default_temp_allocator_temp_ignore(ArenaTemp tmp) noexce -> void
{
    cx_assert(tmp.arena && tmp.arena->temp_count > 0);
    tmp.arena->temp_count -= 1;
}

}       // namespace cx
#endif  // CX_BASE_ALLOCATOR_HH
