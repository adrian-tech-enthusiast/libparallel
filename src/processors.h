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
 * @file processors.h
 * @brief Count the processors that the program may use.
 */

#ifndef PROCESSORS_H
#define PROCESSORS_H

#include <stddef.h>

/**
 * Read the two files of Linux, and count the processors that both of them name.
 * parallel_count_processors() calls this function once, and keeps the number.
 *
 * @return size_t
 *   The number, from 1 to PARALLEL_MOST_WORKERS. 1 when the system doesn't say it: the log has a
 *   warning then.
 */
size_t parallel_internal_count_processors(void);

#endif // PROCESSORS_H
