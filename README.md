# libparallel

| **Language** | **Coverage** |
|---|---|
| ![C11](.github/language.svg) | [![coverage](.github/coverage.svg)](https://github.com/adrian-tech-enthusiast/libparallel/actions/workflows/unit-tests.yml) |

A C library to run one job for many items on several threads. You give it a function and the number
of items, and it calls the function once for each of them, or for each block of them. Its threads
are those of C11.

## Features

- **One function:** no pool to create, no queue to fill, and nothing to clean up.
- **Every core stays busy:** a worker that is ready takes the next item, so long and short items
  mix well.
- **Small items come in blocks:** a job can take many of them at once, and the library cuts them.
- **The same results for every number of workers,** as long as a job uses only its item.
- **It says how far it is:** a function of yours hears after each item how many are done, with one
  call at a time.
- **The same failure too:** when several jobs fail, the report always names the lowest item, and
  each item below it is done.
- **A workspace for each worker,** which needs no lock. It is a place in a list of yours. Or two
  functions of yours make it before the first job, and free it after the last one.
- **It goes on with fewer threads** when the system gives no more, and with none at all. The log has
  a warning then.
- **One worker starts no thread.** So you can look for a mistake in your job as in any other code.
- **It takes all processors** that your program may use, when you set no limit. It counts them right
  also when the program was started with `taskset`.

## Requirements

You need a C compiler and a C library that have the threads of C11 in `<threads.h>`, such as `gcc`
or `clang` with glibc 2.34 or later. Ubuntu 22.04 and Debian 12 have it, and every later
version of them. These libraries come first:

| Library | Version | What it does here |
|---|---|---|
| [liballocator](https://github.com/adrian-tech-enthusiast/liballocator#installation) | [4.2.2](https://github.com/adrian-tech-enthusiast/liballocator/releases/tag/v4.2.2) or later | gives the memory for the list of workers, and lets your program replace where it comes from |
| [liblogger](https://github.com/adrian-tech-enthusiast/liblogger#installation) | [3.0.1](https://github.com/adrian-tech-enthusiast/liblogger/releases/tag/v3.0.1) or later | says when a run goes on with fewer threads |
| [libstr](https://github.com/adrian-tech-enthusiast/libstr#installation) | [6.7.0](https://github.com/adrian-tech-enthusiast/libstr/releases/tag/v6.7.0) or later | writes the sentence that says why a run didn't go well |

The build also needs these two, which are only headers. `.github/build.sh` fetches them. A program
that uses libparallel doesn't need them:

| Library | Version | What it does here |
|---|---|---|
| [libnum](https://github.com/adrian-tech-enthusiast/libnum#installation) | [2.2.0](https://github.com/adrian-tech-enthusiast/libnum/releases/tag/v2.2.0) or later | counts the blocks, and gives the smaller one of two numbers; liballocator is built with it too |
| [libutf8](https://github.com/adrian-tech-enthusiast/libutf8#installation) | [1.1.1](https://github.com/adrian-tech-enthusiast/libutf8/releases/tag/v1.1.1) or later | liblogger and libstr are built with it |

Only the tests need [libtest](https://github.com/adrian-tech-enthusiast/libtest), and
`.github/build.sh` fetches it.

## Installation

The newest version is on the [releases
page](https://github.com/adrian-tech-enthusiast/libparallel/releases). After the first three
libraries above, these commands install version 4.0.0:

1. Download the library and its headers:

   ```bash
   VERSION=v4.0.0
   sudo curl -fL https://github.com/adrian-tech-enthusiast/libparallel/releases/download/$VERSION/libparallel.so.4 -o /usr/local/lib/libparallel.so.4
   sudo ln -sf libparallel.so.4 /usr/local/lib/libparallel.so
   for header in parallel parallel_status_codes; do
     sudo curl -fL https://raw.githubusercontent.com/adrian-tech-enthusiast/libparallel/$VERSION/include/$header.h -o /usr/local/include/$header.h
   done
   ```

2. Tell the system where it is. The second command prints the path when it is found:

   ```bash
   sudo ldconfig
   ldconfig -p | grep libparallel.so
   ```

To put the library into your program instead, take `libparallel.a` from the same release: the
section [Compiling](#compiling) has the command. To build the library yourself, clone the
repository, run `.github/build.sh`, and then `sudo .github/build.sh install`, which writes to
`/usr/local`, or to the folder in `PREFIX`.

## Usage

### Example: count in blocks

To look at one number takes less than a microsecond, so each job takes a block of them. Each block
has its own place for its result. So no job needs a lock, and the sum is the same for every number
of workers. After each quarter, the program says how far it is.

```c
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <parallel.h>

#define NUMBER_COUNT 1000000
#define BLOCK_SIZE 10000

// Count the primes of one block of numbers. Each block has its own place in the array.
static int count_primes(void *context, size_t first_item, size_t item_count, void *workspace) {
  int *counts = context;
  (void)workspace;
  for (size_t number = first_item; number < first_item + item_count; number++) {
    bool is_prime = (number >= 2);
    for (size_t i = 2; i * i <= number && is_prime; i++) {
      is_prime = (number % i != 0);
    }
    counts[first_item / BLOCK_SIZE] += is_prime ? 1 : 0;
  }
  return 0;
}

// Print a line after each quarter of the numbers. There is one call at a time.
static void show_progress(void *context, size_t done_count) {
  (void)context;
  if (done_count % (NUMBER_COUNT / 4) == 0) {
    printf("%zu of %d numbers are done.\n", done_count, NUMBER_COUNT);
  }
}

int main(void) {
  static int counts[NUMBER_COUNT / BLOCK_SIZE];
  const struct parallel_request request = {
    .block_job = count_primes,
    .block_size = BLOCK_SIZE,
    .context = counts,
    .item_count = NUMBER_COUNT,
    .worker_limit = PARALLEL_ALL_PROCESSORS,
    .item_done = show_progress,
  };
  struct parallel_report report;
  enum parallel_status status = parallel_run(&request, &report);
  if (status != PARALLEL_OK) {
    fprintf(stderr, "Error: the numbers could not be counted: %s.\n", report.error_text);
    return EXIT_FAILURE;
  }

  int sum = 0;
  for (size_t i = 0; i < NUMBER_COUNT / BLOCK_SIZE; i++) {
    sum += counts[i];
  }
  printf("%d primes below 1,000,000.\n", sum);
  return EXIT_SUCCESS;
}
```

It prints:

```text
250000 of 1000000 numbers are done.
500000 of 1000000 numbers are done.
750000 of 1000000 numbers are done.
1000000 of 1000000 numbers are done.
78498 primes below 1,000,000.
```

### Example: the first item that fails

A job that returns another number than 0 has failed. Here, the texts 2 and 4 are wrong. The report
names text 2 each time, also when another worker is ready with text 4 before.

```c
#include <stdio.h>
#include <stdlib.h>
#include <parallel.h>

#define TEXT_COUNT 6

// Fail with 1 when a text is empty, and with 2 when it is no whole number.
static int check_text(void *context, size_t item, void *workspace) {
  const char *const *texts = context;
  (void)workspace;
  char *end = NULL;
  (void)strtol(texts[item], &end, 10);
  if (end == texts[item]) {
    return 1;
  }
  return (*end == '\0') ? 0 : 2;
}

int main(void) {
  const char *texts[TEXT_COUNT] = {"12", "7", "3x", "40", "", "5"};
  const struct parallel_request request = {
    .job = check_text,
    .context = texts,
    .item_count = TEXT_COUNT,
    .worker_limit = 4,
  };
  struct parallel_report report;
  enum parallel_status status = parallel_run(&request, &report);
  if (status == PARALLEL_JOB_FAILED) {
    printf("Text %zu is wrong, for the reason %d.\n", report.failed_item, report.failed_status);
  } else if (status != PARALLEL_OK) {
    fprintf(stderr, "Error: the texts could not be checked: %s.\n", report.error_text);
    return EXIT_FAILURE;
  } else {
    printf("Every text is a number.\n");
  }
  return EXIT_SUCCESS;
}
```

It prints:

```text
Text 2 is wrong, for the reason 2.
```

### Example: a workspace for each worker

How many steps does a number need to come to 1, when an even one is halved, and an odd one is
multiplied by 3 and gets 1 more? Each worker counts in an array of its own, without a lock. At the
end, these arrays are added up one after the other.

```c
#include <stdio.h>
#include <stdlib.h>
#include <parallel.h>

#define NUMBER_COUNT 100000
#define STEP_LIMIT 400

// How many numbers need how many steps.
struct step_counts {
  size_t counts[STEP_LIMIT];
};

// Make the counts of one worker.
static void* create_counts(void *context) {
  (void)context;
  return calloc(1, sizeof(struct step_counts));
}

// Add the counts of one worker to those of the program.
static void destroy_counts(void *context, void *workspace) {
  struct step_counts *all = context;
  struct step_counts *own = workspace;
  for (size_t i = 0; i < STEP_LIMIT; i++) {
    all->counts[i] += own->counts[i];
  }
  free(own);
}

// Count the steps of one number. Fail when they are too many for the array.
static int count_steps(void *context, size_t item, void *workspace) {
  struct step_counts *own = workspace;
  (void)context;
  size_t number = item + 1;
  size_t step_count = 0;
  while (number != 1 && step_count < STEP_LIMIT) {
    number = (number % 2 == 0) ? number / 2 : (3 * number) + 1;
    step_count++;
  }
  if (step_count == STEP_LIMIT) {
    return 1;
  }
  own->counts[step_count]++;
  return 0;
}

int main(void) {
  static struct step_counts all;
  const struct parallel_request request = {
    .job = count_steps,
    .context = &all,
    .item_count = NUMBER_COUNT,
    .worker_limit = 4,
    .create_workspace = create_counts,
    .destroy_workspace = destroy_counts,
  };
  struct parallel_report report;
  enum parallel_status status = parallel_run(&request, &report);
  if (status != PARALLEL_OK) {
    fprintf(stderr, "Error: the numbers could not be counted: %s.\n", report.error_text);
    return EXIT_FAILURE;
  }

  size_t best = 0;
  for (size_t i = 1; i < STEP_LIMIT; i++) {
    best = (all.counts[i] > all.counts[best]) ? i : best;
  }
  printf("%zu steps are the most common: %zu numbers need them.\n", best, all.counts[best]);
  return EXIT_SUCCESS;
}
```

It prints:

```text
71 steps are the most common: 1467 numbers need them.
```

### Example: a list of workspaces for several runs

Each run looks at the next 10,000 numbers, until the program has found 10,000 primes. Each worker
counts in its place of the array, and goes on with it in the next run. The library neither clears
the places nor frees them.

```c
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <parallel.h>

#define WORKER_COUNT 4
#define RUN_SIZE 10000
#define WANTED_COUNT 10000

// The primes that one worker has found in all runs.
struct finds {
  size_t count;
};

// Count a number when it is a prime.
static int count_prime(void *context, size_t item, void *workspace) {
  const size_t *first_number = context;
  struct finds *own = workspace;
  size_t number = *first_number + item;
  bool is_prime = (number >= 2);
  for (size_t i = 2; i * i <= number && is_prime; i++) {
    is_prime = (number % i != 0);
  }
  own->count += is_prime ? 1 : 0;
  return 0;
}

int main(void) {
  struct finds finds[WORKER_COUNT] = {{0}};
  size_t first_number = 0;
  size_t sum = 0;
  while (sum < WANTED_COUNT) {
    const struct parallel_request request = {
      .job = count_prime,
      .context = &first_number,
      .item_count = RUN_SIZE,
      .workspaces = finds,
      .workspace_size = sizeof(finds[0]),
      .workspace_count = WORKER_COUNT,
    };
    struct parallel_report report;
    enum parallel_status status = parallel_run(&request, &report);
    if (status != PARALLEL_OK) {
      fprintf(stderr, "Error: the numbers could not be counted: %s.\n", report.error_text);
      return EXIT_FAILURE;
    }
    first_number += RUN_SIZE;
    sum = 0;
    for (size_t i = 0; i < WORKER_COUNT; i++) {
      sum += finds[i].count;
    }
  }
  printf("There are %zu primes below %zu.\n", sum, first_number);
  return EXIT_SUCCESS;
}
```

It prints:

```text
There are 10453 primes below 110000.
```

### Good to know

- **How a run ends:**

  | Status | What it means |
  |---|---|
  | `PARALLEL_OK` | each item is done |
  | `PARALLEL_JOB_FAILED` | a job failed: `failed_item` and `failed_status` say which one, and what it returned |
  | `PARALLEL_BAD_ARGUMENT` | the request is wrong: it has no job or both, a block size that doesn't fit to its job, only one of the two functions for the workspaces, a list of workspaces together with these functions or without its size and its count, more than `PTRDIFF_MAX` items, or a limit of more than 1,024 workers |
  | `PARALLEL_NO_MEMORY` | there is no memory for the list of workers |
  | `PARALLEL_NO_WORKSPACE` | `.create_workspace` gave no workspace for one of the workers |
  | `PARALLEL_NO_LOCK` | the system gives no lock for the items |

  After the last four, no job was started.
- **The report says the reason:** `error_text` names the field of the request that is wrong, with
  its number, or the item that failed: "worker_limit is 2000, and 1024 is the most", or "the job of
  item 2 gave the number 7". It is empty after `PARALLEL_OK`. `parallel_status_text()` has a
  sentence for each status, without these details.
- **Without a failure, `failed_item` is `SIZE_MAX`:** 0 is an item too.
- **Two warnings go to the log,** because the run goes on and no status tells them: it has fewer
  workers than it may have, which can take many times as long, or the system doesn't say how many
  processors there are. The log is that of
  [liblogger](https://github.com/adrian-tech-enthusiast/liblogger), and it is silent until you name
  a place for it, such as with `logger_add_stream(stderr, LOGGER_WARNING, LOGGER_SHORT)` at the
  start of your program. The program is linked with `-llogger` then.
- **The report may be left out:** with `NULL` in its place, you get only the status.
- **How many workers?** For work that only calculates, leave `.worker_limit` out, or write
  `PARALLEL_ALL_PROCESSORS`. Then there are as many workers as processors that your program may use,
  and at most 1,024: a program that was started with `taskset -c 0-3` gets 4. A limit on the time,
  such as `--cpus` of Docker, doesn't count.
- **The processors are counted once,** at the first run that asks for them. A program that changes
  its processors later, such as with `sched_setaffinity()`, sets a limit of its own. Only a number
  that could be read is kept: after a failure, the next run asks again.
- **Where this number comes from:** C11 has no function for it, so the library reads two files of
  Linux. `/proc/thread-self/status` has the processors that the thread may use, and
  `/sys/devices/system/cpu/online` has those that are switched on. On another system the number is
  1, and the log has one warning.
- **After a failure,** no further item starts, and the jobs that are running come to their end. Each
  item below `failed_item` is done, and went well. Of those above it, some can be done.
- **For small items, take blocks:** `.block_job` and `.block_size` stand in the place of `.job`. A
  block job gets its first item and how many there are. The last block has what is left. When a
  block fails, `failed_item` is its first item.
- **To show the progress,** give a function in `.item_done`. It gets how many items are done: 1, 2,
  3 and so on, or the whole block more each time. There is one call at a time. The calls come from
  different threads. The other workers wait for it, so a function that takes long slows down the
  run. And it must not wait for another worker itself: the run would never end.
- **What several jobs share** while they run needs the atomic types of C11, or a lock. Their results
  can be read without one when `parallel_run()` has returned.
- **The workspaces of the two functions** are made one after the other before the first job, by the
  thread that calls `parallel_run()`. It frees them after the last job, also when one has failed.
  There are never more than items or blocks: 3 items need 3 at most.
- **To keep the workspaces for several runs,** give the request a list of them: an array in
  `.workspaces`, the bytes of one place in `.workspace_size`, and the number of places in
  `.workspace_count`. Clear them before the first run, and free them yourself.
- **A list can be shorter than the limit:** there are never more workers than places. So the list
  alone says how many there may be, when you leave `.worker_limit` out.
- **Write rarely into a small workspace,** such as once at the end of a job. A processor takes 64
  bytes of memory at a time, so two workers that write again and again into places side by side slow
  each other down: with 8 workers and places of 8 bytes, such a job took several times as long.
- **A result must not depend on the worker:** which one gets which item is different each time. So
  the workspaces can add up whole numbers, but a sum of fractions could be rounded in another way.
- **A job ends by returning,** and never with `thrd_exit()` or `longjmp()`.
- **A large array belongs in a workspace:** the stack of a thread can be small.
- **`errno` belongs to each thread.** A job that fails keeps its reason in the context.
- **Several threads may each have a run** at the same time, when the allocator of your program
  allows it: each run asks for its memory on the thread that calls it. An arena or a pool of
  liballocator is for one thread at a time.
- **A job may start a run of its own.** That multiplies the threads: 8 workers with 8 each are 64.
- **To start the workers takes time,** and a run ends them again. These are the times of a whole run
  with 1,000 items that do nothing, as the median of 5,001 runs on a busy computer with 16 cores:

  | Workers | Time |
  |---|---|
  | 1 | 0.01 ms |
  | 4 | 0.06 ms |
  | 16 | 0.23 ms |

  So a run is worth it when its items take some milliseconds together. When a single item takes less
  than a microsecond, let each job do a block of them.

### Compiling

Save an example as `my_program.c`, and link it with the library:

```bash
gcc -o my_program my_program.c -lparallel
```

With the static libraries, the program needs none of them when it runs. Each one stands before
those that it calls:

```bash
gcc -o my_program my_program.c libparallel.a liblogger.a libstr.a liballocator.a
```

## API

[`include/parallel.h`](include/parallel.h) describes everything but the statuses, which stand in
[`include/parallel_status_codes.h`](include/parallel_status_codes.h). The first one includes the
second one:

| Name | What it is |
|---|---|
| `parallel_run()` | runs a job once for each item or block of items, and waits for the end |
| `parallel_count_processors()` | counts the processors that the program may use, and keeps the number |
| `parallel_job_function` | the type of your job for one item |
| `parallel_block_job_function` | the type of your job for a block of items |
| `parallel_create_workspace_function` | the type of your function that makes a workspace |
| `parallel_destroy_workspace_function` | the type of your function that frees it |
| `parallel_done_function` | the type of your function that hears how many items are done |
| `struct parallel_request` | what to do: the job, its context, the number of items, the size of a block, how many workers there may be, the two functions for their workspaces or a list of them, and the one that hears how many items are done |
| `struct parallel_report` | how it went: the number of workers, the item that failed, and a sentence with the reason |
| `enum parallel_status` | how the run ended |
| `parallel_status_text()` | the sentence for a status |
| `PARALLEL_ERROR_TEXT_SIZE` | the room for this sentence, 192 bytes |
| `PARALLEL_MOST_WORKERS` | the most workers of a run, 1,024 |
| `PARALLEL_ALL_PROCESSORS` | the limit for as many workers as processors, 0 |

[UPGRADING.md](UPGRADING.md) says what a program has to change for each new major version.

## How it is built

Six files in `src/` share the work. `parallel.c` calls `request.c`, `items.c`, `workers.c` and
`processors.c`, and the last one stands alone:

| File | What it does |
|---|---|
| `parallel.c` | starts the workers, waits for them, and writes the report |
| `request.c` | looks for a mistake in the request, and writes the sentence about it |
| `workers.c` | makes the list of the workers, each one with its workspace |
| `items.c` | hands out the items in their order, counts those that are done, and keeps the lowest one that failed |
| `processors.c` | reads the two files of Linux, and counts the processors that both name |
| `parallel_status_codes.c` | has the sentence for each status |

So this happens in `parallel_run()` with 100 items and 4 workers: `parallel.c` lets `request.c` look
at the request, gets the list of the four workers from `workers.c`, and starts three threads. The
calling thread is the first worker, and works too. Each worker asks `items.c` for an item, calls
your job with it, and comes back for the next one. With a block job, it asks for the next block.
When a job fails, `items.c` keeps the item, and has none for anybody after that. When all workers
are done, `parallel.c` takes the failure from `items.c`, if there is one. Then `workers.c` gives the
workspaces back, and the run is over.

An item is taken under a lock, which also asks for a failure. Without it, a worker could have item 5
in its hand, and leave it out because item 6 has just failed. The report would then name item 6,
although item 5 fails too.

## Contributing

Bug reports and pull requests are welcome.

1. Fork the repository, and create a branch for your change.
2. Make the change with a test for it, and run `.github/build.sh`, which builds the library and runs
   the tests.
3. Open a pull request that says what you changed and why.

What you send in comes under Apache-2.0 too, as section 5 of the license says.

## License

[Apache License 2.0](LICENSE), from version 1.3.0 on. You may use, change and pass on the library,
also in a program that is closed or sold. The license, the copyright lines and [NOTICE](NOTICE) have
to stay with it, and a file that you change has to say so. The versions before stay under the GNU
General Public License v3.0.

To credit the library, name it with its author and its address:

> libparallel by Adrián Morelos,
> https://github.com/adrian-tech-enthusiast/libparallel

[CITATION.cff](CITATION.cff) has the same for a program that writes a list of references.

## Contact

Mr. Adrián Morelos, <adrian.tech.enthusiast@gmail.com>
