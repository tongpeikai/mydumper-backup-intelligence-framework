#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "perf_trace.h"
#include "cost_scheduler.h"
#include "backup_manifest.h"
#include "task_state.h"
#include "myloader/myloader_table.h"
#include "myloader_dag.h"

static void must(gboolean ok, const gchar *what) { if (!ok) g_error("specialized test failed: %s", what); }

int main(void) {
  gchar *dir = g_dir_make_tmp("mydumper-specialized-XXXXXX", NULL);
  must(dir != NULL, "temporary directory");
  gchar *payload = g_build_filename(dir, "payload.sql", NULL);
  g_file_set_contents(payload, "select \\\"quoted\\\";\n", -1, NULL);

  trace_init(TRUE, 8);
  guint64 token = trace_begin(TRACE_WRITE, 7, 2, "quoted\\\"name", 1);
  trace_end(token);
  trace_begin(TRACE_QUERY, 8, 2, "unfinished", 2);
  gchar *trace_path = g_build_filename(dir, "trace.json", NULL);
  trace_shutdown(trace_path);
  gchar *trace_json = NULL;
  gsize trace_len = 0;
  must(g_file_get_contents(trace_path, &trace_json, &trace_len, NULL), "trace output");
  must(strstr(trace_json, "quoted") != NULL && strstr(trace_json, "unfinished") != NULL,
       "escaped and unfinished events");
  g_free(trace_json);

  cost_scheduler *q = cost_scheduler_new();
  cost_scheduler_push(q, GINT_TO_POINTER(1), 100);
  cost_scheduler_push(q, GINT_TO_POINTER(2), 10);
  cost_job *job = cost_scheduler_pop(q, 0);
  must(job && job->payload == GINT_TO_POINTER(2), "cost priority");
  g_free(job);
  cost_scheduler_feedback(q, GINT_TO_POINTER(1), 2);
  cost_scheduler_push(q, GINT_TO_POINTER(1), 100);
  cost_scheduler_push(q, GINT_TO_POINTER(2), 10);
  job = cost_scheduler_pop(q, 0);
  must(job && job->payload == GINT_TO_POINTER(1), "online cost feedback");
  g_free(job);
  job = cost_scheduler_pop(q, 0);
  must(job && job->payload == GINT_TO_POINTER(2), "unique heap pop");
  g_free(job);
  cost_scheduler_free(q);

  must(backup_manifest_write(dir), "manifest write");
  gchar *error = NULL;
  must(backup_manifest_verify(dir, &error), error ? error : "manifest verify");
  g_free(error);
  gchar *manifest = g_build_filename(dir, "MANIFEST.sha256", NULL);
  g_file_set_contents(manifest, "complete=1\n999 deadbeef payload.sql\n", -1, NULL);
  must(!backup_manifest_verify(dir, &error), "manifest tamper rejection");
  g_free(error);

  must(task_state_open(dir), "state open");
  must(task_state_transition("safe", TASK_FAILED, TASK_RETRYABLE), "retryable state");
  must(task_state_is_safe_to_retry("safe"), "safe retry");
  must(task_state_transition("unknown", TASK_UNKNOWN_COMMIT, TASK_COMMIT_UNCERTAIN), "unknown commit");
  must(!task_state_is_safe_to_retry("unknown"), "unknown commit blocked");
  task_state_close();

  struct db_table table = {0};
  myloader_dag_init(&table);
  must(!myloader_dag_add_edge(&table, 3, 0), "DAG cycle rejection");
  must(myloader_dag_add_edge(&table, 0, 2), "DAG explicit edge");
  table.schema_state = CREATED;
  myloader_dag_refresh(&table);
  must(myloader_dag_ready(&table), "DAG ready phase");
  myloader_dag_fail(&table);
  must(myloader_dag_blocked(&table), "DAG failure propagation");

  g_remove(payload); g_remove(trace_path); g_remove(manifest); g_rmdir(dir);
  g_free(payload); g_free(trace_path); g_free(manifest); g_free(dir);
  puts("SPECIALIZED_TEST_PASS");
  return 0;
}
