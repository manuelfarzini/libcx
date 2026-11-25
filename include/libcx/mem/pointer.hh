/** @file libcx/mem/pointer.hh **/

#ifndef CX_MEM_POINTER_HH
#define CX_MEM_POINTER_HH

#include "libcx/conf.hh"
#include "libcx/concept/type.hh"

namespace cx {
inline namespace mem {

// TODO:(manu) Implement without relying on standrd library
//  /**
//      Prints the full address of `ptr` in hex.
//
//      @arg
//      - `ptr`: the pointer to print
//  **/
//  onedef fn print_full_ptr(mutaptr ptr) noexce -> void
//  {
//      printf("%0*" PRIXPTR "\n", int(size_of(uptr) * 2), uptr(ptr));
//  }

/**
    Aligns `ptr` upward to the `aln` boundary.
    @arg
    - `ptr`: the pointer to align.
    - `aln`: the requested alignment [B].
    @ret
    - The aligned pointer.
    @req
    - `aln` is a power of two.
**/
inln cons fn align_up(mutaptr ptr, isize aln) noexce -> mutaptr
{
    cx_assert(aln > 0 && (aln & (aln - 1)) == 0);
    return mutaptr((uptr(ptr) + (aln - 1)) & ~(aln - 1));
}

/**
    Aligns the integer address `ptr` upward to the `aln` boundary.
    @arg
    - `ptr`: the address to align.
    - `aln`: the requested alignment [B].
    @ret
    - The aligned pointer.
    @req
    - `aln` is a power of two.
**/
inln cons fn align_up(uptr ptr, isize aln) noexce -> uptr
{
    cx_assert(aln > 0 && (aln & (aln - 1)) == 0);
    return (ptr + (aln - 1)) & ~(uptr(aln - 1));
}

/**
    Aligns `off` upward to the `aln` boundary.
    @arg
    - `off`: the offset or size [B].
    - `aln`: the requested alignment [B].
    @ret
    - The aligned offset or size.
    @req
    - `aln` is a power of two.
**/
inln cons fn align_up(isize off, isize aln) noexce -> isize
{
    cx_assert(aln > 0 && (aln & (aln - 1)) == 0);
    return (off + (aln - 1)) & ~(aln - 1);
}

/**
    Aligns `ptr` upward to the alignment of `Tp`.
    @par
    - `Tp`: the type whose alignment is used.
    @arg
    - `ptr`: the pointer to align.
    @ret
    - The aligned pointer.
**/
template<typename Tp>
inln cons fn align_up(mutaptr ptr) noexce -> mutaptr
{
    return align_up(ptr, align_of(Tp));
}

/**
    Aligns the address `ptr` upward to the alignment of `Tp`.
    @par
    - `Tp`: the type whose alignment is used.
    @arg
    - `ptr`: the address to align.
    @ret
    - The aligned pointer.
**/
template<typename Tp>
inln cons fn align_up(uptr ptr) noexce -> uptr
{
    return align_up(ptr, align_of(Tp));
}

/**
    Aligns `off` upward to the alignment of `Tp`.
    @par
    - `Tp`: the type whose alignment is used.
    @arg
    - `off`: the initial offset [B].
    @ret
    - The aligned offset.
**/
template<typename Tp>
inln cons fn align_up(isize off) noexce -> isize
{
    return align_up(off, align_of(Tp));
}

/**
    Adds a byte offset to `ptr`.
    @arg
    - `ptr`: the pointer to offset.
    - `off`: the offset [B].
    @ret
    - The result pointer.
**/
inln cons fn ptr_add(auto* ptr, isize off) noexce -> auto*
{
    return declt(ptr)(byteptr(ptr) + off);
}

/**
    Subtracts a byte offset from `ptr`.
    @arg
    - `ptr`: the pointer to offset.
    - `off`: the offset [B].
    @ret
    - The result pointer.
**/
inln cons fn ptr_sub(auto* ptr, isize off) noexce -> auto*
{
    return declt(ptr)(byteptr(ptr) - off);
}

/**
    Computes the byte distance from `beg` to `end`.
    @arg
    - `beg`: the starting pointer.
    - `end`: the ending pointer.
    @ret
    - The distance from `beg` to `end` [B].
    @req
    - `beg` and `end` point into the same allocation or one past its end.
**/
inln cons fn ptr_diff(auto* beg, auto* end) noexce -> isize
{
    return isize(byteptr(end) - byteptr(beg));
}

/**
    Sets tag bits in the pointer representation.
    @par
    - `Ptr`: the result pointer type.
    @arg
    - `ptr`: the pointer to tag.
    - `tag`: the bits to set.
    @ret
    - The tagged pointer.
**/
template<SomeRawPointer Ptr>
inln cons fn ptr_tag(mutaptr ptr, uptr tag) noexce -> Ptr
{
    return Ptr(uptr(ptr) | tag);
}

/**
    Clears selected tag bits from the pointer representation.
    @par
    - `Ptr`: the result pointer type.
    @arg
    - `ptr`: the pointer to untag.
    - `msk`: the mask of bits to clear.
    @ret
    - The untagged pointer.
**/
template<SomeRawPointer Ptr>
inln cons fn ptr_untag(mutaptr ptr, uptr msk) noexce -> Ptr
{
    return Ptr(uptr(ptr) & ~msk);
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_POINTER_HH
