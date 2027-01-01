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
 * @file main.c
 * @brief The test program: it runs every group of tests.
 */

#include <stdlib.h>
#include <allocator_counter.h>
#include <test.h>
#include "block_unit_tests.h"
#include "done_unit_tests.h"
#include "failure_unit_tests.h"
#include "handout_unit_tests.h"
#include "item_unit_tests.h"
#include "processor_unit_tests.h"
#include "refusal_unit_tests.h"
#include "status_unit_tests.h"
#include "thread_unit_tests.h"
#include "worker_unit_tests.h"
#include "workspace_unit_tests.h"

/**
 * Run every group of tests.
 *
 * @return int
 *   EXIT_SUCCESS when all of them passed; otherwise EXIT_FAILURE.
 */
int main(void) {
  static const struct unit_test_group groups[] = {
    {"the hand-out of the items", run_handout_unit_tests, NULL},
    {"the items", run_item_unit_tests, NULL},
    {"the first failure", run_failure_unit_tests, NULL},
    {"the workers", run_worker_unit_tests, NULL},
    {"the workspaces", run_workspace_unit_tests, NULL},
    {"the items that are done", run_done_unit_tests, NULL},
    {"the blocks of items", run_block_unit_tests, NULL},
    {"fewer threads", run_thread_unit_tests, NULL},
    {"a refused run", run_refusal_unit_tests, NULL},
    {"the sentences of the statuses", run_status_unit_tests, NULL},
    {"the number of processors", run_processor_unit_tests, NULL},
  };
  struct allocator_counter *counter = allocator_counter_of_program();
  int install_status = allocator_counter_install(counter);
  if (install_status != 0) {
    return EXIT_FAILURE;
  }
  return unit_test_run_counted_groups(groups, sizeof(groups) / sizeof(groups[0]), allocator_counter_blocks_of_context, counter);
}
