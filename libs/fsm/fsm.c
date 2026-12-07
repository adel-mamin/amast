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
 * Finite State Machine (FSM) API implementation.
 */

#include <stdbool.h>
#include <string.h>

#include "common/macros.h"
#include "common/types.h"
#include "fsm/fsm.h"

static const struct am_event fsm_entry_event_ = {.id = AM_EVT_ENTRY};
static const struct am_event fsm_exit_event_ = {.id = AM_EVT_EXIT};

am_fsm_state_fn am_fsm_get_state(const struct am_fsm* fsm) {
    AM_ASSERT(fsm);
    return fsm->state;
}

/**
 * Enter state.
 *
 * @param fsm    FSM handler
 * @param state  the state to enter
 */
static void fsm_enter(struct am_fsm* fsm, const am_fsm_state_fn state) {
    fsm->state = state;
    enum am_rc rc = fsm->state(fsm, &fsm_entry_event_);
    AM_ASSERT(AM_RC_HANDLED == rc);
}

/**
 * Exit active state.
 *
 * @param fsm  FSM handler
 */
static void fsm_exit(struct am_fsm* fsm) {
    enum am_rc rc = fsm->state(fsm, &fsm_exit_event_);
    AM_ASSERT(AM_RC_HANDLED == rc);
}

static enum am_rc fsm_dispatch(
    struct am_fsm* fsm, const struct am_event* event
) {
    AM_ASSERT(fsm->state);

    am_fsm_state_fn src = fsm->state;
    enum am_rc rc = fsm->state(fsm, event);
    if ((AM_RC_HANDLED == rc) || (AM_RC_CORO_BUSY == rc) ||
        (AM_RC_CORO_DONE == rc)) {
        AM_ASSERT(fsm->state == src);
        return rc;
    }
    AM_ASSERT((AM_RC_TRAN == rc) || (AM_RC_TRAN_REDISPATCH == rc));
    am_fsm_state_fn dst = fsm->state;
    fsm->state = src;
    fsm_exit(fsm);
    fsm_enter(fsm, dst);

    return rc;
}

void am_fsm_dispatch(struct am_fsm* fsm, const struct am_event* event) {
    AM_ASSERT(fsm);
    AM_ASSERT(fsm->state);
    AM_ASSERT(fsm->start_called);
    AM_ASSERT(!fsm->dispatch_in_progress);
    AM_ASSERT(event);
    AM_ASSERT(AM_EVENT_HAS_USER_ID(event));

    fsm->dispatch_in_progress = true;
    const uint16_t event_id = event->id;

    enum am_rc rc = fsm_dispatch(fsm, event);
    if (AM_RC_TRAN_REDISPATCH == rc) {
        rc = fsm_dispatch(fsm, event);
        AM_ASSERT(AM_RC_TRAN_REDISPATCH != rc);
    }

    fsm->dispatch_in_progress = false;

    /*
     * Event was freed / corrupted ?
     *
     * One possible reason could be the following usage scenario:
     *
     *  const struct am_event *e = am_event_allocate(alloc, id, size);
     *  am_event_inc_ref_cnt(e); <-- THIS IS MISSING
     *  am_fsm_dispatch(fsm, e);
     *      am_event_queue_push_XXX(...) & am_event_queue_pop_front_with_cb(...)
     *      OR
     *      am_event_inc_ref_cnt(e) & am_event_dec_ref_cnt(e)
     *  am_event_free(&e);
     */
    AM_ASSERT(event_id == event->id); /* cppcheck-suppress knownArgument */
}

void am_fsm_dispatch_cb(void* fsm, const struct am_event* event) {
    am_fsm_dispatch((struct am_fsm*)fsm, event);
}

bool am_fsm_is_in(const struct am_fsm* fsm, const am_fsm_state_fn state) {
    AM_ASSERT(fsm);
    return fsm->state == state;
}

void am_fsm_init(struct am_fsm* fsm, const am_fsm_state_fn init) {
    AM_ASSERT(fsm);
    AM_ASSERT(init);
    memset(fsm, 0, sizeof(*fsm));
    fsm->state = init;
}

void am_fsm_deinit(struct am_fsm* fsm) {
    AM_ASSERT(fsm);
    AM_ASSERT(fsm->state); /* was am_fsm_init() called? */
    fsm_exit(fsm);
    fsm->state = NULL;
    fsm->start_called = false;
}

void am_fsm_start(struct am_fsm* fsm, const struct am_event* init_event) {
    AM_ASSERT(fsm);
    AM_ASSERT(fsm->state); /* was am_fsm_init() called? */

    enum am_rc rc = fsm->state(fsm, init_event);
    AM_ASSERT(AM_RC_TRAN == rc);
    fsm_enter(fsm, fsm->state);
    fsm->start_called = true;
}

void am_fsm_start_cb(void* fsm, const struct am_event* init_event) {
    am_fsm_start((struct am_fsm*)fsm, init_event);
}
