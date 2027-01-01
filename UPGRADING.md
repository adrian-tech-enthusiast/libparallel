# Upgrading libparallel

What a program has to change for each new major version of libparallel, with the newest first.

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
