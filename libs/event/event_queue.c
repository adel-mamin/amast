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
 * Event queue API implementation.
 */

#include <stdbool.h>
#include <string.h>
#include <stdint.h>

#include "common/types.h"
#include "common/macros.h"

#include "event_common.h"
#include "event_queue.h"

void am_event_queue_init(
    struct am_event_queue* queue, const struct am_event* events[], int nevents
) {
    AM_ASSERT(queue);
    AM_ASSERT(events);
    AM_ASSERT(nevents > 0);
    AM_ASSERT((unsigned)nevents <= UINT16_MAX);

    memset(queue, 0, sizeof(*queue));

    queue->events = events;
    queue->capacity = (uint16_t)nevents;
    queue->nfree = queue->nfree_min = queue->capacity;
}

void am_event_queue_deinit(struct am_event_queue* queue) {
    AM_ASSERT(queue);
    AM_ASSERT(am_event_queue_is_empty_unsafe(queue));
    memset(queue, 0, sizeof(*queue));
}

bool am_event_queue_is_valid(const struct am_event_queue* queue) {
    return queue->events != NULL;
}

bool am_event_queue_is_empty_unsafe(const struct am_event_queue* queue) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);
    return queue->nfree == queue->capacity;
}

bool am_event_queue_is_empty(const struct am_event_queue* queue) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);

    am_event_crit_enter();
    bool empty = (queue->nfree == queue->capacity);
    am_event_crit_exit();

    return empty;
}

int am_event_queue_get_nbusy_unsafe(const struct am_event_queue* queue) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);
    return queue->capacity - queue->nfree;
}

int am_event_queue_get_capacity(const struct am_event_queue* queue) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);
    return queue->capacity;
}

/**
 * Pop an item from the front (head) of event queue.
 *
 * Takes O(1) to complete.
 *
 * The caller validates the queue and holds the event critical section.
 *
 * @param queue  the event queue
 *
 * @return The popped item or NULL, if event queue was empty.
 */
static const struct am_event* am_event_queue_pop_front_unsafe(
    struct am_event_queue* queue
) {
    if (queue->nfree == queue->capacity) {
        return NULL;
    }
    const struct am_event* event = queue->events[queue->rd];
    if (++queue->rd == queue->capacity) {
        queue->rd = 0;
    }
    ++queue->nfree;

    return event;
}

static const struct am_event* am_event_queue_pop_front(
    struct am_event_queue* queue
) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);

    am_event_crit_enter();
    const struct am_event* event = am_event_queue_pop_front_unsafe(queue);
    am_event_crit_exit();

    return event;
}

int am_event_queue_get_nfree_min(const struct am_event_queue* queue) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);

    am_event_crit_enter();
    int min = queue->nfree_min;
    am_event_crit_exit();

    return min;
}

enum am_rc am_event_queue_push_back(
    struct am_event_queue* queue, const struct am_event* event
) {
    return am_event_queue_push(
        queue, /*alloc=*/NULL, event, AM_EVENT_QUEUE_POLICY_DEFAULT
    );
}

enum am_rc am_event_queue_push_front(
    struct am_event_queue* queue, const struct am_event* event
) {
    struct am_event_queue_policy policy = {.lifo = 1};
    return am_event_queue_push(queue, /*alloc=*/NULL, event, policy);
}

enum am_rc am_event_queue_push(
    struct am_event_queue* queue,
    struct am_event_alloc* alloc,
    const struct am_event* event,
    struct am_event_queue_policy policy
) {
    am_event_crit_enter();
    enum am_rc rc = am_event_queue_push_unsafe(queue, alloc, event, policy);
    am_event_crit_exit();

    return rc;
}

enum am_rc am_event_queue_try_push_unsafe(
    struct am_event_queue* queue,
    const struct am_event* event,
    struct am_event_queue_policy policy
) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);
    AM_ASSERT(event);
    AM_ASSERT(policy.margin >= 0);
    AM_ASSERT(policy.margin < queue->capacity);

    bool dynamic = !am_event_is_static(event);
    if (dynamic) {
        /*
         * Check if event is valid.
         * If the below assert hits, then the reason is likely
         * a use after free condition.
         */
        AM_ASSERT(
            ((uint32_t)event->id & AM_EVENT_ID_LSW_MASK) == event->id_lsw
        );
    }

    struct am_event* e = AM_CAST(struct am_event*, event);

    if (queue->nfree <= policy.margin) {
        AM_ASSERT(policy.margin > 0);

        return AM_RC_ERR;
    }
    AM_ASSERT(queue->nfree > 0);

    if (dynamic) {
        AM_ASSERT(e->ref_counter < AM_EVENT_REF_COUNTER_MAX);
        ++e->ref_counter;
    }

    if (policy.lifo) {
        queue->rd =
            (uint16_t)(queue->rd ? (queue->rd - 1) : (queue->capacity - 1));
        queue->events[queue->rd] = event;
    } else {
        /* Derive the write index from the read index and occupancy. */
        int wr = queue->rd + (queue->capacity - queue->nfree);
        if (wr >= queue->capacity) {
            wr -= queue->capacity;
        }
        queue->events[wr] = event;
    }

    bool was_empty = queue->capacity == queue->nfree;

    --queue->nfree;
    queue->nfree_min = AM_MIN(queue->nfree, queue->nfree_min);

    if (was_empty) {
        return AM_RC_QUEUE_WAS_EMPTY;
    }
    return AM_RC_OK;
}

enum am_rc am_event_queue_push_unsafe(
    struct am_event_queue* queue,
    struct am_event_alloc* alloc,
    const struct am_event* event,
    struct am_event_queue_policy policy
) {
    enum am_rc rc = am_event_queue_try_push_unsafe(queue, event, policy);

    if (AM_RC_ERR == rc) {
        if (0 == event->ref_counter) {
            am_event_free_unsafe(alloc, event);
        }
    }

    return rc;
}

enum am_rc am_event_queue_pop_front_with_cb(
    struct am_event_queue* queue,
    struct am_event_alloc* alloc,
    am_event_handler_fn cb,
    void* ctx
) {
    AM_ASSERT(queue);

    const struct am_event* event = am_event_queue_pop_front(queue);
    if (!event) {
        return AM_RC_ERR;
    }
    const uint16_t id = event->id;

    if (cb) {
        cb(ctx, event);
    }

    /*
     * Event was freed / corrupted ?
     *
     * One possible reason could be the following usage scenario:
     *
     *  const struct am_event *e = am_event_allocate(alloc, id, size);
     *  am_event_inc_ref_cnt(e); <-- THIS IS MISSING
     *  am_hsm_dispatch(hsm, e);
     *      am_event_queue_push_XXX(...) & am_event_queue_pop_front_with_cb(...)
     *      OR
     *      am_event_inc_ref_cnt(e) & am_event_dec_ref_cnt(alloc, e)
     *  am_event_free(&e);
     */
    AM_ASSERT(id == event->id); /* cppcheck-suppress knownArgument */

    am_event_free(alloc, event);

    return AM_RC_OK;
}

int am_event_queue_flush_unsafe(
    struct am_event_queue* queue, struct am_event_alloc* alloc
) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);

    int cnt = 0;
    const struct am_event* e = NULL;
    while ((e = am_event_queue_pop_front_unsafe(queue)) != NULL) {
        ++cnt;
        AM_ASSERT(cnt <= queue->capacity);
        am_event_free_unsafe(alloc, e);
    }
    return cnt;
}

const struct am_event* am_event_queue_peek_unsafe(
    const struct am_event_queue* queue, int index
) {
    AM_ASSERT(queue);
    AM_ASSERT(queue->events);
    AM_ASSERT(index >= 0);

    if (index >= (queue->capacity - queue->nfree)) {
        return NULL;
    }

    int remaining = queue->capacity - queue->rd;
    int pos = (index < remaining) ? queue->rd + index : index - remaining;

    return queue->events[pos];
}
