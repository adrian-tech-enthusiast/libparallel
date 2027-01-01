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
 * @brief The tests of the workers: each one has a workspace and a thread of its own.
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
 * The workspace of a worker, which knows who uses it.
 */
struct watched_workspace {

  /**
   * True while a job has it.
   *
   * @var atomic_bool is_taken.
   */
  atomic_bool is_taken;

  /**
   * True when a job had it before.
   *
   * @var bool has_thread.
   */
  bool has_thread;

  /**
   * The thread of its first job.
   *
   * @var thrd_t thread.
   */
  thrd_t thread;
};

/**
 * What the jobs of a run know about each other.
 */
struct worker_watch {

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
   * How many of the workspaces are given out.
   *
   * @var size_t workspace_count.
   */
  size_t workspace_count;

  /**
   * The workspaces.
   *
   * @var struct watched_workspace workspaces[MOST_WORKERS].
   */
  struct watched_workspace workspaces[MOST_WORKERS];

  /**
   * How often a job got a workspace that another one had.
   *
   * @var atomic_int clash_count.
   */
  atomic_int clash_count;

  /**
   * How often a job got a workspace that had its first job on another thread.
   *
   * @var atomic_int stranger_count.
   */
  atomic_int stranger_count;

  /**
   * The thread that called parallel_run().
   *
   * @var thrd_t caller.
   */
  thrd_t caller;

  /**
   * How many jobs ran on this thread.
   *
   * @var atomic_int caller_count.
   */
  atomic_int caller_count;
};

/**
 * Give out the next workspace.
 *
 * @param void *context
 *   The struct worker_watch.
 *
 * @return void*
 *   The workspace, or NULL when all are given out.
 */
static void* give_watched_workspace(void *context) {
  struct worker_watch *watch = context;
  if (watch->workspace_count == MOST_WORKERS) {
    return NULL;
  }
  watch->workspace_count++;
  return &watch->workspaces[watch->workspace_count - 1];
}

/**
 * Leave a workspace as it is: the test has it.
 *
 * @param void *context
 *   Not used.
 * @param void *workspace
 *   Not used.
 */
static void keep_workspace(void *context, void *workspace) {
  (void)context;
  (void)workspace;
}

/**
 * Take a workspace, and look whether it was free.
 *
 * @param void *context
 *   The struct worker_watch.
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   The struct watched_workspace.
 *
 * @return int
 *   0; 1 when the other workers never began.
 */
static int watch_workspace(void *context, size_t item, void *workspace) {
  struct worker_watch *watch = context;
  struct watched_workspace *own = workspace;
  (void)item;
  bool was_taken = atomic_exchange(&own->is_taken, true);
  atomic_fetch_add(&watch->clash_count, was_taken ? 1 : 0);
  thrd_t thread = thrd_current();
  if (!own->has_thread) {
    own->thread = thread;
    own->has_thread = true;
  }
  bool is_same = (thrd_equal(thread, own->thread) != 0);
  atomic_fetch_add(&watch->stranger_count, is_same ? 0 : 1);
  bool is_caller = (thrd_equal(thread, watch->caller) != 0);
  atomic_fetch_add(&watch->caller_count, is_caller ? 1 : 0);
  atomic_fetch_add(&watch->begun_count, 1);
  bool have_all_begun = unit_test_has_reached(&watch->begun_count, watch->worker_count);
  atomic_store(&own->is_taken, false);
  return have_all_begun ? 0 : 1;
}

/**
 * Let all workers have a job at the same time, and look at their workspaces and threads.
 *
 * @param size_t worker_limit
 *   How many workers there are.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_workers(size_t worker_limit) {
  struct worker_watch watch = {.worker_count = worker_limit, .caller = thrd_current()};
  struct parallel_request request = {.job = watch_workspace, .context = &watch, .item_count = 20 * worker_limit, .worker_limit = worker_limit};
  request.create_workspace = give_watched_workspace;
  request.destroy_workspace = keep_workspace;
  enum parallel_status status = parallel_run(&request, NULL);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "%zu workers at once", worker_limit);
  int clash_count = atomic_load(&watch.clash_count);
  int stranger_count = atomic_load(&watch.stranger_count);
  int caller_count = atomic_load(&watch.caller_count);
  size_t failure_count = unit_test_report(subject, "each has a workspace of its own", status == PARALLEL_OK && clash_count == 0 && watch.workspace_count == worker_limit);
  return failure_count + unit_test_report(subject, "the calling thread works too, and each workspace stays with one thread", stranger_count == 0 && caller_count > 0);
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
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   0.
 */
static int count_inner_item(void *context, size_t item, void *workspace) {
  int *done_counts = context;
  (void)workspace;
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
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   0 when the inner run is complete and had all its workers, otherwise 1.
 */
static int start_inner_run(void *context, size_t item, void *workspace) {
  struct inner_runs *runs = context;
  (void)workspace;
  atomic_fetch_add(&runs->begun_count, 1);
  bool have_all_begun = unit_test_has_reached(&runs->begun_count, INNER_RUN_COUNT);
  if (!have_all_begun) {
    return 1;
  }
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = count_inner_item, .context = runs->done_counts[item], .item_count = INNER_ITEM_COUNT, .worker_limit = 3};
  enum parallel_status status = parallel_run(&request, &report);
  return (status == PARALLEL_OK && report.worker_count == 3) ? 0 : 1;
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
  size_t failure_count = unit_test_report("three runs inside of a run", "they run at the same time, each with three workers", status == PARALLEL_OK);
  return failure_count + unit_test_report("three runs inside of a run", "each item of each one is done once", right_count == INNER_RUN_COUNT * INNER_ITEM_COUNT);
}

/** {@inheritdoc} */
size_t run_worker_unit_tests(void) {
  size_t failure_count = 0;
  for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
    failure_count += check_workers(worker_limit);
  }
  return failure_count + test_inner_runs();
}
