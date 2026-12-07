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

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "common/prio.h"
#include "common/compiler.h"
#include "common/macros.h"
#include "common/types.h"
#include "event/event_common.h"
#include "event/event_async.h"
#include "event/event_queue.h"
#include "pal/pal.h"
#include "ao/ao.h"
#include "state.h"

void am_ao_global_init_(const struct am_ao_global_cfg* cfg) { (void)cfg; }

static bool am_ao_handle(void* ctx, const struct am_event* event) {
    AM_ASSERT(ctx);
    AM_ASSERT(event);

    struct am_ao* ao = ctx;

    AM_ATOMIC_STORE_RELAXED_N(&ao->last_event, event->id);
    ao->user_event_handler(ao->ctx, event);
    AM_ATOMIC_STORE_RELAXED_N(&ao->last_event, AM_EVT_EMPTY);

    return true;
}

static void am_ao_task_init(void* param) {
    AM_ASSERT(param);

    struct am_ao* ao = (struct am_ao*)param;

    struct am_ao_state* me = &am_ao_state_;
    int task_id = am_task_get_own_id();

    /* The queue is still empty and not registered for delivery. */
    const struct am_event* init_event = ao->event_queue.events[0];
    ao->event_queue.events[0] = NULL;

    am_event_crit_enter();

    AM_ATOMIC_STORE_N(&ao->task_id, task_id);
    AM_ATOMIC_STORE_N(&ao->running, true);

    am_event_crit_exit();

    am_event_async_register_with_id(&me->async_hub, ao, ao->index, ao->prio);

    if (ao->user_init_handler) {
        ao->user_init_handler(ao->ctx, init_event);
    }
}

static void am_ao_stop_(struct am_ao* ao) {
    struct am_ao_state* me = &am_ao_state_;

    AM_ASSERT(ao->stop_requested);
    AM_ASSERT(AM_ATOMIC_LOAD_N(&me->aos_count));

    if (ao->user_deinit_handler) {
        ao->user_deinit_handler(ao->ctx);
    }

    am_event_crit_enter();

    AM_ASSERT(ao->index < AM_AO_NUM_MAX);
    AM_ASSERT(me->async_hub.contexts[ao->index] == ao);
    am_event_async_unregister_unsafe(&me->async_hub, ao->index);

    am_event_queue_flush_unsafe(&ao->event_queue, me->async_hub.alloc);
    am_event_queue_deinit(&ao->event_queue);

    ao->index = UINT8_MAX;

    AM_ATOMIC_STORE_N(&ao->init_called, false);
    AM_ATOMIC_STORE_N(&ao->running, false);

    if (1 == AM_ATOMIC_FETCH_ADD(&me->aos_count, -1)) {
        am_task_notify(/*task_id=*/AM_TASK_ID_MAIN);
    }

    am_event_crit_exit();
}

static void am_ao_task(void* param) {
    AM_ASSERT(param);

    struct am_ao* ao = param;
    struct am_ao_state* me = &am_ao_state_;

    while (AM_LIKELY(!ao->stop_requested)) {
        enum am_rc rc = am_event_queue_pop_front_with_cb(
            &ao->event_queue, me->async_hub.alloc, am_ao_handle, ao
        );
        if (AM_RC_ERR == rc) {
            /* Notifications remain pending until consumed by the wait. */
            am_task_wait(ao->task_id);
        } else {
            AM_ASSERT(AM_RC_OK == rc);
        }
    }

    am_ao_stop_(ao);
}

void am_ao_run(void) {
    struct am_ao_state* me = &am_ao_state_;

    bool init_complete = AM_ATOMIC_EXCHANGE_N(&me->init_complete, true);

    if (!init_complete) {
        am_task_init_wait();
    }

    for (;;) {
        am_event_crit_enter();
        bool stopped = (0 == AM_ATOMIC_LOAD_N(&me->aos_count));
        am_event_crit_exit();

        if (stopped) {
            break;
        }

        am_task_wait(AM_TASK_ID_MAIN);
    }
}

void am_ao_start(struct am_ao* ao, struct am_ao_cfg* cfg) {
    AM_ASSERT(ao);
    AM_ASSERT(ao->init_called);
    AM_ASSERT(cfg);
    AM_ASSERT(am_prio_is_valid(cfg->prio));
    AM_ASSERT(cfg->queue);
    AM_ASSERT(cfg->queue_size > 0);

    struct am_ao_state* me = &am_ao_state_;
    am_event_queue_init(&ao->event_queue, cfg->queue, cfg->queue_size);

    ao->prio = (uint8_t)cfg->prio;
    ao->name = cfg->name;
    /* Borrow the first unused queue slot until task initialization.
     * This is not a queued event and does not acquire a reference. */
    ao->event_queue.events[0] = cfg->init_event;
    ao->stop_requested = false;
    AM_ATOMIC_STORE_N(&ao->task_id, AM_TASK_ID_NONE);

    am_event_crit_enter();

    am_ao_register_unsafe(ao);

    AM_ATOMIC_FETCH_ADD(&me->aos_count, 1);

    am_event_crit_exit();

    (void)am_task_start(&(struct am_task_cfg){
        .name = cfg->name,
        .prio = cfg->prio,
        .stack = cfg->stack,
        .stack_size = cfg->stack_size,
        .init_fn = am_ao_task_init,
        .entry_fn = am_ao_task,
        .flags = AM_TASK_FLAG_DETACH | AM_TASK_FLAG_WAIT_INIT,
        .arg = ao
    });
}

void am_ao_notify_unsafe(const struct am_ao* ao) {
    AM_ASSERT(ao);
    int task_id = AM_ATOMIC_LOAD_N(&ao->task_id);
    if (AM_TASK_ID_NONE == task_id) {
        return;
    }
    am_task_notify(task_id);
}

bool am_ao_is_own(const struct am_ao* ao) {
    int id = am_task_get_own_id();
    return (id != AM_TASK_ID_MAIN) && (id != AM_TASK_ID_NONE) &&
           (id == AM_ATOMIC_LOAD_N(&ao->task_id));
}

int am_ao_get_own_prio(void) {
    int task_id = am_task_get_own_id();
    AM_ASSERT(AM_TASK_ID_MAIN != task_id);
    AM_ASSERT(AM_TASK_ID_NONE != task_id);
    struct am_ao_state* me = &am_ao_state_;
    int prio = AM_PRIO_INVALID;

    am_event_crit_enter();

    for (int i = 0; i < AM_AO_NUM_MAX; ++i) {
        struct am_ao* ao = me->async_hub.contexts[i];
        if (ao && AM_ATOMIC_LOAD_N(&ao->task_id) == task_id) {
            prio = ao->prio;
            break;
        }
    }

    am_event_crit_exit();

    AM_ASSERT(AM_PRIO_INVALID != prio);
    return prio;
}
