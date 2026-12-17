/* Core input lock state and sound emitter/bank initialization routines. */
#ifndef STA_CORE_SYSTEM_INIT_CORE_H
#define STA_CORE_SYSTEM_INIT_CORE_H

#include "common.h"
#include "types/sta_types.h"

s32 InputLock_GetState(void);
s32 InputLock_SetState(s32 enabled);
void CoreSystem_ResetSessionState(void);
void CoreSystem_SetMenuTransitionMode(s32 use_short_mode);
void CoreSystem_EnableModalInputState(void);
void CoreSystem_ClearModalInputState(void);
s32 CoreSystem_IsInputIdle(void);
s32 InputLock_TriggerAction(u32 action_code);
void SoundSystem_RegisterPackNode(void *pack_node);
s32 SoundSystem_CountActiveVoices(void);
void SoundEmitter_FadeOutOneShots(void);
void SoundEmitter_FadeInPausedLoops(void);
void SoundEmitter_PauseActiveLoops(void);
void SoundSystem_StopAllEmittersAndVoices(void);
void SoundSystem_StopBgmAndAllChannels(void);
u32 SoundSystem_IsBankSlotLoaded(u32 slot_index);
void SoundSystem_RequestReloadFlag(void);
void SoundEmitter_ShiftWorldPositions(const StaVec4f *delta_pos);
s32 SoundSystem_SyncAreaBankAndBgm(void);
void SoundSystem_BeginGlobalFadeOut(void);
void SoundSystem_SetAllChannelsVolume(s16 volume);
void SoundSystem_SetMasterSeVolume(u32 volume);
void SoundSystem_SetBgmVolume(u32 volume);
void SoundSystem_SetBankGroupHint(s32 group_hint);
void SoundSystem_SetStreamBankOffset(u32 offset);
void SoundSystem_SetMainBankOffset(u32 offset);
s32 SoundSystem_StepBankLoadState(void);
void SoundSystem_UpdateFrame(void);

#endif /* STA_CORE_SYSTEM_INIT_CORE_H */
