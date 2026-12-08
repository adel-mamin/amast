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
 * Ring buffer unit tests.
 */

#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "common/macros.h"
#include "ringbuf/ringbuf.h"

static void test_ringbuf_1(void) {
    struct am_ringbuf rb;
    uint8_t buf[8];
    uint8_t data[] = {1, 2, 3, 4};

    am_ringbuf_init(&rb, buf, AM_COUNTOF(buf));
    for (int i = 1; i <= AM_COUNTOF(data); ++i) {
        {
            int size = am_ringbuf_get_data_size(&rb);
            AM_ASSERT(0 == size);
        }
        {
            uint8_t* ptr = NULL;
            int size = i;
            (void)am_ringbuf_get_write_ptr(&rb, &ptr, &size);
            AM_ASSERT(size >= i);
            memcpy(ptr, data, (size_t)i);
            am_ringbuf_flush(&rb, /*offset=*/i);
        }
        {
            int size = am_ringbuf_get_data_size(&rb);
            AM_ASSERT(i == size);
        }
        {
            uint8_t* ptr = NULL;
            int size = 0;
            (void)am_ringbuf_get_read_ptr(&rb, &ptr, &size);
            AM_ASSERT(i == size);
            uint8_t tmp[AM_COUNTOF(data)];
            memcpy(tmp, ptr, (size_t)size);
            AM_ASSERT(0 == memcmp(tmp, data, (size_t)size));
            am_ringbuf_seek(&rb, /*offset=*/size);
        }
    }
}

/* Wrap at the physical end or at the end of data before a skipped tail. */
static void test_ringbuf_wrap(bool skip_tail) {
    struct am_ringbuf rb;
    uint8_t buf[8];
    const uint8_t data[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    am_ringbuf_init(&rb, buf, AM_COUNTOF(buf));

    uint8_t* ptr = NULL;
    int size = 6;
    (void)am_ringbuf_get_write_ptr(&rb, &ptr, &size);
    AM_ASSERT(size >= 6);
    memcpy(ptr, data, 6);
    am_ringbuf_flush(&rb, 6);

    (void)am_ringbuf_get_read_ptr(&rb, &ptr, &size);
    AM_ASSERT(6 == size);
    AM_ASSERT(0 == memcmp(ptr, data, 6));
    am_ringbuf_seek(&rb, 4);

    int written = skip_tail ? 3 : 2;
    size = written;
    bool wrapped = am_ringbuf_get_write_ptr(&rb, &ptr, &size);
    AM_ASSERT(wrapped == skip_tail);
    AM_ASSERT(size >= written);
    memcpy(ptr, data + 6, (size_t)written);
    am_ringbuf_flush(&rb, 0);
    am_ringbuf_flush(&rb, written);
    AM_ASSERT((2 + written) == am_ringbuf_get_data_size(&rb));

    (void)am_ringbuf_get_read_ptr(&rb, &ptr, &size);
    int tail = skip_tail ? 2 : 4;
    AM_ASSERT(tail == size);
    AM_ASSERT(0 == memcmp(ptr, data + 4, (size_t)tail));
    am_ringbuf_seek(&rb, 1);
    (void)am_ringbuf_get_read_ptr(&rb, &ptr, &size);
    AM_ASSERT((tail - 1) == size);
    AM_ASSERT(0 == memcmp(ptr, data + 5, (size_t)size));
    am_ringbuf_seek(&rb, size);

    (void)am_ringbuf_get_read_ptr(&rb, &ptr, &size);
    if (skip_tail) {
        AM_ASSERT(written == size);
        AM_ASSERT(0 == memcmp(ptr, data + 6, (size_t)size));
        am_ringbuf_seek(&rb, size);
    } else {
        AM_ASSERT(0 == size);
        AM_ASSERT(NULL == ptr);
    }
    AM_ASSERT(0 == am_ringbuf_get_data_size(&rb));
    AM_ASSERT(7 == am_ringbuf_get_free_size(&rb));
}

int main(void) {
    test_ringbuf_1();
    test_ringbuf_wrap(false);
    test_ringbuf_wrap(true);
    return 0;
}
