/** @file libcx/thread/sync.hh **/

#ifndef CX_THREAD_SYNC_HH
#define CX_THREAD_SYNC_HH

#include "libcx/conf/hal.hh"
#include "libcx/conf/macro.hh"
#include "libcx/conf/prelude.hh"

namespace cx {
inline namespace thread {

// Explicitly initialize and destroy each primitive. Its address stays fixed while live.
struct Mutex
{
#if CX_SYSTEM_WIN
    SRWLOCK native;
#else
    pthread_mutex_t native;
#endif
};

struct RwMutex
{
#if CX_SYSTEM_WIN
    SRWLOCK native;
#else
    pthread_rwlock_t native;
#endif
};

struct Cond
{
#if CX_SYSTEM_WIN
    CONDITION_VARIABLE native;
#else
    pthread_cond_t native;
#endif
};

fn mutex_init(Mutex& m) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    ::InitializeSRWLock(&m.native);
    return none;
#else
    if (::pthread_mutex_init(&m.native, null) != 0) {
        return Err_OpFail;
    }
    return none;
#endif
}

fn mutex_deinit(Mutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    cx_unused(m);
#else
    cx_assert_hard(::pthread_mutex_destroy(&m.native) == 0, "Destroying a busy mutex");
#endif
}

fn mutex_lock(Mutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    ::AcquireSRWLockExclusive(&m.native);
#else
    cx_assert_hard(::pthread_mutex_lock(&m.native) == 0, "Mutex lock failed");
#endif
}

fn mutex_try_lock(Mutex& m) noexce -> b32
{
#if CX_SYSTEM_WIN
    return ::TryAcquireSRWLockExclusive(&m.native) != 0;
#else
    int status = ::pthread_mutex_trylock(&m.native);
    cx_assert_hard(status == 0 || status == EBUSY, "Mutex try-lock failed");
    return status == 0;
#endif
}

fn mutex_unlock(Mutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    ::ReleaseSRWLockExclusive(&m.native);
#else
    cx_assert_hard(::pthread_mutex_unlock(&m.native) == 0, "Mutex unlock failed");
#endif
}

fn rw_mutex_init(RwMutex& m) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    ::InitializeSRWLock(&m.native);
    return none;
#else
    if (::pthread_rwlock_init(&m.native, null) != 0) {
        return Err_OpFail;
    }
    return none;
#endif
}

fn rw_mutex_deinit(RwMutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    cx_unused(m);
#else
    cx_assert_hard(::pthread_rwlock_destroy(&m.native) == 0, "Destroying a busy read-write lock");
#endif
}

fn rw_mutex_lock(RwMutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    ::AcquireSRWLockExclusive(&m.native);
#else
    cx_assert_hard(::pthread_rwlock_wrlock(&m.native) == 0, "Read-write lock failed");
#endif
}

fn rw_mutex_unlock(RwMutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    ::ReleaseSRWLockExclusive(&m.native);
#else
    cx_assert_hard(::pthread_rwlock_unlock(&m.native) == 0, "Read-write unlock failed");
#endif
}

fn rw_mutex_lock_shared(RwMutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    ::AcquireSRWLockShared(&m.native);
#else
    cx_assert_hard(::pthread_rwlock_rdlock(&m.native) == 0, "Read lock failed");
#endif
}

fn rw_mutex_unlock_shared(RwMutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    ::ReleaseSRWLockShared(&m.native);
#else
    cx_assert_hard(::pthread_rwlock_unlock(&m.native) == 0, "Read unlock failed");
#endif
}

fn cond_init(Cond& c) noexce -> ErrorCode
{
#if CX_SYSTEM_WIN
    ::InitializeConditionVariable(&c.native);
    return none;
#else
    if (::pthread_cond_init(&c.native, null) != 0) {
        return Err_OpFail;
    }
    return none;
#endif
}

fn cond_deinit(Cond& c) noexce -> void
{
#if CX_SYSTEM_WIN
    cx_unused(c);
#else
    cx_assert_hard(::pthread_cond_destroy(&c.native) == 0, "Destroying a busy condition");
#endif
}

/**
    Releases `m` while waiting and returns with it locked. Recheck the predicate in a loop.
    @req
    - The caller holds `m` and all current waiters use the same mutex.
**/
fn cond_wait(Cond& c, Mutex& m) noexce -> void
{
#if CX_SYSTEM_WIN
    cx_assert_hard(::SleepConditionVariableSRW(&c.native, &m.native, INFINITE, 0) != 0,
                   "Condition wait failed");
#else
    cx_assert_hard(::pthread_cond_wait(&c.native, &m.native) == 0, "Condition wait failed");
#endif
}

fn cond_signal(Cond& c) noexce -> void
{
#if CX_SYSTEM_WIN
    ::WakeConditionVariable(&c.native);
#else
    cx_assert_hard(::pthread_cond_signal(&c.native) == 0, "Condition signal failed");
#endif
}

fn cond_broadcast(Cond& c) noexce -> void
{
#if CX_SYSTEM_WIN
    ::WakeAllConditionVariable(&c.native);
#else
    cx_assert_hard(::pthread_cond_broadcast(&c.native) == 0, "Condition broadcast failed");
#endif
}

}       // namespace thread
}       // namespace cx
#endif  // CX_THREAD_SYNC_HH
