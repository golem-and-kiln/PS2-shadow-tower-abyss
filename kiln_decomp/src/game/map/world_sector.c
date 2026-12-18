#include "common.h"

#include <math.h>
#include <string.h>

#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/world_sector.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define WORLD_SECTOR_SLOT_COUNT_A        4
#define WORLD_SECTOR_SLOT_COUNT_B        16
#define WORLD_SECTOR_SLOT_COUNT_D        64
#define WORLD_SECTOR_RECORD_LIMIT        0x400
#define WORLD_SECTOR_FALL_LIMIT          29000.0f
#define WORLD_SECTOR_FLOOR_FALLBACK      50000.0f
#define WORLD_SECTOR_PROBE_HEIGHT        15000.0f
#define WORLD_SECTOR_GRAVITY_ACCEL       50.0f
#define WORLD_SECTOR_INTERACT_MAX_Z      330.0f
#define WORLD_SECTOR_INTERACT_MAX_X      150.0f
#define WORLD_SECTOR_INTERACT_MAX_Y      100.0f
#define WORLD_SECTOR_INIT_BEST_DIST      100000000.0f
#define WORLD_SECTOR_LOCKOUT_FRAMES      45u
#define WORLD_SECTOR_FLAG_ACTIVE         0x01u
#define WORLD_SECTOR_FLAG_IN_WORLD       0x02u
#define WORLD_SECTOR_FLAG_HIGHLIGHT      0x04u
#define WORLD_SECTOR_FLAG_ANIM_LOOP      0x08u
#define WORLD_SECTOR_FLAG_ANIM_ONESHOT   0x10u
#define WORLD_SECTOR_FLAG_ANIM_PAUSED    0x20u
#define WORLD_SECTOR_FLAG_FALLING        0x40u
#define WORLD_SECTOR_FLAG_VISIBLE        0x80u
#define WORLD_SECTOR_AUX_NO_ROOT_SYNC    0x01u
#define WORLD_SECTOR_AUX_DIRECT_LOCAL    0x02u
#define WORLD_SECTOR_AUX_MOUNTED_ITEM    0x04u

static StaWorldSectorSlot *WorldSector_SlotFromArea(StaAreaStageItemSlot *area_slot) {
    void *raw_slot = area_slot;
    return raw_slot;
}

static StaAreaStageItemSlot *WorldSector_AreaFromSlot(StaWorldSectorSlot *sector_slot) {
    void *raw_slot = sector_slot;
    return raw_slot;
}

static void WorldSector_CopyVec4ToVu0(sceVu0FVECTOR dst_vec, const StaVec4f *src_vec) {
    memcpy(dst_vec, src_vec, sizeof(StaVec4f));
}

static void WorldSector_CopyVu0ToVec4(StaVec4f *dst_vec, const sceVu0FVECTOR src_vec) {
    memcpy(dst_vec, src_vec, sizeof(StaVec4f));
}

static void WorldSector_CopyMat44ToVu0(sceVu0FMATRIX dst_mat, const StaMat44 *src_mat) {
    memcpy(dst_mat, src_mat, sizeof(StaMat44));
}

static void WorldSector_CopyVu0ToMat44(StaMat44 *dst_mat, const sceVu0FMATRIX src_mat) {
    memcpy(dst_mat, src_mat, sizeof(StaMat44));
}

static void WorldSector_AddVec4(StaVec4f *dst_vec, const StaVec4f *left_vec, const StaVec4f *right_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    WorldSector_CopyVec4ToVu0(vu0_left, left_vec);
    WorldSector_CopyVec4ToVu0(vu0_right, right_vec);
    sceVu0AddVector(vu0_dst, vu0_left, vu0_right);
    WorldSector_CopyVu0ToVec4(dst_vec, vu0_dst);
}

static void WorldSector_SubVec4(StaVec4f *dst_vec, const StaVec4f *left_vec, const StaVec4f *right_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_left;
    sceVu0FVECTOR vu0_right;

    WorldSector_CopyVec4ToVu0(vu0_left, left_vec);
    WorldSector_CopyVec4ToVu0(vu0_right, right_vec);
    sceVu0SubVector(vu0_dst, vu0_left, vu0_right);
    WorldSector_CopyVu0ToVec4(dst_vec, vu0_dst);
}

static void WorldSector_CopyVec4(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0FVECTOR vu0_dst;
    sceVu0FVECTOR vu0_src;

    WorldSector_CopyVec4ToVu0(vu0_src, src_vec);
    sceVu0CopyVector(vu0_dst, vu0_src);
    WorldSector_CopyVu0ToVec4(dst_vec, vu0_dst);
}

static s32 WorldSector_ResolveChannelIndex(const void *channel_unit) {
    s32 channel_index = -1;

    if ((const void *)gChannelRegistry.primary_slot == channel_unit) {
        channel_index = 0;
    }
    if ((const void *)gChannelRegistry.secondary_slot == channel_unit) {
        channel_index = 1;
    }
    return channel_index;
}

static u32 WorldSector_ResolveAltChannelIndex(void) {
    s32 matched_slot = -1;

    if ((void *)gChannelRegistry.primary_slot == (void *)gSoundAreaPackNodePtr) {
        matched_slot = 0;
    }
    if ((void *)gChannelRegistry.secondary_slot == (void *)gSoundAreaPackNodePtr) {
        matched_slot = 1;
    }
    return (matched_slot == 0) ? 1u : 0u;
}

static void WorldSector_RebuildSlotWorldMatrix(StaWorldSectorSlot *sector_slot) {
    if (sector_slot == NULL || sector_slot->item_id == -1) {
        return;
    }
    if ((sector_slot->flags_a9 & WORLD_SECTOR_AUX_DIRECT_LOCAL) != 0u) {
        Math_BuildTransformMatrix(
            &sector_slot->world_mat,
            &sector_slot->local_pos,
            &sector_slot->local_rot,
            &sector_slot->local_scale
        );
    } else {
        const StaWorldSectorStageRecord *stage_rec = WorldSector_GetStageItemRecord(sector_slot->item_id);
        StaMat44 local_mat;
        sceVu0FMATRIX vu0_world;
        sceVu0FMATRIX vu0_local;

        if (stage_rec == NULL) {
            return;
        }
        Math_BuildTransformMatrix(
            &local_mat,
            &stage_rec->local_pos,
            &stage_rec->local_rot,
            &stage_rec->local_scale
        );
        Math_BuildTransformMatrix(
            &sector_slot->world_mat,
            &sector_slot->local_pos,
            &sector_slot->local_rot,
            &sector_slot->local_scale
        );
        WorldSector_CopyMat44ToVu0(vu0_world, &sector_slot->world_mat);
        WorldSector_CopyMat44ToVu0(vu0_local, &local_mat);
        sceVu0MulMatrix(vu0_world, vu0_world, vu0_local);
        WorldSector_CopyVu0ToMat44(&sector_slot->world_mat, vu0_world);
    }
    WorldSector_AddVec4(
        &sector_slot->world_mat.rows[3],
        &sector_slot->world_mat.rows[3],
        &sector_slot->anchor_offset
    );
}

/* 0x001AC0F0 */
s32 StageItem_FindMountedSlotPos(s32 owner_id, u32 sub_key, StaVec4f *out_pos) {
    u32 target_sub_key = sub_key & 0xFFFFu;
    StaAreaStageItemSlot *pools[2];
    s32 pool_index;
    s32 slot_index;

    WorldSector_CopyVec4(out_pos, &gWorldZeroVec4);
    if (target_sub_key == 0u) {
        return 0;
    }

    pools[0] = gStageItemSlotsGroupD;
    pools[1] = gStageItemSlotsGroupE;

    for (pool_index = 0; pool_index < 2; pool_index += 1) {
        for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
            StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(&pools[pool_index][slot_index]);

            if (sector_slot->slot_kind != 0 || (sector_slot->flags_a9 & WORLD_SECTOR_AUX_MOUNTED_ITEM) != 0u) {
                continue;
            }
            if (sector_slot->channel_ref == NULL || *sector_slot->channel_ref == NULL) {
                continue;
            }
            if (sector_slot->item_id == -1) {
                continue;
            }
            if ((*sector_slot->channel_ref)->unit_id != (u32)owner_id) {
                continue;
            }
            if ((u32)sector_slot->sub_key != target_sub_key) {
                continue;
            }
            WorldSector_AddVec4(out_pos, &sector_slot->local_pos, &sector_slot->anchor_offset);
            return 1;
        }
    }
    return 0;
}

/* 0x001AC200 */
void WorldSector_EvaluateInteractableSlot(void *slot_ptr, void **best_slot, f32 *best_score) {
    StaWorldSectorSlot *sector_slot = slot_ptr;
    sceVu0FVECTOR probe_vec;
    sceVu0FVECTOR cam_vec;
    sceVu0FMATRIX cam_mat;
    f32 abs_x;
    f32 abs_y;
    f32 score;

    if (sector_slot->item_id == -1 ||
        (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) == 0u ||
        (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_HIGHLIGHT) != 0u ||
        sector_slot->lockout_timer != 0u) {
        return;
    }

    if (sector_slot->bounds_data != NULL) {
        sceVu0FVECTOR min_vec;
        sceVu0FVECTOR max_vec;
        sceVu0FMATRIX world_mat;

        WorldSector_CopyVec4ToVu0(min_vec, &sector_slot->bounds_data->min_vec);
        WorldSector_CopyVec4ToVu0(max_vec, &sector_slot->bounds_data->max_vec);
        sceVu0InterVector(probe_vec, min_vec, max_vec, 0.5f);
        probe_vec[3] = 1.0f;
        WorldSector_CopyMat44ToVu0(world_mat, &sector_slot->world_mat);
        sceVu0ApplyMatrix(probe_vec, world_mat, probe_vec);
    } else {
        sceVu0FVECTOR row_pos;

        WorldSector_CopyVec4ToVu0(row_pos, &sector_slot->world_mat.rows[3]);
        sceVu0CopyVector(probe_vec, row_pos);
    }

    WorldSector_CopyMat44ToVu0(cam_mat, &gPlayerCameraMatrix);
    sceVu0ApplyMatrix(cam_vec, cam_mat, probe_vec);
    if (cam_vec[2] < 0.0f || cam_vec[2] > WORLD_SECTOR_INTERACT_MAX_Z) {
        return;
    }
    if (fabsf(cam_vec[0]) > WORLD_SECTOR_INTERACT_MAX_X ||
        fabsf(cam_vec[1]) > WORLD_SECTOR_INTERACT_MAX_Y) {
        return;
    }

    abs_x = fabsf(cam_vec[0]);
    abs_y = fabsf(cam_vec[1]);
    score = (10.0f * abs_x) + (2.0f * cam_vec[2]) + (10.0f * abs_y);
    if (score < *best_score) {
        *best_score = score;
        *best_slot = slot_ptr;
    }
}

/* 0x001AC3E0 */
void *WorldSector_FindNearestInteractableItem(void) {
    void *best_slot = NULL;
    f32 best_score = WORLD_SECTOR_INIT_BEST_DIST;
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_EvaluateInteractableSlot(&gStageItemSlotsGroupD[slot_index], &best_slot, &best_score);
        WorldSector_EvaluateInteractableSlot(&gStageItemSlotsGroupE[slot_index], &best_slot, &best_score);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_EvaluateInteractableSlot(&gStageItemSlotsGroupB[slot_index], &best_slot, &best_score);
        WorldSector_EvaluateInteractableSlot(&gStageItemSlotsGroupC[slot_index], &best_slot, &best_score);
    }
    return best_slot;
}

static void WorldSector_ShiftSlotPosition(StaAreaStageItemSlot *area_slot, const StaVec4f *offset) {
    StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(area_slot);

    if (sector_slot->item_id == -1) {
        return;
    }
    WorldSector_AddVec4(&sector_slot->anchor_offset, &sector_slot->anchor_offset, offset);
    WorldSector_RebuildSlotWorldMatrix(sector_slot);
}

/* 0x001AC4A0 */
void StageItem_ShiftAllPositions(const StaVec4f *offset) {
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_ShiftSlotPosition(&gStageItemSlotsGroupD[slot_index], offset);
        WorldSector_ShiftSlotPosition(&gStageItemSlotsGroupE[slot_index], offset);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_ShiftSlotPosition(&gStageItemSlotsGroupB[slot_index], offset);
        WorldSector_ShiftSlotPosition(&gStageItemSlotsGroupC[slot_index], offset);
    }
}

static void WorldSector_SetAllNodeActiveFlags(StaWorldSectorSlot *sector_slot, u32 enabled) {
    s32 bank_index;

    if (sector_slot->sound_node != NULL) {
        SceneNode_SetFlagBit2(sector_slot->sound_node, enabled);
    }
    if (sector_slot->sub_sound_node != NULL) {
        if (enabled == 0u || PlayerState_IsControlFlagA0Set() != 0u) {
            SceneNode_SetFlagBit2(sector_slot->sub_sound_node, enabled);
            if (enabled != 0u) {
                ShaderFx_SetLayerLoopFlag(sector_slot->sub_sound_node, 1u);
            }
        }
    }
    for (bank_index = 0; bank_index < 4; bank_index += 1) {
        if (sector_slot->bank_nodes[bank_index] != NULL) {
            SceneNode_SetFlagBit2(sector_slot->bank_nodes[bank_index], enabled);
        }
    }
}

static void WorldSector_EnableHighlightEffects(StaWorldSectorSlot *sector_slot, u32 *render_flags_out) {
    s32 bank_index;

    if (sector_slot->sound_node != NULL) {
        ShaderFx_SetLayerLoopFlag(sector_slot->sound_node, 1u);
    }
    for (bank_index = 0; bank_index < 4; bank_index += 1) {
        if (sector_slot->bank_nodes[bank_index] != NULL) {
            ShaderFx_SetLayerLoopFlag(sector_slot->bank_nodes[bank_index], 1u);
        }
    }
    GsDma_BeginPacketLayer(5, 0u);
    if ((sector_slot->item_id / 100) == 3) {
        *render_flags_out |= (1u << 21);
    }
}

static void WorldSector_SubmitStageLightPacket(const StaWorldSectorSlot *sector_slot) {
    const StaStageSlot *stage_light = NULL;

    if (sector_slot->stage_light_id != -1 &&
        sector_slot->channel_ref != NULL &&
        *sector_slot->channel_ref != NULL) {
        const void *bank_raw = *sector_slot->channel_ref;
        stage_light = StageBank_FindActiveSlot(bank_raw, sector_slot->stage_light_id);
    }

    if (stage_light != NULL) {
        StaVec4f packed_color;
        const void *slot_raw = stage_light;
        const u8 *slot_bytes = slot_raw;
        StaVec4f light_pos;

        VoiceBank_PackLightColor(&packed_color, slot_bytes + 0x20);
        memcpy(&light_pos, slot_bytes + 0x10, sizeof(light_pos));
        VoiceBank_SubmitLightPacket(&packed_color, &light_pos);
    } else {
        VoiceBank_SubmitDefaultLightPacket();
    }
}

static const StaLightRig *WorldSector_SelectSlotLightRig(const StaWorldSectorSlot *sector_slot) {
    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_HIGHLIGHT) != 0u) {
        if (sector_slot->channel_ref != NULL &&
            *sector_slot->channel_ref != NULL &&
            sector_slot->light_rig_index != -1) {
            return &(*sector_slot->channel_ref)->light_rigs[sector_slot->light_rig_index];
        }
        const void *hud_rig = PlayerEquipCore_GetHudState();
        return hud_rig;
    }

    if (sector_slot->light_rig_index != -1 && sector_slot->channel_ref != NULL) {
        return &(*sector_slot->channel_ref)->light_rigs[sector_slot->light_rig_index];
    }
    return &gDefaultLightRig;
}

static void WorldSector_UploadAndDrawSlot(const StaWorldSectorSlot *sector_slot, u32 render_flags) {
    StaWorldSectorModelHandle *model_handle = sector_slot->model_handle;
    StaWorldSectorModelInst *model_inst = model_handle->inst;
    StaWorldSectorModelHeader *model_hdr = model_inst->holder->model_hdr;
    const void *model_raw = model_handle;
    void *raw_pose = AnimBank_BindActiveChannel(model_raw);
    StaWorldSectorPoseBank *pose_bank = raw_pose;
    const StaLightRig *selected_rig = WorldSector_SelectSlotLightRig(sector_slot);

    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_HIGHLIGHT) != 0u && sector_slot->item_id == 0x14A) {
        pose_bank->nodes[2].flags[0] = (u8)((pose_bank->nodes[2].flags[0] & (u8)~0x08u) | 0x08u);
        pose_bank->nodes[16].flags[0] = (u8)((pose_bank->nodes[16].flags[0] & (u8)~0x08u) | 0x08u);
    }

    if (sector_slot->fade_alpha < 1.0f) {
        StaLightRig scaled_rig;

        memcpy(&scaled_rig, selected_rig, sizeof(scaled_rig));
        LightRig_ScaleIntensities(&scaled_rig, sector_slot->fade_alpha);
        ShaderFx_SubmitChannelLights(
            pose_bank,
            &scaled_rig,
            model_hdr,
            &pose_bank->nodes[0],
            0u,
            2u,
            1u
        );
    } else {
        u32 rig_word = 0u;

        memcpy(&rig_word, &selected_rig, sizeof(rig_word));
        ShaderFx_ApplyChannelLights(
            pose_bank,
            rig_word,
            model_hdr,
            &pose_bank->nodes[0],
            0u,
            2u
        );
    }

    if ((sector_slot->render_flags & 0x8000u) != 0u) {
        ModelRender_DrawMeshSimple(model_hdr, model_inst, pose_bank, render_flags);
    } else {
        ModelRender_DrawMesh(model_hdr, model_inst, pose_bank, render_flags);
    }
}

/* 0x001AC820 */
void WorldSector_DrawSlot(void *slot_ptr, StaWorldSectorFilterFn filter_fn, s32 check_vis) {
    StaWorldSectorSlot *sector_slot = slot_ptr;
    u32 render_flags;

    if (sector_slot->item_id == -1 || (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) == 0u) {
        return;
    }

    WorldSector_SetAllNodeActiveFlags(sector_slot, 0u);
    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_VISIBLE) == 0u) {
        return;
    }
    if (filter_fn(sector_slot->model_handle, sector_slot->render_flags) != 0) {
        return;
    }

    if (check_vis != 0) {
        void *channel_ref_raw = sector_slot->channel_ref;
        if (WorldSector_IsSlotVisible(channel_ref_raw, sector_slot->vis_bit) == 0) {
            return;
        }
    }

    if (sector_slot->channel_ref != NULL && *sector_slot->channel_ref != NULL) {
        MapStream_ApplyUnitFovScale(*sector_slot->channel_ref);
    }

    render_flags = sector_slot->render_flags & ~(1u << 20);
    if (sector_slot->fade_alpha < 1.0f) {
        render_flags |= (1u << 4) | (1u << 20);
    }

    WorldSector_SetAllNodeActiveFlags(sector_slot, 1u);
    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_HIGHLIGHT) != 0u) {
        WorldSector_EnableHighlightEffects(sector_slot, &render_flags);
    }

    WorldSector_SubmitStageLightPacket(sector_slot);
    WorldSector_UploadAndDrawSlot(sector_slot, render_flags);

    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_HIGHLIGHT) != 0u) {
        DrawLayer_Pop();
    }
}

/* 0x001ACD90 */
s32 WorldSector_IsSlotVisible(u32 **anchor_ref, s32 vis_bit) {
    const void *unit_raw;
    const StaWorldSectorChannelUnit *unit_data;
    s32 bit_index;
    s16 slot_index;
    u32 vis_mask = 0u;
    u32 extra_vis = 0u;

    if (anchor_ref == NULL || *anchor_ref == NULL) {
        return 0;
    }

    unit_raw = *anchor_ref;
    unit_data = unit_raw;
    if ((unit_data->active_flags & 1u) == 0u) {
        return 0;
    }

    bit_index = (s16)vis_bit;
    if (bit_index == -1) {
        return 1;
    }

    slot_index = (unit_data->override_slot == -2) ? unit_data->active_slot : unit_data->override_slot;
    if (slot_index != -1) {
        vis_mask = unit_data->vis_masks[slot_index];
    }

    if (gSoundAreaPackNodePtr != NULL && *gSoundAreaPackNodePtr != NULL) {
        const StaWorldSectorChannelUnit *pack_unit = *gSoundAreaPackNodePtr;
        if (pack_unit != unit_data && pack_unit->active_slot != -1) {
            extra_vis = pack_unit->vis_masks[pack_unit->active_slot + 0x20];
        }
    }

    if (slot_index == -1) {
        return ((extra_vis & (1u << bit_index)) != 0u) ? 1 : 0;
    }
    return ((vis_mask & (1u << bit_index)) != 0u) ? 1 : 0;
}

/* 0x001ACEB0 */
void WorldSector_DrawAllSlots(StaWorldSectorFilterFn filter_fn) {
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_DrawSlot(&gStageItemSlotsGroupD[slot_index], filter_fn, 1);
        WorldSector_DrawSlot(&gStageItemSlotsGroupE[slot_index], filter_fn, 1);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_DrawSlot(&gStageItemSlotsGroupB[slot_index], filter_fn, 0);
        WorldSector_DrawSlot(&gStageItemSlotsGroupC[slot_index], filter_fn, 0);
    }

    gMeshRenderFlagsPrimary = (u8)((gMeshRenderFlagsPrimary & (u8)~0x10u) | 0x10u);
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        WorldSector_DrawSlot(&gStageItemSlotsGroupA[slot_index], filter_fn, 0);
    }
    gMeshRenderFlagsPrimary &= (u8)~0x10u;

    GsDma_FlushActivePacket();
}

/* 0x001ACFE0 */
s32 WorldSector_FilterPassTransparent(void *model_inst, u32 render_flags) {
    if ((render_flags & 0x08u) != 0u) {
        return 1;
    }
    ShaderFx_FilterSlotPass(model_inst, render_flags, 3u);
    return 0;
}

/* 0x001AD030 */
s32 WorldSector_FilterPassOpaque(void *model_inst, u32 render_flags) {
    if ((render_flags & 0x04u) == 0u) {
        return 1;
    }
    ShaderFx_FilterSlotPass(model_inst, render_flags, 0u);
    return 0;
}

/* 0x001AD080 */
void WorldSector_RenderAllPasses(void) {
    WorldSector_DrawAllSlots(WorldSector_FilterPassOpaque);
    WorldSector_DrawAllSlots(WorldSector_FilterPassTransparent);
    ShaderFx_FlushPass();
}

static void WorldSector_StartSlotAnimInternal(void *item_node, u32 anim_slot_index, u32 loop_flag) {
    StaWorldSectorSlot *sector_slot = item_node;
    StaWorldSectorModelInst *model_inst;
    StaWorldSectorModelHeader *model_hdr;
    u32 resolved_anim_id;

    if (sector_slot == NULL || (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) == 0u) {
        return;
    }

    if (sector_slot->model_handle == NULL || sector_slot->model_handle->inst == NULL) {
        return;
    }
    model_inst = sector_slot->model_handle->inst;
    model_hdr = model_inst->holder->model_hdr;
    if (sector_slot->anim_bank_offset != 0u) {
        resolved_anim_id = anim_slot_index & 0xFFu;
    } else {
        const u8 *anim_map = model_hdr->geom_table[0];
        resolved_anim_id = anim_map[(sector_slot->anim_bank_offset << 4) + anim_slot_index];
    }

    if (model_hdr->clip_count == 0u) {
        return;
    }

    AnimPlayer_StartBlendMotion(
        model_inst,
        (s32)(s16)resolved_anim_id,
        1.0f,
        0.0f,
        0.0f
    );
    sector_slot->flags_a8 = (u8)((sector_slot->flags_a8 & (u8)~0x38u) | ((loop_flag & 1u) << 4));
}

/* 0x001AD0C0 */
void WorldSector_StartItemAnim(void *item_node, u32 anim_slot_index) {
    WorldSector_StartSlotAnimInternal(item_node, anim_slot_index, 0u);
}

/* 0x001AD1C0 */
void WorldSector_StartItemLoopAnim(void *item_node, u32 anim_slot_index) {
    WorldSector_StartSlotAnimInternal(item_node, anim_slot_index, 1u);
}

/* 0x001AD2C0 */
void WorldSector_AnimEventCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
) {
    const StaWorldSectorEventDesc *event_info = event_desc;
    void *spawned_node;

    UNUSED(cur_time);
    if (is_start == 0u) {
        return;
    }

    if (event_info->event_kind == 0u) {
        EquipAnim_PlayTriggerVoice(anim_ctx, (u8)sub_idx, event_desc, payload_words);
    } else if (event_info->event_kind == 1u) {
        spawned_node = EquipAnim_SpawnTriggerEffect(
            anim_ctx,
            NULL,
            anim_id,
            (u8)sub_idx,
            event_desc,
            payload_words
        );
        if (spawned_node == NULL) {
            return;
        }
        SceneNode_BindEntryHandle(spawned_node, gPlayerSession);
        if (event_info->hit_flag == 0xFFFFu) {
            StaActorOpsTraceHit hit_desc;

            PlayerCamera_FillHitDescriptor(&hit_desc);
            SceneNode_SetTailData(spawned_node, &hit_desc);
        }
    }
}

static void WorldSector_ClearQueueIfActive(StaAreaStageItemSlot *area_slot) {
    StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(area_slot);

    if (sector_slot->item_id != -1 && (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) != 0u) {
        AnimPlayer_ClearChannelQueue(sector_slot->model_handle);
    }
}

/* 0x001AD390 */
void WorldSector_ClearAllChannelQueues(void) {
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_ClearQueueIfActive(&gStageItemSlotsGroupD[slot_index]);
        WorldSector_ClearQueueIfActive(&gStageItemSlotsGroupE[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_ClearQueueIfActive(&gStageItemSlotsGroupB[slot_index]);
        WorldSector_ClearQueueIfActive(&gStageItemSlotsGroupC[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        WorldSector_ClearQueueIfActive(&gStageItemSlotsGroupA[slot_index]);
    }
}

static s32 WorldSector_StepSlotAnim(
    StaWorldSectorSlot *sector_slot,
    const StaWorldSectorModelHeader *model_hdr,
    f32 delta_time
) {
    StaWorldSectorModelInst *model_inst = sector_slot->model_handle->inst;
    f32 clip_duration;
    s32 dispatch_events = 0;

    if (model_hdr->clip_count == 0u ||
        (sector_slot->flags_a8 & (WORLD_SECTOR_FLAG_ANIM_LOOP | WORLD_SECTOR_FLAG_ANIM_ONESHOT)) == 0u) {
        return 0;
    }

    clip_duration = AnimPlayer_GetChannelScale(model_hdr, model_inst->clip_id);
    model_inst->prev_time = model_inst->cur_time;
    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ANIM_PAUSED) == 0u) {
        model_inst->cur_time += delta_time * model_inst->rate;
    }

    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ANIM_LOOP) != 0u) {
        dispatch_events = 1;
        if (model_inst->cur_time > clip_duration) {
            model_inst->cur_time -= clip_duration;
        }
    } else if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ANIM_ONESHOT) != 0u) {
        sector_slot->flags_a8 &= (u8)~WORLD_SECTOR_FLAG_ANIM_ONESHOT;
        if (model_inst->cur_time > clip_duration) {
            model_inst->cur_time = clip_duration;
            sector_slot->flags_a8 |= WORLD_SECTOR_FLAG_ANIM_PAUSED;
        }
    }

    AnimPlayer_AdvanceActiveChannel(model_inst, model_inst->clip_id, model_inst->cur_time);
    return dispatch_events;
}

static void WorldSector_StepSlotFall(StaWorldSectorSlot *sector_slot, f32 delta_time) {
    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_FALLING) == 0u) {
        return;
    }

    sector_slot->fall_velocity += WORLD_SECTOR_GRAVITY_ACCEL * delta_time;
    sector_slot->local_pos.y += sector_slot->fall_velocity;
    if (sector_slot->local_pos.y > sector_slot->floor_y_limit) {
        sector_slot->local_pos.y = sector_slot->floor_y_limit - 1.0f;
        sector_slot->flags_a8 &= (u8)~WORLD_SECTOR_FLAG_FALLING;
    }
    if (sector_slot->local_pos.y > WORLD_SECTOR_FALL_LIMIT) {
        sector_slot->local_pos.y = WORLD_SECTOR_FALL_LIMIT;
        sector_slot->flags_a8 &= (u8)~WORLD_SECTOR_FLAG_FALLING;
    }
    WorldSector_RebuildSlotWorldMatrix(sector_slot);
}

static void WorldSector_UpdateSlotSoundNodes(
    const StaWorldSectorSlot *sector_slot,
    const StaWorldSectorStageRecord *stage_rec,
    const StaWorldSectorModelHeader *model_hdr
) {
    const StaWorldSectorPoseBank *pose_bank;
    s32 bank_index;

    if (sector_slot->sound_node != NULL) {
        if (sector_slot->bounds_data != NULL) {
            StaVec4f ray_bounds;

            Collision_ComputeRayBounds(
                &ray_bounds,
                &sector_slot->bounds_data->ray_start,
                &sector_slot->bounds_data->ray_end,
                sector_slot->bounds_data->ray_start.w
            );
            SceneNode_SetAuxPayload(sector_slot->sound_node, &ray_bounds);
        }
        SceneNode_SetTransform(sector_slot->sound_node, &sector_slot->world_mat);
    }

    if (sector_slot->sub_sound_node != NULL) {
        if (stage_rec != NULL &&
            stage_rec->sub_sound_bone >= 0 &&
            (u32)stage_rec->sub_sound_bone < (u32)model_hdr->bone_count) {
            const void *model_raw = sector_slot->model_handle;
            const void *pose_raw = AnimBank_BindActiveChannel(model_raw);

            pose_bank = pose_raw;
            SceneNode_SetTransform(
                sector_slot->sub_sound_node,
                &pose_bank->nodes[stage_rec->sub_sound_bone].final_mat
            );
        } else {
            SceneNode_SetTransform(sector_slot->sub_sound_node, &sector_slot->world_mat);
        }
    }

    for (bank_index = 0; bank_index < 4; bank_index += 1) {
        if (sector_slot->bank_nodes[bank_index] != NULL) {
            if (stage_rec != NULL &&
                stage_rec->bank_bone_indices[bank_index] >= 0 &&
                (u32)stage_rec->bank_bone_indices[bank_index] < (u32)model_hdr->bone_count) {
                const void *model_raw = sector_slot->model_handle;
                const void *pose_raw = AnimBank_BindActiveChannel(model_raw);

                pose_bank = pose_raw;
                SceneNode_SetTransform(
                    sector_slot->bank_nodes[bank_index],
                    &pose_bank->nodes[stage_rec->bank_bone_indices[bank_index]].final_mat
                );
            } else {
                SceneNode_SetTransform(sector_slot->bank_nodes[bank_index], &sector_slot->world_mat);
            }
        }
    }
}

/* 0x001AD4E0 */
void WorldSector_UpdateSlot(void *slot_ptr, f32 delta_time) {
    StaWorldSectorSlot *sector_slot = slot_ptr;
    StaWorldSectorModelInst *model_inst;
    StaWorldSectorModelHolder *model_holder;
    StaWorldSectorModelHeader *model_hdr;
    const StaWorldSectorStageRecord *stage_rec = NULL;
    s32 dispatch_events;

    if (sector_slot->item_id == -1 || (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) == 0u) {
        return;
    }

    if (sector_slot->model_handle == NULL || sector_slot->model_handle->inst == NULL) {
        return;
    }
    model_inst = sector_slot->model_handle->inst;
    model_holder = model_inst->holder;
    if (model_holder == NULL || model_holder->model_hdr == NULL) {
        return;
    }
    model_hdr = model_holder->model_hdr;

    if (sector_slot->lockout_timer != 0u) {
        sector_slot->lockout_timer -= 1u;
    }

    if (gStageItemRecordTable != NULL &&
        sector_slot->item_id > 0 &&
        sector_slot->item_id < WORLD_SECTOR_RECORD_LIMIT) {
        stage_rec = WorldSector_GetStageItemRecord(sector_slot->item_id);
    }

    dispatch_events = WorldSector_StepSlotAnim(sector_slot, model_hdr, delta_time);
    WorldSector_StepSlotFall(sector_slot, delta_time);

    if ((sector_slot->flags_a9 & WORLD_SECTOR_AUX_NO_ROOT_SYNC) == 0u) {
        AnimPlayer_ApplyRootTransform(model_inst, sector_slot);
    }

    if (dispatch_events != 0 && (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_VISIBLE) != 0u) {
        gWorldSectorAnimEventSlot = WorldSector_AreaFromSlot(sector_slot);
        AnimPlayer_ProcessEvents(
            model_inst,
            model_inst->clip_id,
            WorldSector_AnimEventCallback,
            model_inst->cur_time,
            model_inst->prev_time
        );
    }

    WorldSector_UpdateSlotSoundNodes(sector_slot, stage_rec, model_hdr);
}

static void WorldSector_DespawnFallenSlot(StaAreaStageItemSlot *area_slot) {
    StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(area_slot);

    if (sector_slot->item_id != -1 && sector_slot->local_pos.y >= WORLD_SECTOR_FALL_LIMIT) {
        WorldSector_ReleaseItemSlot(area_slot);
        WorldSector_RebuildAreaSlotTransforms();
    }
}

/* 0x001ADA30 */
void WorldSector_UpdateAllSlots(f32 delta_time) {
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_UpdateSlot(&gStageItemSlotsGroupD[slot_index], delta_time);
        WorldSector_UpdateSlot(&gStageItemSlotsGroupE[slot_index], delta_time);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_UpdateSlot(&gStageItemSlotsGroupB[slot_index], delta_time);
        WorldSector_UpdateSlot(&gStageItemSlotsGroupC[slot_index], delta_time);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        WorldSector_UpdateSlot(&gStageItemSlotsGroupA[slot_index], delta_time);
    }

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_DespawnFallenSlot(&gStageItemSlotsGroupB[slot_index]);
        WorldSector_DespawnFallenSlot(&gStageItemSlotsGroupC[slot_index]);
    }
    WorldSector_RebuildAreaSlotTransforms();
}

/* 0x001ADBA0 */
void WorldSector_GetItemSlotScale(const void *item_slot, StaVec4f *out_scale) {
    const StaWorldSectorSlot *sector_slot = item_slot;
    const StaWorldSectorStageRecord *stage_rec;

    out_scale->x = 1.0f;
    out_scale->y = 1.0f;
    out_scale->z = 1.0f;
    out_scale->w = 0.0f;
    if (sector_slot == NULL || sector_slot->item_id == -1) {
        return;
    }

    stage_rec = WorldSector_GetStageItemRecord(sector_slot->item_id);
    if (stage_rec == NULL) {
        return;
    }
    if ((sector_slot->flags_a9 & WORLD_SECTOR_AUX_DIRECT_LOCAL) != 0u) {
        WorldSector_CopyVec4(out_scale, &sector_slot->local_scale);
    } else {
        WorldSector_CopyVec4(out_scale, &stage_rec->local_scale);
        out_scale->x *= sector_slot->local_scale.x;
        out_scale->y *= sector_slot->local_scale.y;
        out_scale->z *= sector_slot->local_scale.z;
        out_scale->w *= sector_slot->local_scale.w;
    }
}

/* 0x001ADC60 */
void WorldSector_BuildItemWorldMatrix(const void *item_slot, StaMat44 *out_mat) {
    const StaWorldSectorSlot *sector_slot = item_slot;

    if (sector_slot == NULL || sector_slot->item_id == -1) {
        return;
    }
    if ((sector_slot->flags_a9 & WORLD_SECTOR_AUX_DIRECT_LOCAL) != 0u) {
        Math_BuildTransformMatrix(
            out_mat,
            &sector_slot->local_pos,
            &sector_slot->local_rot,
            &sector_slot->local_scale
        );
    } else {
        const StaWorldSectorStageRecord *stage_rec = WorldSector_GetStageItemRecord(sector_slot->item_id);
        StaMat44 local_mat;
        sceVu0FMATRIX vu0_world;
        sceVu0FMATRIX vu0_local;

        if (stage_rec == NULL) {
            return;
        }
        Math_BuildTransformMatrix(
            &local_mat,
            &stage_rec->local_pos,
            &stage_rec->local_rot,
            &stage_rec->local_scale
        );
        Math_BuildTransformMatrix(
            out_mat,
            &sector_slot->local_pos,
            &sector_slot->local_rot,
            &sector_slot->local_scale
        );
        WorldSector_CopyMat44ToVu0(vu0_world, out_mat);
        WorldSector_CopyMat44ToVu0(vu0_local, &local_mat);
        sceVu0MulMatrix(vu0_world, vu0_world, vu0_local);
        WorldSector_CopyVu0ToMat44(out_mat, vu0_world);
    }
    WorldSector_AddVec4(&out_mat->rows[3], &out_mat->rows[3], &sector_slot->anchor_offset);
}

static void WorldSector_BindSlotBoundsData(StaAreaStageItemSlot *area_slot) {
    StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(area_slot);
    StaWorldSectorModelHeader *model_hdr;
    void *found_chunk;
    StaWorldSectorChunkHdr *chunk_hdr;
    u32 aligned_name_size;

    const void *bounds_raw;

    if (sector_slot->item_id == -1 || (sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) == 0u) {
        return;
    }
    sector_slot->bounds_data = NULL;
    model_hdr = sector_slot->model_handle->inst->holder->model_hdr;
    found_chunk = Chunk_FindByTag(model_hdr->geom_table[0], WORLD_SECTOR_TAG_CAPS);
    if (found_chunk == NULL) {
        return;
    }
    chunk_hdr = found_chunk;
    aligned_name_size = (chunk_hdr->name_size + 0xFu) & ~0xFu;
    bounds_raw = &chunk_hdr->payload[aligned_name_size];
    sector_slot->bounds_data = bounds_raw;
}

/* 0x001ADD30 */
void WorldSector_BindAllBoundsData(void) {
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_BindSlotBoundsData(&gStageItemSlotsGroupD[slot_index]);
        WorldSector_BindSlotBoundsData(&gStageItemSlotsGroupE[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_BindSlotBoundsData(&gStageItemSlotsGroupB[slot_index]);
        WorldSector_BindSlotBoundsData(&gStageItemSlotsGroupC[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        WorldSector_BindSlotBoundsData(&gStageItemSlotsGroupA[slot_index]);
    }
}

/* 0x001AE0E0 */
void WorldSector_ClearEffectNode(void *channel_unit, void *node_slot) {
    StaWorldSectorSlot *sector_slot = node_slot;
    StaVec4f ray_start;
    StaVec4f ray_end;
    StaWorldSectorRayHit hit_result;
    void *hit_raw = &hit_result;
    s32 channel_index;
    s32 attempt_index;

    if (sector_slot == NULL || sector_slot->item_id == -1) {
        return;
    }

    WorldSector_CopyVec4(&ray_start, &sector_slot->world_mat.rows[3]);
    ray_start.w = 1.0f;
    WorldSector_CopyVec4(&ray_end, &sector_slot->world_mat.rows[3]);
    ray_end.w = 1.0f;
    ray_end.y += WORLD_SECTOR_PROBE_HEIGHT;
    memset(&hit_result, 0, sizeof(hit_result));

    channel_index = ((void *)gChannelRegistry.secondary_slot == channel_unit) ? 1 : 0;
    for (attempt_index = 0; attempt_index < 2; attempt_index += 1) {
        StaChannelUnit **unit_slot = (channel_index == 0)
            ? gChannelRegistry.primary_slot
            : gChannelRegistry.secondary_slot;

        if (unit_slot != NULL) {
            StageCollision_QueryChannelCapsule(*unit_slot, hit_raw, &ray_start, 6u, 3u);
            if (hit_result.hit_found != 0u) {
                break;
            }
        }
        channel_index ^= 1;
    }

    if (hit_result.hit_found != 0u) {
        sector_slot->floor_y_limit = sector_slot->anchor_offset.y - hit_result.position.y;
    } else {
        sector_slot->floor_y_limit = WORLD_SECTOR_FLOOR_FALLBACK;
    }
    sector_slot->flags_a8 |= WORLD_SECTOR_FLAG_FALLING;
}

/* 0x001AE250 */
s32 WorldSector_ProbeFloorY(void *channel_unit, const StaVec4f *world_pos, f32 *out_floor_y) {
    StaVec4f ray_start;
    StaVec4f ray_end;
    StaWorldSectorRayHit hit_result;
    void *hit_raw = &hit_result;
    s32 channel_index;
    s32 attempt_index;

    WorldSector_CopyVec4(&ray_start, world_pos);
    ray_start.w = 1.0f;
    WorldSector_CopyVec4(&ray_end, world_pos);
    ray_end.w = 1.0f;
    ray_end.y += WORLD_SECTOR_PROBE_HEIGHT;
    memset(&hit_result, 0, sizeof(hit_result));

    channel_index = ((void *)gChannelRegistry.secondary_slot == channel_unit) ? 1 : 0;
    for (attempt_index = 0; attempt_index < 2; attempt_index += 1) {
        StaChannelUnit **unit_slot = (channel_index == 0)
            ? gChannelRegistry.primary_slot
            : gChannelRegistry.secondary_slot;

        if (unit_slot != NULL) {
            StageCollision_QueryChannelCapsule(*unit_slot, hit_raw, &ray_start, 6u, 3u);
            if (hit_result.hit_found != 0u) {
                *out_floor_y = hit_result.position.y;
                return 1;
            }
        }
        channel_index ^= 1;
    }
    return 0;
}

/* 0x001AE360 */
void *WorldSector_AllocChannelItemSlot(s32 item_id, u32 channel_idx) {
    u32 resolved_channel = channel_idx & 0xFFu;
    StaAreaStageItemSlot *pool = (resolved_channel == 0u) ? gStageItemSlotsGroupB : gStageItemSlotsGroupC;
    const StaWorldSectorStageRecord *stage_rec;
    s32 slot_index;
    s32 pass_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        if (pool[slot_index].item_id_9c == -1) {
            return &pool[slot_index];
        }
    }

    stage_rec = WorldSector_GetStageItemRecord((s16)item_id);
    if (stage_rec == NULL || stage_rec->max_pool_count == 0u) {
        return NULL;
    }

    for (pass_index = 0; pass_index < (s32)stage_rec->max_pool_count; pass_index += 1) {
        for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
            StaAreaStageItemSlot *candidate = gWorldSectorSlotRegistry.channel_items[resolved_channel][slot_index];
            const StaWorldSectorStageRecord *cand_rec = WorldSector_GetStageItemRecord(candidate->item_id_9c);

            if (cand_rec != NULL && pass_index >= (s32)cand_rec->max_pool_count) {
                s32 free_index;

                WorldSector_ReleaseItemSlot(candidate);
                for (free_index = 0; free_index < WORLD_SECTOR_SLOT_COUNT_B; free_index += 1) {
                    if (pool[free_index].item_id_9c == -1) {
                        return &pool[free_index];
                    }
                }
            }
        }
    }
    return NULL;
}

/* 0x001AE510 */
void WorldSector_RebuildAreaSlotTransforms(void) {
    s32 channel_index;

    for (channel_index = 0; channel_index < 2; channel_index += 1) {
        StaChannelUnit **unit_slot = (channel_index == 0)
            ? gChannelRegistry.primary_slot
            : gChannelRegistry.secondary_slot;
        s32 slot_count;
        s32 slot_index;

        if (unit_slot == NULL || *unit_slot == NULL || ((*unit_slot)->active_flags & 1u) == 0u) {
            continue;
        }
        AreaFlag_ResetAreaSlots((s32)(*unit_slot)->unit_id);
        slot_count = gWorldSectorSlotRegistry.channel_item_counts[channel_index];
        for (slot_index = 0; slot_index < slot_count; slot_index += 1) {
            StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(
                gWorldSectorSlotRegistry.channel_items[channel_index][slot_index]
            );
            if (sector_slot->item_id != -1) {
                AreaFlag_SetAreaSlotTransform(
                    (s32)(*unit_slot)->unit_id,
                    slot_index,
                    sector_slot->item_id,
                    &sector_slot->local_pos,
                    &sector_slot->local_rot
                );
            }
        }
    }
}

/* 0x001AE620 */
void *WorldSector_SpawnPlacedItem(
    s32 item_id,
    const StaVec4f *world_position,
    const StaVec4f *world_rotation
) {
    StaWorldSectorSlot *sector_slot = NULL;
    const StaWorldSectorStageRecord *stage_rec;
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        if (gStageItemSlotsGroupA[slot_index].item_id_9c == -1) {
            sector_slot = WorldSector_SlotFromArea(&gStageItemSlotsGroupA[slot_index]);
            break;
        }
    }
    if (sector_slot == NULL) {
        return NULL;
    }

    stage_rec = WorldSector_GetStageItemRecord((s16)item_id);
    sector_slot->item_id = (s16)item_id;
    sector_slot->vis_bit = -1;
    sector_slot->light_rig_index = 25;
    sector_slot->stage_light_id = -1;
    sector_slot->flags_a8 = (u8)((sector_slot->flags_a8 & (u8)~0x07u) | 0x07u);
    sector_slot->render_flags = stage_rec->render_flags;
    sector_slot->fade_alpha = 1.0f;
    WorldSector_CopyVec4(&sector_slot->local_pos, world_position);
    WorldSector_CopyVec4(&sector_slot->local_rot, world_rotation);
    sector_slot->local_scale.x = 1.0f;
    sector_slot->local_scale.y = 1.0f;
    sector_slot->local_scale.z = 1.0f;
    sector_slot->local_scale.w = 0.0f;
    Math_BuildTransformMatrix(
        &sector_slot->world_mat,
        world_position,
        world_rotation,
        &stage_rec->local_scale
    );

    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = WorldSector_AreaFromSlot(sector_slot);
    }
    return sector_slot;
}

/* 0x001AE7C0 */
void *WorldSector_SpawnDefaultPlacedItem(s32 item_id) {
    StaWorldSectorSlot *sector_slot = NULL;
    const StaWorldSectorStageRecord *stage_rec;
    sceVu0FMATRIX dst_mat;
    sceVu0FMATRIX ident_mat;
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        if (gStageItemSlotsGroupA[slot_index].item_id_9c == -1) {
            sector_slot = WorldSector_SlotFromArea(&gStageItemSlotsGroupA[slot_index]);
            break;
        }
    }
    if (sector_slot == NULL) {
        return NULL;
    }

    stage_rec = WorldSector_GetStageItemRecord((s16)item_id);
    sector_slot->item_id = (s16)item_id;
    sector_slot->vis_bit = -1;
    sector_slot->light_rig_index = -1;
    sector_slot->stage_light_id = -1;
    sector_slot->flags_a8 = (u8)((sector_slot->flags_a8 & (u8)~0x07u) | 0x07u);
    sector_slot->render_flags = stage_rec->render_flags;
    sector_slot->fade_alpha = 1.0f;
    WorldSector_CopyMat44ToVu0(ident_mat, &kIdentityMat44);
    sceVu0CopyMatrix(dst_mat, ident_mat);
    WorldSector_CopyVu0ToMat44(&sector_slot->world_mat, dst_mat);

    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = WorldSector_AreaFromSlot(sector_slot);
    }
    return sector_slot;
}

static void WorldSector_InitSpawnedSlotBase(
    StaWorldSectorSlot *sector_slot,
    s32 item_id,
    void *channel_unit,
    u32 extra_flags_a8
) {
    const StaWorldSectorStageRecord *stage_rec = WorldSector_GetStageItemRecord((s16)item_id);

    sector_slot->item_id = (s16)item_id;
    sector_slot->sub_key = 0u;
    sector_slot->vis_bit = -1;
    sector_slot->light_rig_index = 25;
    sector_slot->stage_light_id = -1;
    sector_slot->area_flag_index = 0;
    sector_slot->flags_a8 = (u8)((sector_slot->flags_a8 & (u8)~0x43u) | 0x03u | extra_flags_a8);
    sector_slot->render_flags = stage_rec->render_flags;
    sector_slot->channel_ref = channel_unit;
    sector_slot->fade_alpha = 1.0f;
}

/* 0x001AE900 */
void *WorldSector_AttachItemSlot(
    void *channel_unit,
    s32 item_id,
    const StaVec4f *pos,
    const StaVec4f *rot,
    u32 flags,
    u32 aux
) {
    const StaVec4f unit_scale = { 1.0f, 1.0f, 1.0f, 1.0f };
    s32 channel_index = WorldSector_ResolveChannelIndex(channel_unit);
    StaWorldSectorSlot *sector_slot = WorldSector_AllocChannelItemSlot(item_id, (u32)channel_index);
    s16 list_count;

    if (sector_slot == NULL) {
        return NULL;
    }

    WorldSector_InitSpawnedSlotBase(
        sector_slot,
        item_id,
        channel_unit,
        (flags & 1u) << 6
    );
    WorldSector_CopyVec4(&sector_slot->local_pos, pos);
    WorldSector_CopyVec4(&sector_slot->local_rot, rot);
    sector_slot->local_rot.x = 0.0f;
    sector_slot->local_rot.z = 0.0f;
    WorldSector_CopyVec4(&sector_slot->local_scale, &unit_scale);

    if (channel_unit != NULL) {
        void **unit_ptr = channel_unit;

        MapStream_GetChannelAnchorPos(*unit_ptr, &sector_slot->anchor_offset);
        if (aux != 0u) {
            WorldSector_SubVec4(&sector_slot->local_pos, &sector_slot->local_pos, &sector_slot->anchor_offset);
        }
    }

    WorldSector_RebuildSlotWorldMatrix(sector_slot);
    if (flags != 0u) {
        if (WorldSector_ProbeFloorY(channel_unit, &sector_slot->world_mat.rows[3], &sector_slot->floor_y_limit) == 0) {
            sector_slot->item_id = -1;
            sector_slot->flags_a8 = 0u;
            sector_slot->flags_a9 = 0u;
            sector_slot->render_flags = 0u;
            sector_slot->channel_ref = NULL;
            return NULL;
        }
        sector_slot->floor_y_limit -= sector_slot->anchor_offset.y;
    }

    list_count = gWorldSectorSlotRegistry.channel_item_counts[channel_index];
    gWorldSectorSlotRegistry.channel_item_counts[channel_index] = (s16)(list_count + 1);
    gWorldSectorSlotRegistry.channel_items[channel_index][list_count] = WorldSector_AreaFromSlot(sector_slot);
    WorldSector_RebuildAreaSlotTransforms();

    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = WorldSector_AreaFromSlot(sector_slot);
    }
    return sector_slot;
}

/* 0x001AEC00 */
void WorldSector_SpawnAreaSlotItem(
    void *channel_unit,
    s32 item_id,
    const StaVec4f *position,
    const StaVec4f *rotation,
    const StaVec4f *anchor_pos
) {
    const StaVec4f unit_scale = { 1.0f, 1.0f, 1.0f, 1.0f };
    u32 channel_index = WorldSector_ResolveAltChannelIndex();
    StaWorldSectorSlot *sector_slot = WorldSector_AllocChannelItemSlot(item_id, channel_index);
    s16 list_count;

    if (sector_slot == NULL) {
        return;
    }

    WorldSector_InitSpawnedSlotBase(sector_slot, item_id, channel_unit, 0u);
    WorldSector_CopyVec4(&sector_slot->local_pos, position);
    WorldSector_CopyVec4(&sector_slot->local_rot, rotation);
    WorldSector_CopyVec4(&sector_slot->local_scale, &unit_scale);
    WorldSector_CopyVec4(&sector_slot->anchor_offset, anchor_pos);
    WorldSector_RebuildSlotWorldMatrix(sector_slot);

    list_count = gWorldSectorSlotRegistry.channel_item_counts[channel_index];
    gWorldSectorSlotRegistry.channel_item_counts[channel_index] = (s16)(list_count + 1);
    gWorldSectorSlotRegistry.channel_items[channel_index][list_count] = WorldSector_AreaFromSlot(sector_slot);

    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = WorldSector_AreaFromSlot(sector_slot);
    }
}

/* 0x001AEE80 */
void *WorldSector_SpawnChannelItem(
    void *channel_unit,
    s32 item_id,
    const StaVec4f *world_position,
    const StaVec4f *world_rotation,
    u32 portal_index
) {
    const StaVec4f unit_scale = { 1.0f, 1.0f, 1.0f, 1.0f };
    s32 channel_index = WorldSector_ResolveChannelIndex(channel_unit);
    s16 area_count = gWorldSectorSlotRegistry.area_item_counts[channel_index];
    StaAreaStageItemSlot *pool;
    StaWorldSectorSlot *sector_slot;

    if (area_count >= WORLD_SECTOR_SLOT_COUNT_D) {
        return NULL;
    }

    pool = (channel_index == 0) ? gStageItemSlotsGroupD : gStageItemSlotsGroupE;
    sector_slot = WorldSector_SlotFromArea(&pool[area_count]);
    if (sector_slot->item_id != -1) {
        WorldSector_ReleaseItemSlot(sector_slot);
    }

    WorldSector_InitSpawnedSlotBase(sector_slot, item_id, channel_unit, 0u);
    sector_slot->area_flag_index = (s16)portal_index;
    sector_slot->flags_a9 = (u8)((sector_slot->flags_a9 & (u8)~0x04u) | WORLD_SECTOR_AUX_MOUNTED_ITEM);
    sector_slot->lockout_timer = WORLD_SECTOR_LOCKOUT_FRAMES;
    WorldSector_CopyVec4(&sector_slot->local_pos, world_position);
    WorldSector_CopyVec4(&sector_slot->local_rot, world_rotation);
    sector_slot->local_rot.x = 0.0f;
    sector_slot->local_rot.z = 0.0f;
    WorldSector_CopyVec4(&sector_slot->local_scale, &unit_scale);

    if (channel_unit != NULL) {
        void **unit_ptr = channel_unit;
        MapStream_GetChannelAnchorPos(*unit_ptr, &sector_slot->anchor_offset);
    }
    WorldSector_RebuildSlotWorldMatrix(sector_slot);

    gWorldSectorSlotRegistry.area_item_counts[channel_index] = (s16)(area_count + 1);
    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = WorldSector_AreaFromSlot(sector_slot);
    }
    return sector_slot;
}

/* 0x001AF150 */
void *WorldSector_SpawnChannelEffect(
    void *channel_unit,
    const void *effect_entry,
    u32 effect_index,
    const StaVec4f *anchor_pos
) {
    const StaWorldSectorEffectEntry *entry = effect_entry;
    u32 channel_index = WorldSector_ResolveAltChannelIndex();
    u32 slot_index = effect_index & 0xFFFFu;
    StaAreaStageItemSlot *pool;
    StaWorldSectorSlot *sector_slot;
    const StaWorldSectorStageRecord *stage_rec;

    if (slot_index >= (u32)WORLD_SECTOR_SLOT_COUNT_D) {
        return NULL;
    }

    if ((s32)slot_index >= (s32)gWorldSectorSlotRegistry.area_item_counts[channel_index]) {
        gWorldSectorSlotRegistry.area_item_counts[channel_index] = (s16)(slot_index + 1u);
    }

    pool = (channel_index == 0u) ? gStageItemSlotsGroupD : gStageItemSlotsGroupE;
    sector_slot = WorldSector_SlotFromArea(&pool[slot_index]);
    if (sector_slot->item_id != -1) {
        WorldSector_ReleaseItemSlot(sector_slot);
    }

    sector_slot->item_id = (s16)entry->item_id;
    sector_slot->sub_key = entry->sub_key;
    sector_slot->vis_bit = (s16)entry->vis_bit;
    sector_slot->light_rig_index = 25;
    sector_slot->stage_light_id = -1;
    sector_slot->area_flag_index = (s16)effect_index;
    sector_slot->flags_a8 = (u8)((sector_slot->flags_a8 & (u8)~0x03u) | 0x03u);
    sector_slot->flags_a9 = (u8)((sector_slot->flags_a9 & (u8)~0x02u) | (((entry->flags >> 2) & 1u) << 1));

    stage_rec = WorldSector_GetStageItemRecord(entry->item_id);
    sector_slot->render_flags = stage_rec->render_flags;
    sector_slot->channel_ref = channel_unit;
    sector_slot->fade_alpha = 1.0f;
    PortalGate_ExtractEntryTransform(
        effect_entry,
        &sector_slot->local_pos,
        &sector_slot->local_rot,
        &sector_slot->local_scale
    );
    WorldSector_CopyVec4(&sector_slot->anchor_offset, anchor_pos);
    WorldSector_RebuildSlotWorldMatrix(sector_slot);

    if (gStageItemActiveSlot == NULL) {
        gStageItemActiveSlot = WorldSector_AreaFromSlot(sector_slot);
    }
    return sector_slot;
}

/* 0x001AF3F0 */
void WorldSector_DeactivateItemSlot(void *item_slot) {
    StaWorldSectorSlot *sector_slot = item_slot;

    if (sector_slot->slot_kind == 0) {
        u32 unit_id = (*sector_slot->channel_ref)->unit_id;

        if ((sector_slot->flags_a9 & WORLD_SECTOR_AUX_MOUNTED_ITEM) != 0u) {
            u32 entry_val = AreaFlag_GetEntry((s32)unit_id, (u32)(u16)sector_slot->area_flag_index);
            AreaFlag_SetEntry(
                (s32)unit_id,
                (u32)(u16)sector_slot->area_flag_index,
                (entry_val | 2u) & 0xFFu
            );
        } else {
            AreaFlag_SetSubFlagBit((s32)unit_id, (s32)sector_slot->area_flag_index);
        }
    }

    WorldSector_ReleaseItemSlot(item_slot);
    if (sector_slot->slot_kind == 1) {
        WorldSector_RebuildAreaSlotTransforms();
    }
}

static void WorldSector_DetachChannelSlot(StaAreaStageItemSlot *area_slot) {
    s32 channel_index;

    for (channel_index = 0; channel_index < 2; channel_index += 1) {
        s32 list_count = gWorldSectorSlotRegistry.channel_item_counts[channel_index];
        s32 slot_index;

        for (slot_index = 0; slot_index < list_count; slot_index += 1) {
            if (gWorldSectorSlotRegistry.channel_items[channel_index][slot_index] == area_slot) {
                s32 shift_index;

                for (shift_index = slot_index; shift_index < list_count - 1; shift_index += 1) {
                    gWorldSectorSlotRegistry.channel_items[channel_index][shift_index] =
                        gWorldSectorSlotRegistry.channel_items[channel_index][shift_index + 1];
                }
                gWorldSectorSlotRegistry.channel_item_counts[channel_index] = (s16)(list_count - 1);
                return;
            }
        }
    }
}

/* 0x001AF4A0 */
void WorldSector_ReleaseItemSlot(void *item_slot) {
    StaWorldSectorSlot *sector_slot = item_slot;
    StaAreaStageItemSlot *area_slot = item_slot;
    s32 bank_index;

    if (sector_slot == NULL || sector_slot->item_id == -1) {
        return;
    }

    if (area_slot == gStageItemActiveSlot) {
        gStageItemStreamAbortFlag = 1;
    }

    if ((sector_slot->flags_a8 & WORLD_SECTOR_FLAG_ACTIVE) != 0u) {
        if (sector_slot->sound_node != NULL) {
            SceneNode_ReleaseIfPooled(sector_slot->sound_node);
        }
        if (sector_slot->sub_sound_node != NULL) {
            SceneNode_ReleaseIfPooled(sector_slot->sub_sound_node);
        }
        for (bank_index = 0; bank_index < 4; bank_index += 1) {
            if (sector_slot->bank_nodes[bank_index] != NULL) {
                SceneNode_ReleaseIfPooled(sector_slot->bank_nodes[bank_index]);
            }
        }
        ModelInstance_Destroy(gStageItemModelArena, sector_slot->model_handle);
        sector_slot->model_handle = NULL;
    }

    sector_slot->item_id = -1;
    sector_slot->flags_a8 = 0u;
    sector_slot->flags_a9 = 0u;

    if (sector_slot->slot_kind == 0) {
        memset(sector_slot, 0, sizeof(*sector_slot));
        sector_slot->item_id = -1;
        sector_slot->slot_kind = 0;
    } else if (sector_slot->slot_kind == 1) {
        memset(sector_slot, 0, sizeof(*sector_slot));
        sector_slot->item_id = -1;
        sector_slot->slot_kind = 1;
        WorldSector_DetachChannelSlot(area_slot);
    } else if (sector_slot->slot_kind == 2) {
        memset(sector_slot, 0, sizeof(*sector_slot));
        sector_slot->item_id = -1;
        sector_slot->slot_kind = 2;
    }

    sector_slot->fade_alpha = 1.0f;
    sector_slot->vis_bit = -1;
    sector_slot->stage_light_id = -1;
}

/* 0x001AF740 */
void WorldSector_ClearChannelItems(void *channel_unit) {
    s32 channel_index = WorldSector_ResolveChannelIndex(channel_unit);
    StaAreaStageItemSlot *pool_d = (channel_index == 0) ? gStageItemSlotsGroupD : gStageItemSlotsGroupE;
    StaAreaStageItemSlot *pool_b = (channel_index == 0) ? gStageItemSlotsGroupB : gStageItemSlotsGroupC;
    s32 slot_index;

    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_ReleaseItemSlot(&pool_d[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_ReleaseItemSlot(&pool_b[slot_index]);
    }
    gWorldSectorSlotRegistry.area_item_counts[channel_index] = 0;
    gWorldSectorSlotRegistry.channel_item_counts[channel_index] = 0;
}

static void WorldSector_ResetStreamState(void) {
    if (gStageItemStreamChunk != NULL) {
        void *raw_chunk = gStageItemStreamChunk;
        StaBatchChunk *batch_chunk = raw_chunk;

        BatchSummary_AddChunk(&gStageItemStreamBatchCtx->summary, batch_chunk);
    }
    if (gStageItemStreamSlot != NULL) {
        StreamQueue_ReleaseSlot(gStageItemStreamSlot);
        gStageItemStreamSlot = NULL;
    }
    gStageItemStreamChunk = NULL;
    gStageItemStreamSlot = NULL;
    gStageItemActiveSlot = NULL;
    gStageItemStreamReadyFlag = 0;
    gStageItemStreamAbortFlag = 0;
    gStageItemLzInitialized = 0;
}

/* 0x001AF840 */
void WorldSector_ShutdownSlots(void) {
    s32 slot_index;

    WorldSector_ResetStreamState();
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_D; slot_index += 1) {
        WorldSector_ReleaseItemSlot(&gStageItemSlotsGroupD[slot_index]);
        WorldSector_ReleaseItemSlot(&gStageItemSlotsGroupE[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_B; slot_index += 1) {
        WorldSector_ReleaseItemSlot(&gStageItemSlotsGroupB[slot_index]);
        WorldSector_ReleaseItemSlot(&gStageItemSlotsGroupC[slot_index]);
    }
    for (slot_index = 0; slot_index < WORLD_SECTOR_SLOT_COUNT_A; slot_index += 1) {
        WorldSector_ReleaseItemSlot(&gStageItemSlotsGroupA[slot_index]);
    }

    gWorldSectorSlotRegistry.area_item_counts[0] = 0;
    gWorldSectorSlotRegistry.area_item_counts[1] = 0;
    gWorldSectorSlotRegistry.channel_item_counts[0] = 0;
    gWorldSectorSlotRegistry.channel_item_counts[1] = 0;
}

/* 0x001AF970 */
void WorldSector_InitSystem(void *batch_ctx, void *model_arena) {
    gStageItemStreamBatchCtx = batch_ctx;
    gStageItemModelArena = model_arena;
    WorldSector_ResetAllSlots();
}

/* 0x001AF980 */
void WorldSector_ResetSystem(void) {
    WorldSector_ResetAllSlots();
    gStageItemStreamReadyFlag = 0;
    gStageItemStreamSlot = NULL;
    gStageItemStreamSize = 0u;
    gStageItemStreamOffset = 0u;
    gStageItemStreamChunk = NULL;
    gStageItemLoadedModel = NULL;
    gStageItemLzInitialized = 0;
    StreamQueue_RegisterCallback(StageItem_StepModelStream);
    WorldSector_ResetStreamState();
}

static void WorldSector_ResetPoolDefaults(StaAreaStageItemSlot *pool, s32 count, s16 slot_kind) {
    s32 slot_index;

    for (slot_index = 0; slot_index < count; slot_index += 1) {
        StaWorldSectorSlot *sector_slot = WorldSector_SlotFromArea(&pool[slot_index]);

        sector_slot->item_id = -1;
        sector_slot->slot_kind = slot_kind;
        sector_slot->fade_alpha = 1.0f;
        sector_slot->vis_bit = -1;
        sector_slot->stage_light_id = -1;
    }
}

/* 0x001AFA20 */
void WorldSector_ResetAllSlots(void) {
    memset(&gWorldSectorSlotRegistry, 0, sizeof(gWorldSectorSlotRegistry));
    memset(gStageItemSlotsGroupD, 0, sizeof(gStageItemSlotsGroupD));
    memset(gStageItemSlotsGroupE, 0, sizeof(gStageItemSlotsGroupE));
    memset(gStageItemSlotsGroupB, 0, sizeof(gStageItemSlotsGroupB));
    memset(gStageItemSlotsGroupC, 0, sizeof(gStageItemSlotsGroupC));
    memset(gStageItemSlotsGroupA, 0, sizeof(gStageItemSlotsGroupA));

    WorldSector_ResetPoolDefaults(gStageItemSlotsGroupD, WORLD_SECTOR_SLOT_COUNT_D, 0);
    WorldSector_ResetPoolDefaults(gStageItemSlotsGroupE, WORLD_SECTOR_SLOT_COUNT_D, 0);
    WorldSector_ResetPoolDefaults(gStageItemSlotsGroupB, WORLD_SECTOR_SLOT_COUNT_B, 1);
    WorldSector_ResetPoolDefaults(gStageItemSlotsGroupC, WORLD_SECTOR_SLOT_COUNT_B, 1);
    WorldSector_ResetPoolDefaults(gStageItemSlotsGroupA, WORLD_SECTOR_SLOT_COUNT_A, 2);
}

/* 0x001AFC40 */
void *WorldSector_GetStageItemRecord(s32 item_id) {
    s32 resolved_id = (s16)item_id;

    if (gStageItemRecordTable == NULL || resolved_id <= 0 || resolved_id >= WORLD_SECTOR_RECORD_LIMIT) {
        return NULL;
    }
    return &gStageItemRecordTable[resolved_id];
}

/* 0x001AFC90 */
void *SaveRecord_GetTableBase(void) {
    return gStageItemRecordTable;
}

static void WorldSector_ApplyMode1Patch(
    StaWorldSectorStageRecord *stage_rec,
    const StaWorldSectorPatchEntry *entry
) {
    s32 copy_index;

    stage_rec->model_code = entry->model_code;
    stage_rec->category_06 = entry->category;
    stage_rec->subtype_07 = entry->subtype;
    for (copy_index = 0; copy_index < 4; copy_index += 1) {
        stage_rec->mode_params.mode1.attr_bytes[copy_index] = entry->attr_bytes[copy_index];
    }
    for (copy_index = 0; copy_index < 6; copy_index += 1) {
        stage_rec->mode_params.mode1.elem_bytes[copy_index] = entry->elem_bytes[copy_index];
    }
    for (copy_index = 0; copy_index < 8; copy_index += 1) {
        stage_rec->mode_params.mode1.value_halves[copy_index] = entry->value_halves[copy_index];
    }
    stage_rec->mode_params.mode1.tag_bytes[0] = entry->tag_bytes[0];
    stage_rec->mode_params.mode1.tag_bytes[1] = entry->tag_bytes[3];
    stage_rec->mode_params.mode1.tag_bytes[2] = entry->tag_bytes[1];
    stage_rec->mode_params.mode1.tag_bytes[3] = entry->tag_bytes[2];
    for (copy_index = 0; copy_index < 6; copy_index += 1) {
        stage_rec->ext_bytes[copy_index] = entry->ext_bytes[copy_index];
    }
    stage_rec->ext_halves[0] = entry->ext_halves[0];
    stage_rec->ext_halves[1] = entry->ext_halves[1];
    stage_rec->ext_halves[2] = entry->ext_halves[2];
    stage_rec->sub_sound_id = entry->ext_halves[3];
    stage_rec->sub_sound_bone = (s8)(entry->ext_halves[4] & 0xFFu);
    stage_rec->pad_53 = (u8)((entry->ext_halves[4] >> 8) & 0xFFu);
    stage_rec->ext_tail_half = entry->ext_halves[5];
    stage_rec->ext_flag_56 = entry->ext_flag;
    stage_rec->ext_code = entry->ext_code;
    stage_rec->ext_count_57 = (entry->ext_count != 0u) ? entry->ext_count : 1u;
}

static void WorldSector_ApplyMode2Patch(
    StaWorldSectorStageRecord *stage_rec,
    const StaWorldSectorPatchEntry *entry
) {
    s32 copy_index;

    stage_rec->model_code = entry->model_code;
    stage_rec->category_06 = entry->category;
    stage_rec->subtype_07 = entry->subtype;
    for (copy_index = 0; copy_index < 4; copy_index += 1) {
        stage_rec->mode_params.mode2.attr_bytes[copy_index] = entry->attr_bytes[copy_index];
    }
    stage_rec->mode_params.mode2.range_halves[0] = entry->value_halves[0];
    stage_rec->mode_params.mode2.range_halves[1] = entry->value_halves[1];
    for (copy_index = 0; copy_index < 6; copy_index += 1) {
        stage_rec->mode_params.mode2.elem_bytes[copy_index] = entry->elem_bytes[copy_index];
    }
    for (copy_index = 0; copy_index < 6; copy_index += 1) {
        stage_rec->mode_params.mode2.value_halves[copy_index] = entry->value_halves[copy_index + 2];
    }
    stage_rec->mode_params.mode2.tag_bytes[0] = entry->tag_bytes[0];
    stage_rec->mode_params.mode2.tag_bytes[1] = entry->tag_bytes[3];
    stage_rec->mode_params.mode2.tag_bytes[2] = entry->tag_bytes[1];
    stage_rec->mode_params.mode2.tag_bytes[3] = entry->tag_bytes[2];
}

/* 0x001AFCA0 */
void WorldSector_ApplyStageItemPatchList(void *archive_ctx) {
    void *chunk_ptr = NULL;
    u32 chunk_size = 0u;
    void **chunk_handle;
    const StaWorldSectorPatchTable *patch_table;
    u32 entry_index;

    Archive_LoadAssetByHash(WORLD_SECTOR_HASH_PATCH_LIST, archive_ctx, &chunk_ptr, &chunk_size);
    chunk_handle = chunk_ptr;
    patch_table = chunk_handle[0];
    for (entry_index = 0u; entry_index < patch_table->entry_count; entry_index += 1u) {
        const StaWorldSectorPatchEntry *entry = &patch_table->entries[entry_index];
        void *raw_rec;
        StaWorldSectorStageRecord *stage_rec;

        if (gStageItemRecordTable == NULL ||
            entry->item_id <= 0 ||
            entry->item_id >= WORLD_SECTOR_RECORD_LIMIT) {
            continue;
        }
        raw_rec = &gStageItemRecordTable[entry->item_id];
        stage_rec = raw_rec;
        if (stage_rec->anim_mode == 2u) {
            WorldSector_ApplyMode2Patch(stage_rec, entry);
        } else if (stage_rec->anim_mode == 1u) {
            WorldSector_ApplyMode1Patch(stage_rec, entry);
        }
    }
}

/* 0x001AFFA0 */
s32 WorldSector_LoadStageItemRecordTable(void *archive_ctx) {
    void *chunk_ptr = NULL;
    u32 chunk_size = 0u;
    void **chunk_handle;
    const StaWorldSectorChunkHdr *chunk_hdr;

    Archive_LoadAssetByHash(WORLD_SECTOR_HASH_RECORD_TBL, archive_ctx, &chunk_ptr, &chunk_size);
    chunk_handle = chunk_ptr;
    chunk_hdr = chunk_handle[0];
    if (chunk_hdr->magic == WORLD_SECTOR_TAG_ITPM) {
        u32 aligned_name_size = (chunk_hdr->name_size + 0xFu) & ~0xFu;
        const void *table_ptr = &chunk_hdr->payload[aligned_name_size];
        void *mutable_ptr = NULL;

        memcpy(&mutable_ptr, &table_ptr, sizeof(mutable_ptr));
        gStageItemRecordTable = mutable_ptr;
    }
    return 0;
}
