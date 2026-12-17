#ifndef STA_SOUND_RING_MIXER_OPS_H
#define STA_SOUND_RING_MIXER_OPS_H

#include "common.h"
#include "types/sta_types.h"

void RingMixer_MulChannelMatrixRotation(StaSoundCommand *command);
void RingMixer_TranslateChannelMatrix(StaSoundCommand *command);
void RingMixer_GetSkipSpawnApply(StaSoundCommand *command);
void RingMixer_SetChannelMatrixTranslation(StaSoundCommand *command);
void RingMixer_GetChannelMatrixTranslation(StaSoundCommand *command);
void RingMixer_TriggerScreenShake(StaSoundCommand *command);
void RingMixer_AddRumbleMotorNoise(StaSoundCommand *command);
void RingMixer_SpawnTrackEffectNode(StaSoundCommand *command);
void RingMixer_CheckActiveAreaSubSlot(StaSoundCommand *command);
void RingMixer_GetActiveAreaSubSlot(StaSoundCommand *command);
void RingMixer_SetMotionSlotBit1(StaSoundCommand *command);
void RingMixer_GetSubSlotBonePosition(StaSoundCommand *command);
void RingMixer_StartChannelAnimation(StaSoundCommand *command);
void RingMixer_StopChannelSlotAction(StaSoundCommand *command);
void RingMixer_ResetChannelSlotAction(StaSoundCommand *command);
void RingMixer_GetMotionSlotProgress(StaSoundCommand *command);
void RingMixer_AttachStageItem(StaSoundCommand *command);
void RingMixer_DispatchSystemEvent(StaSoundCommand *command);
s32 RingMixer_SetUnitSubSlotMode(u32 unit_id, u32 sub_id, s32 mode_value);
void RingMixer_BroadcastStateFlag(StaSoundCommand *command);
void RingMixer_ApplySubSlotMatrixOrPos(StaSoundCommand *command);
void RingMixer_TriggerSubSlotFlag(StaSoundCommand *command);
void RingMixer_SetSubSlotEulerRotation(StaSoundCommand *command);
void RingMixer_SetUnitTrackAuxScalar(StaSoundCommand *command);
void RingMixer_GetUnitTrackAuxScalar(StaSoundCommand *command);
void RingMixer_SetUnitTrackScale(StaSoundCommand *command);
void RingMixer_GetUnitTrackScale(StaSoundCommand *command);
void RingMixer_ControlResourceTrackPlayback(StaSoundCommand *command);
void RingMixer_ControlBankTrackPlayback(StaSoundCommand *command);
void RingMixer_Noop(void);
void MovieUi_DrawPrimaryOverlay(
    s32 active_flag,
    s32 param_first,
    s32 param_second,
    s32 param_third,
    s32 param_fourth);
void MovieUi_DrawSecondaryOverlay(
    s32 active_flag,
    s32 param_first,
    s32 param_second,
    s32 param_third);
s32 RingChannel_IsTargetReached(s32 channel_index);
s32 RingChannel_SetTargetTime(s32 channel_index, f32 target_time, u32 control_bit);
void RingChannel_UpdateAll(void);
void RingChannel_EvaluateChannel(void *channel_slot, const void *channel_desc);
void RingChannel_ConfigureSlot(
    s32 channel_index,
    const void *target_cfg,
    const void *desc_cfg);
void RingChannel_EvaluateKeyframes(void *target_cfg);
void MovieUi_PlayMovieFile(const char *movie_path);

#endif
