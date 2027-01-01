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
 * @file parallel_status_codes.c
 * @brief The sentences for the ways in which a run can end.
 */

#include "../include/parallel_status_codes.h"

/** {@inheritdoc} */
const char* parallel_status_text(enum parallel_status status) {
  switch (status) {
    case PARALLEL_OK:
      return "Each item is done.";
    case PARALLEL_JOB_FAILED:
      return "A job failed, and no further item was started.";
    case PARALLEL_BAD_ARGUMENT:
      return "The request is wrong: a function is missing, or its limit of workers is 0 or too large.";
    case PARALLEL_NO_MEMORY:
      return "There is no memory for the workers, so no job was started.";
    case PARALLEL_NO_WORKSPACE:
      return "There is no workspace for one of the workers, so no job was started.";
    case PARALLEL_NO_LOCK:
      return "The system gives no lock for the items, so no job was started.";
    default:
      return "This number is no status of libparallel.";
  }
}
