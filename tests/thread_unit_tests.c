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
 * @file thread_unit_tests.c
 * @brief The tests of a system that gives fewer threads than asked for.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <logger_recorder.h>
#include <test.h>
#include "../include/parallel.h"
#include "system_wrapper.h"
#include "thread_unit_tests.h"

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * Count that an item is done.
 *
 * @param void *context
 *   The count, an atomic_int.
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   0.
 */
static int count_items(void *context, size_t item, void *workspace) {
  atomic_int *count = context;
  (void)item;
  (void)workspace;
  atomic_fetch_add(count, 1);
  return 0;
}

/**
 * Run with a system that gives only some threads.
 *
 * @param size_t thread_count
 *   How many it gives.
 * @param size_t expected_workers
 *   How many workers there are then.
 * @param const char *expected_log
 *   What the log has to say about it.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_threads(size_t thread_count, size_t expected_workers, const char *expected_log) {
  atomic_int count = 0;
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = count_items, .context = &count, .item_count = 100, .worker_limit = 8};
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  limit_threads(thread_count);
  enum parallel_status status = parallel_run(&request, &report);
  lift_thread_limit();
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "a system that gives %zu threads", thread_count);
  const char *log = logger_recorder_take(&recorder);
  size_t failure_count = unit_test_text(subject, log, expected_log);
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  failure_count += unit_test_report(subject, "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
  int done_count = atomic_load(&count);
  bool is_right = status == PARALLEL_OK && report.worker_count == expected_workers && done_count == 100;
  return failure_count + unit_test_report(subject, "the workers that there are do all the items, and the report has their number", is_right);
}

/**
 * Run with one worker, which is the calling thread.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_one_worker(void) {
  atomic_int count = 0;
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = count_items, .context = &count, .item_count = 100, .worker_limit = 1};
  (void)take_thread_request_count(); // Those of the tests before don't count.
  enum parallel_status status = parallel_run(&request, &report);
  int request_count = take_thread_request_count();
  int done_count = atomic_load(&count);
  size_t failure_count = unit_test_report("one worker", "it does all the items", status == PARALLEL_OK && report.worker_count == 1 && done_count == 100);
  return failure_count + unit_test_report("one worker", "it asks for no thread", request_count == 0);
}

/** {@inheritdoc} */
size_t run_thread_unit_tests(void) {
  size_t failure_count = check_threads(0, 1, "WARNING parallel: parallel_run() goes on with 1 of 8 workers: the system gives no more threads.\n");
  failure_count += check_threads(1, 2, "WARNING parallel: parallel_run() goes on with 2 of 8 workers: the system gives no more threads.\n");
  failure_count += check_threads(6, 7, "WARNING parallel: parallel_run() goes on with 7 of 8 workers: the system gives no more threads.\n");
  failure_count += check_threads(7, 8, "");
  return failure_count + test_one_worker();
}
