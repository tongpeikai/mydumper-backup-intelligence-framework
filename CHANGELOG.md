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
