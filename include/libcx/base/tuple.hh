/** @file libcx/base/tuple.hh **/

#ifndef CX_BASE_TUPLE_HH
#define CX_BASE_TUPLE_HH

#include "libcx/base/prelude.hh"
#include "libcx/base/trait.hh"

namespace cx {

/** Up to 32 aggregate members, in declaration order, with native structured binding. **/
template<typename... Ts>
struct tuple;

template<>
struct tuple<> {};

#ifndef CX__TUPLE_PARAM
#    define CX__TUPLE_PARAM(i) typename E##i
#endif
#ifndef CX__TUPLE_TYPE
#    define CX__TUPLE_TYPE(i) E##i
#endif
#ifndef CX__TUPLE_FIELD
#    define CX__TUPLE_FIELD(i) E##i e##i;
#endif
#ifndef CX_DEFINE_TUPLE
#    define CX_DEFINE_TUPLE(...)                                     \
        template<CX_FOR_EACH_COMMA(CX__TUPLE_PARAM, __VA_ARGS__)>    \
        struct tuple<CX_FOR_EACH_COMMA(CX__TUPLE_TYPE, __VA_ARGS__)> \
        {                                                            \
            CX_FOR_EACH(CX__TUPLE_FIELD, __VA_ARGS__)                \
        };
#endif

CX_DEFINE_TUPLE(00)
CX_DEFINE_TUPLE(00, 01)
CX_DEFINE_TUPLE(00, 01, 02)
CX_DEFINE_TUPLE(00, 01, 02, 03)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30)
CX_DEFINE_TUPLE(00, 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15,
                16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31)

#undef CX_DEFINE_TUPLE
#undef CX__TUPLE_FIELD
#undef CX__TUPLE_TYPE
#undef CX__TUPLE_PARAM

template<typename... Ts> tuple(Ts...) -> tuple<Ts...>;

template<typename... Ts> using Res = tuple<Ts...>;

template<typename T> odef cons ssize _tuple_count = -1;
template<typename... Ts> odef cons ssize _tuple_count<tuple<Ts...>> = size_of...(Ts);

template<typename T> proposition is_tuple = false;
template<typename... Ts> proposition is_tuple<tuple<Ts...>> = size_of...(Ts) <= 32;
template<typename T> concept SomeTuple = is_tuple<Plain<T>>;

template<typename... Ts>
cons fn len(tuple<Ts...> const&) noexce -> ssize
{
    return size_of...(Ts);
}

/** Returns the tuple member at compile-time index `I`. **/
template<ssize I, SomeTuple T>
cons fn get(T& t) noexce -> auto& with (I >= 0 && I < _tuple_count<Plain<T>>)
{
#ifndef CX__TUPLE_GET
#    define CX__TUPLE_GET(i, field) \
        if constexpr (I == i) {     \
            return t.field;         \
        }
#endif
    CX__TUPLE_GET(0, e00)
    CX__TUPLE_GET(1, e01)
    CX__TUPLE_GET(2, e02)
    CX__TUPLE_GET(3, e03)
    CX__TUPLE_GET(4, e04)
    CX__TUPLE_GET(5, e05)
    CX__TUPLE_GET(6, e06)
    CX__TUPLE_GET(7, e07)
    CX__TUPLE_GET(8, e08)
    CX__TUPLE_GET(9, e09)
    CX__TUPLE_GET(10, e10)
    CX__TUPLE_GET(11, e11)
    CX__TUPLE_GET(12, e12)
    CX__TUPLE_GET(13, e13)
    CX__TUPLE_GET(14, e14)
    CX__TUPLE_GET(15, e15)
    CX__TUPLE_GET(16, e16)
    CX__TUPLE_GET(17, e17)
    CX__TUPLE_GET(18, e18)
    CX__TUPLE_GET(19, e19)
    CX__TUPLE_GET(20, e20)
    CX__TUPLE_GET(21, e21)
    CX__TUPLE_GET(22, e22)
    CX__TUPLE_GET(23, e23)
    CX__TUPLE_GET(24, e24)
    CX__TUPLE_GET(25, e25)
    CX__TUPLE_GET(26, e26)
    CX__TUPLE_GET(27, e27)
    CX__TUPLE_GET(28, e28)
    CX__TUPLE_GET(29, e29)
    CX__TUPLE_GET(30, e30)
    CX__TUPLE_GET(31, e31)
#undef CX__TUPLE_GET
}

/** Returns the selected member by value when the tuple is a temporary. **/
template<ssize I, SomeTuple T>
cons fn get(T&& t) noexce -> auto with (!is_ref<T> && I >= 0 && I < _tuple_count<Plain<T>>)
{
    auto& value = get<I>(t);
    static_assert(!is_array<NoRef<declt(value)>>,
                  "get on a temporary tuple would decay the array to a dangling pointer; "
                  "use structured bindings instead");
    return static_cast<NoRef<declt(value)>&&>(value);
}

}       // namespace cx
#endif  // CX_BASE_TUPLE_HH
