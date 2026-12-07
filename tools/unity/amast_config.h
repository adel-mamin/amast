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

#ifndef AMAST_CONFIG_H_INCLUDED
#define AMAST_CONFIG_H_INCLUDED

/** Enable am_assert_failure() implementation. */
#ifndef AM_ASSERT_FAILURE_ENABLED
#define AM_ASSERT_FAILURE_ENABLED 1
#endif

/**
 * The maximum number of event pools.
 * Valid range: [1,31].
 */
#ifndef AM_EVENT_POOLS_NUM_MAX
#define AM_EVENT_POOLS_NUM_MAX 12
#endif

/**
 * The maximum number of event handlers.
 * Valid range: [1,64].
 */
#ifndef AM_EVT_HANDLERS_NUM_MAX
#define AM_EVT_HANDLERS_NUM_MAX 64
#endif

/** Maximum logical priority. Valid range: [1,63]. */
#ifndef AM_PRIO_MAX
#define AM_PRIO_MAX 63
#endif

/**
 * The maximum number of active objects.
 * Valid range: [1,64].
 */
#ifndef AM_AO_NUM_MAX
#define AM_AO_NUM_MAX 64
#endif

/**
 * HSM hierarchy maximum depth.
 * Valid range: [2,32].
 */
#define AM_HSM_HIERARCHY_DEPTH_MAX 16

/**
 * Maximum number of PAL mutexes.
 * Valid range: [2,INT_MAX].
 */
#ifndef AM_PAL_MUTEX_NUM_MAX
#define AM_PAL_MUTEX_NUM_MAX 2
#endif

/**
 * Maximum number of PAL tasks.
 * Valid range: [2,INT_MAX].
 */
#ifndef AM_TASK_NUM_MAX
#define AM_TASK_NUM_MAX 64
#endif

/**
 * Maximum allowed recursion count in synchronous event processing.
 * Valid range: [1,INT_MAX].
 */
#define AM_SYNC_RECURSION_MAX 16

#endif /* AMAST_CONFIG_H_INCLUDED */
