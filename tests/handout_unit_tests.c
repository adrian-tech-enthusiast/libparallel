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
 * @file handout_unit_tests.c
 * @brief The tests of the hand-out: the items in their order, and the lowest failure.
 *
 * They call the functions of items.c one after the other, without a thread. So they can choose
 * which of two items fails first.
 *
 * The lock in parallel_internal_items_fail() is guarded by the job thread-sanitizer: without
 * it, the checks of the other jobs fail only now and then.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <test.h>
#include "../src/items.h"
#include "handout_unit_tests.h"

/**
 * Two failures, in the order in which they are kept.
 */
struct failure_order {

  /**
   * What the test is about.
   *
   * @var const char *subject.
   */
  const char *subject;

  /**
   * The item that fails first.
   *
   * @var size_t first_item.
   */
  size_t first_item;

  /**
   * What its job returns.
   *
   * @var int first_status.
   */
  int first_status;

  /**
   * The item that fails after it. Its job returns 8.
   *
   * @var size_t second_item.
   */
  size_t second_item;

  /**
   * The item that has to stay.
   *
   * @var size_t expected_item.
   */
  size_t expected_item;

  /**
   * The number that has to stay.
   *
   * @var int expected_status.
   */
  int expected_status;
};

/**
 * Take all items, one after the other.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_order(void) {
  struct parallel_items items;
  enum parallel_status start_status = parallel_internal_items_start(&items, 3, 1);
  size_t right_count = 0;
  for (size_t i = 0; i < 3; i++) {
    struct parallel_block block = {.first_item = 9, .item_count = 9};
    bool is_taken = parallel_internal_items_take(&items, &block);
    right_count += (is_taken && block.first_item == i && block.item_count == 1) ? 1 : 0;
  }
  struct parallel_block block = {.first_item = 9, .item_count = 9};
  bool has_fourth = parallel_internal_items_take(&items, &block);
  bool has_failed_item = items.failed_item != SIZE_MAX || items.failed_status != 0;
  parallel_internal_items_end(&items);
  size_t failure_count = unit_test_report("three items", "they come in their order", start_status == PARALLEL_OK && right_count == 3);
  failure_count += unit_test_report("three items", "none of them has failed", !has_failed_item);
  return failure_count + unit_test_report("three items", "there is no fourth one, and its place stays as it was", !has_fourth && block.first_item == 9 && block.item_count == 9);
}

/**
 * Ask for an item after a failure.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_none_after_failure(void) {
  struct parallel_items items;
  enum parallel_status start_status = parallel_internal_items_start(&items, 3, 1);
  struct parallel_block block = {.first_item = 9};
  bool has_first = parallel_internal_items_take(&items, &block);
  parallel_internal_items_fail(&items, block.first_item, 7);
  bool has_second = parallel_internal_items_take(&items, &block);
  parallel_internal_items_end(&items);
  return unit_test_report("an item after a failure", "there is none", start_status == PARALLEL_OK && has_first && !has_second);
}

/**
 * Keep two failures, and look which one stays.
 *
 * @param const struct failure_order *order
 *   The failures.
 *
 * @return size_t
 *   0 when the right one stays, otherwise 1.
 */
static size_t check_failure_order(const struct failure_order *order) {
  struct parallel_items items;
  enum parallel_status start_status = parallel_internal_items_start(&items, 10, 1);
  parallel_internal_items_fail(&items, order->first_item, order->first_status);
  parallel_internal_items_fail(&items, order->second_item, 8);
  bool is_right = items.failed_item == order->expected_item && items.failed_status == order->expected_status;
  parallel_internal_items_end(&items);
  return unit_test_report(order->subject, "the failure of the lower item stays", start_status == PARALLEL_OK && is_right);
}

/** {@inheritdoc} */
size_t run_handout_unit_tests(void) {
  static const struct failure_order orders[] = {
    {"the lower item fails first", 4, 7, 5, 4, 7},
    {"the lower item fails first, with a number below 0", 4, -7, 5, 4, -7},
    {"the lower item fails last", 5, 7, 4, 4, 8},
    {"item 0 fails first", 0, 7, 1, 0, 7},
    {"item 0 fails last", 1, 7, 0, 0, 8},
  };
  size_t failure_count = test_order();
  failure_count += test_none_after_failure();
  for (size_t i = 0; i < sizeof(orders) / sizeof(orders[0]); i++) {
    failure_count += check_failure_order(&orders[i]);
  }
  return failure_count;
}
