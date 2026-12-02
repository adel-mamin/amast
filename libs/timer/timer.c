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
#include <string.h>
#include <stdint.h>

#include "common/macros.h"
#include "slist/slist.h"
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

    am_slist_init(&timer->events);
    am_slist_init(&timer->events_pend);

    timer->init_called = 1;
}

void am_timer_arm(
    struct am_timer* timer,
    struct am_timer_event* event,
    uint32_t ticks,
    uint32_t interval
) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);
    AM_ASSERT(event);
    AM_ASSERT(interval < UINT32_MAX / 2);

    timer->cfg.crit_enter();

    AM_ASSERT((event->owner == NULL) || (event->owner == timer));

    event->oneshot_ticks = AM_MAX(ticks, 1);
    event->interval_ticks = interval & (uint32_t)0x7FFFFFFF;
    event->disarm_pending = 0;
    event->owner = timer;

    if (!am_slist_item_is_linked(&event->item)) {
        am_slist_push_back(&timer->events_pend, &event->item);
        ++timer->nevents.pend;
    }

    timer->cfg.crit_exit();
}

bool am_timer_disarm(struct am_timer* timer, struct am_timer_event* event) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);
    AM_ASSERT(event);
    AM_ASSERT((event->owner == NULL) || (event->owner == timer));

    timer->cfg.crit_enter();

    bool was_armed = (event->owner == timer) && !event->disarm_pending;
    if (event->owner == timer) {
        event->oneshot_ticks = event->interval_ticks = 0;
        event->disarm_pending = 1;
    }

    timer->cfg.crit_exit();

    return was_armed;
}

bool am_timer_is_armed(
    const struct am_timer* timer, const struct am_timer_event* event
) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);
    AM_ASSERT(event);
    AM_ASSERT((event->owner == NULL) || (event->owner == timer));

    timer->cfg.crit_enter();

    bool is_linked = am_slist_item_is_linked(&event->item);
    bool armed = is_linked && (event->owner == timer);
    bool disarm_pending = event->disarm_pending;

    timer->cfg.crit_exit();

    return armed && !disarm_pending;
}

void am_timer_tick_iterator_init(struct am_timer* timer) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);

    am_slist_iterator_init(&timer->events, &timer->it);

    timer->cfg.crit_enter();

    if (!am_slist_is_empty(&timer->events_pend)) {
        am_slist_append(&timer->events, &timer->events_pend);
        timer->nevents.running += timer->nevents.pend;
        timer->nevents.pend = 0;
    }

    timer->cfg.crit_exit();
}

struct am_timer_event* am_timer_tick_iterator_next(struct am_timer* timer) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);

    timer->cfg.crit_enter();

    int nevents = timer->nevents.running;

    struct am_slist_item* p = NULL;
    struct am_timer_event* event = NULL;
    while ((p = am_slist_iterator_next(&timer->it)) != NULL) {
        event = AM_CONTAINER_OF(p, struct am_timer_event, item);

        AM_ASSERT(nevents > 0);
        --nevents;

        if (event->disarm_pending) {
            am_slist_iterator_pop(&timer->it);
            event->disarm_pending = 0;
            event->owner = NULL;
            AM_ASSERT(timer->nevents.running > 0);
            --timer->nevents.running;
            event = NULL;
            continue;
        }

        AM_ASSERT(event->oneshot_ticks);
        --event->oneshot_ticks;
        if (event->oneshot_ticks) {
            event = NULL;
            continue;
        }
        if (event->interval_ticks) {
            event->oneshot_ticks = event->interval_ticks;
        } else {
            am_slist_iterator_pop(&timer->it);
            event->owner = NULL;
            AM_ASSERT(timer->nevents.running > 0);
            --timer->nevents.running;
        }
        break;
    }

    timer->cfg.crit_exit();

    return event;
}

void am_timer_tick(
    struct am_timer* timer,
    void (*timer_event_proc_cb)(void* ctx, struct am_timer_event* event),
    void* ctx
) {
    am_timer_tick_iterator_init(timer);

    struct am_timer_event* fired = NULL;
    while ((fired = am_timer_tick_iterator_next(timer)) != NULL) {
        timer_event_proc_cb(ctx, fired);
    }
}

bool am_timer_is_empty_unsafe(const struct am_timer* timer) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);

    bool empty = am_slist_is_empty(&timer->events);
    bool empty_pend = am_slist_is_empty(&timer->events_pend);

    return empty && empty_pend;
}

uint32_t am_timer_get_ticks(
    const struct am_timer* timer, const struct am_timer_event* event
) {
    AM_ASSERT(timer);
    AM_ASSERT(timer->init_called);
    AM_ASSERT(event);
    AM_ASSERT((event->owner == NULL) || (event->owner == timer));

    timer->cfg.crit_enter();
    uint32_t ticks = (event->owner == timer) ? event->oneshot_ticks : 0;
    timer->cfg.crit_exit();

    return ticks;
}
