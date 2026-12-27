/** @file libcx/base/concept.hh **/

#ifndef CX_BASE_CONCEPT_HH
#define CX_BASE_CONCEPT_HH

#include "libcx/base/prelude.hh"
#include "libcx/base/trait.hh"

namespace cx {

template<typename A, typename B> concept SameAs = is_same<A, B> && is_same<B, A>;
template<typename T, typename... Ts> concept OneOf = is_one_of<T, Ts...>;
template<typename T> concept Const = is_const<T>;
template<typename T> concept Volatile = is_volatile<T>;
template<typename T> concept Cv = is_cv<T>;
template<typename T> concept Ref = is_ref<T>;
template<typename T> concept Void = is_void<T>;
template<typename T> concept Ptr = is_ptr<T>;
template<typename T> concept MemberPtr = is_member_ptr<T>;
template<typename T> concept SomeRawArray = is_array<T>;
template<typename T> concept SomeIntegral = is_integral<T>;
template<typename T> concept SomeFloating = is_floating<T>;
template<typename T> concept SomeEnum = is_enum<T>;
template<typename T> concept SomeScalar = is_scalar<T>;
template<typename T, typename... Ts> concept Constructible = is_constructible<T, Ts...>;
template<typename T, typename... Ts> concept NothrowConstructible = is_nothrow_constructible<T, Ts...>;
template<typename T, typename... Ts> concept TrivConstructible = is_triv_constructible<T, Ts...>;
template<typename T> concept TrivCopyable = is_triv_copyable<T>;
template<typename T> concept TrivDestructible = is_triv_destructible<T>;
template<typename T> concept ValueInitable = is_value_initable<T>;
template<typename T> concept PassiveType = is_passive_type<T>;
template<typename T> concept ImplicitLifetime = is_implicit_lifetime<T>;

/** Restricts typed raw storage operations to mutable implicit-lifetime objects. **/
template<typename T> concept StorageType =
    PassiveType<T> && is_implicit_lifetime<T> && !is_cv<T>;

}  // namespace cx

// Generate an exact trait and a cv/ref-insensitive concept for a template family.
// Params and Args are parenthesized lists.

#ifndef CX_DEF_CONCEPT
#    define CX_DEF_CONCEPT(Type, Trait, Concept, Params, Args)             \
        template<typename T> proposition Trait = false;                    \
        template<CX_VA Params> proposition Trait<Type<CX_VA Args>> = true; \
        template<typename T> concept Concept = Trait<::cx::Plain<T>>
#endif

#endif  // CX_BASE_CONCEPT_HH
