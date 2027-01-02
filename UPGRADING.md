# Upgrading libparallel

What a program has to change for each new major version of libparallel, with the newest first.

## From version 3 to version 4

**The library needs libstr** from this version on. The [README](README.md#requirements) says how to
get it. A program that is linked with the static libraries takes `libstr.a` too, in front of
`liballocator.a`.

`struct parallel_report` has one more field, so compile your program again with the new header.

**The context is the last argument of each function that you give to a request,** as in the other
libraries of this family. The compiler finds each of these places:

| | Version 3 | Version 4 |
|---|---|---|
| `.job` | `int job(void *context, size_t item, void *workspace)` | `int job(size_t item, void *workspace, void *context)` |
| `.block_job` | `int block_job(void *context, size_t first_item, size_t item_count, void *workspace)` | `int block_job(size_t first_item, size_t item_count, void *workspace, void *context)` |
| `.item_done` | `void item_done(void *context, size_t done_count)` | `void item_done(size_t done_count, void *context)` |

An old compiler only warns of them. Look at each of these warnings: an item would be read from a
pointer. `.create_workspace` has the context alone, and stays as it is.

The compiler finds nothing here:

- **`.destroy_workspace` has its two arguments in the other order too.** Both are a `void *`, so a
  function in the old order compiles without a warning, and takes the context for the workspace: it
  would free the context. Search your program for `destroy_workspace`, and change each function that
  stands there:

  | | Code |
  |---|---|
  | Version 3 | `void destroy_workspace(void *context, void *workspace)` |
  | Version 4 | `void destroy_workspace(void *workspace, void *context)` |

- **`failed_item` is `SIZE_MAX` when no job failed,** and not 0, because 0 is an item too. Look at
  each place that reads `failed_item` without the status before it:

  | | Code |
  |---|---|
  | Version 3 | `if (report.failed_item != 0) {`, which has never seen that item 0 failed |
  | Version 4 | `if (report.failed_item != SIZE_MAX) {`, or `if (status == PARALLEL_JOB_FAILED) {` |

- **The report says why a run didn't go well,** and the log doesn't any more. Look at a program that
  sends the log to the screen or to a file for this reason:

  | | Code |
  |---|---|
  | Version 3 | `logger_add_stream(stderr, LOGGER_ERROR, LOGGER_SHORT);` at the start, and then `fprintf(stderr, "Error: %s\n", parallel_status_text(status));` |
  | Version 4 | `fprintf(stderr, "Error: %s.\n", report.error_text);` |

  The log still has two warnings: a run goes on with fewer threads than it may have, and the system
  doesn't say how many processors there are.
- **The sentence of `PARALLEL_BAD_ARGUMENT`** doesn't name the log any more. This matters only to a
  program that compares it.

## From version 2 to version 3

`struct parallel_request` has three new fields at its end, so it is larger. Compile your program
again with the new header. A request with the names of its fields, `{.job = ...}`, stays as it is.

The compiler finds nothing here:

- **A request that is filled line by line** has to begin with zeros:
  `struct parallel_request request = {0};`. Without them, the new fields can have any value, as each
  other field that you leave out.

This is new, and can make your program shorter:

- **`.workspaces`, `.workspace_size` and `.workspace_count`** take an array of workspaces that your
  program keeps. So a `.create_workspace` that only hands out the places of an array can go, and its
  `.destroy_workspace` with it.

## From version 1 to version 2

The compiler finds each of these places:

| Version 1 | Version 2 |
|---|---|
| `PARALLEL_COMPLETE` | `PARALLEL_OK` |
| `PARALLEL_FAILED` | `PARALLEL_JOB_FAILED` |
| `PARALLEL_REFUSED` | `PARALLEL_BAD_ARGUMENT`, `PARALLEL_NO_MEMORY`, `PARALLEL_NO_WORKSPACE` or `PARALLEL_NO_LOCK`. A program that doesn't ask for the reason compares with the other two: `status != PARALLEL_OK && status != PARALLEL_JOB_FAILED` |
| a job with the number of its worker: `int job(void *context, size_t item, size_t worker)` | a job with its workspace: `int job(void *context, size_t item, void *workspace)` |
| a list of workspaces in the context, and `list[worker]` in the job | `.create_workspace` and `.destroy_workspace` in the request, and the argument `workspace` in the job |

An old compiler only warns of a job with the wrong arguments. Look at each of these warnings: the
number of the worker would be read from a pointer.

The compiler finds nothing here:

- **A limit of 0 workers** was refused. It has the name `PARALLEL_ALL_PROCESSORS` now, and takes as
  many workers as the program has processors. So a request without `.worker_limit` is right.
- **`parallel_count_processors()` keeps its number.** It read the files of Linux at each call. Now
  the first call reads them, and a program that changes its processors later sets a limit of its own.
- **A run without a report** is no refusal any more. With `NULL` in the place of the report, the
  items are done, and you get only the status.
- **The statuses have a header of their own,** `parallel_status_codes.h`. `parallel.h` includes it, so
  copy both when you install the library by hand.

These are new, and can make your program shorter:

- **`.block_job` and `.block_size`** cut many small items into blocks.
- **`.item_done`** hears how many items are done.
