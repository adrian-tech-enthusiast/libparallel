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
 * @file processor_unit_tests.c
 * @brief The tests of the number of processors.
 *
 * The texts of the two files come from the test here. .github/checks/processors.sh asks the real
 * system too, with one, with two and with all processors allowed.
 */

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <logger_recorder.h>
#include <test.h>
#include <test_files.h>
#include "../include/parallel.h"
#include "../src/processors.h"
#include "processor_unit_tests.h"
#include "system_wrapper.h"

/**
 * The room for the text of a file. It is more than a line that the library reads at once.
 */
#define TEXT_SIZE 12000

/**
 * What the log says when the number isn't known.
 */
#define UNKNOWN_LOG "WARNING parallel: parallel_count_processors() takes 1 for the number of processors: the system doesn't say it.\n"

/**
 * The places of the longest list of workspaces here.
 */
#define PLACE_COUNT 5

/**
 * A system, and the number that it has to give.
 */
struct processor_case {

  /**
   * What is particular.
   *
   * @var const char *name.
   */
  const char *name;

  /**
   * The list of the processors that the thread may use.
   *
   * @var const char *allowed.
   */
  const char *allowed;

  /**
   * The file with those that are switched on. NULL when it isn't there.
   *
   * @var const char *online.
   */
  const char *online;

  /**
   * The number. 0 when the system doesn't say it: the answer is 1 then, with a warning.
   *
   * @var size_t expected_count.
   */
  size_t expected_count;
};

/**
 * Count the processors of a planned system, and look at the number, at the log and at the files.
 *
 * @param const char *name
 *   What is particular.
 * @param const char *status_text
 *   The file about the thread. NULL when it isn't there.
 * @param const char *online_text
 *   The file with the processors that are switched on. NULL when it isn't there.
 * @param size_t expected_count
 *   The number, or 0 when the system doesn't say it.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t check_count(const char *name, const char *status_text, const char *online_text, size_t expected_count) {
  size_t open_file_count = 0;
  size_t failure_count = unit_test_count_open_files(&open_file_count);
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  plan_processor_files(status_text, online_text);
  size_t count = parallel_internal_count_processors();
  leave_processor_files();
  const char *log = logger_recorder_take(&recorder);
  failure_count += unit_test_text(name, log, (expected_count == 0) ? UNKNOWN_LOG : "");
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  size_t right_count = (expected_count == 0) ? 1 : expected_count;
  failure_count += unit_test_report(name, "the number is right", count == right_count);
  size_t left_file_count = 0;
  failure_count += unit_test_count_open_files(&left_file_count);
  bool is_closed = (left_file_count == open_file_count);
  return failure_count + unit_test_report(name, "the log was recorded, and each file is closed", start_status == LOGGER_OK && stop_status == LOGGER_OK && is_closed);
}

/**
 * Count the processors of systems whose files are there.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_lists(void) {
  static const struct processor_case cases[] = {
    {"one processor", "0", "0-31\n", 1},
    {"two processors side by side", "0-1", "0-31\n", 2},
    {"two processors apart", "3,17", "0-31\n", 2},
    {"single ones and a range", "1,3,5-7", "0-31\n", 5},
    {"two ranges", "0-3,16-19", "0-31\n", 8},
    {"all processors", "0-31", "0-31\n", 32},
    {"a range of one", "4-4", "0-31\n", 1},
    {"more allowed than switched on", "0-127", "0-3\n", 4},
    {"some switched off in the middle", "2-5", "0-1,4-5\n", 2},
    {"as many as a run may have workers", "0-1023", "0-1023\n", PARALLEL_MOST_WORKERS},
    {"one more than a run may have workers", "0-1024", "0-1024\n", PARALLEL_MOST_WORKERS},
    {"the most that Linux can have", "0-8191", "0-8191\n", PARALLEL_MOST_WORKERS},
    {"the last one that Linux can have", "8191", "0-8191\n", 1},
    {"none that is switched on", "0-1", "2-3\n", 0},
    {"no file of those that are switched on", "0-3", NULL, 0},
    {"an empty file of those that are switched on", "0-3", "", 0},
    {"an empty list", "", "0-3\n", 0},
    {"a list without its end", "0-3", "0-3", 0},
    {"a range without its last one", "0-", "0-3\n", 0},
    {"a range that goes down behind a right entry", "0,3-1", "0-3\n", 0},
    {"a range that goes down in front of a right entry", "5-3,8", "0-31\n", 0},
    {"a list that ends with a comma", "0-1,", "0-3\n", 0},
    {"no number", "all", "0-3\n", 0},
    {"a sign", "0--1", "0-3\n", 0},
    {"another mark between two of them", "0;1", "0-3\n", 0},
    {"a processor that is too high", "0-8192", "0-8191\n", 0},
    {"a number that no type can hold", "0,99999999999999999999999999", "0-3\n", 0},
    {"a number that would be 1 after 2 to the power of 64", "0,18446744073709551617", "0-3\n", 0},
    {"a first one that no type can hold", "99999999999999999999999999-1", "0-3\n", 0},
  };
  size_t failure_count = 0;
  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    char status_text[TEXT_SIZE];
    (void)snprintf(status_text, sizeof(status_text), "Name:\tprogram\nCpus_allowed:\tffffffff\nCpus_allowed_list:\t%s\nMems_allowed_list:\t0-7\n", cases[i].allowed);
    failure_count += check_count(cases[i].name, status_text, cases[i].online, cases[i].expected_count);
  }
  return failure_count;
}

/**
 * Count the processors when the file about the thread is another one than usual.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_thread_files(void) {
  size_t failure_count = check_count("no file about the thread", NULL, "0-3\n", 0);
  failure_count += check_count("an empty file about the thread", "", "0-3\n", 0);
  failure_count += check_count("no list in the file about the thread", "Name:\tprogram\nCpus_allowed:\tf\n", "0-3\n", 0);
  failure_count += check_count("another list as the last line of the file about the thread", "Name:\tprogram\nMems_allowed_list:\t0-7\n", "0-3\n", 0);
  failure_count += check_count("a list at the end of the file about the thread", "Name:\tprogram\nCpus_allowed_list:\t0-2\n", "0-3\n", 3);

  // A process can be in thousands of groups, and they stand in one line in front of the list.
  static const char list[] = "\nCpus_allowed_list:\t0-2\n";
  char text[TEXT_SIZE];
  size_t line_length = sizeof(text) - sizeof(list);
  memset(text, '7', line_length);
  memcpy(&text[line_length], list, sizeof(list));
  failure_count += check_count("a long line in front of the list", text, "0-3\n", 3);

  // The list itself is too long here. What fits into one line is a list too, without its end.
  static const char label[] = "Cpus_allowed_list:\t";
  for (size_t i = 0; i < sizeof(text) - 1; i++) {
    text[i] = (i % 2 == 0) ? '1' : ',';
  }
  memcpy(text, label, sizeof(label) - 1);
  text[sizeof(text) - 1] = '\0';
  return failure_count + check_count("a list that is too long", text, "0-3\n", 0);
}

/**
 * Count the processors of this computer. How many there are depends on it, so the check here is
 * that it says so at all: both files are there, and the library understands them.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_this_computer(void) {
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  size_t count = parallel_internal_count_processors();
  const char *log = logger_recorder_take(&recorder);
  size_t failure_count = unit_test_text("the processors of this computer", log, "");
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  failure_count += unit_test_report("the processors of this computer", "a run may have as many workers", count >= 1 && count <= PARALLEL_MOST_WORKERS);
  return failure_count + unit_test_report("the processors of this computer", "the log was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
}

/**
 * Do nothing, because only the number of workers counts here.
 *
 * @param void *context
 *   Not used.
 * @param size_t item
 *   Not used.
 * @param void *workspace
 *   Not used.
 *
 * @return int
 *   0.
 */
static int do_nothing(void *context, size_t item, void *workspace) {
  (void)context;
  (void)item;
  (void)workspace;
  return 0;
}

/**
 * Do some items with all processors, and look how many workers there are.
 *
 * @param const char *subject
 *   What is particular about the run.
 * @param size_t item_count
 *   How many items there are.
 * @param size_t place_count
 *   How many places the list of workspaces has, up to PLACE_COUNT. There is no list when this is 0.
 * @param size_t expected_workers
 *   How many workers there have to be.
 *
 * @return size_t
 *   0 when it is right, otherwise 1.
 */
static size_t check_all_processors(const char *subject, size_t item_count, size_t place_count, size_t expected_workers) {
  int places[PLACE_COUNT] = {0};
  struct parallel_request request = {.job = do_nothing, .item_count = item_count, .worker_limit = PARALLEL_ALL_PROCESSORS};
  if (place_count > 0) {
    request.workspaces = places;
    request.workspace_size = sizeof(places[0]);
    request.workspace_count = place_count;
  }
  struct parallel_report report = {.worker_count = 99};
  enum parallel_status status = parallel_run(&request, &report);
  return unit_test_report(subject, "the number of workers is right", status == PARALLEL_OK && report.worker_count == expected_workers);
}

/**
 * Count the processors more than once: the first number stays. So this test comes before every
 * other one that asks for it.
 *
 * @return size_t
 *   The number of tests that failed.
 */
static size_t test_kept_count(void) {
  struct logger_recorder recorder;
  enum logger_status start_status = logger_recorder_start(&recorder);
  plan_processor_files("Cpus_allowed_list:\t0-2\n", "0-7\n");
  size_t failure_count = check_all_processors("a run that is the first to ask for the processors", 10, 0, 3);
  plan_processor_files("Cpus_allowed_list:\t0-4\n", "0-7\n");
  size_t count = parallel_count_processors();
  failure_count += unit_test_report("the number of processors", "it stays as it was at the first call", count == 3);
  plan_processor_files(NULL, NULL);
  failure_count += check_all_processors("a run when the files are gone", 10, 0, 3);
  failure_count += check_all_processors("a run with fewer items than processors", 2, 0, 2);
  failure_count += check_all_processors("a run without items", 0, 0, 0);
  failure_count += check_all_processors("a run with fewer workspaces than processors", 10, 2, 2);
  failure_count += check_all_processors("a run with more workspaces than processors", 10, PLACE_COUNT, 3);
  leave_processor_files();
  const char *log = logger_recorder_take(&recorder);
  failure_count += unit_test_text("the log of these runs", log, "");
  enum logger_status stop_status = logger_recorder_stop(&recorder);
  return failure_count + unit_test_report("the log of these runs", "it was recorded", start_status == LOGGER_OK && stop_status == LOGGER_OK);
}

/** {@inheritdoc} */
size_t run_processor_unit_tests(void) {
  size_t failure_count = test_kept_count();
  failure_count += test_lists();
  failure_count += test_thread_files();
  return failure_count + test_this_computer();
}
