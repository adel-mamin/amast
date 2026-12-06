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

/**
 * @file
 *
 * Platform Abstraction Layer (PAL) API documentation.
 */

#ifndef AM_PAL_H_INCLUDED
#define AM_PAL_H_INCLUDED

#include <stdint.h>
#include <stdarg.h>
#include <stdbool.h>

/** Maximum number of PAL tasks. */
#ifndef AM_TASK_NUM_MAX
#define AM_TASK_NUM_MAX 64
#endif

/** Invalid task ID. */
#define AM_TASK_ID_NONE 0

/** Main task ID. */
#define AM_TASK_ID_MAIN (-1)

/** Mark task as non-joinable */
#define AM_TASK_FLAG_DETACH (1U << 0U)

/**
 * PAL calls task's entry() callback after executing init() callbacks
 * of all tasks with this flag set.
 */
#define AM_TASK_FLAG_WAIT_INIT (1U << 1U)

/** Default timebase. */
#define AM_TIMEBASE_DEFAULT 0

/** Millisecond timebase. */
#define AM_TIMEBASE_MS 1

/** Invalid priority. */
#define AM_PRIO_INVALID ((uint8_t)-1)
/** The minimum priority level. */
#define AM_PRIO_MIN 0
/** The maximum priority level. */
#define AM_PRIO_MAX (AM_TASK_NUM_MAX - 1)

/** The low priority level. */
#define AM_PRIO_LOW (AM_PRIO_MAX / 4)
/** The medium priority level. */
#define AM_PRIO_MID (AM_PRIO_MAX / 2)
/** The high priority level. */
#define AM_PRIO_HIGH ((3 * AM_PRIO_MAX) / 4)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * PAL initialization.
 *
 * Call before using PAL synchronization, task, ticker or synchronized
 * logging APIs. Serialize initialization and deinitialization.
 *
 * @param arg  platform specific handler. Can be NULL.
 *
 * @return Platform specific handler. Can be NULL.
 */
void* am_pal_global_init(void* arg);

/**
 * PAL de-initialization.
 *
 * Stop tickers and task producers first. Ensure all remaining tasks can
 * finish. Do not access PAL resources after deinitialization.
 */
void am_pal_global_deinit(void);

/**
 * Enter critical section.
 *
 * Not nestable.
 */
void am_crit_enter(void);

/**
 * Exit critical section.
 *
 * Not nestable.
 */
void am_crit_exit(void);

/**
 * Create mutex.
 *
 * @return unique mutex ID
 */
int am_mutex_create(void);

/**
 * Lock mutex.
 *
 * If the mutex is locked by another task,
 * the calling task waits until the mutex becomes available.
 *
 * A task is not permitted to lock a mutex it has already locked.
 *
 * May not be called from ISRs.
 *
 * @param mutex  the mutex ID returned by am_mutex_create()
 */
void am_mutex_lock(int mutex);

/**
 * Unlock mutex.
 *
 * The mutex must already be locked with am_mutex_lock()
 * by the calling task.
 *
 * The mutex cannot be claimed by another task until it has been
 * unlocked by the calling task.
 *
 * Mutexes may not be unlocked in ISRs.
 *
 * @param mutex  the mutex ID returned by am_mutex_create()
 */
void am_mutex_unlock(int mutex);

/**
 * Destroy mutex.
 *
 * The caller must ensure that the mutex is unlocked and has no users
 * or waiters, and that no new users can access it.
 *
 * @param mutex  the mutex ID returned by am_mutex_create()
 */
void am_mutex_destroy(int mutex);

/** Task configuration. */
struct am_task_cfg {
    /**
     * Human readable task name. Not copied.
     * Must remain valid after the call.
     */
    const char* name;
    /** Task priority [0, #AM_TASK_NUM_MAX[. */
    int prio;
    /** Task stack. */
    void* stack;
    /** Task stack size [bytes]. */
    int stack_size;
    /**
     * Task init function.
     * Called from the task context before @p entry_fn.
     * Can be NULL.
     */
    void (*init_fn)(void* arg);
    /** Task entry function. Must not be NULL. */
    void (*entry_fn)(void* arg);
    /** Task flags (bit combination of AM_TASK_FLAG_... constants) */
    unsigned flags;
    /**
     * Task entry function argument.
     * PAL does not use other than providing it as an argument
     * to task entry function.
     */
    void* arg;
};

/**
 * Initialize a task, then schedules it for execution.
 *
 * The new task may be scheduled for immediate execution.
 * The kernel scheduler may preempt the current task to allow
 * the new task to execute.
 *
 * @param cfg task configuration
 * @return unique task ID
 */
int am_task_start(struct am_task_cfg* cfg);

/**
 * Notify PAL task.
 *
 * A notification remains pending until consumed by am_task_wait().
 * Multiple pending notifications may coalesce into one notification.
 *
 * @param task_id  task ID returned by am_task_start() or #AM_TASK_ID_MAIN
 */
void am_task_notify(int task_id);

/**
 * Wait for and consume a pending task notification.
 *
 * Returns immediately if a notification is already pending.
 * Otherwise, blocks until a notification is received.
 * The calling task must be the task identified by @p task_id,
 * or use #AM_TASK_ID_NONE for the calling task.
 *
 * @param task_id  the task ID returned by am_task_start() or #AM_TASK_ID_MAIN
 */
void am_task_wait(int task_id);

/**
 * Return task own ID.
 *
 * @return task ID
 */
int am_task_get_own_id(void);

/**
 * Block until all tasks are ready to run.
 *
 * Prevents using tasks before they are ready to run.
 *
 * The main task opens the startup gate
 * after all tasks with #AM_TASK_FLAG_WAIT_INIT have reached it. Tasks
 * with that flag wait automatically before entering their entry functions.
 * Once opened, the gate remains open until PAL deinitialization.
 */
void am_task_init_wait(void);

/** Run all PAL tasks */
void am_task_run(void);

/**
 * Get current time in milliseconds.
 *
 * @return current time [ms]
 */
uint32_t am_time_get_ms(void);

/**
 * Get current time in ticks.
 *
 * @param timebase  timebase
 *
 * @return current time [tick]
 */
uint32_t am_time_get_ticks(int timebase);

/**
 * Convert ms to ticks for the given ticker identifier.
 *
 * @param timebase  timebase [0, INT_MAX[
 * @param ms      milliseconds to convert
 *
 * @return time [tick]
 */
uint32_t am_time_get_ticks_from_ms(int timebase, uint32_t ms);

/**
 * Convert ticks from the given ticker identifier to milliseconds.
 *
 * @param timebase  timebase
 * @param ticks     ticks to convert
 *
 * @return time [ms]
 */
uint32_t am_time_get_ms_from_ticks(int timebase, uint32_t ticks);

/**
 * Sleep for given number of ticks from the given ticker identifier.
 *
 * @param timebase  timebase
 * @param ticks   ticks to sleep
 */
void am_sleep_ticks(int timebase, uint32_t ticks);

/**
 * Sleep till the given number of ticks from the given ticker identifier.
 *
 * Deadlines interpreted as already passed return immediately.
 *
 * @param timebase  timebase
 * @param ticks   sleep till this ticks value
 */
void am_sleep_till_ticks(int timebase, uint32_t ticks);

/**
 * Sleep for given number of milliseconds.
 *
 * @param ms  milliseconds to sleep
 */
void am_sleep_ms(uint32_t ms);

/**
 * Sleep till the given number of milliseconds.
 *
 * @param ms  sleep till this milliseconds value
 */
void am_sleep_till_ms(uint32_t ms);

/**
 * printf-like logging.
 *
 * Thread safe.
 *
 * @param fmt  printf-like format string
 *
 * @return printf-like return value
 */
AM_PRINTF(1, 2) int am_printf(const char* fmt, ...);

/**
 * printf-like logging.
 *
 * Thread unsafe.
 *
 * @param fmt  printf-like format string
 *
 * @return printf-like return value
 */
AM_PRINTF(1, 2) int am_printf_unsafe(const char* fmt, ...);

/**
 * printf-like logging + flushing.
 *
 * Thread safe.
 *
 * @param fmt  printf-like format string
 *
 * @return printf-like return value
 */
AM_PRINTF(1, 2) int am_printff(const char* fmt, ...);

/**
 * vprintf-like logging.
 *
 * Thread safe.
 *
 * @param fmt   printf-like format string
 * @param args  va_list argument returned by standard va_start() call
 *
 * @return vprintf-like return value
 */
AM_PRINTF(1, 0) int am_vprintf(const char* fmt, va_list args);

/**
 * vprintf-like logging + flushing.
 *
 * Thread safe.
 *
 * @param fmt   printf-like format string
 * @param args  va_list argument returned by standard va_start() call
 *
 * @return vprintf-like return value
 */
AM_PRINTF(1, 0) int am_vprintff(const char* fmt, va_list args);

/** Flush am_printf() intermediate buffer. */
void am_pal_flush(void);

/**
 * Block current task with am_task_wait() call.
 *
 * Exists critical section before calling am_task_wait() and
 * reenters it after am_task_wait() returns.
 *
 * To be used as on_idle() callback for cooperative active objects library.
 */
void am_on_idle(void);

/** Return the number of CPU cores. */
int am_get_cpu_count(void);

/** Ticker configuration */
struct am_ticker_cfg {
    /** ticker name */
    const char* name;
    /** ticker timebase */
    int timebase;
    /**
     * tick callback
     * @param ctx  callback context
     */
    void (*tick_cb)(void* ctx);
    /** ticker context */
    void* ctx;
    /** ticker thread platform specific priority hint (optional) */
    int priority_hint;
};

/**
 * Initialize a tick object.
 * Does not necessarily start it yet.
 *
 * @param cfg     ticker configuration
 * @return ticker ID
 */
int am_ticker_create(const struct am_ticker_cfg* cfg);

/**
 * Start periodic ticking.
 *
 * @param ticker_id  ticker ID returned by am_ticker_create()
 */
void am_ticker_start(int ticker_id);

/**
 * Stop periodic ticking.
 *
 * May block until the ticker task and any in-progress callback have completed.
 * Do not call from the ticker itself.
 * Call after the startup gate has opened, and serialize ticker lifecycle
 * operations with PAL deinitialization.
 *
 * @param ticker_id  ticker ID returned by am_ticker_create()
 */
void am_ticker_stop(int ticker_id);

#ifdef __cplusplus
}
#endif

#endif /* AM_PAL_H_INCLUDED */
