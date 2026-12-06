# Quota Window Simulator

Before replacing first-in, first-out dispatch in a shared worker pool, replay a finite workload and measure who would wait longer. This offline C++17 CLI runs the **same** synthetic jobs under FIFO and a tenant-aware heuristic, printing overall and per-tenant wait percentiles as CSV.

## Try it

Use a C++17 compiler and Make. No dependencies or network access.

```sh
make demo
make test
./quota-window-sim examples/burst.csv 2 fair
```

The demo has six long jobs queued together, two short interactive jobs arriving just after, and one operations job arriving later. With two workers, the interactive tenant's p95 wait goes from **29 to 11 ticks**, while the batch tenant's p95 rises from **20 to 24**. Use the tenant rows to see who pays for the improvement; an aggregate percentile alone hides that tradeoff. See [all demo results](examples/expected.csv).

## Simulate your own synthetic window

```sh
./quota-window-sim window.csv 4 compare > report.csv
```

| Input column | Meaning |
| --- | --- |
| `arrival` | Nonnegative arrival tick |
| `tenant` | Workload group; letters, digits, hyphens, underscores, and dots |
| `job` | Unique identifier in the trace; same character rules as tenant |
| `duration` | Positive service time in ticks |

Use the exact header `arrival,tenant,job,duration` and unquoted fields. Rows may be unsorted. Equal arrival times retain their input order. Scale ticks to your sample (milliseconds, seconds, etc.) consistently. The tool accepts up to 100,000 jobs, 100,000 workers, and 1,000,000,000 ticks per arrival or duration. A malformed trace exits with status 2 rather than reporting partial data.

## Dispatch model

- **FIFO** starts the oldest ready job. Ties follow input order.
- **Fair** picks a tenant by fewest running jobs, then fewest jobs started so far in this run, then its oldest ready job. Jobs within a tenant remain FIFO.
- Each job needs one worker and is never preempted. Completions release workers before new dispatch at the same tick. Both policies drain remaining work after the last arrival.
- Wait is start minus arrival, not elapsed time to finish. p50 and p95 use nearest rank. `last_finish` is the absolute tick of the last completion for that row.

This is a comparison heuristic, not a guaranteed share, hard quota, or production scheduler. Different job durations can favor short jobs in the secondary ranking. There are no retries, worker outages, deadlines, or priorities; model those separately if they dominate your workload.
