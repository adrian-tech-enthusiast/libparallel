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
 * @file request.h
 * @brief Look whether a request is right, and say what is wrong with it.
 */

#ifndef REQUEST_H
#define REQUEST_H

#include "../include/parallel.h"

/**
 * Look whether a request is right, before anything else is done.
 *
 * @param const struct parallel_request *request
 *   The request. It may be NULL.
 * @param char error_text_out[PARALLEL_ERROR_TEXT_SIZE]
 *   Receives the sentence that says what is wrong. Of several mistakes, it is the first one in the
 *   order of the checks. It stays as it is when the request is right.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_BAD_ARGUMENT.
 */
enum parallel_status parallel_internal_check_request(const struct parallel_request *request, char error_text_out[PARALLEL_ERROR_TEXT_SIZE]);

#endif // REQUEST_H
