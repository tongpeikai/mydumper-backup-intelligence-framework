#include "backup_manifest.h"

#include <openssl/sha.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

static gboolean hash_file(const gchar *path, gchar digest[65], guint64 *size)
{
  FILE *file = fopen(path, "rb");
  if (!file) return FALSE;
  SHA256_CTX context;
  SHA256_Init(&context);
  unsigned char buffer[65536];
  guint64 total = 0;
  size_t read_count;
  while ((read_count = fread(buffer, 1, sizeof(buffer), file)) != 0)
  {
    SHA256_Update(&context, buffer, read_count);
    total += read_count;
  }
  gboolean ok = !ferror(file);
  fclose(file);
  if (!ok) return FALSE;
  unsigned char result[SHA256_DIGEST_LENGTH];
  SHA256_Final(result, &context);
  for (guint i = 0; i < SHA256_DIGEST_LENGTH; i++)
    sprintf(digest + i * 2, "%02x", result[i]);
  digest[64] = '\0';
  *size = total;
  return TRUE;
}

static gboolean safe_name(const gchar *name)
{
  return name && *name && !g_path_is_absolute(name) &&
         !strstr(name, "..") && !strchr(name, '/') && !strchr(name, '\\');
}

static gboolean sync_directory(const gchar *directory)
{
  int fd = open(directory, O_RDONLY | O_DIRECTORY);
  if (fd < 0) return FALSE;
  gboolean ok = fsync(fd) == 0;
  close(fd);
  return ok;
}

gboolean backup_manifest_write(const gchar *directory)
{
  gchar *temporary = g_build_filename(directory, ".manifest.tmp-XXXXXX", NULL);
  gchar *manifest = g_build_filename(directory, "MANIFEST.sha256", NULL);
  int temporary_fd = g_mkstemp(temporary);
  FILE *file = temporary_fd >= 0 ? fdopen(temporary_fd, "w") : NULL;
  if (!file) goto fail;
  if (fprintf(file, "version=2\n") < 0) goto fail_file;

  GDir *dir = g_dir_open(directory, 0, NULL);
  if (!dir) goto fail_file;
  const gchar *name;
  guint entries = 0;
  while ((name = g_dir_read_name(dir)) != NULL)
  {
    if (!strcmp(name, "MANIFEST.sha256") || g_str_has_prefix(name, ".manifest.tmp-"))
      continue;
    gchar *path = g_build_filename(directory, name, NULL);
    struct stat info;
    gboolean valid = lstat(path, &info) == 0 && S_ISREG(info.st_mode);
    if (!valid)
    {
      g_free(path);
      g_dir_close(dir);
      goto fail_file;
    }
    gchar digest[65];
    guint64 size;
    valid = safe_name(name) && hash_file(path, digest, &size);
    g_free(path);
    if (!valid || fprintf(file, "%s\t%" G_GUINT64_FORMAT "\t%s\n",
                          name, size, digest) < 0)
    {
      g_dir_close(dir);
      goto fail_file;
    }
    entries++;
  }
  g_dir_close(dir);
  if (!entries || fprintf(file, "complete=1\n") < 0) goto fail_file;
  if (fflush(file) != 0 || fsync(fileno(file)) != 0) goto fail_file;
  if (fclose(file) != 0) { file = NULL; goto fail; }
  file = NULL;
  if (rename(temporary, manifest) != 0 || !sync_directory(directory)) goto fail;
  g_free(temporary);
  g_free(manifest);
  return TRUE;

fail_file:
  if (file) fclose(file);
fail:
  unlink(temporary);
  g_free(temporary);
  g_free(manifest);
  return FALSE;
}

gboolean backup_manifest_verify(const gchar *directory, gchar **error_message)
{
  gchar *manifest = g_build_filename(directory, "MANIFEST.sha256", NULL);
  FILE *file = fopen(manifest, "r");
  if (!file)
  {
    if (error_message) *error_message = g_strdup("manifest missing");
    g_free(manifest);
    return FALSE;
  }
  GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  gchar line[512], name[256], expected[65];
  guint64 expected_size;
  gboolean complete = FALSE;
  gboolean has_version = FALSE;
  gboolean ok = TRUE;
  guint entries = 0;
  while (fgets(line, sizeof(line), file))
  {
    gchar *trimmed = g_strstrip(line);
    if (!strncmp(trimmed, "version=", 8))
    {
      has_version = !strcmp(trimmed + 8, "2");
      continue;
    }
    if (!strncmp(trimmed, "complete=", 9))
    {
      complete = !strcmp(trimmed + 9, "1");
      continue;
    }
    if (sscanf(trimmed, "%255s %" G_GUINT64_FORMAT " %64s",
               name, &expected_size, expected) != 3 || !safe_name(name) ||
        g_hash_table_contains(seen, name))
    {
      ok = FALSE;
      break;
    }
    gchar *path = g_build_filename(directory, name, NULL);
    struct stat info;
    gchar actual[65];
    guint64 actual_size;
    ok = lstat(path, &info) == 0 && S_ISREG(info.st_mode) &&
         hash_file(path, actual, &actual_size) && actual_size == expected_size &&
         !strcmp(actual, expected);
    g_free(path);
    if (!ok) break;
    g_hash_table_add(seen, g_strdup(name));
    entries++;
  }
  fclose(file);
  if (ok)
  {
    GDir *dir = g_dir_open(directory, 0, NULL);
    const gchar *extra;
    while (dir && (extra = g_dir_read_name(dir)) != NULL)
    {
      if (!strcmp(extra, "MANIFEST.sha256") || g_str_has_prefix(extra, ".manifest.tmp-"))
        continue;
      if (!g_hash_table_contains(seen, extra))
      {
        struct stat extra_info;
        if (lstat(g_build_filename(directory, extra, NULL), &extra_info) == 0 &&
            S_ISREG(extra_info.st_mode)) ok = FALSE;
        break;
      }
    }
    if (dir) g_dir_close(dir);
  }
  g_hash_table_destroy(seen);
  g_free(manifest);
  ok = ok && has_version && complete && entries > 0;
  if (!ok && error_message)
    *error_message = g_strdup("manifest verification failed or incomplete");
  return ok;
}
