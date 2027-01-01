/*
  +----------------------------------------------------------------------+
  | Copyright 2026 Adrián Morelos                                        |
  +----------------------------------------------------------------------+
  | This source file is subject to the Apache License 2.0 that is        |
  | bundled with this package in the file LICENSE, and is available      |
  | through the World Wide Web at                                        |
  | <https://www.apache.org/licenses/LICENSE-2.0>.                       |
  |                                                                      |
  | SPDX-License-Identifier: Apache-2.0                                  |
  +----------------------------------------------------------------------+
  | Author: Adrián Morelos <https://github.com/adrian-tech-enthusiast>   |
  +----------------------------------------------------------------------+
*/

/**
 * @file system_wrapper.h
 * @brief Let the system refuse a thread or a lock when a test asks for that, count both, let
 *   threads wait for a failure, and give other processors.
 *
 * TEST_WRAPS in library.conf sends each call of thrd_create(), mtx_init(), mtx_destroy(),
 * mtx_unlock() and fopen() here.
 *
 * A job that fails says so with announce_failure(), and then its worker keeps the failure under the
 * lock of the items. As soon as this worker gives the lock back, the failure is kept, and the
 * threads that wait for it go on.
 */

#ifndef SYSTEM_WRAPPER_H
#define SYSTEM_WRAPPER_H

#include <stdbool.h>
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
 * Count the threads that the library asks for from 0 again.
 */
void forget_thread_requests(void);

/**
 * Give how many threads the library has asked for since the last call of this function, or of
 * forget_thread_requests().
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
 * Tell whether a failure that was announced is kept, and wait for it.
 *
 * @return bool
 *   true when it is, and false when it never was.
 */
bool is_failure_kept_in_time(void);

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

/**
 * Let the two files that name the processors hold other texts.
 *
 * @param const char *status_text
 *   The text of the file about the thread. NULL when there is no such file.
 * @param const char *online_text
 *   The text of the file with the processors that are switched on. NULL when there is no such file.
 */
void plan_processor_files(const char *status_text, const char *online_text);

/**
 * Let the two files be those of the system again.
 */
void leave_processor_files(void);

#endif // SYSTEM_WRAPPER_H
