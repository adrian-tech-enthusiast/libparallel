/**
 * @file bounded_wait.h
 * @brief Let a job wait for other jobs, and end also when they never come.
 */

#ifndef BOUNDED_WAIT_H
#define BOUNDED_WAIT_H

#include <stdatomic.h>

/**
 * Wait until a number is large enough, for 60 seconds at most.
 *
 * With a mistake in the library, such as one thread too few, the other jobs never come. Then the
 * wait ends, the job fails, and a check says so. No later wait in the program lasts, so such a
 * library costs 60 seconds in all.
 *
 * @param const atomic_int *number
 *   The number, which other jobs count up.
 * @param int expected
 *   What it has to reach.
 *
 * @return int
 *   1 when it reached that, otherwise 0.
 */
int bounded_wait_for(const atomic_int *number, int expected);

#endif // BOUNDED_WAIT_H
