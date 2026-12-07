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

enum { EVT_INIT = AM_EVT_USER, EVT_PENDING };

struct test_ctx {
    struct am_ao ao;
    const struct am_event* queue[1];
    struct am_event init_event;
    bool start_returned;
    bool initialized;
    bool deinitialized;
};

static void init(void* arg, const struct am_event* event) {
    struct test_ctx* ctx = arg;
#ifdef AM_TEST_PREEMPTIVE
    /* Force the initialization event to be consumed after start returns. */
    wait_flag(&ctx->start_returned);
#endif
    assert(event == &ctx->init_event);
    assert(event->id == EVT_INIT);
    assert(am_ao_get_own_prio() == AM_PRIO_MID);
    assert(am_ao_get_count() == 1);
    assert(am_ao_event_queue_is_empty(&ctx->ao));
    ctx->initialized = true;

    /* Termination from init must discard queued events, not dispatch them. */
    static const struct am_event pending = {.id = EVT_PENDING};
    am_ao_post_fifo(&ctx->ao, &pending);
    assert(event == &ctx->init_event);
    assert(event->ref_counter == 0);
    am_ao_stop(&ctx->ao);
}

static void deinit(void* arg) {
    struct test_ctx* ctx = arg;
    assert(ctx->initialized);
    assert(!ctx->deinitialized);
    assert(am_ao_get_own_prio() == AM_PRIO_MID);
    ctx->deinitialized = true;
}

/* Verify init-event lifetime, stop from init, and exactly one deinit. */
static void test_init_stop(void) {
    init_libraries();
    struct test_ctx ctx = {.init_event = {.id = EVT_INIT}};
    am_ao_init(&ctx.ao, init, unexpected_event, deinit, &ctx);
    am_ao_start(
        &ctx.ao,
        &(struct am_ao_cfg){
            .name = "init_stop",
            .prio = AM_PRIO_MID,
            .queue = ctx.queue,
            .queue_size = AM_COUNTOF(ctx.queue),
            .init_event = &ctx.init_event
        }
    );
    AM_ATOMIC_STORE_N(&ctx.start_returned, true);
    am_ao_run();
    /* Count reaches zero after the deinit callback. */
    assert(am_ao_get_count() == 0);
    assert(ctx.initialized);
    assert(ctx.deinitialized);
    deinit_libraries();
}

int main(void) {
    test_init_stop();
    return 0;
}
