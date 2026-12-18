/* Audio voice allocation and ring channel control helpers. */
#include "common.h"
#include "globals.h"
#include "sound/audio_voice.h"

StaAudioVoice *AudioVoice_AllocateFromBank(u32 target_bank_id) {
    s32 bank_count = gAudioBankEnvelope.bank_count;
    StaAudioBankDesc *selected_bank = NULL;
    StaAudioVoice *voice = NULL;
    s32 i;

    if (gAudioOutputMode == 3 && gAudioMonoEnabled == 0) {
        return NULL;
    }

    if (bank_count <= 0) {
        return NULL;
    }

    for (i = 0; i < bank_count; i += 1) {
        if (gAudioBankEnvelope.entries[i].bank_id == target_bank_id) {
            selected_bank = &gAudioBankEnvelope.entries[i];
            break;
        }
    }

    if (selected_bank == NULL) {
        return NULL;
    }

    for (i = 0; i < 16; i += 1) {
        if (gAudioVoices[i].active_word == 0u) {
            voice = &gAudioVoices[i];
            break;
        }
    }

    if (voice == NULL) {
        return NULL;
    }

    voice->start_ptr = gAudioDriver->buffer_base + (selected_bank->block_index << 11);
    voice->cursor_ptr = voice->start_ptr;
    voice->bank_id = selected_bank->bank_id;
    voice->bank_desc = selected_bank;
    voice->status_flags = (u16)(gAudioDriver->default_flags & 0x300u);
    voice->digit_index = (s16)((s32)selected_bank->bank_char - 0x30);
    voice->remaining_word = -1;
    voice->active_word = selected_bank->sample_rate_or_word;
    return voice;
}

void RingChannel_SetControlFlags(s32 channel_index, u32 enabled, s32 set_mode) {
    StaRingChannel *channel = &gRingChannels[channel_index % 24];

    channel->control_flags = (u8)((channel->control_flags & 0xFEu) | (enabled & 0x1u));
    if (set_mode != 0) {
        channel->control_flags = (u8)((channel->control_flags & 0xC3u) | 0x0Cu);
    }
}

void RingChannel_GetSlot(s32 channel_index, StaRingChannel **out_channel) {
    s32 slot_index = channel_index % 24;

    if (out_channel != NULL) {
        *out_channel = &gRingChannels[slot_index];
    }
}
