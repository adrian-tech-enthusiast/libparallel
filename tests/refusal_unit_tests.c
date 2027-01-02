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
 * @file refusal_unit_tests.c
 * @brief The tests of what is refused, and of what the report says then. The log says nothing.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <allocator_counter.h>
#include <allocator_counter_failures.h>
#include <logger_recorder.h>
#include <test.h>
#include "../include/parallel.h"
#include "refusal_unit_tests.h"
#include "system_wrapper.h"

/**
 * The most items of a right run here.
 */
#define MOST_ITEMS 5

/**
 * Count a job that should never have been started.
 *
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   The count, an int. A right run here has one worker.
 *
 * @return int
 *   0. 1 after more jobs than a right run here has, so that a run which should have been refused
 *   comes to its end.
 */
static int count_job(size_t item, void *workspace, void *context) {
  int *count = context;
  (void)item;
  (void)workspace;
  (*count)++;
  return (*count > MOST_ITEMS) ? 1 : 0;
}

/**
 * Fail, whatever the item is.
 *
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   Not used.
 *
 * @return int
 *   Always 1, a failure.
 */
static int fail_job(size_t item, void *workspace, void *context) {
  (void)context;
  (void)item;
  (void)workspace;
  return 1;
}

/**
 * Check that a request is refused: no job starts, the report says why, and the log says nothing.
 *
 * @param const char *subject
 *   What is wrong with it.
 * @param const struct parallel_request *request
 *   The request. Its context is an int, the count of the jobs.
 * @param const int *job_count
 *   This count.
 * @param enum parallel_status expected_status
 *   The status that it has to give.
 * @param const char *expected_text
 *   What the report has to say.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_refusal(const char *subject, const struct parallel_request *request, const int *job_count, enum parallel_status expected_status, const char *expected_text) {
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  struct parallel_report report = {.worker_count = 99, .failed_item = 99, .failed_status = 99, .error_text = "old"};
  enum parallel_status status = parallel_run(request, &report);
  size_t failure_count = unit_test_text(subject, report.error_text, expected_text);
  const char *log = logger_recorder_take(&recorder);
  failure_count += unit_test_report(subject, "the log says nothing", log[0] == '\0');
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  bool has_no_job = report.worker_count == 0 && report.failed_item == SIZE_MAX && report.failed_status == 0;
  bool is_refused = status == expected_status && *job_count == 0 && has_no_job;
  failure_count += unit_test_report(subject, "it is refused, and the report has no worker and no failed item", is_refused);
  return failure_count + unit_test_report(subject, "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
}

/**
 * Refuse the requests that are wrong.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_wrong_requests(void) {
  static const char no_job[] = "job and block_job are both NULL, and a request needs one of them";
  static const char many_workers[] = "worker_limit is 1025, and 1024 is the most";
  static const char endless_workers[] = "worker_limit is 18446744073709551615, and 1024 is the most";
  static const char many_items[] = "item_count is 9223372036854775808, and 9223372036854775807 is the most: a subtraction may have gone below 0";
  static const char endless_items[] = "item_count is 18446744073709551615, and 9223372036854775807 is the most: a subtraction may have gone below 0";
  int job_count = 0;
  struct parallel_request request = {.job = count_job, .context = &job_count, .item_count = 5, .worker_limit = PARALLEL_MOST_WORKERS + 1};
  size_t failure_count = check_refusal("no request", NULL, &job_count, PARALLEL_BAD_ARGUMENT, "the request is NULL");
  failure_count += check_refusal("one worker too many", &request, &job_count, PARALLEL_BAD_ARGUMENT, many_workers);
  request.worker_limit = SIZE_MAX;
  failure_count += check_refusal("a limit that went below 0", &request, &job_count, PARALLEL_BAD_ARGUMENT, endless_workers);
  request.item_count = 0;
  failure_count += check_refusal("a wrong limit for no items", &request, &job_count, PARALLEL_BAD_ARGUMENT, endless_workers);
  request = (struct parallel_request){.job = count_job, .context = &job_count, .item_count = (size_t)PTRDIFF_MAX + 1, .worker_limit = 1};
  failure_count += check_refusal("one item more than PTRDIFF_MAX", &request, &job_count, PARALLEL_BAD_ARGUMENT, many_items);
  request.item_count = SIZE_MAX;
  failure_count += check_refusal("a number of items that went below 0", &request, &job_count, PARALLEL_BAD_ARGUMENT, endless_items);
  request = (struct parallel_request){.context = &job_count, .item_count = 5, .worker_limit = 1};
  return failure_count + check_refusal("no job", &request, &job_count, PARALLEL_BAD_ARGUMENT, no_job);
}

/**
 * Count a block job that should never have started.
 *
 * @param size_t first_item
 *   Not used.
 * @param size_t item_count
 *   Not used.
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   The count, an int.
 *
 * @return int
 *   0.
 */
static int count_block_job(size_t first_item, size_t item_count, void *workspace, void *context) {
  int *job_count = context;
  (void)first_item;
  (void)item_count;
  (void)workspace;
  (*job_count)++;
  return 0;
}

/**
 * Refuse the requests whose job and block size don't fit together.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_wrong_blocks(void) {
  int job_count = 0;
  struct parallel_request request = {.job = count_job, .context = &job_count, .item_count = 5, .worker_limit = 1, .block_job = count_block_job, .block_size = 2};
  size_t failure_count = check_refusal("two jobs", &request, &job_count, PARALLEL_BAD_ARGUMENT, "the request has a job and a block_job, and only one of them can run");
  request.job = NULL;
  request.block_size = 0;
  failure_count += check_refusal("a block job without a block size", &request, &job_count, PARALLEL_BAD_ARGUMENT, "block_size is 0, and a block_job needs at least 1");
  request = (struct parallel_request){.job = count_job, .context = &job_count, .item_count = 5, .worker_limit = 1, .block_size = 1};
  return failure_count + check_refusal("a block size without a block job", &request, &job_count, PARALLEL_BAD_ARGUMENT, "block_size is 1, and only a block_job has one");
}

/**
 * Make no workspace: a request with a list has no use for this function.
 *
 * @param void *context
 *   Not used.
 *
 * @return void*
 *   NULL.
 */
static void* make_nothing(void *context) {
  (void)context;
  return NULL;
}

/**
 * Take no workspace back.
 *
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   Not used.
 */
static void free_nothing(void *workspace, void *context) {
  (void)context;
  (void)workspace;
}

/**
 * Refuse a request for the size and the count of its list of workspaces.
 *
 * @param const char *subject
 *   What is wrong with them.
 * @param void *workspaces
 *   The list, or NULL.
 * @param size_t workspace_size
 *   The bytes of a place.
 * @param size_t workspace_count
 *   How many places there are.
 * @param const char *expected_text
 *   What the report has to say.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_wrong_list(const char *subject, void *workspaces, size_t workspace_size, size_t workspace_count, const char *expected_text) {
  int job_count = 0;
  const struct parallel_request request = {
    .job = count_job,
    .context = &job_count,
    .item_count = 5,
    .worker_limit = 1,
    .workspaces = workspaces,
    .workspace_size = workspace_size,
    .workspace_count = workspace_count,
  };
  return check_refusal(subject, &request, &job_count, PARALLEL_BAD_ARGUMENT, expected_text);
}

/**
 * Refuse the requests whose list of workspaces is wrong.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_wrong_lists(void) {
  int places[2] = {0};
  size_t failure_count = check_wrong_list("a list that got no memory", NULL, 4, 2, "workspaces is NULL, but workspace_size is 4 and workspace_count is 2: there may have been no memory for the list");
  failure_count += check_wrong_list("a size without a list", NULL, 4, 0, "workspaces is NULL, but workspace_size is 4 and workspace_count is 0: there may have been no memory for the list");
  failure_count += check_wrong_list("a count without a list", NULL, 0, 2, "workspaces is NULL, but workspace_size is 0 and workspace_count is 2: there may have been no memory for the list");
  failure_count += check_wrong_list("the longest sentence", NULL, SIZE_MAX, SIZE_MAX, "workspaces is NULL, but workspace_size is 18446744073709551615 and workspace_count is 18446744073709551615: there may have been no memory for the list");
  failure_count += check_wrong_list("a list without a size", places, 0, 2, "workspace_size is 0 and workspace_count is 2, and a list needs at least 1 for both");
  failure_count += check_wrong_list("a list without a count", places, 4, 0, "workspace_size is 4 and workspace_count is 0, and a list needs at least 1 for both");
  failure_count += check_wrong_list("a count of places that went below 0", places, 1, SIZE_MAX, "workspace_size is 1 and workspace_count is 18446744073709551615, and no memory has room for that");
  failure_count += check_wrong_list("places that are too many together", places, 4, 2305843009213693952, "workspace_size is 4 and workspace_count is 2305843009213693952, and no memory has room for that");
  int job_count = 0;
  struct parallel_request request = {.job = count_job, .context = &job_count, .item_count = 5, .worker_limit = 1, .create_workspace = make_nothing, .destroy_workspace = free_nothing};
  request.workspaces = places;
  request.workspace_size = sizeof(places[0]);
  request.workspace_count = 2;
  failure_count += check_refusal("a list and the functions", &request, &job_count, PARALLEL_BAD_ARGUMENT, "the request has a list in workspaces and the two functions that make them, and only one of the two can be used");
  return failure_count + unit_test_report("the refused lists", "nobody wrote into them", places[0] == 0 && places[1] == 0);
}

/**
 * Refuse a request with a mistake of each kind, and take one after the other away. The report names
 * the first one that is left.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_order_of_mistakes(void) {
  int places[2] = {0};
  int job_count = 0;
  struct parallel_request request = {.context = &job_count, .item_count = SIZE_MAX, .worker_limit = 2000, .create_workspace = make_nothing, .block_size = 3, .workspaces = places};
  size_t failure_count = check_refusal("six mistakes", &request, &job_count, PARALLEL_BAD_ARGUMENT, "job and block_job are both NULL, and a request needs one of them");
  request.job = count_job;
  failure_count += check_refusal("five mistakes", &request, &job_count, PARALLEL_BAD_ARGUMENT, "block_size is 3, and only a block_job has one");
  request.block_size = 0;
  failure_count += check_refusal("four mistakes", &request, &job_count, PARALLEL_BAD_ARGUMENT, "item_count is 18446744073709551615, and 9223372036854775807 is the most: a subtraction may have gone below 0");
  request.item_count = 5;
  failure_count += check_refusal("three mistakes", &request, &job_count, PARALLEL_BAD_ARGUMENT, "worker_limit is 2000, and 1024 is the most");
  request.worker_limit = 1;
  failure_count += check_refusal("two mistakes", &request, &job_count, PARALLEL_BAD_ARGUMENT, "destroy_workspace is NULL, and a request has both functions for the workspaces or none");
  request.create_workspace = NULL;
  return failure_count + check_refusal("one mistake", &request, &job_count, PARALLEL_BAD_ARGUMENT, "workspace_size is 0 and workspace_count is 0, and a list needs at least 1 for both");
}

/**
 * Run without a place for the report: a run that goes well, one that fails, and a wrong one.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_without_report(void) {
  int job_count = 0;
  struct parallel_request request = {.job = count_job, .context = &job_count, .item_count = 5, .worker_limit = 1};
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  enum parallel_status status = parallel_run(&request, NULL);
  const char *log = logger_recorder_take(&recorder);
  size_t failure_count = unit_test_text("a run without a report", log, "");
  failure_count += unit_test_report("a run without a report", "each item is done", status == PARALLEL_OK && job_count == 5);
  request.job = fail_job;
  status = parallel_run(&request, NULL);
  failure_count += unit_test_report("a run without a report", "it says that a job failed", status == PARALLEL_JOB_FAILED);
  request.worker_limit = PARALLEL_MOST_WORKERS + 1;
  status = parallel_run(&request, NULL);
  log = logger_recorder_take(&recorder);
  failure_count += unit_test_text("a wrong request without a report", log, "");
  failure_count += unit_test_report("a wrong request without a report", "it is refused", status == PARALLEL_BAD_ARGUMENT);
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  return failure_count + unit_test_report("the runs without a report", "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
}

/**
 * Run without memory, and then without a lock.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_missing_means(void) {
  int job_count = 0;
  const struct parallel_request request = {.job = count_job, .context = &job_count, .item_count = 5, .worker_limit = 1};
  struct allocator_counter *counter = allocator_counter_of_program();
  if (counter == NULL) {
    return unit_test_report("the counter of the program", "it is there", false);
  }
  allocator_counter_fail_from(counter, 1);
  size_t failure_count = check_refusal("no memory", &request, &job_count, PARALLEL_NO_MEMORY, "there is no memory for the list of workers, and their number is 1");
  allocator_counter_fail_none(counter);
  refuse_next_lock();
  failure_count += check_refusal("no lock", &request, &job_count, PARALLEL_NO_LOCK, "the system gives no lock for the items");
  struct parallel_report report = {.worker_count = 0};
  enum parallel_status status = parallel_run(&request, &report);
  failure_count += unit_test_report("a right run after the refused ones", "it does its items", status == PARALLEL_OK && job_count == 5 && report.worker_count == 1);
  int lock_count = count_open_locks();
  return failure_count + unit_test_report("all runs until now", "each has given its lock back", lock_count == 0);
}

/** {@inheritdoc} */
size_t run_refusal_unit_tests(void) {
  size_t failure_count = test_wrong_requests();
  failure_count += test_wrong_blocks();
  failure_count += test_wrong_lists();
  failure_count += test_order_of_mistakes();
  failure_count += test_without_report();
  return failure_count + test_missing_means();
}
