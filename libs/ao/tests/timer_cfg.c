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
#include "regression.h"
#include <stdlib.h>
#include <string.h>

static bool expect_failure;

/* The application supplies this assertion hook instead of libassert_dep.
 * Only an assertion from ao.c during the invalid tick is a success. */
AM_NORETURN void am_assert_failure(const char* file, int line) {
    (void)line;
    size_t len = strlen(file);
    if (expect_failure && len >= 4 && strcmp(file + len - 4, "ao.c") == 0) {
        _Exit(EXIT_SUCCESS);
    }
    abort();
}

/* Run a valid empty tick, or reject a timer with no synchronization.
 * The negative case is opt-in until the callback identity guard is adopted. */
int main(int argc, char** argv) {
    bool invalid = argc == 2 && strcmp(argv[1], "--invalid") == 0;
    assert(argc == 1 || invalid);
    init_libraries();
    struct am_timer timer;
    struct am_timer_cfg cfg = {
        .crit_enter = am_crit_enter, .crit_exit = am_crit_exit
    };
    am_timer_init(&timer, invalid ? NULL : &cfg);
    expect_failure = invalid;
    am_ao_timer_tick(&timer);
    expect_failure = false;
    deinit_libraries();
    /* If the invalid tick returns normally, the guard is missing. */
    return invalid ? EXIT_FAILURE : EXIT_SUCCESS;
}
