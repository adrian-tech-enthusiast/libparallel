/**
 * @file bounded_wait.c
 * @brief Let a job wait for other jobs, and end also when they never come.
 */

#include <stdatomic.h>
#include <threads.h>
#include <time.h>
#include "bounded_wait.h"

/**
 * How many seconds a wait lasts at most.
 */
#define MOST_SECONDS 60

/**
 * 1 as soon as a wait has ended without its number.
 */
static atomic_int has_given_up;

/**
 * Give the time in whole seconds.
 *
 * @return time_t
 *   The seconds.
 */
static time_t read_seconds(void) {
  struct timespec now = {.tv_sec = 0};
  (void)timespec_get(&now, TIME_UTC); // Without a clock the time stays 0, and only a wrong library waits for ever.
  return now.tv_sec;
}

/** {@inheritdoc} */
int bounded_wait_for(const atomic_int *number, int expected) {
  time_t start = read_seconds();
  while (atomic_load(number) < expected) {
    time_t now = read_seconds();
    if (now - start > MOST_SECONDS) {
      atomic_store(&has_given_up, 1);
    }
    if (atomic_load(&has_given_up) != 0) {
      return 0;
    }
    thrd_yield();
  }
  return 1;
}
