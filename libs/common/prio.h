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
 * Common logical priority definitions.
 */

#ifndef AM_PRIO_H_INCLUDED
#define AM_PRIO_H_INCLUDED

#include <stdbool.h>
#include <stdint.h>

/** Invalid priority. */
#define AM_PRIO_INVALID ((uint8_t)-1)
/** The minimum priority level. */
#define AM_PRIO_MIN 0
/** The maximum logical priority level. Independent of task capacity. */
#ifndef AM_PRIO_MAX
#define AM_PRIO_MAX 63
#endif

/* The cooperative scheduler uses a 64-bit ready bitset. A nonzero
 * maximum is also required for scaling to native task priorities. */
#if AM_PRIO_MAX < 1 || AM_PRIO_MAX > 63
#error AM_PRIO_MAX must be in range [1, 63]
#endif

/** The low priority level. */
#define AM_PRIO_LOW (AM_PRIO_MAX / 4)
/** The medium priority level. */
#define AM_PRIO_MID (AM_PRIO_MAX / 2)
/** The high priority level. */
#define AM_PRIO_HIGH ((3 * AM_PRIO_MAX) / 4)

/**
 * Check if logical priority is valid.
 *
 * @param prio  the priority
 * @return true if the priority is in [#AM_PRIO_MIN, #AM_PRIO_MAX]
 */
static inline bool am_prio_is_valid(int prio) {
    return (prio >= AM_PRIO_MIN) && (prio <= AM_PRIO_MAX);
}

#endif /* AM_PRIO_H_INCLUDED */
