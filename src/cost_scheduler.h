#ifndef MYDUMPER_COST_SCHEDULER_H
#define MYDUMPER_COST_SCHEDULER_H
#include <glib.h>
typedef struct cost_scheduler cost_scheduler;
typedef struct { gpointer payload; guint64 cost; guint64 predicted_cost; gint64 queued_at; guint64 sequence; } cost_job;
cost_scheduler *cost_scheduler_new(void);
void cost_scheduler_push(cost_scheduler *scheduler, gpointer payload, guint64 cost);
cost_job *cost_scheduler_pop(cost_scheduler *scheduler, guint64 aging_ns);
void cost_scheduler_feedback(cost_scheduler *scheduler, gpointer payload, guint64 observed_cost);
gboolean cost_scheduler_has_jobs(cost_scheduler *scheduler);
void cost_scheduler_free(cost_scheduler *scheduler);
#endif
