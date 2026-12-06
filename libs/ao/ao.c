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
 * Active Object (AO) API implementation.
 */

#include <limits.h>
#include <stdbool.h>
#include <string.h>

#include "common/compiler.h"
#include "common/macros.h"
#include "common/types.h"
#include "event/event_common.h"
#include "event/event_async.h"
#include "event/event_queue.h"
#include "ao/state.h"
#include "timer/timer.h"

#include "ao/ao.h"

/** Active object (AO) library internal state instance. */
struct am_ao_state am_ao_state_;

bool am_ao_event_queue_is_empty(struct am_ao* ao) {
    return am_event_queue_is_empty(&ao->event_queue);
}

bool am_ao_publish_exclude_x(
    const struct am_event* event, const struct am_ao* ao, int margin
) {
    AM_ASSERT(event);
    AM_ASSERT(AM_EVENT_HAS_USER_ID(event));
    AM_ASSERT(margin >= 0);
    struct am_ao_state* me = &am_ao_state_;
    AM_ASSERT(AM_ATOMIC_LOAD_N(&me->init_complete));

    struct am_event_queue_policy policy = {
        .lifo = 0,
        .margin = margin,
        .exclude = (ao != NULL),
        .exclude_id = ao ? ao->prio.ao : AM_EVENT_PUBLISHER_ID_NONE
    };
    return am_event_async_publish(&me->async_hub, event, policy);
}

void am_ao_publish_exclude(
    const struct am_event* event, const struct am_ao* ao
) {
    am_ao_publish_exclude_x(event, ao, /*margin=*/0);
}

bool am_ao_publish_x(const struct am_event* event, int margin) {
    return am_ao_publish_exclude_x(event, /*ao=*/NULL, margin);
}

void am_ao_publish(const struct am_event* event) {
    am_ao_publish_exclude_x(event, /*ao=*/NULL, /*margin=*/0);
}

bool am_ao_post_fifo_x(
    struct am_ao* ao, const struct am_event* event, int margin
) {
    AM_ASSERT(ao);
    AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->init_called));
    AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->running));
    AM_ASSERT(event);
    AM_ASSERT(margin >= 0);

    struct am_ao_state* me = &am_ao_state_;
    struct am_event_queue_policy policy = {.lifo = 0, .margin = margin};

    return am_event_async_post(
        &me->async_hub, /*dest_id=*/ao->prio.ao, event, policy
    );
}

void am_ao_post_fifo(struct am_ao* ao, const struct am_event* event) {
    bool posted = am_ao_post_fifo_x(ao, event, /*margin=*/0);
    AM_ASSERT(posted);
}

bool am_ao_post_lifo_x(
    struct am_ao* ao, const struct am_event* event, int margin
) {
    AM_ASSERT(ao);
    AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->init_called));
    AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->running));
    AM_ASSERT(event);
    AM_ASSERT(margin >= 0);

    struct am_ao_state* me = &am_ao_state_;
    struct am_event_queue_policy policy = {.lifo = 1, .margin = margin};

    return am_event_async_post(
        &me->async_hub, /*dest_id=*/ao->prio.ao, event, policy
    );
}

void am_ao_post_lifo(struct am_ao* ao, const struct am_event* event) {
    bool posted = am_ao_post_lifo_x(ao, event, /*margin=*/0);
    AM_ASSERT(posted);
}

void am_ao_subscribe(const struct am_ao* ao, uint16_t event) {
    AM_ASSERT(ao);
    AM_ASSERT(am_ao_prio_is_valid(ao->prio));
    AM_ASSERT(event >= AM_EVT_USER);

    struct am_ao_state* me = &am_ao_state_;
    am_event_async_subscribe(&me->async_hub, ao->prio.ao, event);
}

void am_ao_unsubscribe(const struct am_ao* ao, uint16_t event) {
    AM_ASSERT(ao);
    AM_ASSERT(am_ao_prio_is_valid(ao->prio));
    AM_ASSERT(event >= AM_EVT_USER);

    struct am_ao_state* me = &am_ao_state_;
    am_event_async_unsubscribe(&me->async_hub, ao->prio.ao, event);
}

void am_ao_unsubscribe_all(const struct am_ao* ao) {
    AM_ASSERT(ao);
    AM_ASSERT(am_ao_prio_is_valid(ao->prio));

    struct am_ao_state* me = &am_ao_state_;
    am_event_async_unsubscribe_all(&me->async_hub, ao->prio.ao);
}

void am_ao_init(
    struct am_ao* ao,
    void (*init_handler)(void* ctx, const struct am_event* event),
    void (*event_handler)(void* ctx, const struct am_event* event),
    void (*deinit_handler)(void* ctx),
    void* ctx
) {
    AM_ASSERT(ao);
    AM_ASSERT(event_handler);
    AM_ASSERT(ctx);

    memset(ao, 0, sizeof(*ao));
    ao->index = UINT8_MAX;
    ao->user_init_handler = init_handler;
    ao->user_event_handler = event_handler;
    ao->user_deinit_handler = deinit_handler;
    ao->ctx = ctx;
    ao->init_called = true;
}

void am_ao_global_init(const struct am_ao_global_cfg* cfg) {
    AM_ASSERT(cfg);

    struct am_ao_state* me = &am_ao_state_;
    memset(me, 0, sizeof(*me));

    am_ao_global_init_();

    AM_ATOMIC_STORE_N(&me->init_complete, false);

    me->crit_enter = cfg->crit_enter;
    me->crit_exit = cfg->crit_exit;
    me->on_idle = cfg->on_idle;

    me->alloc = cfg->async.alloc;

    am_event_register_crit(me->crit_enter, me->crit_exit);

    am_event_async_init(&me->async_hub, &cfg->async);
}

void am_ao_register_unsafe(struct am_ao* ao) {
    struct am_ao_state* me = &am_ao_state_;
    AM_ASSERT(ao);
    AM_ASSERT(am_ao_prio_is_valid(ao->prio));
    AM_ASSERT(UINT8_MAX == ao->index);

    int index = -1;
    for (int i = 0; i < AM_COUNTOF(me->aos); ++i) {
        const struct am_ao* other = me->aos[i];
        if (other) {
            AM_ASSERT(other != ao);
            AM_ASSERT(other->prio.ao != ao->prio.ao);
        } else if (index < 0) {
            index = i;
        }
    }
    AM_ASSERT(index >= 0);
    ao->index = (uint8_t)index;
    me->aos[index] = ao;
}

void am_ao_unregister_unsafe(struct am_ao* ao) {
    struct am_ao_state* me = &am_ao_state_;
    AM_ASSERT(ao);
    AM_ASSERT(ao->index < AM_COUNTOF(me->aos));
    AM_ASSERT(me->aos[ao->index] == ao);
    me->aos[ao->index] = NULL;
    ao->index = UINT8_MAX;
}

void am_ao_global_deinit(void) { AM_ASSERT(0 == am_ao_get_count()); }

typedef void (*log_fn)(
    const char* name, int i, int len, int cap, const struct am_event* event
);

void am_ao_crash_dump_event_queues_unsafe(int num, log_fn log) {
    AM_ASSERT(num != 0);
    AM_ASSERT(log);

    if (num < 0) {
        num = INT_MAX;
    }

    struct am_ao_state* me = &am_ao_state_;
    for (int i = 0; i < AM_COUNTOF(me->aos); ++i) {
        struct am_ao* ao = me->aos[i];
        if (!ao) {
            continue;
        }
        const struct am_event_queue* q = &ao->event_queue;
        if (!am_event_queue_is_valid(q)) {
            continue;
        }
        const int cap = am_event_queue_get_capacity(q);
        const int nbusy = am_event_queue_get_nbusy_unsafe(q);
        const int ndump = AM_MIN(num, nbusy);
        if (0 == ndump) {
            log(ao->name, 0, nbusy, cap, /*event=*/NULL);
            continue;
        }

        for (int j = 0; j < ndump; ++j) {
            const struct am_event* event = am_event_queue_peek_unsafe(q, j);

            if (!event) {
                break;
            }

            log(ao->name, j, nbusy, cap, event);
        }
    }
}

void am_ao_log_last_events(void (*log)(const char* name, uint16_t event)) {
    AM_ASSERT(log);

    struct am_ao_state* me = &am_ao_state_;
    for (int i = 0; i < AM_COUNTOF(me->aos); ++i) {
        struct am_ao* ao = me->aos[i];
        if (!ao) {
            continue;
        }
        log(ao->name, /*event=*/AM_ATOMIC_LOAD_N(&ao->last_event));
    }
}

int am_ao_get_count(void) { return AM_ATOMIC_LOAD_N(&am_ao_state_.aos_count); }

bool am_ao_event_enqueue_unsafe(
    void* ctx, const struct am_event* event, struct am_event_queue_policy policy
) {
    AM_ASSERT(ctx);
    AM_ASSERT(event);
    AM_ASSERT(policy.margin >= 0);

    struct am_ao* ao = ctx;

    AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->running));

    enum am_rc rc =
        am_event_queue_try_push_unsafe(&ao->event_queue, event, policy);
    if (AM_RC_QUEUE_WAS_EMPTY == rc) {
        am_ao_notify_unsafe(ao);
    }

    return (AM_RC_ERR != rc);
}

static void timer_event_proc(void* ctx, struct am_timer_event* event) {
    AM_ASSERT(am_event_is_static(&event->event));

    struct am_ao* ao = AM_CAST(struct am_timer_event_x*, event)->ctx;

    if (ao) {
        struct am_ao_state* me = &am_ao_state_;
        struct am_event_queue_policy policy = {.lifo = 0, .margin = 0};

        AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->init_called));
        AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->running));
        AM_ASSERT(am_ao_prio_is_valid(ao->prio));
        AM_ASSERT(ao->prio.ao < AM_EVT_HANDLERS_NUM_MAX);
        AM_ASSERT(me->async_hub.handlers[ao->prio.ao].ctx == ao);

        bool posted = am_event_async_post_unsafe(
            &me->async_hub, ao->prio.ao, &event->event, policy
        );
        AM_ASSERT(posted);
    } else {
        struct am_timer* timer = ctx;

        timer->cfg.crit_exit();

        /* Publication tolerates concurrent unregistration. */
        am_ao_publish(&event->event);

        timer->cfg.crit_enter();
    }
}

void am_ao_timer_tick(struct am_timer* timer) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);

    const struct am_ao_state* me = &am_ao_state_;

    AM_ASSERT(timer->cfg.crit_enter == me->crit_enter);
    AM_ASSERT(timer->cfg.crit_exit == me->crit_exit);

    am_timer_tick(timer, timer_event_proc, timer);
}

void am_ao_stop(struct am_ao* ao) {
    AM_ASSERT(ao);
    AM_ASSERT(AM_ATOMIC_LOAD_N(&ao->running));
    AM_ASSERT(am_task_get_own_id() == ao->task_id);
    AM_ASSERT(am_ao_get_own_prio() == ao->prio.ao);

    ao->stop_requested = true;
}
