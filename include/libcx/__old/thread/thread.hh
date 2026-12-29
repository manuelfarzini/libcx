/** @file libcx/thread/thread.hh **/

#ifndef CX_THREAD_THREAD_HH
#define CX_THREAD_THREAD_HH

#include "libcx/conf/hal.hh"
#include "libcx/context.hh"

namespace cx {
inline namespace thread {

using ThreadProc = proc (*)(Context&, mutaptr) noexce -> void;

/**
    A joinable native thread. Zero initialization gives an inactive thread.
    @inf
    - Do not copy or relocate an active thread, or call lifecycle functions on it concurrently.
    - A started thread is joined explicitly. Its entry data must outlive the callback.
**/
struct Thread
{
#if CX_SYSTEM_WIN
    HANDLE native;
#else
    pthread_t native;
#endif
    ThreadProc  call;
    mutaptr     data;
    Allocator   allocator;
};

#if CX_SYSTEM_WIN
fn WINAPI _thread_entry(mutaptr data) noexce -> DWORD
#else
fn _thread_entry(mutaptr data) noexce -> mutaptr
#endif
{
    auto& t = *cast(Thread*, data);
    auto ctx = default_context(t.allocator);
    t.call(ctx, t.data);
    cx_assert_hard(!temp_allocator_deinit(), "Thread temporary arena cleanup failed");
#if CX_SYSTEM_WIN
    return 0;
#else
    return null;
#endif
}

/**
    Starts `call` with an explicit context and the new thread's own temporary allocator.
    @req
    - `t` is inactive and `call` is not null.
**/
fn thread_start(
    Thread&     t,
    ThreadProc  call,
    mutaptr     data  = null,
    Allocator   a     = default_allocator()
) noexce -> ErrorCode {
    cx_assert(t.call == null && call != null);
    t.call = call;
    t.data = data;
    t.allocator = a;
#if CX_SYSTEM_WIN
    t.native = ::CreateThread(null, 0, _thread_entry, &t, 0, null);
    if (t.native == null) {
#else
    if (::pthread_create(&t.native, null, _thread_entry, &t) != 0) {
#endif
        t = {};
        return Err_OpFail;
    }
    return none;
}

/**
    Waits for an active thread and releases its native handle. Inactive threads are accepted.
    @req
    - An active `t` is not the calling thread.
**/
fn thread_join(Thread& t) noexce -> ErrorCode
{
    if (t.call == null) {
        return none;
    }
#if CX_SYSTEM_WIN
    if (::WaitForSingleObject(t.native, INFINITE) != WAIT_OBJECT_0 || !::CloseHandle(t.native)) {
#else
    if (::pthread_join(t.native, null) != 0) {
#endif
        return Err_OpFail;
    }
    t = {};
    return none;
}

fn thread_yield() noexce -> void
{
#if CX_SYSTEM_WIN
    ::SwitchToThread();
#else
    ::sched_yield();
#endif
}

}       // namespace thread
}       // namespace cx
#endif  // CX_THREAD_THREAD_HH
