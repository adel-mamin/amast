# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [0-based versioning](https://0ver.org/).

## [Unreleased]

### Changed

- Rename `am_pal_flush()` to `am_flush()`

## v0.18.0 - 13-December-2026

### Added

- Add `am_fsm_dispatch_id()` and `am_hsm_dispatch_id()` APIs
- Add `am_ao_init_fsm()` and `am_ao_init_hsm()` APIs
- Add `am_ao_timer_tick()` and `am_ao_timer_tick_cb()` APIs
- Add `am_timer_arm_once()`
- Add `am_ao_prio_make()`
- Add `AM_EVT_SUB_COUNT()` macro
- Add `am_ao_step()` API
- Add `am_timer_tick()` API
- Add PAL API unit tests
- Add `am_event_queue_peek_unsafe()`
- Add `AM_TASK_NUM_MAX` to `amast_config.h`
- Add small ringbuf optimization
- Add Cortex-M0 size figures to README.md
- Add meson build files styling

### Changed

- Rework coroutine API (`libs/coro/coro.h`)
- Rework `am_fsm_init()` and `am_hsm_init()` APIs
- Remove redundant initialization in `am_ao_start()` calls
- Rename ticker ticker_cb to tick_cb
- Rename `am_ao_run_all()` into `am_ao_run()`.
- Rename `am_task_run_all()` into `am_task_run()`
- Rework `am_timer_init()`
- Rework `am_ao_stop()` and AO stop sequence
- Move priority constants to `pal.h`
- Rework posix and libuv PAL
- Rework timer tick API implementation
- Rework `struct am_event`
- Rework `am_ao_crash_dump_event_queues_unsafe()`
- Rework priorities
- Disable sync and async event handler ID reuse
- Rework `am_ringbuf_add_dropped()`

### Fixed

- Unregister the asynchronous event handler before destroying the AO event queue
- Fix NULL callbacks installation in `am_timer_init()`
- Fix HSM maximum-depth correction bug
- Fix HSM submachine instance correction

## v0.17.6 - 22-November-2026

### Added

- Add amast skill files to `docs/skills/amast`
- Add `struct am_task_cfg`
- Add `struct am_ao_cfg` for am_ao_start()
- Add name to tickers

### Changed

- Rename `struct am_ao_cfg` to `struct am_ao_global_cfg`
- Rename `am_task_create()` to `am_task_start()`

## v0.17.5 - 2-October-2026

### Changed

- Active object, async and sync modules initialization API

### Added

- Add AM_EVT_HANDLERS_NUM_MAX to `amast_config.h`
- Clarify the required size of pubsub event subscribe lists

### Fixed

- Fix `amast_posix.c` file construction
- The allocation of pubsub event subscribe lists

## v0.17.4 - 27-September-2026

### Changed

- Allocate `struct am_event_async_hub` on the caller side
- Use `uint16_t` for event IDs in event API
- Prune `am_event_queue_flush()` as error-prone
- Move `am_assert_failure()` to PAL
- Rename `am_event_async_fn` to `am_event_async_enqueue_fn`
- Hide `am_event_queue_pop_front(_unsafe)()` API

### Fixed

- cppcheck warnings for posix and libuv builds
- clang-tidy warnings for posix and libuv builds
- Only free event in am_event_queue_push_unsafe() on margin violation
  if the event's ref counter is zero
- Move handler callback asserts to critical section
  in `am_event_async_subscribe()` and `am_event_async_unsubscribe()`
- Handle observer re-registration in `am_event_sync_post_request()`

### Added

- cppcheck for posix and libuv builds
- Add `struct am_event_queue_policy::exclude` field
- Add `struct am_event_async_hub::handlers_generation`
- Clarify the async event handlers' ID priority semantics
- Add `am_event_queue_try_push_unsafe()`

## v0.17.3 - 06-September-2026

### Changed

- Remove unused source files
- Use FSM when applicable in `apps/examples`
- Rename `throttle` to `throttler`

### Added

- synchronous event handler name to `am_event_sync_register()` API
- new API `am_event_sync_get_name()`
- add millisecond timebase `AM_TIMEBASE_MS`

## v0.17.2 - 25-July-2026

### Fixed

- FSM and HSM documentation

## v0.17.1 - 10-July-2026

### Fixed

- HSM documentation

## v0.17.0 - 27-June-2026

### Changed

- Add `struct am_event_handler` structure to encapsulate event handler with its context
- Rework event library
- Rework HSM library to use functions instead of macros
- Rework FSM library to use functions instead of macros
- Simplify ticker tasks in all examples
- Prune critical section use from onesize memory allocator
- Renamed async to coro
- Rework coroutine library API to use explicit coroutine state pointer
- Rename `ctor` to `create` in all APIs
- Rename `dtor` to `destroy` in all APIs
- Rename `am_hsm_init()` to `am_hsm_start()`
- Rename `am_hsm_create()` to `am_hsm_init()`
- Rename `am_hsm_destroy()` to `am_hsm_deinit()`
- Rename `am_fsm_init()` to `am_fsm_start()`
- Rename `am_fsm_create()` to `am_fsm_init()`
- Rename `am_fsm_destroy()` to `am_fsm_deinit()`
- Rename `create/destroy` to `init/deinit` where applicable

### Added

- Add `AM_ATOMIC_EXCHANGE_N()` macro
- Add synchronous event handling API and an example application to show its usage
- Add ticker API to PAL
- Add `am_event_queue_flush_unsafe()`
- Add more asserts to `libs/timer` implementation
- Add `am_hsm_start_cb()` and `am_fsm_start_cb()`
- Add `am_hsm_dispatch_cb()` and `am_fsm_dispatch_cb()`

### Fixed

- Use do {} while (0) blocks in async macros.
- Correctness bugs in onesize memory allocator.
- HSM hierarchy level overflow issue.

## v0.16.0 - 04-April-2026

### Changed

- Add new `am_event_queue_push_back_unsafe_x()` API
- Rename `am_ao_log_event_queues_unsafe()` to `am_ao_crash_dump_event_queues_unsafe()`
- Upgrade libuv to v1.51.0
- Move active object main state machine init transition to task context before global task lock
- Rename:
  - `am_task_wait_all()` to `am_task_startup_gate_wait()`
  - `am_task_lock_all()` to `am_task_startup_gate_close()`
  - `am_task_unlock_all()` to `am_task_startup_gate_open()`
- Rework `am_ao_run_all()` in AO cooperative port
- Replace `AM_DO_EACH_MS()` with `am_throttle_allow()`
- Prune `AM_DO_EVERY()` and `AM_DO_ONCE()`

### Fixed

- Race condition in `am_ao_publish_exclude_x()`
- Fix global start-up gate to avoid startup race conditions in preemptive builds
- Raise AO running flag only when preemptive AO task is actually running

## v0.15.1 - 28-March-2026

### Changed

- Rename `AM_ASYNC_CHAIN()` to `AM_ASYNC_CALL()`
- `am_hsm_is_in()` and `am_hsm_state_is_eq()` only accept non-NULL input

### Fixed

- clang-tidy warnings
- Description of am_crit_enter() and am_crit_exit()

## v0.15.0 - 13-March-2026

### Changed

- Rework `enum am_rc` type
- Clarify return values of FSM and HSM state functions
- Require explicit event handler for active objects.
  Active objects can now be based on FSM, HSM or a simple event handler.
- Prune debug callback mechanism in active objects.
  This can now be modeled by callers by doing the logging with the help of
  dedicated logging wrappers as event handlers to active objects.
- Prune FSM and HSM spy callbacks mechanisms as redundant.
  Users always have an option to intercept
  the `am_fsm_dispatch()` and `am_hsm_dispatch()` calls as they now call them
  explicitly.
- Rework timer library.
- Remove `am_timer_get_interval()`.
- Rework timer API to use ticks only.
- Add `am_timer_tick_iterator_init()` and `am_timer_tick_iterator_next()`
  API to handle the expired timer events explicitly.
- Remove `am_pal_ctor()` and `am_pal_dtor()` calls from `am_ao_state_ctor()`
  and `am_ao_state_dtor()` correspondingly.
- Return only `AM_RC_ASYNC_DONE` and `AM_RC_ASYNC_WAIT` values from
  async functions.
- Add `struct am_ao::running` as a safety guard against using an uninitialized
  active object
- Rename `am_hsm_state()` to `am_hsm_state_make()`

### Fixed

- `AM_ASYNC_CALL()` now handles all possible state machine event handler
  return values.

## v0.14.5 - 25-January-2026

### Changed

- Rework PAL API naming
- Rework `AM_DO_EACH_MS()`, `AM_DO_ONCE()` and `AM_DO_EVERY()` macros
- Rework `am_ringbuf_get_write_ptr()` API
- Rework `am_ringbuf_get_read_ptr()` API

## v0.14.4 - 02-January-2026

### Changed

- Set buffer size to 9 in apps/examples/ringbuf/main.c

### Fixed

- Wrap around bug in ring buffer
- am_ringbuf_get_free_size()
- HSM documentation build

## v0.14.3 - 18-October-2025

### Changed

- Prune `struct am_ao::init_event` pointer as unused.

### Added

- Watchdog example

## v0.14.2 - 13-September-2025

### Changed

- Improve macro comments in `libs/common/macros.h`.
- Improve macro and comments documentation.
- Rename PAL task APIs.

## v0.14.1 - 30-August-2025

### Changed

- Rearrange event API documentation.

### Added

- Clarification to `AM_DO_ONCE()`, `AM_DO_EACH_MS()` and `AM_DO_EVERY()` macros.

## v0.14.0 - 24-August-2025

### Changed

- Construct entry and exit FSM messages on stack.
- Construct init, entry and exit HSM messages on stack.
- Rework asserts in FSM library.
- Rename state machine signals: `AM_EVT_HSM_` -> `AM_EVT_`, `AM_EVT_FSM_` -> `AM_EVT_`.
- Set ticker task to the highest priority in workers example.
- Merge queue library into event library.
- Rename `am_event_pop_front()` to `am_event_queue_pop_front_with_cb()`.
- Rename `am_event_flush_queue()` to `am_event_queue_flush()`.
- Make `am_event_queue_pop_front()` thread safe.
- Make `am_event_queue_is_empty()` thread safe.
- Make `am_event_queue_get_nfree_min()` thread safe.
- Remove `am_event_queue_get_nfree()`.
- Rename `am_event_queue_get_nbusy()` to `am_event_queue_get_nbusy_unsafe()`.
- Rename `am_event_add_pool()` to  `am_event_pool_add()`.
- Rename `am_event_get_pool_nfree_min()` to `am_event_pool_get_nfree_min()`.
- Rename `am_event_get_pool_nfree()` to `am_event_pool_get_nfree()`.
- Rename `am_event_get_pool_nblocks()` to `am_event_pool_get_nblocks()`.
- Rename `am_event_get_npools()` to `am_event_pool_get_num()`.
- Rename `am_event_log_pools_unsafe()` to `am_event_pool_log_unsafe()`.
- Rename `am_event_push_back...()` to `am_event_queue_push_back...()`
- Rename `am_event_push_front...()` to `am_event_queue_push_front...()`
- Change return values of `am_event_queue_pop_front_with_cb()` to `enum am_rc`

### Added

- Clarification to active object event publishing APIs about the possible change
  of events order.
- New API `am_event_queue_pop_front_unsafe()`.

### Fixed

- Conditional protection in `libs/common/assert.c`.
- Documentation bug in `libs/hsm/hsm.h`.
- `AM_ALIGNED(AM_ALIGN_MAX)` implementation.

## v0.13.2 - 12-August-2025

### Fixed

- Conditional protection in `libs/common/assert.c`.

## v0.13.1 - 12-August-2025

### Changed

- Rework libuv based implementation of `am_pal_time_get_ms()`.
- Maintain pool begin and pool end pointers instead of pool begin and size in onesize allocator.
- Use `AM_CAST()` to cast event pointers instead of disabling -Wcast-align warning
- Remove redundant `AM_DISABLE_WARNING()` calls from `async/test.c` and `pal/libuv/pal.c`
- Prune unused code in `compiler.h` and `macros.h`.
- Prune unused strlib functions.
- Prune `AM_DISABLE_WARNING()` from `str_vlcatf()`.
- Prune `AM_ENABLE_WARNING()` and `AM_DISABLE_WARNING()` macros.
- Fix AM_GET_MACRO_2_() documentation.
- Relocate compiler independent macros to `common/macros.h`.
- Allow configuration set to NULL in `am_event_state_ctor()`.
- Allow configuration set to NULL in `am_ao_state_ctor()`.
- Improve HSM and FSM documentation.

### Added

- "What is it useful for?" section to `README.md`
- AM_PRINTF() attribute to printf-like functions

## v0.13.0 - 3-August-2025

### Added

- Assert that AO start-up is complete before event publishing.
  This is to make sure that all events subscriptions are made before
  event publishing is done.
- Limit iterations in `am_event_flush_queue()` to the capacity of the given queue.
- Event publish callback to timer initialization config in `am_ao_state_ctor()`.
- [Cigarette Smokers Problem](https://en.wikipedia.org/wiki/Cigarette_smokers_problem) solution.
- New `AM_ATOMIC_FETCH_ADD()` macro for atomic addition.
- Clarification examples to FSM and HSW return macros.
- `AM_CONTAINER_OF()` macro unit test.

### Changed

- Remove unused macros from `libs/common/macros.h`.
- Use static event `m_evt_stopped` in `apps/examples/workers`.
- Force code block within `AM_ASYNC_BEGIN()` and `AM_ASYNC_END()`.
- Inline `am_async_is_busy()` and `am_async_ctor()`.
- Reduce the scope of extern "C" in `hsm.h` and `fsm.h` files.

### Fixed

- Check for NULL event pointer in `log_queue()` in DPP example application.
- Fix documentation of `prio` parameter of `am_pal_task_create()` API.
- Use proper type casting in `AM_ALIGNOF_PTR()` and `AM_ALIGN_SIZE()` implementations.
- Fix `slist` API documentation.
- Fix `dlist` API documentation.

## v0.12.0 - 23-July-2025

### Added

- Assert that `AM_HSM_HIERARCHY_DEPTH_MAX` limit is not exceeded in HSM run time.

### Changed

- Optimize `am_ao_unsubscribe_all()` implementation.
- Merge `enum am_event_rc` into `enum am_rc`.
- Remove `AM_MAY_ALIAS` as redundant.
- Reduce onesize allocator initialization time.
  This is done by replacing freelist full initialization at initialization time with
  gradual initialization during the normal operation time.
- Remove `AM_ASYNC_EXIT()`.
- Require explicit return after `AM_ASYNC_END()`.
- async application example returns on quick (<500ms) double enter key press.
- Simplify `AM_ASYNC_BEGIN()` implementation.

### Fixed

- Documentation build

## v0.11.0 - July 15, 2025

### Added

- Common return type `enum am_rc`.
- `lib/async`, `lib/hsm` and `lib/fsm` APIs are all now return `enum am_rc`.
  This allows for seamless integration of async/await code with HSM and FSM code.
  See `apps/examples/async` for example usage.
- New API `AM_ASYNC_CALL()` to chain multiple async functions together.
- `AM_UNIQUE(name)` macro.
- Unit tests for `AM_DO_ONCE()`, `AM_DO_EVERY()`, `AM_DO_EACH_MS()` macros.
- Extra event value invariant assert to `am_ao_publish_exclude_x()`.

### Fixed

- Event value usage as a subscript to event subscription array in `am_ao_unsubscribe()`.
  This bug led to incorrect un-subscription from a given event.

### Changed

- Rework `AM_DO_ONCE()`, `AM_DO_EVERY()`, `AM_DO_EACH_MS()` macros.

## v0.10.1 - July 4, 2025

### Added

- `libs/event/test.c`.
- Valid ranges of configuration parameters in `tools/unity/amast_config.h`.

### Fixed

- Event enum name in `apps/examples/workers/main.c`.
- Markup in `libs/event/README.rst`.

### Changed

- Rework `am_event_free()` to take pointer to event - not double pointer
- Use binary search of memory allocator in `am_event_allocate_x()`
- Rework `am_bit_u8_msb()`
- Rework `am_queue_ctor()` to take pointer and size separately
- Add `am_queue::capacity`
- Review IWYU pragmas usage
- Expand `AM_ASYNC_EXIT()` in `AM_ASYNC_END()`
- Use `AM_ASYNC_AWAIT()` to check for end of timeout in `apps/examples/async/main.c`
- Use debug non-optimized builds for pal set to stubs
- Improve `libs/timer/timer.h` API documentation
- Rename `am_timer::shot_in_ticks` to `am_timer::oneshot_ticks`
- Add comment to `am_ao_state_cfg::on_debug()`
- Update `libs/async/README.rst`
- Add asserts to async example async functions
- Move cppcheck warning suppression to `AM_ASYNC_BEGIN()`
- Amend `libs/hsm/README.rst`
- Improve `libs/event` comments
