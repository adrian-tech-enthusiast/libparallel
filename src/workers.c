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
 * @file workers.c
 * @brief Make the list of the workers, each one with its workspace.
 */

#include <allocator.h>
#include <str_rule_exceptions.h>
#include "workers.h"

/**
 * Find the workspace of a worker in the list of the program.
 *
 * @param const struct parallel_request *request
 *   The request with the list, if there is one.
 * @param size_t worker
 *   The number of the worker, from 0 on, which is smaller than the number of places.
 *
 * @return void*
 *   Its place. NULL when the request has no list.
 */
static void* find_workspace(const struct parallel_request *request, size_t worker) {
  if (request->workspaces == NULL) {
    return NULL;
  }
  unsigned char *first_place = request->workspaces;
  return first_place + (worker * request->workspace_size);
}

/**
 * Make the workspaces, until one is missing.
 *
 * @param const struct parallel_request *request
 *   The request with the function that makes them, if there is one.
 * @param struct parallel_worker *workers
 *   The workers.
 * @param size_t worker_count
 *   How many there are.
 *
 * @return size_t
 *   How many of them are ready: all, when the request makes no workspaces.
 */
static size_t create_workspaces(const struct parallel_request *request, struct parallel_worker *workers, size_t worker_count) {
  if (request->create_workspace == NULL) {
    return worker_count;
  }
  for (size_t i = 0; i < worker_count; i++) {
    workers[i].workspace = request->create_workspace(request->context);
    if (workers[i].workspace == NULL) {
      return i;
    }
  }
  return worker_count;
}

/** {@inheritdoc} */
enum parallel_status parallel_internal_workers_create(const struct parallel_request *request, struct parallel_items *items, size_t worker_count, struct parallel_worker **workers_out, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]) {
  struct parallel_worker *workers = allocator_allocate(worker_count, sizeof(*workers));
  if (workers == NULL) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "there is no memory for the list of workers, and their number is %zu", worker_count);
    return PARALLEL_NO_MEMORY;
  }
  for (size_t i = 0; i < worker_count; i++) {
    workers[i] = (struct parallel_worker){.request = request, .items = items, .workspace = find_workspace(request, i)};
  }
  size_t ready_count = create_workspaces(request, workers, worker_count);
  if (ready_count < worker_count) {
    parallel_internal_workers_destroy(workers, ready_count);
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "create_workspace gave %zu of %zu workspaces, and then NULL", ready_count, worker_count);
    return PARALLEL_NO_WORKSPACE;
  }
  *workers_out = workers;
  return PARALLEL_OK;
}

/** {@inheritdoc} */
void parallel_internal_workers_destroy(struct parallel_worker *workers, size_t workspace_count) {
  const struct parallel_request *request = workers[0].request;
  for (size_t i = workspace_count; i > 0 && request->destroy_workspace != NULL; i--) {
    request->destroy_workspace(request->context, workers[i - 1].workspace);
  }
  allocator_free(workers);
}
