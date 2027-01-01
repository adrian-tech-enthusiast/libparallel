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
 * @file items.h
 * @brief Hand out the items of a run in their order, until all are taken or one has failed.
 */

#ifndef ITEMS_H
#define ITEMS_H

#include <stdbool.h>
#include <stddef.h>
#include <threads.h>
#include "../include/parallel.h"

/**
 * Items that follow each other, for one job.
 */
struct parallel_block {

  /**
   * The first one.
   *
   * @var size_t first_item.
   */
  size_t first_item;

  /**
   * How many there are. 1 when the request has a job for one item.
   *
   * @var size_t item_count.
   */
  size_t item_count;
};

/**
 * The items of a run. All workers share them.
 */
struct parallel_items {

  /**
   * The lock of the other fields.
   *
   * @var mtx_t lock.
   */
  mtx_t lock;

  /**
   * How many items there are.
   *
   * @var size_t item_count.
   */
  size_t item_count;

  /**
   * How many of them a worker takes at once.
   *
   * @var size_t block_size.
   */
  size_t block_size;

  /**
   * The next item that nobody has taken.
   *
   * @var size_t next_item.
   */
  size_t next_item;

  /**
   * How many items are done. Nobody counts them when the request has no function for it.
   *
   * @var size_t done_count.
   */
  size_t done_count;

  /**
   * The lowest item that failed, or the first one of its block. It counts only when failed_status
   * isn't 0.
   *
   * @var size_t failed_item.
   */
  size_t failed_item;

  /**
   * What the job of this item returned. 0 while none has failed.
   *
   * @var int failed_status.
   */
  int failed_status;
};

/**
 * Prepare the items.
 *
 * @param struct parallel_items *items
 *   The items. parallel_internal_items_end() gives their lock back.
 * @param size_t item_count
 *   How many there are.
 * @param size_t block_size
 *   How many of them a worker takes at once, at least 1.
 *
 * @return enum parallel_status
 *   PARALLEL_OK, or PARALLEL_NO_LOCK when the system gives no lock. There is nothing to give back
 *   then.
 */
enum parallel_status parallel_internal_items_start(struct parallel_items *items, size_t item_count, size_t block_size);

/**
 * Take the next items. After a failure, there are none.
 *
 * Both are asked under one lock. Otherwise a worker could hold an item that it hasn't started,
 * and leave it out because a higher one has just failed. The report would name the higher one.
 *
 * @param struct parallel_items *items
 *   The items.
 * @param struct parallel_block *block_out
 *   Receives the items, when there are some. The last block can be shorter than the others.
 *
 * @return bool
 *   true when there is at least one item, otherwise false.
 */
bool parallel_internal_items_take(struct parallel_items *items, struct parallel_block *block_out);

/**
 * Count items that are done, and tell the caller how many there are, if the request asks for it.
 *
 * The call stands under the lock too. Otherwise a worker that has counted could be overtaken by
 * another one, and the caller would get the higher number first.
 *
 * @param struct parallel_items *items
 *   The items.
 * @param const struct parallel_request *request
 *   The request, with the function of the caller.
 * @param size_t item_count
 *   How many items the job has done.
 */
void parallel_internal_items_finish(struct parallel_items *items, const struct parallel_request *request, size_t item_count);

/**
 * Keep a failure, unless a lower item has failed too.
 *
 * @param struct parallel_items *items
 *   The items.
 * @param size_t item
 *   The item that failed, or the first one of its block.
 * @param int status
 *   What its job returned, which isn't 0.
 */
void parallel_internal_items_fail(struct parallel_items *items, size_t item, int status);

/**
 * Give the lock back. No worker uses the items any more.
 *
 * @param struct parallel_items *items
 *   The items.
 */
void parallel_internal_items_end(struct parallel_items *items);

#endif // ITEMS_H
