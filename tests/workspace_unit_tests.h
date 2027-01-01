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
 * @file workspace_unit_tests.h
 * @brief The tests of the workspaces: when they are made, and when they go back.
 */

#ifndef WORKSPACE_UNIT_TESTS_H
#define WORKSPACE_UNIT_TESTS_H

#include <stddef.h>

/**
 * Run the tests of this file.
 *
 * @return size_t
 *   The number of tests that failed.
 */
size_t run_workspace_unit_tests(void);

#endif // WORKSPACE_UNIT_TESTS_H
