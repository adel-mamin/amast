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
#include "slist/slist.h"

/** Timer configuration. */
struct am_timer_cfg {
    /** Enter critical section. */
    void (*crit_enter)(void);

    /** Exit critical section. */
    void (*crit_exit)(void);
};

/** Timer state. */
struct am_timer {
    /** A list of armed timer events. */
    struct am_slist events;
    /**
     * List of armed pending timer events.
     * Each armed timer event is first placed into this list
     * and then moved to the list of armed timers events
     * in next am_timer_tick_iterator_init() call.
     *
     * This is done to limit the armed timer events list operations
     * exclusively to am_timer_tick_iterator_init() call to avoid race
     * conditions between timer event owners the ticker task/ISR.
     */
    struct am_slist events_pend;
    /** number of timer events */
    struct {
        int pend;    /**< armed pending timer events count */
        int running; /**< armed timer events count */
    } nevents;       /**< number of timer events */

    /** Armed events iterator. */
    struct am_slist_iterator it;

    /** Timer configuration. */
    struct am_timer_cfg cfg;

    /** Safety net to catch a missing am_timer_init() call. */
    uint8_t init_called : 1;
};

/** Timer event. */
struct am_timer_event {
    /** event descriptor */
    struct am_event event;

    /** to link timer events together */
    struct am_slist_item item;

    /** the timer event owner */
    struct am_timer* owner;

    /** the timer event is sent after this many ticks */
    uint32_t oneshot_ticks;

    /** the timer event is re-sent after this many ticks */
    uint32_t interval_ticks : 31;

    /**
     * the timer event was disarmed and pending removal from timer event list
     */
    uint32_t disarm_pending : 1;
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
 *
 * If @p cfg is NULL or both callbacks are NULL, no internal
 * synchronization is performed.
 *
 * The critical section callbacks must be provided if the timer
 * state is accessed concurrently without external synchronization.
 *
 * The configuration is not retained by the timer.
 *
 * @param timer  the timer state
 * @param cfg    the timer configuration or NULL
 */
void am_timer_init(struct am_timer* timer, const struct am_timer_cfg* cfg);

/**
 * Timer event constructor.
 *
 * @param id   the event ID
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
 * @param timer    timer state
 * @param proc_cb  expired timer event handler
 * @param ctx      expired timer event handler context
 */
void am_timer_tick(
    struct am_timer* timer,
    void (*proc_cb)(void* ctx, struct am_timer_event* event),
    void* ctx
);

/**
 * Initialize tick iterator.
 *
 * Must be called exactly once every ticks and must precede
 * am_timer_tick_iterator_next() calls.
 *
 * @param timer  timer state
 */
void am_timer_tick_iterator_init(struct am_timer* timer);

/**
 * Iterate tick to next timer event.
 *
 * Must follow am_timer_tick_iterator_init() call.
 *
 * This must be done every tick:
 *
 *   am_timer_tick_iterator_init(timer);
 *   struct am_timer_event* fired = NULL;
 *   while ((fired = am_timer_tick_iterator_next(timer)) != NULL) {
 *       // handle "fired" event here
 *   }
 *
 * @param timer  tick timer events in this timer state
 *
 * @return Fired timer event or NULL.
 */
struct am_timer_event* am_timer_tick_iterator_next(struct am_timer* timer);

/**
 * Arm timer event.
 *
 * It is fine to arm an already armed timer event.
 * The timer event is re-armed in this case.
 *
 * @param timer     the timer state
 * @param event     the timer event
 * @param ticks     number of ticks before the event fires.
 *                  The valid range is [0, 2^32[.
 *                  A value of 0 is normalized to 1, so the event fires on the
 *                  next tick.
 * @param interval  the timer event is to be re-sent in these many ticks
 *                  after the event is sent for the first time.
 *                  The valid range [0, 2^31[. Note that the range
 *                  is two times smaller than the range of the ticks.
 *                  Can be 0, in which case the timer event is one shot.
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
 * The disarmed event is only marked for removal with this function.
 * The actual removal happens on next tick.
 * It is fine to disarm an already disarmed timer event.
 *
 * @param timer   the timer state
 * @param event   the timer event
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
 * Any pending timer events scheduled for removal by am_timer_disarm()
 * but not yet removed will cause this function to return false.
 *
 * The function is to be called from a critical section.
 *
 * Can be used to check if there are any pending timer events
 * just before going to sleep mode while in critical section.
 * As it does not enter critical section internally there is no
 * risk of recursive critical section entry.
 *
 * Please read the article called
 * "Use an MCU's low-power modes in foreground/background systems"
 * by Miro Samek for more information about the reasoning why
 * critical section is not used in the function implementation.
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
 * @return the timer event will be sent in this number of ticks
 */
uint32_t am_timer_get_ticks(
    const struct am_timer* timer, const struct am_timer_event* event
);

#ifdef __cplusplus
}
#endif

#endif /* AM_TIMER_H_INCLUDED */
