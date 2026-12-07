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
#include <string.h>
#include <stdint.h>

#include "bit/bit.h"
#include "common/compiler.h"
#include "common/macros.h"
#include "common/types.h"
#include "common/prio.h"
#include "event/event_common.h"
#include "event/event_async.h"
#include "event/event_queue.h"
#include "pal/pal.h"
#include "ao/ao.h"
#include "state.h"

static struct am_bit_u64 am_ready_aos_ = {0};
/* Protected by the AO critical section; UINT8_MAX denotes a free priority. */
static uint8_t am_prio_to_id_[AM_PRIO_MAX + 1];

/* Accessed exclusively from the main PAL task. */
static struct am_ao* am_running_ao_;
static void (*am_on_idle_)(void);

void am_ao_global_init_(const struct am_ao_global_cfg* cfg) {
    am_running_ao_ = NULL;
    am_on_idle_ = cfg->on_idle;
    memset(&am_ready_aos_, 0, sizeof(am_ready_aos_));
    memset(am_prio_to_id_, UINT8_MAX, sizeof(am_prio_to_id_));
}

static bool am_ao_handle(void* ctx, const struct am_event* event) {
    AM_ASSERT(ctx);
    AM_ASSERT(event);

    struct am_ao* ao = ctx;
    AM_ATOMIC_STORE_N(&ao->last_event, event->id);
    struct am_ao* previous = am_running_ao_;
    am_running_ao_ = ao;

    ao->user_event_handler(ao->ctx, event);

    am_running_ao_ = previous;
    AM_ATOMIC_STORE_N(&ao->last_event, AM_EVT_EMPTY);

    return true;
}

static void am_ao_stop_(struct am_ao* ao) {
    struct am_ao_state* me = &am_ao_state_;

    AM_ASSERT(ao->stop_requested);
    AM_ASSERT(AM_ATOMIC_LOAD_N(&me->aos_count));

    if (ao->user_deinit_handler) {
        struct am_ao* previous = am_running_ao_;
        am_running_ao_ = ao;
        ao->user_deinit_handler(ao->ctx);
        am_running_ao_ = previous;
    }

    am_event_crit_enter();

    AM_ASSERT(ao->index < AM_AO_NUM_MAX);
    AM_ASSERT(me->async_hub.handlers[ao->index].ctx == ao);
    am_event_async_unregister_unsafe(&me->async_hub, ao->index);

    am_event_queue_flush_unsafe(&ao->event_queue);
    am_event_queue_deinit(&ao->event_queue);
    am_bit_u64_clear(&am_ready_aos_, ao->prio);

    AM_ASSERT(am_prio_to_id_[ao->prio] == ao->index);
    am_prio_to_id_[ao->prio] = UINT8_MAX;
    ao->index = UINT8_MAX;

    AM_ATOMIC_STORE_N(&ao->init_called, false);
    AM_ATOMIC_STORE_N(&ao->running, false);

    AM_ATOMIC_FETCH_ADD(&me->aos_count, -1);

    am_event_crit_exit();
}

static void am_ao_init_wait(void) {
    struct am_ao_state* me = &am_ao_state_;

    bool init_complete = AM_ATOMIC_EXCHANGE_N(&me->init_complete, true);
    if (!init_complete) {
        am_task_init_wait();
    }
}

bool am_ao_step(void) {
    AM_ASSERT(AM_TASK_ID_MAIN == am_task_get_own_id());

    struct am_ao_state* me = &am_ao_state_;

    am_ao_init_wait();

    bool dispatched = false;
    do {
        am_event_crit_enter();

        if (am_bit_u64_is_empty(&am_ready_aos_)) {
            AM_ASSERT(!dispatched);
            if (am_on_idle_) {
                /*
                 * We intentionally do not call am_event_crit_exit() before
                 * calling am_on_idle_() callback here to let
                 * the callback to enter low power mode, if needed.
                 */
                am_on_idle_();
            }
            am_event_crit_exit();
            break;
        }

        int msb = am_bit_u64_msb(&am_ready_aos_);
        int id = am_prio_to_id_[msb];
        AM_ASSERT(id < AM_AO_NUM_MAX);
        struct am_ao* ao = me->async_hub.handlers[id].ctx;
        AM_ASSERT(ao);
        AM_ASSERT(ao->prio == msb);

        if (am_event_queue_is_empty_unsafe(&ao->event_queue)) {
            am_bit_u64_clear(&am_ready_aos_, ao->prio);
            am_event_crit_exit();
            continue;
        }

        am_event_crit_exit();

        enum am_rc rc = am_event_queue_pop_front_with_cb(
            &ao->event_queue, am_ao_handle, ao
        );
        AM_ASSERT(AM_RC_OK == rc);

        if (ao->stop_requested) {
            am_ao_stop_(ao);
        }

        dispatched = true;
    } while (!dispatched);

    return dispatched;
}

void am_ao_run(void) {
    AM_ASSERT(AM_TASK_ID_MAIN == am_task_get_own_id());

    am_ao_init_wait();

    while (am_ao_get_count() > 0) {
        am_ao_step();
    }
}

void am_ao_start(struct am_ao* ao, struct am_ao_cfg* cfg) {
    AM_ASSERT(ao);
    AM_ASSERT(ao->init_called);
    AM_ASSERT(cfg);
    AM_ASSERT(am_prio_is_valid(cfg->prio));
    AM_ASSERT(cfg->queue);
    AM_ASSERT(cfg->queue_size > 0);
    AM_ASSERT(AM_TASK_ID_MAIN == am_task_get_own_id());

    struct am_ao_state* me = &am_ao_state_;
    am_event_queue_init(
        &ao->event_queue, cfg->queue, cfg->queue_size, me->async_hub.alloc
    );

    ao->prio = (uint8_t)cfg->prio;
    ao->name = cfg->name;
    ao->task_id = am_task_get_own_id();

    am_event_crit_enter();

    AM_ASSERT(UINT8_MAX == am_prio_to_id_[ao->prio]);
    am_ao_register_unsafe(ao);
    am_prio_to_id_[ao->prio] = ao->index;
    AM_ATOMIC_FETCH_ADD(&me->aos_count, 1);

    AM_ATOMIC_STORE_N(&ao->running, true);

    am_event_crit_exit();

    struct am_ao* previous = am_running_ao_;
    am_running_ao_ = ao;

    am_event_async_register_with_id(
        &me->async_hub, am_ao_event_enqueue_unsafe, ao, ao->index, ao->prio
    );

    ao->stop_requested = false;

    if (ao->user_init_handler) {
        ao->user_init_handler(ao->ctx, cfg->init_event);
    }
    am_running_ao_ = previous;

    if (ao->stop_requested) {
        am_ao_stop_(ao);
    }
}

void am_ao_notify_unsafe(const struct am_ao* ao) {
    if (AM_TASK_ID_NONE == ao->task_id) {
        return;
    }
    am_bit_u64_set(&am_ready_aos_, ao->prio);
    am_task_notify(ao->task_id);
}

bool am_ao_is_own(const struct am_ao* ao) {
    return (AM_TASK_ID_MAIN == am_task_get_own_id()) && (am_running_ao_ == ao);
}

int am_ao_get_own_prio(void) {
    AM_ASSERT(AM_TASK_ID_MAIN == am_task_get_own_id());

    AM_ASSERT(am_running_ao_);
    AM_ASSERT(am_prio_is_valid(am_running_ao_->prio));
    return am_running_ao_->prio;
}
