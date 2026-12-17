/* Event script handlers for area flags, pad edge queries, stage presets, channel lights, and positional audio. */
#ifndef STA_GFX_LIGHT_ENV_OPS_H
#define STA_GFX_LIGHT_ENV_OPS_H

#include "common.h"
#include "types/sta_types.h"

void EventCmd_ReadAreaFlagByte(const StaSoundCommand *cmd);
void EventCmd_WriteAreaFlagByte(const StaSoundCommand *cmd);
void EventCmd_ReadPadEdgeButton(const StaSoundCommand *cmd);
void EventCmd_NoOpPrimary(void);
void EventCmd_NoOpSecondary(void);
void EventCmd_ReadStagePresetParams(const StaSoundCommand *cmd);
void EventCmd_WriteStagePresetParams(const StaSoundCommand *cmd);
void EventCmd_GetTrackSoundVoiceState(const StaSoundCommand *cmd);
void EventCmd_UpdateTrackSoundVoice(const StaSoundCommand *cmd);
void EventCmd_BlendChannelLightSlots(const StaSoundCommand *cmd);
void EventCmd_SetChannelLightColor(const StaSoundCommand *cmd);
void EventCmd_SetChannelLightParams(const StaSoundCommand *cmd);
void EventCmd_GetChannelLightParams(const StaSoundCommand *cmd);
void EventCmd_GetTrackControlByte(const StaSoundCommand *cmd);
void EventCmd_SetTrackControlByte(const StaSoundCommand *cmd);
void EventCmd_GetSoundAreaPackState(const StaSoundCommand *cmd);
void EventCmd_SetChannelSlotBit3(const StaSoundCommand *cmd);
void EventCmd_SetChannelSlotBit7(const StaSoundCommand *cmd);
StaChannelTrackFlag *ChannelRegistry_FindTrackFlagSlot(u32 unit_id, u32 sub_id);
void EventCmd_SetTrackFlagBit0(const StaSoundCommand *cmd);
void EventCmd_ResetSoundEventSlot(const StaSoundCommand *cmd);
void EventCmd_StopSoundChannel(const StaSoundCommand *cmd);
void EventCmd_PlayPositionalVoiceAndStoreId(const StaSoundCommand *cmd);
void EventCmd_PlayAttachedNodeSoundAndStoreId(const StaSoundCommand *cmd);
void EventCmd_PlayPositionalVoice(const StaSoundCommand *cmd);
void EventCmd_PlayAttachedNodeSound(const StaSoundCommand *cmd);
void EventCmd_BlendStageActiveSlots(const StaSoundCommand *cmd);
void EventCmd_ReadStageActiveSlotParams(const StaSoundCommand *cmd);

#endif /* STA_GFX_LIGHT_ENV_OPS_H */
