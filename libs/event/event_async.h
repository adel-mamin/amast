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
 * Asynchronous event API declaration.
 */

#ifndef AM_EVENT_ASYNC_H_INCLUDED
#define AM_EVENT_ASYNC_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#include "common/macros.h"
#include "event_common.h"
#include "event_queue.h"

/**
 * Asynchronous event enqueueing callback function type.
 *
 * event_async callback ≠ user event processing
 *
 * The callback should ideally only:
 *
 * - enqueue event using *_unsafe API
 * - signal scheduler/actor if safe
 * - return
 *
 * Called from am_event_async_post() and am_event_async_publish()
 * inside an event critical section. The function must not call APIs
 * that may enter the same critical section, block, or perform long work.
 *
 * @param ctx     event queueing function specific context
 * @param event   event to queue
 * @param policy  the event queue handling policy
 *
 * @return true on success, false otherwise
 */
typedef bool (*am_event_async_enqueue_fn)(
    void* ctx, const struct am_event* event, struct am_event_queue_policy policy
);

/* IDs and the number of registered handlers fit in uint8_t. */
AM_ASSERT_STATIC(AM_EVT_HANDLERS_NUM_MAX > 0);
AM_ASSERT_STATIC(AM_EVT_HANDLERS_NUM_MAX <= UINT8_MAX);

/** Permanently retired event handler priority. */
#define AM_EVENT_ASYNC_RETIRED ((uint8_t)(UINT8_MAX - 1U))

/** Asynchronous event hub. */
struct am_event_async_hub {
    /** User defined pubsub list. */
    struct am_event_subscription* subscriptions;
    struct am_event_alloc* alloc; /**< event allocator */

    /** Common event enqueueing function for all handlers. */
    am_event_async_enqueue_fn enqueue_fn;
    /** Event handler contexts. */
    void* contexts[AM_EVT_HANDLERS_NUM_MAX];

    /** User defined pubsub list length. */
    int subscription_count;

    /**
     * Publication priority of each registered handler. #AM_PRIO_INVALID
     * denotes an unused ID; #AM_EVENT_ASYNC_RETIRED denotes a retired ID.
     */
    uint8_t handler_priorities[AM_EVT_HANDLERS_NUM_MAX];

    /** Registered IDs, sorted by descending priority, then ascending ID. */
    uint8_t ordered_ids[AM_EVT_HANDLERS_NUM_MAX];

    /** Number of entries in ordered_ids. */
    uint8_t handler_count;
};

/** Asynchronous event hub configuration */
struct am_event_async_cfg {
    /**
     * The array of subscription lists.
     * Optional. Only needed, if event pub/sub functionality is used.
     * The pub/sub functionality is provided by API:
     *
     * am_event_async_publish()
     * am_event_async_subscribe()
     * am_event_async_unsubscribe()
     * am_event_async_unsubscribe_all()
     */
    struct am_event_subscription* subscriptions;
    /**
     * Number of entries in the event subscribe list.
     * Must be big enough to accommodate all user pub/sub events.
     */
    int subscription_count;

    /** Event allocator */
    struct am_event_alloc* alloc;
};

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize asynchronous event module.
 *
 * Must be called before calling any other asynchronous event API.
 * All handlers in this hub use the same enqueueing function. The function
 * is called with the event critical section entered and must not enter it.
 * Initialization resets all handler IDs. The hub must not be reinitialized
 * while any hub operation is in progress.
 *
 * @param hub  asynchronous event hub to initialize
 * @param cfg  asynchronous event module configuration
 * @param fn   common event enqueueing function (must not be NULL)
 *
 * Thread unsafe.
 */
void am_event_async_init(
    struct am_event_async_hub* hub,
    const struct am_event_async_cfg* cfg,
    am_event_async_enqueue_fn fn
);

/**
 * Check whether pub/sub support is enabled for asynchronous events.
 *
 * Pub/sub support is enabled when am_event_async_init() is called with a
 * valid array of subscription lists.
 *
 * @param hub  asynchronous event hub
 *
 * @return true if pub/sub support is enabled, otherwise false
 */
bool am_event_async_is_pubsub_enabled(struct am_event_async_hub* hub);

/**
 * Subscribe event handler to @p event ID.
 *
 * The @p event ID must be smaller than the number of elements
 * in the array of subscription lists provided to
 * am_event_async_init().
 *
 * @param hub         asynchronous event hub
 * @param handler_id  event handler to subscribe
 *                    The ID provided to am_event_async_register_with_id()
 *                    Passing an invalid event handler ID is a programming error
 *                    and results in an assertion failure.
 * @param event_id    the event ID to subscribe to.
 *                    Must be more or equal to AM_EVT_USER.
 *                    Used to compute an index into the array of subscription
 *                    lists passed to am_event_async_init().
 *                    Passing an event ID beyond the size of the array
 *                    results in an assertion failure.
 */
void am_event_async_subscribe(
    struct am_event_async_hub* hub, int handler_id, uint16_t event_id
);

/**
 * Unsubscribe event handler from @p event ID.
 *
 * The @p event ID must be smaller than the number of elements
 * in the array of subscription lists provided to
 * am_event_async_init().
 *
 * @param hub         asynchronous event hub
 * @param handler_id  event handler to unsubscribe
 *                    The ID provided to am_event_async_register_with_id()
 *                    Passing an invalid event handler ID is a programming error
 *                    and results in an assertion failure.
 * @param event_id    the event ID to unsubscribe from.
 *                    Must be more or equal to AM_EVT_USER.
 *                    Used to compute an index into the array of subscription
 *                    lists passed to am_event_async_init().
 *                    Passing an event ID beyond the size of the array
 *                    results in an assertion failure.
 */
void am_event_async_unsubscribe(
    struct am_event_async_hub* hub, int handler_id, uint16_t event_id
);

/**
 * Unsubscribe event handler from all events.
 *
 * @param hub         asynchronous event hub
 * @param handler_id  event handler to unsubscribe.
 *                    The ID provided to am_event_async_register_with_id()
 *                    Passing an invalid event handler ID is a programming error
 *                    and results in an assertion failure.
 */
void am_event_async_unsubscribe_all(
    struct am_event_async_hub* hub, int handler_id
);

/**
 * Register event handler with ID.
 *
 * Each ID may be registered only once per hub initialization. Registering
 * an already registered or retired ID results in an assertion failure.
 *
 * @param hub  asynchronous event hub
 * @param ctx  the context passed to the hub's enqueueing function (can be NULL)
 * @param handler_id  the event handler ID to register with.
 *                    To be used as a parameter to
 *                    am_event_async_subscribe(),
 *                    am_event_async_unsubscribe_all(),
 *                    am_event_async_unsubscribe(),
 *                    am_event_async_unregister()
 *                    Valid range [0, AM_EVT_HANDLERS_NUM_MAX - 1].
 * @param prio  publication priority in [AM_PRIO_MIN, AM_PRIO_MAX].
 *              Higher values receive published events first. Handlers may
 *              share a priority; equal priorities are ordered by ascending ID.
 */
void am_event_async_register_with_id(
    struct am_event_async_hub* hub, void* ctx, int handler_id, int prio
);

/**
 * Unregister event handler by ID.
 *
 * The event handler must be registered with am_event_async_register_with_id()
 * prior to calling this function. The ID is permanently retired until
 * the hub is reinitialized.
 *
 * @param hub         asynchronous event hub
 * @param handler_id  the ID of event handler to unregister.
 *                    The ID provided to am_event_async_register_with_id()
 *                    Passing an invalid event handler ID is a programming error
 *                    and results in an assertion failure.
 */
void am_event_async_unregister(struct am_event_async_hub* hub, int handler_id);

/**
 * Unregister event handler by ID.
 *
 * Same as am_event_async_unregister(), but does not enter or exit
 * the critical section. The caller must hold the event critical section.
 *
 * @param hub         asynchronous event hub
 * @param handler_id  ID of registered event handler
 */
void am_event_async_unregister_unsafe(
    struct am_event_async_hub* hub, int handler_id
);

/**
 * Post event to a specific event handler.
 *
 * This function delivers @p event directly to the event handler identified by
 * @p dest_id.
 *
 * @param hub       asynchronous event hub
 * @param dest_id   destination event handler ID provided to
 *                  am_event_async_register_with_id()
 *                  Passing an invalid event handler ID is a programming error
 *                  and results in an assertion failure.
 * @param event     input event
 * @param policy    event queue posting policy
 * @return true on success, false otherwise
 */
bool am_event_async_post(
    struct am_event_async_hub* hub,
    int dest_id,
    const struct am_event* event,
    struct am_event_queue_policy policy
);

/**
 * Post event to a specific event handler (unsafe version).
 *
 * Same semantics as am_event_async_post(), but the caller must
 * have entered the event critical section before calling this function.
 *
 * @param hub      asynchronous event hub
 * @param dest_id  destination event handler ID
 * @param event    input event
 * @param policy   event queue posting policy
 *
 * @return true on success, false otherwise
 */
bool am_event_async_post_unsafe(
    struct am_event_async_hub* hub,
    int dest_id,
    const struct am_event* event,
    struct am_event_queue_policy policy
);

/**
 * Publish event to subscribed event handlers.
 *
 * This function delivers @p event to all event handlers subscribed to the
 * event ID carried by @p event, in descending publication priority order.
 * Handlers of equal priority are visited in ascending handler ID order.
 *
 * Subscribers and publication order are captured together at the beginning
 * of publication. A handler unregistered during publication is skipped.
 * New registrations and subscription changes after the snapshot do not
 * affect that publication. Each delivery uses a separate critical section.
 *
 * @param hub           asynchronous event hub
 * @param event         input event
 * @param policy        event queue posting policy
 * @return true if no attempted delivery failed, false otherwise
 */
bool am_event_async_publish(
    struct am_event_async_hub* hub,
    const struct am_event* event,
    struct am_event_queue_policy policy
);

#ifdef __cplusplus
}
#endif

#endif /* AM_EVENT_ASYNC_H_INCLUDED */
