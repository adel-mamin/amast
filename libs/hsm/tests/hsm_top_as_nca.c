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

#include <stddef.h>
#include <stdint.h>

#include "common/macros.h"
#include "common/types.h"
#include "event/event_common.h"
#include "hsm/hsm.h"
#include "common.h"

static struct am_hsm m_test_nca;

/* Test am_hsm_top() as NCA. */

static enum am_rc nca_s11(struct am_hsm* hsm, const struct am_event* event);
static enum am_rc nca_s2(struct am_hsm* hsm, const struct am_event* event);

static enum am_rc nca_s1(struct am_hsm* hsm, const struct am_event* event) {
    switch (event->id) {
    case AM_EVT_INIT:
        return am_hsm_tran(hsm, nca_s11);
    default:
        break;
    }
    return am_hsm_super(hsm, am_hsm_top);
}

static enum am_rc nca_s11(struct am_hsm* hsm, const struct am_event* event) {
    switch (event->id) {
    case HSM_EVT_A:
        return am_hsm_tran(hsm, nca_s2);
    default:
        break;
    }
    return am_hsm_super(hsm, nca_s1);
}

static enum am_rc nca_s2(struct am_hsm* hsm, const struct am_event* event) {
    (void)event;
    return am_hsm_super(hsm, am_hsm_top);
}

static enum am_rc nca_init(struct am_hsm* hsm, const struct am_event* event) {
    (void)event;
    return am_hsm_tran(hsm, nca_s1);
}

static void test_am_hsm_top_as_nca(void) {
    struct am_hsm* hsm = &m_test_nca;
    am_hsm_init(hsm, nca_init);

    am_hsm_start(hsm, /*init_event=*/NULL);
    AM_ASSERT(am_hsm_is_in(hsm, am_hsm_state_make(nca_s11)));

    static const struct am_event event = {.id = HSM_EVT_A};
    am_hsm_dispatch(hsm, &event);
    AM_ASSERT(am_hsm_is_in(hsm, am_hsm_state_make(nca_s2)));
}

/* Exercise every slot of the private path with distinct instance IDs. */
#if AM_HSM_HIERARCHY_DEPTH_MAX > 1
static int m_entered;
static int m_propagated;

static enum am_rc deep_state(struct am_hsm* hsm, const struct am_event* event) {
    int instance = am_hsm_get_instance(hsm);
    switch (event->id) {
    case AM_EVT_ENTRY:
        AM_ASSERT(instance == m_entered);
        ++m_entered;
        return AM_RC_HANDLED;
    case AM_EVT_EXIT:
        --m_entered;
        AM_ASSERT(instance == m_entered);
        break;
    case AM_EVT_INIT:
        return AM_RC_HANDLED;
    case HSM_EVT_A:
        AM_ASSERT(instance > 0);
        return am_hsm_tran_i(hsm, deep_state, (uint8_t)(instance - 1));
    case HSM_EVT_B:
        return am_hsm_tran(hsm, nca_s2);
    case HSM_EVT_C:
        AM_ASSERT(instance == (AM_HSM_HIERARCHY_DEPTH_MAX - 1 - m_propagated));
        ++m_propagated;
        break;
    default:
        break;
    }
    if (instance > 0) {
        return am_hsm_super_i(hsm, deep_state, (uint8_t)(instance - 1));
    }
    return am_hsm_super(hsm, am_hsm_top);
}

static enum am_rc deep_init(struct am_hsm* hsm, const struct am_event* event) {
    (void)event;
    return am_hsm_tran_i(hsm, deep_state, AM_HSM_HIERARCHY_DEPTH_MAX - 1);
}

static void test_deep_path(void) {
    struct am_hsm hsm = {0};
    m_entered = 0;
    am_hsm_init(&hsm, deep_init);
    am_hsm_start(&hsm, /*init_event=*/NULL);
    AM_ASSERT(AM_HSM_HIERARCHY_DEPTH_MAX == m_entered);
    AM_ASSERT(am_hsm_state_is_eq(
        &hsm, am_hsm_state_make_i(deep_state, AM_HSM_HIERARCHY_DEPTH_MAX - 1)
    ));

    /* Query every ancestor, then search through the entire hierarchy. */
    for (int i = 0; i < AM_HSM_HIERARCHY_DEPTH_MAX; ++i) {
        AM_ASSERT(
            am_hsm_is_in(&hsm, am_hsm_state_make_i(deep_state, (uint8_t)i))
        );
    }
    AM_ASSERT(!am_hsm_is_in(&hsm, am_hsm_state_make(nca_s2)));
    AM_ASSERT(am_hsm_is_in(&hsm, am_hsm_state_make(am_hsm_top)));
    AM_ASSERT(am_hsm_state_is_eq(
        &hsm, am_hsm_state_make_i(deep_state, AM_HSM_HIERARCHY_DEPTH_MAX - 1)
    ));
    AM_ASSERT((AM_HSM_HIERARCHY_DEPTH_MAX - 1) == am_hsm_get_instance(&hsm));

    /* Propagate through every active state and am_hsm_top(). */
    m_propagated = 0;
    am_hsm_dispatch_id(&hsm, HSM_EVT_C);
    AM_ASSERT(AM_HSM_HIERARCHY_DEPTH_MAX == m_propagated);
    AM_ASSERT(AM_HSM_HIERARCHY_DEPTH_MAX == m_entered);
    AM_ASSERT(am_hsm_state_is_eq(
        &hsm, am_hsm_state_make_i(deep_state, AM_HSM_HIERARCHY_DEPTH_MAX - 1)
    ));

    /* Exit the entire maximum-depth hierarchy directly. */
    am_hsm_deinit(&hsm);
    AM_ASSERT(0 == m_entered);

    /* Transition between disjoint roots from the maximum depth. */
    am_hsm_init(&hsm, deep_init);
    am_hsm_start(&hsm, /*init_event=*/NULL);
    am_hsm_dispatch_id(&hsm, HSM_EVT_B);
    AM_ASSERT(0 == m_entered);
    AM_ASSERT(am_hsm_state_is_eq(&hsm, am_hsm_state_make(nca_s2)));
    am_hsm_deinit(&hsm);

    /* Transition to the immediate ancestor. */
    am_hsm_init(&hsm, deep_init);
    am_hsm_start(&hsm, /*init_event=*/NULL);
    am_hsm_dispatch_id(&hsm, HSM_EVT_A);
    AM_ASSERT((AM_HSM_HIERARCHY_DEPTH_MAX - 1) == m_entered);
    AM_ASSERT(am_hsm_state_is_eq(
        &hsm, am_hsm_state_make_i(deep_state, AM_HSM_HIERARCHY_DEPTH_MAX - 2)
    ));
    am_hsm_deinit(&hsm);
    AM_ASSERT(0 == m_entered);
}
#endif

int main(void) {
    test_am_hsm_top_as_nca();
#if AM_HSM_HIERARCHY_DEPTH_MAX > 1
    test_deep_path();
#endif

    return 0;
}
