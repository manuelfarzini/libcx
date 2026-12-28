/** @file libcx/mem/__alloc_typed.hh **/

#ifndef CX_MEM_ALLOC_TYPED_HH
#define CX_MEM_ALLOC_TYPED_HH

#include "libcx/conf/type.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/base/alloc_mode.hh"
#include "libcx/trait/types.hh"
#include "libcx/concept/lifetime.hh"
#include "libcx/mem/common.hh"
#include "libcx/mem/pointer.hh"
// Prelude

namespace cx {
inline namespace mem {

// Allocator contract

template<typename Alc> concept SomeAllocator = requires(Alc& alc, mutaptr old_ptr, isize old_size, isize new_size,
                                 isize old_align, isize new_align) {
    { aligned_alloc(alc, new_size, new_align) } noexce -> SameAs<Res<mutaptr, ErrorCode>>;

    {
        aligned_resize(alc, old_ptr, old_size, new_size, old_align, new_align)
    } noexce -> SameAs<Res<mutaptr, ErrorCode>>;

    { aligned_free(alc, old_ptr) } noexce -> SameAs<ErrorCode>;

    // { aligned_free_all(alc, old_ptr) } noexce -> SameAs<ErrorCode>;
};
// Allocator public API

// Static allocator interface.

#define ALIGNED_ALLOC(name, Alc)                                 \
    cons fn name(Alc& alc, isize size, isize align = DEF_ALIGN, \
                 AllocMode mode = AllocMode_Alloc) noexce -> Res<mutaptr, ErrorCode>

#define ALIGNED_RESIZE(name, Alc)                                           \
    cons fn name(Alc& alc, mutaptr old_ptr, isize old_size, isize new_size, \
                 isize old_align = DEF_ALIGN, isize new_align = DEF_ALIGN,  \
                 AllocMode mode = AllocMode_Resize) noexce -> Res<mutaptr, ErrorCode>

#define ALIGNED_FREE(name, Alc) cons fn name(Alc& alc, mutaptr ptr) noexce -> ErrorCode

// Runtime allocator interface.

#define ALIGNED_ALLOC_VIEW(name)                               \
    fn name(mutaptr alc, isize size, isize align = DEF_ALIGN, \
            AllocMode mode = AllocMode_Alloc) noexce -> Res<mutaptr, ErrorCode>

#define ALIGNED_RESIZE_VIEW(name)                                         \
    fn name(mutaptr alc, mutaptr old_ptr, isize old_size, isize new_size, \
            isize old_align = DEF_ALIGN, isize new_align = DEF_ALIGN,     \
            AllocMode mode = AllocMode_Resize) noexce -> Res<mutaptr, ErrorCode>

#define ALIGNED_FREE_VIEW(name) fn name(mutaptr alc, mutaptr ptr) noexce -> ErrorCode
// Allocator view runtime adapter

// Allocator view definition.

using AlignedFreeView = proc(mutaptr data, mutaptr ptr) noexce -> ErrorCode;

using AlignedAllocView = proc(mutaptr data, isize size, isize align, AllocMode mode) noexce
    -> Res<mutaptr, ErrorCode>;

using AlignedResizeView = proc(mutaptr data, mutaptr old_ptr, isize old_size, isize new_size,
                               isize old_align, isize new_align, AllocMode mode) noexce
    -> Res<mutaptr, ErrorCode>;

//  fn DoSomethingHuge(Alc: allocator_view_t) -> error_code_t;

struct AllocatorView
{
    mutaptr             data;
    AlignedAllocView*   alloc;
    AlignedResizeView*  resize;
    AlignedFreeView*    free;
};

template<SomeAllocator Alc>
ALIGNED_ALLOC_VIEW(aligned_alloc_view)
{
    return aligned_alloc(*cast(Alc*, alc), size, align, mode);
}

template<SomeAllocator Alc>
ALIGNED_RESIZE_VIEW(aligned_resize_view)
{
    return aligned_resize(
        *cast(Alc*, alc), old_ptr, old_size, new_size, old_align, new_align, mode
    );
}

template<SomeAllocator Alc>
ALIGNED_FREE_VIEW(aligned_free_view)
{
    return aligned_free(*cast(Alc*, alc), ptr);
}

// Allocator view dispatcher.

ALIGNED_ALLOC(aligned_alloc, AllocatorView)
{
    return alc.alloc(alc.data, size, align, mode);
}

ALIGNED_RESIZE(aligned_resize, AllocatorView)
{
    return alc.resize(alc.data, old_ptr, old_size, new_size, old_align, new_align, mode);
}

ALIGNED_FREE(aligned_free, AllocatorView)
{
    return alc.free(alc.data, ptr);
}

template<SomeAllocator Alc>
nodisc fn allocator_view(Alc& alc) noexce -> AllocatorView
{
    return AllocatorView{mutaptr(&alc), aligned_alloc_view<Alc>, aligned_resize_view<Alc>,
                         aligned_free_view<Alc>};
}
// Heap allocator definition

struct HeapAllocator
{};

odef HeapAllocator HEAP_ALLOCATOR{};

ALIGNED_FREE(aligned_free, HeapAllocator)
{
    // XXX:(manu)
    // - Should return void? Should passing a null pointer be an error?
    cx_unused(alc);
    if (ptr != null) like {
        ::free(cast(void**, ptr)[-1]);
    }
    return none;
}

ALIGNED_ALLOC(aligned_alloc, HeapAllocator)
{
    // XXX:(manu)
    // - Should I impose bytes % align == 0 like std::aligned_alloc?
    // - What if size < 0? Should I implement some logic?
    cx_unused(alc);
    if (size <= 0) {
        return {null, Err_InvalidArg};
    }
    if (align < DEF_ALIGN) {
        align = DEF_ALIGN;
    }
    // assert(is_power_of_two(align) && "`align` must be a power of 2");

    if (align - 1 > ISIZE_MAX - PTR_SIZE - size) {
        return {null, AllocErr_Exhausted};
    }
    isize space = PTR_SIZE + (align - 1) + size;
    mutaptr alloced_mem = mode == AllocMode_Alloc ? ::calloc(1, usize(space)) :
                                                  ::malloc(usize(space));
    if (alloced_mem == null) {
        return {null, AllocErr_Exhausted};
    }

    mutaptr aligned_mem = align_up(ptr_add(alloced_mem, PTR_SIZE), align);
    (cast(void**, aligned_mem))[-1] = alloced_mem;

    return {aligned_mem, none};
}

/**
    @ret
    - `[new_ptr, none]` on success
    - An error on failure, leaving the previous allocation live.
**/
ALIGNED_RESIZE(aligned_resize, HeapAllocator)
{
    if (new_size <= 0) {
        aligned_free(alc, old_ptr);
        return {null, none};
    }

    if (old_ptr == null) {
        auto op = mode == AllocMode_Resize ? AllocMode_Alloc : AllocMode_AllocNonZeroed;
        return aligned_alloc(alc, new_size, new_align, op);
    }

    if (new_size == old_size && new_align <= old_align) {
        return {old_ptr, none};
    }
    // The aligned payload can change offset when the underlying block moves.
    auto [ptr, err] = aligned_alloc(alc, new_size, new_align, AllocMode_AllocNonZeroed)
        or_return {null, err};
    mem_copy(ptr, old_ptr, cx_min2(old_size, new_size));
    if (mode == AllocMode_Resize && new_size > old_size) {
        mem_zero(ptr_add(ptr, old_size), new_size - old_size);
    }
    aligned_free(alc, old_ptr);
    return {ptr, none};
}

template<PassiveType T>
cons fn aligned_alloc_type(HeapAllocator alc, isize num) -> Res<T*, ErrorCode>
{
    auto [ptr, err] = aligned_alloc(alc, num * size_of(T), align_of(T)) or_return {null, err};
    return {cast(T*, ptr), err};
}
// Arena allocator definition

struct Arena
{
    byteptr  data{};
    isize    data_cap{};
    isize    curr_off{};
    isize    prev_off{};
};

struct ArenaAllocator
{
    Arena& arena;
};
static_assert(size_of(ArenaAllocator) == PTR_SIZE);

cons fn arena_init(Arena& arena, isize cap) noexce -> ErrorCode
{
    auto [ptr, err] = aligned_alloc(HEAP_ALLOCATOR, cap, DEF_ALIGN) or_return err;
    arena.data = byteptr(ptr);
    arena.data_cap = cap;
    arena.curr_off = 0;
    arena.prev_off = 0;
    return none;
}

cons fn arena_allocator(Arena& arena) -> ArenaAllocator
{
    return ArenaAllocator{arena};
}

ALIGNED_FREE(aligned_free, ArenaAllocator)
{
    cx_unused(alc);
    cx_unused(ptr);
    return AllocErr_InvalidMode;
}

// NOTE:(manu) Actually super basic version, should implement virtual mem allocator too.
ALIGNED_ALLOC(aligned_alloc, ArenaAllocator)
{
    byteptr old_ptr = ptr_add(alc.arena.data, alc.arena.curr_off);
    isize off = align_up(isize(old_ptr), align) - isize(alc.arena.data);
    if (off + size <= alc.arena.data_cap) {
        mutaptr ptr = ptr_add(alc.arena.data, off);
        alc.arena.prev_off = off;
        alc.arena.curr_off = off + size;
        if (mode == AllocMode_Alloc) {
            mem_zero(ptr, size);
        }
        return {ptr, none};
    }
    return {null, AllocErr_Exhausted};
}

static_assert(SomeAllocator<HeapAllocator>);
// static_assert(SomeAllocator<ArenaAllocator>);
// static_assert(SomeAllocator<AllocatorView>);

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_ALLOC_TYPED_HH
