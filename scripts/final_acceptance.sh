#!/bin/bash
set -euo pipefail
: "${MYSQL_HOST:=127.0.0.1}"
: "${MYSQL_PORT:=13306}"
: "${MYSQL_USER:?set MYSQL_USER}"
: "${MYSQL_PWD:?set MYSQL_PWD}"
: "${SOURCE_DB:=audit_src}"
root="$(cd "$(dirname "$0")/.." && pwd)"
build="${BUILD_DIR:-$root/build-v12}"
work="${WORKDIR:-$(mktemp -d /tmp/mydumper-final-repro.XXXXXX)}"
case "$work" in /tmp/mydumper-final-repro.*) ;; *) echo "WORKDIR must be a private /tmp directory" >&2; exit 2;; esac
mkdir -p "$work"
result_dir="${RESULT_DIR:-$root/results/v12}"
mkdir -p "$result_dir"
trap 'rm -rf -- "$work"' EXIT
printf 'threads,dump_seconds,load_seconds,rows,checksum,sha256_mydumper,sha256_myloader\n' > "$result_dir/summary.csv"
mysql_query() {
  MYSQL_PWD="$MYSQL_PWD" mysql --protocol=tcp -h "$MYSQL_HOST" -P "$MYSQL_PORT" -u "$MYSQL_USER" --batch --skip-column-names "$@"
}
db_rows() {
  local db="$1" total=0 table count
  while IFS= read -r table; do
    count=$(mysql_query -e "SELECT COUNT(*) FROM $db.$table")
    total=$((total + count))
  done < <(mysql_query -e "SELECT TABLE_NAME FROM information_schema.TABLES WHERE TABLE_SCHEMA='$db' AND TABLE_TYPE='BASE TABLE' ORDER BY TABLE_NAME")
  printf '%s' "$total"
}
db_checksum() {
  local db="$1"
  MYSQL_PWD="$MYSQL_PWD" mysqldump --protocol=tcp -h "$MYSQL_HOST" -P "$MYSQL_PORT" -u "$MYSQL_USER" --no-create-info --skip-triggers --compact --order-by-primary "$db" | sha256sum | awk '{print $1}'
}
for t in 2 4 8; do
  mysql_query -e "DROP DATABASE IF EXISTS audit_final$t"
  start=$(date +%s.%N)
  "$build/mydumper" -h "$MYSQL_HOST" -P "$MYSQL_PORT" -u "$MYSQL_USER" -B "$SOURCE_DB" -o "$work/dump_t$t" -t "$t" -r 10000 -c gzip
  dump_end=$(date +%s.%N)
  "$build/myloader" -h "$MYSQL_HOST" -P "$MYSQL_PORT" -u "$MYSQL_USER" -d "$work/dump_t$t" -B "$SOURCE_DB:audit_final$t" -t "$t"
  load_end=$(date +%s.%N)
  source_rows=$(db_rows "$SOURCE_DB")
  target_rows=$(db_rows "audit_final$t")
  source_checksum=$(db_checksum "$SOURCE_DB")
  target_checksum=$(db_checksum "audit_final$t")
  if [ "$source_rows" != "$target_rows" ] || [ "$source_checksum" != "$target_checksum" ]; then
    echo "content verification failed for $t threads" >&2
    exit 1
  fi
  dump_s=$(awk -v a="$start" -v b="$dump_end" 'BEGIN{printf "%.6f",b-a}')
  load_s=$(awk -v a="$dump_end" -v b="$load_end" 'BEGIN{printf "%.6f",b-a}')
  sha1=$(sha256sum "$build/mydumper" | awk '{print $1}')
  sha2=$(sha256sum "$build/myloader" | awk '{print $1}')
  printf '%s,%s,%s,%s,%s,%s,%s\n' "$t" "$dump_s" "$load_s" "$target_rows" "$target_checksum" "$sha1" "$sha2" >> "$result_dir/summary.csv"
done
printf '{"version":"1.3.0","result_csv":"%s/summary.csv","threads":[2,4,8]}\n' "$result_dir" > "$result_dir/summary.json"
echo "results in $result_dir"
