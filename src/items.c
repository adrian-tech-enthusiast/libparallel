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
#include <threads.h>
#include "items.h"

/** {@inheritdoc} */
enum parallel_status parallel_internal_items_start(struct parallel_items *items, size_t item_count) {
  *items = (struct parallel_items){.item_count = item_count};
  int lock_status = mtx_init(&items->lock, mtx_plain);
  return (lock_status == thrd_success) ? PARALLEL_OK : PARALLEL_NO_LOCK;
}

/** {@inheritdoc} */
bool parallel_internal_items_take(struct parallel_items *items, size_t *item_out) {
  (void)mtx_lock(&items->lock); // A lock that is there can't be refused.
  bool has_item = items->failed_status == 0 && items->next_item < items->item_count;
  if (has_item) {
    *item_out = items->next_item;
    items->next_item++;
  }
  (void)mtx_unlock(&items->lock); // This thread has it.
  return has_item;
}

/** {@inheritdoc} */
void parallel_internal_items_finish(struct parallel_items *items, const struct parallel_request *request) {
  if (request->item_done == NULL) {
    return;
  }
  (void)mtx_lock(&items->lock); // A lock that is there can't be refused.
  items->done_count++;
  request->item_done(request->context, items->done_count);
  (void)mtx_unlock(&items->lock); // This thread has it.
}

/** {@inheritdoc} */
void parallel_internal_items_fail(struct parallel_items *items, size_t item, int status) {
  (void)mtx_lock(&items->lock); // A lock that is there can't be refused.
  if (items->failed_status == 0 || item < items->failed_item) {
    items->failed_item = item;
    items->failed_status = status;
  }
  (void)mtx_unlock(&items->lock); // This thread has it.
}

/** {@inheritdoc} */
void parallel_internal_items_end(struct parallel_items *items) {
  mtx_destroy(&items->lock);
}
