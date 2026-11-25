/** @file libcx/arr/static_array.hh **/

#ifndef CX_ARR_STATIC_ARRAY_HH
#define CX_ARR_STATIC_ARRAY_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/concept/lifetime.hh"
#include "libcx/trait/logic.hh"
#include "libcx/uti/iterator.hh"
#include "libcx/uti/sfinae.hh"
#include "libcx/uti/members.hh"
#include "libcx/uti/ownership.hh"
#include "libcx/arr/slice.hh"

namespace cx {
inline namespace arr {

/**
    A fixed-size array with all `Cap` elements present.
    @par
    - `E`: the passive element type.
    - `Cap`: the fixed number of elements.
    - `S`: the size type exposed by the array interface.
    @rep
    - `buf`: the inline storage for all elements.
    - `cap`: the fixed number of elements.
    @inv
    - `Cap` is positive.
**/
template<PassiveType E, isize Cap, typename S = isize>
with (Cap > 0) struct StaticArray
{
    CX_DEFINE_MEMBER_TYPES(E, S);
    using Self = StaticArray<Elem, Cap, Size>;

    onedef glob cons Size cap{Cap};
    Elem buf[Cap];

    inln cons fn operator[](usize const i) noexce -> Elem& { return buf[i]; }
    inln cons fn operator[](usize const i) const noexce -> Elem const& { return buf[i]; }

    inln cons fn begin() noexce -> Iter { return buf; }
    inln cons fn end() noexce -> Iter { return buf + cap; }
    inln cons fn begin() const noexce -> Kter { return buf; }
    inln cons fn end() const noexce -> Kter { return buf + cap; }
};

CX_CONCEPT_GEN_TEMPL(StaticArray, is_static_array, SomeStaticArray,
                     VA_(typename Tp, isize Cap, typename Sz), VA_(Tp, Cap, Sz));

template<PassiveType E>
StaticArray(E) -> StaticArray<E, 1>;

// TODO:(manu) convertible_to to bind to the first passed element type e.g. `StaticArray arr = {1u, 2, 3}`
template<typename E, typename... Es>
StaticArray(E, Es...) -> StaticArray<enable_if<bvariand<same_as<E, Es>...>, E>, 1 + sizeof...(Es)>;

template<typename Arr, typename E> proposition is_static_array_of = false;
template<typename T, isize Cap, typename S> proposition is_static_array_of<StaticArray<T, Cap, S>, T> = true;
template<typename Arr, typename E> concept StaticArrayOf = is_static_array_of<Arr, E>;

template<SomeStaticArray Arr>
cons fn operator==(Arr const& a, Arr const& b) noexce -> b32
{
    for (isize i = 0; i < a.cap; i++) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

template<SomeStaticArray Arr>
cons fn operator!=(Arr const& a, Arr const& b) noexce -> b32
{
    return !(a == b);
}

/**
    Constructs a fixed-size array containing the supplied values.
    @par
    - `E`: the type of the supplied values.
    - `Es`: the types of any additional supplied values.
    @arg
    - `value`: the first value.
    - `values`: the remaining values.
    @ret
    - A fixed-size array whose capacity equals the number of supplied values.
**/
template<typename E, typename... Es>
cons fn static_array(E&& value, Es&&... values) noexce -> StaticArray<PlainT<E>, 1 + sizeof...(Es)>
    with (PassiveType<PlainT<E>> && (same_as<PlainT<E>, PlainT<Es>> && ...))
{
    return {{forward<E>(value), forward<Es>(values)...}};
}

template<SomeStaticArray Arr>
inln cons fn slice(Arr& arr) noexce -> Slice<rm_ptr<declt(arr.begin())>>
{
    return {arr.begin(), isize(arr.cap)};
}

template<SomeStaticArray Arr>
inln cons fn slice(Arr& arr, isize lo, isize hi) noexce -> declt(slice(arr))
{
    return slice(slice(arr), lo, hi);
}

/**
    Sets every array element to `value`.
    @par
    - `Arr`: the fixed-size array type.
    @arg
    - `arr`: the array whose elements are set.
    - `value`: the value copied to each element.
**/
template<SomeStaticArray Arr>
inln fn fill(Arr& arr, ElemIn<Arr> value) noexce -> void with PassiveType<ElemIn<Arr>>
{
    fill(slice(arr), value);
}

/**
    Copies values from `src` up to the capacity of `arr`.
    @par
    - `Arr`: the fixed-size array type.
    - `E`: the source element type.
    @arg
    - `arr`: the destination array.
    - `src`: the source view.
    @ret
    - The number of elements copied.
**/
template<SomeStaticArray Arr, typename E>
inln fn copy(Arr& arr, Slice<E> src) noexce -> isize
    with (PassiveType<ElemIn<Arr>> && same_as<ElemIn<Arr> const, E const>)
{
    return copy(slice(arr), src);
}

}       // namespace arr
}       // namespace cx
#endif  // CX_ARR_STATIC_ARRAY_HH
