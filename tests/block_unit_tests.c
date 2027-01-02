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
 * @file block_unit_tests.c
 * @brief The tests of the jobs that do a block of items at once.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <test.h>
#include "../include/parallel.h"
#include "block_unit_tests.h"

/**
 * The most items of a run that counts each of them.
 */
#define MOST_ITEMS 1000

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * A run in blocks.
 */
struct block_run {

  /**
   * How many items it has.
   *
   * @var size_t item_count.
   */
  size_t item_count;

  /**
   * How many a block has.
   *
   * @var size_t block_size.
   */
  size_t block_size;

  /**
   * The item whose block fails, and all blocks after it. SIZE_MAX when none fails.
   *
   * @var size_t failing_item.
   */
  size_t failing_item;

  /**
   * How often each item was done. Each place belongs to one item, so it needs no lock.
   *
   * @var int done_counts[MOST_ITEMS].
   */
  int done_counts[MOST_ITEMS];

  /**
   * How many blocks began at a wrong item, or had a wrong size or workspace.
   *
   * @var atomic_int mistake_count.
   */
  atomic_int mistake_count;

  /**
   * How many blocks were done.
   *
   * @var size_t call_count.
   */
  size_t call_count;

  /**
   * How many items were done after the last call.
   *
   * @var size_t last_count.
   */
  size_t last_count;

  /**
   * How many workspaces were made.
   *
   * @var size_t workspace_count.
   */
  size_t workspace_count;
};

/**
 * The workspace of each worker, which needs none. It is another run, so a job that gets its
 * workspace in the place of its context finds a wrong block, and the run fails.
 */
static struct block_run workspace_run = {.block_size = 1};

/**
 * Do a block, or fail.
 *
 * @param size_t first_item
 *   The first item.
 * @param size_t item_count
 *   How many there are.
 * @param void *workspace
 *   The workspace_run, as count_workspace() gives it.
 * @param void *context
 *   The struct block_run.
 *
 * @return int
 *   0. 1 for a block that has the item that fails, or one above it. 2 for a block that is wrong, so
 *   that the run comes to its end.
 */
static int do_or_fail(size_t first_item, size_t item_count, void *workspace, void *context) {
  struct block_run *run = context;
  size_t left_count = run->item_count - first_item;
  size_t expected_count = (left_count < run->block_size) ? left_count : run->block_size;
  bool is_right = first_item % run->block_size == 0 && item_count == expected_count && workspace == &workspace_run;
  if (!is_right) {
    atomic_fetch_add(&run->mistake_count, 1);
    return 2;
  }
  for (size_t i = first_item; i < first_item + item_count && i < MOST_ITEMS; i++) {
    run->done_counts[i]++;
  }
  return (first_item + item_count > run->failing_item) ? 1 : 0;
}

/**
 * Hear how many items are done.
 *
 * @param size_t done_count
 *   How many there are.
 * @param void *context
 *   The struct block_run.
 */
static void hear_count(size_t done_count, void *context) {
  struct block_run *run = context;
  run->call_count++;
  run->last_count = done_count;
}

/**
 * Count a workspace.
 *
 * @param void *context
 *   The struct block_run.
 *
 * @return void*
 *   The workspace_run.
 */
static void* count_workspace(void *context) {
  struct block_run *run = context;
  run->workspace_count++;
  return &workspace_run;
}

/**
 * Leave a workspace as it is.
 *
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   Not used.
 */
static void keep_workspace(void *workspace, void *context) {
  (void)context;
  (void)workspace;
}

/**
 * Make the request for a run in blocks.
 *
 * @param struct block_run *run
 *   The run.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return struct parallel_request
 *   The request.
 */
static struct parallel_request block_request(struct block_run *run, size_t worker_limit) {
  struct parallel_request request = {.context = run, .item_count = run->item_count, .worker_limit = worker_limit, .item_done = hear_count};
  request.block_job = do_or_fail;
  request.block_size = run->block_size;
  request.create_workspace = count_workspace;
  request.destroy_workspace = keep_workspace;
  return request;
}

/**
 * Tell whether each item was done once, up to a number of them.
 *
 * @param const struct block_run *run
 *   The run.
 * @param size_t item_count
 *   How many items to look at.
 *
 * @return bool
 *   true when it is so, otherwise false.
 */
static bool is_each_done_once(const struct block_run *run, size_t item_count) {
  for (size_t i = 0; i < item_count; i++) {
    if (run->done_counts[i] != 1) {
      return false;
    }
  }
  return true;
}

/**
 * Cut some items into blocks, and look at the blocks, the items and the workers.
 *
 * @param size_t item_count
 *   How many items there are, MOST_ITEMS at most.
 * @param size_t block_size
 *   How many a block has.
 * @param size_t expected_blocks
 *   How many blocks there have to be.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_blocks(size_t item_count, size_t block_size, size_t expected_blocks) {
  static const size_t worker_limits[] = {1, 2, 7, MOST_WORKERS};
  size_t failure_count = 0;
  for (size_t i = 0; i < sizeof(worker_limits) / sizeof(worker_limits[0]); i++) {
    struct block_run run = {.item_count = item_count, .block_size = block_size, .failing_item = SIZE_MAX};
    const struct parallel_request request = block_request(&run, worker_limits[i]);
    struct parallel_report report = {.worker_count = 99};
    enum parallel_status status = parallel_run(&request, &report);
    char subject[NAME_SIZE];
    (void)snprintf(subject, sizeof(subject), "%zu items in blocks of %zu, and %zu workers", item_count, block_size, worker_limits[i]);
    bool is_whole = is_each_done_once(&run, item_count);
    int mistake_count = atomic_load(&run.mistake_count);
    failure_count += unit_test_report(subject, "each item is done once, and only the last block is shorter", status == PARALLEL_OK && is_whole && mistake_count == 0);
    failure_count += unit_test_report(subject, "each block has one call, and the last one has all items", run.call_count == expected_blocks && run.last_count == item_count);
    size_t expected_workers = (expected_blocks < worker_limits[i]) ? expected_blocks : worker_limits[i];
    failure_count += unit_test_report(subject, "there are never more workers or workspaces than blocks", report.worker_count == expected_workers && run.workspace_count == expected_workers);
  }
  return failure_count;
}

/**
 * Cut the most items that a run may have.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_largest_count(void) {
  struct block_run run = {.item_count = PTRDIFF_MAX, .block_size = PTRDIFF_MAX - 1, .failing_item = SIZE_MAX};
  const struct parallel_request request = block_request(&run, 4);
  enum parallel_status status = parallel_run(&request, NULL);
  int mistake_count = atomic_load(&run.mistake_count);
  size_t failure_count = unit_test_report("PTRDIFF_MAX items", "a block of all but one, and one of a single item", status == PARALLEL_OK && mistake_count == 0 && run.call_count == 2);
  return failure_count + unit_test_report("PTRDIFF_MAX items", "the last call has all of them, and two workers were enough", run.last_count == PTRDIFF_MAX && run.workspace_count == 2);
}

/**
 * Let all blocks fail from one item on.
 *
 * @param size_t failing_item
 *   This item.
 * @param size_t expected_item
 *   The first item of its block, when a block has 7.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_failure(size_t failing_item, size_t expected_item) {
  size_t failure_count = 0;
  for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
    struct block_run run = {.item_count = 500, .block_size = 7, .failing_item = failing_item};
    const struct parallel_request request = block_request(&run, worker_limit);
    struct parallel_report report = {.worker_count = 99};
    enum parallel_status status = parallel_run(&request, &report);
    char subject[NAME_SIZE];
    (void)snprintf(subject, sizeof(subject), "blocks of 7 that fail from item %zu on, and %zu workers", failing_item, worker_limit);
    char expected_text[NAME_SIZE];
    (void)snprintf(expected_text, sizeof(expected_text), "the job of the block from item %zu on gave the number 1", expected_item);
    failure_count += unit_test_text(subject, report.error_text, expected_text);
    failure_count += unit_test_report(subject, "the report has the first item of the lowest block", status == PARALLEL_JOB_FAILED && report.failed_item == expected_item && report.failed_status == 1);
    bool is_whole = is_each_done_once(&run, expected_item);
    failure_count += unit_test_report(subject, "each item below it is done once, and only these are counted", is_whole && run.last_count == expected_item);
  }
  return failure_count;
}

/** {@inheritdoc} */
size_t run_block_unit_tests(void) {
  size_t failure_count = check_blocks(0, 10, 0);
  failure_count += check_blocks(1, 10, 1);
  failure_count += check_blocks(9, 10, 1);
  failure_count += check_blocks(10, 10, 1);
  failure_count += check_blocks(11, 10, 2);
  failure_count += check_blocks(95, 10, 10);
  failure_count += check_blocks(MOST_ITEMS, 1, MOST_ITEMS);
  failure_count += check_blocks(MOST_ITEMS, 3, 334);
  failure_count += check_blocks(MOST_ITEMS, SIZE_MAX, 1);
  failure_count += test_largest_count();
  failure_count += check_failure(0, 0);
  failure_count += check_failure(50, 49);
  return failure_count + check_failure(499, 497);
}
