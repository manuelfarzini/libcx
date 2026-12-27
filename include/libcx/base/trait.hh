/** @file libcx/base/trait.hh **/

#ifndef CX_BASE_TRAIT_HH
#define CX_BASE_TRAIT_HH

#include "libcx/base/prelude.hh"

namespace cx {

template<typename A, typename B> proposition is_same = false;
template<typename T> proposition is_same<T, T> = true;

template<typename T> struct RemoveRef { using Type = T; };
template<typename T> struct RemoveRef<T&> { using Type = T; };
template<typename T> struct RemoveRef<T&&> { using Type = T; };
template<typename T> using NoRef = typename RemoveRef<T>::Type;

template<typename T> struct RemoveCv { using Type = T; };
template<typename T> struct RemoveCv<T const> { using Type = T; };
template<typename T> struct RemoveCv<T volatile> { using Type = T; };
template<typename T> struct RemoveCv<T const volatile> { using Type = T; };
template<typename T> using NoCv = typename RemoveCv<T>::Type;
template<typename T> using Plain = NoCv<NoRef<T>>;

template<typename It> struct RevIterator;

template<typename T> using ElemIn = typename Plain<T>::Elem;
template<typename T> using SizeIn = typename Plain<T>::Size;
template<typename T> using IterIn = typename Plain<T>::Iter;
template<typename T> using CterIn = typename Plain<T>::Cter;
template<typename T> using RterIn = typename Plain<T>::Rter;
template<typename T> using CRterIn = typename Plain<T>::CRter;

template<typename T> proposition is_const = false;
template<typename T> proposition is_const<T const> = true;
template<typename T> proposition is_volatile = false;
template<typename T> proposition is_volatile<T volatile> = true;
template<typename T> proposition is_cv = is_const<T> || is_volatile<T>;
template<typename T> proposition is_ref = !is_same<T, NoRef<T>>;
template<typename T> proposition is_void = is_same<NoCv<T>, void>;

template<typename T> proposition is_ptr = false;
template<typename T> proposition is_ptr<T*> = true;
template<typename T> proposition is_member_ptr = false;
template<typename T, typename C> proposition is_member_ptr<T C::*> = true;
template<typename T> proposition is_array = false;
template<typename T, usize N> proposition is_array<T[N]> = true;
template<typename T> proposition is_array<T[]> = true;

template<typename T, typename... Ts> proposition is_one_of = (is_same<T, Ts> || ...);

template<typename T> proposition is_integral = {
    is_one_of<NoCv<T>,
    bool, char, signed char, unsigned char, wchar_t, char8_t, char16_t, char32_t, short,
    unsigned short, int, unsigned int, long, unsigned long, long long, unsigned long long>
};

template<typename T> proposition is_floating = is_one_of<NoCv<T>, float, double, long double>;

template<typename T> proposition is_enum = __is_enum(T);

template<typename T> proposition is_scalar = {
    is_integral<T> || is_floating<T> || is_enum<T> || is_ptr<NoCv<T>> ||
    is_same<NoCv<T>, declt(nullptr)> || is_member_ptr<NoCv<T>>
};

template<typename T> proposition is_triv_copyable = __is_trivially_copyable(T);

template<typename T> proposition is_triv_destructible = __is_trivially_destructible(T);

template<typename T, typename... Ts> proposition is_constructible = __is_constructible(T, Ts...);

template<typename T, typename... Ts> proposition is_nothrow_constructible = __is_nothrow_constructible(T, Ts...);

template<typename T, typename... Ts> proposition is_triv_constructible = __is_trivially_constructible(T, Ts...);

template<typename T> proposition is_value_initable = with { T{}; };

template<typename T> proposition is_passive_type = {
    is_value_initable<T> && is_triv_copyable<T> && is_triv_destructible<T> && !is_ref<T>
};

#if __has_builtin(__builtin_is_implicit_lifetime)
template<typename T> proposition is_implicit_lifetime = __builtin_is_implicit_lifetime(T);
#else
template<typename T>
comp fn _is_implicit_lifetime() noexce -> bool
{
    if constexpr (is_void<T> || is_ref<T>) {
        return false;
    } else {
        return is_scalar<T> || is_array<T> ||
               (is_triv_destructible<T> &&
                (__is_aggregate(T) || is_triv_constructible<T> || is_triv_constructible<T, T&> ||
                 is_triv_constructible<T, T const&> || is_triv_constructible<T, T&&>));
    }
}

template<typename T> proposition is_implicit_lifetime = _is_implicit_lifetime<T>();
#endif

template<ssize I, typename T, typename... Ts>
struct TypeAt { using Type = typename TypeAt<I - 1, Ts...>::Type; };

template<typename T, typename... Ts>
struct TypeAt<0, T, Ts...> { using Type = T; };

template<ssize I, typename... Ts> with (I >= 0 && I < size_of...(Ts))
using TypeAtT = typename TypeAt<I, Ts...>::Type;

}  // namespace cx

#ifndef elem_in
#    define elem_in(v) ::cx::ElemIn<decltype(v)>
#endif
#ifndef size_in
#    define size_in(v) ::cx::SizeIn<decltype(v)>
#endif
#ifndef iter_in
#    define iter_in(v) ::cx::IterIn<decltype(v)>
#endif
#ifndef cter_in
#    define cter_in(v) ::cx::CterIn<decltype(v)>
#endif
#ifndef rter_in
#    define rter_in(v) ::cx::RterIn<decltype(v)>
#endif
#ifndef crter_in
#    define crter_in(v) ::cx::CRterIn<decltype(v)>
#endif

#ifndef CX_DEF_MEMBER_TYPES
#    define CX_DEF_MEMBER_TYPES(E, S)           \
        using Elem = E;                         \
        using Size = S;                         \
        using Iter = Elem*;                     \
        using Cter = Elem const*;               \
        using Rter = ::cx::RevIterator<Iter>;   \
        using CRter = ::cx::RevIterator<Cter>
#endif
#ifndef CX_USE_MEMBER_TYPES
#    define CX_USE_MEMBER_TYPES(cont)                    \
        using Elem = ::cx::ElemIn<decltype(cont)>;      \
        using Size = ::cx::SizeIn<decltype(cont)>;      \
        using Iter = Elem*;                             \
        using Cter = Elem const*;                       \
        using Rter = ::cx::RevIterator<Iter>;           \
        using CRter = ::cx::RevIterator<Cter>
#endif

#endif  // CX_BASE_TRAIT_HH
