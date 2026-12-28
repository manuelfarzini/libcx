/** @file libcx/base/bit_set.hh **/

#ifndef CX_BASE_BIT_SET_HH
#define CX_BASE_BIT_SET_HH

// The legacy headers supply their own primitive types and syntax.
#ifndef CX_CONF_MACRO_HH
#    include "libcx/base/prelude.hh"
#endif

namespace cx {

/**
    A set of zero-based enum indices backed by one unsigned integer without padding.
    @rep
    - `bits`: index zero occupies the low bit. All bits clear denotes the empty set.
    @inf
    - Indices outside the storage are absent; inserting or removing them has no effect.
**/
template<typename E, typename U = u32>
    with (__is_enum(E) && __is_integral(U) && __is_unsigned(U) && !__is_same(U, bool) &&
          !__is_const(U) && !__is_volatile(U) && __has_unique_object_representations(U))
struct bit_set
{
    U bits;
};

template<typename U, typename E>
cons fn _bit_set_mask(E elem) noexce -> U
{
    using Index = __underlying_type(E);
    auto i = Index(elem);
    if (i < 0 || i >= __CHAR_BIT__ * size_of(U)) {
        return 0;
    }
    return U(U(1) << i);
}

template<typename E, typename U>
cons fn insert(bit_set<E, U>& set, E elem) noexce -> void
{
    set.bits |= _bit_set_mask<U>(elem);
}

template<typename E, typename U>
cons fn remove(bit_set<E, U>& set, E elem) noexce -> void
{
    set.bits &= ~_bit_set_mask<U>(elem);
}

template<typename E, typename U>
cons fn contains(bit_set<E, U> set, E elem) noexce -> b32
{
    return (set.bits & _bit_set_mask<U>(elem)) != 0;
}

/** Builds a set from one or more indices of the same enum. **/
template<typename E, typename U = u32, typename... Es>
cons fn bit_set_of(E first, Es... rest) noexce -> bit_set<E, U> with ((__is_same(E, Es) && ...))
{
    bit_set<E, U> set = none;
    insert(set, first);
    (insert(set, rest), ...);
    return set;
}

template<typename E, typename U>
cons fn operator|(bit_set<E, U> a, bit_set<E, U> b) noexce -> bit_set<E, U>
{
    return {U(a.bits | b.bits)};
}

template<typename E, typename U>
cons fn operator&(bit_set<E, U> a, bit_set<E, U> b) noexce -> bit_set<E, U>
{
    return {U(a.bits & b.bits)};
}

template<typename E, typename U>
cons fn operator-(bit_set<E, U> a, bit_set<E, U> b) noexce -> bit_set<E, U>
{
    return {U(a.bits & ~b.bits)};
}

}       // namespace cx
#endif  // CX_BASE_BIT_SET_HH
