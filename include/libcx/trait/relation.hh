/** @file libcx/trait/relation.hh **/

#ifndef CX_TRAIT_RELATION_HH
#define CX_TRAIT_RELATION_HH

#include "libcx/trait/qualifier.hh"

namespace cx {

// Comparison

template<typename T, typename U> proposition cx__same_as = false;
template<typename T> proposition cx__same_as<T, T> = true;
template<typename T, typename U> proposition same_as = cx__same_as<T, U>;

template<typename T, typename... Ts> proposition one_of = (cx__same_as<T, Ts> || ...);

// NOTE:(manu) the taparam `T` must be a plain type (not cvref) in order to work as intended
template<typename T, typename U> proposition same_or_cv = same_as<T, rm_cv<U>>;
template<typename T, typename U> proposition same_or_ref = same_as<T, rm_ref<U>>;
template<typename T, typename U> proposition same_or_cvref = same_as<T, rm_cvref<U>>;

// Probe static conversion specifically. A C-style conversion also permits reinterpretation.
template<typename T, typename U> proposition is_convertible =
    requires { static_cast<U>(declv<T>()); };

// Conversion

template<typename U>
void accept__implicit_convertible(U);

template<typename T, typename U> proposition is_implicit_convertible =
    requires { accept__implicit_convertible<U>(declv<T>()); };

template<typename T, typename U>
using ternary_res = declt(false ? declv<T>() : declv<U>());

}       // namespace cx
#endif  // CX_TRAIT_RELATION_HH
