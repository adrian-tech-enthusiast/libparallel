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
 * @file status_unit_tests.c
 * @brief The tests of the sentences for the ways in which a run can end.
 */

#include <stddef.h>
#include <test.h>
#include "../include/parallel_status_codes.h"
#include "status_unit_tests.h"

/**
 * A status, and its sentence.
 */
struct status_case {

  /**
   * What is checked.
   *
   * @var const char *name.
   */
  const char *name;

  /**
   * The status.
   *
   * @var enum parallel_status status.
   */
  enum parallel_status status;

  /**
   * The sentence.
   *
   * @var const char *text.
   */
  const char *text;
};

/** {@inheritdoc} */
size_t run_status_unit_tests(void) {
  static const struct status_case cases[] = {
    {"the sentence of PARALLEL_OK", PARALLEL_OK, "Each item is done."},
    {"the sentence of PARALLEL_JOB_FAILED", PARALLEL_JOB_FAILED, "A job failed, and no further item was started."},
    {"the sentence of PARALLEL_BAD_ARGUMENT", PARALLEL_BAD_ARGUMENT, "The request is wrong: a function is missing, or its limit of workers is 0 or too large."},
    {"the sentence of PARALLEL_NO_MEMORY", PARALLEL_NO_MEMORY, "There is no memory for the workers, so no job was started."},
    {"the sentence of PARALLEL_NO_WORKSPACE", PARALLEL_NO_WORKSPACE, "There is no workspace for one of the workers, so no job was started."},
    {"the sentence of PARALLEL_NO_LOCK", PARALLEL_NO_LOCK, "The system gives no lock for the items, so no job was started."},
    {"the sentence of a number below the first status", (enum parallel_status)-1, "This number is no status of libparallel."},
    {"the sentence of a number behind the last status", (enum parallel_status)(PARALLEL_NO_LOCK + 1), "This number is no status of libparallel."},
  };
  size_t failure_count = 0;
  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    const char *text = parallel_status_text(cases[i].status);
    failure_count += unit_test_text(cases[i].name, text, cases[i].text);
  }
  return failure_count;
}
