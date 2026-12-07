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
 * Asynchronous event API implementation.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "common/compiler.h"
#include "common/macros.h"
#include "common/prio.h"
#include "event_common.h"
#include "event_async.h"
#include "event_queue.h"

void am_event_async_init(
    struct am_event_async_hub* hub,
    const struct am_event_async_cfg* cfg,
    am_event_async_enqueue_fn fn
) {
    AM_ASSERT(hub);
    AM_ASSERT(cfg);
    AM_ASSERT(fn);
    if (cfg->subscription_count || cfg->subscriptions) {
        AM_ASSERT(cfg->subscriptions != 0);
        AM_ASSERT(cfg->subscription_count > 0);
        memset(
            cfg->subscriptions,
            0,
            sizeof(*cfg->subscriptions) * (size_t)cfg->subscription_count
        );
    }

    memset(hub, 0, sizeof(*hub));

    hub->subscriptions = cfg->subscriptions;
    hub->subscription_count = cfg->subscription_count;

    hub->alloc = cfg->alloc;
    hub->enqueue_fn = fn;
    memset(
        hub->handler_priorities,
        AM_PRIO_INVALID,
        sizeof(hub->handler_priorities)
    );
}

bool am_event_async_is_pubsub_enabled(struct am_event_async_hub* hub) {
    return AM_ATOMIC_LOAD_N(&hub->subscriptions) != NULL;
}

void am_event_async_subscribe(
    struct am_event_async_hub* hub, int handler_id, uint16_t event_id
) {
    AM_ASSERT(handler_id >= 0);
    AM_ASSERT(handler_id < AM_EVT_HANDLERS_NUM_MAX);
    AM_ASSERT(event_id >= AM_EVT_USER);
    AM_ASSERT(hub->subscriptions != NULL);

    int si = event_id - AM_EVT_USER;
    AM_ASSERT(si < hub->subscription_count);

    int li = handler_id / 8;

    am_event_crit_enter();

    AM_ASSERT(AM_PRIO_INVALID != hub->handler_priorities[handler_id]);
    hub->subscriptions[si].list[li] |=
        (uint8_t)(1U << (unsigned)(handler_id % 8));

    am_event_crit_exit();
}

void am_event_async_unsubscribe(
    struct am_event_async_hub* hub, int handler_id, uint16_t event_id
) {
    AM_ASSERT(handler_id >= 0);
    AM_ASSERT(handler_id < AM_EVT_HANDLERS_NUM_MAX);
    AM_ASSERT(event_id >= AM_EVT_USER);
    AM_ASSERT(hub->subscriptions != NULL);

    int si = event_id - AM_EVT_USER;
    AM_ASSERT(si < hub->subscription_count);

    int li = handler_id / 8;

    am_event_crit_enter();

    AM_ASSERT(AM_PRIO_INVALID != hub->handler_priorities[handler_id]);

    hub->subscriptions[si].list[li] &=
        (uint8_t)~(1U << (unsigned)(handler_id % 8));

    am_event_crit_exit();
}

/* The caller holds the event critical section and validates handler_id. */
static void unsubscribe_all_unsafe(
    struct am_event_async_hub* hub, unsigned handler_id
) {
    unsigned li = handler_id / 8U;
    unsigned clear_mask = ~(1U << (handler_id % 8U));

    for (int i = 0; i < hub->subscription_count; ++i) {
        hub->subscriptions[i].list[li] &= (uint8_t)clear_mask;
    }
}

void am_event_async_unsubscribe_all(
    struct am_event_async_hub* hub, int handler_id
) {
    AM_ASSERT(handler_id >= 0);
    AM_ASSERT(handler_id < AM_EVT_HANDLERS_NUM_MAX);

    am_event_crit_enter();

    AM_ASSERT(AM_PRIO_INVALID != hub->handler_priorities[handler_id]);

    unsubscribe_all_unsafe(hub, (unsigned)handler_id);

    am_event_crit_exit();
}

void am_event_async_register_with_id(
    struct am_event_async_hub* hub, void* ctx, int handler_id, int prio
) {
    AM_ASSERT(hub->enqueue_fn);
    AM_ASSERT(handler_id >= 0);
    AM_ASSERT(handler_id < AM_EVT_HANDLERS_NUM_MAX);

    am_event_crit_enter();

    AM_ASSERT(AM_PRIO_INVALID == hub->handler_priorities[handler_id]);
    AM_ASSERT(am_prio_is_valid(prio));
    AM_ASSERT(hub->handler_count < AM_EVT_HANDLERS_NUM_MAX);

    /* Insert into the publication order. The existing order is preserved
     * except for the insertion; equal priorities are sorted by ID. */
    int pos = hub->handler_count;
    while (pos > 0) {
        int id = hub->ordered_ids[pos - 1];
        int other_prio = hub->handler_priorities[id];
        if (other_prio > prio || (other_prio == prio && id < handler_id)) {
            break;
        }
        hub->ordered_ids[pos] = (uint8_t)id;
        --pos;
    }
    hub->ordered_ids[pos] = (uint8_t)handler_id;
    ++hub->handler_count;
    hub->handler_priorities[handler_id] = (uint8_t)prio;
    hub->contexts[handler_id] = ctx;
    hub->handler_generations[handler_id]++;

    am_event_crit_exit();
}

void am_event_async_unregister_unsafe(
    struct am_event_async_hub* hub, int handler_id
) {
    AM_ASSERT(handler_id >= 0);
    AM_ASSERT(handler_id < AM_EVT_HANDLERS_NUM_MAX);

    AM_ASSERT(AM_PRIO_INVALID != hub->handler_priorities[handler_id]);

    unsubscribe_all_unsafe(hub, (unsigned)handler_id);

    int pos = 0;
    while (pos < hub->handler_count && hub->ordered_ids[pos] != handler_id) {
        ++pos;
    }
    AM_ASSERT(pos < hub->handler_count);
    --hub->handler_count;
    for (; pos < hub->handler_count; ++pos) {
        hub->ordered_ids[pos] = hub->ordered_ids[pos + 1];
    }
    hub->handler_priorities[handler_id] = AM_PRIO_INVALID;
    hub->contexts[handler_id] = NULL;
}

void am_event_async_unregister(struct am_event_async_hub* hub, int handler_id) {
    am_event_crit_enter();
    am_event_async_unregister_unsafe(hub, handler_id);
    am_event_crit_exit();
}

bool am_event_async_post_unsafe(
    struct am_event_async_hub* hub,
    int dest_id,
    const struct am_event* event,
    struct am_event_queue_policy policy
) {
    AM_ASSERT(hub);
    AM_ASSERT(dest_id >= 0);
    AM_ASSERT(dest_id < AM_EVT_HANDLERS_NUM_MAX);
    AM_ASSERT(event);
    AM_ASSERT(event->id >= AM_EVT_USER);

    AM_ASSERT(AM_PRIO_INVALID != hub->handler_priorities[dest_id]);
    bool ok = hub->enqueue_fn(hub->contexts[dest_id], event, policy);

    if (!ok && (event->ref_counter == 0)) {
        am_event_free_unsafe(hub->alloc, event);
    }

    return ok;
}

bool am_event_async_post(
    struct am_event_async_hub* hub,
    int dest_id,
    const struct am_event* event,
    struct am_event_queue_policy policy
) {
    am_event_crit_enter();

    bool ok = am_event_async_post_unsafe(hub, dest_id, event, policy);

    am_event_crit_exit();

    return ok;
}

bool am_event_async_publish(
    struct am_event_async_hub* hub,
    const struct am_event* event,
    struct am_event_queue_policy policy
) {
    AM_ASSERT(hub->subscriptions != NULL);
    AM_ASSERT(event);
    AM_ASSERT(event->id >= AM_EVT_USER);

    int si = event->id - AM_EVT_USER;

    AM_ASSERT(si < hub->subscription_count);

    if (!am_event_is_static(event)) {
        AM_ASSERT(hub->alloc);
        /*
         * To avoid a potential race condition, if higher priority
         * event handler
         * preempts the event publishing and frees the event
         * as processed.
         */
        am_event_inc_ref_cnt(event);
    }

    bool all_published = true;

    /* Snapshot identities, ordering and generations under the same lock. */
    am_event_crit_enter();

    struct am_event_subscription sub = hub->subscriptions[si];
    uint8_t generations[AM_EVT_HANDLERS_NUM_MAX];
    uint8_t ids[AM_EVT_HANDLERS_NUM_MAX];
    int count = hub->handler_count;
    memcpy(generations, hub->handler_generations, sizeof(generations));
    memcpy(ids, hub->ordered_ids, (size_t)count);

    am_event_crit_exit();

    /* Remove the excluded recipient from the local subscription snapshot. */
    if (policy.exclude && policy.exclude_id >= 0 &&
        policy.exclude_id < AM_EVT_HANDLERS_NUM_MAX) {
        int id = policy.exclude_id;
        sub.list[id / 8] &= (uint8_t)~(1U << (unsigned)(id % 8));
    }

    /* Count nonempty bytes to detect when all subscribers have been visited
     * without counting individual bits or rescanning the subscription list. */
    int remaining_bytes = 0;
    for (int i = 0; i < AM_COUNTOF(sub.list); ++i) {
        if (sub.list[i]) {
            ++remaining_bytes;
        }
    }

    for (int i = 0; i < count && remaining_bytes; ++i) {
        int id = ids[i];
        uint8_t* byte = &sub.list[id / 8];
        unsigned mask = 1U << (unsigned)(id % 8);
        if (!(*byte & mask)) {
            continue;
        }

        /* Consume the subscription even if delivery fails or the handler
         * has been unregistered or replaced since the snapshot. */
        *byte &= (uint8_t)~mask;
        if (!*byte) {
            --remaining_bytes;
        }

        am_event_crit_enter();

        /* Make sure the handler has not changed since the snapshot. */
        if (AM_PRIO_INVALID != hub->handler_priorities[id] &&
            hub->handler_generations[id] == generations[id]) {
            bool ok = hub->enqueue_fn(hub->contexts[id], event, policy);
            if (!ok) {
                all_published = false;
            }
        }

        am_event_crit_exit();
    }

    /*
     * Tries to free the event.
     * It is needed to balance the ref counter increment at the beginning of
     * the function. Also takes care of the case when no event handlers
     * subscribed to this event.
     */
    am_event_free(hub->alloc, event);

    return all_published;
}
