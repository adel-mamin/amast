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

#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "common/macros.h"
#include "ao/ao.h"
#include "pal/pal.h"

#ifdef NDEBUG
#error Tests require assert() to be enabled
#endif

#if AM_AO_NUM_MAX < 2 || AM_AO_NUM_MAX > 3 || \
    AM_EVT_HANDLERS_NUM_MAX != AM_AO_NUM_MAX
#error This test requires two or three AO registry and event handler slots
#endif

enum { EVT_WORK = AM_EVT_USER, EVT_STOP, EVT_PUB_MAX };

struct test_ao {
    struct am_ao ao;
    const struct am_event* queue[2];
    int prio;
    int handled;
};

static int order[2];
static int norder;
static bool expect_duplicate;
static bool expect_exhaustion;

/* Negative tests accept an assertion only from the expected implementation. */
AM_NORETURN void am_assert_failure(const char* file, int line) {
    (void)line;
    size_t len = strlen(file);
    if (expect_duplicate && len >= 6 && strcmp(file + len - 6, "port.c") == 0) {
        _Exit(EXIT_SUCCESS);
    }
    if (expect_exhaustion && len >= 4 && strcmp(file + len - 4, "ao.c") == 0) {
        _Exit(EXIT_SUCCESS);
    }
    abort();
}

static void init(void* arg, const struct am_event* event) {
    (void)event;
    struct test_ao* me = arg;
    assert(am_ao_get_own_prio() == me->prio);
    am_ao_subscribe(&me->ao, EVT_WORK);
}

static void handle(void* arg, const struct am_event* event) {
    struct test_ao* me = arg;
    assert(am_ao_get_own_prio() == me->prio);
    if (event->id == EVT_STOP) {
        am_ao_stop(&me->ao);
        return;
    }
    assert(event->id == EVT_WORK);
    assert(norder < AM_COUNTOF(order));
    order[norder++] = me->prio;
    ++me->handled;
}

static void start(struct test_ao* me, int prio) {
    me->prio = prio;
    me->handled = 0;
    am_ao_init(&me->ao, init, handle, NULL, me);
    am_ao_start(
        &me->ao,
        &(
            struct am_ao_cfg
        ){.prio = prio, .queue = me->queue, .queue_size = AM_COUNTOF(me->queue)}
    );
}

/* With few registry slots, sparse priorities must still work. Check
 * scheduling, exclusion and priority reuse with a fresh ID. */
static void test_priority(bool duplicate, bool exhausted) {
    am_pal_global_init(NULL);
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter,
        .crit_exit = am_crit_exit,
        .async = {
            .subscriptions = subscriptions,
            .subscription_count = AM_COUNTOF(subscriptions)
        }
    });

    static const struct am_event work = {.id = EVT_WORK};
    static const struct am_event stop = {.id = EVT_STOP};
    struct test_ao high = {0};
    struct test_ao low = {0};
    struct test_ao replacement = {0};
    start(&high, AM_PRIO_MAX);
    expect_duplicate = duplicate;
    start(&low, duplicate ? AM_PRIO_MAX : AM_PRIO_MIN);
    if (duplicate) {
        /* If the scheduler accepted the duplicate, the test failed. */
        exit(EXIT_FAILURE);
    }
    assert(am_ao_get_count() == 2);

    bool dispatched = am_ao_step(); /* Open the startup gate. */
    assert(!dispatched);
    am_ao_publish(&work);
    dispatched = am_ao_step();
    assert(dispatched && high.handled == 1 && low.handled == 0);
    dispatched = am_ao_step();
    assert(dispatched && low.handled == 1);
    assert(norder == 2 && order[0] == AM_PRIO_MAX && order[1] == AM_PRIO_MIN);

    norder = 0;
    am_ao_publish_exclude(&work, &low.ao);
    dispatched = am_ao_step();
    assert(dispatched && high.handled == 2 && low.handled == 1);
    assert(norder == 1 && order[0] == AM_PRIO_MAX);

    am_ao_post_fifo(&high.ao, &stop);
    dispatched = am_ao_step();
    assert(dispatched && am_ao_get_count() == 1);

    /* Low still occupies its slot. The retired slot cannot be reused. */
    if (exhausted) {
        expect_exhaustion = true;
        start(&replacement, AM_PRIO_MAX);
        exit(EXIT_FAILURE);
    }
#if AM_AO_NUM_MAX > 2
    start(&replacement, AM_PRIO_MAX);
    assert(replacement.ao.index == 2);
    assert(am_ao_get_count() == 2);
    norder = 0;
    am_ao_publish_exclude(&work, &low.ao);
    dispatched = am_ao_step();
    assert(dispatched && replacement.handled == 1 && low.handled == 1);
    assert(norder == 1 && order[0] == AM_PRIO_MAX);
    dispatched = am_ao_step();
    assert(!dispatched);

    am_ao_post_fifo(&replacement.ao, &stop);
#endif
    am_ao_post_fifo(&low.ao, &stop);
    am_ao_run();
    assert(am_ao_get_count() == 0);
    am_ao_global_deinit();
    am_pal_global_deinit();
}

int main(int argc, char** argv) {
    bool duplicate = argc == 2 && strcmp(argv[1], "--duplicate") == 0;
    bool exhausted = argc == 2 && strcmp(argv[1], "--exhausted") == 0;
    assert(argc == 1 || duplicate || exhausted);
    test_priority(duplicate, exhausted);
    return 0;
}
