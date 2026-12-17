/* Streaming slot status polling and channel state readback. */
#ifndef STA_CORE_STREAM_SLOT_H
#define STA_CORE_STREAM_SLOT_H

#include "common.h"

s32 StreamSlot_GetPollStatus(void);
s32 StreamSlot_ReadChannelStates(u32 *out_states);
u32 StreamSlot_GetChannelStatus(u32 *out_status);
s32 StreamSlot_SelectActive(s32 slot_index);

#endif /* STA_CORE_STREAM_SLOT_H */
