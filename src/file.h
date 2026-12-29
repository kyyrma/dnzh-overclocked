#ifndef FILE_H
#define FILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* every path is UTF-8, on Windows too */

/* A portable installation keeps resources and saves beside the executable. A Mac app can't write
   inside itself, so its game folder is in Application Support. */
bool file_use_game_folder(const char *base);
bool file_is_mac_app(const char *base);

FILE *file_open(const char *path, const char *mode);
/* as file_read, but return an allocated buffer even for empty files and distinguish absence from error */
void *file_read_optional(const char *path, size_t *size, bool *missing);
void *file_read_limited(const char *path, size_t *size, bool *missing, size_t limit);
/* A decoded relative asset name, without parent or absolute components. */
bool file_is_local_path(const char *name);
/* Existing regular file with exact spelling and no links along the path. */
bool file_is_asset(const char *path);
/* Release the calling loader's last directory listing before it exits. */
void file_release_listing(void);
/* the file's bytes with a 0 after the last, for the caller to free, or NULL when it is missing or empty */
void *file_read(const char *path, size_t *size);
bool file_matches_crc32(unsigned char *data, size_t size, unsigned int expected);
bool file_inflate(unsigned char *data, size_t size, unsigned char *output, size_t capacity);
bool file_exists(const char *path);
bool file_is_folder(const char *path);
/* offers each name in the folder to accepts until it returns true, and returns whether it did */
bool file_find_in_folder(const char *folder, bool (*accepts)(const char *name, void *context), void *context);
/* As above, in byte order, skipping dot files. */
bool file_find_sorted(const char *folder, bool (*accepts)(const char *name, void *context), void *context);
bool file_make_folder(const char *path);
/* closes the output stream and reports any write, flush, sync or close error */
bool file_close_synced(FILE *file);
bool file_replace(const char *from, const char *to);

/* Write a text preference file through an exclusively created sibling.
   Pass the same paths to file_commit_preferences only after a successful open. */
FILE *file_open_preferences(const char *path, char *temp, size_t size);
bool file_commit_preferences(FILE *file, const char *temp, const char *path);

#ifdef __cplusplus
}
#endif

#endif
