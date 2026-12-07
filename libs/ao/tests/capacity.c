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
#include <stdbool.h>

#include "common/macros.h"
#include "common/prio.h"
#include "event/event_common.h"
#include "ao/ao.h"
#include "pal/pal.h"

#ifdef NDEBUG
#error Tests require assert() to be enabled
#endif

#if AM_AO_NUM_MAX <= AM_TASK_NUM_MAX
#error This test requires more AO slots than PAL task slots
#endif

struct test_ao {
    struct am_ao ao;
    const struct am_event* queue[1];
    bool handled;
};

static void handle(void* ctx, const struct am_event* event) {
    struct test_ao* me = ctx;
    assert(event->id == AM_EVT_USER);
    me->handled = true;
    am_ao_stop(&me->ao);
}

/* Cooperative AOs do not consume individual PAL task slots. */
int main(void) {
    am_pal_global_init(NULL);
    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter, .crit_exit = am_crit_exit
    });

    struct test_ao aos[AM_AO_NUM_MAX] = {0};
    static const struct am_event event = {.id = AM_EVT_USER};
    for (int i = 0; i < AM_COUNTOF(aos); ++i) {
        struct test_ao* me = &aos[i];
        am_ao_init(&me->ao, NULL, handle, NULL, me);
        am_ao_start(
            &me->ao,
            &(struct am_ao_cfg){
                .prio = AM_PRIO_MIN + i,
                .queue = me->queue,
                .queue_size = AM_COUNTOF(me->queue)
            }
        );
        am_ao_post_fifo(&me->ao, &event);
    }
    assert(am_ao_get_count() == AM_COUNTOF(aos));
    am_ao_run();
    assert(am_ao_get_count() == 0);
    for (int i = 0; i < AM_COUNTOF(aos); ++i) {
        assert(aos[i].handled);
    }
    am_ao_global_deinit();
    am_pal_global_deinit();
    return 0;
}
