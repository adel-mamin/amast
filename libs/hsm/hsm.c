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
 * Hierarchical State Machine (HSM) API implementation.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "common/compiler.h"
#include "common/macros.h"
#include "common/types.h"
#include "hsm/hsm.h"

static const struct am_event hsm_entry_event_ = {.id = AM_EVT_ENTRY};
static const struct am_event hsm_exit_event_ = {.id = AM_EVT_EXIT};
static const struct am_event hsm_empty_event_ = {.id = AM_EVT_EMPTY};
static const struct am_event hsm_init_event_ = {.id = AM_EVT_INIT};

/** Hierarchy path */
struct am_hsm_path {
    /**
     * State handlers in descendant-to-ancestor order.
     * Separate arrays avoid padding between each handler and instance ID.
     */
    am_hsm_state_fn functions[AM_HSM_HIERARCHY_DEPTH_MAX];
    /** Instance IDs corresponding to the state handlers. */
    uint8_t instances[AM_HSM_HIERARCHY_DEPTH_MAX];
    /** the actual path length */
    int len;
};

/** Get a state from the compact hierarchy path. */
static struct am_hsm_state hsm_path_get(const struct am_hsm_path* path, int i) {
    return (struct am_hsm_state){
        .fn = path->functions[i], .instance = path->instances[i]
    };
}

/** Store a state in the compact hierarchy path. */
static void hsm_path_set(
    struct am_hsm_path* path, int i, struct am_hsm_state state
) {
    path->functions[i] = state.fn;
    path->instances[i] = state.instance;
}

static struct am_hsm_state hsm_get_state(const struct am_hsm* hsm) {
    return (struct am_hsm_state){
        .fn = hsm->state_fn,
        .instance = hsm->state_instance,
    };
}

static void hsm_set_active_state(
    struct am_hsm* hsm, struct am_hsm_state state
) {
    hsm->state_fn = state.fn;
    hsm->state_instance = state.instance;
}

static void hsm_set_state(struct am_hsm* hsm, struct am_hsm_state state) {
    hsm_set_active_state(hsm, state);
    hsm->instance = state.instance;
}

/**
 * Build ancestor chain path.
 *
 * The path starts with @p from state and ends with substate of @p until state
 * OR with state @p till, if it is provided.
 *
 * @param hsm    HSM handler
 * @param path   the path is placed here
 * @param from   placed to path[0]
 * @param until  the substate of it is placed at the end of path[].
 * @param till   the state, if found, is placed at the end of path[].
 *               Can be NULL.
 */
static void hsm_build(
    struct am_hsm* hsm,
    struct am_hsm_path* path,
    const struct am_hsm_state* from,
    const struct am_hsm_state* until,
    const struct am_hsm_state* till
) {
    hsm_path_set(path, 0, *from);
    path->len = 1;
    if (till && (till->fn == from->fn) && (till->instance == from->instance)) {
        return;
    }
    struct am_hsm hsm_ = *hsm;
    hsm_set_state(hsm, *from);
    enum am_rc rc = hsm->state_fn(hsm, &hsm_empty_event_);
    AM_ASSERT(AM_RC_SUPER == rc);
    while (!am_hsm_state_is_eq(hsm, *until)) {
        AM_ASSERT(path->len < AM_COUNTOF(path->functions));
        hsm_path_set(path, path->len, hsm_get_state(hsm));
        ++path->len;
        if (till && am_hsm_state_is_eq(hsm, *till)) {
            break;
        }
        rc = hsm->state_fn(hsm, &hsm_empty_event_);
        AM_ASSERT(AM_RC_SUPER == rc);
    }
    *hsm = hsm_;
}

/**
 * Enter all states in the path starting from last and finishing with path[0].
 *
 * @param hsm   HSM handler
 * @param path  the path to enter
 */
static void hsm_enter(struct am_hsm* hsm, const struct am_hsm_path* path) {
    for (int i = path->len; i > 0; --i) {
        hsm_set_state(hsm, hsm_path_get(path, i - 1));
        enum am_rc rc = hsm->state_fn(hsm, &hsm_entry_event_);
        AM_ASSERT((AM_RC_SUPER == rc) || (AM_RC_HANDLED == rc));
        hsm_set_state(hsm, hsm_path_get(path, i - 1));
    }
    int level = (int)hsm->hierarchy_level + path->len;
    AM_ASSERT(level <= AM_COUNTOF(path->functions));
    hsm->hierarchy_level = (unsigned)level & AM_HSM_HIERARCHY_LEVEL_MASK;
}

/**
 * Exit current state.
 *
 * @param hsm  HSM handler
 */
static void hsm_exit_state(struct am_hsm* hsm) {
    enum am_rc rc = hsm->state_fn(hsm, &hsm_exit_event_);
    if (AM_RC_HANDLED == rc) {
        rc = hsm->state_fn(hsm, &hsm_empty_event_);
    }
    AM_ASSERT(AM_RC_SUPER == rc);
    AM_ASSERT(hsm->hierarchy_level > 0);
    --hsm->hierarchy_level;
}

/**
 * Exit states.
 *
 * Start with current and end with immediate substate of @p until.
 *
 * @param hsm    HSM handler
 * @param until  stop the exit when reaching this state without exiting it
 */
static void hsm_exit(struct am_hsm* hsm, struct am_hsm_state until) {
    int cnt = AM_HSM_HIERARCHY_DEPTH_MAX;
    while (!am_hsm_state_is_eq(hsm, until)) {
        /* check if HSM hierarchy depth exceeds #AM_HSM_HIERARCHY_DEPTH_MAX */
        AM_ASSERT(cnt > 0);
        --cnt;
        hsm_exit_state(hsm);
    }
}

/**
 * Recursively enter and init destination state.
 *
 * 1. enter all states in @p path
 * 2. init destination state stored in @p path[0]
 * 3. if destination state requested an initial transition, then build
 *    new @p path and go to step 1
 *
 * @param hsm   HSM handler
 * @param path  the path to enter
 *              Initially it is path from least common ancestor (LCA) substate
 *              to destination state (both inclusive), then reused.
 */
static void hsm_enter_and_init(struct am_hsm* hsm, struct am_hsm_path* path) {
    hsm_enter(hsm, path);
    hsm_set_state(hsm, hsm_path_get(path, 0));
    enum am_rc rc = AM_RC_OK;
    while ((rc = hsm->state_fn(hsm, &hsm_init_event_)) == AM_RC_TRAN) {
        struct am_hsm_state until = hsm_path_get(path, 0);
        struct am_hsm_state from = hsm_get_state(hsm);
        hsm_build(hsm, path, /*from=*/&from, &until, /*till=*/NULL);
        hsm_enter(hsm, path);
        hsm_set_state(hsm, hsm_path_get(path, 0));
    }
    AM_ASSERT((AM_RC_HANDLED == rc) || (AM_RC_SUPER == rc));
    hsm_set_state(hsm, hsm_path_get(path, 0));
}

/**
 * Transition from source to destination state.
 *
 * @param hsm  HSM handler
 * @param src  the source state
 * @param dst  the destination state
 */
/* Keep the transition path off the non-transition dispatch stack. */
static AM_NOINLINE void hsm_transition(
    struct am_hsm* hsm, struct am_hsm_state src, struct am_hsm_state dst
) {
    if (!am_hsm_state_is_eq(hsm, src)) {
        hsm_exit(hsm, /*until=*/src);
        hsm_set_state(hsm, src);
    }

    struct am_hsm_path path;

    if ((src.fn == dst.fn) && (src.instance == dst.instance)) {
        /* transition to itself */
        hsm_path_set(&path, 0, dst);
        path.len = 1;
        hsm_exit_state(hsm);
        hsm_enter_and_init(hsm, &path);
        return;
    }

    struct am_hsm_state until = am_hsm_state_make(am_hsm_top);
    hsm_build(hsm, &path, /*from=*/&dst, &until, /*till=*/&src);
    struct am_hsm_state end = hsm_path_get(&path, path.len - 1);
    if ((end.fn == src.fn) && (end.instance == src.instance)) {
        /* src is LCA */
        --path.len;
        hsm_enter_and_init(hsm, &path);
        return;
    }

    /*
     * Exit states from src till am_hsm_top() and search LCA along the way.
     * Once LCA is found, do not exit it. Enter all LCA substates down to dst.
     * If dst requests initial transition - enter and init the dst substates.
     */
    int cnt = AM_HSM_HIERARCHY_DEPTH_MAX;
    while (hsm->state_fn != am_hsm_top) {
        /* check if HSM hierarchy depth exceeds #AM_HSM_HIERARCHY_DEPTH_MAX */
        AM_ASSERT(cnt > 0);
        --cnt;
        if (hsm->hierarchy_level <= path.len) {
            /*
             * path has higher hierarchy level states
             * at lower indices (reversed order)
             */
            int i = path.len - hsm->hierarchy_level;
            if (am_hsm_state_is_eq(hsm, hsm_path_get(&path, i))) {
                /* LCA is found and it is not am_hsm_top() */
                path.len = i;
                hsm_enter_and_init(hsm, &path);
                return;
            }
        }
        hsm_exit_state(hsm);
    }
    /* LCA is am_hsm_top() */
    hsm_enter_and_init(hsm, &path);
}

static enum am_rc hsm_dispatch(
    struct am_hsm* hsm, const struct am_event* event
) {
    struct am_hsm_state src = {.fn = NULL, .instance = 0};
    struct am_hsm_state state = hsm_get_state(hsm);
    enum am_rc rc = AM_RC_HANDLED;
    /*
     * propagate event up the ancestor chain till it is either
     * handled or ignored or triggers transition
     */
    /* Allow one additional invocation of am_hsm_top(). */
    int cnt = AM_HSM_HIERARCHY_DEPTH_MAX + 1;
    do {
        AM_ASSERT(cnt > 0);
        --cnt;
        src = hsm_get_state(hsm);
        /*
         * Restore the active state while preserving hsm->instance as the
         * submachine instance visible to src.fn.
         */
        hsm_set_active_state(hsm, state);
        rc = src.fn(hsm, event);
    } while (AM_RC_SUPER == rc);

    bool tran = (AM_RC_TRAN == rc) || (AM_RC_TRAN_REDISPATCH == rc);
    if (!tran) {
        AM_ASSERT(
            (AM_RC_HANDLED == rc) || (AM_RC_CORO_BUSY == rc) ||
            (AM_RC_CORO_DONE == rc) || (AM_RC_SUPER == rc)
        );
        hsm_set_state(hsm, state);
        return rc;
    }

    /* the event triggered state transition */

    struct am_hsm_state dst = hsm_get_state(hsm);
    AM_ASSERT(dst.fn != am_hsm_top); /* transition to am_hsm_top() is invalid */
    hsm_set_state(hsm, state);

    hsm_transition(hsm, src, dst);

    return rc;
}

void am_hsm_dispatch(struct am_hsm* hsm, const struct am_event* event) {
    AM_ASSERT(hsm);
    AM_ASSERT(hsm->state_fn);
    AM_ASSERT(hsm->start_called);
    AM_ASSERT(!hsm->dispatch_in_progress);
    AM_ASSERT(event);
    AM_ASSERT(AM_EVENT_HAS_USER_ID(event));

    hsm->dispatch_in_progress = true;
    const uint16_t event_id = event->id;

    enum am_rc rc = hsm_dispatch(hsm, event);
    if (AM_RC_TRAN_REDISPATCH == rc) {
        /* Event was freed / corrupted ? */
        AM_ASSERT(event_id == event->id);
        rc = hsm_dispatch(hsm, event);
        AM_ASSERT(AM_RC_TRAN_REDISPATCH != rc);
    }

    hsm->dispatch_in_progress = false;

    /* Event was freed / corrupted ? */
    AM_ASSERT(event_id == event->id); /* cppcheck-suppress knownArgument */
}

void am_hsm_dispatch_cb(void* hsm, const struct am_event* event) {
    am_hsm_dispatch((struct am_hsm*)hsm, event);
}

bool am_hsm_is_in(struct am_hsm* hsm, struct am_hsm_state state) {
    AM_ASSERT(hsm);
    AM_ASSERT(hsm->state_fn);
    AM_ASSERT(state.fn);

    struct am_hsm hsm_ = *hsm;

    int cnt = AM_HSM_HIERARCHY_DEPTH_MAX;
    while (!am_hsm_state_is_eq(hsm, state) && (hsm->state_fn != am_hsm_top)) {
        /* check if HSM hierarchy depth exceeds #AM_HSM_HIERARCHY_DEPTH_MAX */
        AM_ASSERT(cnt > 0);
        --cnt;
        struct am_hsm_state s = hsm_get_state(hsm);
        *hsm = hsm_;
        hsm->instance = s.instance;
        enum am_rc rc = s.fn(hsm, &hsm_empty_event_);
        AM_ASSERT(AM_RC_SUPER == rc);
    }
    bool in = am_hsm_state_is_eq(hsm, state);

    *hsm = hsm_;

    return in;
}

bool am_hsm_state_is_eq(const struct am_hsm* hsm, struct am_hsm_state state) {
    AM_ASSERT(hsm);
    AM_ASSERT(hsm->state_fn);
    AM_ASSERT(state.fn);

    return (hsm->state_fn == state.fn) &&
           (hsm->state_instance == state.instance);
}

uint8_t am_hsm_get_instance(const struct am_hsm* hsm) {
    AM_ASSERT(hsm);
    return hsm->instance;
}

struct am_hsm_state am_hsm_get_state(const struct am_hsm* hsm) {
    AM_ASSERT(hsm);
    return hsm_get_state(hsm);
}

void am_hsm_init(struct am_hsm* hsm, const am_hsm_state_fn init) {
    AM_ASSERT(hsm);
    AM_ASSERT(init);
    memset(hsm, 0, sizeof(*hsm));
    hsm_set_state(hsm, am_hsm_state_make(init));
    hsm->init_called = true;
}

void am_hsm_deinit(struct am_hsm* hsm) {
    AM_ASSERT(hsm);
    AM_ASSERT(hsm->init_called); /* was am_hsm_init() called? */
    AM_ASSERT(hsm->state_fn);

    if (hsm->start_called) {
        hsm_exit(hsm, /*until=*/am_hsm_state_make(am_hsm_top));
    }
    hsm_set_state(hsm, am_hsm_state_make(am_hsm_top));
    hsm->init_called = hsm->start_called = false;
}

void am_hsm_start(struct am_hsm* hsm, const struct am_event* init_event) {
    AM_ASSERT(hsm);
    AM_ASSERT(hsm->init_called);   /* was am_hsm_init() called? */
    AM_ASSERT(!hsm->start_called); /* double init? */

    struct am_hsm_state state = hsm_get_state(hsm);
    enum am_rc rc = hsm->state_fn(hsm, init_event);
    AM_ASSERT(AM_RC_TRAN == rc);

    struct am_hsm_state dst = hsm_get_state(hsm);
    struct am_hsm_path path;
    struct am_hsm_state until = am_hsm_state_make(am_hsm_top);
    hsm_set_state(hsm, state);
    hsm_build(hsm, &path, /*from=*/&dst, &until, /*till=*/NULL);
    hsm_enter_and_init(hsm, &path);
    hsm->start_called = true;
}

void am_hsm_start_cb(void* hsm, const struct am_event* init_event) {
    am_hsm_start((struct am_hsm*)hsm, init_event);
}

enum am_rc am_hsm_top(struct am_hsm* hsm, const struct am_event* event) {
    (void)hsm;
    (void)event;
    return AM_RC_HANDLED;
}
