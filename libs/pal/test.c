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

/* Platform abstraction layer (PAL) API unit tests */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include "common/compiler.h" /* AM_PRINTF used by pal.h. */
#include "pal/pal.h"

#ifdef NDEBUG
#error Tests require assert() to be enabled
#endif

/* Keep shared observations protected by a public PAL primitive. */
static void set_value(int* value, int n) {
    am_crit_enter();
    *value = n;
    am_crit_exit();
}

static int get_value(const int* value) {
    am_crit_enter();
    int n = *value;
    am_crit_exit();
    return n;
}

static void wait_value(const int* value, int expected) {
    uint32_t start = am_time_get_ms();
    while (get_value(value) != expected) {
        assert((uint32_t)(am_time_get_ms() - start) < 5000U);
        am_sleep_ms(1);
    }
}

static void begin(void) {
    am_pal_global_init(NULL);
    assert(am_task_get_own_id() == AM_TASK_ID_MAIN);
}

static int start_task(
    void (*init)(void*), void (*entry)(void*), void* arg, unsigned flags
) {
    int id = am_task_start(&(struct am_task_cfg){
        .name = "pal_test",
        .prio = AM_PRIO_MID,
        .init_fn = init,
        .entry_fn = entry,
        .arg = arg,
        .flags = flags
    });
    assert(id != AM_TASK_ID_NONE && id != AM_TASK_ID_MAIN);
    return id;
}

struct task_ctx {
    int init_id;
    int entry_id;
    int initialized;
    int entered;
    int* total_init;
    int expected_init;
};

static void init_task(void* arg) {
    struct task_ctx* ctx = arg;
    ctx->init_id = am_task_get_own_id();
    /* The init callback itself must have a valid task identity. */
    assert(ctx->init_id != AM_TASK_ID_NONE);
    assert(ctx->init_id != AM_TASK_ID_MAIN);
    am_crit_enter();
    ++*ctx->total_init;
    ctx->initialized = 1;
    am_crit_exit();
}

static void entry_task(void* arg) {
    struct task_ctx* ctx = arg;
    ctx->entry_id = am_task_get_own_id();
    assert(ctx->entry_id == ctx->init_id);
    assert(get_value(&ctx->initialized) == 1);
    assert(get_value(ctx->total_init) == ctx->expected_init);
    set_value(&ctx->entered, 1);
}

static void delayed_init(void* arg) {
    am_sleep_ms(30);
    init_task(arg);
}

static void test_startup_barrier(void) {
    begin();
    int total = 0;
    struct task_ctx a = {.total_init = &total, .expected_init = 2};
    struct task_ctx b = {.total_init = &total, .expected_init = 2};
    int id_a = start_task(init_task, entry_task, &a, AM_TASK_FLAG_WAIT_INIT);
    int id_b = start_task(delayed_init, entry_task, &b, AM_TASK_FLAG_WAIT_INIT);
    assert(id_a != id_b);
    wait_value(&a.initialized, 1);
    assert(get_value(&a.entered) == 0);
    assert(get_value(&b.entered) == 0);
    am_task_init_wait();
    assert(get_value(&total) == 2);
    am_task_run();
    wait_value(&a.entered, 1);
    wait_value(&b.entered, 1);
    am_pal_global_deinit();
    assert(a.entry_id == id_a && b.entry_id == id_b);
}

static void plain_task(void* arg) { set_value(arg, 1); }

/* Task descriptor capacity does not limit the logical priority range. */
static void test_priority_range(void) {
    begin();
    int low_done = 0;
    int high_done = 0;
    int low = am_task_start(&(struct am_task_cfg){
        .name = "low",
        .prio = AM_PRIO_MIN,
        .entry_fn = plain_task,
        .arg = &low_done
    });
    int high = am_task_start(&(struct am_task_cfg){
        .name = "high",
        .prio = AM_PRIO_MAX,
        .entry_fn = plain_task,
        .arg = &high_done
    });
    assert(low != AM_TASK_ID_NONE && low != AM_TASK_ID_MAIN);
    assert(high != AM_TASK_ID_NONE && high != AM_TASK_ID_MAIN);
    assert(low != high);
    am_pal_global_deinit();
    assert(low_done == 1 && high_done == 1);
}

static void test_without_barrier(void) {
    begin();
    int done = 0;
    start_task(NULL, plain_task, &done, 0);
    wait_value(&done, 1); /* No main-side startup barrier needed. */
    am_task_init_wait();
    am_pal_global_deinit();
}

static void test_start_after_barrier(void) {
    begin();
    am_task_init_wait();
    int done = 0;
    start_task(NULL, plain_task, &done, AM_TASK_FLAG_WAIT_INIT);
    wait_value(&done, 1);
    am_pal_global_deinit();
}

struct notify_ctx {
    int main_id;
    int stage;
};

static void notify_worker(void* arg) {
    struct notify_ctx* ctx = arg;
    int own = am_task_get_own_id();
    /* First notification is sent before the startup gate opens. */
    am_task_wait(own);
    set_value(&ctx->stage, 1);
    am_task_notify(ctx->main_id);
    am_task_wait(own);
    set_value(&ctx->stage, 2);
    am_task_notify(ctx->main_id);
}

static void test_notifications(void) {
    begin();
    struct notify_ctx ctx = {.main_id = am_task_get_own_id()};
    int id = start_task(NULL, notify_worker, &ctx, AM_TASK_FLAG_WAIT_INIT);
    am_task_notify(id);
    am_task_notify(id); /* Pending notifications coalesce in the POSIX PAL. */
    am_task_init_wait();
    am_task_wait(ctx.main_id);
    assert(get_value(&ctx.stage) == 1);
    /* No further notification yet: a second wait must not complete. */
    am_sleep_ms(20);
    assert(get_value(&ctx.stage) == 1);
    am_task_notify(id);
    am_task_wait(ctx.main_id);
    assert(get_value(&ctx.stage) == 2);
    am_pal_global_deinit();
}

static void init_wait_worker(void* arg) {
    struct notify_ctx* ctx = arg;
    set_value(&ctx->stage, 1);
    am_task_wait(am_task_get_own_id());
    set_value(&ctx->stage, 2);
}

static void init_wait_entry(void* arg) {
    struct notify_ctx* ctx = arg;
    assert(get_value(&ctx->stage) == 2);
    set_value(&ctx->stage, 3);
}

static void test_notify_during_init(void) {
    begin();
    struct notify_ctx ctx = {0};
    int id = start_task(
        init_wait_worker, init_wait_entry, &ctx, AM_TASK_FLAG_WAIT_INIT
    );
    wait_value(&ctx.stage, 1);
    am_task_notify(id);
    am_task_init_wait();
    wait_value(&ctx.stage, 3);
    am_pal_global_deinit();
}

static void test_deinit_before_barrier(void) {
    begin();
    int done = 0;
    start_task(NULL, plain_task, &done, AM_TASK_FLAG_WAIT_INIT);
    am_pal_global_deinit();
    assert(done == 1);
}

static void test_self_notify(void) {
    begin();
    int own = am_task_get_own_id();
    am_task_notify(own);
    am_task_wait(own);
    am_pal_global_deinit();
}

/* Ping-pong uses only public task notification primitives. */
struct ping_ctx {
    int main_id;
    int rounds;
    int completed;
};
static void ping_worker(void* arg) {
    struct ping_ctx* ctx = arg;
    int own = am_task_get_own_id();
    for (int i = 0; i < ctx->rounds; ++i) {
        am_task_wait(own);
        set_value(&ctx->completed, i + 1);
        am_task_notify(ctx->main_id);
    }
}

static void test_ping_pong(void) {
    begin();
    struct ping_ctx ctx = {.main_id = am_task_get_own_id(), .rounds = 1000};
    int id = start_task(NULL, ping_worker, &ctx, AM_TASK_FLAG_WAIT_INIT);
    am_task_init_wait();
    for (int i = 0; i < ctx.rounds; ++i) {
        am_task_notify(id);
        am_task_wait(ctx.main_id);
        assert(get_value(&ctx.completed) == i + 1);
    }
    am_pal_global_deinit();
}

/* Multiple tasks wait independently while sharing the notification lock. */
static void test_parallel_notifications(void) {
    begin();
    enum { WORKERS = 4, ROUNDS = 2000 };
    struct ping_ctx contexts[WORKERS] = {0};
    int ids[WORKERS] = {0};
    int main_id = am_task_get_own_id();
    for (int i = 0; i < WORKERS; ++i) {
        contexts[i].main_id = main_id;
        contexts[i].rounds = ROUNDS;
        ids[i] =
            start_task(NULL, ping_worker, &contexts[i], AM_TASK_FLAG_WAIT_INIT);
    }
    am_task_init_wait();
    for (int round = 1; round <= ROUNDS; ++round) {
        for (int i = 0; i < WORKERS; ++i) {
            am_task_notify(ids[i]);
        }
        /* Notifications may coalesce. Check each worker's progress. */
        for (int i = 0; i < WORKERS; ++i) {
            while (get_value(&contexts[i].completed) != round) {
                am_task_wait(main_id);
            }
        }
    }
    am_pal_global_deinit();
}

struct count_ctx {
    int mutex;
    int count;
    int iterations;
};

static void count_worker(void* arg) {
    struct count_ctx* ctx = arg;
    for (int i = 0; i < ctx->iterations; ++i) {
        if (ctx->mutex) {
            am_mutex_lock(ctx->mutex);
        } else {
            am_crit_enter();
        }

        int n = ctx->count;
        if (ctx->mutex && i % 100 == 0) {
            am_sleep_ms(1);
        }
        ctx->count = n + 1;

        if (ctx->mutex) {
            am_mutex_unlock(ctx->mutex);
        } else {
            am_crit_exit();
        }
    }
}

static void test_mutual_exclusion(bool application_mutex) {
    begin();
    struct count_ctx ctx = {.iterations = 1000};
    if (application_mutex) {
        ctx.mutex = am_mutex_create();
        assert(ctx.mutex > 0);
    }
    for (int i = 0; i < 3; ++i) {
        start_task(NULL, count_worker, &ctx, AM_TASK_FLAG_WAIT_INIT);
    }
    am_task_init_wait();
    count_worker(&ctx);
    /* A locked snapshot can be taken while other tasks are executing. */
    for (;;) {
        if (application_mutex) {
            am_mutex_lock(ctx.mutex);
        } else {
            am_crit_enter();
        }

        int n = ctx.count;

        if (application_mutex) {
            am_mutex_unlock(ctx.mutex);
        } else {
            am_crit_exit();
        }

        if (n == 4 * ctx.iterations) {
            break;
        }
        assert(n < 4 * ctx.iterations);
        am_sleep_ms(1);
    }
    am_pal_global_deinit();
    assert(ctx.count == 4 * ctx.iterations);
}

static void test_mutex_lifecycle(void) {
    begin();
    for (int i = 0; i < 20; ++i) {
        int a = am_mutex_create();
        int b = am_mutex_create();
        assert(a > 0 && b > 0 && a != b);
        am_mutex_lock(a);
        am_mutex_lock(b);
        am_mutex_unlock(b);
        am_mutex_unlock(a);
        am_mutex_destroy(a); /* Destroy while the other mutex remains valid.
                              */
        am_mutex_lock(b);
        am_mutex_unlock(b);
        am_mutex_destroy(b);
    }
    am_pal_global_deinit();
}

struct mutex_create_ctx {
    int id;
};

/* Hold the allocated mutex until both workers have created theirs. */
static void mutex_create_worker(void* arg) {
    struct mutex_create_ctx* ctx = arg;
    int id = am_mutex_create();
    assert(id > 0);
    set_value(&ctx->id, id);
    am_task_wait(am_task_get_own_id());
    am_mutex_lock(id);
    am_mutex_unlock(id);
    am_mutex_destroy(id);
}

/* Concurrent allocations must select distinct mutex descriptors. */
static void test_concurrent_mutex_create(void) {
    begin();
    struct mutex_create_ctx a = {0};
    struct mutex_create_ctx b = {0};
    int ta = start_task(NULL, mutex_create_worker, &a, AM_TASK_FLAG_WAIT_INIT);
    int tb = start_task(NULL, mutex_create_worker, &b, AM_TASK_FLAG_WAIT_INIT);
    am_task_init_wait();

    uint32_t start = am_time_get_ms();
    while (get_value(&a.id) == 0 || get_value(&b.id) == 0) {
        assert((uint32_t)(am_time_get_ms() - start) < 5000U);
        am_sleep_ms(1);
    }
    assert(get_value(&a.id) != get_value(&b.id));
    am_task_notify(ta);
    am_task_notify(tb);
    am_pal_global_deinit();
}

static void idle_worker(void* arg) {
    struct notify_ctx* ctx = arg;
    am_task_wait(am_task_get_own_id());
    am_crit_enter();
    ctx->stage = 1;
    am_crit_exit();
    am_task_notify(ctx->main_id);
}

static void test_idle(void) {
    begin();
    struct notify_ctx ctx = {.main_id = am_task_get_own_id()};
    int id = start_task(NULL, idle_worker, &ctx, 0);
    am_crit_enter();
    am_task_notify(id);
    am_on_idle(); /* Must drop the critical section and reacquire it. */
    assert(ctx.stage == 1);
    am_crit_exit();
    am_pal_global_deinit();
}

static void test_task_capacity(void) {
    /* Joinable workers must remain distinct even if they return early. */
    for (int round = 0; round < 3; ++round) {
        begin();
        int ids[AM_TASK_NUM_MAX];
        int done[AM_TASK_NUM_MAX] = {0};
        for (int i = 0; i < AM_TASK_NUM_MAX; ++i) {
            ids[i] = start_task(NULL, plain_task, &done[i], 0);
            for (int j = 0; j < i; ++j) {
                assert(ids[i] != ids[j]);
            }
        }
        am_pal_global_deinit();
        for (int i = 0; i < AM_TASK_NUM_MAX; ++i) {
            assert(done[i] == 1);
        }
    }
}

static void test_detached_tasks(void) {
    for (int round = 0; round < 10; ++round) {
        begin();
        int done[8] = {0};
        for (int i = 0; i < 8; ++i) {
            start_task(
                NULL,
                plain_task,
                &done[i],
                AM_TASK_FLAG_DETACH | AM_TASK_FLAG_WAIT_INIT
            );
        }
        am_task_init_wait();
        for (int i = 0; i < 8; ++i) {
            wait_value(&done[i], 1);
        }
        am_pal_global_deinit();
    }
}

static void test_time(void) {
    begin();
    assert(am_get_cpu_count() >= 1);
    const uint32_t values[] = {0U, 1U, 17U, 1000U, UINT32_MAX};
    for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        uint32_t n = values[i];
        assert(am_time_get_ticks_from_ms(AM_TIMEBASE_MS, n) == n);
        assert(am_time_get_ms_from_ticks(AM_TIMEBASE_MS, n) == n);
    }
    assert(am_time_get_ticks_from_ms(AM_TIMEBASE_DEFAULT, 0) == 0);
    assert(am_time_get_ms_from_ticks(AM_TIMEBASE_DEFAULT, 0) == 0);
    uint32_t t = am_time_get_ms();
    am_sleep_ms(0);
    am_sleep_ticks(AM_TIMEBASE_MS, 0);
    am_sleep_ms(20);
    assert((uint32_t)(am_time_get_ms() - t) >= 19);
    t = am_time_get_ticks(AM_TIMEBASE_MS);
    am_sleep_ticks(AM_TIMEBASE_MS, 20);
    assert((uint32_t)(am_time_get_ticks(AM_TIMEBASE_MS) - t) >= 19);
    t = am_time_get_ms();
    am_sleep_till_ms(t + 25);
    assert((uint32_t)(am_time_get_ms() - t) >= 24);
    t = am_time_get_ticks(AM_TIMEBASE_MS);
    am_sleep_till_ticks(AM_TIMEBASE_MS, t + 25);
    assert((uint32_t)(am_time_get_ticks(AM_TIMEBASE_MS) - t) >= 24);
    am_pal_global_deinit();
}

static AM_PRINTF(2, 3) int print_va(bool flush, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int rc = flush ? am_vprintff(fmt, ap) : am_vprintf(fmt, ap);
    va_end(ap);
    return rc;
}

static void test_logging(void) {
    begin();
    assert(am_printf("%s %d\n", "pal", 7) == 6);
    assert(am_printff("%s\n", "pal") == 4);
    assert(print_va(false, "%s\n", "pal") == 4);
    assert(print_va(true, "%s\n", "pal") == 4);
    am_crit_enter();
    assert(am_printf_unsafe("%s\n", "pal") == 4);
    am_crit_exit();
    am_pal_flush();
    am_pal_global_deinit();
}

struct tick_ctx {
    unsigned count;
};
static void tick(void* arg) {
    struct tick_ctx* ctx = arg;
    am_crit_enter();
    ++ctx->count;
    am_crit_exit();
}
static unsigned count(const struct tick_ctx* ctx) {
    am_crit_enter();
    unsigned n = ctx->count;
    am_crit_exit();
    return n;
}
static void wait_ticks(const struct tick_ctx* ctx, unsigned target) {
    uint32_t start = am_time_get_ms();
    while (count(ctx) < target) {
        assert((uint32_t)(am_time_get_ms() - start) < 5000U);
        am_sleep_ms(1);
    }
}

static void test_ticker(void) {
    am_pal_global_init(NULL);
    struct tick_ctx ctx = {0};
    int ticker = am_ticker_create(&(struct am_ticker_cfg){
        .name = "pal_tick_test",
        .timebase = AM_TIMEBASE_MS,
        .tick_cb = tick,
        .ctx = &ctx,
        .priority_hint = AM_PRIO_MIN
    });
    assert(ticker > 0);
    am_ticker_start(ticker);
    am_task_init_wait();
    for (int round = 0; round < 20; ++round) {
        unsigned before = count(&ctx);
        if (round != 0) {
            am_ticker_start(ticker);
        }
        wait_ticks(&ctx, before + 5);
        am_ticker_stop(ticker);
        unsigned stopped = count(&ctx);
        assert(stopped >= before + 5);
        am_sleep_ms(10);
        assert(count(&ctx) == stopped);
    }
    am_pal_global_deinit();
}

static void test_deadline(void) {
    am_pal_global_init(NULL);
    {
        uint32_t now = am_time_get_ticks(AM_TIMEBASE_MS);
        am_sleep_till_ticks(AM_TIMEBASE_MS, now - 1U);
    }
    {
        uint32_t now = am_time_get_ms();
        am_sleep_till_ms(now - 1U);
    }
    am_pal_global_deinit();
}

#define RUN(fn)         \
    do {                \
        puts(#fn);      \
        fflush(stdout); \
        fn();           \
    } while (0)

int main(void) {
    RUN(test_startup_barrier);
    RUN(test_without_barrier);
    RUN(test_priority_range);
    RUN(test_start_after_barrier);
    RUN(test_notifications);
    RUN(test_notify_during_init);
    RUN(test_self_notify);
    RUN(test_deinit_before_barrier);
    RUN(test_ping_pong);
    RUN(test_parallel_notifications);
    RUN(test_mutex_lifecycle);
    RUN(test_concurrent_mutex_create);
    test_mutual_exclusion(true);
    test_mutual_exclusion(false);
    RUN(test_idle);
    RUN(test_task_capacity);
    RUN(test_detached_tasks);
    RUN(test_time);
    RUN(test_logging);
    RUN(test_ticker);
    RUN(test_deadline);

    return 0;
}
