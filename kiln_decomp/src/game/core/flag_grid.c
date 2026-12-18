/* Per-row bitflag grid read/write helpers for Shadow Tower Abyss. */
#include "common.h"
#include "core/flag_grid.h"

void FlagGrid_SetEntry(StaFlagGrid *grid, u32 row_index, u32 col_index, u32 value) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;
    StaFlagCell *cell = &grid->rows[clamped_row][clamped_col];

    cell->active = 1u;
    cell->value = value & 0xFFu;
}

u32 FlagGrid_GetEntry(const StaFlagGrid *grid, u32 row_index, u32 col_index) {
    u32 clamped_row = row_index & 0xFFu;
    u32 clamped_col = col_index & 0xFFu;

    return (u32)(u8)grid->rows[clamped_row][clamped_col].value;
}
