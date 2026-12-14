#include "perf_trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
typedef struct { guint64 token, task, chunk, start, duration; guint worker; trace_stage stage; gchar object[96]; } trace_event;
static GMutex trace_lock;
static trace_event *trace_events;
static guint trace_capacity, trace_count;
static guint64 trace_next_token, trace_dropped;
static gboolean trace_on;
static gchar *trace_output;
static void trace_exit_handler(void) { if (trace_on) trace_shutdown(trace_output); }
static guint64 trace_clock_ns(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (guint64)ts.tv_sec * G_GUINT64_CONSTANT(1000000000) + ts.tv_nsec; }
void trace_init(gboolean enabled, guint capacity) { g_mutex_lock(&trace_lock); g_free(trace_events); g_free(trace_output); trace_capacity = capacity ? capacity : 4096; trace_events = g_new0(trace_event, trace_capacity); trace_count = 0; trace_dropped = 0; trace_next_token = 1; trace_on = enabled; trace_output = g_strdup(g_getenv("MYDUMPER_TRACE_FILE") ? g_getenv("MYDUMPER_TRACE_FILE") : (g_getenv("MYLOADER_TRACE_FILE") ? g_getenv("MYLOADER_TRACE_FILE") : "trace.json")); if (trace_on) atexit(trace_exit_handler); g_mutex_unlock(&trace_lock); }
gboolean trace_enabled(void) { return trace_on; }
guint64 trace_begin(trace_stage stage, guint64 task_id, guint worker_id, const gchar *object, guint64 chunk_id) { if (!trace_on) return 0; g_mutex_lock(&trace_lock); guint64 token = trace_next_token++; if (trace_count == trace_capacity) { trace_dropped++; g_mutex_unlock(&trace_lock); return token; } trace_event *e = &trace_events[trace_count++]; e->token = token; e->task = task_id; e->worker = worker_id; e->chunk = chunk_id; e->stage = stage; e->start = trace_clock_ns(); g_strlcpy(e->object, object ? object : "", sizeof(e->object)); g_mutex_unlock(&trace_lock); return token; }
void trace_end(guint64 token) { if (!trace_on || !token) return; guint64 end = trace_clock_ns(); g_mutex_lock(&trace_lock); for (guint i = 0; i < trace_count; i++) if (trace_events[i].token == token) { trace_events[i].duration = end - trace_events[i].start; break; } g_mutex_unlock(&trace_lock); }
void trace_shutdown(const gchar *path) { if (!path) return; g_mutex_lock(&trace_lock); FILE *f = fopen(path, "w"); if (f) { fprintf(f, "{\"version\":1,\"dropped\":%" G_GUINT64_FORMAT ",\"events\":[", trace_dropped); for (guint i = 0; i < trace_count; i++) { trace_event *e = &trace_events[i]; fprintf(f, "%s{\"token\":%" G_GUINT64_FORMAT ",\"stage\":%d,\"task\":%" G_GUINT64_FORMAT ",\"worker\":%u,\"chunk\":%" G_GUINT64_FORMAT ",\"object\":\"%s\",\"duration_ns\":%" G_GUINT64_FORMAT "}", i ? "," : "", e->token, e->stage, e->task, e->worker, e->chunk, e->object, e->duration); } fprintf(f, "]}\n"); fclose(f); } g_mutex_unlock(&trace_lock); }
