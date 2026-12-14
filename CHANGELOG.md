# Changelog

## Final local acceptance

- Added the integrated MyLoader schema/data/index/post dependency DAG with
  ready checks, critical-path ordering, and failure blocking.
- Fixed the cost scheduler selected-node lifetime bug.
- Validated final build-kyle binaries against an isolated MySQL 8.0.46 instance
  with 300100 rows at 2/4/8 threads.
- Added runtime evidence for trace output, adaptive throttling, manifest
  rejection, and unknown-commit retry blocking.

## Local delivery

- Integrated cost/aging scheduling into the real chunk-builder selection path.
- Built MyDumper and MyLoader from a clean user-owned build directory.
- Ran the complete 31-test CTest suite successfully.
- Documented local artifact locations and reproducibility commands.
