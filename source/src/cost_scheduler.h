#ifndef MYDUMPER_COST_SCHEDULER_H
#define MYDUMPER_COST_SCHEDULER_H
#include <glib.h>
typedef struct { gpointer payload; guint64 cost; gint64 queued_at; } cost_job;
GQueue *cost_scheduler_new(void);
void cost_scheduler_push(GQueue *q, gpointer payload, guint64 cost);
cost_job *cost_scheduler_pop(GQueue *q, guint64 aging_ns);
void cost_scheduler_free(GQueue *q);
#endif
