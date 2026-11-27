/** @file libcx/context.hh **/

#ifndef CX_CONTEXT_HH
#define CX_CONTEXT_HH

#include "libcx/mem/runtime_arena.hh"

namespace cx {

/** Explicit allocation context. A thread's default temporary allocator is thread-affine. **/
struct Context
{
    Allocator  allocator;
    Allocator  temp_allocator;
};

constinit odef thread_local RuntimeArena _thread_temp_arena{};

/** Returns the calling thread's arena. No backing storage is allocated until first use. **/
inln fn temp_arena() noexce -> RuntimeArena&
{
    return _thread_temp_arena;
}

inln fn temp_allocator() noexce -> Allocator
{
    return arena_allocator(temp_arena());
}

/** Releases the calling thread's temporary blocks. Call before leaving an external thread. **/
inln fn temp_allocator_deinit() noexce -> ErrorCode
{
    return arena_deinit(temp_arena());
}

inln fn default_context(Allocator a = default_allocator()) noexce -> Context
{
    return {a, temp_allocator()};
}

}       // namespace cx
#endif  // CX_CONTEXT_HH
