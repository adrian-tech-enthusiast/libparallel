/**
 * @file system_wrapper.c
 * @brief Let the system refuse a thread or a lock when a test asks for that, and count the locks.
 */

#include <stdint.h>
#include <threads.h>
#include "system_wrapper.h"

/**
 * How many threads the system still gives.
 */
static size_t threads_left = SIZE_MAX;

/**
 * 1 when the system refuses the next lock.
 */
static int is_lock_refused = 0;

/**
 * How many locks there are now. Only the thread of the tests makes them and gives them back.
 */
static int open_lock_count = 0;

/**
 * Call the system's own thrd_create().
 *
 * @param thrd_t *thread
 *   Receives the thread.
 * @param thrd_start_t function
 *   What it runs.
 * @param void *context
 *   What the function gets.
 *
 * @return int
 *   thrd_success, or why there is no thread.
 */
int __real_thrd_create(thrd_t *thread, thrd_start_t function, void *context);

/**
 * Start a thread, unless the system has given all that the test allows.
 *
 * @param thrd_t *thread
 *   Receives the thread.
 * @param thrd_start_t function
 *   What it runs.
 * @param void *context
 *   What the function gets.
 *
 * @return int
 *   thrd_success, or why there is no thread.
 */
int __wrap_thrd_create(thrd_t *thread, thrd_start_t function, void *context);

/**
 * Call the system's own mtx_init().
 *
 * @param mtx_t *mutex
 *   The lock.
 * @param int type
 *   Its type.
 *
 * @return int
 *   thrd_success, or thrd_error.
 */
int __real_mtx_init(mtx_t *mutex, int type);

/**
 * Prepare a lock, unless the test wants none.
 *
 * @param mtx_t *mutex
 *   The lock.
 * @param int type
 *   Its type.
 *
 * @return int
 *   thrd_success, or thrd_error.
 */
int __wrap_mtx_init(mtx_t *mutex, int type);

/**
 * Call the system's own mtx_destroy().
 *
 * @param mtx_t *mutex
 *   The lock.
 */
void __real_mtx_destroy(mtx_t *mutex);

/**
 * Give a lock back, and count it.
 *
 * @param mtx_t *mutex
 *   The lock.
 */
void __wrap_mtx_destroy(mtx_t *mutex);

/** {@inheritdoc} */
void limit_threads(size_t count) {
  threads_left = count;
}

/** {@inheritdoc} */
void lift_thread_limit(void) {
  threads_left = SIZE_MAX;
}

/** {@inheritdoc} */
void refuse_next_lock(void) {
  is_lock_refused = 1;
}

/** {@inheritdoc} */
int count_open_locks(void) {
  return open_lock_count;
}

/** {@inheritdoc} */
int __wrap_thrd_create(thrd_t *thread, thrd_start_t function, void *context) {
  if (threads_left == 0) {
    return thrd_error;
  }
  threads_left--;
  return __real_thrd_create(thread, function, context);
}

/** {@inheritdoc} */
int __wrap_mtx_init(mtx_t *mutex, int type) {
  if (is_lock_refused != 0) {
    is_lock_refused = 0;
    return thrd_error;
  }
  open_lock_count++;
  return __real_mtx_init(mutex, type);
}

/** {@inheritdoc} */
void __wrap_mtx_destroy(mtx_t *mutex) {
  open_lock_count--;
  __real_mtx_destroy(mutex);
}
