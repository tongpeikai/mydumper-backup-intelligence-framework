#ifndef MYDUMPER_PERF_TRACE_H
#define MYDUMPER_PERF_TRACE_H
#include <glib.h>
typedef enum { TRACE_QUEUE, TRACE_QUERY, TRACE_PROCESS, TRACE_COMPRESS, TRACE_WRITE, TRACE_RESTORE, TRACE_STAGE_COUNT } trace_stage;
void trace_init(gboolean enabled, guint capacity);
void trace_shutdown(const gchar *path);
guint64 trace_begin(trace_stage stage, guint64 task_id, guint worker_id, const gchar *object, guint64 chunk_id);
void trace_end(guint64 token);
gboolean trace_enabled(void);
#endif
