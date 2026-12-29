/**
 * @file main.c
 * @brief The test program: it runs every group of tests.
 */

#include <stdlib.h>
#include <allocator_counter.h>
#include <test.h>
#include "failure_unit_tests.h"
#include "handout_unit_tests.h"
#include "item_unit_tests.h"
#include "processor_unit_tests.h"
#include "refusal_unit_tests.h"
#include "thread_unit_tests.h"
#include "worker_unit_tests.h"

/**
 * Run every group of tests.
 *
 * @return int
 *   EXIT_SUCCESS when all of them passed; otherwise EXIT_FAILURE.
 */
int main(void) {
  static const struct unit_test_group groups[] = {
    {"the hand-out of the items", run_handout_unit_tests},
    {"the items", run_item_unit_tests},
    {"the first failure", run_failure_unit_tests},
    {"the number of a worker", run_worker_unit_tests},
    {"fewer threads", run_thread_unit_tests},
    {"a refused run", run_refusal_unit_tests},
    {"the number of processors", run_processor_unit_tests},
  };
  struct allocator_counter *counter = allocator_counter_of_program();
  int install_status = allocator_counter_install(counter);
  if (install_status != 0) {
    return EXIT_FAILURE;
  }
  return unit_test_run_groups(groups, sizeof(groups) / sizeof(groups[0]), allocator_counter_blocks_of_context, counter);
}
