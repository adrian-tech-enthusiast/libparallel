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
 * @file parallel.c
 * @brief Run the workers: each one takes an item, does its job, and takes the next one.
 */

#include <stdio.h>
#include <threads.h>
#include <allocator.h>
#include <logger.h>
#include <num.h>
#include "../include/parallel.h"
#include "items.h"

/**
 * The room for a line in the log.
 */
#define LINE_SIZE 120

/**
 * What one worker knows.
 */
struct worker {

  /**
   * The job and its context.
   *
   * @var const struct parallel_request *request.
   */
  const struct parallel_request *request;

  /**
   * Where it takes its items from.
   *
   * @var struct parallel_items *items.
   */
  struct parallel_items *items;

  /**
   * Its number.
   *
   * @var size_t number.
   */
  size_t number;

  /**
   * Its thread. Worker 0 has none: it is the caller's.
   *
   * @var thrd_t thread.
   */
  thrd_t thread;
};

/**
 * Do jobs until no item is left: what each worker runs.
 *
 * @param void *context
 *   The struct worker.
 *
 * @return int
 *   Always 0. A failure is kept with the items.
 */
static int do_jobs(void *context) {
  const struct worker *worker = context;
  const struct parallel_request *request = worker->request;
  size_t item = 0;
  while (parallel_internal_items_take(worker->items, &item)) {
    int status = request->job(request->context, item, worker->number);
    if (status != 0) {
      parallel_internal_items_fail(worker->items, item, status);
    }
  }
  return 0;
}

/**
 * Start a thread for each worker but the first, until the system gives no more.
 *
 * @param struct worker *workers
 *   The workers.
 * @param size_t most_workers
 *   How many there may be, at least 1.
 *
 * @return size_t
 *   How many there are, with the first one.
 */
static size_t start_threads(struct worker *workers, size_t most_workers) {
  size_t started_count = 1;
  int status = thrd_success;
  while (started_count < most_workers && status == thrd_success) {
    struct worker *worker = &workers[started_count];
    status = thrd_create(&worker->thread, do_jobs, worker);
    started_count += (status == thrd_success) ? 1 : 0;
  }
  return started_count;
}

/**
 * Warn that there are fewer threads than there may be. The run goes on, but it can take many
 * times as long.
 *
 * @param size_t worker_count
 *   How many workers there are.
 * @param size_t most_workers
 *   How many there may be.
 */
static void warn_of_missing_threads(size_t worker_count, size_t most_workers) {
  char line[LINE_SIZE];
  int length = snprintf(line, sizeof(line), "parallel_run() goes on with %zu of %zu workers: the system gives no more threads.", worker_count, most_workers);
  logger_log_formatted(LOGGER_WARNING, "parallel", line, length);
}

/**
 * Let the workers do all the items, and wait for them.
 *
 * @param struct worker *workers
 *   The workers.
 * @param size_t most_workers
 *   How many there may be, at least 1.
 *
 * @return size_t
 *   How many there were.
 */
static size_t run_workers(struct worker *workers, size_t most_workers) {
  size_t worker_count = start_threads(workers, most_workers);
  if (worker_count < most_workers) {
    warn_of_missing_threads(worker_count, most_workers);
  }
  (void)do_jobs(&workers[0]); // A failure is kept with the items.
  for (size_t i = 1; i < worker_count; i++) {
    (void)thrd_join(workers[i].thread, NULL); // The thread was started, and nobody else waits for it.
  }
  return worker_count;
}

/**
 * Make the list of the workers.
 *
 * @param const struct parallel_request *request
 *   What they do.
 * @param struct parallel_items *items
 *   Their items.
 * @param size_t most_workers
 *   How many there may be, at least 1.
 *
 * @return struct worker*
 *   The list, which the caller frees with allocator_free(). NULL when there is no memory.
 */
static struct worker* create_workers(const struct parallel_request *request, struct parallel_items *items, size_t most_workers) {
  struct worker *workers = allocator_allocate(most_workers, sizeof(struct worker));
  if (workers == NULL) {
    return NULL;
  }
  for (size_t i = 0; i < most_workers; i++) {
    workers[i] = (struct worker){.request = request, .items = items, .number = i};
  }
  return workers;
}

/**
 * Refuse a run, and say why.
 *
 * @param enum parallel_status status
 *   The status of the refusal.
 * @param const char *reason
 *   The reason, a whole sentence.
 *
 * @return enum parallel_status
 *   The same status.
 */
static enum parallel_status refuse(enum parallel_status status, const char *reason) {
  logger_log(LOGGER_ERROR, "parallel", reason);
  return status;
}

/**
 * Look whether a request is right, before anything else is done.
 *
 * @param const struct parallel_request *request
 *   The request. It may be NULL.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_BAD_ARGUMENT with a line in the log.
 */
static enum parallel_status check_request(const struct parallel_request *request) {
  if (request == NULL || request->job == NULL) {
    return refuse(PARALLEL_BAD_ARGUMENT, "parallel_run() needs a request with a job.");
  }
  if (request->worker_limit == 0 || request->worker_limit > PARALLEL_MOST_WORKERS) {
    char line[LINE_SIZE];
    int length = snprintf(line, sizeof(line), "parallel_run() needs a limit of 1 to %d workers.", PARALLEL_MOST_WORKERS);
    logger_log_formatted(LOGGER_ERROR, "parallel", line, length);
    return PARALLEL_BAD_ARGUMENT;
  }
  return PARALLEL_OK;
}

/**
 * Do a request that is right and has items.
 *
 * @param const struct parallel_request *request
 *   The request.
 * @param struct parallel_report *report_out
 *   Receives the report, unless the run is refused.
 *
 * @return enum parallel_status
 *   How the run ended.
 */
static enum parallel_status run_items(const struct parallel_request *request, struct parallel_report *report_out) {
  size_t most_workers = num_smaller_size(request->worker_limit, request->item_count);
  struct parallel_items items;
  enum parallel_status items_status = parallel_internal_items_start(&items, request->item_count);
  if (items_status != PARALLEL_OK) {
    return refuse(items_status, "parallel_run() got no lock from the system.");
  }
  struct worker *workers = create_workers(request, &items, most_workers);
  if (workers == NULL) {
    parallel_internal_items_end(&items);
    return refuse(PARALLEL_NO_MEMORY, "parallel_run() has no memory for its workers.");
  }
  size_t worker_count = run_workers(workers, most_workers);
  *report_out = (struct parallel_report){.worker_count = worker_count, .failed_item = items.failed_item, .failed_status = items.failed_status};
  allocator_free(workers);
  parallel_internal_items_end(&items);
  return (report_out->failed_status == 0) ? PARALLEL_OK : PARALLEL_JOB_FAILED;
}

/** {@inheritdoc} */
enum parallel_status parallel_run(const struct parallel_request *request, struct parallel_report *report_out) {
  struct parallel_report report = {.worker_count = 0};
  enum parallel_status status = check_request(request);
  if (status == PARALLEL_OK && request->item_count > 0) {
    status = run_items(request, &report);
  }
  if (report_out != NULL) {
    *report_out = report;
  }
  return status;
}
