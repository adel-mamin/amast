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
 * Timer unit tests.
 */

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "event/event_common.h"
#include "timer/timer.h"

#ifdef NDEBUG
#error Timer tests require assertions to be enabled
#endif

#define EVT_TEST AM_EVT_USER
#define EVT_TEST2 (AM_EVT_USER + 1)
#define EVT_TEST3 (AM_EVT_USER + 2)

struct log {
    uint16_t ids[32];
    size_t count;
};

static bool locked;
static void (*after_unlock)(void);

static void crit_enter(void) {
    assert(!locked);
    locked = true;
}

static void crit_exit(void) {
    assert(locked);
    locked = false;
    if (after_unlock) {
        void (*fn)(void) = after_unlock;
        after_unlock = NULL;
        fn();
    }
}

static void record(void* ctx, struct am_timer_event* event) {
    struct log* log = ctx;
    assert(log->count < sizeof(log->ids) / sizeof(log->ids[0]));
    log->ids[log->count++] = event->event.id;
}

static void record_locked(void* ctx, struct am_timer_event* event) {
    assert(locked);
    record(ctx, event);
}

/*
 * Verify one-shot expiration, cancellation, timer emptiness and
 * normalization of a zero delay to one tick.
 */
static void test_arm(void) {
    struct am_timer timer;
    struct am_timer_event a = am_timer_event_create(EVT_TEST);
    struct am_timer_event b = am_timer_event_create(EVT_TEST2);
    struct log log = {0};
    am_timer_init(&timer, NULL);
    assert(am_timer_is_empty_unsafe(&timer));
    am_timer_tick(&timer, record, &log);
    assert(log.count == 0);
    am_timer_arm_once(&timer, &a, 1);
    am_timer_arm_once(&timer, &b, 1);
    assert(am_timer_is_armed(&timer, &a));
    assert(am_timer_disarm(&timer, &b));
    assert(!am_timer_disarm(&timer, &b));
    assert(!am_timer_is_armed(&timer, &b));
    assert(!am_timer_is_empty_unsafe(&timer));
    am_timer_tick(&timer, record, &log);
    assert(log.count == 1 && log.ids[0] == EVT_TEST);
    assert(am_timer_is_empty_unsafe(&timer));
    assert(!am_timer_is_armed(&timer, &a));
    assert(am_timer_get_ticks(&timer, &a) == 0);
    am_timer_arm_once(&timer, &a, 0);
    assert(am_timer_get_ticks(&timer, &a) == 1);
    am_timer_tick(&timer, record, &log);
    assert(log.count == 2 && log.ids[1] == EVT_TEST);
    am_timer_arm_once(&timer, &b, 1);
    am_timer_tick(&timer, record, &log);
    assert(log.count == 3 && log.ids[2] == EVT_TEST2);
    assert(am_timer_is_empty_unsafe(&timer));
}

/*
 * Verify immediate removal of timers at different list positions and
 * reuse of a disarmed event in another timer without an intervening tick.
 * Also exercise initialization with an empty configuration.
 */
static void test_disarm(void) {
    struct am_timer timer;
    struct am_timer other;
    struct am_timer_event a = am_timer_event_create(EVT_TEST);
    struct am_timer_event b = am_timer_event_create(EVT_TEST2);
    struct am_timer_event c = am_timer_event_create(EVT_TEST3);
    struct log log = {0};
    am_timer_init(&timer, &(struct am_timer_cfg){0});
    am_timer_init(&other, NULL);
    am_timer_arm_once(&timer, &a, 3);
    am_timer_arm_once(&timer, &b, 3);
    am_timer_arm_once(&timer, &c, 3);
    assert(am_timer_disarm(&timer, &b));
    assert(am_timer_disarm(&timer, &a));
    assert(am_timer_disarm(&timer, &c));
    assert(am_timer_is_empty_unsafe(&timer));
    /* Transfer to another timer without an intervening tick. */
    am_timer_arm_once(&other, &b, 1);
    am_timer_tick(&timer, record, &log);
    assert(log.count == 0);
    am_timer_tick(&other, record, &log);
    assert(log.count == 1 && log.ids[0] == EVT_TEST2);
    assert(am_timer_is_empty_unsafe(&other));
}

/*
 * Verify a periodic timer with an initial delay different from its
 * interval, including countdown reload and cancellation.
 */
static void test_periodic(void) {
    struct am_timer timer;
    struct am_timer_event a = am_timer_event_create(EVT_TEST);
    struct log log = {0};
    am_timer_init(&timer, NULL);
    am_timer_arm(&timer, &a, 2, 3);
    for (unsigned tick = 1; tick <= 8; ++tick) {
        am_timer_tick(&timer, record, &log);
        assert(log.count == (tick + 1) / 3);
        assert(am_timer_get_ticks(&timer, &a) == 3 - ((tick + 1) % 3));
    }
    assert(am_timer_disarm(&timer, &a));
    assert(am_timer_is_empty_unsafe(&timer));
    am_timer_tick(&timer, record, &log);
    assert(log.count == 3);
}

/*
 * Verify that rearming replaces the previous delay and interval and
 * moves the event to the end of the delivery order.
 */
static void test_rearm_and_order(void) {
    struct am_timer timer;
    struct am_timer_event a = am_timer_event_create(EVT_TEST);
    struct am_timer_event b = am_timer_event_create(EVT_TEST2);
    struct am_timer_event c = am_timer_event_create(EVT_TEST3);
    struct log log = {0};
    am_timer_init(&timer, NULL);
    am_timer_arm(&timer, &a, 3, 5);
    am_timer_arm_once(&timer, &b, 1);
    am_timer_arm_once(&timer, &c, 1);
    am_timer_arm_once(&timer, &a, 1);
    am_timer_tick(&timer, record, &log);
    assert(log.count == 3);
    assert(
        log.ids[0] == EVT_TEST2 && log.ids[1] == EVT_TEST3 &&
        log.ids[2] == EVT_TEST
    );
    assert(am_timer_is_empty_unsafe(&timer));
}

/*
 * Verify that the maximum uint32_t delay and interval are accepted
 * without truncation and that the periodic countdown reloads correctly.
 */
static void test_large_ticks(void) {
    struct am_timer timer;
    struct am_timer_event a = am_timer_event_create(EVT_TEST);
    struct log log = {0};
    am_timer_init(&timer, NULL);
    am_timer_arm(&timer, &a, UINT32_MAX, UINT32_MAX);
    am_timer_tick(&timer, record, &log);
    assert(log.count == 0);
    assert(am_timer_get_ticks(&timer, &a) == UINT32_MAX - 1);
    am_timer_arm(&timer, &a, 1, UINT32_MAX);
    am_timer_tick(&timer, record, &log);
    assert(log.count == 1);
    assert(am_timer_get_ticks(&timer, &a) == UINT32_MAX);
    assert(am_timer_disarm(&timer, &a));
}

/* Deterministically emulate operations by a second context at lock release.
 * Only the public timer API and its configured callbacks are used. */
static struct am_timer inter_timer;
static struct am_timer_event inter_a, inter_b, inter_c;
static struct log inter_log;

static void change_during_tick(void) {
    assert(!locked);
    assert(am_timer_disarm(&inter_timer, &inter_b));
    am_timer_arm_once(&inter_timer, &inter_a, 1);
    am_timer_arm_once(&inter_timer, &inter_c, 1);
}

/*
 * Verify that disarming an unprocessed event suppresses its expiration
 * and that events armed or rearmed during a tick wait until the next tick.
 */
static void test_change_during_tick(void) {
    am_timer_init(&inter_timer, &(struct am_timer_cfg){crit_enter, crit_exit});
    inter_a = am_timer_event_create(EVT_TEST);
    inter_b = am_timer_event_create(EVT_TEST2);
    inter_c = am_timer_event_create(EVT_TEST3);
    inter_log = (struct log){0};
    am_timer_arm_once(&inter_timer, &inter_a, 1);
    am_timer_arm_once(&inter_timer, &inter_b, 1);
    after_unlock = change_during_tick;
    am_timer_tick(&inter_timer, record_locked, &inter_log);
    assert(inter_log.count == 0);
    assert(!locked && !after_unlock);
    am_timer_tick(&inter_timer, record_locked, &inter_log);
    assert(inter_log.count == 2);
    assert(inter_log.ids[0] == EVT_TEST && inter_log.ids[1] == EVT_TEST3);
    assert(am_timer_is_empty_unsafe(&inter_timer));
}

static void cancel_after_delivery(void) {
    assert(!locked);
    assert(inter_log.count == 1);
    assert(am_timer_disarm(&inter_timer, &inter_a));
    assert(am_timer_disarm(&inter_timer, &inter_b));
    assert(am_timer_is_empty_unsafe(&inter_timer));
}

static void record_and_schedule_cancel(void* ctx, struct am_timer_event* e) {
    record_locked(ctx, e);
    after_unlock = cancel_after_delivery;
}

/*
 * Verify that delivery occurs with the critical section entered and
 * completes before cancellation at the next lock release. Cancellation
 * must prevent both later periodic and not-yet-processed expirations.
 */
static void test_atomic_delivery(void) {
    am_timer_init(&inter_timer, &(struct am_timer_cfg){crit_enter, crit_exit});
    inter_a = am_timer_event_create(EVT_TEST);
    inter_b = am_timer_event_create(EVT_TEST2);
    inter_log = (struct log){0};
    am_timer_arm(&inter_timer, &inter_a, 1, 1);
    am_timer_arm_once(&inter_timer, &inter_b, 1);
    am_timer_tick(&inter_timer, record_and_schedule_cancel, &inter_log);
    assert(inter_log.count == 1 && inter_log.ids[0] == EVT_TEST);
    assert(!locked && !after_unlock);
    am_timer_tick(&inter_timer, record_locked, &inter_log);
    assert(inter_log.count == 1);
}

/* Model publication outside the timer lock. Disarming a periodic event
 * during publication must not cancel the in-flight delivery, but must
 * prevent subsequent expirations. Removing a not-yet-processed event
 * must suppress its expiration in this tick. */
static void cancel_during_publication(void) {
    assert(!locked);
    assert(inter_log.count == 0);
    assert(am_timer_disarm(&inter_timer, &inter_a));
    assert(am_timer_disarm(&inter_timer, &inter_b));
    assert(am_timer_is_empty_unsafe(&inter_timer));
    am_timer_arm_once(&inter_timer, &inter_c, 1);
}

static void record_unlocked(void* ctx, struct am_timer_event* e) {
    assert(locked);
    if (e == &inter_a) {
        after_unlock = cancel_during_publication;
        crit_exit();
        assert(!locked);
        record(ctx, e);
        crit_enter();
    } else {
        record_locked(ctx, e);
    }
}

/*
 * Verify that an in-flight delivery completes even if its event is
 * disarmed while unlocked. Other cancelled events must not expire, and
 * a newly armed event must wait until the next tick.
 */
static void test_unlocked_delivery(void) {
    am_timer_init(&inter_timer, &(struct am_timer_cfg){crit_enter, crit_exit});
    inter_a = am_timer_event_create(EVT_TEST);
    inter_b = am_timer_event_create(EVT_TEST2);
    inter_c = am_timer_event_create(EVT_TEST3);
    inter_log = (struct log){0};
    am_timer_arm(&inter_timer, &inter_a, 1, 1);
    am_timer_arm_once(&inter_timer, &inter_b, 1);
    am_timer_tick(&inter_timer, record_unlocked, &inter_log);
    assert(!locked && !after_unlock);
    assert(inter_log.count == 1 && inter_log.ids[0] == EVT_TEST);
    assert(!am_timer_is_armed(&inter_timer, &inter_a));
    assert(!am_timer_is_armed(&inter_timer, &inter_b));
    assert(am_timer_get_ticks(&inter_timer, &inter_c) == 1);
    am_timer_tick(&inter_timer, record_unlocked, &inter_log);
    assert(inter_log.count == 2 && inter_log.ids[1] == EVT_TEST3);
    assert(am_timer_is_empty_unsafe(&inter_timer));
}

/* An expired one-shot is already unlinked when delivery starts. Rearm it
 * during the unlocked portion; the ticker must leave the new arm alone. */
static void rearm_during_publication(void) {
    assert(!locked);
    assert(!am_timer_disarm(&inter_timer, &inter_a));
    assert(am_timer_is_empty_unsafe(&inter_timer));
    am_timer_arm_once(&inter_timer, &inter_a, 2);
}

static void record_and_rearm_unlocked(void* ctx, struct am_timer_event* e) {
    assert(locked);
    after_unlock = rearm_during_publication;
    crit_exit();
    assert(!locked);
    record(ctx, e);
    crit_enter();
}

/*
 * Verify that an expired one-shot event can be rearmed during unlocked
 * delivery and that the new countdown is preserved.
 */
static void test_rearm_during_unlocked_delivery(void) {
    am_timer_init(&inter_timer, &(struct am_timer_cfg){crit_enter, crit_exit});
    inter_a = am_timer_event_create(EVT_TEST);
    inter_log = (struct log){0};
    am_timer_arm_once(&inter_timer, &inter_a, 1);
    am_timer_tick(&inter_timer, record_and_rearm_unlocked, &inter_log);
    assert(!locked && !after_unlock);
    assert(inter_log.count == 1);
    assert(am_timer_get_ticks(&inter_timer, &inter_a) == 2);
    am_timer_tick(&inter_timer, record_locked, &inter_log);
    assert(inter_log.count == 1);
    am_timer_tick(&inter_timer, record_locked, &inter_log);
    assert(inter_log.count == 2);
    assert(am_timer_is_empty_unsafe(&inter_timer));
}

static void record_extended(void* ctx, struct am_timer_event* e) {
    /* The base timer event is the first member of the extended event. */
    const struct am_timer_event_x* x = (struct am_timer_event_x*)e;
    assert(x->ctx == ctx);
    record(ctx, e);
}

/*
 * Verify that an extended timer event retains its context and delivers
 * its base event with the expected event ID.
 */
static void test_extended(void) {
    struct am_timer timer;
    struct log log = {0};
    struct am_timer_event_x e = am_timer_event_create_x(EVT_TEST, &log);
    am_timer_init(&timer, NULL);
    am_timer_arm_once(&timer, &e.event, 1);
    am_timer_tick(&timer, record_extended, &log);
    assert(log.count == 1 && log.ids[0] == EVT_TEST);
}

/*
 * Verify that one-shot and periodic timers can share a timer instance.
 * Exercise simultaneous expirations, cancellation, rearming and cleanup
 * with a fixed sequence of ticks and explicit expected event IDs.
 */
static void test_mixed_timers(void) {
    struct am_timer timer;
    struct am_timer_event a = am_timer_event_create(EVT_TEST);
    struct am_timer_event b = am_timer_event_create(EVT_TEST2);
    struct am_timer_event c = am_timer_event_create(EVT_TEST3);
    struct log log = {0};

    am_timer_init(&timer, NULL);
    am_timer_arm(&timer, &a, 1, 2);
    am_timer_arm_once(&timer, &b, 2);
    am_timer_arm(&timer, &c, 3, 3);

    /* Tick 1: A expires. */
    am_timer_tick(&timer, record, &log);
    assert(log.count == 1 && log.ids[0] == EVT_TEST);
    assert(am_timer_get_ticks(&timer, &a) == 2);

    /* Tick 2: B expires and is disarmed automatically. */
    am_timer_tick(&timer, record, &log);
    assert(log.count == 2 && log.ids[1] == EVT_TEST2);
    assert(!am_timer_is_armed(&timer, &b));

    /* Tick 3: A and C expire in the same tick. */
    am_timer_tick(&timer, record, &log);
    assert(log.count == 4);
    assert(log.ids[2] == EVT_TEST && log.ids[3] == EVT_TEST3);
    assert(am_timer_get_ticks(&timer, &a) == 2);
    assert(am_timer_get_ticks(&timer, &c) == 3);

    /* Cancel A and rearm B while C remains armed. */
    assert(am_timer_disarm(&timer, &a));
    am_timer_arm_once(&timer, &b, 2);

    /* Tick 4: no expiration. */
    am_timer_tick(&timer, record, &log);
    assert(log.count == 4);

    /* Tick 5: only B expires; A must not expire again. */
    am_timer_tick(&timer, record, &log);
    assert(log.count == 5 && log.ids[4] == EVT_TEST2);
    assert(!am_timer_is_armed(&timer, &b));

    /* Tick 6: C expires again. */
    am_timer_tick(&timer, record, &log);
    assert(log.count == 6 && log.ids[5] == EVT_TEST3);
    assert(am_timer_get_ticks(&timer, &c) == 3);

    /* Cancelling the last timer leaves no further expirations. */
    assert(am_timer_disarm(&timer, &c));
    assert(am_timer_is_empty_unsafe(&timer));
    am_timer_tick(&timer, record, &log);
    assert(log.count == 6);
}

int main(void) {
    test_arm();
    test_disarm();
    test_periodic();
    test_rearm_and_order();
    test_large_ticks();
    test_change_during_tick();
    test_atomic_delivery();
    test_unlocked_delivery();
    test_rearm_during_unlocked_delivery();
    test_extended();
    test_mixed_timers();

    return 0;
}
