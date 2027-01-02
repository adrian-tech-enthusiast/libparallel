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
 * @file done_unit_tests.c
 * @brief The tests of the calls that say how many items are done.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <threads.h>
#include <test.h>
#include "../include/parallel.h"
#include "done_unit_tests.h"

/**
 * The items of a run.
 */
#define ITEM_COUNT 300

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * A run that says how many items are done.
 */
struct counted_run {

  /**
   * The item whose job fails, and all after it.
   *
   * @var size_t failing_item.
   */
  size_t failing_item;

  /**
   * How many jobs have gone well. Each job adds itself before it returns.
   *
   * @var atomic_size_t good_count.
   */
  atomic_size_t good_count;

  /**
   * True while a call runs.
   *
   * @var atomic_bool is_inside.
   */
  atomic_bool is_inside;

  /**
   * How often a call came while another one was running.
   *
   * @var atomic_int clash_count.
   */
  atomic_int clash_count;

  /**
   * The number of the last call. It has no lock, because there is one call at a time.
   *
   * @var size_t last_count.
   */
  size_t last_count;

  /**
   * How many calls had another number than the next one, or came before the job was over.
   *
   * @var size_t mistake_count.
   */
  size_t mistake_count;
};

/**
 * Do an item, or fail.
 *
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   The struct counted_run.
 *
 * @return int
 *   0 below the item that fails, otherwise 1.
 */
static int do_or_fail(size_t item, void *workspace, void *context) {
  struct counted_run *run = context;
  (void)workspace;
  if (item >= run->failing_item) {
    return 1;
  }
  atomic_fetch_add(&run->good_count, 1);
  return 0;
}

/**
 * Hear how many items are done, and let the other workers go on in the middle of it.
 *
 * @param size_t done_count
 *   How many there are.
 * @param void *context
 *   The struct counted_run.
 */
static void hear_count(size_t done_count, void *context) {
  struct counted_run *run = context;
  bool was_inside = atomic_exchange(&run->is_inside, true);
  atomic_fetch_add(&run->clash_count, was_inside ? 1 : 0);
  size_t good_count = atomic_load(&run->good_count);
  run->mistake_count += (done_count == run->last_count + 1 && done_count <= good_count) ? 0 : 1;
  thrd_yield();
  run->last_count = done_count;
  atomic_store(&run->is_inside, false);
}

/**
 * Do a run, and look at its calls.
 *
 * @param const char *name
 *   What is particular about it.
 * @param size_t failing_item
 *   The first item that fails. ITEM_COUNT when none does.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_calls(const char *name, size_t failing_item, size_t worker_limit) {
  struct counted_run run = {.failing_item = failing_item};
  const struct parallel_request request = {.job = do_or_fail, .context = &run, .item_count = ITEM_COUNT, .worker_limit = worker_limit, .item_done = hear_count};
  enum parallel_status status = parallel_run(&request, NULL);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "%zu workers, %s", worker_limit, name);
  enum parallel_status expected_status = (failing_item < ITEM_COUNT) ? PARALLEL_JOB_FAILED : PARALLEL_OK;
  size_t good_count = atomic_load(&run.good_count);
  int clash_count = atomic_load(&run.clash_count);
  size_t failure_count = unit_test_report(subject, "the calls count each item that is done, and no other one", status == expected_status && good_count == failing_item && run.last_count == good_count);
  failure_count += unit_test_report(subject, "their numbers come in the right order, each one after its job", run.mistake_count == 0);
  return failure_count + unit_test_report(subject, "there is one call at a time", clash_count == 0);
}

/**
 * Look that a run without items, and one that is refused, have no call.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_no_calls(void) {
  struct counted_run run = {.failing_item = ITEM_COUNT};
  struct parallel_request request = {.job = do_or_fail, .context = &run, .item_count = 0, .worker_limit = 4, .item_done = hear_count};
  enum parallel_status status = parallel_run(&request, NULL);
  size_t failure_count = unit_test_report("a run without items", "it has no call", status == PARALLEL_OK && run.last_count == 0 && run.mistake_count == 0);
  request.item_count = ITEM_COUNT;
  request.worker_limit = PARALLEL_MOST_WORKERS + 1;
  status = parallel_run(&request, NULL);
  return failure_count + unit_test_report("a run that is refused", "it has no call", status == PARALLEL_BAD_ARGUMENT && run.last_count == 0 && run.mistake_count == 0);
}

/** {@inheritdoc} */
size_t run_done_unit_tests(void) {
  size_t failure_count = test_no_calls();
  for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
    failure_count += check_calls("and each item goes well", ITEM_COUNT, worker_limit);
    failure_count += check_calls("and the items fail from 200 on", 200, worker_limit);
    failure_count += check_calls("and each item fails", 0, worker_limit);
  }
  return failure_count;
}
