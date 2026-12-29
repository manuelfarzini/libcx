/** @file libcx/thread/pool.hh **/

#ifndef CX_THREAD_POOL_HH
#define CX_THREAD_POOL_HH

#include "libcx/arr/slice.hh"
#include "libcx/thread/sync.hh"
#include "libcx/thread/thread.hh"

namespace cx {
inline namespace thread {

struct ThreadTask
{
    ThreadProc  call;
    mutaptr     data;
};

/**
    A fixed worker pool with a bounded FIFO of pending tasks.
    @inf
    - The pool and its caller-owned worker and queue buffers stay at fixed addresses until
      deinitialization succeeds. Workers borrow the provided allocator, which must support
      their concurrent uses. Each worker has its own temporary allocator.
    - Externally serialize initialization and deinitialization against all other pool calls.
      Call neither deinitialization nor `thread_pool_wait` from a pool callback.
    - Task data is borrowed until the callback finishes.
**/
struct ThreadPool
{
    Slice<Thread>      workers;
    Slice<ThreadTask>  queue;
    Mutex              mutex;
    Cond               ready;
    Cond               idle;
    isize              started;
    isize              head;
    isize              queued;
    isize              running;
    b32                stopping;
};

fn _thread_pool_worker(Context& ctx, mutaptr data) noexce -> void
{
    auto& pool = *cast(ThreadPool*, data);
    mutex_lock(pool.mutex);
    for (;;) {
        while (pool.queued == 0 && !pool.stopping) {
            cond_wait(pool.ready, pool.mutex);
        }
        if (pool.queued == 0) {
            break;
        }
        auto task = pool.queue[pool.head];
        pool.head = pool.head + 1 == pool.queue.len ? 0 : pool.head + 1;
        --pool.queued;
        ++pool.running;
        mutex_unlock(pool.mutex);

        auto task_ctx = ctx;
        task.call(task_ctx, task.data);

        mutex_lock(pool.mutex);
        --pool.running;
        if (pool.running == 0 && pool.queued == 0) {
            cond_broadcast(pool.idle);
        }
    }
    mutex_unlock(pool.mutex);
}

/** Drains pending work, joins the workers and stops borrowing both buffers. **/
fn thread_pool_deinit(ThreadPool& pool) noexce -> ErrorCode
{
    if (pool.workers.ptr == null) {
        return none;
    }
    mutex_lock(pool.mutex);
    pool.stopping = true;
    cond_broadcast(pool.ready);
    mutex_unlock(pool.mutex);

    for (isize i = 0; i < pool.started; ++i) {
        auto err = thread_join(pool.workers[i])
            or_return err;
    }
    cond_deinit(pool.idle);
    cond_deinit(pool.ready);
    mutex_deinit(pool.mutex);
    pool = {};
    return none;
}

/**
    Starts workers using the supplied inactive thread records and queue storage.
    @req
    - `pool` is not initialized. Both buffers are nonempty and the worker records are inactive.
    @ret
    - `none` on success. Startup failure joins any workers already started. If a join fails,
      the closing pool retains its state and the caller can retry `thread_pool_deinit`.
**/
fn thread_pool_init(
    ThreadPool&        pool,
    Slice<Thread>      workers,
    Slice<ThreadTask>  queue,
    Allocator          a  = default_allocator()
) noexce -> ErrorCode {
    cx_assert(pool.workers.ptr == null && workers.len > 0 && queue.len > 0);
    auto err = mutex_init(pool.mutex)
        or_return err;
    err = cond_init(pool.ready) or_else {
        mutex_deinit(pool.mutex);
        return err;
    }
    err = cond_init(pool.idle) or_else {
        cond_deinit(pool.ready);
        mutex_deinit(pool.mutex);
        return err;
    }
    pool.workers = workers;
    pool.queue = queue;
    pool.started = 0;
    pool.head = 0;
    pool.queued = 0;
    pool.running = 0;
    pool.stopping = false;
    for (; pool.started < workers.len; ++pool.started) {
        err = thread_start(workers[pool.started], _thread_pool_worker, &pool, a) or_else {
            auto cleanup_err = thread_pool_deinit(pool);
            return cleanup_err ? cleanup_err : err;
        }
    }
    return none;
}

/**
    Queues a task without blocking for space.
    @ret
    - `none` if queued. `AllocErr_Exhausted` if the bounded queue is full.
    - `Err_OpFail` if the pool is closing after a failed join.
**/
fn thread_pool_submit(ThreadPool& pool, ThreadTask task) noexce -> ErrorCode
{
    cx_assert(task.call != null);
    mutex_lock(pool.mutex);
    ErrorCode err = none;
    if (pool.stopping) {
        err = Err_OpFail;
    } else if (pool.queued == pool.queue.len) {
        err = AllocErr_Exhausted;
    } else {
        isize room = pool.queue.len - pool.head;
        isize tail = pool.queued < room ? pool.head + pool.queued : pool.queued - room;
        pool.queue[tail] = task;
        ++pool.queued;
        cond_signal(pool.ready);
    }
    mutex_unlock(pool.mutex);
    return err;
}

/** Waits until the pool is idle. Do not call this from one of the pool's callbacks. **/
fn thread_pool_wait(ThreadPool& pool) noexce -> void
{
    mutex_lock(pool.mutex);
    while (pool.queued != 0 || pool.running != 0) {
        cond_wait(pool.idle, pool.mutex);
    }
    mutex_unlock(pool.mutex);
}

}       // namespace thread
}       // namespace cx
#endif  // CX_THREAD_POOL_HH
