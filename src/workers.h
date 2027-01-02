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
 * @file workers.h
 * @brief Make the list of the workers, each one with its workspace.
 */

#ifndef WORKERS_H
#define WORKERS_H

#include <stddef.h>
#include <threads.h>
#include "../include/parallel.h"
#include "items.h"

/**
 * What one worker knows.
 */
struct parallel_worker {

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
   * Its workspace. NULL when the request has none.
   *
   * @var void *workspace.
   */
  void *workspace;

  /**
   * Its thread. The first worker has none: it is the caller's.
   *
   * @var thrd_t thread.
   */
  thrd_t thread;
};

/**
 * Make the list of the workers, and then their workspaces, unless the request has a list of them.
 *
 * @param const struct parallel_request *request
 *   What they do.
 * @param struct parallel_items *items
 *   Their items.
 * @param size_t worker_count
 *   How many workers there are, at least 1.
 * @param struct parallel_worker **workers_out
 *   Receives the list, when it is there. parallel_internal_workers_destroy() frees it.
 * @param char error_text_out[PARALLEL_ERROR_TEXT_SIZE]
 *   Receives the sentence that says what is missing. It stays as it is when all is there.
 *
 * @return enum parallel_status
 *   PARALLEL_OK. PARALLEL_NO_MEMORY or PARALLEL_NO_WORKSPACE when something is missing: then there
 *   is nothing to free.
 */
enum parallel_status parallel_internal_workers_create(const struct parallel_request *request, struct parallel_items *items, size_t worker_count, struct parallel_worker **workers_out, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]);

/**
 * Give the workspaces back, the last one first, and free the list of the workers. Those that
 * belong to the program stay as they are.
 *
 * @param struct parallel_worker *workers
 *   The list.
 * @param size_t workspace_count
 *   How many of its workers have their workspace, from the first one on.
 */
void parallel_internal_workers_destroy(struct parallel_worker *workers, size_t workspace_count);

#endif // WORKERS_H
