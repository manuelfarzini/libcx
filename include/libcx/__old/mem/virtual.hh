/** @file libcx/mem/virtual.hh **/

#ifndef CX_MEM_VIRTUAL_HH
#define CX_MEM_VIRTUAL_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"
#include "libcx/base/bit_set.hh"
#include "libcx/uti/tuple.hh"

namespace cx {
inline namespace mem {

enum VmProtect : u8
{
    VmProtect_Read,
    VmProtect_Write,
    VmProtect_Execute,
};

fn vm_page_size() noexce -> isize
{
#if CX_SYSTEM_WIN
    SYSTEM_INFO info;
    ::GetSystemInfo(&info);
    return isize(info.dwPageSize);
#else
    return isize(::getpagesize());
#endif
}

/** Reserves inaccessible pages. The operating system rounds `size` [B] to whole pages. **/
fn vm_reserve(isize size) noexce -> Res<mutaptr, ErrorCode>
{
    if (size <= 0) {
        return {null, Err_InvalidArg};
    }
#if CX_SYSTEM_WIN
    auto ptr = ::VirtualAlloc(null, usize(size), MEM_RESERVE, PAGE_NOACCESS);
    if (ptr == null) {
        return {null, AllocErr_Exhausted};
    }
#else
    auto ptr = ::mmap(null, usize(size), PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (ptr == MAP_FAILED) {
        return {null, errno == ENOMEM ? AllocErr_Exhausted : Err_OpFail};
    }
#endif
    return {ptr, none};
}

/**
    Changes the access to committed pages without discarding contents.
    @req
    - `ptr` and positive `size` [B] describe whole committed pages in one reservation.
    @inf
    - An empty set denies access. Write access may also permit reading.
**/
fn vm_protect(mutaptr ptr, isize size, BitSet<VmProtect> flags) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    DWORD prot = PAGE_NOACCESS;
    if (contains(flags, VmProtect_Execute)) {
        prot = contains(flags, VmProtect_Write) ? PAGE_EXECUTE_READWRITE :
               contains(flags, VmProtect_Read) ? PAGE_EXECUTE_READ : PAGE_EXECUTE;
    } else if (contains(flags, VmProtect_Write)) {
        prot = PAGE_READWRITE;
    } else if (contains(flags, VmProtect_Read)) {
        prot = PAGE_READONLY;
    }
    DWORD old;
    if (!::VirtualProtect(ptr, usize(size), prot, &old)) {
        return Err_OpFail;
    }
#else
    int prot = PROT_NONE;
    if (contains(flags, VmProtect_Read)) {
        prot |= PROT_READ;
    }
    if (contains(flags, VmProtect_Write)) {
        prot |= PROT_WRITE;
    }
    if (contains(flags, VmProtect_Execute)) {
        prot |= PROT_EXEC;
    }
    if (::mprotect(ptr, usize(size), prot) != 0) {
        return Err_OpFail;
    }
#endif
    return none;
}

/**
    Commits pages for reading and writing. Newly committed pages read as zero.
    @req
    - `ptr` and positive `size` [B] describe whole pages inside one reservation.
**/
fn vm_commit(mutaptr ptr, isize size) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    if (!::VirtualAlloc(ptr, usize(size), MEM_COMMIT, PAGE_READWRITE)) {
        return AllocErr_Exhausted;
    }
    return none;
#else
    if (::mprotect(ptr, usize(size), PROT_READ | PROT_WRITE) == 0) {
        return none;
    }
    return errno == ENOMEM ? AllocErr_Exhausted : Err_OpFail;
#endif
}

/**
    Discards pages and makes them inaccessible without giving up their addresses.
    @req
    - `ptr` and positive `size` [B] describe whole pages inside one live reservation.
**/
fn vm_decommit(mutaptr ptr, isize size) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    if (!::VirtualFree(ptr, usize(size), MEM_DECOMMIT)) {
        return Err_OpFail;
    }
#else
    // Replace only pages in the reservation. Unlike MADV_FREE this guarantees fresh zeroes.
    auto result = ::mmap(ptr, usize(size), PROT_NONE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    if (result == MAP_FAILED) {
        return Err_OpFail;
    }
#endif
    return none;
}

/**
    Releases a complete reservation.
    @req
    - `ptr` and `size` [B] describe the entire live reservation from `vm_reserve`.
**/
fn vm_release(mutaptr ptr, isize size) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    cx_unused(size);
    if (!::VirtualFree(ptr, 0, MEM_RELEASE)) {
        return Err_OpFail;
    }
#else
    if (::munmap(ptr, usize(size)) != 0) {
        return Err_OpFail;
    }
#endif
    return none;
}

}       // namespace mem
}       // namespace cx
#endif  // CX_MEM_VIRTUAL_HH
