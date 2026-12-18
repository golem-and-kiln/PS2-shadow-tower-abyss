/* Audio voice allocation and ring channel control helpers. */
#ifndef STA_SOUND_AUDIO_VOICE_H
#define STA_SOUND_AUDIO_VOICE_H

#include "common.h"
#include "types/sta_types.h"

StaAudioVoice *AudioVoice_AllocateFromBank(u32 target_bank_id);
void RingChannel_SetControlFlags(s32 channel_index, u32 enabled, s32 set_mode);
void RingChannel_GetSlot(s32 channel_index, StaRingChannel **out_channel);

#endif /* STA_SOUND_AUDIO_VOICE_H */
