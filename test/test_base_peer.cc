#include "libcx/base/context.hh"

namespace cx {

auto test_base_peer_context() noexce -> Context*
{
    return &current_context();
}

auto test_base_peer_assert_failure_proc() noexce -> AssertFailureProc*
{
    return &assert_failure_proc;
}

}  // namespace cx
