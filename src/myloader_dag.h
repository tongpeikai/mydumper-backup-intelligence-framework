#ifndef MYLOADER_DAG_H
#define MYLOADER_DAG_H
#include <glib.h>
struct db_table;
void myloader_dag_init(struct db_table *dbt);
void myloader_dag_global_register(struct db_table *dbt);
gboolean myloader_dag_global_add_dependency(struct db_table *parent,
                                            struct db_table *child);
void myloader_dag_global_complete(struct db_table *dbt);
gboolean myloader_dag_global_ready(struct db_table *dbt);
guint64 myloader_dag_global_priority(struct db_table *dbt);
void myloader_dag_global_fail(struct db_table *dbt);
gboolean myloader_dag_add_edge(struct db_table *dbt, guint from, guint to);
void myloader_dag_refresh(struct db_table *dbt);
gboolean myloader_dag_ready(struct db_table *dbt);
guint64 myloader_dag_priority(struct db_table *dbt);
void myloader_dag_fail(struct db_table *dbt);
gboolean myloader_dag_blocked(struct db_table *dbt);
gint myloader_dag_compare(gconstpointer a, gconstpointer b, gpointer unused);
#endif
