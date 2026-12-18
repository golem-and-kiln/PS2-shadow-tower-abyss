/* Scratchpad bump allocator, batch summary tracking, and resource directory lookup. */
#include "common.h"
#include "globals.h"
#include "core/scratch_alloc.h"

void ScratchAllocator_AdvanceMarker(void) {
    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    gScratchHeapPrevCursor = gScratchHeapCursor;
    gScratchHeapCursor += 0x20;
}

void *ScratchAllocator_AllocQwords(u32 qword_count) {
    u8 *alloc_start;

    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    alloc_start = gScratchHeapCursor;
    gScratchHeapCursor += (qword_count << 4);
    return alloc_start;
}

void BatchSummary_AddChunk(StaBatchSummary *summary, StaBatchChunk *chunk) {
    summary->total_bytes += chunk->byte_size;
    chunk->status_flags = (u8)((chunk->status_flags & 0xFCu) | 0x01u);
    summary->chunk_count += 1u;
}

void *ResourceDirectory_FindEntry(u32 resource_id) {
    StaResourceDirectory *directory = (gResourceDirHandle != NULL) ? *gResourceDirHandle : NULL;
    u32 entry_count;
    u32 i;

    if (directory == NULL) {
        return NULL;
    }

    entry_count = directory->entry_count;
    for (i = 0u; i < entry_count; i += 1u) {
        if (directory->entries[i].resource_id == resource_id) {
            return directory->header_bytes + directory->entries[i].byte_offset;
        }
    }
    return NULL;
}
