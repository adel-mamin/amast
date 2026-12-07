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

#ifndef AM_AO_STATE_H_INCLUDED
#define AM_AO_STATE_H_INCLUDED

#include <stdbool.h>

#include "ao/ao.h"
#include "bit/bit.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Active object library internal state. */
struct am_ao_state {
    /** Started AOs in allocated slots, independent of priority. */
    struct am_ao* aos[AM_AO_NUM_MAX];
    /** Number of runnings AOs */
    int aos_count;

    /** User callback on idle state, when no AO is running. */
    void (*on_idle)(void);

    /** Enter critical section. */
    void (*crit_enter)(void);
    /** Exit critical section. */
    void (*crit_exit)(void);

    /**
     * The currently running AO.
     * Only valid for cooperative AO builds.
     * Accessed exclusively from the main PAL task.
     */
    struct am_ao* running_ao;

    /** Asynchronous events hub */
    struct am_event_async_hub async_hub;

    /** Event memory allocator */
    struct am_event_alloc* alloc;

    /** All active objects have finished their initialization. */
    bool init_complete;
};

extern struct am_ao_state am_ao_state_;

/**
 * Reserve an AO registry slot.
 * Call with the critical section entered.
 *
 * @param ao  the active object
 */
void am_ao_register_unsafe(struct am_ao* ao);

/**
 * Release the AO registry slot.
 * Call with the critical section entered, after event handler removal.
 *
 * @param ao  the active object
 */
void am_ao_unregister_unsafe(struct am_ao* ao);

/**
 * Check whether the caller is the given active object.
 * Implemented by the scheduler port.
 */
bool am_ao_is_own(const struct am_ao* ao);

/**
 * Notify active object about availability of new event(s).
 *
 * Thread safe.
 *
 * @param ao  the active object to notify
 */
void am_ao_notify(const struct am_ao* ao);

/**
 * Notify active object about availability of new event(s).
 *
 * Thread unsafe.
 *
 * @param ao  the active object to notify
 */
void am_ao_notify_unsafe(const struct am_ao* ao);

/**
 * Internal active object library state initialization.
 * Has different implementation for cooperative and preemptive
 * active object library builds.
 */
void am_ao_global_init_(void);

/**
 * AO event enqueue function.
 *
 * Matches the type am_event_async_enqueue_fn.
 * Does not use critical section.
 */
bool am_ao_event_enqueue_unsafe(
    void* ctx, const struct am_event* event, struct am_event_queue_policy policy
);

#ifdef __cplusplus
}
#endif

#endif /* AM_AO_STATE_H_INCLUDED */
