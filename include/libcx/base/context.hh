/** @file libcx/base/context.hh **/

#ifndef CX_BASE_CONTEXT_HH
#define CX_BASE_CONTEXT_HH

#include "libcx/base/allocator.hh"
#include "libcx/base/prelude.hh"

namespace cx {

/** The current thread's allocator choices and application-supplied state. **/
struct Context
{
    Allocator  allocator;
    Allocator  temp_allocator;
    mutaptr    user_ptr;
    ssize      user_index;
};

odef tloc DefaultTempAllocator _default_temp_state{};

/** Returns a fresh context using this thread's default temporary storage. **/
fn default_context() noexce -> Context
{
    return {default_allocator(), default_temp_allocator(_default_temp_state), null, 0};
}

odef tloc Context _context = default_context();

/** Returns the current thread's context. **/
fn current_context() noexce -> Context&
{
    return _context;
}

/** Returns the current thread's allocation handle. **/
fn current_allocator() noexce -> Allocator
{
    return current_context().allocator;
}

/** Returns the current thread's temporary allocation handle. **/
fn current_temp_allocator() noexce -> Allocator
{
    return current_context().temp_allocator;
}

/** Preallocates backing storage for this thread's empty default temporary allocator. **/
fn init_global_temporary_allocator(
    ssize size, Allocator backing = current_allocator(), SourceLoc loc = source_location()
) noexce -> AllocError {
    return default_temp_allocator_init(_default_temp_state, size, backing, loc);
}

/** Releases this thread's default temporary storage before the thread exits. **/
fn destroy_global_temporary_allocator(SourceLoc loc = source_location()) noexce -> AllocError
{
    return default_temp_allocator_destroy(_default_temp_state, loc);
}

/** Records a checkpoint when the current temporary allocator is this thread's default. **/
fn default_temp_allocator_temp_begin() noexce -> ArenaTemp
{
    Allocator current = current_temp_allocator();
    Allocator expected = default_temp_allocator(_default_temp_state);
    if (current.call == expected.call && current.data == expected.data) {
        return default_temp_allocator_temp_begin(_default_temp_state);
    }
    return {};
}

}       // namespace cx
#endif  // CX_BASE_CONTEXT_HH
