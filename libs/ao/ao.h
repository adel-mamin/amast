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
 * Active Object (AO) API declaration.
 */

#ifndef AM_AO_H_INCLUDED
#define AM_AO_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#include "common/macros.h"
#include "event/event_common.h"
#include "event/event_queue.h"
#include "event/event_async.h"
#include "pal/pal.h"
#include "fsm/fsm.h"
#include "hsm/hsm.h"
#include "timer/timer.h"

#ifndef AM_AO_NUM_MAX
/** Maximum number of simultaneously started active objects. */
#define AM_AO_NUM_MAX 64
#endif

AM_ASSERT_STATIC(AM_AO_NUM_MAX > 0);
AM_ASSERT_STATIC(AM_AO_NUM_MAX <= AM_TASK_NUM_MAX);
AM_ASSERT_STATIC(AM_AO_NUM_MAX <= AM_EVT_HANDLERS_NUM_MAX);
AM_ASSERT_STATIC(AM_AO_NUM_MAX <= UINT8_MAX);
AM_ASSERT_STATIC(AM_PRIO_MAX < AM_EVT_HANDLERS_NUM_MAX);
AM_ASSERT_STATIC(AM_PRIO_MAX < 64);

/** AO priorities. */
struct am_ao_prio {
    /**
     * Define the priority of active object.
     * Used by AO library. Valid range [#AM_PRIO_MIN, #AM_PRIO_MAX].
     * Use #AM_PRIO_INVALID for invalid priority.
     * Must be unique among started active objects until termination is
     * complete. Determines cooperative scheduling and publication delivery
     * order. The larger the value - the higher is the priority.
     */
    unsigned ao : 8;
    /**
     * Define the priority of the task, which runs active object.
     * Used by PAL library. Valid range [#AM_PRIO_MIN, #AM_PRIO_MAX].
     * Use #AM_PRIO_INVALID for invalid priority.
     * More than one active object may have same task priority.
     * Only used by preemptive port of active objects.
     * The larger the value - the higher is the priority.
     */
    unsigned task : 8;
};

/** The active object. */
struct am_ao {
    /** user init event handler */
    void (*user_init_handler)(void* ctx, const struct am_event* event);
    /** user event handler */
    void (*user_event_handler)(void* ctx, const struct am_event* event);
    /** User deinitialization handler. */
    void (*user_deinit_handler)(void* ctx);

    void* ctx;                         /**< the event handler context */
    const char* name;                  /**< human readable name of AO */
    struct am_event_queue event_queue; /**< event queue */
    uint16_t last_event;               /**< last processed event */
    /** AO priority */
    struct am_ao_prio prio;
    uint8_t index; /**< internal AO registry index */
    int task_id;   /**< task handle */
    /**
     * Init event. Can be NULL.
     *
     * The event is not freed by the active object library.
     * The caller must keep the event valid until the active
     * object's initialization handler has completed.
     *
     * In preemptive mode, the initialization handler may
     * execute after am_ao_start() returns.
     */
    const struct am_event* init_event;
    /** safety net to catch missing am_ao_init() call */
    bool init_called;
    /** am_ao_start() call was made for the AO */
    bool running;
    /** am_ao_stop() call was made for the AO */
    bool stop_requested;
};

/** Active object library state configuration. */
struct am_ao_global_cfg {
    /**
     * Callback to enter low power mode.
     *
     * The callback is called with critical section being entered
     * by calling am_ao_global_cfg::crit_enter() to allow
     * for race condition free transition to low power mode(s).
     * The am_ao_global_cfg::crit_exit() is called by the library after
     * the callback is returned.
     *
     * Do not post or publish events from this callback.
     *
     * Please read the article called
     * "Use an MCU's low-power modes in foreground/background systems"
     * by Miro Samek for more information about the reasoning of the approach.
     */
    void (*on_idle)(void);

    /** Callback to enter critical section. */
    void (*crit_enter)(void);
    /** Callback to exit critical section. */
    void (*crit_exit)(void);

    /** Asynchronous event hub configuration */
    struct am_event_async_cfg async;
};

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Publish @p event to all subscribed active objects except the given one
 * (eXtended version).
 *
 * The @p event is delivered to event queues of all the active objects,
 * which are subscribed to the @p event excluding the specified AO.
 * The @p event is then handled asynchronously by the active objects.
 *
 * Might be useful, if the AO publishing the @p event does not want
 * the library to route the same event back to this AO.
 *
 * Application might observe changed order of events after the publishing.
 * This change of order might happen, if the publishing is from low-priority
 * active object, which then will get immediately preempted by higher-priority
 * subscribers. This might or might not matter to your application.
 *
 * Use am_ao_subscribe() to subscribe an active object to an event.
 * Use am_ao_unsubscribe() to unsubscribe it from the event
 * or am_ao_unsubscribe_all() to unsubscribe it from all events.
 *
 * Guarantees availability of @p margin free slots in destination event queues
 * after the @p event was delivered to subscribed active objects.
 *
 * If any active object cannot accommodate the @p event,
 * then the function skips the @p event delivery to the active object.
 *
 * If your application is not prepared for loosing the @p event,
 * then use am_ao_publish_exclude() function instead.
 *
 * Internally the @p event is pushed to subscribed active object event queues
 * using am_event_queue_push_back() function.
 *
 * Tries to free the @p event synchronously, if it was not delivered
 * to any subscriber.
 *
 * The library takes care of freeing the @p event once all
 * subscribed active objects handled it.
 * This is done asynchronously after this function returns.
 *
 * Statically allocated events, i.e. the events for which
 * am_event_is_static() returns true, are never freed.
 *
 * The function is fast, thread safe and usable from
 * interrupt service routines (ISR).
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param event   the event to publish
 * @param ao      do not post the event to this active object even
 *                if it is subscribed to the event.
 *                If set to NULL, the API behaves same way as
 *                am_ao_publish_x()
 * @param margin  the number of free event queue slots to be available in each
 *                subscribed active object after the event is pushed
 *                to their event queues
 *
 * @retval true   the event was delivered to all subscribed active objects
 *                except the active object @p ao
 * @retval false  at least one delivery of the event has failed
 */
bool am_ao_publish_exclude_x(
    const struct am_event* event, const struct am_ao* ao, int margin
);

/**
 * Publish @p event to all subscribed active objects except the given one.
 *
 * Same as am_ao_publish_exclude_x() except this function
 * crashes with assert, if it fails delivering the @p event to at
 * least one subscribed active object.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param event  the event to publish
 * @param ao     do not post the event to this active object even
 *               if it is subscribed to the event.
 *               If set to NULL, the API behaves same way as
 *               am_ao_publish().
 */
void am_ao_publish_exclude(
    const struct am_event* event, const struct am_ao* ao
);

/**
 * Publish @p event to all subscribed active objects (eXtended version).
 *
 * The @p event is delivered to event queues of all the active objects,
 * which are subscribed to the @p event including the AO publishing
 * the @p event.
 * The @p event is then handled asynchronously by the active objects.
 *
 * Application might observe changed order of events after the publishing.
 * This change of order might happen, if the publishing is from low-priority
 * active object, which then will get immediately preempted by higher-priority
 * subscribers. This might or might not matter to your application.
 *
 * Use am_ao_subscribe() to subscribe an active object to an event.
 * Use am_ao_unsubscribe() to unsubscribe it from the event.
 * or am_ao_unsubscribe_all() to unsubscribe it from all events.
 *
 * Guarantees availability of @p margin free slots in destination event queues
 * after the @p event was delivered to subscribed active objects.
 *
 * If any active object cannot accommodate the @p event, then the function skips
 * the @p event delivery to the active object.
 *
 * If your application is not prepared for loosing the @p event,
 * then use am_ao_publish() function instead.
 *
 * Internally the @p event is pushed to subscribed active object event queues
 * using am_event_queue_push_back() function.
 *
 * Tries to free the event synchronously, if it was not delivered
 * to any subscriber.
 *
 * The library takes care of freeing the @p event once all
 * subscribed active objects handled it.
 * This is done asynchronously after this function returns.
 *
 * Statically allocated events, i.e. the events for which am_event_is_static()
 * returns true, are never freed.
 *
 * The function is fast, thread safe and usable from
 * interrupt service routines (ISR).
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * The subscriber list is captured at the beginning of publication.
 *
 * Subscribers that are unregistered or replaced during publication
 * may be skipped. Subscribers added after the list is captured
 * do not receive the event.
 *
 * @param event   the event to publish
 * @param margin  the number of free event queue slots to be available in each
 *                subscribed active object after the event is pushed
 *                to their event queues
 *
 * @retval true   no attempted event delivery failed
 * @retval false  at least one attempted event delivery failed
 */
bool am_ao_publish_x(const struct am_event* event, int margin);

/**
 * Publish @p event to all subscribed active objects.
 *
 * Same as am_ao_publish_x() except this function
 * crashes with assert, if it fails delivering the @p event to at
 * least one subscribed active object.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param event  the event to publish
 */
void am_ao_publish(const struct am_event* event);

/**
 * Post @p event to the back of active object's event queue (eXtended version).
 *
 * The @p event is then handled asynchronously by the active object.
 *
 * Guarantees availability of @p margin free slots in destination event queue
 * after the @p event was delivered to the active object.
 *
 * Tries to free the @p event synchronously, if it was not posted.
 *
 * The library takes care of freeing the @p event once the
 * active object handled the @p event.
 * This is done asynchronously after this function returns.
 *
 * Statically allocated events, i.e. events for which am_event_is_static()
 * returns true are never freed.
 *
 * The function is fast, thread safe and usable from
 * interrupt service routines (ISR).
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * The caller must ensure that the recipient active object
 * has registered its asynchronous event handler and remains
 * registered throughout the call.
 *
 * Posting to an active object that has not started or has
 * already terminated is a programming error.
 *
 * The caller must synchronize direct event producers with
 * active object termination.
 *
 * @param ao      the event is posted to this active object
 * @param event   the event to post
 * @param margin  the number of free event queue slots to be available
 *                after event was posted
 *
 * @retval true   the event was posted
 * @retval false  the event was not posted
 */
bool am_ao_post_fifo_x(
    struct am_ao* ao, const struct am_event* event, int margin
);

/**
 * Post @p event to the back of active object's event queue.
 *
 * Same as am_ao_post_fifo_x() except this function
 * crashes with assert, if it fails delivering the @p event to the active
 * object.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param ao     the event is posted to this active object
 * @param event  the event to post
 */
void am_ao_post_fifo(struct am_ao* ao, const struct am_event* event);

/**
 * Post @p event to the front of AO event queue (eXtended version).
 *
 * The @p event is then handled asynchronously by the active object.
 *
 * If active object's event queue is full and @p margin is >0,
 * then the function fails gracefully.
 *
 * Tries to free the @p event synchronously, if it was not posted.
 *
 * The library takes care of freeing the @p event once the
 * active object handled the @p event.
 * This is done asynchronously after this function returns.
 *
 * Statically allocated events, i.e. events for which am_event_is_static()
 * returns true, are never freed.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * The caller must ensure that the recipient active object
 * has registered its asynchronous event handler and remains
 * registered throughout the call.
 *
 * Posting to an active object that has not started or has
 * already terminated is a programming error.
 *
 * The caller must synchronize direct event producers with
 * active object termination.
 *
 * @param ao      the event is posted to this active object
 * @param event   the event to post
 * @param margin  the number of free event queue slots to be available
 *                after event was posted
 *
 * @retval true   the event was posted
 * @retval false  the event was not posted
 */
bool am_ao_post_lifo_x(
    struct am_ao* ao, const struct am_event* event, int margin
);

/**
 * Post @p event to the front of active object's event queue.
 *
 * Same as am_ao_post_lifo_x() except this function
 * crashes with assert, if it fails delivering the @p event to the active
 * object.
 *
 * There are limitations to what application code can do with the event after
 * calling this function. Please consult the
 * <a href="https://amast.readthedocs.io/event.html">Event Ownership Diagram</a>
 * to understand the limitations.
 *
 * @param ao     the event is posted to this active object
 * @param event  the event to post
 */
void am_ao_post_lifo(struct am_ao* ao, const struct am_event* event);

/**
 * Active object initialization.
 *
 * @param ao              the active object to initialize
 * @param init_handler    the init event handler
 *                        The init event handler is run once on the start of
 *                        the active object, when the event queue is already
 *                        initialized. The init event handler can post events
 *                        to itself. The event queues of other active objects
 *                        are not guaranteed to be initialized when the init
 *                        event handler is called. Therefore the init event
 *                        handler is not allowed to post/publish events
 *                        to other active objects.
 * @param event_handler   the event handler
 * @param deinit_handler  the deinitialization handler or NULL
 *                        Called in the active object's execution context
 *                        after its final run-to-completion step and before
 *                        its event queue is deinitialized.
 * @param ctx             the event handler context
 */
void am_ao_init(
    struct am_ao* ao,
    void (*init_handler)(void* ctx, const struct am_event* event),
    void (*event_handler)(void* ctx, const struct am_event* event),
    void (*deinit_handler)(void* ctx),
    void* ctx
);

/**
 * Initialize active object with finite state machine (FSM).
 *
 * The @p fsm must be initialized with am_fsm_init before
 * calling this function.
 *
 * The FSM is started by the active object library when the
 * active object starts. All events received by the active
 * object are dispatched to the FSM.
 *
 * The FSM is automatically deinitialized using am_fsm_deinit
 * during active object termination, before its event queue
 * is deinitialized.
 *
 * The @p fsm must remain valid for the lifetime of the active object.
 *
 * See am_ao_init() for the initialization restrictions.
 *
 * @param ao   the active object to initialize
 * @param fsm  the finite state machine
 */
static inline void am_ao_init_fsm(struct am_ao* ao, struct am_fsm* fsm) {
    am_ao_init(ao, am_fsm_start_cb, am_fsm_dispatch_cb, am_fsm_deinit_cb, fsm);
}

/**
 * Initialize active object with hierarchical state machine (HSM).
 *
 * The @p hsm must be initialized with am_hsm_init before
 * calling this function.
 *
 * The HSM is started by the active object library when the
 * active object starts. All events received by the active
 * object are dispatched to the HSM.
 *
 * The HSM is automatically deinitialized using am_hsm_deinit
 * during active object termination, before its event queue
 * is deinitialized.
 *
 * The @p hsm must remain valid for the lifetime of the active object.
 *
 * See am_ao_init() for the initialization restrictions.
 *
 * @param ao   the active object to initialize
 * @param hsm  the hierarchical state machine
 */
static inline void am_ao_init_hsm(struct am_ao* ao, struct am_hsm* hsm) {
    am_ao_init(ao, am_hsm_start_cb, am_hsm_dispatch_cb, am_hsm_deinit_cb, hsm);
}

/** AO configuration */
struct am_ao_cfg {
    /**
     * Human readable name of active object.
     * Not copied. Must remain valid after the call.
     * Can be NULL.
     */
    const char* name;
    /** Priority */
    struct am_ao_prio prio;
    /** The active object's event queue. */
    const struct am_event** queue;
    /** The event queue size [sizeof(struct am_event *)]. */
    int queue_size;
    /** The active object stack. */
    void* stack;
    /** The stack size [bytes]. */
    int stack_size;
    /**
     * Init event. Can be NULL.
     * The event is not freed. The caller is responsible
     * for freeing the event after the call.
     */
    const struct am_event* init_event;
};

/**
 * Start active object.
 *
 * Starts managing the active object as part of application.
 *
 * The safest is to start active objects in the order of their priority,
 * beginning from the lowest priority active objects because they tend
 * to have bigger event queues.
 *
 * @param ao   the active object to start
 * @param cfg  AO configuration
 */
void am_ao_start(struct am_ao* ao, struct am_ao_cfg* cfg);

/**
 * Request active object termination.
 *
 * Can only be called by the active object itself.
 *
 * The active object is stopped after the current run-to-completion
 * step is completed. No further events are dispatched to the active
 * object after that step.
 *
 * The deinitialization handler, if provided, is called in the
 * active object's execution context.
 *
 * The active object is then unsubscribed from all events,
 * its pending events are released and its event queue is
 * deinitialized.
 *
 * @param ao  the active object to stop
 */
void am_ao_stop(struct am_ao* ao);

/**
 * Active object library state initialization.
 *
 * @param cfg  active object library configuration
 *             The active object library makes an internal copy of
 *             the configuration. Must be not NULL.
 */
void am_ao_global_init(const struct am_ao_global_cfg* cfg);

/**
 * Active object library state de-initialization.
 */
void am_ao_global_deinit(void);

/**
 * Subscribe active object to @p event ID.
 *
 * The @p event ID must be greater than or equal to #AM_EVT_USER.
 *
 * The difference between @p event and #AM_EVT_USER is used as
 * an index into the array of subscription lists configured through
 * am_event_async_cfg::subscriptions. The index must be smaller
 * than am_event_async_cfg::subscription_count.
 *
 * @param ao     active object to subscribe
 * @param event  the event ID to subscribe to
 */
void am_ao_subscribe(const struct am_ao* ao, uint16_t event);

/**
 * Unsubscribe active object from @p event ID.
 *
 * The same event ID restrictions as for am_ao_subscribe() apply.
 *
 * Unsubscribing does not remove events already posted to the
 * active object's event queue.
 *
 * A publication already in progress may still deliver the event
 * after this function returns.
 *
 * @param ao     active object to unsubscribe
 * @param event  the event ID to unsubscribe from
 */
void am_ao_unsubscribe(const struct am_ao* ao, uint16_t event);

/**
 * Unsubscribe active object from all events.
 *
 * @param ao  active object to unsubscribe
 */
void am_ao_unsubscribe_all(const struct am_ao* ao);

/**
 * Execute one cooperative active object scheduling step.
 *
 * Dispatches at most one event from the highest priority active
 * object with pending events.
 *
 * If no events are pending, calls am_ao_global_cfg::on_idle(),
 * if configured, with the critical section entered.
 *
 * The function is only available in cooperative mode.
 *
 * @retval true   an event was dispatched
 * @retval false  no event was dispatched
 */
bool am_ao_step(void);

/**
 * Run active objects until all active objects are stopped.
 *
 * Waits for completion of PAL task initialization and releases
 * tasks waiting on the initialization barrier, even if no active
 * objects have been started.
 *
 * In cooperative mode, repeatedly calls am_ao_step() until
 * all active objects are stopped.
 *
 * In preemptive mode, blocks until all active objects are stopped.
 *
 * The function is available in both cooperative and preemptive modes.
 */
void am_ao_run(void);

/**
 * Check if active object event queue is empty.
 *
 * Used for debugging.
 *
 * @param ao  check the event queue of this active object
 *
 * @retval true   the queue is empty
 * @retval false  the queue is not empty
 */
bool am_ao_event_queue_is_empty(struct am_ao* ao);

/**
 * Log the content of the first @p num events in each event queue of every AO.
 *
 * Only suitable for crash handlers to log the state of event queues of all AOs.
 *
 * Not thread safe.
 *
 * @param num  the number of events to log. Use -1 to log all events.
 * @param log  the logging callback
 */
void am_ao_crash_dump_event_queues_unsafe(
    int num,
    void (*log)(
        const char* name, int i, int len, int cap, const struct am_event* event
    )
);

/**
 * Log last event of every active object.
 *
 * Used for debugging. The caller must prevent concurrent active object
 * start and stop operations and keep the active objects valid.
 *
 * @param log  the logging callback
 */
void am_ao_log_last_events(void (*log)(const char* name, uint16_t event));

/**
 * Get number of started active objects.
 *
 * Includes active objects undergoing initialization or termination.
 * An active object is counted until its termination is complete,
 * including deinitialization of its event queue.
 *
 * Thread safe.
 *
 * @return the number of started but not yet terminated active objects
 */
int am_ao_get_count(void);

/**
 * Get active object own priority level.
 *
 * Call from the active object context with the critical section exited.
 *
 * @return the priority level
 */
int am_ao_get_own_prio(void);

/**
 * Make active object priority.
 *
 * Sets both active object and task priorities to @p prio.
 *
 * @param prio  the priority in range [#AM_PRIO_MIN, #AM_PRIO_MAX]
 * or #AM_PRIO_INVALID
 *
 * @return active object priority
 */
static inline struct am_ao_prio am_ao_prio_make(int prio) {
    AM_ASSERT(
        ((prio >= AM_PRIO_MIN) && (prio <= AM_PRIO_MAX)) ||
        (prio == AM_PRIO_INVALID)
    );
    return (struct am_ao_prio){.ao = (uint8_t)prio, .task = (uint8_t)prio};
}

/**
 * Check if active object priority is valid.
 *
 * @param prio  the active object priority
 *
 * @retval true   the priority is valid
 * @retval false  the priority is invalid
 */
static inline bool am_ao_prio_is_valid(struct am_ao_prio prio) {
    return (prio.ao <= AM_PRIO_MAX) && (prio.task <= AM_PRIO_MAX);
}

/**
 * Process timer tick and deliver expired timer events.
 *
 * The timer must use the same critical section callbacks as the
 * active object library. The caller must not hold that critical section.
 *
 * All timer events armed in the timer must be of type
 * struct am_timer_event_x. The context pointer of each timer event
 * must point to the recipient active object or be NULL.
 *
 * If the context pointer is not NULL, the expired timer event is
 * posted to the recipient active object with the critical section
 * entered. Expiration and delivery are atomic with respect to
 * am_timer_disarm().
 *
 * Private timer events must be disarmed before their recipient
 * active object is unregistered. This can be done in the active
 * object's deinitialization handler.
 *
 * If the timer event's context pointer is NULL, the critical section is
 * temporarily exited and the event is published using am_ao_publish(). An
 * expiration already in progress may be published after the timer event is
 * disarmed.
 *
 * Disarming a timer event does not remove it from event queues.
 *
 * Keep the timer event storage and delivery context valid until all
 * in-flight deliveries and queued event processing have completed.
 *
 * @param timer  the timer
 */
void am_ao_timer_tick(struct am_timer* timer);

/**
 * Callback version of am_ao_timer_tick().
 *
 * The function can be used as a ticker callback.
 *
 * @param param  pointer to struct am_timer
 */
static inline void am_ao_timer_tick_cb(void* param) { am_ao_timer_tick(param); }

#ifdef __cplusplus
}
#endif

#endif /* AM_AO_H_INCLUDED */
