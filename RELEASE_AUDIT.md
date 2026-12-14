# Release audit

## Verified

- Chunk scheduling now calls `cost_scheduler` from the real chunk-builder path.
- Manifest preflight is invoked before MyLoader restore and now accepts the
  relative names written by the generator while rejecting absolute/traversal,
  hash/size mismatch, and `complete=0` manifests.
- Task state now replays the last state per task and blocks unknown-commit,
  fatal, running, and succeeded tasks from unsafe retry. Loader workers honor
  the decision and record failed versus succeeded restore jobs.
- MyDumper and MyLoader build successfully; all 31 registered CTest cases pass.
- Isolated manifest probe: valid manifest accepted; tampered and incomplete
  manifests rejected.

## Final acceptance evidence

- The 31 registered tests are the existing upstream regression/unit suite; the
  new runtime evidence is recorded separately under `results/final-build-kyle`.
- An isolated MySQL 8.0.46 instance on port 13306 was used. Final `build-kyle`
  binaries processed 300100 rows at 2/4/8 threads with matching row counts,
  checksums (555771402), and two indexes in every target.
- MyLoader now has an explicit table phase DAG: schema -> data -> index ->
  post, dependency masks, ready checks, critical-path priority queueing, and
  failure/unsafe-retry blocking. Runtime logs contain ready/dispatch decisions.
- Fault injection blocked an unknown-commit data task with exit 1 and no target
  table. Manifest tamper/incomplete probes rejected both cases. Trace JSON was
  produced for dump and restore, and a real Threads_running load caused the
  adaptive throttle to increase to 10000 microseconds.
