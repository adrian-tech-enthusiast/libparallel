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
 * @file list_unit_tests.c
 * @brief The tests of a list of workspaces that the program keeps: who gets which place, and what
 * stays there.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <logger_recorder.h>
#include <test.h>
#include <test_threads.h>
#include "../include/parallel.h"
#include "list_unit_tests.h"
#include "system_wrapper.h"

/**
 * The places of the longest list, which is also the highest limit of a run here.
 */
#define PLACE_COUNT 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * The items of a run, and their sum.
 */
#define ITEM_COUNT 1000
#define ITEM_SUM 499500

/**
 * A place of the list: what one worker adds up, without a lock.
 */
struct list_place {

  /**
   * True while a job has it.
   *
   * @var atomic_bool is_taken.
   */
  atomic_bool is_taken;

  /**
   * How many jobs had it.
   *
   * @var size_t job_count.
   */
  size_t job_count;

  /**
   * The sum of their items.
   *
   * @var size_t sum.
   */
  size_t sum;
};

/**
 * The list, and what its jobs know about each other.
 */
struct list_watch {

  /**
   * The list. A test can give a run only the first places of it.
   *
   * @var struct list_place places[PLACE_COUNT].
   */
  struct list_place places[PLACE_COUNT];

  /**
   * How many workers there have to be. Each of the first items waits until as many have begun, so
   * that each worker has a job.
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
   * How many jobs got a workspace that another one had, or one that is no place of the list.
   *
   * @var atomic_int mistake_count.
   */
  atomic_int mistake_count;
};

/**
 * Look whether a workspace is a place of the list.
 *
 * @param const struct list_watch *watch
 *   The list.
 * @param const struct list_place *place
 *   The workspace. It may be NULL.
 *
 * @return bool
 *   True when it is one.
 */
static bool is_place_of_list(const struct list_watch *watch, const struct list_place *place) {
  for (size_t i = 0; i < PLACE_COUNT; i++) {
    if (place == &watch->places[i]) {
      return true;
    }
  }
  return false;
}

/**
 * Add an item to the place of its worker.
 *
 * @param void *context
 *   The struct list_watch.
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   The struct list_place.
 *
 * @return int
 *   0; 1 when the workspace is no place of the list, or when the other workers never began.
 */
static int add_to_place(void *context, size_t item, void *workspace) {
  struct list_watch *watch = context;
  struct list_place *own = workspace;
  bool is_place = is_place_of_list(watch, own);
  if (!is_place) {
    atomic_fetch_add(&watch->mistake_count, 1);
    return 1;
  }
  bool was_taken = atomic_exchange(&own->is_taken, true);
  atomic_fetch_add(&watch->mistake_count, was_taken ? 1 : 0);
  own->job_count++;
  own->sum += item;
  atomic_fetch_add(&watch->begun_count, 1);
  bool have_all_begun = unit_test_has_reached(&watch->begun_count, watch->worker_count);
  atomic_store(&own->is_taken, false);
  return have_all_begun ? 0 : 1;
}

/**
 * Make a request with the first places of a list.
 *
 * @param struct list_watch *watch
 *   The list.
 * @param size_t place_count
 *   How many places the run gets.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return struct parallel_request
 *   The request.
 */
static struct parallel_request list_request(struct list_watch *watch, size_t place_count, size_t worker_limit) {
  struct parallel_request request = {.job = add_to_place, .context = watch, .item_count = ITEM_COUNT, .worker_limit = worker_limit};
  request.workspaces = watch->places;
  request.workspace_size = sizeof(watch->places[0]);
  request.workspace_count = place_count;
  return request;
}

/**
 * Check what the runs until now have left in the list.
 *
 * @param const char *subject
 *   What is particular about the runs.
 * @param const struct list_watch *watch
 *   The list.
 * @param size_t run_count
 *   How many runs had it.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_places(const char *subject, const struct list_watch *watch, size_t run_count) {
  size_t sum = 0;
  size_t right_count = 0;
  for (size_t i = 0; i < PLACE_COUNT; i++) {
    bool is_used = (watch->places[i].job_count > 0);
    bool has_worker = (i < watch->worker_count && run_count > 0);
    right_count += (is_used == has_worker) ? 1 : 0;
    sum += watch->places[i].sum;
  }
  int mistake_count = atomic_load(&watch->mistake_count);
  size_t failure_count = unit_test_report(subject, "each worker has a place of its own, from the first one on", right_count == PLACE_COUNT && mistake_count == 0);
  return failure_count + unit_test_size(subject, sum, run_count * ITEM_SUM);
}

/**
 * Run with a list.
 *
 * @param const char *subject
 *   What is particular about it.
 * @param size_t place_count
 *   How many places the list has.
 * @param size_t worker_limit
 *   How many workers there may be.
 * @param size_t expected_count
 *   How many there have to be.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_list(const char *subject, size_t place_count, size_t worker_limit, size_t expected_count) {
  struct list_watch watch = {.worker_count = expected_count};
  const struct parallel_request request = list_request(&watch, place_count, worker_limit);
  struct parallel_report report = {.worker_count = 0};
  enum parallel_status status = parallel_run(&request, &report);
  size_t failure_count = unit_test_report(subject, "the run is complete, with the right number of workers", status == PARALLEL_OK && report.worker_count == expected_count);
  return failure_count + check_places(subject, &watch, 1);
}

/**
 * Run with a list of 32 places, and with each number of workers that fits to it.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_each_limit(void) {
  size_t failure_count = 0;
  for (size_t worker_limit = 1; worker_limit <= PLACE_COUNT; worker_limit++) {
    char subject[NAME_SIZE];
    (void)snprintf(subject, sizeof(subject), "a list of %d places for %zu workers", PLACE_COUNT, worker_limit);
    failure_count += check_list(subject, PLACE_COUNT, worker_limit, worker_limit);
  }
  return failure_count;
}

/**
 * Run with lists that are shorter than the limit, and look that the log has nothing to say.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_short_lists(void) {
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  size_t failure_count = check_list("one place for 8 workers", 1, 8, 1);
  failure_count += check_list("3 places for 8 workers", 3, 8, 3);
  const char *log = logger_recorder_take(&recorder);
  failure_count += unit_test_text("a list that is shorter than the limit", log, "");
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  return failure_count + unit_test_report("a list that is shorter than the limit", "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
}

/**
 * Give the same list to several runs: one without items, two that are right, and one for which the
 * system has fewer threads.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_several_runs(void) {
  struct list_watch watch = {.worker_count = 4};
  struct parallel_request request = list_request(&watch, PLACE_COUNT, 4);
  request.item_count = 0;
  enum parallel_status status = parallel_run(&request, NULL);
  size_t failure_count = unit_test_report("a list for no items", "the run is complete", status == PARALLEL_OK);
  failure_count += check_places("a list for no items", &watch, 0);
  request.item_count = ITEM_COUNT;
  status = parallel_run(&request, NULL);
  failure_count += unit_test_report("a list for the first of three runs", "the run is complete", status == PARALLEL_OK);
  failure_count += check_places("a list for the first of three runs", &watch, 1);
  atomic_store(&watch.begun_count, 0);
  status = parallel_run(&request, NULL);
  failure_count += unit_test_report("a list for the second of three runs", "the run is complete", status == PARALLEL_OK);
  failure_count += check_places("a list for the second of three runs", &watch, 2);
  request.worker_limit = 8;
  limit_threads(3);
  status = parallel_run(&request, NULL);
  lift_thread_limit();
  failure_count += unit_test_report("a list for more workers than threads", "the run is complete", status == PARALLEL_OK);
  return failure_count + check_places("a list for more workers than threads", &watch, 3);
}

/**
 * Leave a mark in the workspace.
 *
 * @param void *context
 *   Not used.
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   The place, a char.
 *
 * @return int
 *   0.
 */
static int mark_place(void *context, size_t item, void *workspace) {
  (void)context;
  (void)item;
  char *place = workspace;
  *place = 'a';
  return 0;
}

/**
 * Run with a list that says it has as many bytes as a program can have at most. One worker needs
 * only its first place, so the test has no other one.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_longest_list(void) {
  char first_place = '-';
  const struct parallel_request request = {.job = mark_place, .item_count = 1, .worker_limit = 1, .workspaces = &first_place, .workspace_size = sizeof(first_place), .workspace_count = PTRDIFF_MAX};
  struct parallel_report report = {.worker_count = 0};
  enum parallel_status status = parallel_run(&request, &report);
  size_t failure_count = unit_test_report("a list of PTRDIFF_MAX bytes", "the run is complete, with one worker", status == PARALLEL_OK && report.worker_count == 1);
  return failure_count + unit_test_report("a list of PTRDIFF_MAX bytes", "the worker gets the first place", first_place == 'a');
}

/** {@inheritdoc} */
size_t run_list_unit_tests(void) {
  size_t failure_count = test_each_limit();
  failure_count += test_short_lists();
  failure_count += test_longest_list();
  return failure_count + test_several_runs();
}
