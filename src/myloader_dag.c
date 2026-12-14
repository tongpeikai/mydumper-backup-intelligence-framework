#include "myloader_dag.h"

#include "myloader/myloader.h"
#include "myloader/myloader_table.h"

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
