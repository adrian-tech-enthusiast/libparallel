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
 * @file item_unit_tests.c
 * @brief The tests of the items: each one is done once, by any number of workers.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <test.h>
#include "../include/parallel.h"
#include "item_unit_tests.h"

/**
 * The most items of a run here.
 */
#define MOST_ITEMS 1000

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * Count that an item is done. Each item has its own count, so no lock is needed.
 *
 * @param size_t item
 *   The item.
 * @param void *workspace
 *   Not used.
 * @param void *context
 *   The counts, an array of int.
 *
 * @return int
 *   0.
 */
static int count_item(size_t item, void *workspace, void *context) {
  int *counts = context;
  (void)workspace;
  counts[item]++;
  return 0;
}

/**
 * Tell whether each item was done once, and nothing behind the last one.
 *
 * @param const int *counts
 *   The counts, with one more than there are items.
 * @param size_t item_count
 *   How many items there are.
 *
 * @return bool
 *   true when it is so, otherwise false.
 */
static bool is_each_done_once(const int *counts, size_t item_count) {
  for (size_t i = 0; i < item_count; i++) {
    if (counts[i] != 1) {
      return false;
    }
  }
  return counts[item_count] == 0;
}

/**
 * Let some workers do some items, and look at the items and at the report.
 *
 * @param size_t item_count
 *   How many items there are.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return size_t
 *   0 when all is right, otherwise 1.
 */
static size_t check_run(size_t item_count, size_t worker_limit) {
  int counts[MOST_ITEMS + 1];
  memset(counts, 0, sizeof(counts));
  struct parallel_report report = {.worker_count = 99, .failed_item = 99, .failed_status = 99, .error_text = "old"};
  const struct parallel_request request = {.job = count_item, .context = counts, .item_count = item_count, .worker_limit = worker_limit};
  enum parallel_status status = parallel_run(&request, &report);
  size_t expected_workers = (item_count < worker_limit) ? item_count : worker_limit;
  bool has_failure = report.failed_item != SIZE_MAX || report.failed_status != 0 || report.error_text[0] != '\0';
  bool is_right_report = report.worker_count == expected_workers && !has_failure;
  bool is_done = is_each_done_once(counts, item_count);
  char name[NAME_SIZE];
  (void)snprintf(name, sizeof(name), "%zu items are done once each by %zu workers", item_count, expected_workers);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "a limit of %zu", worker_limit);
  return unit_test_report(subject, name, status == PARALLEL_OK && is_right_report && is_done);
}

/** {@inheritdoc} */
size_t run_item_unit_tests(void) {
  static const size_t item_counts[] = {0, 1, 2, 31, MOST_ITEMS};
  size_t failure_count = 0;
  for (size_t i = 0; i < sizeof(item_counts) / sizeof(item_counts[0]); i++) {
    for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
      failure_count += check_run(item_counts[i], worker_limit);
    }
  }
  return failure_count + check_run(3, PARALLEL_MOST_WORKERS);
}
