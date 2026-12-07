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
 * Onesize memory allocator unit tests.
 */

#include <stdint.h>
#include <stddef.h>

#include "common/macros.h"
#include "common/alignment.h"
#include "slist/slist.h"
#include "onesize/onesize.h"

struct allocation_log {
    const void* blocks[3];
    int count;
};

static void record_allocation(void* ctx, int index, const char* buf, int size) {
    struct allocation_log* log = ctx;
    AM_ASSERT(size > 0);
    AM_ASSERT(index == log->count);
    AM_ASSERT(index < AM_COUNTOF(log->blocks));
    log->blocks[log->count++] = buf;
}

/* Mix recycled and untouched blocks and verify allocated-block inspection. */
static void test_free_list(void) {
    struct am_onesize ma;
    struct am_slist_item pool[4];
    am_onesize_init(
        &ma,
        &(struct am_onesize_cfg){
            .pool = {.ptr = pool, .size = sizeof(pool)},
            .block_size = sizeof(pool[0]),
            .alignment = AM_ALIGNOF(am_slist_item_t)
        }
    );
    const void* a = am_onesize_allocate(&ma);
    const void* b = am_onesize_allocate(&ma);
    const void* c = am_onesize_allocate(&ma);
    am_onesize_free(&ma, a);
    am_onesize_free(&ma, c);

    struct allocation_log log = {0};
    am_onesize_iterate_over_allocated_unsafe(&ma, -1, record_allocation, &log);
    AM_ASSERT(log.count == 1 && log.blocks[0] == b);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 3);

    /* Recycled blocks are returned in LIFO order, before bump allocation. */
    AM_ASSERT(am_onesize_allocate(&ma) == c);
    AM_ASSERT(am_onesize_allocate(&ma) == a);
    log.count = 0;
    am_onesize_iterate_over_allocated_unsafe(&ma, 2, record_allocation, &log);
    AM_ASSERT(log.count == 2 && log.blocks[0] == a && log.blocks[1] == b);
    am_onesize_free(&ma, b);
    am_onesize_free_all(&ma);
    log.count = 0;
    am_onesize_iterate_over_allocated_unsafe(&ma, -1, record_allocation, &log);
    AM_ASSERT(log.count == 0);
    AM_ASSERT(am_onesize_allocate(&ma) == a);
}

/* Reinitialization must discard old free-list and bump state. */
static void test_reinit(void) {
    struct am_onesize ma;
    struct am_slist_item pool[3];
    const struct am_onesize_cfg cfg = {
        .pool = {.ptr = pool, .size = sizeof(pool)},
        .block_size = sizeof(pool[0]),
        .alignment = 0
    };
    am_onesize_init(&ma, &cfg);
    const void* a = am_onesize_allocate(&ma);
    AM_ASSERT(am_onesize_allocate(&ma) == &pool[1]);
    am_onesize_free(&ma, a);
    AM_ASSERT(am_onesize_get_nfree_min(&ma) == 1);

    am_onesize_init(&ma, &cfg);
    AM_ASSERT(am_onesize_get_nblocks(&ma) == AM_COUNTOF(pool));
    AM_ASSERT(am_onesize_get_nfree(&ma) == AM_COUNTOF(pool));
    AM_ASSERT(am_onesize_get_nfree_min(&ma) == AM_COUNTOF(pool));
    for (int i = 0; i < AM_COUNTOF(pool); ++i) {
        AM_ASSERT(am_onesize_allocate(&ma) == &pool[i]);
    }
    AM_ASSERT(am_onesize_allocate_x(&ma, 0) == NULL);
}

/* Exercise bump allocation, exhaustion and recycling at UINT16_MAX blocks. */
static void test_max_capacity(void) {
    static struct am_slist_item pool[UINT16_MAX];
    struct am_onesize ma;
    int capacity = AM_COUNTOF(pool);
    am_onesize_init(
        &ma,
        &(struct am_onesize_cfg){
            .pool = {.ptr = pool, .size = sizeof(pool)},
            .block_size = sizeof(pool[0]),
            .alignment = AM_ALIGNOF(am_slist_item_t)
        }
    );
    AM_ASSERT(am_onesize_get_nblocks(&ma) == capacity);
    for (int i = 0; i < capacity; ++i) {
        AM_ASSERT(am_onesize_allocate(&ma) == &pool[i]);
    }
    AM_ASSERT(am_onesize_allocate_x(&ma, 0) == NULL);
    AM_ASSERT(am_onesize_get_nfree_min(&ma) == 0);

    for (int i = 0; i < capacity; ++i) {
        am_onesize_free(&ma, &pool[i]);
    }
    AM_ASSERT(am_onesize_get_nfree(&ma) == capacity);
    for (int i = capacity; i > 0; --i) {
        AM_ASSERT(am_onesize_allocate(&ma) == &pool[i - 1]);
    }
    AM_ASSERT(am_onesize_allocate_x(&ma, 0) == NULL);
    am_onesize_free_all(&ma);
    AM_ASSERT(am_onesize_get_nfree(&ma) == capacity);
    AM_ASSERT(am_onesize_allocate(&ma) == &pool[0]);
}

int main(void) {
    test_free_list();
    test_reinit();
    test_max_capacity();
    struct am_onesize ma;
    struct test {
        int a;
        float b;
        unsigned* c;
    } test_arr[2];

    struct am_onesize_cfg cfg = {
        .pool = {.ptr = &test_arr[0], .size = sizeof(test_arr)},
        .block_size = sizeof(struct test),
        .alignment = AM_ALIGN_MAX
    };
    am_onesize_init(&ma, &cfg);

    AM_ASSERT(am_onesize_get_nfree(&ma) == 2);

    const void* ptr1 = am_onesize_allocate(&ma);
    AM_ASSERT(ptr1);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 1);

    const void* ptr2 = am_onesize_allocate(&ma);
    AM_ASSERT(ptr2);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 0);

    const void* ptr3 = am_onesize_allocate_x(&ma, /*margin=*/0);
    AM_ASSERT(!ptr3);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 0);

    am_onesize_free(&ma, ptr1);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 1);

    am_onesize_free(&ma, ptr2);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 2);

    ptr1 = am_onesize_allocate_x(&ma, /*margin=*/0);
    AM_ASSERT(ptr1);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 1);

    am_onesize_free_all(&ma);
    AM_ASSERT(am_onesize_get_nfree(&ma) == 2);

    AM_ASSERT(0 == am_onesize_get_nfree_min(&ma));

    return 0;
}
