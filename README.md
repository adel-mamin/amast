[![MIT licensed](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Version](https://img.shields.io/badge/version-0.17.6-blue)](https://github.com/adel-mamin/amast/releases)
[![Sphynx](https://img.shields.io/badge/Docs-Sphinx-gainsboro)](https://amast.readthedocs.io/)
![Visitors](https://visitor-badge.laobi.icu/badge?page_id=adel-mamin.amast)

# Amast

## Introduction
<a name="introduction"></a>

Amast is a minimalist asynchronous toolkit for event interactions and state machines.
Written in C99.

## What is it useful for?

Here are several use cases in increasing level of complexity.

### Finite state machine (FSM)

The FSM has two states:

```mermaid
stateDiagram-v2
    direction LR

    [*] --> state_a

    state_a --> state_b : B
    state_b --> state_a : A
```

Here is the full implementation of the FSM:

```C
#include <stdio.h>

#include "amast_config.h"
#include "amast.h"

enum { EVT_A = AM_EVT_USER, EVT_B };

struct app {
    struct am_fsm fsm;
    /* app data */
} app;

static enum am_rc state_b(struct am_fsm *me, const struct am_event *event);

static enum am_rc state_a(struct am_fsm *fsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        printf("state_a entry\n");
        return am_fsm_handled(fsm);

    case AM_EVT_EXIT:
        printf("state_a exit\n");
        return am_fsm_handled(fsm);

    case EVT_B:
        printf("state_a got EVT_B\n");
        return am_fsm_tran(fsm, state_b);
    }
    return am_fsm_handled(fsm);
}

static enum am_rc state_b(struct am_fsm *fsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        printf("state_b entry\n");
        return am_fsm_handled(fsm);

    case AM_EVT_EXIT:
        printf("state_b exit\n");
        return am_fsm_handled(fsm);

    case EVT_A:
        printf("state_b got EVT_A\n");
        return am_fsm_tran(fsm, state_a);
    }
    return am_fsm_handled(fsm);
}

static enum am_rc init(struct am_fsm *fsm, const struct am_event *event) {
    return am_fsm_tran(fsm, state_a);
}

int main(void) {
    am_fsm_init(&app.fsm, init);
    am_fsm_start(&app.fsm, /*init_event=*/NULL);

    am_fsm_dispatch_id(&app.fsm, EVT_B);
    am_fsm_dispatch_id(&app.fsm, EVT_A);

    am_fsm_deinit(&app.fsm);

    return 0;
}
```

The console output:

```
state_a entry
state_a got EVT_B
state_a exit
state_b entry
state_b got EVT_A
state_b exit
state_a entry
state_a exit
```

The FSM API can be found [here](https://amast.readthedocs.io/api.html#fsm).
The FSM documenation is [here](https://amast.readthedocs.io/fsm.html).

The compiled binary on x86 is about 3.08kB of memory (gcc, `-Oz`, `-flto`).

### Hierarchical state machine (HSM)

The HSM has two sub-states and one superstate.

It demonstrates:

1. creation of hierarchy of states
2. behavioral inheritance by handling the event C in superstate

```mermaid
stateDiagram-v2
    direction LR

    [*] --> superstate : init

    state superstate {
        [*] --> substate_a

        substate_a --> substate_b : B
        substate_b --> substate_a : A
    }

    superstate --> substate_b : C
```

Here is the full implementation of the HSM:

```C
#include <stdio.h>

#include "amast_config.h"
#include "amast.h"

enum { EVT_A = AM_EVT_USER, EVT_B, EVT_C };

struct app {
    struct am_hsm hsm;
    /* app data */
} app;

static enum am_rc substate_a(struct am_hsm* hsm, const struct am_event *event);
static enum am_rc substate_b(struct am_hsm* hsm, const struct am_event *event);

static enum am_rc superstate(struct am_hsm* hsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        printf("superstate entry\n");
        return am_hsm_handled(hsm);

    case AM_EVT_EXIT:
        printf("superstate exit\n");
        return am_hsm_handled(hsm);

    case AM_EVT_INIT:
        return am_hsm_tran(hsm, substate_a);

    case EVT_C:
        printf("superstate got EVT_C\n");
        return am_hsm_tran(hsm, substate_b);
    }
    return am_hsm_super(hsm, am_hsm_top);
}

static enum am_rc substate_a(struct am_hsm* hsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        printf("substate_a entry\n");
        return am_hsm_handled(hsm);

    case AM_EVT_EXIT:
        printf("substate_a exit\n");
        return am_hsm_handled(hsm);

    case EVT_B:
        printf("substate_a got EVT_B\n");
        return am_hsm_tran(hsm, substate_b);
    }
    return am_hsm_super(hsm, superstate);
}

static enum am_rc substate_b(struct am_hsm* hsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        printf("substate_b entry\n");
        return am_hsm_handled(hsm);

    case AM_EVT_EXIT:
        printf("substate_b exit\n");
        return am_hsm_handled(hsm);

    case EVT_A:
        printf("substate_b got EVT_A\n");
        return am_hsm_tran(hsm, substate_a);
    }
    return am_hsm_super(hsm, superstate);
}

static enum am_rc init(struct am_hsm* hsm, const struct am_event *event) {
    return am_hsm_tran(hsm, superstate);
}

int main(void) {
    am_hsm_init(&app.hsm, init);
    am_hsm_start(&app.hsm, /*init_event=*/NULL);

    am_hsm_dispatch_id(&app.hsm, EVT_B);
    am_hsm_dispatch_id(&app.hsm, EVT_A);
    am_hsm_dispatch_id(&app.hsm, EVT_C);

    am_hsm_deinit(&app.hsm);

    return 0;
}
```

The console output:

```
superstate entry
substate_a entry
substate_a got EVT_B
substate_a exit
substate_b entry
substate_b got EVT_A
substate_b exit
substate_a entry
superstate got EVT_C
substate_a exit
substate_b entry
substate_b exit
superstate exit
```

The HSM API can be found [here](https://amast.readthedocs.io/api.html#hsm).
The HSM documenation is [here](https://amast.readthedocs.io/hsm.html).

The compiled binary on x86 is about 5.23kB of memory (gcc, `-Oz`, `-flto`).

### Active Object

Here is a full implementation of one active object with two states.

The example demonstrates:

1. creation of the active object
2. creation and maintanence of a timer
3. creation of regular tasks for blocking calls like
   sleep and waiting for user input
4. transitions between substates
5. self-transitions
6. behavioral inheritance
7. periodic timer events
8. graceful active object termination.

Take a note how the timer is created and handled in the superstate
and is not affected by substate transitions.

```mermaid
stateDiagram-v2
    direction LR

    [*] --> superstate : INIT

    state superstate {
        [*] --> substate_a

        substate_a --> substate_b : B
        substate_a --> substate_a : A

        substate_b --> substate_a : A
        substate_b --> substate_b : B
    }

    superstate --> [*] : QUIT
```

```C
#include <stdio.h>
#include <stddef.h>
#include <string.h>

#include "amast_config.h"
#include "amast.h"

enum { EVT_A = AM_EVT_USER, EVT_B, EVT_QUIT, EVT_PUB_MAX, EVT_TIMER };

struct app {
    struct am_hsm hsm;
    struct am_ao ao;
    struct am_timer *timer;
    struct am_timer_event_x timeout;
};

static enum am_rc substate_a(struct am_hsm* hsm, const struct am_event *event);
static enum am_rc substate_b(struct am_hsm* hsm, const struct am_event *event);

static enum am_rc superstate(struct am_hsm* hsm, const struct am_event *event) {
    struct app* me = AM_CONTAINER_OF(hsm, struct app, hsm);
    switch (event->id) {
    case AM_EVT_ENTRY:
        am_timer_arm(me->timer, &me->timeout.event, 1000, 1000);
        return am_hsm_handled(hsm);

    case AM_EVT_EXIT:
        am_timer_disarm(me->timer, &me->timeout.event);
        return am_hsm_handled(hsm);

    case AM_EVT_INIT:
        return am_hsm_tran(hsm, substate_a);

    case EVT_QUIT:
        am_printf("quit\n");
        am_ao_stop(&me->ao);
        return am_hsm_handled(hsm);

    case EVT_TIMER: {
        bool state_a = am_hsm_is_in(hsm, am_hsm_state_make(substate_a));
        am_printf("timer in state %c\n", state_a ? 'a' : 'b');
        return am_hsm_handled(hsm);
    }
    default:
        break;
    }
    return am_hsm_super(hsm, am_hsm_top);
}

static enum am_rc substate_a(struct am_hsm* hsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        am_printf("state A\n");
        return am_hsm_handled(hsm);

    case EVT_A:
        return am_hsm_tran(hsm, substate_a);

    case EVT_B:
        return am_hsm_tran(hsm, substate_b);
    }
    return am_hsm_super(hsm, superstate);
}

static enum am_rc substate_b(struct am_hsm* hsm, const struct am_event *event) {
    switch (event->id) {
    case AM_EVT_ENTRY:
        am_printf("state B\n");
        return am_hsm_handled(hsm);

    case EVT_B:
        return am_hsm_tran(hsm, substate_b);

    case EVT_A:
        return am_hsm_tran(hsm, substate_a);
    }
    return am_hsm_super(hsm, superstate);
}

static enum am_rc initial(struct am_hsm* hsm, const struct am_event *event) {
    struct app* me = AM_CONTAINER_OF(hsm, struct app, hsm);
    am_ao_subscribe(&me->ao, EVT_A);
    am_ao_subscribe(&me->ao, EVT_B);
    am_ao_subscribe(&me->ao, EVT_QUIT);
    return am_hsm_tran(hsm, superstate);
}

static void app_init(struct app *me, struct am_timer *timer) {
    memset(me, 0, sizeof(*me));
    am_hsm_init(&me->hsm, initial);
    am_ao_init_hsm(&me->ao, &me->hsm);
    me->timer = timer;
    me->timeout = am_timer_event_create_x(EVT_TIMER, &me->ao);
}

static void input_task(void* param) {
    int ch;
    while ((ch = getc(stdin)) != EOF && ch != 'q') {
        switch (ch) {
        case 'a': {
            static struct am_event event = {.id = EVT_A};
            am_ao_publish(&event);
            break;
        }
        case 'b': {
            static struct am_event event = {.id = EVT_B};
            am_ao_publish(&event);
            break;
        }
        default:
            break;
        }
    }

    static struct am_event event = {.id = EVT_QUIT};
    am_ao_publish(&event);
}

int main(void) {
    am_pal_global_init(/*arg=*/NULL);

    /* event publish/subscribe memory */
    struct am_event_subscription subscriptions[AM_EVT_SUB_COUNT(EVT_PUB_MAX)];

    am_ao_global_init(&(struct am_ao_global_cfg){
        .crit_enter = am_crit_enter,
        .crit_exit = am_crit_exit,
        .async = {
            .subscriptions = subscriptions,
            .subscription_count = AM_COUNTOF(subscriptions),
        }
    });

    struct am_timer timer;
    am_timer_init(&timer, &(struct am_timer_cfg){
        .crit_enter = am_crit_enter,
        .crit_exit = am_crit_exit
    });

    struct app app;
    app_init(&app, &timer);

    /* active object incoming events queue */
    const struct am_event *event_queue[16];

    am_ao_start(
        &app.ao,
        &(struct am_ao_cfg){
            .name = "app",
            .prio = AM_PRIO_MAX,
            .queue = event_queue,
            .queue_size = AM_COUNTOF(event_queue),
        }
    );

    /* user input controlling task */
    am_task_start(&(struct am_task_cfg){
        .name = "input",
        .prio = AM_PRIO_MIN,
        .entry_fn = input_task,
        .flags = AM_TASK_FLAG_WAIT_INIT,
        .arg = &app
    });

    int ticker = am_ticker_create(&(struct am_ticker_cfg){
        .name = "ticker_ms",
        .timebase = AM_TIMEBASE_MS,
        .tick_cb = am_ao_timer_tick_cb,
        .ctx = &timer,
        .priority_hint = AM_PRIO_MIN,
    });
    am_ticker_start(ticker);

    am_ao_run(); /* block until all active objects have exited */

    am_ticker_stop(ticker);

    am_ao_global_deinit();

    am_pal_global_deinit();

    return 0;
}
```

The AO API can be found [here](https://amast.readthedocs.io/api.html#ao).
The Event API can be found [here](https://amast.readthedocs.io/api.html#event).
The Timer API can be found [here](https://amast.readthedocs.io/api.html#timer).

The compiled binary on x86 is about 16.9kB of code memory (gcc, `-Oz`, `-flto`).

## Architecture Diagram

![Architecture Diagram](docs/amast-app-diagram.jpg)

## What Is Inside

Library name | Description
-------------|------------
ao | active object (preemptive and cooperative) ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/ao/README.rst), [example](https://github.com/adel-mamin/amast/tree/main/apps/examples/dpp))
async | async/await ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/async/README.rst), [example](https://github.com/adel-mamin/amast/tree/main/apps/examples/async))
dlist | doubly linked list
event | events ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/event/README.rst))
fsm | finite state machine (FSM) ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/fsm/README.rst))
hsm | hierarchical state machine (HSM) with sub-machines support ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/hsm/README.rst), [examples](https://github.com/adel-mamin/amast/tree/main/apps/examples/hsm))
onesize | onesize memory allocator ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/onesize/README.rst))
ringbuf | ring buffer ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/ringbuf/README.rst), [example](https://github.com/adel-mamin/amast/tree/main/apps/examples/ringbuf))
slist | singly linked list
timer | timers ([documentation](https://github.com/adel-mamin/amast/blob/main/libs/timer/README.rst))

## How Big Are Compile Sizes

Some x86-64 size figures to get an idea:

<!--
Generated by disabling `-ftrav`, address and undefined sanitizers.
Meson build type is set to `minsize`.
LTO is disabled.
Copied from builds/posix/libs/library_sizes.rst
-->

Library name | Code size [kB] | Data size [kB]
-------------|----------------|---------------
ao_cooperative | 2.94 | 0.76
ao_preemptive | 2.72 | 0.68
dlist | 0.99 | 0.01
event | 5.87 | 0.08
fsm | 0.62 | 0.01
hsm | 2.28 | 0.02
onesize | 0.95 | 0.01
ringbuf | 1.06 | 0.01
slist | 0.92 | 0.01
timer | 1.03 | 0.01

Cortex-M0 size figures:

Library name | Code size [kB] | Data size [kB]
-------------|----------------|---------------
ao_cooperative | 2.58 | 0.48
ao_preemptive | 2.43 | 0.40
dlist | 0.79 | 0.00
event | 4.61 | 0.01
fsm | 0.50 | 0.01
hsm | 1.74 | 0.02
onesize | 0.71 | 0.00
ringbuf | 1.01 | 0.00
slist | 0.74 | 0.00
timer | 0.74 | 0.00

## How To Compile For Amast Development
<a name="how-to-compile"></a>

On Linux or WSL:

Install [pixi](https://pixi.sh/latest/#installation).
Run `pixi run all`.

## How To Use The Latest Amast Release
<a name="how-to-use"></a>

Include

- `amast.h`
- `amast_config.h`
- `amast.c`
- `amast_preemptive.c` or `amast_cooperative.c`

from the latest release to your project.

If you want to use Amast features that require porting, then also add the following
port to you project:

- `amast_posix.c`
- `amast_libuv.c`

`Makefile` is available for optional use.

## For Agentic development environment

Use the amast skill files from `docs/skills/amast`

## Features, Bugs, etc.

The project uses "Discussions" instead of "Issues".

"Discussions" tab has different discussion groups for "Features" and "Bugs".

For making sure issues are addressed, both me and the community can better evaluate which issues and features are high priority because they can be "upvoted".

## How To Contribute

If you find the project useful, then please star it. It helps promoting it.

If you find any bugs, please report them.

## License
<a name="license"></a>

Amast is open-sourced software licensed under the [MIT license](LICENSE.md).
