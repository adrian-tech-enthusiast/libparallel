/**
 * @file count.c
 * @brief Print how many processors this program may use.
 */

#include <stdio.h>
#include <stdlib.h>
#include "../../../include/parallel.h"

/**
 * Print the number.
 *
 * @return int
 *   EXIT_SUCCESS when it was printed; otherwise EXIT_FAILURE.
 */
int main(void) {
  size_t count = parallel_count_processors();
  int length = printf("%zu\n", count);
  return (length > 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
