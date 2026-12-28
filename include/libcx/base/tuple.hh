/** @file libcx/base/tuple.hh **/

#ifndef CX_BASE_TUPLE_HH
#define CX_BASE_TUPLE_HH

#include "libcx/base/prelude.hh"
#include "libcx/base/trait.hh"

namespace cx {

/** Represents up to eight values with named aggregate members and native structured binding. **/
template<typename... Ts>
struct Tuple;

template<>
struct Tuple<>
{};

template<typename A>
struct Tuple<A>
{ A a; };

template<typename A, typename B>
struct Tuple<A, B>
{ A a;  B b; };

template<typename A, typename B, typename C>
struct Tuple<A, B, C>
{ A a;  B b;  C c; };

template<typename A, typename B, typename C, typename D>
struct Tuple<A, B, C, D>
{ A a;  B b;  C c;  D d; };

template<typename A, typename B, typename C, typename D, typename E>
struct Tuple<A, B, C, D, E>
{ A a;  B b;  C c;  D d;  E e; };

template<typename A, typename B, typename C, typename D, typename E, typename F>
struct Tuple<A, B, C, D, E, F>
{ A a;  B b;  C c;  D d;  E e;  F f; };

template<typename A, typename B, typename C, typename D, typename E, typename F, typename G>
struct Tuple<A, B, C, D, E, F, G>
{ A a;  B b;  C c;  D d;  E e;  F f;  G g; };

template<typename A, typename B, typename C, typename D, typename E, typename F, typename G, typename H>
struct Tuple<A, B, C, D, E, F, G, H>
{ A a;  B b;  C c;  D d;  E e;  F f;  G g;  H h; };

template<typename... Ts> Tuple(Ts...) -> Tuple<Ts...>;

template<typename... Ts> using Res = Tuple<Ts...>;

template<typename T> proposition is_tuple = false;
template<typename... Ts> proposition is_tuple<Tuple<Ts...>> = size_of...(Ts) <= 8;
template<typename T> concept SomeTuple = is_tuple<Plain<T>>;

template<typename... Ts>
cons fn len(Tuple<Ts...> const&) noexce -> ssize
{
    return size_of...(Ts);
}

/** Returns the tuple member at compile-time index `I`. **/
template<ssize I, SomeTuple T>
cons fn get(T& tuple) noexce -> auto& with (I >= 0)
{
    if constexpr (I == 0) {
        return tuple.a;
    } else if constexpr (I == 1) {
        return tuple.b;
    } else if constexpr (I == 2) {
        return tuple.c;
    } else if constexpr (I == 3) {
        return tuple.d;
    } else if constexpr (I == 4) {
        return tuple.e;
    } else if constexpr (I == 5) {
        return tuple.f;
    } else if constexpr (I == 6) {
        return tuple.g;
    } else {
        static_assert(I == 7);
        return tuple.h;
    }
}

/** Returns the selected member by value when the tuple is a temporary. **/
template<ssize I, SomeTuple T>
cons fn get(T&& tuple) noexce -> auto with (!is_ref<T> && I >= 0)
{
    auto& value = get<I>(tuple);
    static_assert(!is_array<NoRef<declt(value)>>,
                  "get on a temporary tuple would decay the array to a dangling pointer; "
                  "use structured bindings instead");
    return static_cast<NoRef<declt(value)>&&>(value);
}

}       // namespace cx
#endif  // CX_BASE_TUPLE_HH
