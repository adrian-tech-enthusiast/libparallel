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
 * @file workspace_unit_tests.c
 * @brief The tests of the workspaces: when they are made, and when they go back.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <threads.h>
#include <logger_recorder.h>
#include <test.h>
#include "../include/parallel.h"
#include "system_wrapper.h"
#include "workspace_unit_tests.h"

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * The items of a run, if nothing else is said, and their sum.
 */
#define ITEM_COUNT 1000
#define ITEM_SUM 499500

/**
 * What happens to the workspaces of a run.
 */
struct workspace_log {

  /**
   * The sum of the items that each worker had. Each place is a workspace.
   *
   * @var size_t sums[MOST_WORKERS].
   */
  size_t sums[MOST_WORKERS];

  /**
   * How many workspaces there can be.
   *
   * @var size_t limit.
   */
  size_t limit;

  /**
   * How many were made.
   *
   * @var size_t created_count.
   */
  size_t created_count;

  /**
   * How many are not given back.
   *
   * @var size_t open_count.
   */
  size_t open_count;

  /**
   * The sum of all workers, which is complete when the last workspace is given back.
   *
   * @var size_t sum.
   */
  size_t sum;

  /**
   * The item whose job fails.
   *
   * @var size_t failing_item.
   */
  size_t failing_item;

  /**
   * How many jobs have begun.
   *
   * @var atomic_size_t begun_count.
   */
  atomic_size_t begun_count;

  /**
   * How many jobs have come to their end.
   *
   * @var atomic_size_t ended_count.
   */
  atomic_size_t ended_count;

  /**
   * The thread that called parallel_run().
   *
   * @var thrd_t caller.
   */
  thrd_t caller;

  /**
   * How many calls came on another thread, at a wrong time, or with a wrong workspace.
   *
   * @var size_t mistake_count.
   */
  size_t mistake_count;
};

/**
 * Make a workspace, and look that this thread is the caller's, and that no job has begun.
 *
 * @param void *context
 *   The struct workspace_log.
 *
 * @return void*
 *   The next place of the sums, or NULL when there are no more.
 */
static void* open_workspace(void *context) {
  struct workspace_log *log = context;
  thrd_t thread = thrd_current();
  bool is_caller = (thrd_equal(thread, log->caller) != 0);
  size_t begun_count = atomic_load(&log->begun_count);
  log->mistake_count += (is_caller && begun_count == 0) ? 0 : 1;
  if (log->created_count == log->limit) {
    return NULL;
  }
  log->created_count++;
  log->open_count++;
  return &log->sums[log->created_count - 1];
}

/**
 * Take a workspace back, and look that this thread is the caller's, that each job has come to its
 * end, and that it is the last one of those that are open.
 *
 * @param void *context
 *   The struct workspace_log.
 * @param void *workspace
 *   The place of the sums.
 */
static void close_workspace(void *context, void *workspace) {
  struct workspace_log *log = context;
  const size_t *own_sum = workspace;
  thrd_t thread = thrd_current();
  bool is_caller = (thrd_equal(thread, log->caller) != 0);
  size_t begun_count = atomic_load(&log->begun_count);
  size_t ended_count = atomic_load(&log->ended_count);
  bool is_last = log->open_count > 0 && own_sum == &log->sums[log->open_count - 1];
  log->mistake_count += (is_caller && begun_count == ended_count && is_last) ? 0 : 1;
  if (is_last) {
    log->open_count--;
    log->sum += *own_sum;
  }
}

/**
 * Add an item to the sum of its worker, which has no lock.
 *
 * @param void *context
 *   The struct workspace_log.
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   The place of the sums.
 *
 * @return int
 *   0; 1 for the item that fails.
 */
static int add_to_workspace(void *context, size_t item, void *workspace) {
  struct workspace_log *log = context;
  size_t *own_sum = workspace;
  atomic_fetch_add(&log->begun_count, 1);
  *own_sum += item;
  atomic_fetch_add(&log->ended_count, 1);
  return (item == log->failing_item) ? 1 : 0;
}

/**
 * Start the log of a run in which each workspace can be made, and no job fails.
 *
 * @return struct workspace_log
 *   The log.
 */
static struct workspace_log start_log(void) {
  return (struct workspace_log){.limit = MOST_WORKERS, .failing_item = ITEM_COUNT, .caller = thrd_current()};
}

/**
 * Make a request whose workers have workspaces.
 *
 * @param struct workspace_log *log
 *   What happens to them.
 * @param size_t item_count
 *   How many items there are.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return struct parallel_request
 *   The request.
 */
static struct parallel_request workspace_request(struct workspace_log *log, size_t item_count, size_t worker_limit) {
  struct parallel_request request = {.job = add_to_workspace, .context = log, .item_count = item_count, .worker_limit = worker_limit};
  request.create_workspace = open_workspace;
  request.destroy_workspace = close_workspace;
  return request;
}

/**
 * Check how many workspaces a run has made, and that each one went back in the right way.
 *
 * @param const char *subject
 *   What is particular about the run.
 * @param const struct workspace_log *log
 *   What happened to the workspaces.
 * @param size_t expected_count
 *   How many there have to be.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_log(const char *subject, const struct workspace_log *log, size_t expected_count) {
  size_t failure_count = unit_test_report(subject, "each worker gets one before the first job", log->created_count == expected_count);
  return failure_count + unit_test_report(subject, "each one goes back once after the last job, the last one first", log->open_count == 0 && log->mistake_count == 0);
}

/**
 * Let the workers add up their items, each one without a lock.
 *
 * @param size_t item_count
 *   How many items there are.
 * @param size_t worker_limit
 *   How many workers there may be.
 * @param size_t expected_count
 *   How many workspaces there have to be.
 * @param size_t expected_sum
 *   The sum of all items.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_sum(size_t item_count, size_t worker_limit, size_t expected_count, size_t expected_sum) {
  struct workspace_log log = start_log();
  const struct parallel_request request = workspace_request(&log, item_count, worker_limit);
  enum parallel_status status = parallel_run(&request, NULL);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "workspaces for %zu items and a limit of %zu", item_count, worker_limit);
  size_t failure_count = check_log(subject, &log, expected_count);
  return failure_count + unit_test_report(subject, "they need no lock, and can be added up at the end", status == PARALLEL_OK && log.sum == expected_sum);
}

/**
 * Let a job fail, and let the system give fewer threads.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_hard_runs(void) {
  struct workspace_log log = start_log();
  log.failing_item = 50;
  struct parallel_request request = workspace_request(&log, ITEM_COUNT, 8);
  enum parallel_status status = parallel_run(&request, NULL);
  size_t failure_count = unit_test_report("workspaces of a run that fails", "the run says so", status == PARALLEL_JOB_FAILED);
  failure_count += check_log("workspaces of a run that fails", &log, 8);
  log = start_log();
  limit_threads(2);
  status = parallel_run(&request, NULL);
  lift_thread_limit();
  failure_count += unit_test_report("workspaces for more workers than threads", "the others do all the items", status == PARALLEL_OK && log.sum == ITEM_SUM);
  return failure_count + check_log("workspaces for more workers than threads", &log, 8);
}

/**
 * Let one workspace of four be missing.
 *
 * @param const char *subject
 *   Which one it is.
 * @param size_t limit
 *   How many can be made before it.
 * @param const char *expected_log
 *   What the log has to say.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_missing(const char *subject, size_t limit, const char *expected_log) {
  struct workspace_log log = start_log();
  log.limit = limit;
  const struct parallel_request request = workspace_request(&log, ITEM_COUNT, 4);
  struct parallel_report report = {.worker_count = 99, .failed_item = 99, .failed_status = 99};
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  enum parallel_status status = parallel_run(&request, &report);
  const char *text = logger_recorder_take(&recorder);
  size_t failure_count = unit_test_text(subject, text, expected_log);
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  failure_count += unit_test_report(subject, "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
  failure_count += check_log(subject, &log, limit);
  size_t begun_count = atomic_load(&log.begun_count);
  bool is_empty = report.worker_count == 0 && report.failed_item == 0 && report.failed_status == 0;
  return failure_count + unit_test_report(subject, "no job starts, and the report has zeros", status == PARALLEL_NO_WORKSPACE && begun_count == 0 && is_empty);
}

/**
 * Give only one of the two functions.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_half_requests(void) {
  static const char expected_log[] = "ERROR parallel: parallel_run() needs both functions for the workspaces, or none.\n";
  struct workspace_log log = start_log();
  struct parallel_request request = workspace_request(&log, ITEM_COUNT, 4);
  request.destroy_workspace = NULL;
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  enum parallel_status status = parallel_run(&request, NULL);
  const char *text = logger_recorder_take(&recorder);
  size_t failure_count = unit_test_text("no function that takes a workspace back", text, expected_log);
  failure_count += unit_test_report("no function that takes a workspace back", "the run is refused, and none is made", status == PARALLEL_BAD_ARGUMENT && log.created_count == 0);
  request = workspace_request(&log, ITEM_COUNT, 4);
  request.create_workspace = NULL;
  status = parallel_run(&request, NULL);
  text = logger_recorder_take(&recorder);
  failure_count += unit_test_text("no function that makes a workspace", text, expected_log);
  size_t begun_count = atomic_load(&log.begun_count);
  failure_count += unit_test_report("no function that makes a workspace", "the run is refused, and no job starts", status == PARALLEL_BAD_ARGUMENT && begun_count == 0 && log.mistake_count == 0);
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  return failure_count + unit_test_report("only one of the two functions", "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
}

/**
 * Look that a job gets no workspace.
 *
 * @param void *context
 *   Not used.
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   What the job gets for it.
 *
 * @return int
 *   0 when it is NULL, otherwise 1.
 */
static int expect_no_workspace(void *context, size_t item, void *workspace) {
  (void)context;
  (void)item;
  return (workspace == NULL) ? 0 : 1;
}

/** {@inheritdoc} */
size_t run_workspace_unit_tests(void) {
  size_t failure_count = 0;
  for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
    failure_count += check_sum(ITEM_COUNT, worker_limit, worker_limit, ITEM_SUM);
  }
  failure_count += check_sum(3, 8, 3, 3);
  failure_count += check_sum(0, 8, 0, 0);
  failure_count += test_hard_runs();
  failure_count += check_missing("the first workspace is missing", 0, "ERROR parallel: parallel_run() got only 0 of 4 workspaces for its workers.\n");
  failure_count += check_missing("the second workspace is missing", 1, "ERROR parallel: parallel_run() got only 1 of 4 workspaces for its workers.\n");
  failure_count += check_missing("the last workspace is missing", 3, "ERROR parallel: parallel_run() got only 3 of 4 workspaces for its workers.\n");
  failure_count += test_half_requests();
  const struct parallel_request request = {.job = expect_no_workspace, .item_count = 100, .worker_limit = 4};
  enum parallel_status status = parallel_run(&request, NULL);
  return failure_count + unit_test_report("a request without workspaces", "each job gets NULL", status == PARALLEL_OK);
}
