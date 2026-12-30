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
 * @file count.c
 * @brief Print how many processors this program may use.
 */

#include <stdio.h>
#include <stdlib.h>
#include "../../../include/parallel.h"

/**
 * Print the number.
 *
 * @return int
 *   EXIT_SUCCESS when it was printed; otherwise EXIT_FAILURE.
 */
int main(void) {
  size_t count = parallel_count_processors();
  int length = printf("%zu\n", count);
  return (length > 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
