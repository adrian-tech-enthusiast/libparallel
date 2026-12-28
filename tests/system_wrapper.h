/**
 * @file system_wrapper.h
 * @brief Let the system refuse a thread or a lock when a test asks for that, and count the locks.
 *
 * TEST_WRAPS in library.conf sends each call of thrd_create(), mtx_init() and mtx_destroy() here.
 */

#ifndef SYSTEM_WRAPPER_H
#define SYSTEM_WRAPPER_H

#include <stddef.h>

/**
 * Let the system give some more threads, and then none.
 *
 * @param size_t count
 *   How many it gives.
 */
void limit_threads(size_t count);

/**
 * Let the system give every thread again.
 */
void lift_thread_limit(void);

/**
 * Let the system refuse the next lock.
 */
void refuse_next_lock(void);

/**
 * Give the number of locks that nobody has given back.
 *
 * @return int
 *   The number.
 */
int count_open_locks(void);

#endif // SYSTEM_WRAPPER_H
