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
#include <string.h>
#include "event/event_pool.h"

enum { EVT_FIRST = AM_EVT_USER, EVT_SECOND, EVT_STOP };

struct test_ctx {
    struct am_ao ao;
    const struct am_event* queue[3];
    bool ready;
    int handled;
};

static char pool[1][16] AM_ALIGNED(AM_ALIGN_MAX);
static const struct am_event second = {.id = EVT_SECOND};
static const struct am_event stop = {.id = EVT_STOP};
static const struct am_event* expected[3];
static int logged;

static void init(void* arg, const struct am_event* event) {
    (void)event;
    struct test_ctx* ctx = arg;
    AM_ATOMIC_STORE_N(&ctx->ready, true);
}

static void handle(void* arg, const struct am_event* event) {
    struct test_ctx* ctx = arg;
    static const uint16_t ids[] = {EVT_FIRST, EVT_SECOND, EVT_STOP};
    assert(ctx->handled < AM_COUNTOF(ids));
    assert(event->id == ids[ctx->handled]);
    ctx->handled++;
    if (event->id == EVT_STOP) {
        am_ao_stop(&ctx->ao);
    }
}

static void log_event(
    const char* name, int index, int len, int cap, const struct am_event* event
) {
    assert(strcmp(name, "crash_dump") == 0);
    assert(index == logged);
    assert(len == 3);
    assert(cap == 3);
    assert(index < AM_COUNTOF(expected));
    assert(event == expected[index]);
    ++logged;
}

/* Dump a full, wrapped queue while locked. Dumping must not consume events
 * or release the dynamically allocated event. Both scheduler modes still
 * have their startup gate closed, so no event can be dispatched yet. */
static void test_crash_dump(void) {
    am_pal_global_init(NULL);
    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);
    am_event_alloc_add_pool(
        &alloc, pool, sizeof(pool), sizeof(pool[0]), AM_ALIGN_MAX
    );
    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter,
        .crit_exit = am_crit_exit,
        .async = {.alloc = &alloc}
    });
    struct test_ctx ctx = {0};
    am_ao_init(&ctx.ao, init, handle, NULL, &ctx);
    am_ao_start(
        &ctx.ao,
        &(struct am_ao_cfg){
            .name = "crash_dump",
            .prio = am_ao_prio_make(AM_PRIO_MID),
            .queue = ctx.queue,
            .queue_size = AM_COUNTOF(ctx.queue)
        }
    );
    wait_flag(&ctx.ready);
    int nfree = am_event_alloc_get_nfree(&alloc, 0);
    assert(nfree > 0);
    const struct am_event* first =
        am_event_allocate(&alloc, EVT_FIRST, sizeof(struct am_event));
    expected[0] = first;
    expected[1] = &second;
    expected[2] = &stop;
    am_ao_post_fifo(&ctx.ao, &second);
    am_ao_post_fifo(&ctx.ao, &stop);
    am_ao_post_lifo(&ctx.ao, first);

    am_crit_enter();
    logged = 0;
    am_ao_crash_dump_event_queues_unsafe(1, log_event);
    assert(logged == 1);
    logged = 0;
    am_ao_crash_dump_event_queues_unsafe(-1, log_event);
    assert(logged == 3);
    am_crit_exit();

    assert(am_event_alloc_get_nfree(&alloc, 0) == nfree - 1);
    am_ao_run();
    assert(am_ao_get_count() == 0);
    assert(ctx.handled == 3);
    assert(am_event_alloc_get_nfree(&alloc, 0) == nfree);
    deinit_libraries();
}

int main(void) {
    test_crash_dump();
    return 0;
}
