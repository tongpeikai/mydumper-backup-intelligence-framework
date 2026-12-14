# Changelog

## Local delivery

- Integrated cost/aging scheduling into the real chunk-builder selection path.
- Built MyDumper and MyLoader from a clean user-owned build directory.
- Ran the complete 31-test CTest suite successfully.
- Documented local artifact locations and reproducibility commands.

## 1.1.0

- Hardened trace JSON, indexed token completion, bounded memory, unfinished-event and percentile diagnostics.
- Corrected cost scheduling aging, tie-breaking and queue removal safety.
- Added explicit table restore DAG cycle checks, dependency readiness, critical-path priority and failure blocking.
- Hardened manifest validation and task-state persistence error handling.
- Added the `framework_specialized` CTest covering trace, scheduler, DAG, manifest and state-machine behavior.
- Normalized the repository to a buildable source-root layout and added GitHub Actions CI.

## 1.2.0

- Fixed first-event trace completion by storing hash indexes as index-plus-one.
- Hardened restore state transitions: new tasks are allowed, RUNNING persistence is required before work, failures propagate, and SUCCEEDED is recorded only after confirmed job success and journal persistence.
- Hardened manifest commits with unique temporary files and strict bidirectional file-set verification.
- Added feature labels for trace, throttling, scheduling, restore DAG, manifest and task-state coverage.
- Reworked final acceptance to use an explicit build directory, private temporary workspace, timing, SHA-256 binaries and CSV/JSON output.
