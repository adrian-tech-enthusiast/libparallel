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
 * @file worker_unit_tests.c
 * @brief The tests of a worker's number: no two jobs have the same one at once.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <threads.h>
#include <test.h>
#include <test_threads.h>
#include "../include/parallel.h"
#include "worker_unit_tests.h"

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * How many runs start inside of another one, and how many items each of them has.
 */
#define INNER_RUN_COUNT 3
#define INNER_ITEM_COUNT 100

/**
 * What the jobs of a run know about each other.
 */
struct number_watch {

  /**
   * How many workers there may be. Each of the first items waits until as many have begun, so
   * that each worker has a job at the same time.
   *
   * @var size_t worker_count.
   */
  size_t worker_count;

  /**
   * How many jobs have begun.
   *
   * @var atomic_size_t begun_count.
   */
  atomic_size_t begun_count;

  /**
   * True while a job has this number.
   *
   * @var atomic_bool is_taken[MOST_WORKERS].
   */
  atomic_bool is_taken[MOST_WORKERS];

  /**
   * How often a job got a number that another one had, or that is too large.
   *
   * @var atomic_int clash_count.
   */
  atomic_int clash_count;

  /**
   * The thread that called parallel_run().
   *
   * @var thrd_t caller.
   */
  thrd_t caller;

  /**
   * How many jobs had the number 0 on another thread than the caller's, or another number on it.
   *
   * @var atomic_int stranger_count.
   */
  atomic_int stranger_count;
};

/**
 * Take the number of a worker, and look whether it was free.
 *
 * @param void *context
 *   The struct number_watch.
 * @param size_t item
 *   Not used.
 * @param size_t worker
 *   The number.
 *
 * @return int
 *   0; 1 when the other workers never began.
 */
static int watch_number(void *context, size_t item, size_t worker) {
  struct number_watch *watch = context;
  (void)item;
  if (worker >= watch->worker_count) {
    atomic_fetch_add(&watch->clash_count, 1);
    return 0;
  }
  bool was_taken = atomic_exchange(&watch->is_taken[worker], true);
  atomic_fetch_add(&watch->clash_count, was_taken ? 1 : 0);
  thrd_t thread = thrd_current();
  bool is_caller = (thrd_equal(thread, watch->caller) != 0);
  bool is_first = (worker == 0);
  atomic_fetch_add(&watch->stranger_count, (is_caller == is_first) ? 0 : 1);
  atomic_fetch_add(&watch->begun_count, 1);
  bool have_all_begun = unit_test_has_reached(&watch->begun_count, watch->worker_count);
  atomic_store(&watch->is_taken[worker], false);
  return have_all_begun ? 0 : 1;
}

/**
 * Let all workers have a job at the same time, and look at their numbers.
 *
 * @param size_t worker_limit
 *   How many workers there are.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_numbers(size_t worker_limit) {
  struct number_watch watch = {.worker_count = worker_limit, .caller = thrd_current()};
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = watch_number, .context = &watch, .item_count = 20 * worker_limit, .worker_limit = worker_limit};
  enum parallel_status status = parallel_run(&request, &report);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "%zu workers at once", worker_limit);
  int clash_count = atomic_load(&watch.clash_count);
  int stranger_count = atomic_load(&watch.stranger_count);
  size_t failure_count = unit_test_report(subject, "each has a number of its own", status == PARALLEL_COMPLETE && clash_count == 0);
  return failure_count + unit_test_report(subject, "the calling thread is worker 0, and no other one is", stranger_count == 0);
}

/**
 * Add each item to the sum of its worker, which has no lock.
 *
 * @param void *context
 *   The sums, one for each worker.
 * @param size_t item
 *   The item.
 * @param size_t worker
 *   The worker.
 *
 * @return int
 *   0.
 */
static int add_to_workspace(void *context, size_t item, size_t worker) {
  size_t *sums = context;
  sums[worker] += item;
  return 0;
}

/**
 * Give each worker a workspace without a lock, and read them after the run.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_workspaces(void) {
  size_t sums[MOST_WORKERS] = {0};
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = add_to_workspace, .context = sums, .item_count = 10000, .worker_limit = MOST_WORKERS};
  enum parallel_status status = parallel_run(&request, &report);
  size_t sum = 0;
  for (size_t i = 0; i < MOST_WORKERS; i++) {
    sum += sums[i];
  }
  return unit_test_report("a workspace for each worker", "it needs no lock, and can be read after the run", status == PARALLEL_COMPLETE && sum == 49995000);
}

/**
 * The runs that the jobs of another run start.
 */
struct inner_runs {

  /**
   * How many of the outer jobs have begun.
   *
   * @var atomic_size_t begun_count.
   */
  atomic_size_t begun_count;

  /**
   * How often each item of each inner run was done. Each place belongs to one item, so it needs
   * no lock.
   *
   * @var int done_counts[INNER_RUN_COUNT][INNER_ITEM_COUNT].
   */
  int done_counts[INNER_RUN_COUNT][INNER_ITEM_COUNT];
};

/**
 * Count an item of an inner run.
 *
 * @param void *context
 *   The counts of this run.
 * @param size_t item
 *   The item.
 * @param size_t worker
 *   Not used.
 *
 * @return int
 *   0.
 */
static int count_inner_item(void *context, size_t item, size_t worker) {
  int *done_counts = context;
  (void)worker;
  done_counts[item]++;
  return 0;
}

/**
 * Start a run inside of a job, when all outer jobs have begun.
 *
 * @param void *context
 *   The struct inner_runs.
 * @param size_t item
 *   The number of the inner run.
 * @param size_t worker
 *   Not used.
 *
 * @return int
 *   0 when the inner run is complete and had all its workers, otherwise 1.
 */
static int start_inner_run(void *context, size_t item, size_t worker) {
  struct inner_runs *runs = context;
  (void)worker;
  atomic_fetch_add(&runs->begun_count, 1);
  bool have_all_begun = unit_test_has_reached(&runs->begun_count, INNER_RUN_COUNT);
  if (!have_all_begun) {
    return 1;
  }
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = count_inner_item, .context = runs->done_counts[item], .item_count = INNER_ITEM_COUNT, .worker_limit = 3};
  enum parallel_status status = parallel_run(&request, &report);
  return (status == PARALLEL_COMPLETE && report.worker_count == 3) ? 0 : 1;
}

/**
 * Let three workers have a run of their own at the same time, each with three workers.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_inner_runs(void) {
  struct inner_runs runs = {.begun_count = 0};
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = start_inner_run, .context = &runs, .item_count = INNER_RUN_COUNT, .worker_limit = INNER_RUN_COUNT};
  enum parallel_status status = parallel_run(&request, &report);
  size_t right_count = 0;
  for (size_t run = 0; run < INNER_RUN_COUNT; run++) {
    for (size_t item = 0; item < INNER_ITEM_COUNT; item++) {
      right_count += (runs.done_counts[run][item] == 1) ? 1 : 0;
    }
  }
  size_t failure_count = unit_test_report("three runs inside of a run", "they run at the same time, each with three workers", status == PARALLEL_COMPLETE);
  return failure_count + unit_test_report("three runs inside of a run", "each item of each one is done once", right_count == INNER_RUN_COUNT * INNER_ITEM_COUNT);
}

/** {@inheritdoc} */
size_t run_worker_unit_tests(void) {
  size_t failure_count = 0;
  for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
    failure_count += check_numbers(worker_limit);
  }
  failure_count += test_workspaces();
  return failure_count + test_inner_runs();
}
