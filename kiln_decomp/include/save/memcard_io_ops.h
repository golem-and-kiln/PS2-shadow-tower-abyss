/* Memory card error/capacity helpers, DualShock 2 pad polling, and IOP staging buffer RPC. */
#ifndef STA_SAVE_MEMCARD_IO_OPS_H
#define STA_SAVE_MEMCARD_IO_OPS_H

#include "common.h"
#include "types/sta_types.h"

s32 scePadGetReqState(s32 port, s32 slot);
s32 scePadInfoAct(s32 port, s32 slot, s32 actno, s32 term);
s32 scePadInfoPressMode(s32 port, s32 slot);
s32 scePadEnterPressMode(s32 port, s32 slot);
s32 scePadExitPressMode(s32 port, s32 slot);

s32 MemCard_GetLastError(void);
s32 MemCard_CheckSlotCapacity(u32 port, u32 slot_index, u32 required_blocks);
s32 Pad_ReadSlotData(StaPadSlot *slot, s32 port, s32 slot_index);
void Pad_UpdateRepeatButtons(StaPadSlot *slot);
s32 Pad_InitSystem(s32 mode);
s32 Pad_OpenPortSlot(s32 port, s32 slot_index);
void Pad_UpdateAllPorts(void);
s32 Pad_GetPortState(s32 port, s32 slot_index);
u32 Pad_GetReadyStatus(s32 port, s32 slot_index);
s32 Pad_GetReqState(s32 port, s32 slot_index);
void *Pad_GetDataPtr(s32 port, s32 slot_index);
u32 Pad_GetButtons(s32 port, s32 slot_index);
u32 Pad_GetEdgeButtons(s32 port, s32 slot_index);
u32 Pad_GetRepeatButtons(s32 port, s32 slot_index);
void Pad_EnableRepeatMask(s32 port, s32 slot_index, u32 mask, u32 initial_delay, u32 repeat_interval);
void Pad_DisableRepeatMask(s32 port, s32 slot_index, u32 mask);
void Pad_SetActDirect(s32 port, s32 slot_index, const u8 *act_data);
void Pad_SetLargeActuator(s32 port, s32 slot_index, u32 level);
void Pad_SetSmallActuator(s32 port, s32 slot_index, u32 level);
void Pad_SetActuatorEnabled(s32 port, s32 slot_index, u32 enabled);
void Pad_RequestDigitalMode(s32 port, s32 slot_index, u32 lock_mode);
s32 Pad_RequestAnalogMode(s32 port, s32 slot_index, u32 lock_mode);
s32 Pad_RequestPressMode(s32 port, s32 slot_index);
u32 Pad_GetStatus(s32 port, s32 slot_index);
void IopRpc_SendStageBuffer(void);
void IopRpc_RecvStageBuffer(void);

#endif /* STA_SAVE_MEMCARD_IO_OPS_H */
