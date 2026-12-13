API
===

.. module:: amast

This part of the documentation covers all the Amast interfaces.

.. _common_macros_and_constants:

Common Macros And Constants
---------------------------

.. doxygendefine:: AM_ALIGNOF

.. doxygendefine:: AM_ALIGNOF_DEFINE

.. doxygendefine:: AM_ALIGNOF_PTR

.. doxygendefine:: AM_ALIGN_MAX

.. doxygendefine:: AM_ALIGN_PTR_DOWN

.. doxygendefine:: AM_ALIGN_PTR_UP

.. doxygendefine:: AM_ALIGN_SIZE

.. doxygendefine:: AM_ASSERT

.. doxygendefine:: AM_ASSERT_STATIC

.. doxygendefine:: AM_CAST

.. doxygendefine:: AM_COUNTOF

.. doxygendefine:: AM_CONTAINER_OF

.. doxygendefine:: AM_MAX

.. doxygendefine:: AM_MIN

.. doxygendefine:: AM_VCAST

.. doxygendefine:: AM_PRIO_INVALID

.. doxygendefine:: AM_PRIO_MIN

.. doxygendefine:: AM_PRIO_MAX

.. doxygendefine:: AM_PRIO_LOW

.. doxygendefine:: AM_PRIO_MID

.. doxygendefine:: AM_PRIO_HIGH

.. doxygenfunction:: am_prio_is_valid

.. _common_types:

Common Types
------------

.. doxygenenum:: am_rc

.. doxygenstruct:: am_blk
   :members:

.. _singly_linked_list_api:

Singly Linked List
------------------

Singly linked list API documentation.

The source code of the corresponding header file is in `slist.h <https://github.com/adel-mamin/amast/blob/main/libs/slist/slist.h>`_.

.. doxygenstruct:: am_slist_item

.. doxygenstruct:: am_slist

.. doxygenstruct:: am_slist_iterator

.. doxygenfunction:: am_slist_init

.. doxygenfunction:: am_slist_is_empty

.. doxygenfunction:: am_slist_item_is_linked

.. doxygenfunction:: am_slist_item_init

.. doxygenfunction:: am_slist_push_after

.. doxygenfunction:: am_slist_pop_after

.. doxygentypedef:: am_slist_item_found_fn

.. doxygenfunction:: am_slist_find

.. doxygenfunction:: am_slist_peek_front

.. doxygenfunction:: am_slist_peek_back

.. doxygenfunction:: am_slist_push_front

.. doxygenfunction:: am_slist_pop_front

.. doxygenfunction:: am_slist_push_back

.. doxygenfunction:: am_slist_owns

.. doxygenfunction:: am_slist_next_item

.. doxygenfunction:: am_slist_append

.. doxygenfunction:: am_slist_iterator_init

.. doxygenfunction:: am_slist_iterator_next

.. doxygenfunction:: am_slist_iterator_pop

.. _bit_api:

Bit
---

Bit API documentation.

The source code of the corresponding header file is in `bit.h <https://github.com/adel-mamin/amast/blob/main/libs/bit/bit.h>`_.

.. doxygenstruct:: am_bit_u64

.. doxygenfunction:: am_bit_u64_is_empty

.. doxygenfunction:: am_bit_u64_msb

.. doxygenfunction:: am_bit_u8_msb

.. doxygenfunction:: am_bit_u64_set

.. doxygenfunction:: am_bit_u64_clear

.. _ring_buffer_api:

Ring Buffer
-----------

Ring buffer API documentation.

The source code of the corresponding header file is in `ringbuf.h <https://github.com/adel-mamin/amast/blob/main/libs/ringbuf/ringbuf.h>`_.

.. doxygenstruct:: am_ringbuf

.. doxygenfunction:: am_ringbuf_init

.. doxygenfunction:: am_ringbuf_get_read_ptr

.. doxygenfunction:: am_ringbuf_get_write_ptr

.. doxygenfunction:: am_ringbuf_flush

.. doxygenfunction:: am_ringbuf_seek

.. doxygenfunction:: am_ringbuf_get_data_size

.. doxygenfunction:: am_ringbuf_get_free_size

.. doxygenfunction:: am_ringbuf_add_dropped

.. doxygenfunction:: am_ringbuf_get_dropped

.. doxygenfunction:: am_ringbuf_clear_dropped

.. _onesize_api:

Onesize
-------

Onesize memory allocator API documentation.

The source code of the corresponding header file is in `onesize.h <https://github.com/adel-mamin/amast/blob/main/libs/onesize/onesize.h>`_.

.. doxygenstruct:: am_onesize

.. doxygenstruct:: am_onesize_cfg
   :members:

.. doxygenfunction:: am_onesize_init

.. doxygenfunction:: am_onesize_allocate_x

.. doxygenfunction:: am_onesize_allocate

.. doxygenfunction:: am_onesize_free

.. doxygenfunction:: am_onesize_free_all

.. doxygentypedef:: am_onesize_iterate_fn

.. doxygenfunction:: am_onesize_iterate_over_allocated_unsafe

.. doxygenfunction:: am_onesize_get_nfree

.. doxygenfunction:: am_onesize_get_nfree_min

.. doxygenfunction:: am_onesize_get_block_size

.. doxygenfunction:: am_onesize_get_nblocks

.. _event_api:

Event
-----

Event API documentation.

The source code of the corresponding header file is in `event.h <https://github.com/adel-mamin/amast/blob/main/libs/event/event.h>`_.

.. doxygendefine:: AM_EVT_HANDLERS_NUM_MAX

.. doxygendefine:: AM_EVT_EMPTY

.. doxygendefine:: AM_EVT_INIT

.. doxygendefine:: AM_EVT_ENTRY

.. doxygendefine:: AM_EVT_EXIT

.. doxygendefine:: AM_EVT_USER

.. doxygendefine:: AM_EVT_SUB_COUNT

.. doxygendefine:: AM_EVENT_PUBLISHER_ID_NONE

.. doxygendefine:: AM_EVENT_POOLS_NUM_MAX

.. doxygendefine:: AM_EVENT_HAS_USER_ID

.. doxygenstruct:: am_event

.. doxygenstruct:: am_event_queue

.. doxygenstruct:: am_event_alloc

.. doxygenstruct:: am_event_queue_policy

.. doxygenstruct:: am_event_async_hub

.. doxygenstruct:: am_event_subscription

.. doxygentypedef:: am_event_handler_fn

.. doxygenstruct:: am_event_async_cfg
   :members:

.. doxygentypedef:: am_event_sync_fn

.. doxygentypedef:: am_event_async_enqueue_fn

.. doxygenfunction:: am_event_async_init

.. doxygenfunction:: am_event_queue_init

.. doxygenfunction:: am_event_queue_deinit

.. doxygenfunction:: am_event_queue_is_valid

.. doxygenfunction:: am_event_queue_is_empty

.. doxygenfunction:: am_event_async_publish

.. doxygenfunction:: am_event_async_post

.. doxygenfunction:: am_event_async_post_unsafe

.. doxygenfunction:: am_event_queue_get_nbusy_unsafe

.. doxygenfunction:: am_event_queue_get_nfree_min

.. doxygenfunction:: am_event_queue_get_capacity

.. doxygenfunction:: am_event_queue_push_back

.. doxygenfunction:: am_event_queue_push_front

.. doxygenfunction:: am_event_queue_pop_front_with_cb

.. doxygenfunction:: am_event_queue_flush_unsafe

.. doxygenfunction:: am_event_alloc_add_pool

.. doxygenfunction:: am_event_alloc_get_nfree

.. doxygenfunction:: am_event_alloc_get_nfree_min

.. doxygenfunction:: am_event_alloc_get_nblocks

.. doxygenfunction:: am_event_alloc_get_num

.. doxygenfunction:: am_event_alloc_log_unsafe

.. doxygenfunction:: am_event_allocate_x

.. doxygenfunction:: am_event_allocate

.. doxygenfunction:: am_event_free

.. doxygenfunction:: am_event_dup_x

.. doxygenfunction:: am_event_dup

.. doxygentypedef:: am_event_log_fn

.. doxygenfunction:: am_event_is_static

.. doxygenfunction:: am_event_inc_ref_cnt

.. doxygenfunction:: am_event_dec_ref_cnt

.. doxygenfunction:: am_event_get_ref_cnt

.. doxygenfunction:: am_event_async_register_with_id

.. doxygenfunction:: am_event_async_unregister

.. doxygenfunction:: am_event_async_subscribe

.. doxygenfunction:: am_event_async_unsubscribe

.. doxygenfunction:: am_event_async_unsubscribe_all

.. _timer_api:

Timer
-----

Timer API documentation.

The source code of the corresponding header file is in `timer.h <https://github.com/adel-mamin/amast/blob/main/libs/timer/timer.h>`_.

.. doxygenstruct:: am_timer_cfg

.. doxygenstruct:: am_timer

.. doxygenstruct:: am_timer_event

.. doxygenstruct:: am_timer_event_x

.. doxygenfunction:: am_timer_init

.. doxygenfunction:: am_timer_event_create

.. doxygenfunction:: am_timer_event_create_x

.. doxygenfunction:: am_timer_arm

.. doxygenfunction:: am_timer_arm_once

.. doxygenfunction:: am_timer_disarm

.. doxygenfunction:: am_timer_is_armed

.. doxygenfunction:: am_timer_is_empty_unsafe

.. doxygenfunction:: am_timer_get_ticks

.. _async_api:

Async
-----

Async API documentation.

The source code of the corresponding header file is in `async.h <https://github.com/adel-mamin/amast/blob/main/libs/async/async.h>`_.

.. doxygendefine:: AM_CORO_STATE_INIT

.. doxygenstruct:: am_coro

.. doxygendefine:: AM_CORO_BEGIN

.. doxygendefine:: AM_CORO_END

.. doxygendefine:: AM_CORO_AWAIT

.. doxygendefine:: AM_CORO_CALL

.. doxygendefine:: AM_CORO_YIELD

.. doxygenfunction:: am_coro_is_busy

.. doxygenfunction:: am_coro_init

.. _hsm_api:

HSM
---

Hierarchical State Machine (HSM) API documentation.

The source code of the corresponding header file is in `hsm.h <https://github.com/adel-mamin/amast/blob/main/libs/hsm/hsm.h>`_.

.. doxygentypedef:: am_hsm_state_fn

.. doxygenfunction:: am_hsm_state_make

.. doxygenfunction:: am_hsm_state_make_i

.. doxygendefine:: AM_HSM_HIERARCHY_DEPTH_MAX

.. doxygenstruct:: am_hsm

.. doxygenstruct:: am_hsm_state

.. doxygenfunction:: am_hsm_handled

.. doxygenfunction:: am_hsm_tran

.. doxygenfunction:: am_hsm_tran_i

.. doxygenfunction:: am_hsm_tran_redispatch

.. doxygenfunction:: am_hsm_tran_redispatch_i

.. doxygenfunction:: am_hsm_super

.. doxygenfunction:: am_hsm_super_i

.. doxygenfunction:: am_hsm_dispatch

.. doxygenfunction:: am_hsm_dispatch_id

.. doxygenfunction:: am_hsm_dispatch_cb

.. doxygenfunction:: am_hsm_is_in

.. doxygenfunction:: am_hsm_state_is_eq

.. doxygenfunction:: am_hsm_get_instance

.. doxygenfunction:: am_hsm_get_state

.. doxygenfunction:: am_hsm_init

.. doxygenfunction:: am_hsm_deinit

.. doxygenfunction:: am_hsm_deinit_cb

.. doxygenfunction:: am_hsm_start

.. doxygenfunction:: am_hsm_start_cb

.. doxygenfunction:: am_hsm_top

.. _fsm_api:

FSM
---

Finite State Machine (FSM) API documentation.

The source code of the corresponding header file is in `fsm.h <https://github.com/adel-mamin/amast/blob/main/libs/fsm/fsm.h>`_.

.. doxygentypedef:: am_fsm_state_fn

.. doxygenstruct:: am_fsm

.. doxygenfunction:: am_fsm_handled

.. doxygenfunction:: am_fsm_tran

.. doxygenfunction:: am_fsm_tran_redispatch

.. doxygenfunction:: am_fsm_dispatch

.. doxygenfunction:: am_fsm_dispatch_id

.. doxygenfunction:: am_fsm_dispatch_cb

.. doxygenfunction:: am_fsm_is_in

.. doxygenfunction:: am_fsm_get_state

.. doxygenfunction:: am_fsm_init

.. doxygenfunction:: am_fsm_deinit

.. doxygenfunction:: am_fsm_deinit_cb

.. doxygenfunction:: am_fsm_start

.. doxygenfunction:: am_fsm_start_cb

.. _ao_api:

AO
--

Active Object (AO) API documentation.

The source code of the corresponding header file is in `ao.h <https://github.com/adel-mamin/amast/blob/main/libs/ao/ao.h>`_.

.. doxygenstruct:: am_ao

.. doxygenstruct:: am_ao_global_cfg
   :members:

.. doxygendefine:: AM_AO_NUM_MAX

.. doxygenfunction:: am_ao_publish_exclude_x

.. doxygenfunction:: am_ao_publish_exclude

.. doxygenfunction:: am_ao_publish_x

.. doxygenfunction:: am_ao_publish

.. doxygenfunction:: am_ao_post_fifo_x

.. doxygenfunction:: am_ao_post_fifo

.. doxygenfunction:: am_ao_post_lifo_x

.. doxygenfunction:: am_ao_post_lifo

.. doxygenfunction:: am_ao_init

.. doxygenfunction:: am_ao_init_fsm

.. doxygenfunction:: am_ao_init_hsm

.. doxygenstruct:: am_ao_cfg
   :members:

.. doxygenfunction:: am_ao_start

.. doxygenfunction:: am_ao_stop

.. doxygenfunction:: am_ao_global_init

.. doxygenfunction:: am_ao_global_deinit

.. doxygenfunction:: am_ao_subscribe

.. doxygenfunction:: am_ao_unsubscribe

.. doxygenfunction:: am_ao_unsubscribe_all

.. doxygenfunction:: am_ao_run

.. doxygenfunction:: am_ao_step

.. doxygenfunction:: am_ao_event_queue_is_empty

.. doxygenfunction:: am_ao_crash_dump_event_queues_unsafe

.. doxygenfunction:: am_ao_log_last_events

.. doxygenfunction:: am_ao_get_count

.. doxygenfunction:: am_ao_get_own_prio

.. doxygenfunction:: am_ao_timer_tick

.. doxygenfunction:: am_ao_timer_tick_cb

.. _pal_api:

PAL
---

Platform Abstraction Layer (PAL) API documentation.

The source code of the corresponding header file is in `pal.h <https://github.com/adel-mamin/amast/blob/main/libs/pal/pal.h>`_.

.. doxygendefine:: AM_TASK_NUM_MAX

.. doxygendefine:: AM_TASK_ID_NONE

.. doxygendefine:: AM_TASK_ID_MAIN

.. doxygendefine:: AM_TASK_FLAG_DETACH

.. doxygendefine:: AM_TASK_FLAG_WAIT_INIT

.. doxygendefine:: AM_TIMEBASE_DEFAULT

.. doxygendefine:: AM_TIMEBASE_MS

.. doxygenfunction:: am_pal_global_init

.. doxygenfunction:: am_pal_global_deinit

.. doxygenfunction:: am_crit_enter

.. doxygenfunction:: am_crit_exit

.. doxygenfunction:: am_mutex_create

.. doxygenfunction:: am_mutex_lock

.. doxygenfunction:: am_mutex_unlock

.. doxygenfunction:: am_mutex_destroy

.. doxygenstruct:: am_task_cfg
   :members:

.. doxygenfunction:: am_task_start

.. doxygenfunction:: am_task_notify

.. doxygenfunction:: am_task_wait

.. doxygenfunction:: am_task_get_own_id

.. doxygenfunction:: am_task_init_wait

.. doxygenfunction:: am_task_run

.. doxygenfunction:: am_time_get_ms

.. doxygenfunction:: am_time_get_ticks

.. doxygenfunction:: am_time_get_ticks_from_ms

.. doxygenfunction:: am_time_get_ms_from_ticks

.. doxygenfunction:: am_sleep_ticks

.. doxygenfunction:: am_sleep_till_ticks

.. doxygenfunction:: am_sleep_ms

.. doxygenfunction:: am_sleep_till_ms

.. doxygenfunction:: am_printf

.. doxygenfunction:: am_printf_unsafe

.. doxygenfunction:: am_printff

.. doxygenfunction:: am_vprintf

.. doxygenfunction:: am_vprintff

.. doxygenfunction:: am_pal_flush

.. doxygenfunction:: am_on_idle

.. doxygenfunction:: am_get_cpu_count

.. doxygenstruct:: am_ticker_cfg
   :members:

.. doxygenfunction:: am_ticker_create

.. doxygenfunction:: am_ticker_start

.. doxygenfunction:: am_ticker_stop
