/*
 * The MIT License (MIT)
 *
 * Copyright (c) Adel Mamin
 *
 * Source: https://github.com/adel-mamin/amast
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/* Platform abstraction layer (PAL) API libuv implementation */

/* amast-pragma: verbatim-include-std-on */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#include <sched.h>
#endif
#include <uv.h>

/* amast-pragma: verbatim-include-std-off */

#include "common/compiler.h"
#include "common/macros.h"
#include "pal/pal.h"

/** PAL task lifecycle state. */
enum am_task_state {
    AM_TASK_STATE_FREE = 0,
    AM_TASK_STATE_STARTING,
    AM_TASK_STATE_INITIALIZING,
    AM_TASK_STATE_WAITING_INIT,
    AM_TASK_STATE_RUNNING,
    AM_TASK_STATE_TERMINATED,
    AM_TASK_STATE_JOINING
};

/** PAL task descriptor */
struct am_task {
    /** libuv thread handle */
    uv_thread_t thread;
    /** mutex protecting notification state */
    uv_mutex_t mutex;
    /** condition variable for signaling */
    uv_cond_t cond;
    /** task lifecycle state protected by am_tasks_mutex_ */
    enum am_task_state state;
    /** flag to track notification state */
    bool notified;
    /** priority hint */
    int prio;
    /** init function */
    void (*init_fn)(void* arg);
    /** entry function */
    void (*entry_fn)(void* arg);
    /** entry function argument */
    void* arg;
    /** flags */
    unsigned flags;
    /** task name */
    const char* name;
};

static struct am_task task_main_ = {0};
static struct am_task am_tasks_[AM_TASK_NUM_MAX] = {0};

/* Protects task descriptor lifetimes and the startup gate. */
static uv_mutex_t am_tasks_mutex_;
static uv_cond_t am_tasks_cond_;
static bool init_gate_open_;
static uv_key_t am_task_key_;

static uv_loop_t* loop_;
static bool loop_owned_;

/** Non-recursive mutex with portable ownership checks. */
struct am_checked_mutex {
    uv_mutex_t mutex;  /**< mutex proper */
    uv_cond_t cond;    /**< conditional variable */
    uv_thread_t owner; /**< mutex owner */
    bool held;         /**< held flag */
};

static struct am_checked_mutex am_crit_mutex_;

/** PAL mutex descriptor */
struct am_mutex {
    /** mutex */
    struct am_checked_mutex mutex;
    /** the mutex is valid */
    bool valid;
};

/** Maximum number of mutexes */
#ifndef AM_PAL_MUTEX_NUM_MAX
#define AM_PAL_MUTEX_NUM_MAX 2
#endif

static struct am_mutex am_mutexes_[AM_PAL_MUTEX_NUM_MAX] = {0};

static int am_pal_index_from_id(int id) {
    AM_ASSERT(id > 0);
    return id - 1;
}

static int am_pal_id_from_index(int index) {
    AM_ASSERT(index >= 0);
    return index + 1;
}

static bool am_task_id_is_valid(int task_id) {
    if (AM_TASK_ID_MAIN == task_id) {
        return true;
    }
    if ((AM_TASK_ID_NONE == task_id) || (task_id < 0)) {
        return false;
    }
    return task_id <= AM_COUNTOF(am_tasks_);
}

static struct am_task* am_task_get_hnd(int task_id) {
    AM_ASSERT(am_task_id_is_valid(task_id));
    if (AM_TASK_ID_MAIN == task_id) {
        return &task_main_;
    }
    return &am_tasks_[am_pal_index_from_id(task_id)];
}

static void am_mutex_init(uv_mutex_t* mutex) {
    int rc = uv_mutex_init(mutex);
    AM_ASSERT(0 == rc);
}

static void am_cond_init(uv_cond_t* cond) {
    int rc = uv_cond_init(cond);
    AM_ASSERT(0 == rc);
}

/* libuv has no portable error-checking mutex type. These public locks
 * keep their ownership predicate under a native mutex and condition variable.
 * Do not use the PAL critical section to protect this predicate. */
static void am_checked_mutex_init(struct am_checked_mutex* me) {
    am_mutex_init(&me->mutex);
    am_cond_init(&me->cond);
    me->held = false;
}

static void am_checked_mutex_lock(struct am_checked_mutex* me) {
    uv_thread_t self = uv_thread_self();
    uv_mutex_lock(&me->mutex);
    while (me->held) {
        AM_ASSERT(!uv_thread_equal(&me->owner, &self));
        uv_cond_wait(&me->cond, &me->mutex);
    }
    me->owner = self;
    me->held = true;
    uv_mutex_unlock(&me->mutex);
}

static void am_checked_mutex_unlock(struct am_checked_mutex* me) {
    uv_thread_t self = uv_thread_self();
    uv_mutex_lock(&me->mutex);
    AM_ASSERT(me->held);
    AM_ASSERT(uv_thread_equal(&me->owner, &self));
    me->held = false;
    uv_cond_signal(&me->cond);
    uv_mutex_unlock(&me->mutex);
}

/* The caller must ensure there are no concurrent users or waiters. */
static void am_checked_mutex_destroy(struct am_checked_mutex* me) {
    uv_mutex_lock(&me->mutex);
    AM_ASSERT(!me->held);
    uv_mutex_unlock(&me->mutex);
    uv_cond_destroy(&me->cond);
    uv_mutex_destroy(&me->mutex);
}

static void am_tasks_lock(void) { uv_mutex_lock(&am_tasks_mutex_); }

static void am_tasks_unlock(void) { uv_mutex_unlock(&am_tasks_mutex_); }

static void am_tasks_signal(void) { uv_cond_broadcast(&am_tasks_cond_); }

static void am_tasks_wait(void) {
    uv_cond_wait(&am_tasks_cond_, &am_tasks_mutex_);
}

/* Called with am_tasks_mutex_ locked. */
static bool am_task_is_executing(const struct am_task* task) {
    return AM_TASK_STATE_INITIALIZING == task->state ||
           AM_TASK_STATE_WAITING_INIT == task->state ||
           AM_TASK_STATE_RUNNING == task->state;
}

/* Includes reserved tasks whose thread wrapper has not started yet. */
static bool am_task_is_alive(const struct am_task* task) {
    return AM_TASK_STATE_STARTING == task->state || am_task_is_executing(task);
}

static bool am_task_is_joinable(const struct am_task* task) {
    return !(task->flags & AM_TASK_FLAG_DETACH);
}

/* Called with am_tasks_mutex_ locked, after the final task access. */
static void am_task_release(struct am_task* task) {
    uv_cond_destroy(&task->cond);
    uv_mutex_destroy(&task->mutex);
    task->state = AM_TASK_STATE_FREE;
    am_tasks_signal();
}

/* Called with am_tasks_mutex_ locked; returns with it locked. */
static void am_task_join(struct am_task* task) {
    AM_ASSERT(am_task_is_joinable(task));
    AM_ASSERT(AM_TASK_STATE_FREE != task->state);
    AM_ASSERT(AM_TASK_STATE_JOINING != task->state);
    AM_ASSERT(uv_key_get(&am_task_key_) != task);

    /* Wait for the entry wrapper before claiming the join. This keeps
     * the task identifiable and able to receive notifications until exit. */
    while (am_task_is_alive(task)) {
        am_tasks_wait();
    }
    AM_ASSERT(AM_TASK_STATE_TERMINATED == task->state);
    task->state = AM_TASK_STATE_JOINING;
    uv_thread_t thread = task->thread;
    am_tasks_unlock();
    int rc = uv_thread_join(&thread);
    AM_ASSERT(0 == rc);
    am_tasks_lock();
    am_task_release(task);
}

static void task_entry_wrapper(void* arg) {
    AM_ASSERT(arg);
    struct am_task* task = arg;

    /* The creator holds this lock until creation and detachment finish. */
    am_tasks_lock();
    AM_ASSERT(AM_TASK_STATE_STARTING == task->state);
    AM_ASSERT(task->entry_fn);
    task->state = AM_TASK_STATE_INITIALIZING;
    uv_key_set(&am_task_key_, task);
    am_tasks_unlock();

#ifndef _WIN32
    /* Preserve the original libuv port's POSIX scheduling policy.
     * SCHED_OTHER normally has only one native priority. */
    int policy = SCHED_OTHER;
    int min_prio = sched_get_priority_min(policy);
    int max_prio = sched_get_priority_max(policy);
    AM_ASSERT(min_prio >= 0 && max_prio >= min_prio);
    struct sched_param param = {
        .sched_priority = min_prio + (task->prio * (max_prio - min_prio) /
                                         (AM_TASK_NUM_MAX - 1))
    };
    int rc = pthread_setschedparam(pthread_self(), policy, &param);
    AM_ASSERT(0 == rc);
#endif

    if (task->init_fn) {
        task->init_fn(task->arg);
    }
    if (task->flags & AM_TASK_FLAG_WAIT_INIT) {
        am_task_init_wait();
    }
    am_tasks_lock();
    AM_ASSERT(AM_TASK_STATE_INITIALIZING == task->state);
    task->state = AM_TASK_STATE_RUNNING;
    am_tasks_unlock();

    task->entry_fn(task->arg);

    am_tasks_lock();
    uv_key_set(&am_task_key_, NULL);
    if (am_task_is_joinable(task)) {
        task->state = AM_TASK_STATE_TERMINATED;
        am_tasks_signal();
    } else {
        am_task_release(task);
    }
    am_tasks_unlock();
}

void am_crit_enter(void) { am_checked_mutex_lock(&am_crit_mutex_); }

void am_crit_exit(void) { am_checked_mutex_unlock(&am_crit_mutex_); }

int am_task_get_own_id(void) {
    /* Do not compare detached thread handles: on some platforms detachment
     * closes the handle. TLS remains valid for the entire user callback. */
    const struct am_task* task = uv_key_get(&am_task_key_);
    AM_ASSERT(task);
    if (task == &task_main_) {
        return AM_TASK_ID_MAIN;
    }
    return am_pal_id_from_index((int)(task - am_tasks_));
}

int am_task_start(struct am_task_cfg* cfg) {
    AM_ASSERT(cfg);
    AM_ASSERT(cfg->entry_fn);
    AM_ASSERT(cfg->prio >= 0);
    AM_ASSERT(cfg->prio < AM_TASK_NUM_MAX);

    am_tasks_lock();

    int index = -1;
    struct am_task* task = NULL;
    for (int i = 0; i < AM_COUNTOF(am_tasks_); ++i) {
        if (AM_TASK_STATE_FREE == am_tasks_[i].state) {
            index = i;
            task = &am_tasks_[i];
            task->state = AM_TASK_STATE_STARTING;
            break;
        }
    }
    AM_ASSERT(index >= 0);
    task->notified = false;
    task->init_fn = cfg->init_fn;
    task->entry_fn = cfg->entry_fn;
    task->arg = cfg->arg;
    task->flags = cfg->flags;
    task->name = cfg->name;

    task->prio = cfg->prio;
    am_mutex_init(&task->mutex);
    am_cond_init(&task->cond);

    int rc = uv_thread_create(&task->thread, task_entry_wrapper, task);
    AM_ASSERT(0 == rc);
    if (!am_task_is_joinable(task)) {
        rc = uv_thread_detach(&task->thread);
        AM_ASSERT(0 == rc);
    }

    am_tasks_unlock();

    return am_pal_id_from_index(index);
}

void am_task_notify(int task_id) {
    AM_ASSERT(task_id != AM_TASK_ID_NONE);
    struct am_task* t = am_task_get_hnd(task_id);

    am_tasks_lock();

    AM_ASSERT(am_task_is_alive(t));
    /* Keep the descriptor allocated until notification completes.
     * Lock order: task table, then task mutex. */
    uv_mutex_lock(&t->mutex);
    t->notified = true;
    uv_cond_signal(&t->cond);
    uv_mutex_unlock(&t->mutex);

    am_tasks_unlock();
}

void am_task_wait(int task_id) {
    if (AM_TASK_ID_NONE == task_id) {
        task_id = am_task_get_own_id();
    }
    AM_ASSERT(task_id == am_task_get_own_id());
    struct am_task* t = am_task_get_hnd(task_id);
    /* Only the task itself can wait, so its descriptor remains valid. */
    uv_mutex_lock(&t->mutex);
    while (!t->notified) {
        uv_cond_wait(&t->cond, &t->mutex);
    }
    t->notified = false;
    uv_mutex_unlock(&t->mutex);
}

int am_mutex_create(void) {
    am_tasks_lock();

    int mutex = -1;
    for (int i = 0; i < AM_COUNTOF(am_mutexes_); ++i) {
        struct am_mutex* me = &am_mutexes_[i];
        if (!me->valid) {
            mutex = i;
            me->valid = true;
            am_checked_mutex_init(&me->mutex);
            break;
        }
    }
    AM_ASSERT(mutex >= 0);

    am_tasks_unlock();

    return am_pal_id_from_index(mutex);
}
void am_mutex_lock(int mutex) {
    int index = am_pal_index_from_id(mutex);
    AM_ASSERT(index < AM_COUNTOF(am_mutexes_));
    AM_ASSERT(am_mutexes_[index].valid);
    am_checked_mutex_lock(&am_mutexes_[index].mutex);
}

void am_mutex_unlock(int mutex) {
    int index = am_pal_index_from_id(mutex);
    AM_ASSERT(index < AM_COUNTOF(am_mutexes_));
    AM_ASSERT(am_mutexes_[index].valid);
    am_checked_mutex_unlock(&am_mutexes_[index].mutex);
}
void am_mutex_destroy(int mutex) {
    int index = am_pal_index_from_id(mutex);
    AM_ASSERT(index < AM_COUNTOF(am_mutexes_));

    am_tasks_lock();

    AM_ASSERT(am_mutexes_[index].valid);
    am_checked_mutex_destroy(&am_mutexes_[index].mutex);
    am_mutexes_[index].valid = false;

    am_tasks_unlock();
}

#define NSEC_PER_MSEC 1000000ULL

uint32_t am_time_get_ms(void) {
    /* uv_now()/uv_update_time() access the shared event loop. uv_hrtime()
     * is monotonic and does not mutate event-loop state from worker tasks. */
    return (uint32_t)(uv_hrtime() / NSEC_PER_MSEC);
}

uint32_t am_time_get_ticks(int timebase) {
    AM_ASSERT(AM_TIMEBASE_DEFAULT == timebase || AM_TIMEBASE_MS == timebase);
    return am_time_get_ms();
}

uint32_t am_time_get_ticks_from_ms(int timebase, uint32_t ms) {
    AM_ASSERT(AM_TIMEBASE_DEFAULT == timebase || AM_TIMEBASE_MS == timebase);
    return ms;
}

uint32_t am_time_get_ms_from_ticks(int timebase, uint32_t ticks) {
    AM_ASSERT(AM_TIMEBASE_DEFAULT == timebase || AM_TIMEBASE_MS == timebase);
    return ticks;
}

void am_sleep_ticks(int timebase, uint32_t ticks) {
    AM_ASSERT(AM_TIMEBASE_DEFAULT == timebase || AM_TIMEBASE_MS == timebase);
    if (0 == ticks) {
        return;
    }
    am_sleep_ms(ticks);
}

void am_sleep_ms(uint32_t ms) { uv_sleep((unsigned)ms); }

void am_sleep_till_ticks(int timebase, uint32_t ticks) {
    uint32_t now = am_time_get_ticks(timebase);
    uint32_t delay = ticks - now;
    /* Modular comparison: deadlines are unambiguous within half the range. */
    if (delay != 0 && delay <= UINT32_MAX / 2) {
        am_sleep_ticks(timebase, delay);
    }
}

void am_sleep_till_ms(uint32_t ms) { am_sleep_till_ticks(AM_TIMEBASE_MS, ms); }

int am_vprintf(const char* fmt, va_list args) {
    am_crit_enter();
    int rc = vprintf(fmt, args);
    am_crit_exit();
    return rc;
}

int am_vprintff(const char* fmt, va_list args) {
    am_crit_enter();
    int rc = vprintf(fmt, args);
    am_pal_flush();
    am_crit_exit();
    return rc;
}

int am_printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    am_crit_enter();
    int rc = vprintf(fmt, args);
    am_crit_exit();
    va_end(args);
    return rc;
}

int am_printf_unsafe(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int rc = vprintf(fmt, args);
    va_end(args);
    return rc;
}

int am_printff(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    am_crit_enter();
    int rc = vprintf(fmt, args);
    am_pal_flush();
    am_crit_exit();
    va_end(args);
    return rc;
}

void am_pal_flush(void) { fflush(stdout); }

/* Global initialization and deinitialization must be serialized. */
void* am_pal_global_init(void* arg) {
    AM_ASSERT(AM_TASK_STATE_FREE == task_main_.state);
    AM_ASSERT(!loop_);
    loop_owned_ = (arg == NULL);
    if (loop_owned_) {
        loop_ = malloc(sizeof(*loop_));
        AM_ASSERT(loop_);
        int rc = uv_loop_init(loop_);
        AM_ASSERT(0 == rc);
    } else {
        loop_ = arg;
    }

    am_checked_mutex_init(&am_crit_mutex_);
    am_mutex_init(&am_tasks_mutex_);
    am_cond_init(&am_tasks_cond_);
    int rc = uv_key_create(&am_task_key_);
    AM_ASSERT(0 == rc);

    am_tasks_lock();

    struct am_task* task = &task_main_;
    memset(task, 0, sizeof(*task));
    task->thread = uv_thread_self();
    am_mutex_init(&task->mutex);
    am_cond_init(&task->cond);
    task->state = AM_TASK_STATE_RUNNING;
    uv_key_set(&am_task_key_, task);
    init_gate_open_ = false;

    am_tasks_unlock();

    return loop_;
}

static void close_cb(uv_handle_t* handle, void* arg) {
    (void)arg;
    if (!uv_is_closing(handle)) {
        uv_close(handle, NULL);
    }
}

static void am_ticker_deinit(void);

void am_pal_global_deinit(void) {
    AM_ASSERT(AM_TASK_ID_MAIN == am_task_get_own_id());
    /* As in POSIX, the caller must stop event producers before deinit. */
    am_ticker_deinit();

    am_tasks_lock();

    init_gate_open_ = true;
    am_tasks_signal();

    for (int i = 0; i < AM_COUNTOF(am_tasks_); ++i) {
        struct am_task* task = &am_tasks_[i];
        if (AM_TASK_STATE_FREE == task->state) {
            continue;
        }
        if (am_task_is_joinable(task)) {
            am_task_join(task);
        } else {
            while (AM_TASK_STATE_FREE != task->state) {
                am_tasks_wait();
            }
        }
    }

    am_tasks_unlock();

    /* A caller-supplied loop is borrowed, not owned by PAL. */
    if (loop_owned_) {
        uv_walk(loop_, close_cb, NULL);
        uv_run(loop_, UV_RUN_DEFAULT);
        uv_run(loop_, UV_RUN_NOWAIT);
        int rc = uv_loop_close(loop_);
        AM_ASSERT(0 == rc);
        free(loop_);
    }
    loop_ = NULL;
    loop_owned_ = false;

    am_tasks_lock();

    uv_key_set(&am_task_key_, NULL);
    am_task_release(&task_main_);
    for (int i = 0; i < AM_COUNTOF(am_mutexes_); ++i) {
        struct am_mutex* mutex = &am_mutexes_[i];
        if (mutex->valid) {
            am_checked_mutex_destroy(&mutex->mutex);
            mutex->valid = false;
        }
    }

    am_tasks_unlock();

    uv_key_delete(&am_task_key_);
    uv_cond_destroy(&am_tasks_cond_);
    uv_mutex_destroy(&am_tasks_mutex_);
    am_checked_mutex_destroy(&am_crit_mutex_);
}

void am_on_idle(void) {
    am_crit_exit();
    int task_id = am_task_get_own_id();
    am_task_wait(task_id);
    am_crit_enter();
}
int am_get_cpu_count(void) {
    int count = 0;
    uv_cpu_info_t* info = NULL;
    if (0 == uv_cpu_info(&info, &count)) {
        uv_free_cpu_info(info, count);
    }
    return count > 0 ? count : 1;
}

void am_task_run(void) {}

void am_task_init_wait(void) {
    int task_id = am_task_get_own_id();

    am_tasks_lock();

    if (AM_TASK_ID_MAIN == task_id) {
        while (!init_gate_open_) {
            bool all_ready = true;
            for (int i = 0; i < AM_COUNTOF(am_tasks_); ++i) {
                const struct am_task* task = &am_tasks_[i];
                if ((AM_TASK_STATE_STARTING == task->state ||
                        AM_TASK_STATE_INITIALIZING == task->state) &&
                    (task->flags & AM_TASK_FLAG_WAIT_INIT)) {
                    all_ready = false;
                    break;
                }
            }
            if (all_ready) {
                init_gate_open_ = true;
                am_tasks_signal();
            } else {
                am_tasks_wait();
            }
        }
    } else {
        struct am_task* task = am_task_get_hnd(task_id);
        /* Preserve the caller's phase: this API can also be called
         * explicitly from an initialization or entry function. */
        enum am_task_state state = task->state;
        AM_ASSERT(
            AM_TASK_STATE_INITIALIZING == state ||
            AM_TASK_STATE_RUNNING == state
        );
        if (!init_gate_open_) {
            task->state = AM_TASK_STATE_WAITING_INIT;
            am_tasks_signal();
            while (!init_gate_open_) {
                am_tasks_wait();
            }
            task->state = state;
        }
    }

    am_tasks_unlock();
}

/** Ticker handler. */
struct am_ticker {
    /** ticker name */
    const char* name;
    /** ticker task ID */
    int task_id;
    /** ticker configuration */
    struct am_ticker_cfg cfg;
    /** ticker is running */
    bool running;
    /** ticker is busy */
    bool busy;
    /** ticker period [ns] */
    uint64_t period_ns;
};

static struct am_ticker tickers[1];

static void am_ticker_task(void* arg) {
    struct am_ticker* ticker = arg;
    AM_ASSERT(ticker);
    AM_ASSERT(ticker->cfg.tick_cb);
    const uint64_t period_ns = ticker->period_ns;
    uint64_t next_ns = uv_hrtime();
    while (AM_ATOMIC_LOAD_N(&ticker->running)) {
        next_ns += period_ns;
        while (AM_ATOMIC_LOAD_N(&ticker->running)) {
            uint64_t now_ns = uv_hrtime();
            if (now_ns >= next_ns) {
                break;
            }
            uint64_t sleep_ns = next_ns - now_ns;
            unsigned sleep_ms = (unsigned)(sleep_ns / NSEC_PER_MSEC);
            if (sleep_ms == 0) {
                sleep_ms = 1;
            }
            uv_sleep(sleep_ms);
        }
        if (!AM_ATOMIC_LOAD_N(&ticker->running)) {
            break;
        }
        ticker->cfg.tick_cb(ticker->cfg.ctx);
    }
}

int am_ticker_create(const struct am_ticker_cfg* cfg) {
    AM_ASSERT(cfg);
    AM_ASSERT(cfg->tick_cb);
    struct am_ticker* ticker = &tickers[0];
    AM_ASSERT(!ticker->busy);
    memset(ticker, 0, sizeof(*ticker));
    ticker->name = cfg->name;
    ticker->busy = true;
    ticker->cfg = *cfg;
    ticker->period_ns =
        NSEC_PER_MSEC * am_time_get_ms_from_ticks(cfg->timebase, 1);
    AM_ASSERT(ticker->period_ns > 0);
    return am_pal_id_from_index(0);
}

void am_ticker_start(int ticker_id) {
    AM_ASSERT(ticker_id > 0 && ticker_id <= AM_COUNTOF(tickers));
    struct am_ticker* ticker = &tickers[am_pal_index_from_id(ticker_id)];
    AM_ASSERT(ticker->busy);
    bool was_running = AM_ATOMIC_EXCHANGE_N(&ticker->running, true);
    AM_ASSERT(!was_running);
    ticker->task_id = am_task_start(&(struct am_task_cfg){
        .name = ticker->name,
        .prio = ticker->cfg.priority_hint,
        .stack = NULL,
        .stack_size = 0,
        .init_fn = NULL,
        .entry_fn = am_ticker_task,
        .flags = AM_TASK_FLAG_WAIT_INIT,
        .arg = ticker
    });
}

void am_ticker_stop(int ticker_id) {
    AM_ASSERT(ticker_id > 0 && ticker_id <= AM_COUNTOF(tickers));
    struct am_ticker* ticker = &tickers[am_pal_index_from_id(ticker_id)];
    AM_ASSERT(ticker->busy);
    bool was_running = AM_ATOMIC_EXCHANGE_N(&ticker->running, false);
    AM_ASSERT(was_running);
    struct am_task* task = am_task_get_hnd(ticker->task_id);

    am_tasks_lock();

    AM_ASSERT(init_gate_open_);
    am_task_join(task);
    ticker->task_id = AM_TASK_ID_NONE;

    am_tasks_unlock();
}

static void am_ticker_deinit(void) {
    for (int i = 0; i < AM_COUNTOF(tickers); ++i) {
        AM_ASSERT(!AM_ATOMIC_LOAD_N(&tickers[i].running));
        AM_ASSERT(AM_TASK_ID_NONE == tickers[i].task_id);
        memset(&tickers[i], 0, sizeof(tickers[i]));
    }
}
