/**
 * @file failure_unit_tests.c
 * @brief The tests of the first failure: it is the same one for any number of workers.
 */

#include <stdatomic.h>
#include <stdio.h>
#include <test.h>
#include "../include/parallel.h"
#include "bounded_wait.h"
#include "failure_unit_tests.h"

/**
 * The items of a run.
 */
#define ITEM_COUNT 200

/**
 * The most workers of a run here.
 */
#define MOST_WORKERS 32

/**
 * The room for the name of a check.
 */
#define NAME_SIZE 100

/**
 * A run in which several items fail.
 */
struct failing_run {

  /**
   * The lowest one of them. Its job returns 3.
   *
   * @var size_t lower_item.
   */
  size_t lower_item;

  /**
   * From this one on, each item fails. Their jobs return 4.
   *
   * @var size_t higher_item.
   */
  size_t higher_item;

  /**
   * 1 when the lowest one waits until a higher one fails. This needs two workers.
   *
   * @var int is_higher_first.
   */
  int is_higher_first;

  /**
   * 1 as soon as a higher one fails.
   *
   * @var atomic_int has_higher_failed.
   */
  atomic_int has_higher_failed;

  /**
   * How often each item was done.
   *
   * @var int done_counts[ITEM_COUNT].
   */
  int done_counts[ITEM_COUNT];
};

/**
 * Do an item, or fail.
 *
 * @param void *context
 *   The struct failing_run.
 * @param size_t item
 *   The item.
 * @param size_t worker
 *   Not used.
 *
 * @return int
 *   3 for the lowest item that fails, 4 for the higher ones, and otherwise 0; 5 when no higher one
 *   failed before the lowest one.
 */
static int do_or_fail(void *context, size_t item, size_t worker) {
  struct failing_run *run = context;
  (void)worker;
  if (item >= run->higher_item) {
    atomic_store(&run->has_higher_failed, 1);
    return 4;
  }
  if (item != run->lower_item) {
    run->done_counts[item]++;
    return 0;
  }
  if (run->is_higher_first == 0) {
    return 3;
  }
  int has_higher_failed = bounded_wait_for(&run->has_higher_failed, 1);
  return (has_higher_failed != 0) ? 3 : 5;
}

/**
 * Tell whether each item below the lowest one that fails was done once.
 *
 * @param const struct failing_run *run
 *   The run.
 *
 * @return int
 *   1 when it is so, otherwise 0.
 */
static int is_each_done_once_below(const struct failing_run *run) {
  for (size_t i = 0; i < run->lower_item; i++) {
    if (run->done_counts[i] != 1) {
      return 0;
    }
  }
  return 1;
}

/**
 * Let several items fail, and look at the report.
 *
 * @param struct failing_run *run
 *   The run.
 * @param size_t worker_limit
 *   How many workers there may be.
 *
 * @return int
 *   0 when all is right, otherwise 1.
 */
static int check_failure(struct failing_run *run, size_t worker_limit) {
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = do_or_fail, .context = run, .item_count = ITEM_COUNT, .worker_limit = worker_limit};
  enum parallel_status status = parallel_run(&request, &report);
  int is_right = status == PARALLEL_FAILED && report.failed_item == run->lower_item && report.failed_status == 3;
  int is_whole = is_each_done_once_below(run);
  char subject[NAME_SIZE];
  (void)snprintf(subject, sizeof(subject), "%zu workers, item %zu fails%s", worker_limit, run->lower_item, (run->is_higher_first != 0) ? " after a higher one" : "");
  return unit_test_report(subject, is_right != 0 && is_whole != 0 && report.worker_count == worker_limit, "the report has the lowest one, and each item below it was done once");
}

/**
 * Let items fail that nobody holds back.
 *
 * @return int
 *   The number of tests that failed.
 */
static int test_free_failures(void) {
  static const size_t lower_items[] = {0, 1, 50, ITEM_COUNT - 2};
  int failure_count = 0;
  for (size_t i = 0; i < sizeof(lower_items) / sizeof(lower_items[0]); i++) {
    for (size_t worker_limit = 1; worker_limit <= MOST_WORKERS; worker_limit++) {
      struct failing_run run = {.lower_item = lower_items[i], .higher_item = lower_items[i] + 1};
      failure_count += check_failure(&run, worker_limit);
    }
  }
  return failure_count;
}

/**
 * Let a higher item fail first.
 *
 * @return int
 *   The number of tests that failed.
 */
static int test_higher_first(void) {
  int failure_count = 0;
  for (size_t worker_limit = 2; worker_limit <= MOST_WORKERS; worker_limit++) {
    struct failing_run run = {.lower_item = 50, .higher_item = 51, .is_higher_first = 1};
    failure_count += check_failure(&run, worker_limit);
  }
  return failure_count;
}

/**
 * Fail with one worker: no item behind the failure may start.
 *
 * @return int
 *   The number of tests that failed.
 */
static int test_stop(void) {
  struct failing_run run = {.lower_item = 40, .higher_item = 60};
  int failure_count = check_failure(&run, 1);
  int has_higher_failed = atomic_load(&run.has_higher_failed);
  return failure_count + unit_test_report("a failed item", run.done_counts[41] == 0 && has_higher_failed == 0, "no further item starts");
}

/**
 * Return a number below 0, which is a failure too.
 *
 * @param void *context
 *   Not used.
 * @param size_t item
 *   The item.
 * @param size_t worker
 *   Not used.
 *
 * @return int
 *   -1 for item 2, otherwise 0.
 */
static int fail_below_zero(void *context, size_t item, size_t worker) {
  (void)context;
  (void)worker;
  return (item == 2) ? -1 : 0;
}

/**
 * Fail with a number below 0, and without a context.
 *
 * @return int
 *   The number of tests that failed.
 */
static int test_status_below_zero(void) {
  struct parallel_report report = {.worker_count = 0};
  const struct parallel_request request = {.job = fail_below_zero, .item_count = 5, .worker_limit = 3};
  enum parallel_status status = parallel_run(&request, &report);
  return unit_test_report("a job that returns -1", status == PARALLEL_FAILED && report.failed_item == 2 && report.failed_status == -1, "it has failed");
}

/** {@inheritdoc} */
int run_failure_unit_tests(void) {
  int failure_count = test_free_failures();
  failure_count += test_higher_first();
  failure_count += test_stop();
  return failure_count + test_status_below_zero();
}
