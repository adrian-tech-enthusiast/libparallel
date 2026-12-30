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
 * @file parallel.h
 * @brief Run a job for each of many items, on several threads.
 *
 * The items are numbered from 0, and the workers take them in this order. The calling thread
 * is worker 0 and works too, so one worker needs no thread. What a job calculates depends on
 * its item alone, and never on its worker: then the results are the same for every number of
 * workers.
 *
 * - **The results** go where the context says, such as into an array with a place for each
 *   item. They can be read without a lock when parallel_run() has returned.
 * - **What several jobs share** while they run needs the atomic types of C11, or a lock.
 * - **`errno` belongs to each thread.** So a job gives its reason through its context.
 * - **Several threads may each have a run** at the same time. Each run asks for its memory on the
 *   thread that calls it, so the allocator of the program has to allow that. An arena or a pool of
 *   liballocator is for one thread at a time.
 * - **A job may start a run of its own** too, and that multiplies the threads.
 * - **The numbers of the workers belong to one run.** Each run has a worker 0, so each one needs
 *   workspaces of its own.
 */

#ifndef PARALLEL_H
#define PARALLEL_H

#include <stddef.h>

/**
 * The most workers that a run may ask for. A larger number is a mistake, such as a
 * subtraction that went below 0.
 */
#define PARALLEL_MOST_WORKERS 1024

/**
 * Do the work of one item. Several workers call this function at the same time.
 *
 * It ends by returning, and never with thrd_exit() or longjmp(): the run would wait for its
 * worker without end. A thread has the stack that the system gives, which can be small, so a
 * large array belongs in a workspace.
 *
 * @param void *context
 *   The context of the request. All workers share it.
 * @param size_t item
 *   The item, from 0 to the number of items minus 1. Each one comes once at most.
 * @param size_t worker
 *   The worker, from 0 to the number of workers minus 1. No two jobs of one run have the same one
 *   at the same time. So a workspace for each worker of the run needs no lock.
 *
 * @return int
 *   0 on success. Any other number is a failure, and no further item starts.
 */
typedef int (*parallel_job_function)(void *context, size_t item, size_t worker);

/**
 * What a run has to do.
 */
struct parallel_request {

  /**
   * The job.
   *
   * @var parallel_job_function job.
   */
  parallel_job_function job;

  /**
   * What each job gets. It may be NULL.
   *
   * @var void *context.
   */
  void *context;

  /**
   * How many items there are. With 0, there is nothing to do.
   *
   * @var size_t item_count.
   */
  size_t item_count;

  /**
   * How many workers there may be, from 1 to PARALLEL_MOST_WORKERS. There are never more
   * workers than items. parallel_count_processors() gives a good number for work that only
   * calculates.
   *
   * @var size_t worker_limit.
   */
  size_t worker_limit;
};

/**
 * How a run ended.
 */
enum parallel_status {

  /**
   * Each item is done.
   */
  PARALLEL_COMPLETE,

  /**
   * A job failed. The jobs that were running have come to their end.
   */
  PARALLEL_FAILED,

  /**
   * No job was started: the request is wrong, or the system gives no memory or no lock.
   */
  PARALLEL_REFUSED,
};

/**
 * What a run says about itself.
 */
struct parallel_report {

  /**
   * How many workers were started: fewer than the limit when there are fewer items, or when the
   * system gave no more threads. When the others are faster, a worker can come to its end without
   * a single item.
   *
   * @var size_t worker_count.
   */
  size_t worker_count;

  /**
   * After PARALLEL_FAILED, the lowest item whose job failed. It is the same for every number
   * of workers, and each item below it is done.
   *
   * @var size_t failed_item.
   */
  size_t failed_item;

  /**
   * What the job of this item returned. 0 when none failed.
   *
   * @var int failed_status.
   */
  int failed_status;
};

/**
 * Run a job once for each item, and wait until all workers have come to their end.
 *
 * When the system gives fewer threads than there may be, that is no failure: the workers that
 * there are do all the items, and the log has a warning with their number.
 *
 * After a failure, each item below the one of the report is done, and went well. This is so for
 * every number of workers, for three reasons: the items start in their order, no further one
 * starts after a failure, and each job that has started comes to its end. Of the items above
 * it, some can be done and others not.
 *
 * @param const struct parallel_request *request
 *   What to do.
 * @param struct parallel_report *report_out
 *   Receives the report, however the run ends. After PARALLEL_REFUSED, all its numbers are 0.
 *
 * @return enum parallel_status
 *   How the run ended. PARALLEL_REFUSED when the request, its job or the place for the report
 *   is NULL, when the limit is 0 or more than PARALLEL_MOST_WORKERS, and when the system gives no
 *   memory for the workers or no lock for the items. The log has the reason.
 */
enum parallel_status parallel_run(const struct parallel_request *request, struct parallel_report *report_out);

/**
 * Count the processors that this program may use: a number for the worker_limit of a run whose
 * jobs only calculate.
 *
 * A program that was started with "taskset -c 0-3" gets 4, and not the number of the whole
 * computer. It is the number of the calling thread, because the threads of its runs may use the
 * same processors. A limit on the time, such as --cpus of Docker, doesn't count: the program still
 * runs on all processors, for a part of the time.
 *
 * Linux says it in two files, /proc/thread-self/status and /sys/devices/system/cpu/online. Each
 * call reads them again, so call it once and keep the number.
 *
 * @return size_t
 *   The number, from 1 to PARALLEL_MOST_WORKERS. 1 when the system doesn't say it, as on every
 *   system but Linux: the log has a warning then.
 */
size_t parallel_count_processors(void);

#endif // PARALLEL_H
