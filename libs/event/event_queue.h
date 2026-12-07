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
 * @file
 *
 * Event queue API declaration.
 */

#ifndef AM_EVENT_QUEUE_H_INCLUDED
#define AM_EVENT_QUEUE_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#include "common/types.h"
#include "event_common.h"

/**
 * Event queue handler.
 *
 * The allocator is not stored in the queue. Operations that release dynamic
 * events must receive the allocator from which those events were allocated.
 */
struct am_event_queue {
    uint16_t rd;        /**< read index */
    uint16_t wr;        /**< write index */
    uint16_t nfree;     /**< number of free slots */
    uint16_t nfree_min; /**< minimum number of free slots observed so far */
    uint16_t capacity;  /**< queue capacity [number of items of isize] */
    const struct am_event** events; /**< event queue */
};

/** Event queue handling policy. */
struct am_event_queue_policy {
    /**
     * The number of the free slots, which must remain
     * in event queue after placing the event.
     */
    int margin;
    /**
     * Event should not be placed to the event queue of
     * the event handler with this ID.
     * Can be set to AM_EVENT_PUBLISHER_ID_NONE
     * if not relevant. Must be representable as int16_t.
     */
    int16_t exclude_id;
    /**
     * Event should be served in LIFO mode, if set to true.
     * Otherwise FIFO mode is to be used.
     */
    bool lifo;
    /**
     * struct am_event_queue_policy::exclude_id is set
     */
    bool exclude;
};

/** Default event queue policy */
#define AM_EVENT_QUEUE_POLICY_DEFAULT (struct am_event_queue_policy){0}

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize event queue with an array of event pointers.
 *
 * The capacity must be in range [1, UINT16_MAX].
 *
 * @param queue    the queue
 * @param events   the array of event pointers
 * @param nevents  the number of event pointers in \a events
 */
void am_event_queue_init(
    struct am_event_queue* queue, const struct am_event* events[], int nevents
);

/**
 * De-initialize event queue.
 *
 * The event queue must be empty.
 *
 * @param queue  the queue
 */
void am_event_queue_deinit(struct am_event_queue* queue);

/**
 * Push event to the back of event queue.
 *
 * Checks if there are more free queue slots available than @p margin.
 * If not, then does not push. Otherwise pushes the event to the back of
 * the event queue.
 *
 * Asserts, if policy.margin == 0 and the event was not pushed.
 *
 * Event Ownership:
 * - On success, queue owns the event.
 * - On failure, the event is released by this function.
 * - Caller must not use the event after this call.
 *
 * Statically allocated events (the events for which am_event_is_static()
 * returns true) are never freed.
 *
 * Thread safe.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param queue   the event queue
 * @param alloc   the allocator owning the event, or NULL if no dynamic
 *                event can be released
 * @param event   the event to push
 * @param policy  the event queue handling policy
 *
 * @retval #AM_RC_OK               the event was pushed
 * @retval #AM_RC_QUEUE_WAS_EMPTY  the event was pushed,
 *                                 queue was empty
 * @retval #AM_RC_ERR              the event was not pushed
 */
enum am_rc am_event_queue_push(
    struct am_event_queue* queue,
    struct am_event_alloc* alloc,
    const struct am_event* event,
    struct am_event_queue_policy policy
);

/**
 * Try pushing event to the back of event queue.
 *
 * Checks if there are more free queue slots available than @p margin.
 * If not, then does not push. Otherwise pushes the event to the back of
 * the event queue.
 *
 * Asserts, if policy.margin == 0 and the event was not pushed.
 *
 * Event ownership:
 * - On success, queue acquires a reference.
 * - On failure, event ownership/refcount is unchanged.
 *
 * Thread unsafe.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param queue   the event queue
 * @param event   the event to push
 * @param policy  the event queue handling policy
 *
 * @retval #AM_RC_OK               the event was pushed
 * @retval #AM_RC_QUEUE_WAS_EMPTY  the event was pushed,
 *                                 queue was empty
 * @retval #AM_RC_ERR              the event was not pushed
 */
enum am_rc am_event_queue_try_push_unsafe(
    struct am_event_queue* queue,
    const struct am_event* event,
    struct am_event_queue_policy policy
);

/**
 * Push event to the back of event queue.
 *
 * Checks if there are more free queue slots available than @p margin.
 * If not, then does not push. Otherwise pushes the event to the back of
 * the event queue.
 *
 * Asserts, if policy.margin == 0 and the event was not pushed.
 *
 * Event Ownership:
 * - On success, queue owns the event.
 * - On failure, the event is released by this function.
 * - Caller must not use the event after this call.
 *
 * Statically allocated events (the events for which am_event_is_static()
 * returns true) are never freed.
 *
 * Thread unsafe.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param queue   the event queue
 * @param alloc   the allocator owning the event, or NULL if no dynamic
 *                event can be released
 * @param event   the event to push
 * @param policy  the event queue handling policy
 *
 * @retval #AM_RC_OK               the event was pushed
 * @retval #AM_RC_QUEUE_WAS_EMPTY  the event was pushed,
 *                                 queue was empty
 * @retval #AM_RC_ERR              the event was not pushed
 */
enum am_rc am_event_queue_push_unsafe(
    struct am_event_queue* queue,
    struct am_event_alloc* alloc,
    const struct am_event* event,
    struct am_event_queue_policy policy
);

/**
 * Push event to the back of event queue.
 *
 * Asserts, if the event was not pushed.
 *
 * Event Ownership:
 * - On success, queue owns the event.
 * - On failure, assert crash.
 * - Caller must not use the event after this call.
 *
 * Thread safe.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param queue  the event queue
 * @param event  the event to push
 *
 * @retval #AM_RC_OK               the event was pushed
 * @retval #AM_RC_QUEUE_WAS_EMPTY  the event was pushed,
 *                                 queue was empty
 */
enum am_rc am_event_queue_push_back(
    struct am_event_queue* queue, const struct am_event* event
);

/**
 * Push event to the front of event queue.
 *
 * Event Ownership:
 * - On success, queue owns the event.
 * - On failure, assert crash.
 * - Caller must not use the event after this call.
 *
 * Thread safe.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param queue  the event queue
 * @param event  the event to push
 *
 * @retval #AM_RC_OK               the event was pushed
 * @retval #AM_RC_QUEUE_WAS_EMPTY  the event was pushed,
 *                                 queue was empty
 */
enum am_rc am_event_queue_push_front(
    struct am_event_queue* queue, const struct am_event* event
);

/**
 * The type of a callback used to handle popped events.
 *
 * Used as a parameter to am_event_queue_pop_front_with_cb() API.
 *
 * @param ctx    the callback context
 * @param event  the popped event
 *
 * @return true on success, false otherwise
 */
typedef bool (*am_event_handler_fn)(void* ctx, const struct am_event* event);

/**
 * Pop event from the front of event queue.
 *
 * Pops event from the front of event queue and calls
 * the provided callback with the event.
 *
 * Tries to free the popped event after the callback call.
 *
 * Statically allocated events (the events for which am_event_is_static()
 * returns true) are never freed.
 *
 * Thread safe.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param queue  queue of events
 * @param alloc  the allocator owning the dynamic events, or NULL if
 *               no dynamic event can be released
 * @param cb     the popped event is provided to this callback.
 *               If set to NULL, then event is popped and immediately
 *               recycled. Therefore cb set to NULL can be used, when
 *               the queue of events needs to be fully or
 *               partially emptied to make space for newer events.
 * @param ctx    the callback context
 *
 * @retval #AM_RC_OK   the event was popped
 * @retval #AM_RC_ERR  the event was not popped
 */
enum am_rc am_event_queue_pop_front_with_cb(
    struct am_event_queue* queue,
    struct am_event_alloc* alloc,
    am_event_handler_fn cb,
    void* ctx
);

/**
 * Check if event queue is initialized.
 *
 * The queue must be zero-initialized or previously initialized by
 * am_event_queue_init(). Returns false after am_event_queue_deinit().
 *
 * Thread safe, except during initialization or deinitialization.
 *
 * @param queue  the event queue
 *
 * @retval true   the queue is valid
 * @retval false  the queue is invalid
 */
bool am_event_queue_is_valid(const struct am_event_queue* queue);

/**
 * Check if event queue is empty.
 *
 * Thread safe.
 *
 * @param queue  the event queue
 *
 * @retval true   queue is empty
 * @retval false  queue is not empty
 */
bool am_event_queue_is_empty(const struct am_event_queue* queue);

/**
 * Check if event queue is empty.
 *
 * Thread unsafe.
 *
 * @param queue  the event queue
 *
 * @retval true   queue is empty
 * @retval false  queue is not empty
 */
bool am_event_queue_is_empty_unsafe(const struct am_event_queue* queue);

/**
 * Return how many items are in event queue.
 *
 * Thread unsafe.
 *
 * @param queue  the event queue
 *
 * @return number of queued events
 */
int am_event_queue_get_nbusy_unsafe(const struct am_event_queue* queue);

/**
 * Return event queue capacity.
 *
 * Thread usafe.
 *
 * @param queue  the event queue
 *
 * @return the event queue capacity in number of items (slots)
 */
int am_event_queue_get_capacity(const struct am_event_queue* queue);

/**
 * Get minimum number of free slots ever observed in event queue.
 *
 * Could be used to assess the usage of the event queue.
 *
 * Thread safe.
 *
 * @param queue  the event queue
 *
 * @return the minimum number of slots observed so far
 */
int am_event_queue_get_nfree_min(const struct am_event_queue* queue);

/**
 * Flush all events from event queue.
 *
 * Takes care of recycling the events by calling am_event_free_unsafe().
 *
 * Thread unsafe.
 *
 * @param queue  the event queue to flush
 * @param alloc  the allocator owning the dynamic events, or NULL if
 *               no dynamic event can be released
 *
 * @return the number of events flushed
 */
int am_event_queue_flush_unsafe(
    struct am_event_queue* queue, struct am_event_alloc* alloc
);

/**
 * Peek event at specified index in event queue.
 *
 * Index zero corresponds to the front of the event queue.
 *
 * Does not modify the event queue or the event reference counter.
 * The event ownership remains unchanged.
 *
 * Takes O(1) to complete.
 *
 * Thread unsafe.
 *
 * The caller must ensure that the returned event remains valid
 * while it is being accessed.
 *
 * @param queue  the event queue
 * @param index  zero-based event index relative to the queue front
 *
 * @return the event or NULL if the index is beyond the queued events
 */
const struct am_event* am_event_queue_peek_unsafe(
    const struct am_event_queue* queue, int index
);

#ifdef __cplusplus
}
#endif

#endif /* AM_EVENT_QUEUE_H_INCLUDED */
