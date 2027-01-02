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

#include <stdbool.h>
#include <stdint.h>
#include <threads.h>
#include <logger.h>
#include <logger_rule_exceptions.h>
#include <num.h>
#include "../include/parallel.h"
#include "items.h"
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
    return request->block_job(request->context, block->first_item, block->item_count, worker->workspace);
  }
  return request->job(request->context, block->first_item, worker->workspace);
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
 * Look for a function that is missing, for a number without its function, and for a number of items
 * that went below 0.
 *
 * @param const struct parallel_request *request
 *   The request. It may be NULL.
 *
 * @return const char*
 *   What is wrong, a whole sentence. NULL when all of it fits together.
 */
static const char* find_mistake(const struct parallel_request *request) {
  if (request == NULL || (request->job == NULL && request->block_job == NULL)) {
    return "parallel_run() needs a request with a job.";
  }
  if (request->job != NULL && request->block_job != NULL) {
    return "parallel_run() needs a job for one item or one for a block, and not both.";
  }
  if (request->block_job != NULL && request->block_size == 0) {
    return "parallel_run() needs a block size of at least 1 for a block job.";
  }
  if (request->job != NULL && request->block_size != 0) {
    return "parallel_run() takes a block size only with a block job.";
  }
  if (request->item_count > PTRDIFF_MAX) {
    return "parallel_run() needs at most PTRDIFF_MAX items: a larger number comes from a subtraction that went below 0.";
  }
  return NULL;
}

/**
 * Look for a mistake in what the request says about its workspaces. A size or a count without a
 * list is one: the list got no memory, and each job would have no workspace.
 *
 * @param const struct parallel_request *request
 *   The request.
 *
 * @return const char*
 *   What is wrong, a whole sentence. NULL when all of it fits together.
 */
static const char* find_workspace_mistake(const struct parallel_request *request) {
  if ((request->create_workspace == NULL) != (request->destroy_workspace == NULL)) {
    return "parallel_run() needs both functions for the workspaces, or none.";
  }
  if (request->workspaces == NULL) {
    bool is_list_missing = request->workspace_size != 0 || request->workspace_count != 0;
    return is_list_missing ? "parallel_run() takes a size and a count of workspaces only with their list: it is NULL, and most often because there was no memory for it." : NULL;
  }
  if (request->create_workspace != NULL) {
    return "parallel_run() needs a list of workspaces or the functions that make them, and not both.";
  }
  if (request->workspace_size == 0 || request->workspace_count == 0) {
    return "parallel_run() needs the size and the count of its list of workspaces, each at least 1.";
  }
  if (request->workspace_count > (size_t)PTRDIFF_MAX / request->workspace_size) {
    return "parallel_run() needs a list of workspaces that fits into the memory.";
  }
  return NULL;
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
  const char *mistake = find_mistake(request);
  if (mistake == NULL) {
    mistake = find_workspace_mistake(request);
  }
  if (mistake != NULL) {
    return refuse(PARALLEL_BAD_ARGUMENT, mistake);
  }
  if (request->worker_limit > PARALLEL_MOST_WORKERS) {
    logger_log_text(LOGGER_ERROR, "parallel", "parallel_run() needs a limit of at most %d workers.", PARALLEL_MOST_WORKERS);
    return PARALLEL_BAD_ARGUMENT;
  }
  return PARALLEL_OK;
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
  size_t block_size = (request->block_job != NULL) ? request->block_size : 1;
  size_t most_workers = count_most_workers(request, block_size);
  struct parallel_items items;
  enum parallel_status status = parallel_internal_items_start(&items, request->item_count, block_size);
  if (status != PARALLEL_OK) {
    return refuse(status, "parallel_run() got no lock from the system.");
  }
  struct parallel_worker *workers = NULL;
  status = parallel_internal_workers_create(request, &items, most_workers, &workers);
  if (status != PARALLEL_OK) {
    parallel_internal_items_end(&items);
    return status;
  }
  size_t worker_count = run_workers(workers, most_workers);
  *report_out = (struct parallel_report){.worker_count = worker_count, .failed_item = items.failed_item, .failed_status = items.failed_status};
  parallel_internal_workers_destroy(workers, most_workers);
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
