#ifndef MYDUMPER_BACKUP_MANIFEST_H
#define MYDUMPER_BACKUP_MANIFEST_H
#include <glib.h>
gboolean backup_manifest_write(const gchar *directory);
gboolean backup_manifest_verify(const gchar *directory, gchar **error_message);
#endif
