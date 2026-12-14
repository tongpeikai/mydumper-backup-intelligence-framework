#!/bin/bash
set -euo pipefail
: "${MYSQL_HOST:=127.0.0.1}"
: "${MYSQL_PORT:=13306}"
: "${MYSQL_USER:?set MYSQL_USER}"
: "${MYSQL_PWD:?set MYSQL_PWD}"
: "${SOURCE_DB:=audit_src}"
root="$(cd "$(dirname "$0")/.." && pwd)"
work="${WORKDIR:-/tmp/mydumper-final-repro}"
rm -rf "$work"; mkdir -p "$work"
for t in 2 4 8; do
  "$root/../bin/mydumper" -h "$MYSQL_HOST" -P "$MYSQL_PORT" -u "$MYSQL_USER" -B "$SOURCE_DB" -o "$work/dump_t$t" -t "$t" -r 10000 -c gzip
  "$root/../bin/myloader" -h "$MYSQL_HOST" -P "$MYSQL_PORT" -u "$MYSQL_USER" -d "$work/dump_t$t" -B "$SOURCE_DB:audit_final$t" -t "$t"
done
echo "results in $work"
