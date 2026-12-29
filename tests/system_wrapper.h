/**
 * @file system_wrapper.h
 * @brief Let the system refuse a thread or a lock when a test asks for that, count both, and let
 *   threads wait for a failure.
 *
 * TEST_WRAPS in library.conf sends each call of thrd_create(), mtx_init(), mtx_destroy() and
 * mtx_unlock() here.
 *
 * A job that fails says so with announce_failure(), and then its worker keeps the failure under the
 * lock of the items. As soon as this worker gives the lock back, the failure is kept, and the
 * threads that wait for it go on.
 */

#ifndef SYSTEM_WRAPPER_H
#define SYSTEM_WRAPPER_H

#include <stddef.h>

/**
 * Let the system give some more threads, and then none.
 *
 * @param size_t count
 *   How many it gives.
 */
void limit_threads(size_t count);

/**
 * Let the system give every thread again.
 */
void lift_thread_limit(void);

/**
 * Give how many threads the library has asked for since the last call of this function.
 *
 * @return int
 *   The number, with the threads that were refused.
 */
int take_thread_request_count(void);

/**
 * Let the system refuse the next lock.
 */
void refuse_next_lock(void);

/**
 * Forget the failures of the runs before.
 */
void forget_failures(void);

/**
 * Say that the job of this thread fails now.
 */
void announce_failure(void);

/**
 * Wait until a failure that was announced is kept.
 *
 * @return int
 *   1 when it is, and 0 when it never was.
 */
int wait_for_failure(void);

/**
 * Hold the next thread that gives a lock back, until a failure is kept. At the start of a run it
 * is the worker that has just taken item 0, and hasn't started it.
 */
void hold_next_unlock(void);

/**
 * Give the number of locks that nobody has given back.
 *
 * @return int
 *   The number.
 */
int count_open_locks(void);

#endif // SYSTEM_WRAPPER_H
