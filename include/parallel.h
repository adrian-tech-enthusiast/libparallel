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
 * works too, so one worker needs no thread. What a job calculates depends on its item alone, and
 * never on what its workspace had before: then the results are the same for every number of
 * workers.
 *
 * - The results go where the context says, such as into an array with a place for each
 *   item. They can be read without a lock when parallel_run() has returned.
 * - What several jobs share while they run needs the atomic types of C11, or a lock.
 * - errno belongs to each thread. So a job gives its reason through its context.
 * - Several threads may each have a run at the same time. Each run asks for its memory on the
 *   thread that calls it, so the allocator of the program has to allow that. An arena or a pool of
 *   liballocator is for one thread at a time.
 * - A job may start a run of its own too, and that multiplies the threads.
 * - What a worker needs for itself, such as a large array, is its workspace. It is a place in a
 *   list of the program. Or the run makes one for each worker with a function of the request, and
 *   gives them back with another one.
 */

#ifndef PARALLEL_H
#define PARALLEL_H

#include <stddef.h>
#include "parallel_status_codes.h"

/**
 * The most workers that a run may ask for. A larger number is a mistake, such as a
 * subtraction that went below 0.
 */
#define PARALLEL_MOST_WORKERS 1024

/**
 * The limit for as many workers as parallel_count_processors() says. It is 0, so a request that
 * leaves its limit out has it too. That changes no result, and only the time.
 */
#define PARALLEL_ALL_PROCESSORS 0

/**
 * The room for the sentence in a report, with its closing zero byte. The longest one fits.
 */
#define PARALLEL_ERROR_TEXT_SIZE 192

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
 * @param void *workspace
 *   The workspace of this worker. No two jobs have the same one at the same time, so it needs no
 *   lock. It has what the job before left in it. NULL when the request has none.
 *
 * @return int
 *   0 on success. Any other number is a failure, and no further item starts.
 */
typedef int (*parallel_job_function)(void *context, size_t item, void *workspace);

/**
 * Do the work of several items that follow each other. It is for items that are so small that
 * asking for each one would take longer than its work.
 *
 * What the comment of parallel_job_function says is true here too.
 *
 * @param void *context
 *   The context of the request. All workers share it.
 * @param size_t first_item
 *   The first item. It is a multiple of the block size.
 * @param size_t item_count
 *   How many items there are, at least 1. This is the block size, but for the last block, which has
 *   what is left.
 * @param void *workspace
 *   The workspace of this worker. NULL when the request has none.
 *
 * @return int
 *   0 on success. Any other number is a failure of the whole block, and no further one starts.
 */
typedef int (*parallel_block_job_function)(void *context, size_t first_item, size_t item_count, void *workspace);

/**
 * Make the workspace of one worker.
 *
 * It is called once for each worker, one after the other, before the first job. All calls come
 * from the thread that called parallel_run(), so the function needs no lock, and may take its
 * memory from an arena.
 *
 * A program that keeps its workspaces for several runs needs no function: it gives its list in
 * .workspaces.
 *
 * @param void *context
 *   The context of the request.
 *
 * @return void*
 *   The workspace. NULL when there is none: then no job starts, and those that were made go to the
 *   other function.
 */
typedef void* (*parallel_create_workspace_function)(void *context);

/**
 * Take the workspace of one worker back, and free it.
 *
 * It is called once for each workspace, after the last job, and also when a job has failed. The
 * one that was made last comes first. All calls come from the thread that called parallel_run(), so
 * this is the place to add up what the workers have counted. Which items a worker had is different
 * each time. That changes no sum of whole numbers, but one of fractions can be rounded in another
 * way.
 *
 * @param void *context
 *   The context of the request.
 * @param void *workspace
 *   The workspace, which is never NULL.
 */
typedef void (*parallel_destroy_workspace_function)(void *context, void *workspace);

/**
 * Hear how many items are done, such as to show the progress.
 *
 * There is one call at a time, also when several workers are ready at once. So the function needs
 * no lock for what it alone uses, and the numbers come in their order. The calls come from
 * different threads, and each one is made by the worker that has just done an item. The others
 * wait for it, so a function that takes long slows down the run. And it must not wait for another
 * worker, such as for a result of its job: that one may be waiting for this call, and the run would
 * never end.
 *
 * @param void *context
 *   The context of the request.
 * @param size_t done_count
 *   How many items are done: 1 at the first call, and 1 more at each further one. With blocks, it
 *   is the whole block more each time. An item or a block that failed is not counted, and has no
 *   call.
 */
typedef void (*parallel_done_function)(void *context, size_t done_count);

/**
 * What a run has to do.
 */
struct parallel_request {

  /**
   * The job for one item. NULL when there is a block job: a request has one of the two.
   *
   * @var parallel_job_function job.
   */
  parallel_job_function job;

  /**
   * What each function of the request gets. It may be NULL.
   *
   * @var void *context.
   */
  void *context;

  /**
   * How many items there are, up to PTRDIFF_MAX. With 0, there is nothing to do. A larger number
   * is a mistake, such as a subtraction that went below 0.
   *
   * @var size_t item_count.
   */
  size_t item_count;

  /**
   * How many workers there may be, from 1 to PARALLEL_MOST_WORKERS, or PARALLEL_ALL_PROCESSORS,
   * which is a good number for work that only calculates. There are never more workers than items,
   * than blocks, or than places in .workspaces.
   *
   * @var size_t worker_limit.
   */
  size_t worker_limit;

  /**
   * Makes the workspace of a worker. NULL when the jobs need none, or when .workspaces has them.
   *
   * @var parallel_create_workspace_function create_workspace.
   */
  parallel_create_workspace_function create_workspace;

  /**
   * Takes a workspace back. A request has both functions or none.
   *
   * @var parallel_destroy_workspace_function destroy_workspace.
   */
  parallel_destroy_workspace_function destroy_workspace;

  /**
   * Hears how many items are done. NULL when nobody wants to know.
   *
   * @var parallel_done_function item_done.
   */
  parallel_done_function item_done;

  /**
   * The job for a block of items. NULL when there is a job for one item.
   *
   * @var parallel_block_job_function block_job.
   */
  parallel_block_job_function block_job;

  /**
   * How many items a block has: at least 1 with a block job, and 0 without one.
   *
   * @var size_t block_size.
   */
  size_t block_size;

  /**
   * The workspaces of the program, one after the other in an array. Each worker has one of them,
   * from the first one on. NULL when the request makes them with its functions, or needs none: a
   * request with a list and the functions is refused.
   *
   * The library neither clears a place nor frees it. So the first job of a worker finds what the
   * program or the run before left there, and what the workers have counted can be added up when
   * parallel_run() has returned.
   *
   * Workers that write again and again into small places side by side slow each other down, because
   * a processor takes 64 bytes of memory at a time. So a job counts in a variable of its own, and
   * writes into its workspace at its end.
   *
   * @var void *workspaces.
   */
  void *workspaces;

  /**
   * The bytes of one of these places, such as sizeof(*workers) for an array with the name workers.
   * At least 1 with a list, and 0 without one.
   *
   * @var size_t workspace_size.
   */
  size_t workspace_size;

  /**
   * How many places the list has: at least 1 with a list, and 0 without one. There are never more
   * workers than places. So a list that is shorter than the limit is no mistake, and the run only
   * takes longer.
   *
   * @var size_t workspace_count.
   */
  size_t workspace_count;
};

/**
 * What a run says about itself.
 */
struct parallel_report {

  /**
   * How many workers were started: fewer than the limit when there are fewer items or workspaces,
   * or when the system gave no more threads. When the others are faster, a worker can come to its
   * end without a single item.
   *
   * @var size_t worker_count.
   */
  size_t worker_count;

  /**
   * After PARALLEL_JOB_FAILED, the lowest item whose job failed, or the first item of the lowest
   * block. It is the same for every number of workers, and each item below it is done. SIZE_MAX
   * when no job failed, because 0 is an item too.
   *
   * @var size_t failed_item.
   */
  size_t failed_item;

  /**
   * What the job of this item or block returned. 0 when no job failed, and never 0 when one did.
   *
   * @var int failed_status.
   */
  int failed_status;

  /**
   * Why the run didn't go well, for a message of the program, such as "the job of item 2 gave the
   * number 7" or "worker_limit is 2000, and 1024 is the most". It begins with a small letter and
   * has no point at its end, so a program can say in front what it was doing. Of several mistakes
   * in a request, it names the first one that the run finds. Empty after PARALLEL_OK.
   *
   * @var char error_text[PARALLEL_ERROR_TEXT_SIZE].
   */
  char error_text[PARALLEL_ERROR_TEXT_SIZE];
};

/**
 * Run a job once for each item or for each block of items, and wait until all workers have come to
 * their end.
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
 *   Receives the report, however the run ends. When no job was started, it has no worker and no
 *   failed item. It may be NULL, for a caller who needs only the status.
 *
 * @return enum parallel_status
 *   How the run ended: PARALLEL_OK, PARALLEL_JOB_FAILED, PARALLEL_BAD_ARGUMENT,
 *   PARALLEL_NO_MEMORY, PARALLEL_NO_WORKSPACE or PARALLEL_NO_LOCK. After each one but the first,
 *   the report has the reason.
 */
enum parallel_status parallel_run(const struct parallel_request *request, struct parallel_report *report_out);

/**
 * Count the processors that this program may use. This is the number of workers that
 * PARALLEL_ALL_PROCESSORS stands for.
 *
 * A program that was started with "taskset -c 0-3" gets 4, and not the number of the whole
 * computer. A limit on the time, such as --cpus of Docker, doesn't count: the program still
 * runs on all processors, for a part of the time.
 *
 * Linux says it in two files, /proc/thread-self/status and /sys/devices/system/cpu/online. The
 * first call reads them, and each further one gives the same number. So it is the number of the
 * thread that asked first. A program that changes the processors of a thread later, such as with
 * sched_setaffinity(), gives its runs a limit of its own.
 *
 * @return size_t
 *   The number, from 1 to PARALLEL_MOST_WORKERS. 1 when the system doesn't say it, as on every
 *   system but Linux: the log has a warning the first time, and the next call asks again.
 */
size_t parallel_count_processors(void);

#endif // PARALLEL_H
