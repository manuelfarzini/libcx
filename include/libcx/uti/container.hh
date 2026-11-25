/** @file libcx/uti/container.hh **/

#ifndef CX_UTI_CONTAINER_HH
#define CX_UTI_CONTAINER_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/type.hh"
#include "libcx/trait/relation.hh"
#include "libcx/trait/types.hh"
#include "libcx/uti/members.hh"
#include "libcx/uti/sfinae.hh"

namespace cx {
inline namespace uti {

// Type erasure

/**
    Determines whether `C` exposes raw byte storage through a recognized storage field.
    @par
    - `C`: the type to inspect.
    @ret
    - `true` if a recognized storage field is a byte array or byte pointer.
    - `false` otherwise.
**/
template<typename C> proposition is_erased_container = requires(C c) {
    with ((is_raw_array<rm_cvref<declt(c.storage)>> &&
          same_as<rm_extent<rm_cvref<declt(c.storage)>>, u8>) ||
         (is_raw_ptr<rm_cvref<declt(c.storage)>> &&
          same_as<rm_ptr<rm_cvref<declt(c.storage)>>, u8>) ||
         (is_raw_array<rm_cvref<declt(c.data)>> &&
          same_as<rm_extent<rm_cvref<declt(c.data)>>, u8>) ||
         (is_raw_ptr<rm_cvref<declt(c.data)>> && same_as<rm_ptr<rm_cvref<declt(c.data)>>, u8>) ||
         (is_raw_array<rm_cvref<declt(c.buf)>> && same_as<rm_extent<rm_cvref<declt(c.buf)>>, u8>) ||
         (is_raw_ptr<rm_cvref<declt(c.ptr)>> && same_as<rm_ptr<rm_cvref<declt(c.ptr)>>, u8>));
};

/**
    Determines whether `T` satisfies the erased-container concept.
    @par
    - `T`: the type to inspect.
    @ret
    - `true` if `T` satisfies `is_erased_container`.
**/
template<typename C> concept SomeErasedContainer = is_erased_container<C>;

/**
    Returns a pointer to the live object at `p`.
    @par
    - `T`: the object type.
    @arg
    - `p`: a pointer to storage containing a live object.
    @ret
    - A pointer to the object at `p` with its lifetime refreshed.
    @inf
    - To be used after constructing or re-constructing an object in existing
    storage, so the returned pointer refers to the current live object.
**/
template<typename T>
nodisc cons fn launder(T* p) noexce -> T* with (!is_func<T> && !is_void<T>)
{
    return __builtin_launder(p);
}

/**
    Returns the raw storage exposed by an erased container.
    @par
    - `C`: the erased-container type.
    @arg
    - `c`: the container whose storage is accessed.
    @ret
    - A pointer to the container's raw storage.
    @inf
    - Use this pointer when constructing elements in `c`.
**/
template<SomeErasedContainer C>
inln cons fn get_place(C& c) noexce -> ElemIn<C>*
{
    return c.storage;
}

/**
    Returns a pointer to a live object in an erased container.
    @par
    - `C`: the erased-container type.
    @arg
    - `c`: the container holding the object.
    @ret
    - A pointer to the live object in `c`.
    @inf
    - Use this pointer to access a fully constructed object in `c`.
**/
template<SomeErasedContainer C>
inln cons fn get_object(C& c) noexce -> ElemIn<C>*
{
    return launder(get_place<C>(c));
}

// Key type

template<typename T> concept HasKeyIn = requires { typename T::KeyType; };

template<typename T, typename = void>
struct ___KeyOrSelf
{
    using Type = T;
};

template<typename T>
struct ___KeyOrSelf<T, Void<typename T::KeyType>>
{
    using Type = typename T::KeyType;
};
/**
    Selects a key type from `T`.
    @par
    - `T`: the element type or a type that defines `KeyType`.
    @ret
    - `T::KeyType` when that type exists.
    - `T` otherwise.
**/
template<typename T>
using KeyOrSelf = typename ___KeyOrSelf<T>::Type;

}       // namespace uti
}       // namespace cx
#endif  // CX_UTI_CONTAINER_HH
