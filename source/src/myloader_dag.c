#include "myloader_dag.h"
#include "myloader/myloader_table.h"
#include "myloader/myloader.h"

void myloader_dag_init(struct db_table *dbt)
{
  dbt->dag_dependencies = DAG_SCHEMA | DAG_DATA | DAG_INDEX | DAG_POST;
  dbt->dag_critical_path = (guint64) dbt->count + 1;
  dbt->dag_failed = FALSE;
  dbt->dag_blocked = FALSE;
}

void myloader_dag_refresh(struct db_table *dbt)
{
  if (dbt->schema_state >= CREATED) dbt->dag_dependencies &= ~DAG_SCHEMA;
  if (dbt->schema_state >= DATA_DONE) dbt->dag_dependencies &= ~DAG_DATA;
  if (dbt->schema_state >= ALL_DONE) dbt->dag_dependencies = 0;
  dbt->dag_critical_path = (guint64) dbt->count * 100 +
                            ((dbt->dag_dependencies & DAG_INDEX) ? 1000 : 0) +
                            ((dbt->dag_dependencies & DAG_POST) ? 100 : 0);
}

gboolean myloader_dag_ready(struct db_table *dbt)
{
  myloader_dag_refresh(dbt);
  return !dbt->dag_failed && !dbt->dag_blocked &&
         (dbt->dag_dependencies & DAG_SCHEMA) == 0 &&
         (dbt->dag_dependencies & DAG_DATA) != 0;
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

gint myloader_dag_compare(gconstpointer a, gconstpointer b, gpointer unused)
{
  (void) unused;
  struct db_table *aa = (struct db_table *) a;
  struct db_table *bb = (struct db_table *) b;
  guint64 pa = myloader_dag_priority(aa), pb = myloader_dag_priority(bb);
  return pa == pb ? 0 : (pa > pb ? -1 : 1);
}
