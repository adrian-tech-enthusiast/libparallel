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
 * @file items.c
 * @brief Hand out the items of a run in their order, until all are taken or one has failed.
 */

#include <stdbool.h>
#include <stdint.h>
#include <threads.h>
#include <num.h>
#include "items.h"

/** {@inheritdoc} */
enum parallel_status parallel_internal_items_start(struct parallel_items *items, size_t item_count, size_t block_size) {
  *items = (struct parallel_items){.item_count = item_count, .block_size = block_size, .failed_item = SIZE_MAX};
  int lock_status = mtx_init(&items->lock, mtx_plain);
  return (lock_status == thrd_success) ? PARALLEL_OK : PARALLEL_NO_LOCK;
}

/** {@inheritdoc} */
bool parallel_internal_items_take(struct parallel_items *items, struct parallel_block *block_out) {
  (void)mtx_lock(&items->lock); // A lock that is there can't be refused.
  bool has_item = items->failed_status == 0 && items->next_item < items->item_count;
  if (has_item) {
    size_t left_count = items->item_count - items->next_item;
    size_t block_count = num_smaller_size(items->block_size, left_count);
    *block_out = (struct parallel_block){.first_item = items->next_item, .item_count = block_count};
    items->next_item += block_count;
  }
  (void)mtx_unlock(&items->lock); // This thread has it.
  return has_item;
}

/** {@inheritdoc} */
void parallel_internal_items_finish(struct parallel_items *items, const struct parallel_request *request, size_t item_count) {
  if (request->item_done == NULL) {
    return;
  }
  (void)mtx_lock(&items->lock); // A lock that is there can't be refused.
  items->done_count += item_count;
  request->item_done(request->context, items->done_count);
  (void)mtx_unlock(&items->lock); // This thread has it.
}

/** {@inheritdoc} */
void parallel_internal_items_fail(struct parallel_items *items, size_t item, int status) {
  (void)mtx_lock(&items->lock); // A lock that is there can't be refused.
  if (item < items->failed_item) {
    items->failed_item = item;
    items->failed_status = status;
  }
  (void)mtx_unlock(&items->lock); // This thread has it.
}

/** {@inheritdoc} */
void parallel_internal_items_end(struct parallel_items *items) {
  mtx_destroy(&items->lock);
}
