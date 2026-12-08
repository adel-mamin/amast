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
 * Event allocation unit tests.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/macros.h"
#include "common/types.h"
#include "common/alignment.h"
#include "common/prio.h"

#include "event_common.h"
#include "event_queue.h"
#include "event_pool.h"
#include "event_async.h"
#include "event_sync.h"
#include "common/compiler.h"
#include "onesize/onesize.h"

/* Negative tests accept only assertions from the expected implementation. */
static const char* expected_assert_file;

AM_NORETURN void am_assert_failure(const char* file, int line) {
    if (expected_assert_file) {
        size_t len = strlen(file);
        size_t expected_len = strlen(expected_assert_file);
        if (len >= expected_len &&
            strcmp(file + len - expected_len, expected_assert_file) == 0) {
            _Exit(EXIT_SUCCESS);
        }
    }
    fprintf(stderr, "%s:%d\n", file, line);
    abort();
}

static struct buf1 {
    struct am_event e;
    int64_t _;
} buf1;

static struct buf2 {
    struct am_event e;
    int64_t _[2];
} buf2;

static struct buf3 {
    struct am_event e;
    int64_t _[3];
} buf3;

static struct buf4 {
    struct am_event e;
    int64_t _[4];
} buf4;

static struct buf5 {
    struct am_event e;
    int64_t _[5];
} buf5;

static void test_allocate(
    struct am_event_alloc* alloc, int size, int pool_index_plus_one
) {
    const struct am_event* e = am_event_allocate(alloc, AM_EVT_USER, size);
    AM_ASSERT(e->pool_index_plus_one == pool_index_plus_one);
    AM_ASSERT(e->id == AM_EVT_USER);
    AM_ASSERT(e->id_lsw == ((unsigned)AM_EVT_USER & AM_EVENT_ID_LSW_MASK));
    AM_ASSERT(e->ref_counter == 0);
    am_event_free(alloc, e);
}

/* Exercise exact matches and every size between adjacent pool sizes. */
static void test_all_pools(void) {
    enum { BLOCK_STEP = 8, POOL_SIZE = AM_EVENT_POOLS_NUM_MAX * BLOCK_STEP };
    static char pools[AM_EVENT_POOLS_NUM_MAX][POOL_SIZE] AM_ALIGNED(BLOCK_STEP);
    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);

    for (int i = 0; i < AM_EVENT_POOLS_NUM_MAX; ++i) {
        int block_size = (i + 1) * BLOCK_STEP;
        am_event_alloc_add_pool(
            &alloc, pools[i], POOL_SIZE, block_size, BLOCK_STEP
        );
        AM_ASSERT(
            am_event_alloc_get_nblocks(&alloc, i) == POOL_SIZE / block_size
        );
    }
    AM_ASSERT(am_event_alloc_get_num(&alloc) == AM_EVENT_POOLS_NUM_MAX);

    for (int size = (int)sizeof(struct am_event); size <= POOL_SIZE; ++size) {
        int index = (size - 1) / BLOCK_STEP;
        int nfree = am_event_alloc_get_nfree(&alloc, index);
        AM_ASSERT(
            am_event_allocate_x(&alloc, AM_EVT_USER, size, nfree) == NULL
        );
        const struct am_event* event =
            am_event_allocate(&alloc, AM_EVT_USER, size);
        AM_ASSERT(event->pool_index_plus_one == index + 1);
        AM_ASSERT(am_event_alloc_get_nfree(&alloc, index) == nfree - 1);
        AM_ASSERT(am_event_alloc_get_nfree_min(&alloc, index) == nfree - 1);
        am_event_free(&alloc, event);
        AM_ASSERT(am_event_alloc_get_nfree(&alloc, index) == nfree);
    }
}

/* cppcheck-suppress-begin constParameterCallback */
static bool test_event_pop_handle(void* ctx, const struct am_event* event) {
    AM_ASSERT(ctx);
    AM_ASSERT(event);

    const struct am_event* event_expected = ctx;
    AM_ASSERT(event == event_expected);

    return true;
}
/* cppcheck-suppress-end constParameterCallback */

static void test_am_event_queue(const int capacity, const int rdwr_num) {
    const struct am_event* pool[capacity];

    struct am_event_queue q = {0};
    AM_ASSERT(!am_event_queue_is_valid(&q));
    am_event_queue_init(&q, pool, capacity);
    AM_ASSERT(am_event_queue_is_valid(&q));
    AM_ASSERT(am_event_queue_is_empty(&q));

    if (!rdwr_num) {
        am_event_queue_deinit(&q);
        AM_ASSERT(!am_event_queue_is_valid(&q));
        return;
    }
    AM_ASSERT(rdwr_num > 0);
    struct am_event events[rdwr_num];

    memset(events, 0, sizeof(events));

    for (int i = 0; i < rdwr_num; ++i) {
        enum am_rc rc = am_event_queue_push_back(&q, &events[i]);
        if (i == 0) {
            AM_ASSERT(rc == AM_RC_QUEUE_WAS_EMPTY);
        } else {
            AM_ASSERT(rc == AM_RC_OK);
        }
        AM_ASSERT(am_event_queue_get_nbusy_unsafe(&q) == (i + 1));
        AM_ASSERT(!am_event_queue_is_empty(&q));
    }

    for (int i = 0; i < rdwr_num; ++i) {
        am_event_queue_pop_front_with_cb(
            &q, /*alloc=*/NULL, test_event_pop_handle, &events[i]
        );
    }

    for (int i = 0; i < rdwr_num; ++i) {
        enum am_rc rc = am_event_queue_push_front(&q, &events[i]);
        if (i == 0) {
            AM_ASSERT(rc == AM_RC_QUEUE_WAS_EMPTY);
        } else {
            AM_ASSERT(rc == AM_RC_OK);
        }
        AM_ASSERT(am_event_queue_get_nbusy_unsafe(&q) > 0);
        AM_ASSERT(am_event_queue_get_nbusy_unsafe(&q) == (i + 1));
        AM_ASSERT(!am_event_queue_is_empty(&q));
    }

    for (int i = (rdwr_num - 1); i >= 0; --i) {
        am_event_queue_pop_front_with_cb(
            &q, /*alloc=*/NULL, test_event_pop_handle, &events[i]
        );
    }

    AM_ASSERT(am_event_queue_get_nbusy_unsafe(&q) == 0);
    AM_ASSERT(am_event_queue_is_empty(&q));
    am_event_queue_deinit(&q);
    AM_ASSERT(!am_event_queue_is_valid(&q));
}

enum {
    EVT_TEST = AM_EVT_USER,
    EVT_PUB_MAX,
};

/* Verify that the allocator is supplied only when an event can be released. */
static void test_event_queue_allocator(void) {
    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);
    char pool[2 * AM_POOL_BLOCK_SIZEOF(struct am_event)] AM_ALIGNED(
        AM_ALIGN_MAX
    );
    am_event_alloc_add_pool(
        &alloc,
        pool,
        sizeof(pool),
        AM_POOL_BLOCK_SIZEOF(struct am_event),
        AM_ALIGNOF(am_event_t)
    );

    const struct am_event* storage[2];
    struct am_event_queue queue;
    am_event_queue_init(&queue, storage, AM_COUNTOF(storage));

    const struct am_event* e =
        am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));
    AM_ASSERT(AM_RC_QUEUE_WAS_EMPTY == am_event_queue_push_back(&queue, e));

    /* Both owning push APIs recycle an unreferenced event on failure. */
    struct am_event_queue_policy policy = {.margin = 1};
    e = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));
    AM_ASSERT(AM_RC_ERR == am_event_queue_push(&queue, &alloc, e, policy));
    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, 0));

    e = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));
    am_event_crit_enter();
    AM_ASSERT(
        AM_RC_ERR == am_event_queue_push_unsafe(&queue, &alloc, e, policy)
    );
    am_event_crit_exit();
    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, 0));

    /* Flush a mixture of static and dynamic events using the allocator. */
    static const struct am_event event = {.id = EVT_TEST};
    AM_ASSERT(AM_RC_OK == am_event_queue_push_front(&queue, &event));
    am_event_crit_enter();
    AM_ASSERT(2 == am_event_queue_flush_unsafe(&queue, &alloc));
    am_event_crit_exit();
    AM_ASSERT(2 == am_event_alloc_get_nfree(&alloc, 0));
    AM_ASSERT(am_event_queue_is_empty(&queue));
    am_event_queue_deinit(&queue);
}

static bool test_event_enqueue(
    void* ctx, const struct am_event* event, struct am_event_queue_policy policy
) {
    struct am_event_queue* queue = ctx;
    enum am_rc rc = am_event_queue_try_push_unsafe(queue, event, policy);
    return rc != AM_RC_ERR;
}

static bool test_event_proc(void* ctx, const struct am_event* event) {
    (void)ctx;
    AM_ASSERT(event);
    AM_ASSERT(event->id == EVT_TEST);
    return true;
}

static void test_event_async_publish_two_succeed_two_fail(void) {
    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);

    char pool[2 * AM_POOL_BLOCK_SIZEOF(struct am_event)] AM_ALIGNED(
        AM_ALIGN_MAX
    );
    const int align = AM_ALIGNOF(am_event_t);
    const int block_size = AM_POOL_BLOCK_SIZEOF(struct am_event);
    am_event_alloc_add_pool(&alloc, &pool, sizeof(pool), block_size, align);

    AM_ASSERT(2 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    struct am_event_queue queue[2];

    struct am_event_async_hub hub;
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    struct am_event_async_cfg async_cfg = {
        .alloc = &alloc,
        .subscriptions = subscriptions,
        .subscription_count = AM_COUNTOF(subscriptions),
    };
    am_event_async_init(&hub, &async_cfg, test_event_enqueue);

    { /* async event consumer 1 */
        static const struct am_event* queue_pool[2];
        am_event_queue_init(&queue[0], queue_pool, AM_COUNTOF(queue_pool));

        const int handler_id = 0;
        am_event_async_register_with_id(
            &hub, &queue[0], handler_id, /*prio=*/0
        );

        am_event_async_subscribe(&hub, handler_id, EVT_TEST);
    }
    { /* async event consumer 2 */
        static const struct am_event* queue_pool[2];
        am_event_queue_init(&queue[1], queue_pool, AM_COUNTOF(queue_pool));

        const int handler_id = 1;
        am_event_async_register_with_id(
            &hub, &queue[1], handler_id, /*prio=*/1
        );

        am_event_async_subscribe(&hub, handler_id, EVT_TEST);
    }

    /* publish events */

    struct am_event_queue_policy policy = {.margin = 1};

    const struct am_event* e = NULL;
    e = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    bool published_all = am_event_async_publish(&hub, e, policy);
    AM_ASSERT(published_all);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    e = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));

    published_all = am_event_async_publish(&hub, e, policy);
    AM_ASSERT(!published_all);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    /* consume events */

    enum am_rc rc = AM_RC_OK;

    rc = am_event_queue_pop_front_with_cb(
        &queue[0], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_OK);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    rc = am_event_queue_pop_front_with_cb(
        &queue[0], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_ERR);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    rc = am_event_queue_pop_front_with_cb(
        &queue[1], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_OK);

    AM_ASSERT(2 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    rc = am_event_queue_pop_front_with_cb(
        &queue[1], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_ERR);

    AM_ASSERT(2 == am_event_alloc_get_nfree(&alloc, /*index=*/0));
}

static void test_event_async_publish_one_fail_one_succeeds(void) {
    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);

    char pool[2 * AM_POOL_BLOCK_SIZEOF(struct am_event)] AM_ALIGNED(
        AM_ALIGN_MAX
    );
    const int align = AM_ALIGNOF(am_event_t);
    const int block_size = AM_POOL_BLOCK_SIZEOF(struct am_event);
    am_event_alloc_add_pool(&alloc, &pool, sizeof(pool), block_size, align);

    AM_ASSERT(2 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    struct am_event_queue queue[2];

    struct am_event_async_hub hub;
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    struct am_event_async_cfg async_cfg = {
        .alloc = &alloc,
        .subscriptions = subscriptions,
        .subscription_count = AM_COUNTOF(subscriptions),
    };
    am_event_async_init(&hub, &async_cfg, test_event_enqueue);

    { /* async event consumer 1 */
        static const struct am_event* queue_pool[2];
        am_event_queue_init(&queue[0], queue_pool, AM_COUNTOF(queue_pool));

        const int handler_id = 0;
        am_event_async_register_with_id(
            &hub, &queue[0], handler_id, /*prio=*/0
        );

        am_event_async_subscribe(&hub, handler_id, EVT_TEST);
    }
    { /* async event consumer 2 */
        static const struct am_event* queue_pool[3];
        am_event_queue_init(&queue[1], queue_pool, AM_COUNTOF(queue_pool));

        const int handler_id = 1;
        am_event_async_register_with_id(
            &hub, &queue[1], handler_id, /*prio=*/1
        );

        am_event_async_subscribe(&hub, handler_id, EVT_TEST);
    }

    /* publish event */

    struct am_event_queue_policy policy = {.margin = 1};

    const struct am_event* e = NULL;
    e = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    bool published_all = am_event_async_publish(&hub, e, policy);
    AM_ASSERT(published_all);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    e = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));

    published_all = am_event_async_publish(&hub, e, policy);
    AM_ASSERT(!published_all);

    AM_ASSERT(0 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    /* consume events */

    enum am_rc rc = AM_RC_OK;

    rc = am_event_queue_pop_front_with_cb(
        &queue[0], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_OK);

    AM_ASSERT(0 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    rc = am_event_queue_pop_front_with_cb(
        &queue[1], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_OK);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    rc = am_event_queue_pop_front_with_cb(
        &queue[0], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_ERR);

    AM_ASSERT(1 == am_event_alloc_get_nfree(&alloc, /*index=*/0));

    rc = am_event_queue_pop_front_with_cb(
        &queue[1], &alloc, test_event_proc, /*ctx=*/NULL
    );
    AM_ASSERT(rc == AM_RC_OK);

    AM_ASSERT(2 == am_event_alloc_get_nfree(&alloc, /*index=*/0));
}

/* Record enqueue order directly, independently of AO dispatch order. */
struct test_async_order {
    int ids[3];
    int count;
};

struct test_async_recipient {
    struct test_async_order* order;
    int id;
};

static bool test_async_record(
    void* ctx, const struct am_event* event, struct am_event_queue_policy policy
) {
    (void)policy;
    struct test_async_recipient* me = ctx;
    AM_ASSERT(event->id == EVT_TEST);
    AM_ASSERT(me->order->count < AM_COUNTOF(me->order->ids));
    me->order->ids[me->order->count++] = me->id;
    return true;
}

/* cppcheck-suppress-begin constParameterCallback */
/* A NULL context is valid, and different hubs can use different callbacks. */
static bool test_async_null_context(
    void* ctx, const struct am_event* event, struct am_event_queue_policy policy
) {
    (void)policy;
    AM_ASSERT(!ctx);
    AM_ASSERT(event->id == EVT_TEST);
    return false;
}
/* cppcheck-suppress-end constParameterCallback */

static void test_event_async_common_callback(void) {
    struct am_event_async_hub hub;
    struct am_event_subscription sub[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .subscriptions = sub, .subscription_count = AM_COUNTOF(sub)
        },
        test_async_null_context
    );
    struct am_event_async_hub other;
    am_event_async_init(
        &other, &(struct am_event_async_cfg){0}, test_async_record
    );
    struct test_async_order order = {0};
    struct test_async_recipient recipient = {.order = &order, .id = 0};
    struct am_event event = {.id = EVT_TEST};
    struct am_event_queue_policy policy = {0};

    am_event_async_register_with_id(&hub, NULL, 0, AM_PRIO_MIN);
    am_event_async_register_with_id(&other, &recipient, 0, AM_PRIO_MIN);
    am_event_async_subscribe(&hub, 0, EVT_TEST);
    AM_ASSERT(!am_event_async_post(&hub, 0, &event, policy));
    AM_ASSERT(!am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(am_event_async_post(&other, 0, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);

    am_event_async_unregister(&hub, 0);
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    am_event_async_init(
        &hub, &(struct am_event_async_cfg){0}, test_async_null_context
    );
    am_event_async_register_with_id(&hub, NULL, 0, AM_PRIO_MAX);
    AM_ASSERT(!am_event_async_post(&hub, 0, &event, policy));
    am_event_async_unregister(&hub, 0);
    am_event_async_unregister(&other, 0);
}

/* The handler with the lower ID has the higher priority. Verify that
 * publication uses priority, while posting and exclusion use handler ID. */
static void test_event_async_priority(void) {
    struct am_event_async_hub hub;
    struct am_event_subscription sub[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .subscriptions = sub, .subscription_count = AM_COUNTOF(sub)
        },
        test_async_record
    );
    struct test_async_order order = {0};
    struct test_async_recipient high = {.order = &order, .id = 0};
    struct test_async_recipient low = {.order = &order, .id = 1};
    struct am_event event = {.id = EVT_TEST};
    struct am_event_queue_policy policy = {0};

    am_event_async_register_with_id(&hub, &low, 1, 0);
    am_event_async_register_with_id(&hub, &high, 0, AM_PRIO_MAX);
    am_event_async_subscribe(&hub, 1, EVT_TEST);
    am_event_async_subscribe(&hub, 0, EVT_TEST);

    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 2 && order.ids[0] == 0 && order.ids[1] == 1);

    order.count = 0;
    policy.exclude = 1;
    policy.exclude_id = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 1);

    order.count = 0;
    policy = (struct am_event_queue_policy){0};
    AM_ASSERT(am_event_async_post(&hub, 0, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);

    /* IDs can be reused only after hub reinitialization. */
    am_event_async_unregister(&hub, 0);
    am_event_async_unregister(&hub, 1);
    order.count = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 0);
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .subscriptions = sub, .subscription_count = AM_COUNTOF(sub)
        },
        test_async_record
    );
    am_event_async_register_with_id(&hub, &high, 0, 0);
    am_event_async_register_with_id(&hub, &low, 1, AM_PRIO_MAX);
    order.count = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 0); /* Old subscriptions were removed. */
    am_event_async_subscribe(&hub, 0, EVT_TEST);
    am_event_async_subscribe(&hub, 1, EVT_TEST);
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 2 && order.ids[0] == 1 && order.ids[1] == 0);
    am_event_async_unregister(&hub, 0);
    am_event_async_unregister(&hub, 1);
}

/* Equal priorities are allowed. The order is independent of registration
 * order and remains stable when another handler is removed. */
static void test_event_async_equal_priority(void) {
    struct am_event_async_hub hub;
    struct am_event_subscription sub[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .subscriptions = sub, .subscription_count = AM_COUNTOF(sub)
        },
        test_async_record
    );
    struct test_async_order order = {0};
    struct test_async_recipient first = {.order = &order, .id = 0};
    struct test_async_recipient second = {.order = &order, .id = 1};
    struct am_event event = {.id = EVT_TEST};
    struct am_event_queue_policy policy = {0};

    am_event_async_register_with_id(&hub, &second, 1, AM_PRIO_MIN);
    am_event_async_register_with_id(&hub, &first, 0, AM_PRIO_MIN);
    am_event_async_subscribe(&hub, 1, EVT_TEST);
    am_event_async_subscribe(&hub, 0, EVT_TEST);
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 2 && order.ids[0] == 0 && order.ids[1] == 1);

#if AM_EVT_HANDLERS_NUM_MAX > 2
    /* A higher priority outranks both equal-priority handlers. */
    struct test_async_recipient high = {.order = &order, .id = 2};
    am_event_async_register_with_id(&hub, &high, 2, AM_PRIO_MAX);
    am_event_async_subscribe(&hub, 2, EVT_TEST);
    order.count = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(
        order.count == 3 && order.ids[0] == 2 && order.ids[1] == 0 &&
        order.ids[2] == 1
    );
#endif

    /* Removing a handler must not disturb another handler at its priority. */
    am_event_async_unregister(&hub, 0);
    order.count = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
#if AM_EVT_HANDLERS_NUM_MAX > 2
    AM_ASSERT(order.count == 2 && order.ids[0] == 2 && order.ids[1] == 1);
    am_event_async_unregister(&hub, 2);
#else
    AM_ASSERT(order.count == 1 && order.ids[0] == 1);
#endif
    am_event_async_unregister(&hub, 1);
}

/* Publish to a few subscribers in a full hub. Verify that clearing the
 * local subscription mask preserves other subscribers and future publishes,
 * and that publications with no eligible recipients release dynamic events. */
static void test_event_async_sparse_subscriptions(void) {
    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);
    char pool[AM_POOL_BLOCK_SIZEOF(struct am_event)] AM_ALIGNED(AM_ALIGN_MAX);
    am_event_alloc_add_pool(
        &alloc, pool, sizeof(pool), sizeof(pool), AM_ALIGNOF(am_event_t)
    );

    struct am_event_async_hub hub;
    struct am_event_subscription sub[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .alloc = &alloc,
            .subscriptions = sub,
            .subscription_count = AM_COUNTOF(sub)
        },
        test_async_record
    );
    const int last = AM_EVT_HANDLERS_NUM_MAX - 1;
    struct test_async_order order = {0};
    struct test_async_recipient first = {.order = &order, .id = 0};
    struct test_async_recipient second = {.order = &order, .id = last};
    struct am_event event = {.id = EVT_TEST};
    struct am_event_queue_policy policy = {0};

    /* Both subscribers precede all the nonsubscribers in priority order.
     * Their IDs occupy different mask bytes in a hub with >8 slots. */
    am_event_async_register_with_id(&hub, &first, 0, AM_PRIO_MAX);
#if AM_EVT_HANDLERS_NUM_MAX > 2
    struct test_async_recipient unused = {.order = &order, .id = -1};
    for (int id = 1; id < last; ++id) {
        am_event_async_register_with_id(&hub, &unused, id, AM_PRIO_MIN);
    }
#endif
    am_event_async_register_with_id(&hub, &second, last, AM_PRIO_MAX);

    /* No subscribers, even though all handlers are registered. */
    const struct am_event* dynamic =
        am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));
    AM_ASSERT(am_event_async_publish(&hub, dynamic, policy));
    AM_ASSERT(order.count == 0);
    AM_ASSERT(am_event_alloc_get_nfree(&alloc, 0) == 1);

    am_event_async_subscribe(&hub, 0, EVT_TEST);
    am_event_async_subscribe(&hub, last, EVT_TEST);
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 2 && order.ids[0] == 0 && order.ids[1] == last);

    /* Exclude one subscriber without changing its live subscription. */
    order.count = 0;
    policy.exclude = 1;
    policy.exclude_id = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == last);

    /* Excluding the only subscriber leaves no eligible recipients. */
    order.count = 0;
    am_event_async_unsubscribe(&hub, last, EVT_TEST);
    dynamic = am_event_allocate(&alloc, EVT_TEST, sizeof(struct am_event));
    AM_ASSERT(am_event_async_publish(&hub, dynamic, policy));
    AM_ASSERT(order.count == 0);
    AM_ASSERT(am_event_alloc_get_nfree(&alloc, 0) == 1);

    policy.exclude = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);

    /* An out-of-range exclusion is a no-op, as before. */
    order.count = 0;
    policy.exclude = 1;
    policy.exclude_id = AM_EVT_HANDLERS_NUM_MAX;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);
    order.count = 0;
    policy.exclude_id = AM_EVENT_PUBLISHER_ID_NONE;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);

    /* Reinitialize with the last subscriber at a lower priority.
     * It must still be visited after the nonsubscribing handlers. */
    for (int id = 0; id < AM_EVT_HANDLERS_NUM_MAX; ++id) {
        am_event_async_unregister(&hub, id);
    }
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .alloc = &alloc,
            .subscriptions = sub,
            .subscription_count = AM_COUNTOF(sub)
        },
        test_async_record
    );
    am_event_async_register_with_id(&hub, &first, 0, AM_PRIO_MAX);
#if AM_EVT_HANDLERS_NUM_MAX > 2
    for (int id = 1; id < last; ++id) {
        am_event_async_register_with_id(&hub, &unused, id, AM_PRIO_MIN);
    }
#endif
    am_event_async_register_with_id(&hub, &second, last, AM_PRIO_MIN);
    am_event_async_subscribe(&hub, 0, EVT_TEST);
    am_event_async_subscribe(&hub, last, EVT_TEST);
    order.count = 0;
    policy.exclude = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 2 && order.ids[0] == 0 && order.ids[1] == last);

    for (int id = 0; id < AM_EVT_HANDLERS_NUM_MAX; ++id) {
        am_event_async_unregister(&hub, id);
    }
}

/* Simulate a context switch immediately after the high-priority delivery.
 * Retire the low-priority subscriber before its turn in the snapshot. */
static struct am_event_async_hub* async_retire_hub;
#if AM_EVT_HANDLERS_NUM_MAX > 2
static struct test_async_recipient* async_replacement;
#endif
static struct test_async_order* async_retire_order;
static bool async_locked;
static int async_lock_count;

static void test_async_crit_enter(void) {
    AM_ASSERT(!async_locked);
    async_locked = true;
    ++async_lock_count;
}

static void test_async_crit_exit(void) {
    AM_ASSERT(async_locked);
    async_locked = false;
    if (async_retire_hub && async_retire_order->count == 1) {
        struct am_event_async_hub* hub = async_retire_hub;
        async_retire_hub = NULL;
        am_event_crit_enter();
        am_event_async_unregister_unsafe(hub, 1);
        AM_ASSERT(async_locked);
        AM_ASSERT(AM_EVENT_ASYNC_RETIRED == hub->handler_priorities[1]);
        AM_ASSERT(!hub->contexts[1]);
        am_event_crit_exit();
#if AM_EVT_HANDLERS_NUM_MAX > 2
        am_event_async_register_with_id(hub, async_replacement, 2, AM_PRIO_MAX);
        am_event_async_subscribe(hub, 2, EVT_TEST);
#endif
    }
}

static void test_event_async_retirement(void) {
    struct am_event_async_hub hub;
    struct am_event_subscription sub[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    struct test_async_order order = {0};
    struct test_async_recipient high = {.order = &order, .id = 0};
    struct test_async_recipient low = {.order = &order, .id = 1};
#if AM_EVT_HANDLERS_NUM_MAX > 2
    struct test_async_recipient replacement = {.order = &order, .id = 2};
#endif
    struct am_event event = {.id = EVT_TEST};
    struct am_event_queue_policy policy = {0};

    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .subscriptions = sub, .subscription_count = AM_COUNTOF(sub)
        },
        test_async_record
    );
    am_event_async_register_with_id(&hub, &high, 0, AM_PRIO_MAX);
    am_event_async_register_with_id(&hub, &low, 1, 0);
    am_event_async_subscribe(&hub, 0, EVT_TEST);
    am_event_async_subscribe(&hub, 1, EVT_TEST);

    void (*old_enter)(void) = am_event_crit_enter;
    void (*old_exit)(void) = am_event_crit_exit;
    async_retire_hub = &hub;
    async_retire_order = &order;
#if AM_EVT_HANDLERS_NUM_MAX > 2
    async_replacement = &replacement;
#endif
    am_event_register_crit(test_async_crit_enter, test_async_crit_exit);

    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(!async_retire_hub && !async_locked);
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);

    order.count = 0;
    async_lock_count = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    /* One snapshot and one lock per live recipient. */
#if AM_EVT_HANDLERS_NUM_MAX > 2
    AM_ASSERT(async_lock_count == 3);
    AM_ASSERT(order.count == 2 && order.ids[0] == 0 && order.ids[1] == 2);
    am_event_async_unregister(&hub, 2);
#else
    AM_ASSERT(async_lock_count == 2);
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);
#endif

    /* Unsubscribing all keeps the handler available for direct posting. */
    am_event_async_unsubscribe_all(&hub, 0);
    order.count = 0;
    AM_ASSERT(am_event_async_publish(&hub, &event, policy));
    AM_ASSERT(order.count == 0);
    AM_ASSERT(am_event_async_post(&hub, 0, &event, policy));
    AM_ASSERT(order.count == 1 && order.ids[0] == 0);

    /* Popping a static event acquires only the queue lock. */
    struct am_event_queue queue;
    const struct am_event* pool[1];
    am_event_queue_init(&queue, pool, AM_COUNTOF(pool));
    AM_ASSERT(
        AM_RC_QUEUE_WAS_EMPTY == am_event_queue_push_back(&queue, &event)
    );
    async_lock_count = 0;
    enum am_rc rc = am_event_queue_pop_front_with_cb(
        &queue, /*alloc=*/NULL, test_event_pop_handle, &event
    );
    AM_ASSERT(AM_RC_OK == rc);
    AM_ASSERT(async_lock_count == 1);
    am_event_queue_deinit(&queue);

    /* Freeing a static event directly must not acquire the lock either. */
    async_lock_count = 0;
    am_event_free(NULL, &event);
    AM_ASSERT(async_lock_count == 0);
    am_event_async_unregister(&hub, 0);
    AM_ASSERT(AM_EVENT_ASYNC_RETIRED == hub.handler_priorities[1]);
    AM_ASSERT(!hub.contexts[1]);
    am_event_register_crit(old_enter, old_exit);
    async_retire_order = NULL;
#if AM_EVT_HANDLERS_NUM_MAX > 2
    async_replacement = NULL;
#endif
}

struct test_event_sync_unregister_ctx {
    struct am_event_sync_hub* hub;
    int handler_id;
    int called;
};

static bool test_event_sync_handler(
    void* ctx, const struct am_event* event, void* out, int out_size
) {
    (void)event;
    (void)out;
    (void)out_size;

    int* called = ctx;
    ++*called;

    return true;
}

static bool test_event_sync_unregister_handler(
    void* ctx, const struct am_event* event, void* out, int out_size
) {
    (void)event;
    (void)out;
    (void)out_size;

    struct test_event_sync_unregister_ctx* test_ctx = ctx;
    ++test_ctx->called;

    am_event_sync_unregister(test_ctx->hub, test_ctx->handler_id);

    return true;
}

#if AM_EVT_HANDLERS_NUM_MAX > 2
struct test_event_sync_replace_ctx {
    struct am_event_sync_hub* hub;
    int handler_id;
    int called;
    int replacement_called;
};

static bool test_event_sync_replace_handler(
    void* ctx, const struct am_event* event, void* out, int out_size
) {
    (void)event;
    (void)out;
    (void)out_size;

    struct test_event_sync_replace_ctx* test_ctx = ctx;
    ++test_ctx->called;

    am_event_sync_unregister(test_ctx->hub, test_ctx->handler_id);

    int handler_id = am_event_sync_register(
        test_ctx->hub,
        "replacement",
        test_event_sync_handler,
        &test_ctx->replacement_called
    );
    AM_ASSERT(handler_id == 2);
    am_event_sync_subscribe(test_ctx->hub, handler_id, EVT_TEST);

    return true;
}
#endif

static void test_event_sync_publish_handler_unregisters_later_handler(void) {
    struct am_event_sync_hub hub;
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];

    struct am_event_sync_cfg cfg = {
        .subscriptions = subscriptions,
        .subscription_count = AM_COUNTOF(subscriptions)
    };
    am_event_sync_init(&hub, &cfg);

    int later_called = 0;

    /*
     * Register the target first so it gets the lower handler ID.
     *
     * Synchronous publish processes the most significant subscribed handler
     * bit first, therefore the handler registered below executes before this
     * one.
     */
    int later_id = am_event_sync_register(
        &hub, "later", test_event_sync_handler, &later_called
    );

    struct test_event_sync_unregister_ctx ctx = {
        .hub = &hub,
        .handler_id = later_id,
    };

    int first_id = am_event_sync_register(
        &hub, "first", test_event_sync_unregister_handler, &ctx
    );

    AM_ASSERT(first_id > later_id);

    am_event_sync_subscribe(&hub, later_id, EVT_TEST);
    am_event_sync_subscribe(&hub, first_id, EVT_TEST);

    const struct am_event event = {
        .id = EVT_TEST,
    };

    bool published_all = am_event_sync_publish(&hub, &event);

    AM_ASSERT(published_all);
    AM_ASSERT(ctx.called == 1);
    AM_ASSERT(later_called == 0);
}

#if AM_EVT_HANDLERS_NUM_MAX > 2
static void test_event_sync_publish_fresh_id(void) {
    struct am_event_sync_hub hub;
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];

    struct am_event_sync_cfg cfg = {
        .subscriptions = subscriptions,
        .subscription_count = AM_COUNTOF(subscriptions)
    };
    am_event_sync_init(&hub, &cfg);

    int old_handler_called = 0;

    int later_id = am_event_sync_register(
        &hub, "old", test_event_sync_handler, &old_handler_called
    );

    struct test_event_sync_replace_ctx ctx = {
        .hub = &hub,
        .handler_id = later_id,
    };

    int first_id = am_event_sync_register(
        &hub, "first", test_event_sync_replace_handler, &ctx
    );

    AM_ASSERT(first_id > later_id);

    am_event_sync_subscribe(&hub, later_id, EVT_TEST);
    am_event_sync_subscribe(&hub, first_id, EVT_TEST);

    const struct am_event event = {
        .id = EVT_TEST,
    };

    bool published_all = am_event_sync_publish(&hub, &event);

    AM_ASSERT(published_all);
    AM_ASSERT(ctx.called == 1);

    /*
     * Neither the retired handler nor the newly registered handler may
     * receive the event from the original publication snapshot.
     */
    AM_ASSERT(old_handler_called == 0);
    AM_ASSERT(ctx.replacement_called == 0);
    am_event_sync_unregister(&hub, first_id);
    AM_ASSERT(am_event_sync_publish(&hub, &event));
    AM_ASSERT(ctx.replacement_called == 1);
    am_event_sync_unregister(&hub, 2);
}
#endif

/* An observer can retire the direct-post recipient before delivery. */
static int observer_replacement_called;

static void test_sync_retire_observer(
    struct am_event_sync_hub* hub, int handler_id, const struct am_event* event
) {
    (void)event;
    am_event_sync_unregister(hub, handler_id);
    int id = am_event_sync_register(
        hub,
        "replacement",
        test_event_sync_handler,
        &observer_replacement_called
    );
    AM_ASSERT(id == 1);
    am_event_sync_observe(hub, NULL);
}

static void test_event_sync_post_retirement(void) {
    struct am_event_sync_hub hub;
    am_event_sync_init(&hub, &(struct am_event_sync_cfg){0});
    int called = 0;
    int id =
        am_event_sync_register(&hub, "old", test_event_sync_handler, &called);
    AM_ASSERT(id == 0);
    const struct am_event event = {.id = EVT_TEST};
    observer_replacement_called = 0;
    am_event_sync_observe(&hub, test_sync_retire_observer);
    AM_ASSERT(!am_event_sync_post(&hub, id, &event));
    AM_ASSERT(called == 0 && observer_replacement_called == 0);
    AM_ASSERT(am_event_sync_post(&hub, 1, &event));
    AM_ASSERT(observer_replacement_called == 1);
    am_event_sync_unregister(&hub, 1);

    /* Reinitialization makes IDs available again. */
    am_event_sync_init(&hub, &(struct am_event_sync_cfg){0});
    id = am_event_sync_register(&hub, NULL, test_event_sync_handler, &called);
    AM_ASSERT(id == 0);
    am_event_sync_unregister(&hub, id);
}

/* Exhaust the lifetime ID capacity with at most one live handler. */
static void test_event_sync_capacity(bool exhausted) {
    struct am_event_sync_hub hub;
    am_event_sync_init(&hub, &(struct am_event_sync_cfg){0});
    int called = 0;
    for (int i = 0; i < AM_EVT_HANDLERS_NUM_MAX; ++i) {
        int id = am_event_sync_register(
            &hub, NULL, test_event_sync_handler, &called
        );
        AM_ASSERT(id == i);
        am_event_sync_unregister(&hub, id);
    }
    if (exhausted) {
        expected_assert_file = "event_sync.c";
        (void)am_event_sync_register(
            &hub, NULL, test_event_sync_handler, &called
        );
        expected_assert_file = NULL;
    }
}

static void test_event_async_reject_retired(const char* operation) {
    struct am_event_async_hub hub;
    struct am_event_subscription sub[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];
    am_event_async_init(
        &hub,
        &(struct am_event_async_cfg){
            .subscriptions = sub, .subscription_count = AM_COUNTOF(sub)
        },
        test_async_null_context
    );
    am_event_async_register_with_id(&hub, NULL, 0, AM_PRIO_MIN);
    am_event_async_unregister(&hub, 0);

    expected_assert_file = "event_async.c";
    if (strcmp(operation, "--register-retired") == 0) {
        am_event_async_register_with_id(&hub, NULL, 0, AM_PRIO_MIN);
    } else if (strcmp(operation, "--post-retired") == 0) {
        const struct am_event event = {.id = EVT_TEST};
        (void)am_event_async_post(
            &hub, 0, &event, (struct am_event_queue_policy){0}
        );
    } else if (strcmp(operation, "--subscribe-retired") == 0) {
        am_event_async_subscribe(&hub, 0, EVT_TEST);
    } else if (strcmp(operation, "--unsubscribe-retired") == 0) {
        am_event_async_unsubscribe(&hub, 0, EVT_TEST);
    } else if (strcmp(operation, "--unsubscribe-all-retired") == 0) {
        am_event_async_unsubscribe_all(&hub, 0);
    } else if (strcmp(operation, "--unregister-retired") == 0) {
        am_event_async_unregister(&hub, 0);
    } else {
        AM_ASSERT(0);
    }
    expected_assert_file = NULL;
}

/* Compare mixed FIFO/LIFO operations against a linear reference queue. */
static void test_event_queue_mixed(void) {
    enum { CAPACITY_MAX = 65, NUM_OPERATIONS = 2000 };
    static const struct am_event a = {.id = AM_EVT_USER};
    static const struct am_event b = {.id = AM_EVT_USER + 1};
    const struct am_event* storage[CAPACITY_MAX];
    const struct am_event* model[CAPACITY_MAX];
    uint32_t state = 42;

    for (int capacity = 1; capacity <= CAPACITY_MAX; ++capacity) {
        struct am_event_queue q;
        int count = 0;
        int nfree_min = capacity;
        am_event_queue_init(&q, storage, capacity);

        for (int i = 0; i < NUM_OPERATIONS; ++i) {
            /* Deterministic pseudo-random sequence, independent of libc. */
            state = (state * 1664525U) + 1013904223U;
            uint32_t r = state >> 8U;
            unsigned op = r % 3U;
            const struct am_event* e = (r & 4U) ? &a : &b;

            if (count == 0 || (count < capacity && op != 2U)) {
                enum am_rc rc = AM_RC_ERR;
                if (op == 0) {
                    rc = am_event_queue_push_front(&q, e);
                    memmove(
                        (void*)(model + 1),
                        (const void*)model,
                        (size_t)count * sizeof(*model)
                    );
                    model[0] = e;
                } else {
                    rc = am_event_queue_push_back(&q, e);
                    model[count] = e;
                }
                AM_ASSERT(rc == (count ? AM_RC_OK : AM_RC_QUEUE_WAS_EMPTY));
                ++count;
                nfree_min = AM_MIN(nfree_min, capacity - count);
            } else {
                enum am_rc rc = am_event_queue_pop_front_with_cb(
                    &q, NULL, test_event_pop_handle, AM_CAST(void*, model[0])
                );
                AM_ASSERT(rc == AM_RC_OK);
                --count;
                memmove(
                    (void*)model,
                    (const void*)(model + 1),
                    (size_t)count * sizeof(*model)
                );
            }

            am_event_crit_enter();
            AM_ASSERT(am_event_queue_get_nbusy_unsafe(&q) == count);
            for (int j = 0; j < count; ++j) {
                AM_ASSERT(am_event_queue_peek_unsafe(&q, j) == model[j]);
            }
            AM_ASSERT(am_event_queue_peek_unsafe(&q, count) == NULL);
            am_event_crit_exit();
            AM_ASSERT(am_event_queue_get_nfree_min(&q) == nfree_min);
        }
        am_event_crit_enter();
        AM_ASSERT(am_event_queue_flush_unsafe(&q, NULL) == count);
        am_event_crit_exit();
        am_event_queue_deinit(&q);
    }
}

/* Exercise ring wraparound at the maximum supported capacity. */
static void test_event_queue_max_capacity(void) {
    static const struct am_event* storage[UINT16_MAX];
    static const struct am_event a = {.id = AM_EVT_USER};
    static const struct am_event b = {.id = AM_EVT_USER + 1};
    struct am_event_queue q;
    int capacity = AM_COUNTOF(storage);
    am_event_queue_init(&q, storage, capacity);
    AM_ASSERT(am_event_queue_get_capacity(&q) == capacity);

    for (int i = 0; i < capacity; ++i) {
        am_event_queue_push_back(&q, &a);
    }
    AM_ASSERT(am_event_queue_get_nbusy_unsafe(&q) == capacity);
    AM_ASSERT(am_event_queue_get_nfree_min(&q) == 0);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, capacity - 1) == &a);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, capacity) == NULL);

    enum am_rc rc = am_event_queue_pop_front_with_cb(&q, NULL, NULL, NULL);
    AM_ASSERT(AM_RC_OK == rc);
    am_event_queue_push_back(&q, &b);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, capacity - 1) == &b);
    AM_ASSERT(am_event_queue_flush_unsafe(&q, NULL) == capacity);
    AM_ASSERT(am_event_queue_is_empty(&q));

    /* A fresh queue starts at index zero; LIFO insertion wraps to the end. */
    am_event_queue_deinit(&q);
    am_event_queue_init(&q, storage, capacity);
    am_event_queue_push_front(&q, &b);
    am_event_queue_push_front(&q, &a);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, 0) == &a);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, 1) == &b);
    /* The derived write index before wrapping can exceed UINT16_MAX. */
    am_event_queue_push_back(&q, &b);
    am_event_queue_push_back(&q, &a);
    am_event_queue_push_back(&q, &b);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, 2) == &b);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, 3) == &a);
    AM_ASSERT(am_event_queue_peek_unsafe(&q, 4) == &b);
    AM_ASSERT(am_event_queue_flush_unsafe(&q, NULL) == 5);
    am_event_queue_deinit(&q);
}

int main(int argc, char** argv) {
    if (argc == 2) {
        if (strcmp(argv[1], "--sync-exhausted") == 0) {
            test_event_sync_capacity(true);
        } else {
            test_event_async_reject_retired(argv[1]);
        }
        /* The invalid operation must not return normally. */
        return EXIT_FAILURE;
    }
    AM_ASSERT(argc == 1);
    const int align = AM_ALIGNOF(am_event_t);
    {
        struct am_event_alloc ea;
        am_event_alloc_init(&ea);
        am_event_alloc_add_pool(&ea, &buf1, sizeof(buf1), sizeof(buf1), align);

        test_allocate(&ea, sizeof(buf1), /*pool_index_plus_one=*/1);
        test_allocate(&ea, sizeof(buf1) - 1, /*pool_index_plus_one=*/1);
    }
    {
        struct am_event_alloc ea;
        am_event_alloc_init(&ea);
        am_event_alloc_add_pool(&ea, &buf1, sizeof(buf1), sizeof(buf1), align);
        am_event_alloc_add_pool(&ea, &buf2, sizeof(buf2), sizeof(buf2), align);

        test_allocate(&ea, sizeof(buf1), /*pool_index_plus_one=*/1);
        test_allocate(&ea, sizeof(buf1) + 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2), /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) - 1, /*pool_index_plus_one=*/2);
    }
    {
        struct am_event_alloc ea;
        am_event_alloc_init(&ea);
        am_event_alloc_add_pool(&ea, &buf1, sizeof(buf1), sizeof(buf1), align);
        am_event_alloc_add_pool(&ea, &buf2, sizeof(buf2), sizeof(buf2), align);
        am_event_alloc_add_pool(&ea, &buf3, sizeof(buf3), sizeof(buf3), align);

        test_allocate(&ea, sizeof(buf1), /*pool_index_plus_one=*/1);
        test_allocate(&ea, sizeof(buf2), /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf1) + 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) - 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) + 1, /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3) - 1, /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3), /*pool_index_plus_one=*/3);
    }
    {
        struct am_event_alloc ea;
        am_event_alloc_init(&ea);
        am_event_alloc_add_pool(&ea, &buf1, sizeof(buf1), sizeof(buf1), align);
        am_event_alloc_add_pool(&ea, &buf2, sizeof(buf2), sizeof(buf2), align);
        am_event_alloc_add_pool(&ea, &buf3, sizeof(buf3), sizeof(buf3), align);
        am_event_alloc_add_pool(&ea, &buf4, sizeof(buf4), sizeof(buf4), align);

        test_allocate(&ea, sizeof(buf1), /*pool_index_plus_one=*/1);
        test_allocate(&ea, sizeof(buf1) + 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2), /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) - 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) + 1, /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3) - 1, /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3), /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3) + 1, /*pool_index_plus_one=*/4);
        test_allocate(&ea, sizeof(buf4) - 1, /*pool_index_plus_one=*/4);
        test_allocate(&ea, sizeof(buf4), /*pool_index_plus_one=*/4);
    }
    {
        struct am_event_alloc ea;
        am_event_alloc_init(&ea);
        am_event_alloc_add_pool(&ea, &buf1, sizeof(buf1), sizeof(buf1), align);
        am_event_alloc_add_pool(&ea, &buf2, sizeof(buf2), sizeof(buf2), align);
        am_event_alloc_add_pool(&ea, &buf3, sizeof(buf3), sizeof(buf3), align);
        am_event_alloc_add_pool(&ea, &buf4, sizeof(buf4), sizeof(buf4), align);
        am_event_alloc_add_pool(&ea, &buf5, sizeof(buf5), sizeof(buf5), align);

        test_allocate(&ea, sizeof(buf1), /*pool_index_plus_one=*/1);
        test_allocate(&ea, sizeof(buf1) + 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2), /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) - 1, /*pool_index_plus_one=*/2);
        test_allocate(&ea, sizeof(buf2) + 1, /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3) - 1, /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3), /*pool_index_plus_one=*/3);
        test_allocate(&ea, sizeof(buf3) + 1, /*pool_index_plus_one=*/4);
        test_allocate(&ea, sizeof(buf4) - 1, /*pool_index_plus_one=*/4);
        test_allocate(&ea, sizeof(buf4), /*pool_index_plus_one=*/4);
        test_allocate(&ea, sizeof(buf4) + 1, /*pool_index_plus_one=*/5);
        test_allocate(&ea, sizeof(buf5) - 1, /*pool_index_plus_one=*/5);
        test_allocate(&ea, sizeof(buf5), /*pool_index_plus_one=*/5);
    }

    test_all_pools();
    test_am_event_queue(/*capacity=*/1, /*rdwr_num=*/0);
    test_am_event_queue(/*capacity=*/1, /*rdwr_num=*/1);
    test_am_event_queue(/*capacity=*/2, /*rdwr_num=*/1);
    test_am_event_queue(/*capacity=*/3, /*rdwr_num=*/3);

    test_event_queue_mixed();
    test_event_queue_max_capacity();
    test_event_queue_allocator();
    test_event_async_publish_two_succeed_two_fail();
    test_event_async_publish_one_fail_one_succeeds();
    test_event_async_common_callback();
    test_event_async_priority();
    test_event_async_equal_priority();
    test_event_async_sparse_subscriptions();
    test_event_async_retirement();

    test_event_sync_publish_handler_unregisters_later_handler();
#if AM_EVT_HANDLERS_NUM_MAX > 2
    test_event_sync_publish_fresh_id();
#endif
    test_event_sync_post_retirement();
    test_event_sync_capacity(false);

    return 0;
}
