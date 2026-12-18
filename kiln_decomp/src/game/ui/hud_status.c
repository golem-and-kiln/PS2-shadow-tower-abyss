/* Movie/HUD overlay rendering, ring channel stepping, debug bitmap text, and save/slot status. */
#include "common.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "ui/hud_status.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

typedef void (*StaHudSpriteBatchCallback)(void *, u32, u32, void *);

#define HUD_MC_SAVE_PRESENT_BIT 4

/* Internal layout and packing helpers */

static const StaHudTexTableLayout *MovieUi_AsTexTable(const void *opaque) {
    return opaque;
}

static const StaHudSpriteDesc *MovieUi_AsSpriteDesc(const void *opaque) {
    return opaque;
}

static StaHudSpriteDesc *MovieUi_AsSpriteDescMut(void *opaque) {
    return opaque;
}

static const StaHudTexGroupLayout *MovieUi_AsTexGroup(const void *opaque) {
    return opaque;
}

static StaSceneAssetQuadInfo *MovieUi_AsQuadInfoMut(void *opaque) {
    return opaque;
}

static u8 MovieUi_ScaleColorToGs(u8 color_byte) {
    u32 shifted = (u32)color_byte >> 1;
    u32 round_bit = (color_byte >= 0x80u) ? 1u : 0u;

    return (u8)(shifted | round_bit);
}

static u32 MovieUi_PackRgbaScaled(const u8 *rgba_bytes) {
    s32 scaled_alpha = ((s32)rgba_bytes[3] * gMovieBrightnessLimit) / 128;

    return (u32)rgba_bytes[0] |
           ((u32)rgba_bytes[1] << 8) |
           ((u32)rgba_bytes[2] << 16) |
           ((u32)scaled_alpha << HUD_STATUS_COLOR_ALPHA_SHIFT);
}

static u32 MovieUi_FloatToFixedCoord(f32 coord_value, s32 bias_offset) {
    f32 scaled = 16.0f * coord_value;
    u32 fixed_val;

    if (scaled >= 2147483648.0f) {
        fixed_val = (u32)(s32)(scaled - 2147483648.0f) | 0x80000000u;
    } else {
        fixed_val = (u32)(s32)scaled;
    }
    return fixed_val + (u32)bias_offset;
}

static void MovieUi_WriteQuadPacket(
    void *tex_entry,
    const f32 *uv_rect,
    const StaVec2f *corners,
    u32 packed_rgba
) {
    static const s32 uv_bias_u[4] = { 8, 8, -8, -8 };
    static const s32 uv_bias_v[4] = { 8, -8, 8, -8 };
    f32 uv_coords_u[4];
    f32 uv_coords_v[4];
    StaHudQuadPacket *packet;
    s32 corner_index;

    if (gMovieQuadBoundTex != tex_entry || gMovieQuadQueueCount >= HUD_STATUS_MAX_QUEUED_QUADS) {
        MovieUi_FlushDrawQueue();
        gMovieQuadBoundTex = tex_entry;
    }

    uv_coords_u[0] = uv_rect[0];
    uv_coords_u[1] = uv_rect[0];
    uv_coords_u[2] = uv_rect[0] + uv_rect[2];
    uv_coords_u[3] = uv_coords_u[2];

    uv_coords_v[0] = uv_rect[1];
    uv_coords_v[1] = uv_rect[1] + uv_rect[3];
    uv_coords_v[2] = uv_rect[1];
    uv_coords_v[3] = uv_coords_v[1];

    packet = &gMovieQuadStagingBuf[gMovieQuadQueueCount];
    packet->color.word0 = packed_rgba;
    packet->color.word1 = 0u;
    packet->color.word2 = 1u;
    packet->color.word3 = 0u;

    for (corner_index = 0; corner_index < 4; corner_index += 1) {
        StaHudQuadVertex *vertex = &packet->verts[corner_index];

        vertex->uv.word0 = MovieUi_FloatToFixedCoord(uv_coords_u[corner_index], uv_bias_u[corner_index]);
        vertex->uv.word1 = MovieUi_FloatToFixedCoord(uv_coords_v[corner_index], uv_bias_v[corner_index]);
        vertex->uv.word2 = 0u;
        vertex->uv.word3 = 0u;

        vertex->xyz.word0 = MovieUi_FloatToFixedCoord(
            corners[corner_index].x,
            (s32)HUD_STATUS_FIXED_COORD_BIAS_X
        );
        vertex->xyz.word1 = MovieUi_FloatToFixedCoord(
            corners[corner_index].y,
            (s32)HUD_STATUS_FIXED_COORD_BIAS_Y
        );
        vertex->xyz.word2 = 0x10u;
        vertex->xyz.word3 = 0xFFFFFFFFu;
    }

    gMovieQuadQueueCount += 1;
}

static void MovieUi_DrawScrollThumbSlices(
    const StaVec4f *bounds_rect,
    f32 thumb_offset,
    f32 thumb_height
) {
    const StaHudTexTableLayout *tex_table = MovieUi_AsTexTable(SceneEntity_GetBody(0));
    const StaHudTexSlotLayout *slots = tex_table->groups[13].slots;
    f32 offset_int = (f32)(s32)thumb_offset;
    f32 height_int = (f32)(s32)thumb_height;
    f32 base_top = offset_int + bounds_rect->y;
    StaVec4f top_slice;
    StaVec4f mid_slice;
    StaVec4f bot_slice;
    u32 bar_color = HUD_STATUS_COLOR_BAR_DARK;

    top_slice.x = bounds_rect->x;
    top_slice.y = base_top;
    top_slice.z = bounds_rect->z;
    top_slice.w = base_top + 4.0f;

    mid_slice.x = bounds_rect->x;
    mid_slice.y = base_top + 4.0f;
    mid_slice.z = bounds_rect->z;
    mid_slice.w = base_top + height_int;

    bot_slice.x = bounds_rect->x;
    bot_slice.y = base_top + height_int;
    bot_slice.z = bounds_rect->z;
    bot_slice.w = base_top + 4.0f + height_int;

    MovieUi_DrawLogoFrame(0);
    MovieUi_DrawFullscreenQuad(
        (s32)(intptr_t)slots[0].tex_entry,
        &top_slice,
        &slots[0].uv_rect,
        &bar_color,
        0,
        0.0f
    );
    MovieUi_DrawFullscreenQuad(
        (s32)(intptr_t)slots[0].tex_entry,
        &mid_slice,
        &slots[1].uv_rect,
        &bar_color,
        0,
        0.0f
    );
    MovieUi_DrawFullscreenQuad(
        (s32)(intptr_t)slots[0].tex_entry,
        &bot_slice,
        &slots[2].uv_rect,
        &bar_color,
        0,
        0.0f
    );
}

static void MovieUi_ComputeScaledSpriteRect(
    const StaHudSpriteDesc *sprite_desc,
    const StaHudTexSlotLayout *tex_slot,
    f32 *out_rect
) {
    out_rect[0] = (tex_slot->screen_rect.x * sprite_desc->pivot_scale_x * sprite_desc->scale_x) +
                  sprite_desc->offset_x;
    out_rect[1] = (tex_slot->screen_rect.y * sprite_desc->pivot_scale_y * sprite_desc->scale_y) +
                  sprite_desc->offset_y;
    out_rect[2] = (tex_slot->screen_rect.z * sprite_desc->pivot_scale_x * sprite_desc->scale_x) +
                  sprite_desc->offset_x;
    out_rect[3] = (tex_slot->screen_rect.w * sprite_desc->pivot_scale_y * sprite_desc->scale_y) +
                  sprite_desc->offset_y;
}

static void RingChannel_AdvanceStartTowardTarget(
    StaRingOpsChannel *channel_slot,
    f32 abs_diff,
    f32 step_delta
) {
    if (abs_diff <= step_delta) {
        channel_slot->desc.start_time = channel_slot->current_time;
    } else if (abs_diff > 0.0f) {
        channel_slot->desc.start_time += step_delta;
    }
}

static void RingChannel_StepIdlePhase(
    StaRingOpsChannel *channel_slot,
    f32 abs_diff,
    f32 step_delta
) {
    f32 half_keyframes = (f32)channel_slot->target.keyframe_count / 2.0f;
    u32 wrap_disabled = ((u32)channel_slot->control_flags >> 1) & 1u;

    if (abs_diff > half_keyframes && wrap_disabled == 0u) {
        if (step_delta < 0.0f) {
            u32 last_key = channel_slot->target.keyframe_count - 1u;
            f32 last_time = channel_slot->target.keyframes[last_key].time_sec;
            channel_slot->current_time = ((f32)channel_slot->desc.slot_count + last_time) - 1.0f;
        } else {
            channel_slot->desc.start_time = channel_slot->target.keyframes[0].time_sec;
        }
        channel_slot->control_flags = (u8)((channel_slot->control_flags & 0xC3u) | (1u << 2));
        return;
    }

    if (abs_diff <= 0.01f) {
        channel_slot->control_flags = (u8)(channel_slot->control_flags & 0xFDu);
    } else {
        RingChannel_AdvanceStartTowardTarget(channel_slot, abs_diff, step_delta);
    }
}

static void RingChannel_StepWrapPhase(
    StaRingOpsChannel *channel_slot,
    f32 abs_diff,
    f32 step_delta
) {
    if (abs_diff <= 0.01f) {
        if (channel_slot->desc.start_time <= 0.0f) {
            u32 last_key = channel_slot->target.keyframe_count - 1u;
            f32 last_time = channel_slot->target.keyframes[last_key].time_sec;
            f32 slot_max = (f32)channel_slot->desc.slot_count - 1.0f;

            channel_slot->current_time = slot_max;
            channel_slot->desc.start_time = last_time + slot_max;
        } else {
            channel_slot->desc.start_time = channel_slot->target.keyframes[0].time_sec;
            channel_slot->current_time = 0.0f;
        }
        channel_slot->control_flags = (u8)((channel_slot->control_flags & 0xC3u) | (2u << 2));
        return;
    }

    RingChannel_AdvanceStartTowardTarget(channel_slot, abs_diff, step_delta);
}

static void RingChannel_StepSettlePhase(
    StaRingOpsChannel *channel_slot,
    f32 abs_diff,
    f32 step_delta
) {
    if (abs_diff <= 1.0f) {
        channel_slot->control_flags = (u8)(channel_slot->control_flags & 0xC1u);
    } else {
        RingChannel_AdvanceStartTowardTarget(channel_slot, abs_diff, step_delta);
    }
}

static void HudStatus_FlushDebugTextChunk(s32 chunk_chars, s32 *global_char_index) {
    s32 body_qwords = chunk_chars * 5;
    StaHudGifQword *packet_ptr = (StaHudGifQword *)ScratchAllocator_AllocQwords((u32)(body_qwords + 3));
    StaHudGifQword *write_ptr = &packet_ptr[2];
    s32 local_index;

    packet_ptr[0].word0 = HUD_STATUS_DMA_CNT_BASE | (u32)(body_qwords + 2);
    packet_ptr[0].word1 = 0u;
    packet_ptr[0].word2 = 0u;
    packet_ptr[0].word3 = HUD_STATUS_VIF_DIRECT_BASE | ((u32)(body_qwords + 1) << 16);

    packet_ptr[1].word0 = (u32)(HUD_STATUS_GIF_TAG_TEXT_BASE | (u64)(u32)chunk_chars);
    packet_ptr[1].word1 = (u32)((HUD_STATUS_GIF_TAG_TEXT_BASE | (u64)(u32)chunk_chars) >> 32);
    packet_ptr[1].word2 = (u32)HUD_STATUS_GIF_REGS_TEXT;
    packet_ptr[1].word3 = (u32)(HUD_STATUS_GIF_REGS_TEXT >> 32);

    for (local_index = 0; local_index < chunk_chars; local_index += 1) {
        s32 char_pos = *global_char_index;

        if (gHudDebugColorRunCursor->char_index < char_pos) {
            gHudDebugColorRunCursor += 1;
        }
        HudStatus_EmitDebugGlyphSprite(
            gHudDebugCharCoords[char_pos].pos_x,
            gHudDebugCharCoords[char_pos].pos_y,
            (s8)gHudDebugTextChars[char_pos],
            gHudDebugColorRunCursor->rgba,
            (void **)&write_ptr
        );
        *global_char_index = char_pos + 1;
    }

    write_ptr->word0 = 0u;
    write_ptr->word1 = 0u;
    write_ptr->word2 = 0u;
    write_ptr->word3 = HUD_STATUS_VIF_MSCAL_BASE | gGfxVu1ProgTriPass;

    ScratchAllocator_FlushMarker();
}

static void MovieScene_LoadOverlayTexture(
    s32 resource_id,
    s32 check_exact_clear,
    s32 *target_id_slot,
    const char *path_fmt,
    const char *tex_fmt,
    f32 rect_size
) {
    char name_buf[256];
    s32 should_clear = (check_exact_clear != 0)
                           ? (resource_id == -1 || resource_id == 0)
                           : (resource_id <= 0);

    if (should_clear) {
        if (gHudOverlayBankPtr != NULL &&
            ((gHudOverlayBankPtr->state_flags & 0x04u) != 0u) &&
            gHudOverlayTexSlot.tex_entry != NULL) {
            TexManager_ReleaseEntry(gHudOverlayTexSlot.tex_entry);
            gHudOverlayTexSlot.tex_entry = NULL;
            *target_id_slot = -1;
        }
        return;
    }

    if (*target_id_slot != resource_id) {
        if (gHudOverlayBankPtr != NULL && ((gHudOverlayBankPtr->state_flags & 0x02u) != 0u)) {
            return;
        }
        if (gHudOverlayBankPtr != NULL &&
            ((gHudOverlayBankPtr->state_flags & 0x04u) != 0u) &&
            gHudOverlayTexSlot.tex_entry != NULL) {
            TexManager_ReleaseEntry(gHudOverlayTexSlot.tex_entry);
            gHudOverlayTexSlot.tex_entry = NULL;
        }
        gHudItemIconOverlayId = -1;
        gHudCharPortraitOverlayId = -1;
        gHudAreaMapOverlayId = -1;
        gHudResourceOverlayId = -1;
        *target_id_slot = resource_id;

        memset(name_buf, 0, sizeof(name_buf));
        sprintf(name_buf, path_fmt, *target_id_slot);
        gHudOverlayBankPtr = SoundBank_RequestLoad(name_buf, 10);

        gHudOverlayTintColor.red = 0u;
        gHudOverlayTintColor.green = 0u;
        gHudOverlayTintColor.blue = 0u;
        gHudOverlayTintColor.alpha = 0u;

        gHudOverlayTexSlot.screen_rect.x = 0.0f;
        gHudOverlayTexSlot.screen_rect.y = 0.0f;
        gHudOverlayTexSlot.screen_rect.z = rect_size;
        gHudOverlayTexSlot.screen_rect.w = rect_size;
        gHudOverlayTexSlot.uv_rect.x = 0.0f;
        gHudOverlayTexSlot.uv_rect.y = 0.0f;
        gHudOverlayTexSlot.uv_rect.z = rect_size;
        gHudOverlayTexSlot.uv_rect.w = rect_size;
    }

    if (gHudOverlayBankPtr != NULL &&
        ((gHudOverlayBankPtr->state_flags & 0x02u) == 0u) &&
        ((gHudOverlayBankPtr->state_flags & 0x04u) == 0u) &&
        ((gHudOverlayBankPtr->state_flags & 0x01u) != 0u)) {
        sprintf(name_buf, tex_fmt, *target_id_slot);
        if (gHudOverlayBankPtr->chunk != NULL) {
            gHudOverlayTexSlot.tex_entry = TexManager_FindInBank(
                Tex_HashName(name_buf),
                gHudOverlayBankPtr->chunk
            );
            gHudOverlayBankPtr->state_flags =
                (u8)((gHudOverlayBankPtr->state_flags & ~0x04u) | 0x04u);
        }
    }
}

/* Public module functions */

u32 HudStatus_PollStreamSlotFlags(void) {
    u32 flags = 0u;
    s32 poll_status;

    StreamSlot_SelectActive(0);
    poll_status = StreamSlot_GetPollStatus();
    if (poll_status == 1) {
        flags &= ~0xFu;
    } else if (poll_status == 0) {
        flags |= 0x3u;
    } else if (poll_status == 2) {
        flags |= 0x1u;
    }

    StreamSlot_SelectActive(1);
    poll_status = StreamSlot_GetPollStatus();
    if (poll_status == 1) {
        flags &= ~0xF0u;
    } else if (poll_status == 0) {
        flags |= 0x30u;
    } else if (poll_status == 2) {
        flags |= 0x10u;
    }

    return flags;
}

s32 HudStatus_PollSlotSaveState(s32 slot_index) {
    u32 channel_states[12];
    u32 status_word;
    s32 result = -1;

    memset(channel_states, 0, sizeof(channel_states));

    if (gHudStreamPollPhase == 0) {
        if (StreamSlot_SelectActive(slot_index) == 0) {
            return 0;
        }
        gHudStreamPollPhase += 1;
    }

    if (gHudStreamPollPhase == 1) {
        if (SaveSlot_StartSystemDirRead(NULL, NULL) == 0) {
            gHudStreamPollPhase += 1;
            return 0;
        }
        gHudStreamPollPhase = 0;
        return -1;
    }

    if (gHudStreamPollPhase != 2) {
        gHudStreamPollPhase = 0;
        return -1;
    }

    if (StreamSlot_GetActiveIndex() != slot_index) {
        gHudStreamPollPhase = 0;
        return -1;
    }

    StreamSlot_GetChannelStatus(&status_word);
    if (status_word == 2u) {
        return 0;
    }

    if (status_word == 0u) {
        StreamSlot_ReadChannelStates(channel_states);
        if (channel_states[4] != 0u ||
            channel_states[5] != 0u ||
            channel_states[6] != 0u ||
            channel_states[7] != 0u ||
            channel_states[8] != 0u ||
            channel_states[9] != 0u ||
            channel_states[10] != 0u) {
            result = 2;
        } else {
            result = 1;
        }
        if (channel_states[3] == 1u) {
            result |= HUD_MC_SAVE_PRESENT_BIT;
        }
        gHudStreamPollPhase = 0;
        return result;
    }

    gHudStreamPollPhase = 0;
    return 0x40000000;
}

void HudStatus_SetRingSlotStateTables(const void *primary_table, const void *secondary_table) {
    gHudRingSlotHighlightTable = primary_table;
    gHudRingSlotAuxTable = secondary_table;
}

void HudStatus_SetRingSlotActiveTables(const void *primary_table, const void *secondary_table) {
    gHudRingSlotActiveTable = primary_table;
    gHudRingSlotReserveTable = secondary_table;
}

void HudStatus_SetRingBadgeSlotIds(s32 primary_slot_id, s32 secondary_slot_id) {
    gHudRingBadgeSlotIdA = primary_slot_id;
    gHudRingBadgeSlotIdB = secondary_slot_id;
}

void MovieUi_DrawOverlaySpriteCallback(
    void *quad_data,
    u32 entry_id,
    u32 mode_id,
    void *overlay_flag
) {
    const StaSceneAssetQuadInfo *quad_info = quad_data;
    f32 quad_matrix[6];
    u8 badge_color[4];

    (void)entry_id;
    memcpy(quad_matrix, kMovieOverlaySpriteQuadMatrix, sizeof(quad_matrix));
    badge_color[0] = 0x80u;
    badge_color[1] = 0x80u;
    badge_color[2] = 0x80u;
    badge_color[3] = 0x40u;

    if (mode_id < 200u) {
        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)mode_id
        );
        return;
    }

    if (overlay_flag != NULL) {
        gMovieOverlayBarAlpha += 4.0f;
        if (gMovieOverlayBarAlpha > 64.0f) {
            gMovieOverlayBarAlpha = 64.0f;
        }
    } else {
        gMovieOverlayBarAlpha -= 4.0f;
        if (gMovieOverlayBarAlpha < 0.0f) {
            gMovieOverlayBarAlpha = 0.0f;
        }
    }
    badge_color[3] = (u8)(u32)gMovieOverlayBarAlpha;

    if (mode_id == 200u || mode_id == 201u) {
        const StaHudTexTableLayout *tex_table = MovieUi_AsTexTable(SceneEntity_GetBody(0));
        const StaHudTexSlotLayout *slots = tex_table->groups[17].slots;
        const StaHudTexSlotLayout *slot = (mode_id == 200u) ? &slots[1] : &slots[0];
        f32 osc_offset = (mode_id == 200u) ? gMovieOverlayOffsetY : gMovieOverlayOffsetX;

        quad_matrix[4] = quad_info->badge_pos_x;
        quad_matrix[5] = quad_info->badge_pos_y + osc_offset;
        MovieUi_DrawQuadSection(
            slot->tex_entry,
            &slot->screen_rect,
            &slot->uv_rect,
            badge_color,
            quad_matrix,
            1
        );
    }
}

void MovieUi_DrawOverlayBars(
    const StaVec4f *rect_bounds,
    s32 min_slot,
    s32 max_slot,
    s32 cur_slot
) {
    f32 inv_span = 1.0f / (f32)(max_slot - (min_slot - 1));
    f32 total_height = rect_bounds->w - rect_bounds->y;
    f32 thumb_height = inv_span * total_height;

    if (min_slot == max_slot) {
        gMovieOverlayBarFillWidth = 0.0f;
    } else {
        f32 step_per_item = inv_span * total_height;

        if (thumb_height < 10.0f) {
            step_per_item = inv_span * (total_height - 10.0f);
            thumb_height = 10.0f;
        }
        if (max_slot < cur_slot + min_slot) {
            gMovieOverlayBarFillWidth = step_per_item * (f32)(max_slot - min_slot);
        } else {
            s32 clamped_slot = (cur_slot >= 0) ? cur_slot : 0;
            gMovieOverlayBarFillWidth = (f32)clamped_slot * step_per_item;
        }
    }

    MovieUi_DrawScrollThumbSlices(rect_bounds, gMovieOverlayBarFillWidth, thumb_height);
}

void RingChannel_StepTimer(s32 channel_index) {
    StaRingOpsChannel *channel_slot = (StaRingOpsChannel *)(void *)&gRingChannels[channel_index];
    f32 time_diff = channel_slot->current_time - channel_slot->desc.start_time;
    f32 abs_diff = fabsf(time_diff);
    f32 step_delta = 0.25f * time_diff;
    u32 phase_mode = ((u32)channel_slot->control_flags >> 2) & 0xFu;

    channel_slot->rate_step = step_delta;

    switch (phase_mode) {
        case 0u:
            RingChannel_StepIdlePhase(channel_slot, abs_diff, step_delta);
            break;
        case 1u:
            RingChannel_StepWrapPhase(channel_slot, abs_diff, step_delta);
            break;
        case 2u:
        case 3u:
            RingChannel_StepSettlePhase(channel_slot, abs_diff, step_delta);
            break;
        default:
            break;
    }
}

void MovieUi_DrawRingSpriteCallback(
    void *quad_data,
    u32 entry_id,
    u32 mode_id,
    void *eval_state
) {
    StaSceneAssetQuadInfo *quad_info = MovieUi_AsQuadInfoMut(quad_data);
    const StaRingOpsEvalCursor *cursor = eval_state;
    f32 quad_matrix[6];

    (void)entry_id;
    memcpy(quad_matrix, kMovieRingSpriteQuadMatrix, sizeof(quad_matrix));
    if (cursor->active_flag == 0u) {
        return;
    }

    if (mode_id < 200u) {
        s32 slot_active = 0;

        quad_matrix[4] = quad_info->quad_pos_x;
        quad_matrix[5] = quad_info->quad_pos_y;
        MovieUi_DrawQuadSection(
            quad_info->tex_entry,
            &quad_info->screen_rect,
            &quad_info->uv_rect,
            quad_info->color_rgba,
            quad_matrix,
            (s32)mode_id
        );

        if (gHudRingSlotActiveTable != NULL && cursor->slot_id > 0) {
            slot_active = gHudRingSlotActiveTable[cursor->slot_id];
        }
        if (slot_active != 0) {
            const StaHudTexTableLayout *tex_table = MovieUi_AsTexTable(SceneEntity_GetBody(0));
            const StaHudTexSlotLayout *slot = &tex_table->groups[24].slots[0];

            quad_matrix[4] = quad_info->badge_pos_x;
            quad_matrix[5] = quad_info->badge_pos_y - 4.0f;
            quad_info->color_rgba[0] = 0x50u;
            quad_info->color_rgba[1] = 0x80u;
            quad_info->color_rgba[2] = 0x40u;
            MovieUi_PulseAlpha(quad_info->color_rgba, gSceneElapsedFrames);
            MovieUi_DrawQuadSection(
                slot->tex_entry,
                &slot->screen_rect,
                &slot->uv_rect,
                quad_info->color_rgba,
                quad_matrix,
                (s32)mode_id
            );
        }
        return;
    }

    if (mode_id == 200u) {
        if (cursor->slot_id == gHudRingBadgeSlotIdA || cursor->slot_id == gHudRingBadgeSlotIdB) {
            const StaHudTexTableLayout *tex_table = MovieUi_AsTexTable(SceneEntity_GetBody(0));
            const StaHudTexSlotLayout *slot = &tex_table->groups[19].slots[0];

            quad_matrix[4] = quad_info->badge_pos_x;
            quad_matrix[5] = quad_info->badge_pos_y;
            MovieUi_DrawQuadSection(
                slot->tex_entry,
                &slot->screen_rect,
                &slot->uv_rect,
                quad_info->color_rgba,
                quad_matrix,
                200
            );
        }
        return;
    }

    if (mode_id == 201u) {
        s32 highlighted = 0;
        u32 badge_color;

        if (gHudRingSlotHighlightTable != NULL && cursor->slot_id > 0) {
            highlighted = gHudRingSlotHighlightTable[cursor->slot_id];
        }
        badge_color = (highlighted != 0) ? HUD_STATUS_COLOR_BADGE_RED : HUD_STATUS_COLOR_NEUTRAL;
        badge_color = (badge_color & HUD_STATUS_COLOR_RGB_MASK) |
                      (((u32)quad_info->color_rgba[3] << 1) << HUD_STATUS_COLOR_ALPHA_SHIFT);
        quad_info->badge_pos_x += 24.0f;
        MovieUi_DrawTexturedBadge(
            (void *)(uintptr_t)cursor->active_flag,
            1,
            badge_color,
            quad_info->badge_pos_x,
            quad_info->badge_pos_y,
            1.0f
        );
    }
}

s32 MovieUi_PollMovieStopInput(void) {
    InputPad_UpdateAllSlots();
    return ((gInputPadStates[0].edge_buttons & 0xF008u) != 0u) ? 1 : 0;
}

void HudStatus_NoopStub(void) {
}

void HudStatus_SetDebugFontFrameScale(f32 frame_rate) {
    gHudDebugFontCharScale = 4.266667f * (frame_rate / 30.0f);
}

void HudStatus_FlushDebugTextBuffer(void) {
    s32 remaining = gHudDebugTextCharCount;
    s32 global_char_index = 0;

    gHudDebugColorRunCursor = gHudDebugColorSpans;
    while (remaining > 0) {
        s32 chunk_chars = (remaining < HUD_STATUS_MAX_DEBUG_CHARS)
                              ? remaining
                              : HUD_STATUS_MAX_DEBUG_CHARS;

        ScratchAllocator_AdvanceMarker();
        GsDma_WriteRegPair(0x3Fu, 0xFFFFFFFFFFFFFFFFull);
        GsDma_WriteRegPair(0x07u, HUD_STATUS_TEX0_DEBUG_FONT);
        GsDma_WriteRegPair(0x15u, 0x60ull);
        GsDma_WriteRegPair(0x43u, 0x44ull);
        GsDma_WriteRegPair(0x48u, 0x31001ull);
        GsDma_WriteRegPair(0x09u, 0x5ull);
        GsDma_FinalizePacket();

        HudStatus_FlushDebugTextChunk(chunk_chars, &global_char_index);
        gHudDebugTextCharCount -= chunk_chars;
        remaining = gHudDebugTextCharCount;
    }

    GsDma_FlushActivePacket();
    gHudDebugColorSpans[0].char_index = 0x7FFFFFFF;
    gHudDebugColorSpans[0].rgba[0] = 0x80u;
    gHudDebugColorSpans[0].rgba[1] = 0x80u;
    gHudDebugColorSpans[0].rgba[2] = 0x80u;
    gHudDebugColorSpans[0].rgba[3] = 0x80u;
    gHudDebugColorRunCount = 0;
    gHudDebugTextCharCount = 0;
}

void HudStatus_UploadDebugFontTexture(void) {
    StaHudGsLoadImageWork load_img;
    StaHudGsLoadImageWork load_clut;
    u32 clut_buf[16];

    sceGsSetDefLoadImage(&load_img, 0x3020, 1, 0x14, 0, 0, 128, 64);
    FlushCache(0);
    sceGsExecLoadImage(&load_img, kHudDebugFontPixels);
    sceGsSyncPath(0, 0);

    memcpy(clut_buf, kHudDebugFontPalette, sizeof(clut_buf));
    sceGsSetDefLoadImage(&load_clut, 0x3032, 1, 0, 0, 0, 8, 2);
    FlushCache(0);
    sceGsExecLoadImage(&load_clut, clut_buf);
    sceGsSyncPath(0, 0);
}

void HudStatus_EmitDebugGlyphSprite(
    s16 pos_x,
    s16 pos_y,
    s8 glyph_char,
    const u8 *rgba_bytes,
    void **out_qwords
) {
    s32 glyph_offset = (s32)glyph_char - 0x21;
    s32 glyph_col = glyph_offset % 21;
    s32 glyph_row = glyph_offset / 21;
    u32 left_u = (u32)((glyph_col * 6 + 1) << 4) + 8u;
    u32 right_u = (u32)((glyph_col * 6 + 7) << 4) - 8u;
    u32 top_v = (u32)(glyph_row << 7) + 8u;
    u32 bot_v = (u32)(((glyph_row << 3) + 8) << 4) - 8u;
    StaHudGifQword *qword_ptr = *out_qwords;

    qword_ptr[0].word0 = left_u;
    qword_ptr[0].word1 = top_v;
    qword_ptr[0].word2 = 0u;
    qword_ptr[0].word3 = 0u;

    qword_ptr[1].word0 = (u32)((pos_x + 0x6C0) << 4);
    qword_ptr[1].word1 = (u32)((pos_y + 0x720) << 4);
    qword_ptr[1].word2 = 0x10u;
    qword_ptr[1].word3 = 0u;

    qword_ptr[2].word0 = right_u;
    qword_ptr[2].word1 = bot_v;
    qword_ptr[2].word2 = 0u;
    qword_ptr[2].word3 = 0u;

    qword_ptr[3].word0 = rgba_bytes[0];
    qword_ptr[3].word1 = rgba_bytes[1];
    qword_ptr[3].word2 = rgba_bytes[2];
    qword_ptr[3].word3 = rgba_bytes[3];

    qword_ptr[4].word0 = (u32)((pos_x + 0x6CA) << 4);
    qword_ptr[4].word1 = (u32)((pos_y + 0x72A) << 4);
    qword_ptr[4].word2 = 0x10u;
    qword_ptr[4].word3 = 0u;

    *out_qwords = &qword_ptr[5];
}

void MovieUi_FlushDrawQueue(void) {
    s32 quad_count = gMovieQuadQueueCount;
    s32 body_qwords;
    StaHudGifQword *packet_ptr;
    u64 gif_tag_lo;

    if (quad_count <= 0) {
        return;
    }

    if (gMovieQuadBoundTex != NULL) {
        GfxDraw_BindTextureAndFlush(gMovieQuadBoundTex);
    }

    body_qwords = quad_count * 9;
    packet_ptr = (StaHudGifQword *)ScratchAllocator_AllocQwords((u32)(body_qwords + 3));

    packet_ptr[0].word0 = HUD_STATUS_DMA_CNT_BASE | (u32)(body_qwords + 2);
    packet_ptr[0].word1 = 0u;
    packet_ptr[0].word2 = 0u;
    packet_ptr[0].word3 = HUD_STATUS_VIF_DIRECT_BASE | ((u32)(body_qwords + 1) << 16);

    gif_tag_lo = ((gMovieQuadBoundTex != NULL)
                      ? HUD_STATUS_GIF_TAG_QUAD_TEX
                      : HUD_STATUS_GIF_TAG_QUAD_FLAT) |
                 (u64)(u32)quad_count;
    packet_ptr[1].word0 = (u32)gif_tag_lo;
    packet_ptr[1].word1 = (u32)(gif_tag_lo >> 32);
    packet_ptr[1].word2 = (u32)HUD_STATUS_GIF_REGS_QUAD;
    packet_ptr[1].word3 = (u32)(HUD_STATUS_GIF_REGS_QUAD >> 32);

    gMovieQuadBoundTex = HUD_STATUS_PTR_SENTINEL;
    memcpy(&packet_ptr[2], gMovieQuadStagingBuf, (size_t)quad_count * sizeof(StaHudQuadPacket));

    packet_ptr[2 + body_qwords].word0 = HUD_STATUS_VIF_END_LIST;
    packet_ptr[2 + body_qwords].word1 = 0u;
    packet_ptr[2 + body_qwords].word2 = 0u;
    packet_ptr[2 + body_qwords].word3 = HUD_STATUS_VIF_MSCAL_BASE | gGfxVu1ProgTriPass;

    GsDma_FlushActivePacket();
    gMovieQuadQueueCount = 0;
}

void MovieUi_DrawQuadSection(
    void *tex_entry,
    const void *quad_rect,
    const void *uv_rect,
    const void *color_rgba,
    const void *quad_transform,
    s32 mode
) {
    const u8 *rgba_bytes = color_rgba;
    const f32 *rect = quad_rect;
    const f32 *tex_uv = uv_rect;
    const f32 *mat = quad_transform;
    f32 x_left = ((mode == 1) || (mode == 3)) ? rect[2] : rect[0];
    f32 x_right = ((mode == 1) || (mode == 3)) ? rect[0] : rect[2];
    f32 y_top = ((mode == 2) || (mode == 3)) ? rect[3] : rect[1];
    f32 y_bot = ((mode == 2) || (mode == 3)) ? rect[1] : rect[3];
    StaVec2f base_corners[4];
    StaVec2f xform_corners[4];
    s32 corner_index;

    if (rgba_bytes[3] < 2u) {
        return;
    }

    base_corners[0].x = x_left;
    base_corners[0].y = y_top;
    base_corners[1].x = x_left;
    base_corners[1].y = y_bot;
    base_corners[2].x = x_right;
    base_corners[2].y = y_top;
    base_corners[3].x = x_right;
    base_corners[3].y = y_bot;

    for (corner_index = 0; corner_index < 4; corner_index += 1) {
        xform_corners[corner_index].x =
            (base_corners[corner_index].x * mat[0]) +
            (base_corners[corner_index].y * mat[1]) +
            mat[4];
        xform_corners[corner_index].y =
            (base_corners[corner_index].x * mat[2]) +
            (base_corners[corner_index].y * mat[3]) +
            mat[5];
    }

    MovieUi_WriteQuadPacket(tex_entry, tex_uv, xform_corners, MovieUi_PackRgbaScaled(rgba_bytes));
}

void MovieUi_SetBrightnessLimit(s32 max_alpha) {
    if (max_alpha < 0) {
        max_alpha = 0;
    }
    if (max_alpha > 128) {
        max_alpha = 128;
    }
    gMovieBrightnessLimit = max_alpha;
}

void MovieUi_DrawFullscreenQuad(
    s32 mode,
    const void *src_rect,
    const void *tex_rect,
    const void *color,
    s32 flags,
    f32 depth
) {
    const u8 *rgba_bytes = color;
    const f32 *rect = src_rect;
    const f32 *tex_uv = tex_rect;
    f32 half_w = 0.5f * (rect[2] - rect[0]);
    f32 half_h = 0.5f * (rect[3] - rect[1]);
    f32 center_x = rect[0] + half_w;
    f32 center_y = rect[1] + half_h;
    f32 sin_angle;
    f32 cos_angle;
    StaVec2f corners[4];

    (void)flags;
    if (rgba_bytes[3] < 2u) {
        return;
    }

    sin_angle = sinf(depth);
    cos_angle = cosf(depth);

    corners[0].x = center_x + ((cos_angle * (-half_w)) - (sin_angle * (-half_h)));
    corners[0].y = center_y + ((sin_angle * (-half_w)) + (cos_angle * (-half_h)));

    corners[1].x = center_x + ((cos_angle * (-half_w)) - (sin_angle * half_h));
    corners[1].y = center_y + ((sin_angle * (-half_w)) + (cos_angle * half_h));

    corners[2].x = center_x + ((cos_angle * half_w) - (sin_angle * (-half_h)));
    corners[2].y = center_y + ((sin_angle * half_w) + (cos_angle * (-half_h)));

    corners[3].x = center_x + ((cos_angle * half_w) - (sin_angle * half_h));
    corners[3].y = center_y + ((sin_angle * half_w) + (cos_angle * half_h));

    MovieUi_WriteQuadPacket(
        (void *)(intptr_t)mode,
        tex_uv,
        corners,
        MovieUi_PackRgbaScaled(rgba_bytes)
    );
}

f32 *MovieUi_BuildRotationMatrix2D(f32 *out_matrix, f32 angle_rad) {
    f32 sin_val = sinf(angle_rad);
    f32 cos_val = cosf(angle_rad);
    f32 result[6];

    result[0] = cos_val;
    result[1] = -sin_val;
    result[2] = sin_val;
    result[3] = cos_val;
    result[4] = 0.0f;
    result[5] = 0.0f;
    memcpy(out_matrix, result, sizeof(result));
    return out_matrix;
}

f32 *MovieUi_MulMatrix2D(f32 *out_matrix, const f32 *lhs_matrix, const f32 *rhs_matrix) {
    f32 result[6];

    result[0] = (lhs_matrix[0] * rhs_matrix[0]) + (lhs_matrix[1] * rhs_matrix[2]);
    result[1] = (lhs_matrix[0] * rhs_matrix[1]) + (lhs_matrix[1] * rhs_matrix[3]);
    result[2] = (lhs_matrix[2] * rhs_matrix[0]) + (lhs_matrix[3] * rhs_matrix[2]);
    result[3] = (lhs_matrix[2] * rhs_matrix[1]) + (lhs_matrix[3] * rhs_matrix[3]);
    result[4] = 0.0f;
    result[5] = 0.0f;
    memcpy(out_matrix, result, sizeof(result));
    return out_matrix;
}

void HudStatus_SetArenaHandle(void *arena) {
    gHudStatusArenaHandle = arena;
}

void MovieScene_ApplySpriteTransform(void *sprite_entry, void *body_slot) {
    MovieUi_DrawSpriteTransformEntry(sprite_entry, body_slot);
}

void MovieUi_DrawSpriteBatch(
    const void *sprite_entry,
    const void *body_slot,
    void *draw_callback,
    void *user_data
) {
    const StaHudSpriteDesc *sprite_desc = MovieUi_AsSpriteDesc(sprite_entry);
    const StaHudTexGroupLayout *tex_group = MovieUi_AsTexGroup(body_slot);
    StaHudSpriteBatchCallback callback_fn = NULL;
    u32 slot_index;

    memcpy(&callback_fn, &draw_callback, sizeof(callback_fn));

    for (slot_index = 0u; slot_index < tex_group->tex_count; slot_index += 1u) {
        const StaHudTexSlotLayout *tex_slot = &tex_group->slots[slot_index];
        StaSceneAssetQuadInfo quad_info;
        f32 scaled_rect[4];

        MovieUi_ComputeScaledSpriteRect(sprite_desc, tex_slot, scaled_rect);
        quad_info.screen_rect.x = scaled_rect[0];
        quad_info.screen_rect.y = scaled_rect[1];
        quad_info.screen_rect.z = scaled_rect[2];
        quad_info.screen_rect.w = scaled_rect[3];
        quad_info.uv_rect = tex_slot->uv_rect;
        quad_info.scale_x = 1.0f;
        quad_info.scale_y = 1.0f;
        quad_info.tex_entry = tex_slot->tex_entry;
        quad_info.color_rgba[0] = MovieUi_ScaleColorToGs(sprite_desc->red);
        quad_info.color_rgba[1] = MovieUi_ScaleColorToGs(sprite_desc->green);
        quad_info.color_rgba[2] = MovieUi_ScaleColorToGs(sprite_desc->blue);
        quad_info.color_rgba[3] = MovieUi_ScaleColorToGs(sprite_desc->alpha);
        quad_info.quad_pos_x = sprite_desc->pos_x;
        quad_info.quad_pos_y = sprite_desc->pos_y;
        quad_info.badge_pos_x = scaled_rect[0] + sprite_desc->pos_x;
        quad_info.badge_pos_y = scaled_rect[1] + sprite_desc->pos_y;

        callback_fn(&quad_info, sprite_desc->sprite_key_id, tex_slot->slot_id, user_data);
    }
}

void MovieUi_DrawSpriteTransformEntry(const void *sprite_entry, const void *tex_group) {
    const StaHudSpriteDesc *sprite_desc = MovieUi_AsSpriteDesc(sprite_entry);
    const StaHudTexGroupLayout *group_layout = MovieUi_AsTexGroup(tex_group);
    u32 slot_index;

    for (slot_index = 0u; slot_index < group_layout->tex_count; slot_index += 1u) {
        const StaHudTexSlotLayout *tex_slot = &group_layout->slots[slot_index];
        f32 base_matrix[6];
        f32 rot_matrix[6];
        f32 final_matrix[6];
        f32 scaled_rect[4];
        u8 rgba_bytes[4];

        rgba_bytes[0] = MovieUi_ScaleColorToGs(sprite_desc->red);
        rgba_bytes[1] = MovieUi_ScaleColorToGs(sprite_desc->green);
        rgba_bytes[2] = MovieUi_ScaleColorToGs(sprite_desc->blue);
        rgba_bytes[3] = MovieUi_ScaleColorToGs(sprite_desc->alpha);

        MovieUi_ComputeScaledSpriteRect(sprite_desc, tex_slot, scaled_rect);
        memcpy(base_matrix, kMovieSpriteBaseMatrix, sizeof(base_matrix));
        MovieUi_BuildRotationMatrix2D(rot_matrix, sprite_desc->rot_angle);
        MovieUi_MulMatrix2D(final_matrix, base_matrix, rot_matrix);
        final_matrix[4] = sprite_desc->pos_x;
        final_matrix[5] = sprite_desc->pos_y;

        MovieUi_DrawQuadSection(
            tex_slot->tex_entry,
            scaled_rect,
            &tex_slot->uv_rect,
            rgba_bytes,
            final_matrix,
            0
        );
    }
}

void MovieUi_DrawCursorArrows(
    s32 left_x,
    s32 left_y,
    s32 right_x,
    s32 right_y,
    f32 unused_pad_a,
    f32 unused_pad_b,
    f32 alpha_level
) {
    const StaHudTexTableLayout *tex_table = MovieUi_AsTexTable(SceneEntity_GetBody(0));
    const StaHudTexSlotLayout *slot = &tex_table->groups[16].slots[0];
    f32 quad_matrix[6];
    u8 arrow_color[4];
    f32 sin_offset;

    (void)unused_pad_a;
    (void)unused_pad_b;
    memcpy(quad_matrix, kMovieCursorQuadMatrix, sizeof(quad_matrix));

    gMovieCursorPulsePhase += 0.1f;
    arrow_color[0] = 0x80u;
    arrow_color[1] = 0x80u;
    arrow_color[2] = 0x80u;
    arrow_color[3] = (u8)(u32)(alpha_level / 2.0f);

    sin_offset = sinf(gMovieCursorPulsePhase);
    quad_matrix[4] = (f32)left_x + (6.0f * sin_offset);
    quad_matrix[5] = (f32)left_y;
    MovieUi_DrawQuadSection(
        slot->tex_entry,
        &slot->screen_rect,
        &slot->uv_rect,
        arrow_color,
        quad_matrix,
        0
    );

    sin_offset = sinf(gMovieCursorPulsePhase);
    quad_matrix[4] = (f32)right_x - (6.0f * sin_offset);
    quad_matrix[5] = (f32)right_y;
    MovieUi_DrawQuadSection(
        slot->tex_entry,
        &slot->screen_rect,
        &slot->uv_rect,
        arrow_color,
        quad_matrix,
        1
    );
}

void MovieUi_DrawScrollBar(
    const StaVec4f *bounds_rect,
    s32 min_index,
    s32 max_index,
    s32 cur_index
) {
    f32 thumb_height;

    if (max_index == 0) {
        return;
    }

    {
        f32 inv_span = 1.0f / (f32)(max_index - (min_index - 1));
        f32 total_height = bounds_rect->w - bounds_rect->y;
        thumb_height = inv_span * total_height;

        if (min_index == max_index) {
            gMovieScrollBarFillWidth = 0.0f;
        } else {
            f32 step_per_item = thumb_height;

            if (thumb_height < 10.0f) {
                step_per_item = (total_height - 10.0f) / (f32)(max_index - min_index);
                thumb_height = 10.0f;
            }
            if (max_index < cur_index + min_index) {
                gMovieScrollBarFillWidth = step_per_item * (f32)(max_index - min_index);
            } else {
                s32 clamped_index = (cur_index >= 0) ? cur_index : 0;
                gMovieScrollBarFillWidth = (f32)clamped_index * step_per_item;
            }
        }
    }

    MovieUi_DrawScrollThumbSlices(bounds_rect, gMovieScrollBarFillWidth, thumb_height);
}

void MovieUi_DrawItemIconSlot(void *sprite_entry, s32 slot_index, u32 tex_group_id) {
    StaHudSpriteDesc *sprite_desc = MovieUi_AsSpriteDescMut(sprite_entry);
    StaHudTexGroupLayout tex_group;
    StaHudTexSlotLayout *icon_slot = &gHudItemIconTexSlots[slot_index];
    StaHudRgbaColor *slot_color = &gHudItemIconColors[slot_index];
    u8 next_alpha;

    memset(&tex_group, 0, sizeof(tex_group));
    icon_slot->slot_id = tex_group_id;
    tex_group.tex_count = 1u;
    tex_group.slots = icon_slot;

    sprite_desc->pivot_scale_x = 1.0f;
    sprite_desc->pivot_scale_y = 1.0f;

    slot_color->red = 0xFFu;
    slot_color->green = 0xFFu;
    slot_color->blue = 0xFFu;
    next_alpha = (slot_color->alpha >= 0xD1u) ? 0xFFu : (u8)(slot_color->alpha + 0x20u);
    slot_color->alpha = next_alpha;

    sprite_desc->red = slot_color->red;
    sprite_desc->green = slot_color->green;
    sprite_desc->blue = slot_color->blue;
    sprite_desc->alpha = slot_color->alpha;

    if (icon_slot->tex_entry != NULL) {
        MovieUi_DrawSpriteTransformEntry(sprite_desc, &tex_group);
    } else {
        memset(slot_color, 0, sizeof(*slot_color));
    }
}

void MovieUi_LoadItemIconSlot(s32 item_id, s32 slot_index) {
    char name_buf[256];
    StaHudTexSlotLayout *icon_slot = &gHudItemIconTexSlots[slot_index];
    StaSoundBankChunkRef **bank_slot = &gHudItemIconBanks[slot_index];

    if (item_id <= 0) {
        if (*bank_slot != NULL &&
            (((*bank_slot)->state_flags & 0x04u) != 0u) &&
            icon_slot->tex_entry != NULL) {
            TexManager_ReleaseEntry(icon_slot->tex_entry);
            icon_slot->tex_entry = NULL;
            gHudItemIconIds[slot_index] = -1;
            *bank_slot = NULL;
        }
        return;
    }

    if (gHudItemIconIds[slot_index] != item_id) {
        if (*bank_slot != NULL && (((*bank_slot)->state_flags & 0x02u) != 0u)) {
            return;
        }
        gHudItemIconIds[slot_index] = item_id;
        if (*bank_slot != NULL &&
            (((*bank_slot)->state_flags & 0x04u) != 0u) &&
            icon_slot->tex_entry != NULL) {
            TexManager_ReleaseEntry(icon_slot->tex_entry);
            icon_slot->tex_entry = NULL;
        }

        memset(name_buf, 0, sizeof(name_buf));
        sprintf(name_buf, "item/imgs%04d.tdc", gHudItemIconIds[slot_index]);
        *bank_slot = SoundBank_RequestLoad(name_buf, slot_index);

        icon_slot->screen_rect.x = 4.0f;
        icon_slot->screen_rect.y = 4.0f;
        icon_slot->screen_rect.z = 50.0f;
        icon_slot->screen_rect.w = 50.0f;
        icon_slot->uv_rect.x = 0.0f;
        icon_slot->uv_rect.y = 0.0f;
        icon_slot->uv_rect.z = 64.0f;
        icon_slot->uv_rect.w = 64.0f;
    }

    if (*bank_slot != NULL &&
        (((*bank_slot)->state_flags & 0x02u) == 0u) &&
        (((*bank_slot)->state_flags & 0x04u) == 0u) &&
        (((*bank_slot)->state_flags & 0x01u) != 0u)) {
        sprintf(name_buf, "imgs%04d", gHudItemIconIds[slot_index]);
        if ((*bank_slot)->chunk != NULL) {
            icon_slot->tex_entry = TexManager_FindInBank(
                Tex_HashName(name_buf),
                (*bank_slot)->chunk
            );
            (*bank_slot)->state_flags =
                (u8)(((*bank_slot)->state_flags & ~0x04u) | 0x04u);
        }
    }
}

void MovieUi_DrawOverlayQuad(void *overlay_quad) {
    StaHudSpriteDesc *sprite_desc = MovieUi_AsSpriteDescMut(overlay_quad);
    StaHudTexGroupLayout tex_group;

    memset(&tex_group, 0, sizeof(tex_group));

    if (gHudOverlayTexSlot.tex_entry == NULL) {
        memset(&gHudOverlayTintColor, 0, sizeof(gHudOverlayTintColor));
        return;
    }

    gHudOverlayTintColor.alpha = (gHudOverlayTintColor.alpha >= 0xD1u)
                                     ? 0xFFu
                                     : (u8)(gHudOverlayTintColor.alpha + 0x20u);
    gHudOverlayTintColor.red = 0xFFu;
    gHudOverlayTintColor.green = 0xFFu;
    gHudOverlayTintColor.blue = 0xFFu;

    tex_group.tex_count = 1u;
    tex_group.slots = &gHudOverlayTexSlot;

    sprite_desc->pivot_scale_x = 1.0f;
    sprite_desc->pivot_scale_y = 1.0f;
    sprite_desc->red = gHudOverlayTintColor.red;
    sprite_desc->green = gHudOverlayTintColor.green;
    sprite_desc->blue = gHudOverlayTintColor.blue;
    sprite_desc->alpha = (u8)(((s32)sprite_desc->alpha * (s32)gHudOverlayTintColor.alpha) / 128);

    MovieUi_DrawSpriteTransformEntry(sprite_desc, &tex_group);
}

void MovieScene_DrawResourceOverlay(s32 slot_flag) {
    MovieScene_LoadOverlayTexture(
        slot_flag,
        0,
        &gHudResourceOverlayId,
        "mapsheet/ms%04d.tdc",
        "ms%04d",
        256.0f
    );
}

void MovieScene_LoadAreaMapOverlay(s32 map_id) {
    MovieScene_LoadOverlayTexture(
        map_id,
        0,
        &gHudAreaMapOverlayId,
        "area/m%04d.tdc",
        "m%04d",
        128.0f
    );
}

void MovieScene_LoadCharPortraitOverlay(s32 char_id) {
    MovieScene_LoadOverlayTexture(
        char_id,
        1,
        &gHudCharPortraitOverlayId,
        "chrimg/cimg%04d.tdc",
        "cimg%04d",
        128.0f
    );
}

void MovieScene_LoadItemIconOverlay(s32 item_id) {
    MovieScene_LoadOverlayTexture(
        item_id,
        1,
        &gHudItemIconOverlayId,
        "item/img%04d.tdc",
        "img%04d",
        128.0f
    );
}

s32 SceneUi_IsInputTransitionBusy(void) {
    if (gHudOverlayBankPtr != NULL && ((gHudOverlayBankPtr->state_flags & 0x02u) != 0u)) {
        return 1;
    }

    gHudItemIconOverlayId = -1;
    gHudCharPortraitOverlayId = -1;
    gHudAreaMapOverlayId = -1;
    gHudResourceOverlayId = -1;
    return 0;
}
