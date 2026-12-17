/* Script command handlers for sound, ring mixer, stage slot, and session state queries. */
#ifndef STA_SOUND_RING_MIXER_CORE_H
#define STA_SOUND_RING_MIXER_CORE_H

#include "common.h"
#include "types/sta_types.h"

void RingMixer_SetStageSlotParams(StaSoundCommand *cmd);
void RingMixer_GetFrameCounter(StaSoundCommand *cmd);
void RingMixer_UpdateControlLock(StaSoundCommand *cmd);
void RingMixer_SetUnitColor(StaSoundCommand *cmd);
void RingMixer_GetUnitColor(StaSoundCommand *cmd);
void RingMixer_GetEquipUnitRotationDeg(StaSoundCommand *cmd);
void RingMixer_GetEquipUnitPosition(StaSoundCommand *cmd);
void RingMixer_SetUnitSlotFlag(StaSoundCommand *cmd);
void RingMixer_BlendStagePresets(StaSoundCommand *cmd);
void RingMixer_DispatchInputAction(StaSoundCommand *cmd);
void RingMixer_SetUnitTrackMask(StaSoundCommand *cmd);
void RingMixer_GetSessionControlMask(StaSoundCommand *cmd);
void RingMixer_ComputeSqrt(StaSoundCommand *cmd);
void RingMixer_SetEffectPairWeights(StaSoundCommand *cmd);
void RingMixer_AttachUnitEffectModel(StaSoundCommand *cmd);
void RingMixer_GetAbsRandom(StaSoundCommand *cmd);
void RingMixer_AccessStageAnchorPos(StaSoundCommand *cmd);
void RingMixer_ClearUnitEffectSlot(StaSoundCommand *cmd);
void RingMixer_GetSessionPrimaryStatus(StaSoundCommand *cmd);
void RingMixer_TriggerSessionAction(StaSoundCommand *cmd);
void RingMixer_SetSessionSlotMode(StaSoundCommand *cmd);
void RingMixer_GetSessionSlotLevel(StaSoundCommand *cmd);
void RingMixer_SetSessionSlotValue(StaSoundCommand *cmd);
void RingMixer_SetPlayerAnchorPos(StaSoundCommand *cmd);
void RingMixer_DecrementSessionEntry(StaSoundCommand *cmd);
void RingMixer_IncrementSessionEntry(StaSoundCommand *cmd);
void RingMixer_GetPlayerRotationDeg(StaSoundCommand *cmd);
void RingMixer_SetPlayerRotationDeg(StaSoundCommand *cmd);
void RingMixer_SetPlayerPosition(StaSoundCommand *cmd);
void RingMixer_GetChannelDistanceToPlayer(StaSoundCommand *cmd);
void RingMixer_GetPlayerActionBit5(StaSoundCommand *cmd);
void RingMixer_GetSessionMetric(StaSoundCommand *cmd);
void RingMixer_GetSessionEntryCount(StaSoundCommand *cmd);
void RingMixer_ConvertIntFloatSlot(StaSoundCommand *cmd);
void RingMixer_GetPlayerYawDeg(StaSoundCommand *cmd);
void RingMixer_GetSessionSecondaryStatus(StaSoundCommand *cmd);
void RingMixer_GetPlayerPosition(StaSoundCommand *cmd);
void RingMixer_SetChannelWeight(StaSoundCommand *cmd);
void RingMixer_SetChannelBlendFlags(StaSoundCommand *cmd);
void RingMixer_RotateChannelMatrix(StaSoundCommand *cmd);

#endif /* STA_SOUND_RING_MIXER_CORE_H */
