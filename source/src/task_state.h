#ifndef MYDUMPER_TASK_STATE_H
#define MYDUMPER_TASK_STATE_H
#include <glib.h>
typedef enum { TASK_PENDING, TASK_RUNNING, TASK_SUCCEEDED, TASK_FAILED, TASK_UNKNOWN_COMMIT } task_state;
typedef enum { TASK_RETRYABLE, TASK_FATAL, TASK_COMMIT_UNCERTAIN } task_error_class;
gboolean task_state_open(const gchar *directory);
gboolean task_state_transition(const gchar *task_id, task_state state, task_error_class error_class);
gboolean task_state_is_safe_to_retry(const gchar *task_id);
void task_state_close(void);
#endif
