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
 * @file processors.c
 * @brief Count the processors that a program may use.
 *
 * C11 has no function for it, but Linux writes what it takes into two files, which any program can
 * read: the processors that a thread may use, and those that are switched on. The first list can
 * name processors that the second one doesn't have, such as those that a virtual machine may get
 * later. So only the ones in both count.
 */

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <logger.h>
#include <num.h>
#include "../include/parallel.h"
#include "processors.h"

/**
 * The most processors that Linux can be built for on a PC.
 */
#define MOST_PROCESSORS 8192

/**
 * The bits of a word.
 */
#define WORD_BITS 64

/**
 * The room for a line of the files. A longer list isn't understood.
 */
#define LINE_SIZE 4096

/**
 * The number that parallel_count_processors() gives. 0 until the system has said it: a failure
 * isn't kept, so the next call asks again. When two threads ask first at the same time, both read
 * the files.
 */
static atomic_size_t kept_count = 0;

/**
 * Set when the log has the warning that the number isn't known. On another system than Linux, every
 * run asks again, and one warning is enough.
 */
static atomic_flag has_warned = ATOMIC_FLAG_INIT;

/**
 * Some of the processors.
 */
struct processor_set {

  /**
   * A bit for each processor, by its number: 1 when the set has it. The stack of a thread can be
   * small, and a byte for each one would take 8 times as much of it.
   *
   * @var uint64_t words[MOST_PROCESSORS / WORD_BITS].
   */
  uint64_t words[MOST_PROCESSORS / WORD_BITS];
};

/**
 * Tell whether a set has a processor.
 *
 * @param const struct processor_set *set
 *   The set.
 * @param size_t processor
 *   The number of the processor, below MOST_PROCESSORS.
 *
 * @return bool
 *   true when it has; otherwise false.
 */
static bool has_processor(const struct processor_set *set, size_t processor) {
  uint64_t word = set->words[processor / WORD_BITS];
  return ((word >> (processor % WORD_BITS)) & 1) == 1;
}

/**
 * Read the number of a processor.
 *
 * @param const char *list
 *   The list.
 * @param size_t *place
 *   Where the number begins. It gets the place behind the number.
 *
 * @return size_t
 *   The number; MOST_PROCESSORS or more when there is none, or when it is too large.
 */
static size_t read_processor(const char *list, size_t *place) {
  size_t start = *place;
  size_t number = 0;
  while (list[*place] >= '0' && list[*place] <= '9' && number < MOST_PROCESSORS) {
    number = (number * 10) + (size_t)(list[*place] - '0');
    (*place)++;
  }
  return (*place > start) ? number : MOST_PROCESSORS;
}

/**
 * Add one entry of a list to a set: a processor, such as 5, or a range, such as 0-3.
 *
 * @param const char *list
 *   The list.
 * @param size_t *place
 *   Where the entry begins. It gets the place behind the entry.
 * @param struct processor_set *set
 *   The set.
 *
 * @return bool
 *   true when there is such an entry, and it is in the set now; otherwise false.
 */
static bool add_entry(const char *list, size_t *place, struct processor_set *set) {
  size_t first = read_processor(list, place);
  size_t last = first;
  if (list[*place] == '-') {
    (*place)++;
    last = read_processor(list, place);
  }
  if (first > last || last >= MOST_PROCESSORS) {
    return false;
  }
  for (size_t i = first; i <= last; i++) {
    set->words[i / WORD_BITS] |= UINT64_C(1) << (i % WORD_BITS);
  }
  return true;
}

/**
 * Add a list to a set, such as 0-3,8,10-11.
 *
 * @param const char *list
 *   The list, with the end of its line. Without this end, a part of the list could be missing.
 * @param struct processor_set *set
 *   The set.
 *
 * @return bool
 *   true when it is such a list, and all of it is in the set now; otherwise false.
 */
static bool add_list(const char *list, struct processor_set *set) {
  size_t place = 0;
  bool is_understood = add_entry(list, &place, set);
  while (is_understood && list[place] == ',') {
    place++;
    is_understood = add_entry(list, &place, set);
  }
  return is_understood && list[place] == '\n';
}

/**
 * Read a set from a file of the system.
 *
 * @param const char *path
 *   The file.
 * @param const char *label
 *   What stands in front of the list, at the start of its line. With an empty label, the first line
 *   is the list.
 * @param struct processor_set *set
 *   The set, which is empty.
 *
 * @return bool
 *   true when the file has such a list, and all of it is in the set now; otherwise false.
 */
static bool read_set(const char *path, const char *label, struct processor_set *set) {
  FILE *stream = fopen(path, "r");
  if (stream == NULL) {
    return false;
  }
  char line[LINE_SIZE];
  size_t label_length = strlen(label);
  const char *text = fgets(line, sizeof(line), stream);
  while (text != NULL && strncmp(line, label, label_length) != 0) {
    text = fgets(line, sizeof(line), stream);
  }
  bool is_understood = text != NULL && add_list(&line[label_length], set);
  (void)fclose(stream); // Nothing was written, so nothing can be lost.
  return is_understood;
}

/**
 * Count the processors that are switched on, and that the calling thread may use.
 *
 * @return size_t
 *   The number; 0 when the system doesn't say it.
 */
static size_t count_common_processors(void) {
  struct processor_set allowed = {.words = {0}};
  struct processor_set online = {.words = {0}};
  bool is_understood = read_set("/proc/thread-self/status", "Cpus_allowed_list:\t", &allowed) && read_set("/sys/devices/system/cpu/online", "", &online);
  if (!is_understood) {
    return 0;
  }
  size_t count = 0;
  for (size_t i = 0; i < MOST_PROCESSORS; i++) {
    if (has_processor(&allowed, i) && has_processor(&online, i)) {
      count++;
    }
  }
  return count;
}

/** {@inheritdoc} */
size_t parallel_internal_count_processors(void) {
  size_t count = count_common_processors();
  return num_smaller_size(count, PARALLEL_MOST_WORKERS);
}

/** {@inheritdoc} */
size_t parallel_count_processors(void) {
  size_t count = atomic_load(&kept_count);
  if (count > 0) {
    return count;
  }
  count = parallel_internal_count_processors();
  if (count > 0) {
    atomic_store(&kept_count, count);
    return count;
  }
  if (!atomic_flag_test_and_set(&has_warned)) {
    logger_log(LOGGER_WARNING, "parallel", "parallel_count_processors() takes 1 for the number of processors: the system doesn't say it.");
  }
  return 1;
}
