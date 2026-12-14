#include <glib.h>
#include "myloader/myloader_table.h"
#include "myloader_dag.h"
int main(void)
{
  struct db_table a = {0}, b = {0}, c = {0};
  myloader_dag_global_register(&a); myloader_dag_global_register(&b); myloader_dag_global_register(&c);
  g_assert_true(myloader_dag_global_add_dependency(&a, &b));
  g_assert_true(myloader_dag_global_add_dependency(&b, &c));
  g_assert_false(myloader_dag_global_add_dependency(&c, &a));
  g_assert_false(myloader_dag_global_ready(&b));
  myloader_dag_global_complete(&a);
  g_assert_true(myloader_dag_global_ready(&b));
  g_assert_cmpuint(myloader_dag_global_priority(&a), >, 0);
  myloader_dag_global_fail(&b);
  g_assert_false(myloader_dag_global_ready(&c));
  return 0;
}
