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
 * @file parallel_status_codes.h
 * @brief How a run can end, and a sentence for each way.
 */

#ifndef PARALLEL_STATUS_CODES_H
#define PARALLEL_STATUS_CODES_H

/**
 * How a run ended.
 *
 * After PARALLEL_OK and PARALLEL_JOB_FAILED, the workers have had jobs. Every other status is a
 * refusal: no job was started.
 */
enum parallel_status {

  /**
   * Each item is done.
   */
  PARALLEL_OK = 0,

  /**
   * A job failed. The jobs that were running have come to their end, and the report names the
   * lowest item that failed.
   */
  PARALLEL_JOB_FAILED = 1,

  /**
   * The request is wrong: it is NULL, it has no job or both, its block size doesn't fit to its
   * job, it has only one of the two functions for the workspaces, its list of workspaces comes with
   * these functions or without its size and its count, its items are more than PTRDIFF_MAX, or its
   * limit is more than PARALLEL_MOST_WORKERS. The report says which one it is.
   */
  PARALLEL_BAD_ARGUMENT = 2,

  /**
   * There is no memory for the list of workers.
   */
  PARALLEL_NO_MEMORY = 3,

  /**
   * The function of the request gave no workspace for one of the workers.
   */
  PARALLEL_NO_WORKSPACE = 4,

  /**
   * The system gives no lock for the items.
   */
  PARALLEL_NO_LOCK = 5,
};

/**
 * Give the sentence for a status, for a message of the program.
 *
 * It says the kind of the end. The error_text of the report says more: which field of the request
 * is wrong, or which item failed.
 *
 * @param enum parallel_status status
 *   The status.
 *
 * @return const char*
 *   The sentence, in English and with its point. It stays as long as the program. A number that
 *   is no status has a sentence too, so the answer is never NULL.
 */
const char* parallel_status_text(enum parallel_status status);

#endif // PARALLEL_STATUS_CODES_H
