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

#include <stdarg.h>
#include <stddef.h>
#include <string.h>

#include "common/alignment.h"
#include "common/compiler.h"
#include "common/macros.h"
#include "event/event_common.h"
#include "event/event_async.h"
#include "event/event_pool.h"
#include "strlib/strlib.h"
#include "hsm/hsm.h"
#include "ao/ao.h"
#include "pal/pal.h"

#define AM_EVT_PUB AM_EVT_USER
#define AM_EVT_QUIT (AM_EVT_USER + 1)
#define AM_AO_EVT_PUB_MAX (AM_EVT_QUIT + 1)

struct test_publish {
    struct am_hsm hsm;
    struct am_ao ao;
    AM_PRINTF(1, 0) void (*log)(const char* fmt, ...);
    char log_buf[256];
};

static struct test_publish m_publish;

static enum am_rc publish_s(struct am_hsm* hsm, const struct am_event* event) {
    struct test_publish* me = AM_CONTAINER_OF(hsm, struct test_publish, hsm);
    switch (event->id) {
    case AM_EVT_PUB:
        me->log("s-PUB;");
        return am_hsm_handled(hsm);
    case AM_EVT_QUIT:
        am_ao_stop(&me->ao);
        return am_hsm_handled(hsm);
    default:
        break;
    }
    return am_hsm_super(hsm, am_hsm_top);
}

static enum am_rc publish_initial(
    struct am_hsm* hsm, const struct am_event* event
) {
    (void)event;
    struct test_publish* me = AM_CONTAINER_OF(hsm, struct test_publish, hsm);
    am_ao_subscribe(&me->ao, AM_EVT_PUB);
    am_ao_subscribe(&me->ao, AM_EVT_QUIT);
    return am_hsm_tran(hsm, publish_s);
}

static void publish_init(AM_PRINTF(1, 0) void (*log)(const char* fmt, ...)) {
    struct test_publish* me = &m_publish;

    am_hsm_init(&me->hsm, publish_initial);
    am_ao_init_hsm(&me->ao, &me->hsm);

    me->log = log;
}

static AM_PRINTF(1, 0) void publish_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    struct test_publish* me = &m_publish;
    str_vlcatf(me->log_buf, (int)sizeof(me->log_buf), fmt, ap);
    va_end(ap);
}

static void test_publish(void) {
    am_pal_global_init(/*arg=*/NULL);

    char m_event_pool[1][16] AM_ALIGNED(AM_ALIGN_MAX);

    struct am_event_alloc alloc;
    am_event_alloc_init(&alloc);
    am_event_alloc_add_pool(
        &alloc,
        m_event_pool,
        sizeof(m_event_pool),
        sizeof(m_event_pool[0]),
        AM_ALIGN_MAX
    );

    struct am_event_subscription
        subscriptions[AM_EVT_SUB_COUNT(AM_AO_EVT_PUB_MAX)];

    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter,
        .crit_exit = am_crit_exit,
        .async = {
            .alloc = &alloc,
            .subscriptions = subscriptions,
            .subscription_count = AM_COUNTOF(subscriptions),
        }
    });

    publish_init(publish_log);

    struct test_publish* me = &m_publish;

    const struct am_event* m_queue_publish[1];

    am_ao_start(
        &me->ao,
        &(struct am_ao_cfg){
            .name = "publish",
            .prio = am_ao_prio_make(AM_PRIO_MAX),
            .queue = m_queue_publish,
            .queue_size = AM_COUNTOF(m_queue_publish),
        }
    );

    am_ao_step();

    static const struct am_event event = {.id = AM_EVT_PUB};

    am_ao_publish(&event);

    am_ao_step();

    const char* expected = "s-PUB";
    AM_ASSERT(0 == strncmp(m_publish.log_buf, expected, strlen(expected)));
    m_publish.log_buf[0] = '\0';

    am_ao_step();
    am_ao_publish_exclude(&event, &me->ao);
    am_ao_step();

    AM_ASSERT('\0' == m_publish.log_buf[0]);

    static const struct am_event quit = {.id = AM_EVT_QUIT};

    am_ao_publish(&quit);
    am_ao_step();

    am_ao_global_deinit();

    am_pal_global_deinit();
}

int main(void) {
    test_publish();
    return 0;
}
