#ifndef SNAPSHOT_H
#define SNAPSHOT_H

#include <stdbool.h>
#include <stdio.h>

#define CACHE_ARENA_SIZE (64 * 1024 * 1024)

/* Smaller blocks keep sparse game data out of the copy under the audio lock
   and out of the synced file. The allocation map uses one byte per block. */
#define SNAPSHOT_BLOCK_SIZE 0x1000
extern unsigned char gSnapshotCacheUsed[CACHE_ARENA_SIZE / SNAPSHOT_BLOCK_SIZE];

/* Raw saves need a known layout for the game's data and BSS sections. */
#if defined(_MSC_VER) || defined(__APPLE__) || defined(__linux__)
#define SNAPSHOT_SUPPORTED 1
#else
#define SNAPSHOT_SUPPORTED 0
#endif

typedef struct Snapshot Snapshot;

void snapshot_note_cache(size_t offset, size_t size);

void snapshot_disable_aslr(char *argv[]);
bool snapshot_write(FILE *file);
/* Probe the snapshot header without consuming it. */
bool snapshot_matches(FILE *file);
/* Read and validate before touching live state. The caller frees the result after restoring or discarding it. */
Snapshot *snapshot_read(FILE *file);
/* Hold the playback lock until the current audio preferences are reapplied. */
void snapshot_restore(const Snapshot *snapshot);

#endif
