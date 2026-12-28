/** @file libcx/base/hash.hh **/

#ifndef CX_BASE_HASH_HH
#define CX_BASE_HASH_HH

#include "libcx/base/concept.hh"
#include "libcx/base/memory.hh"
#include "libcx/base/prelude.hh"
#include "libcx/base/string.hh"
#include "libcx/base/trait.hh"

namespace cx {

cx_inline cons fn _hash_fold(u64 x, u64 y) noexce -> u64
{
    auto product = __uint128_t(x) * y;
    return u64(product) ^ u64(product >> 64);
}

// Odin's default_hasher_fixed. Reserving hash values for slot states belongs to the map.
cx_inline fn _hash_fixed(readptr data, u64 seed, ssize size) noexce -> u64
{
    cons u64 k0 = 0x9e3779b97f4a7c15ull;
    cons u64 k1 = 0xbf58476d1ce4e5b9ull;
    auto p = cast(u8 const*, data);
    u64 h = u64(size);
    if (size >= 8) {
        u64 word;
        for (ssize i = 0; i <= size - 8; i += 8) {
            mem_copy_no_over(&word, p + i, 8);
            h = _hash_fold(h ^ word, k0);
        }
        if (size % 8 != 0) {
            mem_copy_no_over(&word, p + (size - 8), 8);
            h = _hash_fold(h ^ word, k0);
        }
    } else if (size >= 4) {
        u32 lo, hi;
        mem_copy_no_over(&lo, p, 4);
        mem_copy_no_over(&hi, p + (size - 4), 4);
        h = _hash_fold(h ^ (u64(lo) | (u64(hi) << 32)), k0);
    } else if (size > 0) {
        u64 bytes = u64(p[0]) | (u64(p[size / 2]) << 8) | (u64(p[size - 1]) << 16);
        h = _hash_fold(h ^ bytes, k0);
    }
    return _hash_fold(h ^ seed, k1);
}

/** Hashes an integer or enumeration with its ordinary value equality. **/
template<typename T>
fn hash(T value, u64 seed) noexce -> u64 with (SomeIntegral<T> || SomeEnum<T>)
{
    return _hash_fixed(&value, seed, size_of(T));
}

/** Hashes the pointer itself, including for pointers to characters. **/
template<Ptr P>
fn hash(P ptr, u64 seed) noexce -> u64
{
    return hash(uptr(ptr), seed);
}

/** Hashes both signs of zero identically. **/
template<OneOf<f32, f64> F>
fn hash(F value, u64 seed) noexce -> u64
{
    f64 x = value == 0 ? 0.0 : f64(value);
    return _hash_fixed(&x, seed, size_of(x));
}

/** Hashes string contents, excluding the terminator of a C string. **/
template<SomeString S>
fn hash(S value, u64 seed) noexce -> u64
{
    return _hash_fixed(value.buf, seed, len(value) * size_of(value.buf[0]));
}

/** Uses the underlying hash for distinct types with the same equality semantics. **/
template<typename T, typename Tag>
fn hash(Distinct<T, Tag> const& value, u64 seed) noexce -> u64 with (
    with { { hash(value.val, seed) } noexce -> SameAs<u64>; }
) {
    return hash(value.val, seed);
}

}       // namespace cx
#endif  // CX_BASE_HASH_HH
