# MyDumper Backup Reliability & Intelligence Framework

This local delivery integrates the existing tracing, adaptive throttling,
manifest, task-state, and cost-scheduling work into the MyDumper/MyLoader
source tree.

## Core implementation

- `mydumper_chunks.c` reorders the shared table work list through
  `cost_scheduler` before every selection pass. The scheduler uses remaining
  chunk estimates (with row-count fallback), gives undefined tables priority,
  and applies aging. The existing list removal and chunk mutex boundaries
  remain responsible for uniqueness and snapshot safety.
- MyLoader already invokes task state transitions around loader jobs and runs
  manifest verification before restore. These paths are retained and built in
  the same binaries.
- Manifest verification rejects missing, truncated, size-mismatched, hash-
  mismatched, absolute, and traversal entries.

## Build and verification

```sh
cmake -S . -B build-kyle -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-kyle -j2
ctest --test-dir build-kyle --output-on-failure
```

The completed local run built both executables and passed all 31 CTest cases.
Existing MySQL integration artifacts are retained under
`/home/kyle/mydumper-audit/results` (2/4/8 thread dump/load logs and content
verification files). They are not replaced by synthetic benchmark data.

## Runtime flow

```text
metadata -> table list -> cost/aging order -> chunk selection
                                      -> GAsyncQueue -> dump workers
backup files -> MANIFEST.sha256 -> preflight -> schema -> data -> index/post
                                      -> task state / retry decision
```

## Known limits

The current local acceptance run records existing MySQL integration artifacts;
the database credentials and service topology are intentionally not copied
into this repository. No remote release or GitHub push was performed.

## Final build-kyle acceptance

An isolated MySQL 8.0.46 instance was started with its own datadir, socket and
port 13306. The final binaries loaded 300100 rows at 2, 4 and 8 threads.
Counts, `CHECKSUM TABLE`, and index counts matched in every target database:

```text
threads  dump       load       rows       checksum       indexes
2        0:00.11    0:00.89    300100     555771402      2
4        0:00.11    0:00.75    300100     555771402      2
8        0:00.14    0:00.73    300100     555771402      2
```

The final binary hashes are recorded in `results/final-build-kyle/binaries.sha256`.
The improved build also emitted dump and restore trace JSON, logged DAG ready /
dispatch decisions, increased throttle time under injected `Threads_running`
load, and blocked an injected unknown-commit task before creating its target
table. The reproducible evidence is under `results/final-build-kyle/`.
