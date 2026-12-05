=====
Timer
=====

Overview
========

The Timer module is an event-based timer library for handling timeouts.
It uses tick level time resolution and allows user to explicitly manage
the expired timer events.

Key Features
============

1. **Timer Event Management**:

   - Support for one-shot and periodic timer events.
   - Timer events can be of an arbitrary type with the only
     requirement of being inherited from ``struct am_timer_event``.
   - Expired events are delivered to the callback passed to
     ``am_timer_tick()``.
   - Arming, rearming and synchronous disarming take constant time.

2. **Tick-Based Operation**:

   - Timers operate on a tick-based system, updated with
     ``am_timer_tick()``.
   - Multiple tick rates can be applied to different instances of
     ``struct am_timer``.
   - Two doubly linked lists alternate roles on every tick. Events
     armed or rearmed during a tick start counting down on the next tick.

3. **Thread Safety**:

   - Critical sections managed using user-defined enter/exit callbacks.
   - Safe timer operations across concurrent tasks and/or ISRs, subject
     to the synchronization callbacks used.
   - Calls to ``am_timer_tick()`` on the same timer must not overlap or recur.

4. **Dynamic and Static Timer Allocation**:

   - Timer events can be allocated in any suitable way - the timer library
     is fully agnostic of it as long as the memory content remains
     valid throughout the lifetime of the timer event.

Design Considerations
=====================

1. **Timer Events**:

   Timer events ``am_timer_event`` encapsulate the details of scheduled
   operations. Each timer event includes:

   - Shot time: Number of ticks after which the event is fired.
   - Interval: Period between successive event firings (0 for one-shot events).

   The extended timer events ``am_timer_event_x`` inherit from ``am_timer_event``
   and add event specific context pointer.

2. **Critical Section Management**:

   The expiration callback runs with the timer critical section entered,
   after the timer state is updated. It may temporarily exit that critical
   section, but must reenter it before returning. If it retains the critical
   section, delivery and disarming are atomic. If it releases the critical
   section, an in-flight delivery may complete after disarming.

   Disarming never retracts already queued events. Keep timer event storage
   and delivery context valid until all callbacks and consumers finish.

   The AO timer adapter requires the same critical section callbacks as
   the AO library. It posts private events atomically and releases the
   critical section before publishing events.

Usage Examples
==============

The usage examples can be seen in timer unit tests `test.c` file.
The usage of the timer library in the application can be found in `apps/examples/async/main.c`.
