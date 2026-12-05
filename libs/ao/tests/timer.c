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
/* AO timer integration tests using the public APIs. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "common/compiler.h"
#include "common/macros.h"
#include "ao/ao.h"
#include "pal/pal.h"
#include "timer/timer.h"

#ifdef NDEBUG
#error Tests require assert() to be enabled
#endif

enum { EVT_PUB = AM_EVT_USER, EVT_NO_SUB, EVT_PUB_MAX, EVT_PRIVATE, EVT_STOP };

struct test_ao {
    struct am_ao ao;
    struct am_timer* timer;
    struct am_timer_event_x timeout;
    const struct am_event* queue[8];
    int prio;
    int private_count;
    int published_count;
    int expected_count;
};

struct test_ctx {
    struct am_timer timer;
    struct test_ao a;
    struct test_ao b;
    struct am_timer_event_x published;
    struct am_timer_event_x no_subscriber;
};

static void init(void* ctx, const struct am_event* event) {
    (void)event;
    struct test_ao* me = ctx;
    assert(am_ao_get_own_prio() == me->prio);
    am_ao_subscribe(&me->ao, EVT_PUB);
}

static void handle(void* ctx, const struct am_event* event) {
    struct test_ao* me = ctx;
    assert(am_ao_get_own_prio() == me->prio);

    switch (event->id) {
    case EVT_PRIVATE:
        /* Both AOs use the same private event ID, but different events. */
        assert(event == &me->timeout.event.event);
        ++me->private_count;
        break;
    case EVT_PUB:
        ++me->published_count;
        break;
    case EVT_STOP:
        assert(me->private_count == me->expected_count);
        assert(me->published_count == me->expected_count);
        am_ao_stop(&me->ao);
        break;
    default:
        assert(0);
    }
}

static void deinit(void* ctx) {
    struct test_ao* me = ctx;
    assert(am_ao_get_own_prio() == me->prio);
    /* A one-shot is already unarmed; a periodic timer is still armed. */
    bool armed = am_timer_disarm(me->timer, &me->timeout.event);
    assert(armed == (me->expected_count == 2));
}

static void start(
    struct test_ao* me, struct am_timer* timer, int prio, int expected_count
) {
    me->timer = timer;
    me->prio = prio;
    me->expected_count = expected_count;
    me->timeout = am_timer_event_create_x(EVT_PRIVATE, &me->ao);
    am_ao_init(&me->ao, init, handle, deinit, me);
    am_ao_start(
        &me->ao,
        &(struct am_ao_cfg){
            .name = "timer_test",
            .prio = am_ao_prio_make(prio),
            .queue = me->queue,
            .queue_size = AM_COUNTOF(me->queue)
        }
    );
}

/* Drive ticks explicitly after all AOs have registered their handlers. */
static void drive(void* arg) {
    struct test_ctx* ctx = arg;
    static const struct am_event stop = {.id = EVT_STOP};
    am_ao_timer_tick(&ctx->timer);
    am_ao_post_fifo(&ctx->a.ao, &stop);

    /* A must have unregistered before the next tick. */
    uint32_t start_ms = am_time_get_ms();
    while (am_ao_get_count() != 1) {
        assert((uint32_t)(am_time_get_ms() - start_ms) < 5000U);
        am_sleep_ms(1);
    }
    am_ao_timer_tick(&ctx->timer);
    am_ao_post_fifo(&ctx->b.ao, &stop);
}

/* Mixed private and published timers; stop one subscriber while ticking. */
static void test_timer_delivery(void) {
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

    struct test_ctx ctx = {0};
    am_timer_init(
        &ctx.timer,
        &(struct am_timer_cfg){
            .crit_enter = am_crit_enter, .crit_exit = am_crit_exit
        }
    );
    start(&ctx.a, &ctx.timer, AM_PRIO_LOW, 1);
    start(&ctx.b, &ctx.timer, AM_PRIO_HIGH, 2);
    ctx.published = am_timer_event_create_x(EVT_PUB, NULL);
    ctx.no_subscriber = am_timer_event_create_x(EVT_NO_SUB, NULL);
    am_timer_arm_once(&ctx.timer, &ctx.a.timeout.event, 1);
    am_timer_arm(&ctx.timer, &ctx.b.timeout.event, 1, 1);
    am_timer_arm(&ctx.timer, &ctx.published.event, 1, 1);
    am_timer_arm_once(&ctx.timer, &ctx.no_subscriber.event, 1);

    am_task_start(&(struct am_task_cfg){
        .name = "timer_driver",
        .prio = AM_PRIO_MID,
        .entry_fn = drive,
        .arg = &ctx,
        .flags = AM_TASK_FLAG_WAIT_INIT
    });
    am_ao_run();
    assert(am_ao_get_count() == 0);

    /* No private delivery after cleanup; publishing with no subscribers
     * remains valid. The driver has finished its final timer tick. */
    am_ao_timer_tick(&ctx.timer);
    assert(am_timer_disarm(&ctx.timer, &ctx.published.event));
    am_crit_enter();
    assert(am_timer_is_empty_unsafe(&ctx.timer));
    am_crit_exit();
    am_ao_global_deinit();
    am_pal_global_deinit();
}

int main(void) {
    test_timer_delivery();
    return 0;
}
