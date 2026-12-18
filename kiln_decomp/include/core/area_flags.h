/* Per-area 2-bit persistent flag table lookup and mutation. */
#ifndef STA_CORE_AREA_FLAGS_H
#define STA_CORE_AREA_FLAGS_H

#include "common.h"

void AreaFlag_SetEntry(s32 area_id, u32 flag_index, u32 flag_value);
u32 AreaFlag_GetEntry(s32 area_id, u32 flag_index);

#endif /* STA_CORE_AREA_FLAGS_H */
