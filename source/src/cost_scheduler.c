#include "cost_scheduler.h"
#include <time.h>
static gint64 mono_ns(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);return (gint64)ts.tv_sec*G_GINT64_CONSTANT(1000000000)+ts.tv_nsec;}
GQueue *cost_scheduler_new(void){return g_queue_new();}
void cost_scheduler_push(GQueue *q,gpointer payload,guint64 cost){cost_job *j=g_new0(cost_job,1);j->payload=payload;j->cost=cost;j->queued_at=mono_ns();g_queue_push_tail(q,j);}
cost_job *cost_scheduler_pop(GQueue *q,guint64 aging_ns){if(!q||g_queue_is_empty(q))return NULL;GList *best=q->head;gint64 now=mono_ns();for(GList *it=q->head;it;it=it->next){cost_job *a=it->data,*b=best->data;guint64 ae=(guint64)(now-a->queued_at)/(aging_ns?aging_ns:1000000);guint64 be=(guint64)(now-b->queued_at)/(aging_ns?aging_ns:1000000);if(a->cost>ae && a->cost-ae < (b->cost>be?b->cost-be:0))best=it;}cost_job *selected=best->data;g_queue_delete_link(q,best);return selected;}
void cost_scheduler_free(GQueue *q){while(q&&!g_queue_is_empty(q))g_free(g_queue_pop_head(q));g_queue_free(q);}
