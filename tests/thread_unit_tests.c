/**
 * @file thread_unit_tests.c
 * @brief The tests of a system that gives fewer threads than asked for.
 */

#include <stdatomic.h>
#include <stdio.h>
#include <test.h>
#include "../include/parallel.h"
#include "system_wrapper.h"
#include "thread_unit_tests.h"

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * Count that an item is done.
 *
 * @param void *context
 *   The count, an atomic_int.
 * @param size_t item
 *   Not used.
 * @param size_t worker
 *   Not used.
 *
 * @return int
 *   0.
 */
static int count_items(void *context, size_t item, size_t worker) {
  atomic_int *count = context;
  (void)item;
  (void)worker;
  atomic_fetch_add(count, 1);
  return 0;
}

/**
 * Run with a system that gives only some threads.
 *
 * @param size_t thread_count
 *   How many it gives.
 * @param size_t expected_workers
 *   How many workers there are then.
 *
 * @return int
 *   0 when the workers did all the items, otherwise 1.
 */
static int check_threads(size_t thread_count, size_t expected_workers) {
  atomic_int count = 0;
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = count_items, .context = &count, .item_count = 100, .worker_limit = 8};
  limit_threads(thread_count);
  enum parallel_status status = parallel_run(&request, &report);
  lift_thread_limit();
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "a system that gives %zu threads", thread_count);
  int done_count = atomic_load(&count);
  int is_right = status == PARALLEL_COMPLETE && report.worker_count == expected_workers && done_count == 100;
  return unit_test_report(subject, is_right, "the workers that there are do all the items, and the report has their number");
}

/**
 * Run with one worker on a system that gives no thread.
 *
 * @return int
 *   0 when it is no matter, otherwise 1.
 */
static int test_one_worker(void) {
  atomic_int count = 0;
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = count_items, .context = &count, .item_count = 100, .worker_limit = 1};
  limit_threads(0);
  enum parallel_status status = parallel_run(&request, &report);
  lift_thread_limit();
  int done_count = atomic_load(&count);
  return unit_test_report("one worker", status == PARALLEL_COMPLETE && report.worker_count == 1 && done_count == 100, "it needs no thread");
}

/** {@inheritdoc} */
int run_thread_unit_tests(void) {
  int failure_count = check_threads(0, 1);
  failure_count += check_threads(1, 2);
  failure_count += check_threads(6, 7);
  failure_count += check_threads(7, 8);
  return failure_count + test_one_worker();
}
