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
#include "regression.h"

enum { EVT_TIMEOUT = AM_EVT_USER, EVT_STOP };

struct test_ctx {
    struct am_ao ao;
    const struct am_event* queue[2];
    struct am_timer timer;
    struct am_timer_event_x timeout;
    bool deinit_entered;
    bool tick_ready;
    bool driver_done;
    bool yield_before_tick;
};

static void handle(void* arg, const struct am_event* event) {
    struct test_ctx* ctx = arg;
    /* The stop event is queued before the driver can expire the timer. */
    assert(event->id == EVT_STOP);
    am_ao_stop(&ctx->ao);
}

static void deinit(void* arg) {
    struct test_ctx* ctx = arg;
    AM_ATOMIC_STORE_N(&ctx->deinit_entered, true);
    wait_flag(&ctx->tick_ready);
    /* Compete with expiration of the armed periodic timer. */
    bool armed = am_timer_disarm(&ctx->timer, &ctx->timeout.event);
    assert(armed);
}

static void drive(void* arg) {
    struct test_ctx* ctx = arg;
    static const struct am_event stop = {.id = EVT_STOP};
    am_ao_post_fifo(&ctx->ao, &stop);
    wait_flag(&ctx->deinit_entered);
    AM_ATOMIC_STORE_N(&ctx->tick_ready, true);
    if (ctx->yield_before_tick) {
        am_sleep_ms(1);
    }
    am_ao_timer_tick(&ctx->timer);
    wait_count(0);
    /* The recipient is now unregistered. No cancelled delivery is allowed. */
    am_ao_timer_tick(&ctx->timer);
    AM_ATOMIC_STORE_N(&ctx->driver_done, true);
}

/* Race private expiration with synchronous disarm in the AO deinit handler.
 * Either lock acquisition order is legal. No event handler may run after
 * stop, and ticking after the AO has unregistered must remain valid. */
static void test_timer_race(bool yield_before_tick) {
    init_libraries();
    struct test_ctx ctx = {.yield_before_tick = yield_before_tick};
    am_timer_init(
        &ctx.timer,
        &(struct am_timer_cfg){
            .crit_enter = am_crit_enter, .crit_exit = am_crit_exit
        }
    );
    ctx.timeout = am_timer_event_create_x(EVT_TIMEOUT, &ctx.ao);
    am_ao_init(&ctx.ao, NULL, handle, deinit, &ctx);
    am_ao_start(
        &ctx.ao,
        &(struct am_ao_cfg){
            .name = "timer_race",
            .prio = am_ao_prio_make(AM_PRIO_MID),
            .queue = ctx.queue,
            .queue_size = AM_COUNTOF(ctx.queue)
        }
    );
    am_timer_arm(&ctx.timer, &ctx.timeout.event, 1, 1);
    am_task_start(&(struct am_task_cfg){
        .name = "tick_driver",
        .prio = AM_PRIO_MID,
        .entry_fn = drive,
        .arg = &ctx,
        .flags = AM_TASK_FLAG_WAIT_INIT
    });
    am_ao_run();
    wait_flag(&ctx.driver_done);
    am_crit_enter();
    assert(am_timer_is_empty_unsafe(&ctx.timer));
    am_crit_exit();
    deinit_libraries();
}

int main(void) {
    /* Repeat to exercise different scheduling interleavings. */
    for (int i = 0; i < 16; ++i) {
        test_timer_race((i % 2) != 0);
    }
    return 0;
}
