/* Animation bank binding and channel registry lookup. */
#ifndef STA_MODEL_ANIM_BANK_H
#define STA_MODEL_ANIM_BANK_H

#include "common.h"
#include "types/sta_types.h"

StaAnimChannelBlock *AnimBank_BindActiveChannel(const StaAnimBankHandle *handle);
StaChannelUnit *ChannelRegistry_FindActiveUnit(u32 target_id);

#endif /* STA_MODEL_ANIM_BANK_H */
