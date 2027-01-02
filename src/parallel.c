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

#include <stdint.h>
#include <threads.h>
#include <logger.h>
#include <logger_rule_exceptions.h>
#include <num.h>
#include <str_rule_exceptions.h>
#include "../include/parallel.h"
#include "items.h"
#include "request.h"
#include "workers.h"

/**
 * Do the job of one item, or of a block of them.
 *
 * @param const struct parallel_worker *worker
 *   The worker that does it.
 * @param const struct parallel_block *block
 *   The items.
 *
 * @return int
 *   What the job returned: 0, or any other number for a failure.
 */
static int do_block(const struct parallel_worker *worker, const struct parallel_block *block) {
  const struct parallel_request *request = worker->request;
  if (request->block_job != NULL) {
    return request->block_job(block->first_item, block->item_count, worker->workspace, request->context);
  }
  return request->job(block->first_item, worker->workspace, request->context);
}

/**
 * Do blocks of items until none is left. A failure is kept with the items.
 *
 * @param const struct parallel_worker *worker
 *   The worker that does them.
 */
static void do_all_blocks(const struct parallel_worker *worker) {
  const struct parallel_request *request = worker->request;
  struct parallel_block block = {.item_count = 0};
  while (parallel_internal_items_take(worker->items, &block)) {
    int status = do_block(worker, &block);
    if (status == 0) {
      parallel_internal_items_finish(worker->items, request, block.item_count);
    } else {
      parallel_internal_items_fail(worker->items, block.first_item, status);
    }
  }
}

/**
 * Do the work of one worker: what its thread starts with.
 *
 * @param void *context
 *   The struct parallel_worker.
 *
 * @return int
 *   Always 0. A failure is kept with the items.
 */
static int do_jobs(void *context) {
  const struct parallel_worker *worker = context;
  do_all_blocks(worker);
  return 0;
}

/**
 * Start a thread for each worker but the first, until the system gives no more.
 *
 * @param struct parallel_worker *workers
 *   The workers.
 * @param size_t most_workers
 *   How many there may be, at least 1.
 *
 * @return size_t
 *   How many there are, with the first one.
 */
static size_t start_threads(struct parallel_worker *workers, size_t most_workers) {
  size_t started_count = 1;
  int status = thrd_success;
  while (started_count < most_workers && status == thrd_success) {
    struct parallel_worker *worker = &workers[started_count];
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
  logger_log_text(LOGGER_WARNING, "parallel", "parallel_run() goes on with %zu of %zu workers: the system gives no more threads.", worker_count, most_workers);
}

/**
 * Let the workers do all the items, and wait for them.
 *
 * @param struct parallel_worker *workers
 *   The workers.
 * @param size_t most_workers
 *   How many there may be, at least 1.
 *
 * @return size_t
 *   How many there were.
 */
static size_t run_workers(struct parallel_worker *workers, size_t most_workers) {
  size_t worker_count = start_threads(workers, most_workers);
  if (worker_count < most_workers) {
    warn_of_missing_threads(worker_count, most_workers);
  }
  do_all_blocks(&workers[0]);
  for (size_t i = 1; i < worker_count; i++) {
    (void)thrd_join(workers[i].thread, NULL); // The thread was started, and nobody else waits for it.
  }
  return worker_count;
}

/**
 * Count the workers that there may be: there is no use in more of them than blocks, and each one
 * needs a place in the list of workspaces, if there is one.
 *
 * @param const struct parallel_request *request
 *   The request, with at least 1 item.
 * @param size_t block_size
 *   How many items a worker takes at once, at least 1.
 *
 * @return size_t
 *   The number, at least 1.
 */
static size_t count_most_workers(const struct parallel_request *request, size_t block_size) {
  size_t block_count = num_divide_up(request->item_count, block_size);
  size_t limit = (request->worker_limit == PARALLEL_ALL_PROCESSORS) ? parallel_count_processors() : request->worker_limit;
  size_t most_workers = num_smaller_size(limit, block_count);
  return (request->workspaces == NULL) ? most_workers : num_smaller_size(most_workers, request->workspace_count);
}

/**
 * Write the failure of a job into the report, if there is one.
 *
 * @param const struct parallel_request *request
 *   The request.
 * @param const struct parallel_items *items
 *   The items, which no worker uses any more.
 * @param struct parallel_report *report
 *   The report. After a failure, it gets the item, its number and the sentence.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_JOB_FAILED.
 */
static enum parallel_status report_failure(const struct parallel_request *request, const struct parallel_items *items, struct parallel_report *report) {
  if (items->failed_status == 0) {
    return PARALLEL_OK;
  }
  report->failed_item = items->failed_item;
  report->failed_status = items->failed_status;
  const char *subject = (request->block_job == NULL) ? "item" : "the block from item";
  const char *subject_end = (request->block_job == NULL) ? "" : " on";
  str_format_text(report->error_text, sizeof(report->error_text), "the job of %s %zu%s gave the number %d", subject, report->failed_item, subject_end, report->failed_status);
  return PARALLEL_JOB_FAILED;
}

/**
 * Do a request that is right and has items.
 *
 * @param const struct parallel_request *request
 *   The request.
 * @param struct parallel_report *report
 *   The report of a run without a worker. It gets the numbers of this one, and the sentence when
 *   the run doesn't go well.
 *
 * @return enum parallel_status
 *   How the run ended.
 */
static enum parallel_status run_items(const struct parallel_request *request, struct parallel_report *report) {
  size_t block_size = (request->block_job != NULL) ? request->block_size : 1;
  size_t most_workers = count_most_workers(request, block_size);
  struct parallel_items items;
  enum parallel_status status = parallel_internal_items_start(&items, request->item_count, block_size);
  if (status != PARALLEL_OK) {
    str_format_text(report->error_text, sizeof(report->error_text), "the system gives no lock for the items");
    return status;
  }
  struct parallel_worker *workers = NULL;
  status = parallel_internal_workers_create(request, &items, most_workers, &workers, report->error_text);
  if (status == PARALLEL_OK) {
    report->worker_count = run_workers(workers, most_workers);
    parallel_internal_workers_destroy(workers, most_workers);
    status = report_failure(request, &items, report);
  }
  parallel_internal_items_end(&items);
  return status;
}

/** {@inheritdoc} */
enum parallel_status parallel_run(const struct parallel_request *request, struct parallel_report *report_out) {
  struct parallel_report report = {.failed_item = SIZE_MAX};
  enum parallel_status status = parallel_internal_check_request(request, report.error_text);
  if (status == PARALLEL_OK && request->item_count > 0) {
    status = run_items(request, &report);
  }
  if (report_out != NULL) {
    *report_out = report;
  }
  return status;
}
