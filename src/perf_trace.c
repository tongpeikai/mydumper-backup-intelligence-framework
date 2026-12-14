#include "perf_trace.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef struct
{
  guint64 token;
  guint64 task;
  guint64 chunk;
  guint64 start;
  guint64 duration;
  guint worker;
  trace_stage stage;
  gchar object[96];
  gboolean completed;
} trace_event;

static GMutex trace_lock;
static GHashTable *trace_index;
static trace_event *trace_events;
static guint trace_capacity;
static guint trace_count;
static guint64 trace_next_token;
static guint64 trace_dropped;
static guint64 trace_unfinished;
static gboolean trace_on;
static gchar *trace_output;

static guint64 trace_clock_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (guint64) ts.tv_sec * G_GUINT64_CONSTANT(1000000000) + ts.tv_nsec;
}

static void trace_json_string(FILE *file, const gchar *value)
{
  const guchar *p = (const guchar *) (value ? value : "");
  fputc('"', file);
  for (; *p; p++)
  {
    switch (*p)
    {
      case '"': fputs("\\\"", file); break;
      case '\\': fputs("\\\\", file); break;
      case '\n': fputs("\\n", file); break;
      case '\r': fputs("\\r", file); break;
      case '\t': fputs("\\t", file); break;
      default:
        if (*p < 0x20) fprintf(file, "\\u%04x", *p);
        else fputc(*p, file);
    }
  }
  fputc('"', file);
}

static void trace_exit_handler(void)
{
  if (trace_on) trace_shutdown(trace_output);
}

void trace_init(gboolean enabled, guint capacity)
{
  g_mutex_lock(&trace_lock);
  g_free(trace_events);
  g_free(trace_output);
  if (trace_index) g_hash_table_destroy(trace_index);
  trace_capacity = capacity ? capacity : 4096;
  trace_events = g_new0(trace_event, trace_capacity);
  trace_index = g_hash_table_new(g_direct_hash, g_direct_equal);
  trace_count = 0;
  trace_next_token = 1;
  trace_dropped = 0;
  trace_unfinished = 0;
  trace_on = enabled;
  trace_output = g_strdup(g_getenv("MYDUMPER_TRACE_FILE") ?
                          g_getenv("MYDUMPER_TRACE_FILE") :
                          (g_getenv("MYLOADER_TRACE_FILE") ?
                           g_getenv("MYLOADER_TRACE_FILE") : "trace.json"));
  if (trace_on) atexit(trace_exit_handler);
  g_mutex_unlock(&trace_lock);
}

gboolean trace_enabled(void) { return trace_on; }

guint64 trace_begin(trace_stage stage, guint64 task_id, guint worker_id,
                    const gchar *object, guint64 chunk_id)
{
  if (!trace_on) return 0;
  g_mutex_lock(&trace_lock);
  guint64 token = trace_next_token++;
  if (trace_count == trace_capacity)
  {
    trace_dropped++;
    g_mutex_unlock(&trace_lock);
    return token;
  }
  trace_event *event = &trace_events[trace_count];
  event->token = token;
  event->task = task_id;
  event->worker = worker_id;
  event->chunk = chunk_id;
  event->stage = stage;
  event->start = trace_clock_ns();
  event->completed = FALSE;
  g_strlcpy(event->object, object ? object : "", sizeof(event->object));
  /* Store index + 1: GHashTable uses NULL to mean "not found", so index 0
   * must remain distinguishable from a missing token. */
  g_hash_table_insert(trace_index, GUINT_TO_POINTER((gsize) token),
                      GUINT_TO_POINTER((gsize) trace_count + 1));
  trace_count++;
  trace_unfinished++;
  g_mutex_unlock(&trace_lock);
  return token;
}

void trace_end(guint64 token)
{
  if (!trace_on || !token) return;
  g_mutex_lock(&trace_lock);
  gpointer value = g_hash_table_lookup(trace_index,
                                       GUINT_TO_POINTER((gsize) token));
  if (value)
  {
    gsize index = GPOINTER_TO_SIZE(value) - 1;
    if (index >= trace_count)
    {
      g_mutex_unlock(&trace_lock);
      return;
    }
    trace_event *event = &trace_events[index];
    if (!event->completed)
    {
      event->duration = trace_clock_ns() - event->start;
      event->completed = TRUE;
      trace_unfinished--;
    }
  }
  g_mutex_unlock(&trace_lock);
}

static gint compare_duration(gconstpointer left, gconstpointer right)
{
  const guint64 a = *(const guint64 *) left;
  const guint64 b = *(const guint64 *) right;
  return a < b ? -1 : (a > b ? 1 : 0);
}

static guint64 trace_percentile(GArray *durations, gdouble fraction)
{
  if (!durations->len) return 0;
  guint index = (guint) (fraction * (durations->len - 1));
  return g_array_index(durations, guint64, index);
}

void trace_shutdown(const gchar *path)
{
  if (!path) return;
  g_mutex_lock(&trace_lock);
  FILE *file = fopen(path, "w");
  if (!file)
  {
    g_mutex_unlock(&trace_lock);
    return;
  }
  GArray *durations = g_array_new(FALSE, FALSE, sizeof(guint64));
  guint64 stage_total[TRACE_STAGE_COUNT] = {0};
  guint64 stage_count[TRACE_STAGE_COUNT] = {0};
  for (guint i = 0; i < trace_count; i++)
  {
    trace_event *event = &trace_events[i];
    if (!event->completed) continue;
    g_array_append_val(durations, event->duration);
    stage_total[event->stage] += event->duration;
    stage_count[event->stage]++;
  }
  g_array_sort(durations, compare_duration);
  fprintf(file, "{\"version\":2,\"dropped\":%" G_GUINT64_FORMAT
                ",\"unfinished\":%" G_GUINT64_FORMAT ",\"percentiles_ns\":{"
                "\"p50\":%" G_GUINT64_FORMAT ",\"p95\":%" G_GUINT64_FORMAT
                ",\"p99\":%" G_GUINT64_FORMAT "},\"stage_totals_ns\":{",
          trace_dropped, trace_unfinished, trace_percentile(durations, 0.50),
          trace_percentile(durations, 0.95), trace_percentile(durations, 0.99));
  for (guint stage = 0; stage < TRACE_STAGE_COUNT; stage++)
    fprintf(file, "%s\"%u\":{\"count\":%u,\"total_ns\":%" G_GUINT64_FORMAT "}",
            stage ? "," : "", stage, (guint) stage_count[stage],
            stage_total[stage]);
  fputs("},\"events\":[", file);
  for (guint i = 0; i < trace_count; i++)
  {
    trace_event *event = &trace_events[i];
    fprintf(file, "%s{\"token\":%" G_GUINT64_FORMAT
                  ",\"stage\":%d,\"task\":%" G_GUINT64_FORMAT
                  ",\"worker\":%u,\"chunk\":%" G_GUINT64_FORMAT
                  ",\"duration_ns\":%" G_GUINT64_FORMAT
                  ",\"complete\":%s,\"object\":",
            i ? "," : "", event->token, event->stage, event->task,
            event->worker, event->chunk, event->duration,
            event->completed ? "true" : "false");
    trace_json_string(file, event->object);
    fputc('}', file);
  }
  fputs("]}\n", file);
  fclose(file);
  g_array_free(durations, TRUE);
  g_mutex_unlock(&trace_lock);
}
