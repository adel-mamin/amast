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

/* The scheduler must open the startup gate even with no active objects. */

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "common/compiler.h"
#include "common/macros.h"
#include "ao/ao.h"
#include "pal/pal.h"

#ifdef NDEBUG
#error Tests require assert() to be enabled
#endif

static void worker(void* arg) {
    bool* ran = arg;
    am_crit_enter();
    *ran = true;
    am_crit_exit();
}

int main(void) {
    am_pal_global_init(NULL);
    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter, .crit_exit = am_crit_exit
    });
    bool ran = false;
    am_task_start(&(struct am_task_cfg){
        .name = "empty_test",
        .prio = AM_PRIO_MID,
        .entry_fn = worker,
        .arg = &ran,
        .flags = AM_TASK_FLAG_WAIT_INIT
    });
    am_ao_run();
    assert(am_ao_get_count() == 0);

    /* Observe the worker before deinit, which can open the gate itself. */
    uint32_t start = am_time_get_ms();
    for (;;) {
        am_crit_enter();
        bool done = ran;
        am_crit_exit();
        if (done) {
            break;
        }
        assert((uint32_t)(am_time_get_ms() - start) < 5000U);
        am_sleep_ms(1);
    }
    am_ao_global_deinit();
    am_pal_global_deinit();
    return 0;
}
