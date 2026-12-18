/* Stage value tier classification and stage bank active slot lookup. */
#ifndef STA_MAP_STAGE_BANK_H
#define STA_MAP_STAGE_BANK_H

#include "common.h"
#include "types/sta_types.h"

s32 StageValue_ClassifyTier(s32 value);
StaStageSlot *StageBank_FindActiveSlot(const StaStageBank *bank, s32 target_id);

#endif /* STA_MAP_STAGE_BANK_H */
