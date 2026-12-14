#include "task_state.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static GMutex state_lock;
static FILE *state_file;
static GHashTable *states;
static gboolean state_corrupt;

static void state_value_free(gpointer value)
{
  g_free(value);
}

static gboolean persist_line(const gchar *line)
{
  if (fputs(line, state_file) == EOF)
    return FALSE;
  if (fflush(state_file) != 0)
    return FALSE;
  if (fsync(fileno(state_file)) != 0)
    return FALSE;
  return TRUE;
}

gboolean task_state_open(const gchar *directory)
{
  gchar *path = g_build_filename(directory, ".restore-state.log", NULL);
  g_mutex_lock(&state_lock);
  if (states) g_hash_table_destroy(states);
  states = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, state_value_free);
  state_corrupt = FALSE;
  state_file = fopen(path, "a+");
  g_free(path);
  if (!state_file)
  {
    g_mutex_unlock(&state_lock);
    return FALSE;
  }

  char line[1200];
  char task_id[1024];
  int state;
  int error_class;
  rewind(state_file);
  while (fgets(line, sizeof(line), state_file))
  {
    if (line[0] == '#') continue;
    if (sscanf(line, "%1023s%d%d", task_id, &state, &error_class) != 3 ||
        state < TASK_PENDING || state > TASK_UNKNOWN_COMMIT ||
        error_class < TASK_RETRYABLE || error_class > TASK_COMMIT_UNCERTAIN)
    {
      state_corrupt = TRUE;
      continue;
    }
    int *value = g_new(int, 1);
    *value = (state << 8) | error_class;
    g_hash_table_replace(states, g_strdup(task_id), value);
  }
  fseek(state_file, 0, SEEK_END);
  setvbuf(state_file, NULL, _IOLBF, 0);
  if (!persist_line("# version=2\n"))
  {
    fclose(state_file);
    state_file = NULL;
  }
  g_mutex_unlock(&state_lock);
  return state_file != NULL && !state_corrupt;
}

gboolean task_state_transition(const gchar *task_id, task_state state,
                               task_error_class error_class)
{
  if (!task_id || !*task_id || strchr(task_id, '\n') || strchr(task_id, '\t'))
    return FALSE;
  g_mutex_lock(&state_lock);
  if (!state_file || state_corrupt || state < TASK_PENDING ||
      state > TASK_UNKNOWN_COMMIT || error_class < TASK_RETRYABLE ||
      error_class > TASK_COMMIT_UNCERTAIN)
  {
    g_mutex_unlock(&state_lock);
    return FALSE;
  }
  gchar *line = g_strdup_printf("%s\t%d\t%d\n", task_id, state, error_class);
  gboolean ok = persist_line(line);
  g_free(line);
  if (ok)
  {
    int *value = g_new(int, 1);
    *value = (state << 8) | error_class;
    g_hash_table_replace(states, g_strdup(task_id), value);
  }
  else
  {
    state_corrupt = TRUE;
  }
  g_mutex_unlock(&state_lock);
  return ok;
}

gboolean task_state_is_safe_to_retry(const gchar *task_id)
{
  gboolean safe = FALSE;
  g_mutex_lock(&state_lock);
  int *value = states ? g_hash_table_lookup(states, task_id) : NULL;
  if (!state_corrupt)
  {
    /* A task absent from the journal is a new task and may run once. */
    if (!value)
    {
      safe = TRUE;
      g_mutex_unlock(&state_lock);
      return safe;
    }
    task_state state = (task_state) (*value >> 8);
    task_error_class error_class = (task_error_class) (*value & 0xff);
    safe = state == TASK_PENDING ||
           (state == TASK_FAILED && error_class == TASK_RETRYABLE);
  }
  g_mutex_unlock(&state_lock);
  return safe;
}

void task_state_close(void)
{
  g_mutex_lock(&state_lock);
  if (state_file)
  {
    fflush(state_file);
    fclose(state_file);
    state_file = NULL;
  }
  if (states)
  {
    g_hash_table_destroy(states);
    states = NULL;
  }
  g_mutex_unlock(&state_lock);
}
