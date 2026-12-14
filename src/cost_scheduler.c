#include "cost_scheduler.h"

#include <time.h>

static gint64 monotonic_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (gint64) ts.tv_sec * G_GINT64_CONSTANT(1000000000) + ts.tv_nsec;
}

GQueue *cost_scheduler_new(void)
{
  return g_queue_new();
}

void cost_scheduler_push(GQueue *queue, gpointer payload, guint64 cost)
{
  cost_job *job = g_new0(cost_job, 1);
  job->payload = payload;
  job->cost = cost;
  job->queued_at = monotonic_ns();
  g_queue_push_tail(queue, job);
}

cost_job *cost_scheduler_pop(GQueue *queue, guint64 aging_ns)
{
  if (!queue || g_queue_is_empty(queue))
    return NULL;

  const guint64 aging_unit = aging_ns ? aging_ns : G_GUINT64_CONSTANT(1000000);
  const gint64 now = monotonic_ns();
  GList *best_link = queue->head;
  cost_job *best = best_link->data;
  guint64 best_effective = best->cost;

  for (GList *link = queue->head; link; link = link->next)
  {
    cost_job *candidate = link->data;
    guint64 waited = candidate->queued_at < now ?
                     (guint64) (now - candidate->queued_at) / aging_unit : 0;
    guint64 effective = candidate->cost > waited ? candidate->cost - waited : 0;
    if (effective < best_effective ||
        (effective == best_effective && candidate->queued_at < best->queued_at))
    {
      best_link = link;
      best = candidate;
      best_effective = effective;
    }
  }

  g_queue_delete_link(queue, best_link);
  return best;
}

void cost_scheduler_free(GQueue *queue)
{
  if (!queue)
    return;
  while (!g_queue_is_empty(queue))
    g_free(g_queue_pop_head(queue));
  g_queue_free(queue);
}
