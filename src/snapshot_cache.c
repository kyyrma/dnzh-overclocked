#include "snapshot_sections.h"

#include <string.h>

#include "snapshot.h"

/* Every block ever handed out, even after a free or level change. The rest of the static arena is still zero.
   Cache allocations are 16-byte aligned, so alignment padding cannot reach another block. */
unsigned char gSnapshotCacheUsed[CACHE_ARENA_SIZE / SNAPSHOT_BLOCK_SIZE];

void snapshot_note_cache(size_t offset, size_t size)
{
    size_t first = offset / SNAPSHOT_BLOCK_SIZE;
    size_t last = (offset + size - 1) / SNAPSHOT_BLOCK_SIZE;

    if ((first <= last) && (last < sizeof(gSnapshotCacheUsed)))
        memset(gSnapshotCacheUsed + first, 1, last - first + 1);
    else
        memset(gSnapshotCacheUsed, 1, sizeof(gSnapshotCacheUsed));
}
