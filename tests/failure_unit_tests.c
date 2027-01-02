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
 * @file failure_unit_tests.c
 * @brief The tests of the first failure: it is the same one for any number of workers, and no
 *   further item starts after it.
 */

#include <limits.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <test.h>
#include "../include/parallel.h"
#include "failure_unit_tests.h"
#include "system_wrapper.h"

/**
 * The items of a run.
 */
#define ITEM_COUNT 200

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * What happens in a run in which one item fails, and others above it.
 */
enum failure_order {

  /**
   * All of them fail at once, and nobody is held back.
   */
  FAILURE_ORDER_FREE,

  /**
   * The lowest one waits in its job, until the failure of a higher one is kept.
   */
  FAILURE_ORDER_HIGHER_FIRST,

  /**
   * The lowest one is held before its job starts, until the failure of a higher one is kept. It
   * has to be item 0.
   */
  FAILURE_ORDER_LOWEST_HELD,

  /**
   * Only the lowest one fails. The higher ones wait in their jobs until this failure is kept.
   */
  FAILURE_ORDER_LOWEST_ALONE,
};

/**
 * A run in which items fail.
 */
struct failing_run {

  /**
   * What happens in it.
   *
   * @var enum failure_order order.
   */
  enum failure_order order;

  /**
   * The lowest item that fails. Its job returns 3.
   *
   * @var size_t lowest_item.
   */
  size_t lowest_item;

  /**
   * How many items above it were started.
   *
   * @var atomic_int higher_count.
   */
  atomic_int higher_count;

  /**
   * How often each item below it was done.
   *
   * @var int done_counts[ITEM_COUNT].
   */
  int done_counts[ITEM_COUNT];
};

/**
 * Do an item above the lowest one that fails.
 *
 * @param struct failing_run *run
 *   The run.
 *
 * @return int
 *   4, a failure. When only the lowest one fails, 0, and 6 when its failure was never kept.
 */
static int do_higher_item(struct failing_run *run) {
  atomic_fetch_add(&run->higher_count, 1);
  if (run->order != FAILURE_ORDER_LOWEST_ALONE) {
    announce_failure();
    return 4;
  }
  bool is_kept = is_failure_kept_in_time();
  return is_kept ? 0 : 6;
}

/**
 * Do an item, or fail.
 *
 * @param void *context
 *   The struct failing_run.
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   0 for the items below the lowest one that fails, and 3 for this one; 5 when it waited for a
 *   higher one that never failed. do_higher_item() says what the others return.
 */
static int do_or_fail(void *context, size_t item, void *workspace) {
  struct failing_run *run = context;
  (void)workspace;
  if (item < run->lowest_item) {
    run->done_counts[item]++;
    return 0;
  }
  if (item > run->lowest_item) {
    return do_higher_item(run);
  }
  bool is_kept = (run->order == FAILURE_ORDER_HIGHER_FIRST) ? is_failure_kept_in_time() : true;
  announce_failure();
  return is_kept ? 3 : 5;
}

/**
 * Tell whether each item below the lowest one that fails was done once.
 *
 * @param const struct failing_run *run
 *   The run.
 *
 * @return bool
 *   true when it is so, otherwise false.
 */
static bool is_each_done_once_below(const struct failing_run *run) {
  for (size_t i = 0; i < run->lowest_item; i++) {
    if (run->done_counts[i] != 1) {
      return false;
    }
  }
  return true;
}

/**
 * Let items fail, and look at the report and at the items that were started.
 *
 * @param const char *name
 *   What happens in the run.
 * @param struct failing_run *run
 *   The run.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_failure(const char *name, struct failing_run *run, size_t worker_limit) {
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = do_or_fail, .context = run, .item_count = ITEM_COUNT, .worker_limit = worker_limit};
  forget_failures();
  if (run->order == FAILURE_ORDER_LOWEST_HELD) {
    hold_next_unlock();
  }
  enum parallel_status status = parallel_run(&request, &report);
  bool is_right = status == PARALLEL_JOB_FAILED && report.failed_item == run->lowest_item && report.failed_status == 3;
  bool is_whole = is_each_done_once_below(run);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "%zu workers, item %zu fails, %s", worker_limit, run->lowest_item, name);
  size_t failure_count = unit_test_report(subject, "the report has the lowest one, and each item below it was done once", is_right && is_whole && report.worker_count == worker_limit);

  // Each worker but the one with the lowest item can have one item above it, and gets no second
  // one.
  int higher_count = atomic_load(&run->higher_count);
  return failure_count + unit_test_report(subject, "no further item starts", higher_count < (int)worker_limit);
}

/**
 * Let all items fail from one on, with nobody held back.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_free_failures(void) {
  static const size_t lowest_items[] = {0, 1, 50, ITEM_COUNT - 2};
  size_t failure_count = 0;
  for (size_t i = 0; i < sizeof(lowest_items) / sizeof(lowest_items[0]); i++) {
    for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
      struct failing_run run = {.order = FAILURE_ORDER_FREE, .lowest_item = lowest_items[i]};
      failure_count += check_failure("and so do all above it", &run, worker_limit);
    }
  }
  return failure_count;
}

/**
 * Let a higher item fail first: while the job of the lowest one runs, and before it starts.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_higher_first(void) {
  size_t failure_count = 0;
  for (size_t worker_limit = 2; worker_limit <= MOST_WORKERS; worker_limit++) {
    struct failing_run started_run = {.order = FAILURE_ORDER_HIGHER_FIRST, .lowest_item = 50};
    failure_count += check_failure("while a higher one has failed", &started_run, worker_limit);
    struct failing_run held_run = {.order = FAILURE_ORDER_LOWEST_HELD, .lowest_item = 0};
    failure_count += check_failure("and starts when a higher one has failed", &held_run, worker_limit);
  }
  return failure_count;
}

/**
 * Let one item fail alone. All others would go well, so only the failure keeps them from
 * starting.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_stop(void) {
  size_t failure_count = 0;
  for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
    struct failing_run run = {.order = FAILURE_ORDER_LOWEST_ALONE, .lowest_item = 50};
    failure_count += check_failure("and no other one", &run, worker_limit);
  }
  return failure_count;
}

/**
 * Return a number below 0, which is a failure too.
 *
 * @param void *context
 *   Not used.
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   -1 for item 2, otherwise 0.
 */
static int fail_below_zero(void *context, size_t item, void *workspace) {
  (void)context;
  (void)workspace;
  return (item == 2) ? -1 : 0;
}

/**
 * Fail with a number below 0, and without a context.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_status_below_zero(void) {
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = fail_below_zero, .item_count = 5, .worker_limit = 3};
  enum parallel_status status = parallel_run(&request, &report);
  size_t failure_count = unit_test_text("a job that returns -1", report.error_text, "the job of item 2 gave the number -1");
  return failure_count + unit_test_report("a job that returns -1", "it has failed", status == PARALLEL_JOB_FAILED && report.failed_item == 2 && report.failed_status == -1);
}

/**
 * Fail with the smallest int, whatever the items are.
 *
 * @param void *context
 *   Not used.
 * @param size_t first_item
 *   Not used.
 * @param size_t item_count
 *   Not used.
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   INT_MIN, but 0 for the first block.
 */
static int fail_second_block(void *context, size_t first_item, size_t item_count, void *workspace) {
  (void)context;
  (void)item_count;
  (void)workspace;
  return (first_item == 0) ? 0 : INT_MIN;
}

/**
 * Let a block fail whose first item and whose number are the longest ones.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_longest_failure(void) {
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.block_job = fail_second_block, .block_size = PTRDIFF_MAX - 1, .item_count = PTRDIFF_MAX, .worker_limit = 2};
  enum parallel_status status = parallel_run(&request, &report);
  size_t failure_count = unit_test_text("a block with the last item", report.error_text, "the job of the block from item 9223372036854775806 on gave the number -2147483648");
  return failure_count + unit_test_report("a block with the last item", "it has failed", status == PARALLEL_JOB_FAILED && report.failed_item == PTRDIFF_MAX - 1 && report.failed_status == INT_MIN);
}

/**
 * Count the items that are started, and fail from item 2 on with a number below 0.
 *
 * @param void *context
 *   The count, an int. There is one worker only.
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   0 for the items 0 and 1, otherwise -1.
 */
static int count_and_fail(void *context, size_t item, void *workspace) {
  int *started_count = context;
  (void)workspace;
  (*started_count)++;
  return (item < 2) ? 0 : -1;
}

/**
 * Look that a number below 0 keeps the next item from starting.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_stop_below_zero(void) {
  int started_count = 0;
  const struct parallel_request request = {.job = count_and_fail, .context = &started_count, .item_count = 5, .worker_limit = 1};
  enum parallel_status status = parallel_run(&request, NULL);
  return unit_test_report("a job that returns -1", "no further item starts", status == PARALLEL_JOB_FAILED && started_count == 3);
}

/** {@inheritdoc} */
size_t run_failure_unit_tests(void) {
  size_t failure_count = test_free_failures();
  failure_count += test_higher_first();
  failure_count += test_stop();
  failure_count += test_status_below_zero();
  failure_count += test_longest_failure();
  return failure_count + test_stop_below_zero();
}
