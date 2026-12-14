#include "task_state.h"
#include <stdio.h>
#include <unistd.h>
static GMutex state_lock;
static FILE *state_file;
static GHashTable *states;
static void state_value_free(gpointer p) { g_free(p); }
gboolean task_state_open(const gchar *directory) { gchar *p=g_build_filename(directory,".restore-state.log",NULL); g_mutex_lock(&state_lock); states=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,state_value_free); state_file=fopen(p,"a+"); g_free(p); if(state_file){ char line[1200],id[1024]; int s,e; rewind(state_file); while(fgets(line,sizeof(line),state_file)){ if(line[0]=='#') continue; if(sscanf(line,"%1023s%d%d",id,&s,&e)==3){ int *v=g_new(int,1); *v=(s<<8)|e; g_hash_table_replace(states,g_strdup(id),v); } } fseek(state_file,0,SEEK_END); setvbuf(state_file,NULL,_IOLBF,0); fprintf(state_file,"# version=1\n"); } g_mutex_unlock(&state_lock); return state_file!=NULL; }
gboolean task_state_transition(const gchar *task_id, task_state state, task_error_class error_class) { if(!task_id)return FALSE; g_mutex_lock(&state_lock); if(!state_file){g_mutex_unlock(&state_lock);return FALSE;} fprintf(state_file,"%s\t%d\t%d\n",task_id,state,error_class); fflush(state_file); fsync(fileno(state_file)); int *v=g_new(int,1); *v=(state<<8)|error_class; g_hash_table_replace(states,g_strdup(task_id),v); g_mutex_unlock(&state_lock); return TRUE; }
gboolean task_state_is_safe_to_retry(const gchar *task_id) { gboolean safe=TRUE; g_mutex_lock(&state_lock); int *v=states ? g_hash_table_lookup(states,task_id) : NULL; if(v){ task_state s=(task_state)(*v>>8); task_error_class e=(task_error_class)(*v&255); safe=(s==TASK_PENDING || (s==TASK_FAILED && e==TASK_RETRYABLE)); } g_mutex_unlock(&state_lock); return safe; }
void task_state_close(void) { g_mutex_lock(&state_lock); if(state_file){fclose(state_file);state_file=NULL;} g_mutex_unlock(&state_lock); }
