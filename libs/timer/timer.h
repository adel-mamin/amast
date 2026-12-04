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
 * Timer API declaration.
 */

#ifndef AM_TIMER_H_INCLUDED
#define AM_TIMER_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#include "common/alignment.h"
#include "event/event_common.h"
#include "dlist/dlist.h"

/** Timer configuration. */
struct am_timer_cfg {
    /** Enter critical section. */
    void (*crit_enter)(void);
    /** Exit critical section. */
    void (*crit_exit)(void);
};

/** Timer state. */
struct am_timer {
    /** Armed timer event lists. Their roles alternate on each tick. */
    struct am_dlist events[2];
    /** Timer configuration. */
    struct am_timer_cfg cfg;
    /** Index of list for the next tick. */
    uint8_t next : 1;
    /** Tick processing in progress. */
    uint8_t ticking : 1;
    /** Safety net to catch a missing am_timer_init() call. */
    uint8_t init_called : 1;
};

/** Timer event. */
struct am_timer_event {
    /** Event descriptor. */
    struct am_event event;
    /** To link timer events together. */
    struct am_dlist_item item;
    /** The timer event owner, or NULL if disarmed. */
    struct am_timer* owner;
    /** The timer event is sent after this many ticks. */
    uint32_t oneshot_ticks;
    /** The timer event is re-sent after this many ticks. */
    uint32_t interval_ticks;
};

/** Time event with context. */
struct am_timer_event_x {
    /** Base event structure. */
    struct am_timer_event event;
    /** Event specific context. */
    void* ctx;
};

/** To use with AM_ALIGNOF() macro. */
typedef struct am_timer_event am_timer_event_t;

/** To use with AM_ALIGNOF() macro. */
AM_ALIGNOF_DEFINE(am_timer_event_t);

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Timer state initialization.
 *
 * Both critical section callbacks must be either NULL or non-NULL.
 * If @p cfg is NULL or both callbacks are NULL, no internal
 * synchronization is performed.
 *
 * Provide the callbacks if the timer is accessed concurrently without
 * external synchronization. The configuration is copied by the timer.
 *
 * Do not copy or move an initialized timer or an armed timer event.
 * Reinitialize a timer only when it is empty and no users are active.
 *
 * @param timer  the timer state
 * @param cfg    the timer configuration or NULL
 */
void am_timer_init(struct am_timer* timer, const struct am_timer_cfg* cfg);

/**
 * Timer event constructor.
 *
 * @param id  the event ID
 *
 * @return the constructed event
 */
static inline struct am_timer_event am_timer_event_create(uint16_t id) {
    return (struct am_timer_event){.event = {.id = id}};
}

/**
 * Extended timer event constructor.
 *
 * @param id   the event ID
 * @param ctx  the event context
 *
 * @return the constructed event
 */
static inline struct am_timer_event_x am_timer_event_create_x(
    uint16_t id, void* ctx
) {
    struct am_timer_event_x e = {0};
    e.event.event.id = id;
    e.ctx = ctx;
    return e;
}

/**
 * Handle timer tick.
 *
 * The expiration handler is called with the timer critical section
 * entered, after the timer event state has been updated.
 * The handler may temporarily exit the critical section, but must
 * reenter it before returning. While the critical section is entered,
 * the handler must not enter it again or call blocking operations.
 * If the handler retains the critical section throughout delivery,
 * expiration and delivery are atomic with respect to am_timer_arm()
 * and am_timer_disarm(). If it exits the critical section, delivery
 * may occur after the timer event has been disarmed.
 *
 * The handler must complete delivery before returning. The caller must
 * ensure that the event storage and delivery context remain valid
 * throughout the handler, including any unlocked portion. Do not
 * reinitialize or modify event data still used by delivery or recipients.
 * When no synchronization callbacks are configured, no lock is held.
 *
 * The critical section is released between timer events.
 * Events armed or rearmed after tick processing starts are first
 * decremented on the next tick. Each event is decremented at most once
 * per tick. Calls for the same timer must not overlap or be recursive.
 *
 * @param timer    the timer state
 * @param proc_cb  expired timer event handler (must not be NULL)
 * @param ctx      expired timer event handler context
 */
void am_timer_tick(
    struct am_timer* timer,
    void (*proc_cb)(void* ctx, struct am_timer_event* event),
    void* ctx
);

/**
 * Arm timer event.
 *
 * It is fine to arm an already armed timer event. Rearming restarts
 * the delay and places the event at the end of the next-tick list.
 * The event must not be armed in another timer.
 *
 * @param timer     the timer state
 * @param event     the timer event
 * @param ticks     number of ticks before the event fires, in [0, 2^32[.
 *                  Zero is normalized to one.
 * @param interval  number of ticks between subsequent expirations,
 *                  in [0, 2^32[. Zero selects one-shot operation.
 */
void am_timer_arm(
    struct am_timer* timer,
    struct am_timer_event* event,
    uint32_t ticks,
    uint32_t interval
);

/**
 * Arm one-shot timer event.
 *
 * Equivalent to calling am_timer_arm() with zero interval.
 *
 * @param timer  the timer
 * @param event  the timer event to arm
 * @param ticks  number of ticks until the event expires
 */
static inline void am_timer_arm_once(
    struct am_timer* timer, struct am_timer_event* event, uint32_t ticks
) {
    am_timer_arm(timer, event, ticks, /*interval=*/0);
}

/**
 * Disarm timer event.
 *
 * Removes the event from the timer synchronously in constant time.
 * No further expiration from the cancelled arming can occur. If the
 * expiration handler temporarily exits the critical section, an expiration
 * already in progress may still be delivered after this call returns.
 * It is fine to disarm an already disarmed event.
 * The event must not be armed in another timer.
 *
 * Previously delivered events are not removed from destination queues.
 * Before reusing or releasing the event storage, ensure that no other
 * context can rearm it and that all in-flight handlers and queued event
 * references have been released.
 *
 * @param timer  the timer state
 * @param event  the timer event
 *
 * @retval true   the timer event was armed
 * @retval false  the timer event was not armed
 */
bool am_timer_disarm(struct am_timer* timer, struct am_timer_event* event);

/**
 * Check if timer event is armed.
 *
 * @param timer  the timer state
 * @param event  the timer event
 *
 * @retval true   the timer event is armed
 * @retval false  the timer event is not armed
 */
bool am_timer_is_armed(
    const struct am_timer* timer, const struct am_timer_event* event
);

/**
 * Check if timer state has armed timer events.
 *
 * The function is to be called from a critical section if the timer
 * is accessed concurrently. It does not enter a critical section itself.
 * The function reports armed events only, not in-flight deliveries.
 * Can be used just before entering low power mode.
 *
 * @param timer  the timer state
 *
 * @retval true   the timer state has no armed timer events
 * @retval false  the timer state has armed timer events
 */
bool am_timer_is_empty_unsafe(const struct am_timer* timer);

/**
 * Get number of ticks till timer event is sent.
 *
 * @param timer  the timer state
 * @param event  the timer event
 *
 * @return remaining ticks or zero if the event is not armed
 */
uint32_t am_timer_get_ticks(
    const struct am_timer* timer, const struct am_timer_event* event
);

#ifdef __cplusplus
}
#endif

#endif /* AM_TIMER_H_INCLUDED */
