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
 * Timer API implementation.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "common/macros.h"
#include "dlist/dlist.h"
#include "timer/timer.h"

static void timer_crit_stub(void) {}

void am_timer_init(struct am_timer* timer, const struct am_timer_cfg* cfg) {
    AM_ASSERT(timer);

    memset(timer, 0, sizeof(*timer));
    if (cfg) {
        AM_ASSERT((cfg->crit_enter == NULL) == (cfg->crit_exit == NULL));
        timer->cfg = *cfg;
    }
    if (!timer->cfg.crit_enter) {
        timer->cfg.crit_enter = timer_crit_stub;
        timer->cfg.crit_exit = timer_crit_stub;
    }
    am_dlist_init(&timer->events[0]);
    am_dlist_init(&timer->events[1]);
    timer->init_called = 1;
}

void am_timer_arm(
    struct am_timer* timer,
    struct am_timer_event* event,
    uint32_t ticks,
    uint32_t interval
) {
    AM_ASSERT(timer);
    AM_ASSERT(event);
    AM_ASSERT(timer->init_called);

    timer->cfg.crit_enter();

    AM_ASSERT(!event->owner || event->owner == timer);

    if (event->owner) {
        am_dlist_pop(&event->item);
    } else {
        AM_ASSERT(!am_dlist_item_is_linked(&event->item));
    }
    event->owner = timer;
    event->oneshot_ticks = AM_MAX(ticks, 1U);
    event->interval_ticks = interval;
    am_dlist_push_back(&timer->events[timer->next], &event->item);

    timer->cfg.crit_exit();
}

bool am_timer_disarm(struct am_timer* timer, struct am_timer_event* event) {
    AM_ASSERT(timer);
    AM_ASSERT(event);
    AM_ASSERT(timer->init_called);

    timer->cfg.crit_enter();

    AM_ASSERT(!event->owner || event->owner == timer);

    bool was_armed = event->owner == timer;
    if (was_armed) {
        am_dlist_pop(&event->item);
        event->owner = NULL;
        event->oneshot_ticks = 0;
        event->interval_ticks = 0;
    }

    timer->cfg.crit_exit();

    return was_armed;
}

bool am_timer_is_armed(
    const struct am_timer* timer, const struct am_timer_event* event
) {
    AM_ASSERT(timer);
    AM_ASSERT(event);
    AM_ASSERT(timer->init_called);

    timer->cfg.crit_enter();

    AM_ASSERT(!event->owner || event->owner == timer);
    bool armed = event->owner == timer;

    timer->cfg.crit_exit();

    return armed;
}

void am_timer_tick(
    struct am_timer* timer,
    void (*proc_cb)(void* ctx, struct am_timer_event* event),
    void* ctx
) {
    AM_ASSERT(timer);
    AM_ASSERT(proc_cb);
    AM_ASSERT(timer->init_called);

    timer->cfg.crit_enter();

    AM_ASSERT(!timer->ticking);
    timer->ticking = 1;

    /* Swap list roles without copying their self-referencing sentinels. */
    struct am_dlist* current = &timer->events[timer->next];
    timer->next ^= 1U;
    struct am_dlist* next = &timer->events[timer->next];
    AM_ASSERT(am_dlist_is_empty(next));
    timer->cfg.crit_exit();

    for (;;) {
        timer->cfg.crit_enter();
        struct am_dlist_item* item = am_dlist_pop_front(current);
        if (!item) {
            timer->ticking = 0;
            timer->cfg.crit_exit();
            break;
        }
        struct am_timer_event* event =
            AM_CONTAINER_OF(item, struct am_timer_event, item);
        AM_ASSERT(event->owner == timer);
        AM_ASSERT(event->oneshot_ticks > 0);

        bool expired = (--event->oneshot_ticks == 0);
        if (expired) {
            event->oneshot_ticks = event->interval_ticks;
        }
        if (event->oneshot_ticks) {
            am_dlist_push_back(next, item);
        } else {
            event->owner = NULL;
        }
        if (expired) {
            /* The callback may temporarily release the lock. The event
             * must not be accessed again after the callback returns. */
            proc_cb(ctx, event);
        }
        timer->cfg.crit_exit();
    }
}

bool am_timer_is_empty_unsafe(const struct am_timer* timer) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);

    return am_dlist_is_empty(&timer->events[0]) &&
           am_dlist_is_empty(&timer->events[1]);
}

uint32_t am_timer_get_ticks(
    const struct am_timer* timer, const struct am_timer_event* event
) {
    AM_ASSERT(timer);
    AM_ASSERT(event);
    AM_ASSERT(timer->init_called);

    timer->cfg.crit_enter();

    AM_ASSERT(!event->owner || event->owner == timer);
    uint32_t ticks = event->owner == timer ? event->oneshot_ticks : 0;

    timer->cfg.crit_exit();

    return ticks;
}

/**
 * Extended timer event constructor.
 *
 * @param id   the event ID
 * @param ctx  the event context
 *
 * @return the constructed event
 */
struct am_timer_event_x am_timer_event_create_x(uint16_t id, void* ctx) {
    struct am_timer_event_x e = {0};
    e.event.event.id = id;
    e.ctx = ctx;
    return e;
}
