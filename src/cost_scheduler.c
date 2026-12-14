#include "cost_scheduler.h"
#include <time.h>

struct cost_scheduler { GPtrArray *heap; GHashTable *models; GMutex mutex; guint64 sequence; };
static gint64 now_ns(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (gint64)ts.tv_sec * G_GINT64_CONSTANT(1000000000) + ts.tv_nsec; }
static guint64 score(const cost_job *j, guint64 aging, gint64 now) {
  guint64 waited = j->queued_at < now ? (guint64)(now - j->queued_at) : 0;
  guint64 age = waited / (aging ? aging : G_GUINT64_CONSTANT(1000000));
  guint64 cost = j->predicted_cost ? j->predicted_cost : j->cost;
  return cost > age ? cost - age : 0;
}
static gboolean before(const cost_job *a, const cost_job *b, guint64 aging, gint64 now) {
  guint64 sa = score(a, aging, now), sb = score(b, aging, now);
  return sa < sb || (sa == sb && a->sequence < b->sequence);
}
static void swap_jobs(GPtrArray *h, guint a, guint b) { gpointer x=h->pdata[a]; h->pdata[a]=h->pdata[b]; h->pdata[b]=x; }
static void sift_up(cost_scheduler *s, guint i) {
  while (i) { guint p=(i-1)/2; if (!before(s->heap->pdata[i],s->heap->pdata[p],G_GUINT64_CONSTANT(1000000000),now_ns())) break; swap_jobs(s->heap,i,p); i=p; }
}
static void sift_down(cost_scheduler *s, guint i, guint64 aging) {
  for (;;) { guint b=i,l=i*2+1,r=l+1; gint64 n=now_ns();
    if (l<s->heap->len && before(s->heap->pdata[l],s->heap->pdata[b],aging,n)) b=l;
    if (r<s->heap->len && before(s->heap->pdata[r],s->heap->pdata[b],aging,n)) b=r;
    if (b == i)
      break;
    swap_jobs(s->heap, i, b);
    i = b;
  }
}
cost_scheduler *cost_scheduler_new(void) {
  cost_scheduler *s=g_new0(cost_scheduler,1); s->heap=g_ptr_array_new();
  s->models=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,NULL); g_mutex_init(&s->mutex); return s;
}
void cost_scheduler_push(cost_scheduler *s, gpointer payload, guint64 cost) {
  if (!s)
    return;
  cost_job *j = g_new0(cost_job, 1);
  j->payload = payload;
  j->cost = cost ? cost : 1;
  j->queued_at = now_ns();
  g_mutex_lock(&s->mutex); j->predicted_cost=GPOINTER_TO_UINT(g_hash_table_lookup(s->models,payload));
  if (!j->predicted_cost)
    j->predicted_cost = j->cost;
  j->sequence = s->sequence++;
  g_ptr_array_add(s->heap, j);
  sift_up(s, s->heap->len - 1);
  g_mutex_unlock(&s->mutex);
}
cost_job *cost_scheduler_pop(cost_scheduler *s, guint64 aging) {
  if (!s)
    return NULL;
  g_mutex_lock(&s->mutex);
  if (!s->heap->len) {
    g_mutex_unlock(&s->mutex);
    return NULL;
  }
  cost_job *j=s->heap->pdata[0]; guint last=s->heap->len-1; if (last) s->heap->pdata[0]=s->heap->pdata[last];
  g_ptr_array_set_size(s->heap,last); if (last) sift_down(s,0,aging); g_mutex_unlock(&s->mutex); return j;
}
void cost_scheduler_feedback(cost_scheduler *s, gpointer payload, guint64 observed) {
  if (!s || !payload || !observed)
    return;
  g_mutex_lock(&s->mutex);
  guint old=GPOINTER_TO_UINT(g_hash_table_lookup(s->models,payload)); guint next=old?(old*3+(guint)observed)/4:(guint)observed;
  g_hash_table_replace(s->models,payload,GUINT_TO_POINTER(next?next:1)); g_mutex_unlock(&s->mutex);
}
gboolean cost_scheduler_has_jobs(cost_scheduler *s) {
  if (!s)
    return FALSE;
  g_mutex_lock(&s->mutex);
  gboolean result = s->heap->len != 0;
  g_mutex_unlock(&s->mutex);
  return result;
}
void cost_scheduler_free(cost_scheduler *s) {
  if (!s)
    return;
  g_mutex_lock(&s->mutex);
  for (guint i = 0; i < s->heap->len; i++)
    g_free(s->heap->pdata[i]);
  g_ptr_array_free(s->heap,TRUE); g_hash_table_destroy(s->models); g_mutex_unlock(&s->mutex); g_mutex_clear(&s->mutex); g_free(s);
}

