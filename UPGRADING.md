# Upgrading libparallel

What a program has to change for each new major version of libparallel, with the newest first.

## From version 1 to version 2

The compiler finds each of these places:

| Version 1 | Version 2 |
|---|---|
| `PARALLEL_COMPLETE` | `PARALLEL_OK` |
| `PARALLEL_FAILED` | `PARALLEL_JOB_FAILED` |
| `PARALLEL_REFUSED` | `PARALLEL_BAD_ARGUMENT`, `PARALLEL_NO_MEMORY` or `PARALLEL_NO_LOCK`. A program that doesn't ask for the reason compares with the other two: `status != PARALLEL_OK && status != PARALLEL_JOB_FAILED` |

The compiler finds nothing here:

- **A run without a report** is no refusal any more. With `NULL` in the place of the report, the
  items are done, and you get only the status.
- **The statuses have a header of their own,** `parallel_status_codes.h`. `parallel.h` includes it, so
  copy both when you install the library by hand.
