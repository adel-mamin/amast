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
#include "event/event_pool.h"

enum { EVT_SHARED = AM_EVT_USER, EVT_PUB_MAX };

struct test_ctx;
struct subscriber {
    struct am_ao ao;
    const struct am_event* queue[1];
    struct test_ctx* ctx;
    bool reader;
};

struct test_ctx {
    struct am_event_alloc alloc;
    struct subscriber reader;
    struct subscriber peer;
    bool reader_entered;
    bool peer_entered;
    bool publisher_done;
    const struct am_event* published;
};

static char pool[1][16] AM_ALIGNED(AM_ALIGN_MAX);

static void init(void* arg, const struct am_event* event) {
    (void)event;
    struct subscriber* me = arg;
    am_ao_subscribe(&me->ao, EVT_SHARED);
}

static void handle(void* arg, const struct am_event* event) {
    struct subscriber* me = arg;
    struct test_ctx* ctx = me->ctx;
    assert(event == ctx->published);
    assert(event->id == EVT_SHARED);
    assert(!am_event_is_static(event));
    if (me->reader) {
        AM_ATOMIC_STORE_N(&ctx->reader_entered, true);
        wait_flag(&ctx->peer_entered);
        /* Force actual ID reads without locking while the peer releases its
         * reference. Volatile is only to prevent load hoisting, not a lock. */
        const volatile struct am_event* observed = event;
        uint32_t start = am_time_get_ms();
        do {
            for (int i = 0; i < 1000; ++i) {
                assert(observed->id == EVT_SHARED);
            }
            assert((uint32_t)(am_time_get_ms() - start) < 5000U);
            am_sleep_ms(1);
        } while (am_ao_get_count() != 1);
    } else {
        wait_flag(&ctx->reader_entered);
        AM_ATOMIC_STORE_N(&ctx->peer_entered, true);
        /* Return so queue dispatch releases this reference. */
    }
    am_ao_stop(&me->ao);
}

static void start(
    struct subscriber* me, struct test_ctx* ctx, int prio, bool reader
) {
    me->ctx = ctx;
    me->reader = reader;
    am_ao_init(&me->ao, init, handle, NULL, me);
    am_ao_start(
        &me->ao,
        &(struct am_ao_cfg){
            .name = "shared",
            .prio = am_ao_prio_make(prio),
            .queue = me->queue,
            .queue_size = AM_COUNTOF(me->queue)
        }
    );
}

static void publish(void* arg) {
    struct test_ctx* ctx = arg;
    const struct am_event* event =
        am_event_allocate(&ctx->alloc, EVT_SHARED, sizeof(struct am_event));
    ctx->published = event;
    am_ao_publish(event);
    AM_ATOMIC_STORE_N(&ctx->publisher_done, true);
}

/* Two preemptive AOs handle one dynamic event concurrently. The reader's
 * reference keeps the event alive after the other subscriber returns. */
static void test_publish_shared(void) {
    am_pal_global_init(NULL);
    struct test_ctx ctx = {0};
    am_event_alloc_init(&ctx.alloc);
    am_event_alloc_add_pool(
        &ctx.alloc, pool, sizeof(pool), sizeof(pool[0]), AM_ALIGN_MAX
    );
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter,
        .crit_exit = am_crit_exit,
        .async = {
            .alloc = &ctx.alloc,
            .subscriptions = subscriptions,
            .subscription_count = AM_COUNTOF(subscriptions)
        }
    });
    int nfree = am_event_alloc_get_nfree(&ctx.alloc, 0);
    assert(nfree > 0);
    start(&ctx.peer, &ctx, AM_PRIO_LOW, false);
    start(&ctx.reader, &ctx, AM_PRIO_HIGH, true);
    am_task_start(&(struct am_task_cfg){
        .name = "publisher",
        .prio = AM_PRIO_MID,
        .entry_fn = publish,
        .arg = &ctx,
        .flags = AM_TASK_FLAG_WAIT_INIT
    });
    am_ao_run();
    wait_flag(&ctx.publisher_done);
    assert(am_ao_get_count() == 0);
    assert(am_event_alloc_get_nfree(&ctx.alloc, 0) == nfree);
    deinit_libraries();
}

int main(void) {
    test_publish_shared();
    return 0;
}
