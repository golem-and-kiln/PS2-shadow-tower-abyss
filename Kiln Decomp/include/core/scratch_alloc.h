/* Scratchpad bump allocator, batch summary tracking, and resource TOC lookup. */
#ifndef STA_CORE_SCRATCH_ALLOC_H
#define STA_CORE_SCRATCH_ALLOC_H

#include "common.h"
#include "types/sta_types.h"

void ScratchAllocator_AdvanceMarker(void);
void *ScratchAllocator_AllocQwords(u32 qword_count);
void BatchSummary_AddChunk(StaBatchSummary *summary, StaBatchChunk *chunk);
void *ResourceDirectory_FindEntry(u32 resource_id);

#endif /* STA_CORE_SCRATCH_ALLOC_H */
