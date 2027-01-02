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
 * @file request.c
 * @brief Look whether a request is right, and say what is wrong with it.
 *
 * Each sentence names the field as the program has written it, and its number. So who reads it can
 * go to this line of the request at once.
 */

#include <stddef.h>
#include <stdint.h>
#include <allocator_size.h>
#include <str_rule_exceptions.h>
#include "request.h"

/**
 * Look whether a request has one job.
 *
 * @param const struct parallel_request *request
 *   The request. It may be NULL.
 * @param char error_text_out[PARALLEL_ERROR_TEXT_SIZE]
 *   Receives the sentence about a mistake.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_BAD_ARGUMENT.
 */
static enum parallel_status check_job(const struct parallel_request *request, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]) {
  if (request == NULL) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "the request is NULL");
    return PARALLEL_BAD_ARGUMENT;
  }
  if (request->job == NULL && request->block_job == NULL) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "job and block_job are both NULL, and a request needs one of them");
    return PARALLEL_BAD_ARGUMENT;
  }
  if (request->job != NULL && request->block_job != NULL) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "the request has a job and a block_job, and only one of them can run");
    return PARALLEL_BAD_ARGUMENT;
  }
  return PARALLEL_OK;
}

/**
 * Look at the numbers of a request: the size of a block, the items and the workers.
 *
 * @param const struct parallel_request *request
 *   The request, with one job.
 * @param char error_text_out[PARALLEL_ERROR_TEXT_SIZE]
 *   Receives the sentence about a mistake.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_BAD_ARGUMENT.
 */
static enum parallel_status check_numbers(const struct parallel_request *request, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]) {
  if (request->block_job != NULL && request->block_size == 0) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "block_size is 0, and a block_job needs at least 1");
    return PARALLEL_BAD_ARGUMENT;
  }
  if (request->job != NULL && request->block_size != 0) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "block_size is %zu, and only a block_job has one", request->block_size);
    return PARALLEL_BAD_ARGUMENT;
  }
  size_t most_items = PTRDIFF_MAX;
  if (request->item_count > most_items) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "item_count is %zu, and %zu is the most: a subtraction may have gone below 0", request->item_count, most_items);
    return PARALLEL_BAD_ARGUMENT;
  }
  if (request->worker_limit > PARALLEL_MOST_WORKERS) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "worker_limit is %zu, and %d is the most", request->worker_limit, PARALLEL_MOST_WORKERS);
    return PARALLEL_BAD_ARGUMENT;
  }
  return PARALLEL_OK;
}

/**
 * Look at the two functions for the workspaces.
 *
 * @param const struct parallel_request *request
 *   The request.
 * @param char error_text_out[PARALLEL_ERROR_TEXT_SIZE]
 *   Receives the sentence about a mistake.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_BAD_ARGUMENT.
 */
static enum parallel_status check_workspace_functions(const struct parallel_request *request, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]) {
  if ((request->create_workspace == NULL) != (request->destroy_workspace == NULL)) {
    const char *missing_name = (request->create_workspace == NULL) ? "create_workspace" : "destroy_workspace";
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "%s is NULL, and a request has both functions for the workspaces or none", missing_name);
    return PARALLEL_BAD_ARGUMENT;
  }
  if (request->create_workspace != NULL && request->workspaces != NULL) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "the request has a list in workspaces and the two functions that make them, and only one of the two can be used");
    return PARALLEL_BAD_ARGUMENT;
  }
  return PARALLEL_OK;
}

/**
 * Look at the list of workspaces. A size or a count without a list is a mistake: the list got no
 * memory, and each job would have no workspace.
 *
 * @param const struct parallel_request *request
 *   The request.
 * @param char error_text_out[PARALLEL_ERROR_TEXT_SIZE]
 *   Receives the sentence about a mistake.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_BAD_ARGUMENT.
 */
static enum parallel_status check_list(const struct parallel_request *request, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]) {
  size_t size = request->workspace_size;
  size_t count = request->workspace_count;
  if (request->workspaces == NULL && size == 0 && count == 0) {
    return PARALLEL_OK;
  }
  if (request->workspaces == NULL) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "workspaces is NULL, but workspace_size is %zu and workspace_count is %zu: there may have been no memory for the list", size, count);
    return PARALLEL_BAD_ARGUMENT;
  }
  if (size == 0 || count == 0) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "workspace_size is %zu and workspace_count is %zu, and a list needs at least 1 for both", size, count);
    return PARALLEL_BAD_ARGUMENT;
  }
  if (!allocator_is_possible(count, size)) {
    str_format_text(error_text_out, PARALLEL_ERROR_TEXT_SIZE, "workspace_size is %zu and workspace_count is %zu, and no memory has room for that", size, count);
    return PARALLEL_BAD_ARGUMENT;
  }
  return PARALLEL_OK;
}

/** {@inheritdoc} */
enum parallel_status parallel_internal_check_request(const struct parallel_request *request, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]) {
  enum parallel_status status = check_job(request, error_text_out);
  if (status == PARALLEL_OK) {
    status = check_numbers(request, error_text_out);
  }
  if (status == PARALLEL_OK) {
    status = check_workspace_functions(request, error_text_out);
  }
  if (status == PARALLEL_OK) {
    status = check_list(request, error_text_out);
  }
  return status;
}
