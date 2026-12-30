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
 * @file system_wrapper.c
 * @brief Let the system refuse a thread or a lock when a test asks for that, count both, let
 *   threads wait for a failure, and give other processors.
 *
 * Several runs can start at the same time, so the numbers here are atomic. The two planned files
 * are for one thread only.
 */

#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <threads.h>
#include <test.h>
#include "system_wrapper.h"

/**
 * How many threads the system still gives.
 */
static atomic_size_t threads_left = SIZE_MAX;

/**
 * How many threads the library has asked for since the last take_thread_request_count().
 */
static atomic_int thread_request_count = 0;

/**
 * 1 when the system refuses the next lock.
 */
static atomic_int is_lock_refused = 0;

/**
 * How many locks there are now.
 */
static atomic_int open_lock_count = 0;

/**
 * 1 from announce_failure() until this thread gives a lock back.
 */
static _Thread_local int is_failure_announced = 0;

/**
 * 1 when a failure is kept.
 */
static atomic_int is_failure_kept = 0;

/**
 * 1 when the next thread that gives a lock back has to wait for a failure.
 */
static atomic_int is_next_unlock_held = 0;

/**
 * 1 when the two files that name the processors are planned.
 */
static int are_files_planned = 0;

/**
 * The planned text of the file about the thread. NULL when it isn't there.
 */
static const char *planned_status = NULL;

/**
 * The planned text of the file with the processors that are switched on. NULL when it isn't there.
 */
static const char *planned_online = NULL;

/**
 * Call the system's own thrd_create().
 *
 * @param thrd_t *thread
 *   Receives the thread.
 * @param thrd_start_t function
 *   What it runs.
 * @param void *context
 *   What the function gets.
 *
 * @return int
 *   thrd_success, or why there is no thread.
 */
int __real_thrd_create(thrd_t *thread, thrd_start_t function, void *context);

/**
 * Start a thread, unless the system has given all that the test allows.
 *
 * @param thrd_t *thread
 *   Receives the thread.
 * @param thrd_start_t function
 *   What it runs.
 * @param void *context
 *   What the function gets.
 *
 * @return int
 *   thrd_success, or why there is no thread.
 */
int __wrap_thrd_create(thrd_t *thread, thrd_start_t function, void *context);

/**
 * Call the system's own mtx_init().
 *
 * @param mtx_t *mutex
 *   The lock.
 * @param int type
 *   Its type.
 *
 * @return int
 *   thrd_success, or thrd_error.
 */
int __real_mtx_init(mtx_t *mutex, int type);

/**
 * Prepare a lock, unless the test wants none.
 *
 * @param mtx_t *mutex
 *   The lock.
 * @param int type
 *   Its type.
 *
 * @return int
 *   thrd_success, or thrd_error.
 */
int __wrap_mtx_init(mtx_t *mutex, int type);

/**
 * Call the system's own mtx_destroy().
 *
 * @param mtx_t *mutex
 *   The lock.
 */
void __real_mtx_destroy(mtx_t *mutex);

/**
 * Give a lock back, and count it.
 *
 * @param mtx_t *mutex
 *   The lock.
 */
void __wrap_mtx_destroy(mtx_t *mutex);

/**
 * Call the system's own mtx_unlock().
 *
 * @param mtx_t *mutex
 *   The lock.
 *
 * @return int
 *   thrd_success, or thrd_error.
 */
int __real_mtx_unlock(mtx_t *mutex);

/**
 * Let others take a lock. Then say that a failure is kept, or wait for one, when a test wants it.
 *
 * @param mtx_t *mutex
 *   The lock.
 *
 * @return int
 *   thrd_success, or thrd_error.
 */
int __wrap_mtx_unlock(mtx_t *mutex);

/**
 * Call the system's own fopen().
 *
 * @param const char *path
 *   The file.
 * @param const char *mode
 *   What it is opened for.
 *
 * @return FILE*
 *   The file, or NULL.
 */
FILE* __real_fopen(const char *path, const char *mode);

/**
 * Open a file, or a planned one in its place.
 *
 * @param const char *path
 *   The file.
 * @param const char *mode
 *   What it is opened for.
 *
 * @return FILE*
 *   The file, or NULL.
 */
FILE* __wrap_fopen(const char *path, const char *mode);

/** {@inheritdoc} */
void limit_threads(size_t count) {
  atomic_store(&threads_left, count);
}

/** {@inheritdoc} */
void lift_thread_limit(void) {
  atomic_store(&threads_left, SIZE_MAX);
}

/** {@inheritdoc} */
int take_thread_request_count(void) {
  return atomic_exchange(&thread_request_count, 0);
}

/** {@inheritdoc} */
void refuse_next_lock(void) {
  atomic_store(&is_lock_refused, 1);
}

/** {@inheritdoc} */
int count_open_locks(void) {
  return atomic_load(&open_lock_count);
}

/** {@inheritdoc} */
void forget_failures(void) {
  atomic_store(&is_failure_kept, 0);
}

/** {@inheritdoc} */
void announce_failure(void) {
  is_failure_announced = 1;
}

/** {@inheritdoc} */
int wait_for_failure(void) {
  return unit_test_wait_for(&is_failure_kept, 1);
}

/** {@inheritdoc} */
void hold_next_unlock(void) {
  atomic_store(&is_next_unlock_held, 1);
}

/** {@inheritdoc} */
int __wrap_thrd_create(thrd_t *thread, thrd_start_t function, void *context) {
  atomic_fetch_add(&thread_request_count, 1);

  // A test that limits the threads has one run, so nobody takes one between these two steps.
  size_t left_count = atomic_load(&threads_left);
  if (left_count == 0) {
    return thrd_error;
  }
  atomic_fetch_sub(&threads_left, 1);
  return __real_thrd_create(thread, function, context);
}

/** {@inheritdoc} */
int __wrap_mtx_init(mtx_t *mutex, int type) {
  int was_refused = atomic_exchange(&is_lock_refused, 0);
  if (was_refused != 0) {
    return thrd_error;
  }
  atomic_fetch_add(&open_lock_count, 1);
  return __real_mtx_init(mutex, type);
}

/** {@inheritdoc} */
void __wrap_mtx_destroy(mtx_t *mutex) {
  atomic_fetch_sub(&open_lock_count, 1);
  __real_mtx_destroy(mutex);
}

/** {@inheritdoc} */
int __wrap_mtx_unlock(mtx_t *mutex) {
  int status = __real_mtx_unlock(mutex);
  if (is_failure_announced != 0) {
    is_failure_announced = 0;
    atomic_store(&is_failure_kept, 1);
  }
  int is_held = atomic_exchange(&is_next_unlock_held, 0);
  if (is_held != 0) {
    (void)wait_for_failure(); // Without a failure, the test sees that by itself.
  }
  return status;
}

/** {@inheritdoc} */
void plan_processor_files(const char *status_text, const char *online_text) {
  are_files_planned = 1;
  planned_status = status_text;
  planned_online = online_text;
}

/** {@inheritdoc} */
void leave_processor_files(void) {
  are_files_planned = 0;
}

/** {@inheritdoc} */
FILE* __wrap_fopen(const char *path, const char *mode) {
  if (are_files_planned == 0) {
    return __real_fopen(path, mode);
  }

  // A file with another name isn't there, so the library has to ask for the right ones.
  const char *text = NULL;
  if (strcmp(path, "/proc/thread-self/status") == 0) {
    text = planned_status;
  }
  if (strcmp(path, "/sys/devices/system/cpu/online") == 0) {
    text = planned_online;
  }
  if (text == NULL) {
    return NULL;
  }
  size_t length = strlen(text);
  return unit_test_open_text(text, length);
}
