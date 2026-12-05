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

/* Platform abstraction layer (PAL) API posix implementation */

/* amast-pragma: verbatim-include-std-on */

#undef _GNU_SOURCE
/* NOLINTNEXTLINE(bugprone-reserved-identifier) */
#define _GNU_SOURCE

#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#undef _POSIX_C_SOURCE
/* NOLINTNEXTLINE(bugprone-reserved-identifier) */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <sys/types.h>
#include <time.h>
#include <sched.h>
#include <features.h>
#include <unistd.h>
#include <errno.h>

/* amast-pragma: verbatim-include-std-off */

#include "common/compiler.h"
#include "common/macros.h"
#include "pal/pal.h"

/* to silence unused macro warnings */
AM_ASSERT_STATIC(_POSIX_C_SOURCE);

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
    /** pthread data */
    pthread_t thread;
    /** mutex protecting notification state */
    pthread_mutex_t mutex;
    /** condition variable for signaling */
    pthread_cond_t cond;
    /** task lifecycle state protected by am_tasks_mutex_ */
    enum am_task_state state;
    /** flag to track notification state */
    bool notified;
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
static pthread_mutex_t am_tasks_mutex_;
static pthread_mutex_t am_crit_mutex_;
static pthread_cond_t am_tasks_cond_;
static bool init_gate_open_;

/** PAL mutex descriptor */
struct am_mutex {
    /** pthread mutex */
    pthread_mutex_t mutex;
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

/* All PAL mutexes are non-recursive and use priority inheritance. */
static void am_mutex_init(pthread_mutex_t* me) {
    AM_ASSERT(me);

    pthread_mutexattr_t attr;
    int rc = pthread_mutexattr_init(&attr);
    AM_ASSERT(0 == rc);
    rc = pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT);
    AM_ASSERT(0 == rc);
    rc = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
    AM_ASSERT(0 == rc);
    rc = pthread_mutex_init(me, &attr);
    AM_ASSERT(0 == rc);
    rc = pthread_mutexattr_destroy(&attr);
    AM_ASSERT(0 == rc);
}

static void am_tasks_lock(void) {
    int rc = pthread_mutex_lock(&am_tasks_mutex_);
    AM_ASSERT(0 == rc);
}

static void am_tasks_unlock(void) {
    int rc = pthread_mutex_unlock(&am_tasks_mutex_);
    AM_ASSERT(0 == rc);
}

static void am_tasks_signal(void) {
    int rc = pthread_cond_broadcast(&am_tasks_cond_);
    AM_ASSERT(0 == rc);
}

static void am_tasks_wait(void) {
    int rc = pthread_cond_wait(&am_tasks_cond_, &am_tasks_mutex_);
    AM_ASSERT(0 == rc);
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
    int rc = pthread_cond_destroy(&task->cond);
    AM_ASSERT(0 == rc);
    rc = pthread_mutex_destroy(&task->mutex);
    AM_ASSERT(0 == rc);
    task->state = AM_TASK_STATE_FREE;
    am_tasks_signal();
}

/* Called with am_tasks_mutex_ locked; returns with it locked. */
static void am_task_join(struct am_task* task) {
    AM_ASSERT(am_task_is_joinable(task));
    AM_ASSERT(AM_TASK_STATE_FREE != task->state);
    AM_ASSERT(AM_TASK_STATE_JOINING != task->state);
    AM_ASSERT(!pthread_equal(pthread_self(), task->thread));

    /* Wait for the entry wrapper before claiming the join. This keeps
     * the task identifiable and able to receive notifications until exit. */
    while (am_task_is_alive(task)) {
        am_tasks_wait();
    }

    AM_ASSERT(AM_TASK_STATE_TERMINATED == task->state);
    task->state = AM_TASK_STATE_JOINING;
    pthread_t thread = task->thread;

    am_tasks_unlock();

    int rc = pthread_join(thread, NULL);
    AM_ASSERT(0 == rc);

    am_tasks_lock();

    am_task_release(task);
}

static void* thread_entry_wrapper(void* arg) {
    AM_ASSERT(arg);
    struct am_task* task = arg;

    /* The creator holds this lock until pthread_create() and naming finish. */
    am_tasks_lock();

    AM_ASSERT(AM_TASK_STATE_STARTING == task->state);
    AM_ASSERT(task->entry_fn);
    task->state = AM_TASK_STATE_INITIALIZING;

    am_tasks_unlock();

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

    if (am_task_is_joinable(task)) {
        task->state = AM_TASK_STATE_TERMINATED;
        am_tasks_signal();
    } else {
        am_task_release(task);
    }

    am_tasks_unlock();

    return NULL;
}

void am_crit_enter(void) {
    int rc = pthread_mutex_lock(&am_crit_mutex_);
    AM_ASSERT(0 == rc);
}

void am_crit_exit(void) {
    int rc = pthread_mutex_unlock(&am_crit_mutex_);
    AM_ASSERT(0 == rc);
}

int am_task_get_own_id(void) {
    pthread_t thread = pthread_self();
    int id = AM_TASK_ID_NONE;
    am_tasks_lock();
    if (AM_TASK_STATE_RUNNING == task_main_.state &&
        pthread_equal(task_main_.thread, thread)) {
        id = AM_TASK_ID_MAIN;
    } else {
        for (int i = 0; i < AM_COUNTOF(am_tasks_); ++i) {
            struct am_task* me = &am_tasks_[i];
            if (am_task_is_executing(me) && pthread_equal(me->thread, thread)) {
                id = am_pal_id_from_index(i);
                break;
            }
        }
    }
    am_tasks_unlock();
    AM_ASSERT(AM_TASK_ID_NONE != id);
    return id;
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

    am_mutex_init(&task->mutex);

    int ret = pthread_cond_init(&task->cond, /*attr=*/NULL);
    AM_ASSERT(0 == ret);

    pthread_attr_t attr;
    ret = pthread_attr_init(&attr);
    AM_ASSERT(0 == ret);

    ret = pthread_attr_setstacksize(
        &attr, (size_t)AM_MAX(cfg->stack_size, PTHREAD_STACK_MIN)
    );
    AM_ASSERT(0 == ret);

    int policy = SCHED_OTHER;
    ret = pthread_attr_setschedpolicy(&attr, policy);
    AM_ASSERT(0 == ret);

    int min_prio = sched_get_priority_min(policy);
    int max_prio = sched_get_priority_max(policy);

    int prio_scaled = cfg->prio * (max_prio - min_prio) / (AM_TASK_NUM_MAX - 1);
    int prio = min_prio + prio_scaled;

    struct sched_param param = {.sched_priority = prio};
    ret = pthread_attr_setschedparam(&attr, &param);
    AM_ASSERT(0 == ret);
    ret = pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    AM_ASSERT(0 == ret);
    ret = pthread_attr_setdetachstate(
        &attr,
        am_task_is_joinable(task) ? PTHREAD_CREATE_JOINABLE
                                  : PTHREAD_CREATE_DETACHED
    );
    AM_ASSERT(0 == ret);
    ret = pthread_create(&task->thread, &attr, thread_entry_wrapper, task);
    AM_ASSERT(0 == ret);
    ret = pthread_attr_destroy(&attr);
    AM_ASSERT(0 == ret);
    if (task->name) {
        pthread_setname_np(task->thread, task->name);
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
    int rc = pthread_mutex_lock(&t->mutex);
    AM_ASSERT(0 == rc);
    t->notified = true;
    rc = pthread_cond_signal(&t->cond);
    AM_ASSERT(0 == rc);
    rc = pthread_mutex_unlock(&t->mutex);
    AM_ASSERT(0 == rc);
    am_tasks_unlock();
}

void am_task_wait(int task_id) {
    if (AM_TASK_ID_NONE == task_id) {
        task_id = am_task_get_own_id();
    }
    AM_ASSERT(task_id == am_task_get_own_id());
    struct am_task* t = am_task_get_hnd(task_id);
    /* Only the task itself can wait, so its descriptor remains valid. */
    int rc = pthread_mutex_lock(&t->mutex);
    AM_ASSERT(0 == rc);
    while (!t->notified) {
        rc = pthread_cond_wait(&t->cond, &t->mutex);
        AM_ASSERT(0 == rc);
    }
    t->notified = false;
    rc = pthread_mutex_unlock(&t->mutex);
    AM_ASSERT(0 == rc);
}

int am_mutex_create(void) {
    int mutex = -1;

    am_tasks_lock();

    for (int i = 0; i < AM_COUNTOF(am_mutexes_); ++i) {
        struct am_mutex* me = &am_mutexes_[i];
        if (!me->valid) {
            mutex = i;
            am_mutex_init(&me->mutex);
            me->valid = true;
            break;
        }
    }

    am_tasks_unlock();

    AM_ASSERT(mutex >= 0);

    return am_pal_id_from_index(mutex);
}

void am_mutex_lock(int mutex) {
    int index = am_pal_index_from_id(mutex);
    AM_ASSERT(index < AM_COUNTOF(am_mutexes_));
    AM_ASSERT(am_mutexes_[index].valid);

    int rc = pthread_mutex_lock(&am_mutexes_[index].mutex);
    AM_ASSERT(0 == rc);
}

void am_mutex_unlock(int mutex) {
    int index = am_pal_index_from_id(mutex);
    AM_ASSERT(index < AM_COUNTOF(am_mutexes_));
    AM_ASSERT(am_mutexes_[index].valid);

    int rc = pthread_mutex_unlock(&am_mutexes_[index].mutex);
    AM_ASSERT(0 == rc);
}

void am_mutex_destroy(int mutex) {
    int index = am_pal_index_from_id(mutex);
    AM_ASSERT(index < AM_COUNTOF(am_mutexes_));

    am_tasks_lock();

    AM_ASSERT(am_mutexes_[index].valid);

    int rc = pthread_mutex_destroy(&am_mutexes_[index].mutex);
    AM_ASSERT(0 == rc);
    am_mutexes_[index].valid = false;

    am_tasks_unlock();
}

uint32_t am_time_get_ms(void) {
    struct timespec ts;
    int rc = clock_gettime(CLOCK_MONOTONIC, &ts);
    AM_ASSERT(0 == rc);
    uint64_t ms =
        ((uint64_t)ts.tv_sec * 1000U) + ((uint64_t)ts.tv_nsec / 1000000U);

    return (uint32_t)ms;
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

void am_sleep_ms(uint32_t ms) {
    if (0 == ms) {
        return;
    }
    struct timespec ts = {
        .tv_sec = ms / 1000,             /**< convert ms -> s */
        .tv_nsec = (ms % 1000) * 1000000 /**< remaining ms -> ns */
    };

    int rc = 0;
    do {
        rc = nanosleep(&ts, &ts);
    } while (rc == -1 && errno == EINTR);
    AM_ASSERT(0 == rc);
}

void am_sleep_till_ms(uint32_t ms) { am_sleep_till_ticks(AM_TIMEBASE_MS, ms); }

void am_sleep_till_ticks(int timebase, uint32_t ticks) {
    uint32_t now_ticks = am_time_get_ticks(timebase);
    uint32_t delay = ticks - now_ticks;
    if (delay != 0 && delay <= UINT32_MAX / 2) {
        am_sleep_ticks(timebase, delay);
    }
}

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

void* am_pal_global_init(void* arg) {
    (void)arg;
    /* Global initialization and deinitialization must be serialized. */
    AM_ASSERT(AM_TASK_STATE_FREE == task_main_.state);
    am_mutex_init(&am_crit_mutex_);
    am_mutex_init(&am_tasks_mutex_);
    int ret = pthread_cond_init(&am_tasks_cond_, NULL);
    AM_ASSERT(0 == ret);

    am_tasks_lock();

    struct am_task* task = &task_main_;

    memset(task, 0, sizeof(*task));

    task->thread = pthread_self();
    am_mutex_init(&task->mutex);

    ret = pthread_cond_init(&task->cond, /*attr=*/NULL);
    AM_ASSERT(0 == ret);
    task->state = AM_TASK_STATE_RUNNING;
    init_gate_open_ = false;

    am_tasks_unlock();

    return NULL;
}

static void am_ticker_deinit(void);

void am_pal_global_deinit(void) {
    AM_ASSERT(AM_TASK_ID_MAIN == am_task_get_own_id());

    am_ticker_deinit();

    am_tasks_lock();

    init_gate_open_ = true;

    am_tasks_signal();

    /* All task producers must be stopped before global deinitialization. */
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
    am_task_release(&task_main_);

    am_tasks_unlock();

    for (int i = 0; i < AM_COUNTOF(am_mutexes_); ++i) {
        struct am_mutex* mutex = &am_mutexes_[i];
        if (mutex->valid) {
            int rc = pthread_mutex_destroy(&mutex->mutex);
            AM_ASSERT(0 == rc);
            mutex->valid = false;
        }
    }

    /* All PAL users must have finished before destroying global resources. */
    int rc = pthread_cond_destroy(&am_tasks_cond_);
    AM_ASSERT(0 == rc);
    rc = pthread_mutex_destroy(&am_tasks_mutex_);
    AM_ASSERT(0 == rc);
    rc = pthread_mutex_destroy(&am_crit_mutex_);
    AM_ASSERT(0 == rc);
}

void am_on_idle(void) {
    am_crit_exit();
    int task_id = am_task_get_own_id();
    am_task_wait(task_id);
    am_crit_enter();
}

int am_get_cpu_count(void) {
    long nprocs = sysconf(_SC_NPROCESSORS_ONLN);
    return (nprocs < 1) ? 1 : (int)nprocs;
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

#define NSEC_PER_SEC 1000000000L

/** Ticker handler */
struct am_ticker {
    /** ticker name */
    const char* name;
    /** ticker identifier */
    int task_id;
    /** ticker configuration */
    struct am_ticker_cfg cfg;
    /** ticker thread is running */
    bool running;
    /** ticker is busy */
    bool busy;
    /** ticker period [ns] */
    long period_ns;
};

static struct am_ticker tickers[1];

static void timespec_add_ns(struct timespec* ts, long ns) {
    ts->tv_nsec += ns;

    while (ts->tv_nsec >= NSEC_PER_SEC) {
        ts->tv_nsec -= NSEC_PER_SEC;
        ts->tv_sec += 1;
    }
}

static void am_ticker_task(void* arg) {
    struct am_ticker* ticker = arg;
    AM_ASSERT(ticker);
    AM_ASSERT(ticker->cfg.tick_cb);

    struct timespec next;
    int ret = clock_gettime(CLOCK_MONOTONIC, &next);
    AM_ASSERT(0 == ret);

    while (AM_ATOMIC_LOAD_N(&ticker->running)) {
        timespec_add_ns(&next, ticker->period_ns);

        int rc = 0;
        do {
            rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        } while ((rc == EINTR) && AM_ATOMIC_LOAD_N(&ticker->running));

        if (!AM_ATOMIC_LOAD_N(&ticker->running)) {
            break;
        }

        AM_ASSERT(0 == rc);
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
        1000000L * am_time_get_ms_from_ticks(cfg->timebase, /*ticks=*/1);

    return am_pal_id_from_index(0);
}

void am_ticker_start(int ticker_id) {
    AM_ASSERT(ticker_id > 0 && ticker_id <= AM_COUNTOF(tickers));
    struct am_ticker* ticker = &tickers[am_pal_index_from_id(ticker_id)];
    AM_ASSERT(ticker->busy);

    bool was_running = AM_ATOMIC_EXCHANGE_N(&ticker->running, true);
    AM_ASSERT(!was_running);

    /* ticker task to feed timers */
    ticker->task_id = am_task_start(&(struct am_task_cfg){
        .name = ticker->name,
        .prio = ticker->cfg.priority_hint,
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

    AM_ASSERT(am_task_id_is_valid(ticker->task_id));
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
