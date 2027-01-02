#!/bin/bash
#
# +----------------------------------------------------------------------+
# | Copyright 2026 Adrián Morelos                                        |
# +----------------------------------------------------------------------+
# | This source file is subject to the Apache License 2.0 that is        |
# | bundled with this package in the file LICENSE, and is available      |
# | through the World Wide Web at                                        |
# | <https://www.apache.org/licenses/LICENSE-2.0>.                       |
# |                                                                      |
# | SPDX-License-Identifier: Apache-2.0                                  |
# +----------------------------------------------------------------------+
# | Author: Adrián Morelos <https://github.com/adrian-tech-enthusiast>   |
# +----------------------------------------------------------------------+

# @file processors.sh
# @brief Checks parallel_count_processors() against the system, with one, two and all processors.
#
# taskset(1) starts a small program with some of the processors, and nproc(1) says how many they
# are. The unit tests plan both files that the library reads, so they can't see that the real ones
# have another form.
#
# @usage
#   .github/build.sh && .github/checks/processors.sh

COMPILER=${CC:-gcc};
FLAGS=(-std=c11 -O1 -g -Wall -Wextra -Werror -pedantic-errors);
# Where .github/build.sh has the libraries that this one needs: where it puts them itself, or in
# DEV_PREFIX.
PINS_PATH=build/deps/unit-tests;
if [ -n "${DEV_PREFIX:-}" ]; then
  PINS_PATH=$(readlink -f "$DEV_PREFIX");
fi;

# Function to end the script with a message.
#
# Arguments:
#   $1 - What failed.
#
# Usage:
#   fail "count.c did not compile.";
fail() {
  local message=$1;
  echo "Error: $message" >&2;
  exit 1;
}

# Function to compare the number of the library with the one of nproc.
#
# Arguments:
#   $1 - The processors that both may use, such as 0,1.
#   $2 - Their number; empty when only nproc knows it.
#
# Usage:
#   check_count 0,1 2;
check_count() {
  local list=$1;
  local expected=$2;
  # nproc obeys the two settings of OpenMP, and the library doesn't know them.
  local system_count=$(env -u OMP_NUM_THREADS -u OMP_THREAD_LIMIT taskset -c "$list" nproc);
  local library_count=$(taskset -c "$list" "$build_path/count.app");
  if [[ -z "$library_count" || "$library_count" != "$system_count" || "$library_count" != "${expected:-$system_count}" ]]; then
    fail "with the processors $list, the library counts \"$library_count\", and nproc \"$system_count\".";
  fi;
  echo "With the processors $list, both count $library_count.";
}

# Find the library's folder, and start with an empty folder for the program.
script_path=$(readlink -f "$0");
checks_path=$(dirname "$script_path");
cd "$checks_path/../.." || exit 1;
if [ ! -d "$PINS_PATH" ]; then
  fail "the libraries are not in $PINS_PATH. Without DEV_PREFIX, .github/build.sh puts them there.";
fi;
build_path="$PWD/build/processors";
rm -rf "$build_path" && mkdir -p "$build_path";
if [ $? -ne 0 ]; then
  fail "cannot clean up $build_path.";
fi;
"$COMPILER" "${FLAGS[@]}" -I"$PINS_PATH/include" -o "$build_path/count.app" .github/checks/processors/count.c src/*.c -L"$PINS_PATH/lib" -Wl,-rpath,"$(readlink -f "$PINS_PATH")/lib" -llogger -lstr -lallocator;
if [ $? -ne 0 ]; then
  fail "count.c did not compile.";
fi;

# The first two processors that this script may use.
usable=();
number=0;
last=$(getconf _NPROCESSORS_CONF);
while [[ "${#usable[@]}" -lt 2 && "$number" -lt "$last" ]]; do
  if taskset -c "$number" true 2> /dev/null; then
    usable+=("$number");
  fi;
  number=$((number + 1));
done;
if [ "${#usable[@]}" -lt 2 ]; then
  fail 'this check needs a computer with two processors.';
fi;
check_count "${usable[0]}" 1;
check_count "${usable[0]},${usable[1]}" 2;
check_count "0-$((last - 1))" '';
echo 'The library counts the processors as the system does.';
