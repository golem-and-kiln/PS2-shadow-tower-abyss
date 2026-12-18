/* Per-row bitflag grid read/write helpers. */
#ifndef STA_CORE_FLAG_GRID_H
#define STA_CORE_FLAG_GRID_H

#include "common.h"
#include "types/sta_types.h"

void FlagGrid_SetEntry(StaFlagGrid *grid, u32 row_index, u32 col_index, u32 value);
u32 FlagGrid_GetEntry(const StaFlagGrid *grid, u32 row_index, u32 col_index);

#endif /* STA_CORE_FLAG_GRID_H */
