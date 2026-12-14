#include "myloader_dag.h"

#include "myloader/myloader.h"
#include "myloader/myloader_table.h"

typedef struct {
  struct db_table *table;
  GPtrArray *children;
  guint indegree;
  guint64 cost;
  gboolean complete;
  gboolean failed;
} global_node;

static GHashTable *global_nodes;
static GMutex global_mutex;

static global_node *global_get(struct db_table *dbt)
{
  if (!global_nodes)
    global_nodes = g_hash_table_new(g_direct_hash, g_direct_equal);
  global_node *node = g_hash_table_lookup(global_nodes, dbt);
  if (!node)
  {
    node = g_new0(global_node, 1);
    node->table = dbt;
    node->children = g_ptr_array_new();
    node->cost = dbt->count ? dbt->count : 1;
    g_hash_table_insert(global_nodes, dbt, node);
  }
  return node;
}

static gboolean global_reaches(global_node *from, global_node *target,
                               GHashTable *seen)
{
  if (from == target)
    return TRUE;
  if (g_hash_table_contains(seen, from))
    return FALSE;
  g_hash_table_add(seen, from);
  for (guint i = 0; i < from->children->len; i++)
    if (global_reaches(g_ptr_array_index(from->children, i), target, seen))
      return TRUE;
  return FALSE;
}

void myloader_dag_global_register(struct db_table *dbt)
{
  if (!dbt)
    return;
  g_mutex_lock(&global_mutex);
  global_get(dbt);
  g_mutex_unlock(&global_mutex);
}

gboolean myloader_dag_global_add_dependency(struct db_table *parent,
                                            struct db_table *child)
{
  if (!parent || !child || parent == child)
    return FALSE;
  g_mutex_lock(&global_mutex);
  global_node *p = global_get(parent), *c = global_get(child);
  GHashTable *seen = g_hash_table_new(g_direct_hash, g_direct_equal);
  gboolean ok = !global_reaches(c, p, seen) &&
                !g_ptr_array_find(p->children, c, NULL);
  if (ok)
  {
    g_ptr_array_add(p->children, c);
    c->indegree++;
  }
  g_hash_table_destroy(seen);
  g_mutex_unlock(&global_mutex);
  return ok;
}

gboolean myloader_dag_global_ready(struct db_table *dbt)
{
  g_mutex_lock(&global_mutex);
  global_node *node = global_get(dbt);
  gboolean ready = !node->failed && !node->complete && node->indegree == 0;
  g_mutex_unlock(&global_mutex);
  return ready;
}

static guint64 global_path(global_node *node, GHashTable *seen)
{
  if (g_hash_table_contains(seen, node))
    return 0;
  g_hash_table_add(seen, node);
  guint64 tail = 0;
  for (guint i = 0; i < node->children->len; i++)
  {
    guint64 path = global_path(g_ptr_array_index(node->children, i), seen);
    if (path > tail)
      tail = path;
  }
  g_hash_table_remove(seen, node);
  return node->cost + tail;
}

guint64 myloader_dag_global_priority(struct db_table *dbt)
{
  g_mutex_lock(&global_mutex);
  GHashTable *seen = g_hash_table_new(g_direct_hash, g_direct_equal);
  guint64 result = global_path(global_get(dbt), seen);
  g_hash_table_destroy(seen);
  g_mutex_unlock(&global_mutex);
  return result;
}

void myloader_dag_global_complete(struct db_table *dbt)
{
  g_mutex_lock(&global_mutex);
  global_node *node = global_get(dbt);
  node->complete = TRUE;
  for (guint i = 0; i < node->children->len; i++)
  {
    global_node *child = g_ptr_array_index(node->children, i);
    if (child->indegree)
      child->indegree--;
  }
  g_mutex_unlock(&global_mutex);
}

void myloader_dag_global_fail(struct db_table *dbt)
{
  g_mutex_lock(&global_mutex);
  global_node *node = global_get(dbt);
  node->failed = TRUE;
  for (guint i = 0; i < node->children->len; i++)
    ((global_node *) g_ptr_array_index(node->children, i))->failed = TRUE;
  g_mutex_unlock(&global_mutex);
}

static gboolean dag_reaches(const struct db_table *dbt, guint current, guint target,
                            guint visited)
{
  if (current == target) return TRUE;
  if (visited & (1u << current)) return FALSE;
  visited |= 1u << current;
  guint edges = dbt->dag_edges[current];
  for (guint next = 0; next < 4; next++)
    if ((edges & (1u << next)) && dag_reaches(dbt, next, target, visited))
      return TRUE;
  return FALSE;
}

gboolean myloader_dag_add_edge(struct db_table *dbt, guint from, guint to)
{
  if (from >= 4 || to >= 4 || from == to || dag_reaches(dbt, to, from, 0))
    return FALSE;
  if (!(dbt->dag_edges[from] & (1u << to)))
  {
    dbt->dag_edges[from] |= 1u << to;
    dbt->dag_indegree[to]++;
  }
  return TRUE;
}

static guint phase_bit(guint phase)
{
  return 1u << phase;
}

static guint phase_cost(const struct db_table *dbt, guint phase)
{
  if (phase == 1) return dbt->count ? dbt->count : 1;
  if (phase == 2) return dbt->indexes && dbt->indexes->len ? 10 : 1;
  if (phase == 3) return dbt->constraints && dbt->constraints->len ? 5 : 1;
  return 1;
}

static guint64 critical_path_from(const struct db_table *dbt, guint phase, guint visited)
{
  if (visited & phase_bit(phase)) return 0;
  visited |= phase_bit(phase);
  guint64 tail = 0;
  for (guint next = 0; next < 4; next++)
    if (dbt->dag_edges[phase] & phase_bit(next))
    {
      guint64 candidate = critical_path_from(dbt, next, visited);
      if (candidate > tail) tail = candidate;
    }
  return phase_cost(dbt, phase) + tail;
}

void myloader_dag_init(struct db_table *dbt)
{
  dbt->dag_dependencies = DAG_SCHEMA | DAG_DATA | DAG_INDEX | DAG_POST;
  dbt->dag_critical_path = 0;
  dbt->dag_failed = FALSE;
  dbt->dag_blocked = FALSE;
  dbt->dag_completed = 0;
  for (guint i = 0; i < 4; i++)
  {
    dbt->dag_edges[i] = 0;
    dbt->dag_indegree[i] = 0;
  }
  myloader_dag_add_edge(dbt, 0, 1);
  myloader_dag_add_edge(dbt, 1, 2);
  myloader_dag_add_edge(dbt, 2, 3);
}

void myloader_dag_refresh(struct db_table *dbt)
{
  guint completed = 0;
  if (dbt->schema_state >= CREATED) completed |= DAG_SCHEMA;
  if (dbt->schema_state >= DATA_DONE) completed |= DAG_DATA;
  if (dbt->schema_state >= ALL_DONE) completed |= DAG_INDEX | DAG_POST;
  dbt->dag_completed = completed;
  dbt->dag_dependencies = 0;
  for (guint phase = 0; phase < 4; phase++)
  {
    if (completed & phase_bit(phase)) continue;
    for (guint parent = 0; parent < 4; parent++)
      if ((dbt->dag_edges[parent] & phase_bit(phase)) &&
          !(completed & phase_bit(parent)))
        dbt->dag_dependencies |= phase_bit(phase);
  }
  dbt->dag_critical_path = critical_path_from(dbt, 1, completed);
}

gboolean myloader_dag_ready(struct db_table *dbt)
{
  myloader_dag_refresh(dbt);
  return !dbt->dag_failed && !dbt->dag_blocked &&
         (dbt->dag_completed & DAG_SCHEMA) &&
         !(dbt->dag_completed & DAG_DATA) &&
         !(dbt->dag_dependencies & DAG_DATA);
}

guint64 myloader_dag_priority(struct db_table *dbt)
{
  myloader_dag_refresh(dbt);
  return dbt->dag_critical_path;
}

void myloader_dag_fail(struct db_table *dbt)
{
  dbt->dag_failed = TRUE;
  dbt->dag_blocked = TRUE;
  dbt->dag_dependencies = DAG_SCHEMA | DAG_DATA | DAG_INDEX | DAG_POST;
}

gboolean myloader_dag_blocked(struct db_table *dbt)
{
  return dbt->dag_failed || dbt->dag_blocked;
}

gint myloader_dag_compare(gconstpointer left, gconstpointer right, gpointer unused)
{
  (void) unused;
  const struct db_table *a = left;
  const struct db_table *b = right;
  guint64 pa = myloader_dag_priority((struct db_table *) a);
  guint64 pb = myloader_dag_priority((struct db_table *) b);
  return pa == pb ? 0 : (pa > pb ? -1 : 1);
}
