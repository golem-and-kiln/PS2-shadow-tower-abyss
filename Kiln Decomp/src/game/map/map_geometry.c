/* Map streaming, channel registry accessors, stage collision queries, and geometry rendering. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/map_geometry.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

static const f32 kMapGeomPi = 3.1415927f;
static const f32 kMapGeomTwoPi = 6.2831855f;
static const f32 kMapGeomInvTwoPi = 0.15915494f;
static const f32 kMapGeomScaleUnit = 1.0f / 4096.0f;

static StaMapGeomUnit *MapGeom_ToUnit(void *raw_unit) {
    return raw_unit;
}

static const StaMapGeomUnit *MapGeom_ToConstUnit(const void *raw_unit) {
    return raw_unit;
}

static StaMapQueryHit *MapGeom_ToHitView(StaActorOpsTraceHit *hit) {
    void *raw = hit;
    return raw;
}

static const StaMapQueryHit *MapGeom_ToConstHitView(const void *raw_hit) {
    return raw_hit;
}

static void MapGeom_CopyVec(StaVec4f *dst, const StaVec4f *src) {
    sceVu0CopyVector(&dst->x, &src->x);
}

static void MapGeom_AddVec(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    sceVu0AddVector(&dst->x, &lhs->x, &rhs->x);
}

static void MapGeom_SubVec(StaVec4f *dst, const StaVec4f *lhs, const StaVec4f *rhs) {
    sceVu0SubVector(&dst->x, &lhs->x, &rhs->x);
}

static f32 MapGeom_DotVec(const StaVec4f *lhs, const StaVec4f *rhs) {
    return sceVu0InnerProduct(&lhs->x, &rhs->x);
}

static void MapGeom_CopyMat(StaMat44 *dst, const StaMat44 *src) {
    void *dst_raw = dst;
    const void *src_raw = src;
    sceVu0CopyMatrix(dst_raw, src_raw);
}

static void MapGeom_ApplyMat(StaVec4f *dst, const StaMat44 *mat, const StaVec4f *src) {
    const void *mat_raw = mat;
    sceVu0ApplyMatrix(&dst->x, mat_raw, &src->x);
}

static StaMapGeomUnit **MapGeom_FindRegistrySlotById(u16 unit_id, s32 require_active) {
    StaChannelUnit **slots[2];
    StaMapGeomUnit **match = NULL;
    u32 idx;

    slots[0] = gChannelRegistry.primary_slot;
    slots[1] = gChannelRegistry.secondary_slot;

    for (idx = 0u; idx < 2u; ++idx) {
        void *slot_raw;
        StaMapGeomUnit **geom_slot;
        StaMapGeomUnit *unit;

        if (slots[idx] == NULL || *slots[idx] == NULL) {
            continue;
        }
        slot_raw = slots[idx];
        geom_slot = slot_raw;
        unit = *geom_slot;

        if (require_active != 0 && (unit->active_flags_1d8 & 1u) == 0u) {
            continue;
        }
        if (unit->unit_id == (u32)unit_id) {
            match = geom_slot;
        }
    }

    return match;
}

static StaMapGeomUnit *MapGeom_FindActiveUnitById(u32 unit_id) {
    StaChannelUnit **slots[2];
    StaMapGeomUnit *match = NULL;
    u32 idx;

    slots[0] = gChannelRegistry.primary_slot;
    slots[1] = gChannelRegistry.secondary_slot;

    for (idx = 0u; idx < 2u; ++idx) {
        StaMapGeomUnit *unit;

        if (slots[idx] == NULL || *slots[idx] == NULL) {
            continue;
        }
        unit = MapGeom_ToUnit(*slots[idx]);
        if ((unit->active_flags_1d8 & 1u) != 0u && unit->unit_id == unit_id) {
            match = unit;
        }
    }

    return match;
}

static s32 MapGeom_FindSubSlotIndex(const StaMapGeomUnit *unit, s32 code_mod) {
    u32 count;
    u32 idx;

    if (unit == NULL) {
        return -1;
    }

    count = (u32)unit->sub_slot_count_78;
    for (idx = 0u; idx < count; ++idx) {
        if ((s32)(unit->sub_slots_150[idx].sub_id_1a % 100u) == code_mod) {
            return (s32)idx;
        }
    }

    return -1;
}

static void MapStream_BeginQueuedLoad(void) {
    char path_buf[256];

    if (gMapStreamLoaderState.stream_slot != NULL) {
        if ((StreamQueue_GetStatus(gMapStreamLoaderState.stream_slot) & 0xFF) != 0) {
            StreamQueue_MarkAbort(gMapStreamLoaderState.stream_slot);
        } else {
            StreamQueue_ReleaseSlot(gMapStreamLoaderState.stream_slot);
            gMapStreamLoaderState.stream_slot = NULL;
        }
    }

    if (gMapStreamLoaderState.stream_slot != NULL) {
        return;
    }

    gMapStreamLoaderState.loaded_flag = 0;
    gMapStreamLoaderState.active_area_id = gMapStreamLoaderState.target_area_id;
    gMapStreamLoaderState.target_area_id = -1;

    MapStream_FormatAreaPath(
        gMapStreamLoaderState.active_area_id,
        path_buf,
        &gMapStreamLoaderState.stream_size
    );
    gMapStreamLoaderState.channel_handle = MapStream_AllocAreaChannel(
        gMapStreamLoaderState.active_area_id
    );
    gMapStreamLoaderState.stream_offset = 0u;
    gMapStreamLoaderState.stream_slot = StreamQueue_Enqueue(path_buf, 0x100, gStreamReadBuffer);
    gMapStreamLoaderState.stream_offset = StreamSlot_CalcLzWorkSpace(
        gMapStreamLoaderState.stream_slot
    );
    gMapStreamLoaderState.lz_initialized = 0;
    StreamQueue_SetSlotFlag(gMapStreamLoaderState.stream_slot, 0u);
}

static void MapStream_CopyActiveChunk(void) {
    u32 remaining = gMapStreamLoaderState.stream_size - gMapStreamLoaderState.stream_offset;
    s32 chunk_bytes = (remaining >= 0x80001u) ? 0x80000 : (s32)remaining;
    s32 qwc = chunk_bytes >> 4;
    s32 aligned_bytes = qwc << 4;
    s32 tail_bytes = chunk_bytes - aligned_bytes;
    StaMapGeomUnit **handle = gMapStreamLoaderState.channel_handle;
    u8 *dst_base = (*handle)->data_block_24->buffer + gMapStreamLoaderState.stream_offset;

    FlushCache(0);
    Dma_CopyBuffer(dst_base, gStreamReadBuffer, qwc);
    if (tail_bytes > 0) {
        memcpy(dst_base + aligned_bytes, gStreamReadBuffer + aligned_bytes, (size_t)tail_bytes);
    }

    gMapStreamLoaderState.stream_offset += (u32)chunk_bytes;
    StreamQueue_PauseSlot(gMapStreamLoaderState.stream_slot);
}

static void MapStream_DecompressAndBind(void) {
    StaMapGeomUnit **handle;
    u8 *dst_buf;

    if (gMapStreamLoaderState.loaded_flag != 0) {
        return;
    }

    handle = gMapStreamLoaderState.channel_handle;
    dst_buf = (*handle)->data_block_24->buffer;
    if (gMapStreamLoaderState.lz_initialized == 0) {
        if (StreamSlot_InitLz(gMapStreamLoaderState.stream_slot, dst_buf, dst_buf) != 0) {
            gMapStreamLoaderState.lz_initialized = 1;
        }
    }

    if (gMapStreamLoaderState.lz_initialized != 0) {
        if (StreamSlot_StepLz(gMapStreamLoaderState.stream_slot, 2u) != 0) {
            return;
        }
    }

    gMapStreamLoaderState.lz_initialized = 0;
    MapStream_BindLoadedChannel(handle);
    MapStream_ApplyChannelOffset(*handle, &gMapStreamLoaderState.pending_pos);
    gMapStreamLoaderState.loaded_flag = 1;
}

void MapStream_TickLoader(void) {
    s32 status;

    if (gSeBankArena != NULL &&
        ((gSeBankArena->mode_flags >> 1) & 1u) != 0u &&
        gSeBankArena->base.chunk_count != 0u) {
        return;
    }

    if (gMapStreamLoaderState.target_area_id != -1) {
        MapStream_BeginQueuedLoad();
        return;
    }

    if (gMapStreamLoaderState.active_area_id == -1) {
        return;
    }

    status = StreamQueue_GetStatus(gMapStreamLoaderState.stream_slot) & 0xFF;
    switch (status) {
        case 5:
            MapStream_CopyActiveChunk();
            break;
        case 3:
        case 6:
            MapStream_DecompressAndBind();
            break;
        case 1:
        case 2:
        case 4:
            gSoundSystemFlags = (u8)((gSoundSystemFlags & (u8)~0x38u) | 0x08u);
            break;
        default:
            break;
    }
}

void MapStream_ResetLoaderState(void) {
    if (gMapStreamLoaderState.stream_slot != NULL) {
        StreamQueue_MarkAbort(gMapStreamLoaderState.stream_slot);
        gMapStreamLoaderState.stream_slot = NULL;
    }

    gMapStreamLoaderState.force_reload = 0;
    gMapStreamLoaderState.stream_slot = NULL;
    gMapStreamLoaderState.active_area_id = -1;
    gMapStreamLoaderState.target_area_id = -1;
    gMapStreamLoaderState.loaded_flag = 0;
    gMapStreamLoaderState.channel_handle = NULL;
    gMapStreamLoaderState.lz_initialized = 0;
}

void MapStream_FlushAndFinalize(void) {
    s32 status = 0;
    StaMapGeomUnit **handle;
    StaMapGeomUnit *unit;
    StaMapSceneModelInst *scene_inst;

    if (gMapStreamLoaderState.active_area_id == -1) {
        return;
    }

    if (gMapStreamLoaderState.stream_slot != NULL) {
        status = StreamQueue_GetStatus(gMapStreamLoaderState.stream_slot) & 0xFF;
    }

    if (status != 3 && status != 6) {
        while (gMapStreamLoaderState.loaded_flag == 0) {
            StreamQueue_ProcessActiveAndStep();
        }
    } else if (gMapStreamLoaderState.loaded_flag == 0) {
        handle = gMapStreamLoaderState.channel_handle;
        {
            u8 *dst_buf = (*handle)->data_block_24->buffer;
            if (gMapStreamLoaderState.lz_initialized == 0) {
                if (StreamSlot_InitLz(gMapStreamLoaderState.stream_slot, dst_buf, dst_buf) != 0) {
                    gMapStreamLoaderState.lz_initialized = 1;
                }
            }
            if (gMapStreamLoaderState.lz_initialized != 0) {
                while (StreamSlot_StepLz(gMapStreamLoaderState.stream_slot, 2u) != 0) {
                }
            }
            MapStream_BindLoadedChannel(handle);
            MapStream_ApplyChannelOffset(*handle, &gMapStreamLoaderState.pending_pos);
        }
    }

    handle = gMapStreamLoaderState.channel_handle;
    unit = *handle;
    MapStream_FinishChannelInit(handle);
    scene_inst = unit->scene_refs_178[0].root->inst;
    scene_inst->render_flags_24 = (u8)((scene_inst->render_flags_24 & (u8)~0xC0u) | 0x40u);
    MapStream_ResetLoaderState();
}

s32 MapStream_GetLoadStatus(StaMapStreamStatus *out_status) {
    s32 status = 0;

    if (gMapStreamLoaderState.stream_slot != NULL) {
        status = StreamQueue_GetStatus(gMapStreamLoaderState.stream_slot);
    }

    if (out_status != NULL) {
        MapGeom_CopyVec(&out_status->pending_pos, &gMapStreamLoaderState.pending_pos);
        out_status->active_area_id = gMapStreamLoaderState.active_area_id;
        out_status->status_byte = (u8)status;
        out_status->channel_handle = gMapStreamLoaderState.channel_handle;
    }

    return status;
}

void MapStream_RequestAreaLoad(s32 area_id, const StaVec4f *offset, s32 force_reload) {
    if (gMapStreamLoaderState.active_area_id == area_id) {
        return;
    }
    if (gMapStreamLoaderState.force_reload != 0 && force_reload == 0) {
        return;
    }
    if (gMapStreamLoaderState.loaded_flag == 0 && gMapStreamLoaderState.active_area_id != -1) {
        MapStream_ReleaseChannelHandle(gMapStreamLoaderState.channel_handle);
    }

    gMapStreamLoaderState.target_area_id = area_id;
    gMapStreamLoaderState.pending_pos.x = -offset->x;
    gMapStreamLoaderState.pending_pos.y = -offset->y;
    gMapStreamLoaderState.pending_pos.z = -offset->z;
    gMapStreamLoaderState.pending_pos.w = 0.0f;
    gMapStreamLoaderState.force_reload = force_reload;
}

void MapStream_InitLoader(void) {
    if (gMapStreamLoaderState.stream_slot != NULL) {
        StreamQueue_MarkAbort(gMapStreamLoaderState.stream_slot);
        gMapStreamLoaderState.stream_slot = NULL;
    }

    StreamQueue_RegisterCallback((void *)MapStream_TickLoader);
    memset(&gMapStreamLoaderState, 0, sizeof(gMapStreamLoaderState));
    gMapStreamLoaderState.active_area_id = -1;
    gMapStreamLoaderState.target_area_id = -1;
}

void ChannelRegistry_ClearEffectSlot(u16 entry_id, u16 slot_id) {
    StaMapGeomUnit **slot_ptr = MapGeom_FindRegistrySlotById(entry_id, 0);
    StaMapGeomUnit *unit;
    u32 count;
    u32 idx;

    if (slot_ptr == NULL) {
        return;
    }

    unit = *slot_ptr;
    count = (u32)unit->effect_count_72;
    for (idx = 0u; idx < count; ++idx) {
        if (unit->effects_140[idx].slot_id_1c == slot_id) {
            WorldSector_ClearEffectNode(slot_ptr, unit->effect_nodes_184[idx].node_ptr);
        }
    }
}

void ChannelRegistry_AttachEffectModel(
    u32 unit_id,
    const StaVec4f *pos,
    const StaVec4f *rot,
    const StaVec4f *scale,
    u16 model_id,
    u16 entry_id,
    u32 flags
) {
    StaMapGeomUnit **slot_ptr = MapGeom_FindRegistrySlotById(entry_id, 0);

    (void)scale;
    (void)model_id;

    if (slot_ptr == NULL || unit_id >= 0x400u || entry_id >= 0xC8u) {
        return;
    }

    if (Inventory_ConsumeItem((s32)unit_id, 1) != 0) {
        WorldSector_AttachItemSlot(slot_ptr, (s16)unit_id, pos, rot, flags, 0u);
    }
}

void ChannelRegistry_TriggerUnitSlotFlag(StaChannelUnit *channel_unit, s32 use_alt) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(channel_unit);
    u32 cmd_id;

    if (unit == NULL || unit->owner_unit_0c == NULL || (unit->active_flags_1d8 & 1u) == 0u) {
        return;
    }

    cmd_id = (use_alt != 0) ? 0x7FFEu : 0x7FFDu;
    FlagGrid_AllocSlot(*unit->owner_unit_0c, cmd_id, NULL);
}

void *ChannelRegistry_FindUnitSlot(const void *channel_unit) {
    if (gChannelRegistry.primary_slot != NULL && *gChannelRegistry.primary_slot == channel_unit) {
        return gChannelRegistry.primary_slot;
    }
    if (gChannelRegistry.secondary_slot != NULL && *gChannelRegistry.secondary_slot == channel_unit) {
        return gChannelRegistry.secondary_slot;
    }
    return NULL;
}

void ChannelRegistry_SetUnitHalf8E(s32 unit_id, s32 value) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById((u32)unit_id);

    if (unit != NULL) {
        unit->override_8e = (s16)value;
    }
}

s16 ChannelRegistry_ResolvePresetIndex(u32 unit_id, s32 preset_id) {
    s32 slot_base = -1;

    if (gChannelRegistry.primary_slot != NULL) {
        StaMapGeomUnit *primary = MapGeom_ToUnit(*gChannelRegistry.primary_slot);
        if ((primary->active_flags_1d8 & 1u) != 0u && primary->unit_id == unit_id) {
            slot_base = 0;
        }
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        StaMapGeomUnit *secondary = MapGeom_ToUnit(*gChannelRegistry.secondary_slot);
        if ((secondary->active_flags_1d8 & 1u) != 0u && secondary->unit_id == unit_id) {
            slot_base = 1;
        }
    }

    if (slot_base == -1) {
        return (s16)slot_base;
    }

    return (s16)(preset_id + (slot_base * 64));
}

u16 ChannelRegistry_GetTrackSlotValue(u32 unit_id, s32 code_mod) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    u32 count;
    u32 idx;

    if (unit == NULL) {
        return 0u;
    }

    count = (u32)unit->track_count_76;
    for (idx = 0u; idx < count; ++idx) {
        if ((s32)(unit->track_entries_148[idx].track_code_20 % 100u) == code_mod) {
            return unit->track_values_18c[idx].value;
        }
    }

    return 0u;
}

void ChannelRegistry_SpawnTrackEffectNode(s32 unit_id, s32 track_id, StaVec4f *pos, const StaVec4f *rot) {
    StaMapGeomUnit **slot_ptr = MapGeom_FindRegistrySlotById((u16)unit_id, 1);
    StaMapGeomUnit *unit = (slot_ptr != NULL) ? *slot_ptr : NULL;
    s16 track_s16 = (s16)track_id;
    s32 raw_handle;
    void *node_ptr = NULL;
    StaVec4f scale_one;
    StaMat44 local_mat;

    if (track_s16 <= 0 || track_s16 >= 0x400) {
        return;
    }

    raw_handle = Sound_PlayTrackCommand((u32)track_s16, 0, 0, 0);
    if (raw_handle == 0) {
        return;
    }

    memcpy(&node_ptr, &raw_handle, sizeof(raw_handle));
    if (unit != NULL) {
        MapGeom_AddVec(pos, pos, &unit->anchor_pos_10);
    }

    scale_one.x = 1.0f;
    scale_one.y = 1.0f;
    scale_one.z = 1.0f;
    scale_one.w = 0.0f;
    Math_BuildTransformMatrix(&local_mat, pos, rot, &scale_one);
    SceneNode_SetTransform(node_ptr, &local_mat);
}

void ChannelRegistry_ApplySubSlotTransform(u32 unit_id, s32 code_mod, const StaMat44 *matrix) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    s32 sub_idx = MapGeom_FindSubSlotIndex(unit, code_mod);

    if (unit != NULL && sub_idx != -1) {
        SceneNode_ApplyTransform(unit->sub_slot_nodes_190[sub_idx].node, matrix);
    }
}

void ChannelRegistry_CopySubSlotTransform(u32 unit_id, s32 code_mod, StaMat44 *out_matrix) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    s32 sub_idx = MapGeom_FindSubSlotIndex(unit, code_mod);

    if (unit != NULL && sub_idx != -1) {
        SceneNode_CopyTransform(unit->sub_slot_nodes_190[sub_idx].node, out_matrix);
    }
}

void ChannelRegistry_TriggerSubSlotFlag2(u32 unit_id, s32 code_mod, u32 enabled) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    s32 sub_idx = MapGeom_FindSubSlotIndex(unit, code_mod);

    if (unit != NULL && sub_idx != -1) {
        StaMapSubSlotNode *node_slot = &unit->sub_slot_nodes_190[sub_idx];

        node_slot->flags = (u8)((node_slot->flags & (u8)~0x02u) | 0x02u);
        SceneNode_SetFlagBit2(node_slot->node, enabled);
    }
}

s32 ChannelRegistry_SetUnitColor(u32 unit_id, f32 red, f32 green, f32 blue, f32 alpha) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    StaMapHeaderMeta *meta;

    if (unit == NULL) {
        return -1;
    }

    meta = unit->meta_158;
    meta->color_r_b6 = (u8)(u32)red;
    meta->color_g_b7 = (u8)(u32)green;
    meta->color_b_b8 = (u8)(u32)blue;
    meta->color_a_b9 = (u8)(u32)alpha;
    return 1;
}

s32 ChannelRegistry_GetUnitColor(u32 unit_id, f32 *out_red, f32 *out_green, f32 *out_blue, f32 *out_alpha) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    const StaMapHeaderMeta *meta;

    if (unit == NULL) {
        return -1;
    }

    meta = unit->meta_158;
    *out_red = (f32)meta->color_r_b6;
    *out_green = (f32)meta->color_g_b7;
    *out_blue = (f32)meta->color_b_b8;
    *out_alpha = (f32)meta->color_a_b9;
    return 1;
}

s32 ChannelRegistry_SetSlotFlag(u32 unit_id, u32 slot_key, u16 flag_value) {
    StaMapGeomUnit *unit = MapGeom_FindActiveUnitById(unit_id);
    u32 count;
    u32 idx;

    if (unit == NULL) {
        return -1;
    }

    count = (u32)unit->slot_count_6c;
    for (idx = 0u; idx < count; ++idx) {
        if (unit->slots_134[idx].slot_key_1c == slot_key) {
            unit->slots_134[idx].light_idx_21 = (s8)flag_value;
            return 1;
        }
    }

    return -1;
}

static s32 SoundAreaPack_GetActiveCode(u32 *out_unit_id, s32 use_portal) {
    StaMapGeomUnit *unit;

    if (gSoundAreaPackNodePtr == NULL) {
        return -1;
    }

    unit = MapGeom_ToUnit(*gSoundAreaPackNodePtr);
    if (unit == NULL) {
        if (out_unit_id != NULL) {
            *out_unit_id = 0xFFFFFFFFu;
        }
        return -1;
    }

    if (out_unit_id != NULL) {
        *out_unit_id = unit->unit_id;
    }

    if (use_portal != 0) {
        if (unit->active_portal_ptr_b0 == NULL) {
            return -1;
        }
        {
            const StaMapPortalEntry *portal_ptr = unit->active_portal_ptr_b0;
            ptrdiff_t idx = portal_ptr - unit->portals_138;
            if (idx == -1) {
                return -1;
            }
            return (s32)unit->portals_138[idx].trigger_code_1a;
        }
    }

    if (unit->active_slot_ptr_ac == NULL) {
        return -1;
    }
    {
        const StaMapGeomSlot *slot_ptr = unit->active_slot_ptr_ac;
        ptrdiff_t idx = slot_ptr - unit->slots_134;
        if (idx == -1) {
            return -1;
        }
        return (s32)unit->slots_134[idx].slot_key_1c;
    }
}

s32 SoundAreaPack_GetActiveSlotCode(u32 *out_unit_id) {
    return SoundAreaPack_GetActiveCode(out_unit_id, 0);
}

s32 SoundAreaPack_GetActiveSubSlotCode(u32 *out_unit_id) {
    return SoundAreaPack_GetActiveCode(out_unit_id, 1);
}

static f32 MapGeom_NormalizeYawDegrees(f32 raw_yaw) {
    f32 wrapped = kMapGeomPi + raw_yaw;
    f32 turns = (f32)(s32)(kMapGeomInvTwoPi * wrapped);
    f32 norm_rad = wrapped - (kMapGeomTwoPi * turns);

    if (wrapped < 0.0f) {
        norm_rad += kMapGeomTwoPi;
    }

    return (180.0f * (norm_rad - kMapGeomPi)) / kMapGeomPi;
}

u32 MapGeometry_EvaluateUnitPortalTrigger(StaChannelUnit *channel_unit, u32 portal_index, u32 cond_kind) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(channel_unit);
    s32 mod_code = (s32)(unit->portals_138[portal_index].trigger_code_1a % 100u);
    const StaMapPortalState *portal_state;
    void *sheet_raw;
    const StaMapPlayerSheet *player_sheet;
    StaVec4f player_pos;
    f32 player_yaw_deg;
    StaAnimChannelBlock *anim_block;
    void *anim_raw;
    const StaMapAnimPoseEntry *poses;
    StaMat44 portal_mat;
    StaVec4f delta_vec;
    f32 to_portal_deg;
    f32 portal_facing_deg;
    u32 confirm_pressed;
    StaMapEventCondParams cond;
    const void *cond_raw;
    void *anim_handle_raw;

    if (mod_code == 0) {
        return 0u;
    }

    portal_state = &unit->portal_states_180[portal_index];
    sheet_raw = gPlayerSession->sheet;
    player_sheet = sheet_raw;
    MapGeom_CopyVec(&player_pos, &player_sheet->world_pos_1c0);
    player_yaw_deg = MapGeom_NormalizeYawDegrees(player_sheet->pose_ptr_198->yaw_24);

    anim_handle_raw = portal_state->model_ref_40;
    anim_block = AnimBank_BindActiveChannel(anim_handle_raw);
    anim_raw = anim_block;
    poses = anim_raw;
    MapGeom_CopyMat(&portal_mat, &poses[1].world_mat);
    MapGeom_SubVec(&delta_vec, &portal_mat.rows[3], &player_pos);
    delta_vec.w = sqrtf(MapGeom_DotVec(&delta_vec, &delta_vec));

    to_portal_deg = (180.0f * atan2f(-delta_vec.x, -delta_vec.z)) / kMapGeomPi;
    portal_facing_deg = (180.0f * atan2f(portal_mat.rows[2].x, portal_mat.rows[2].z)) / kMapGeomPi;
    confirm_pressed = ((gInputPadStates[0].edge_buttons & 0x2000u) != 0u) ? 1u : 0u;

    if (((gMapGeometryFlags >> 4) & 1u) != 0u) {
        return 0u;
    }

    cond.kind = cond_kind;
    cond.param_a = mod_code;
    cond.param_b = (s32)unit->unit_id;
    cond.param_c = (s32)portal_index;
    cond.delta_vec = delta_vec;
    cond.player_yaw_deg = player_yaw_deg;
    cond.to_portal_deg = to_portal_deg;
    cond.portal_facing_deg = portal_facing_deg;
    cond.confirm_pressed = confirm_pressed;

    cond_raw = &cond;
    return EventTrigger_EvaluateCondition(cond_raw);
}

void *MapGeometry_FindNearestCell(void *channel_unit, const StaVec4f *pos, void **out_cell) {
    const StaMapQueryHit *hit_view = MapGeom_ToConstHitView(pos);

    if (hit_view->portal_entry_34 == NULL || hit_view->channel_unit_30 != channel_unit) {
        return NULL;
    }

    if (out_cell != NULL) {
        *out_cell = hit_view->portal_state_38;
    }

    return hit_view->portal_entry_34;
}

void *MapGeometry_FindActivePolygon(void *channel_unit, const StaVec4f *pos) {
    const StaMapGeomUnit *unit = MapGeom_ToConstUnit(channel_unit);
    const StaMapQueryHit *hit_view = MapGeom_ToConstHitView(pos);
    StaMapModelHeader *model_hdr;
    const StaAnimBankPacket *anim_packet;
    StaMapModelSectionPtrs section_ptrs;

    if (hit_view->poly_24 == NULL) {
        return NULL;
    }

    model_hdr = *unit->model_ref_04;
    if (hit_view->model_node_20 != model_hdr) {
        return NULL;
    }

    anim_packet = model_hdr->anim_handle_10->packet;
    ModelData_GetSectionPtrs(model_hdr, &section_ptrs);

    if (hit_view->slot_idx_3c == -1) {
        return NULL;
    }

    {
        StaMapGeomSlot *slot = &unit->slots_134[hit_view->slot_idx_3c];
        s32 group_idx = slot->group_idx_1a;
        const StaMapModelPartEntry *part_entry = &section_ptrs.section_3[group_idx];
        u32 poly_offset = 0u;
        const u8 *expected_poly;

        memcpy(&poly_offset, &part_entry->mesh_res, sizeof(poly_offset));
        expected_poly = (const u8 *)anim_packet + poly_offset;
        if (expected_poly != (const u8 *)hit_view->poly_24) {
            return NULL;
        }
        return slot;
    }
}

static s32 MapGeom_IsPortalQueryEligible(const StaMapPortalState *portal_state) {
    if ((portal_state->state_flags_50 & 0x03u) != 0u) {
        return 0;
    }
    if ((portal_state->mask_flags_52 & 0x10u) != 0u) {
        return 0;
    }
    if ((portal_state->mask_flags_52 & 0x08u) == 0u) {
        return 0;
    }
    return 1;
}

static void MapGeom_QueryRayListPortals(
    StaMapGeomUnit *unit,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *ray_query,
    u32 active_flag,
    s32 hit_limit,
    s32 list_cap,
    StaActorOpsTraceHit *hit_list,
    s32 *local_count
) {
    StaMapQueryHit *out_view = MapGeom_ToHitView(out_hit);
    u32 portal_count = (u32)unit->portal_count_6e;
    u32 idx;

    if (((gMapGeometryFlags >> 4) & 1u) != 0u) {
        return;
    }

    for (idx = 0u; idx < portal_count; ++idx) {
        StaMapPortalState *portal_state = &unit->portal_states_180[idx];
        StaMapPortalEntry *portal_entry = &unit->portals_138[idx];
        StaMapPortalRuntime *runtime = &unit->portal_runtime_170[portal_entry->runtime_idx_18];
        StaMapModelChainLink *chain;
        StaActorOpsTraceHit scratch_hit;
        StaActorOpsTraceHit *target_hit;
        s32 sub_count = 0;
        u32 portal_active;
        s32 hit_idx;

        if (MapGeom_IsPortalQueryEligible(portal_state) == 0) {
            continue;
        }
        chain = portal_state->model_ref_40;
        if (chain->node->holder->model_00->part_count_1c == 0u) {
            continue;
        }

        target_hit = (out_view->poly_24 != NULL) ? &scratch_hit : out_hit;
        portal_active = (runtime->mode_flags_1e >> 3) & 1u;
        MeshIntersect_SweepModelMeshes(
            target_hit,
            chain->node,
            ray_query,
            (u8)active_flag,
            hit_limit,
            &sub_count,
            list_cap - *local_count,
            (hit_list != NULL) ? (hit_list + *local_count) : NULL,
            NULL,
            portal_active
        );

        if (out_view->poly_24 != NULL && target_hit == out_hit) {
            out_view->channel_unit_30 = unit;
            out_view->portal_state_38 = portal_state;
            out_view->portal_entry_34 = portal_entry;
        }

        for (hit_idx = 0; hit_idx < sub_count; ++hit_idx) {
            StaMapQueryHit *entry_view = MapGeom_ToHitView(&hit_list[*local_count + hit_idx]);
            entry_view->channel_unit_30 = unit;
            entry_view->portal_entry_34 = portal_entry;
            entry_view->portal_state_38 = portal_state;
        }
        *local_count += sub_count;
    }
}

void StageCollision_QueryChannelRayList(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *ray_query,
    u32 active_flag,
    s32 hit_limit,
    s32 *out_count,
    s32 list_cap,
    StaActorOpsTraceHit *hit_list
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    StaMapQueryHit *out_view = MapGeom_ToHitView(out_hit);
    s32 local_count = 0;
    s32 idx;

    if (((gMapGeometryFlags >> 4) & 1u) != 0u || (u8)active_flag == 0u || unit == NULL) {
        return;
    }
    if ((unit->active_flags_1d8 & 1u) == 0u) {
        return;
    }

    MeshIntersect_SweepModelMeshes(
        out_hit,
        unit->scene_refs_178[0].root->inst,
        ray_query,
        active_flag,
        hit_limit,
        &local_count,
        list_cap,
        hit_list,
        unit,
        0u
    );

    for (idx = 0; idx < list_cap; ++idx) {
        MapGeom_ToHitView(&hit_list[idx])->channel_unit_30 = unit;
    }

    out_view->channel_unit_30 = unit;
    if (hit_limit >= 0 && local_count != 0) {
        if (out_count != NULL) {
            *out_count = local_count;
        }
        return;
    }

    MapGeom_QueryRayListPortals(
        unit,
        out_hit,
        ray_query,
        active_flag,
        hit_limit,
        list_cap,
        hit_list,
        &local_count
    );

    if (out_count != NULL) {
        *out_count = local_count;
    }
}

void StageCollision_QueryChannelRaySimple(
    StaChannelUnit *unit,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *ray_query,
    u32 active_flag,
    s32 hit_limit
) {
    if (hit_limit < -1) {
        hit_limit = -1;
    }
    StageCollision_QueryChannelRayList(unit, out_hit, ray_query, active_flag, hit_limit, NULL, 0, NULL);
}

s32 StageCollision_QueryChannelCapsule(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *capsule,
    u32 mask_param,
    u32 mode_flags
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    StaMapQueryHit *out_view = MapGeom_ToHitView(out_hit);
    const StaMapQueryHit *hit_src = MapGeom_ToConstHitView(out_hit);
    StaVec4f local_cap[2];
    StaVec4f unused_copy;
    u32 masked_mode = mode_flags & 0xFFu;
    u32 idx;

    if (unit == NULL || out_hit == NULL || capsule == NULL || mask_param == 0u || masked_mode == 0u) {
        return 0;
    }
    if ((unit->active_flags_1d8 & 1u) == 0u) {
        return 0;
    }

    MapGeom_CopyVec(&local_cap[0], &capsule[0]);
    MapGeom_CopyVec(&local_cap[1], &capsule[1]);

    if ((masked_mode & 0x01u) != 0u) {
        if (ObjBehavior_TraceModelCapsule(
                out_hit,
                unit->scene_refs_178[0].root->inst,
                local_cap,
                mask_param,
                unit,
                0u) != 0) {
            MapGeom_CopyVec(&unused_copy, &hit_src->position);
            out_view->channel_unit_30 = unit;
            if ((masked_mode & 0x04u) != 0u) {
                return 1;
            }
        }
    }

    if ((masked_mode & 0x02u) == 0u || ((gMapGeometryFlags >> 4) & 1u) != 0u) {
        return (out_view->poly_24 != NULL) ? 1 : 0;
    }

    for (idx = 0u; idx < (u32)unit->portal_count_6e; ++idx) {
        StaMapPortalState *portal_state = &unit->portal_states_180[idx];
        StaMapPortalEntry *portal_entry = &unit->portals_138[idx];
        StaMapPortalRuntime *runtime = &unit->portal_runtime_170[portal_entry->runtime_idx_18];
        u32 portal_active = (runtime->mode_flags_1e >> 3) & 1u;

        if (MapGeom_IsPortalQueryEligible(portal_state) == 0) {
            continue;
        }
        if (ObjBehavior_TraceModelCapsule(
                out_hit,
                portal_state->model_ref_40->node,
                local_cap,
                mask_param,
                NULL,
                portal_active) != 0) {
            MapGeom_CopyVec(&unused_copy, &hit_src->position);
            out_view->channel_unit_30 = unit;
            out_view->portal_state_38 = portal_state;
            out_view->portal_entry_34 = portal_entry;
            if ((masked_mode & 0x04u) != 0u) {
                return 1;
            }
        }
    }

    return (out_view->poly_24 != NULL) ? 1 : 0;
}

static s32 MapGeom_BindPortalModel(
    const StaMapGeomUnit *unit,
    u32 entry_index,
    const StaMapPortalState **out_portal_state,
    const StaMapPortalEntry **out_portal_entry,
    const StaMapPortalRuntime **out_runtime,
    const StaMapModelNode **out_model_node,
    const StaMapModelHeader **out_model_hdr,
    const StaMapModelPartEntry **out_parts,
    const StaAnimBankPacket **out_anim_packet,
    const StaMapAnimPoseEntry **out_poses
) {
    const StaMapPortalEntry *portal_entry;
    const StaMapPortalState *portal_state;
    const StaMapPortalRuntime *runtime;
    const StaMapModelChainLink *chain;
    const StaMapModelNode *node;
    const StaMapModelHeader *hdr;
    const StaAnimBankPacket *packet;
    StaAnimChannelBlock *chan_block;
    void *poses_raw;

    if (((gMapGeometryFlags >> 4) & 1u) != 0u || unit == NULL) {
        return 0;
    }
    if ((unit->active_flags_1d8 & 2u) != 0u || (unit->active_flags_1d8 & 1u) == 0u) {
        return 0;
    }
    if ((entry_index & 0xFFFFu) >= (u32)unit->portal_count_6e) {
        return 0;
    }

    portal_entry = &unit->portals_138[entry_index & 0xFFFFu];
    portal_state = &unit->portal_states_180[entry_index & 0xFFFFu];
    runtime = &unit->portal_runtime_170[portal_entry->runtime_idx_18];

    if (((runtime->active_flag_12 >> 6) & 1u) == 0u || MapGeom_IsPortalQueryEligible(portal_state) == 0) {
        return 0;
    }

    chain = portal_state->model_ref_40;
    if (chain == NULL || chain->node == NULL || chain->node->holder == NULL) {
        return 0;
    }
    node = chain->node;
    hdr = node->holder->model_00;
    if (hdr == NULL) {
        return 0;
    }

    packet = hdr->anim_handle_10->packet;
    chan_block = AnimBank_BindActiveChannel(hdr->anim_handle_10);
    if (chan_block == NULL || hdr->part_count_1c == 0u) {
        return 0;
    }

    poses_raw = chan_block;
    *out_portal_state = portal_state;
    *out_portal_entry = portal_entry;
    *out_runtime = runtime;
    *out_model_node = node;
    *out_model_hdr = hdr;
    *out_parts = (const void *)(hdr->payload_40 +
        ((u32)hdr->count_14 * 16u) + ((u32)hdr->count_16 * 8u) + ((u32)hdr->count_18 * 4u));
    *out_anim_packet = packet;
    *out_poses = poses_raw;
    return 1;
}

static void MapGeom_WriteQueryHit(
    StaActorOpsTraceHit *out_hit,
    const StaMapQueryHit *src_hit,
    const StaMapModelHeader *model_hdr,
    s32 slot_idx,
    StaMapGeomUnit *unit,
    const StaMapPortalEntry *portal_entry,
    const StaMapPortalState *portal_state
) {
    StaMapQueryHit *dst = MapGeom_ToHitView(out_hit);
    void *hdr_mut = (void *)(uintptr_t)model_hdr;
    void *entry_mut = (void *)(uintptr_t)portal_entry;
    void *state_mut = (void *)(uintptr_t)portal_state;

    if (src_hit != NULL) {
        MapGeom_CopyVec(&dst->position, &src_hit->position);
        MapGeom_CopyVec(&dst->aux_vec, &src_hit->aux_vec);
        dst->poly_24 = src_hit->poly_24;
        dst->hit_aux_28 = src_hit->hit_aux_28;
        dst->hit_aux_2c = src_hit->hit_aux_2c;
    }

    dst->model_node_20 = hdr_mut;
    dst->slot_idx_3c = slot_idx;
    dst->channel_unit_30 = unit;
    dst->portal_state_38 = state_mut;
    dst->portal_entry_34 = entry_mut;
}

s32 StageCollision_QueryChannelRay(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *ray_query,
    u32 entry_index,
    u32 mode_flag,
    u32 mask_byte
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    const StaMapPortalState *portal_state;
    const StaMapPortalEntry *portal_entry;
    const StaMapPortalRuntime *runtime;
    const StaMapModelNode *model_node;
    const StaMapModelHeader *model_hdr;
    const StaMapModelPartEntry *parts;
    const StaAnimBankPacket *anim_packet;
    const StaMapAnimPoseEntry *poses;
    StaMapQueryHit scratch_hit;
    f32 best_dist;
    s32 did_hit = 0;
    u32 slot_idx;

    if ((u8)mode_flag == 0u) {
        return 0;
    }
    if (MapGeom_BindPortalModel(unit, entry_index, &portal_state, &portal_entry, &runtime,
            &model_node, &model_hdr, &parts, &anim_packet, &poses) == 0) {
        return 0;
    }
    if (ObjBehavior_TestRaySphere(ray_query, &portal_state->bounds_sphere_70) == 0) {
        return 0;
    }

    memset(&scratch_hit, 0, sizeof(scratch_hit));
    best_dist = 1.0f;
    if (ray_query[1].w > 0.0f) {
        best_dist += ray_query[0].w / ray_query[1].w;
    }

    for (slot_idx = ((runtime->mode_flags_1e >> 3) & 1u); slot_idx < (u32)model_node->sub_count_06; ++slot_idx) {
        u8 part_idx = poses[slot_idx + 2u].part_index_b2;
        u32 cull_flag = (portal_state->scale_60 <= 1.0f) ? 0u : 1u;

        if (part_idx == 0xFFu || part_idx >= model_hdr->part_count_1c) {
            continue;
        }
        if (parts[part_idx].mesh_res == NULL || parts[part_idx].coll_res == NULL) {
            continue;
        }
        if (ObjBehavior_TraceModelRay(&scratch_hit, &parts[part_idx], anim_packet, ray_query,
                &poses[slot_idx + 1u].world_mat, (u8)mode_flag, cull_flag) == 0) {
            continue;
        }
        if (scratch_hit.position.w < best_dist) {
            best_dist = scratch_hit.position.w;
            MapGeom_WriteQueryHit(out_hit, &scratch_hit, model_hdr, (s32)slot_idx,
                unit, portal_entry, portal_state);
            did_hit = 1;
            if ((u8)mask_byte != 0u) {
                return 1;
            }
        }
    }

    return did_hit;
}

s32 StageCollision_QueryChannelSegmentPoint(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *segment,
    u32 entry_index,
    u32 mode_flag,
    u32 mask_byte
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    const StaMapPortalState *portal_state;
    const StaMapPortalEntry *portal_entry;
    const StaMapPortalRuntime *runtime;
    const StaMapModelNode *model_node;
    const StaMapModelHeader *model_hdr;
    const StaMapModelPartEntry *parts;
    const StaAnimBankPacket *anim_packet;
    const StaMapAnimPoseEntry *poses;
    s32 did_hit = 0;
    u32 slot_idx;

    if ((u8)mode_flag == 0u) {
        return 0;
    }
    if (MapGeom_BindPortalModel(unit, entry_index, &portal_state, &portal_entry, &runtime,
            &model_node, &model_hdr, &parts, &anim_packet, &poses) == 0) {
        return 0;
    }
    if (ObjBehavior_TestSegmentSphere(&segment[0], &segment[1],
            &portal_state->bounds_sphere_70, 0.0f) == 0) {
        return 0;
    }

    for (slot_idx = ((runtime->mode_flags_1e >> 3) & 1u); slot_idx < (u32)model_node->sub_count_06; ++slot_idx) {
        u8 part_idx = poses[slot_idx + 2u].part_index_b2;
        u32 cull_flag = (portal_state->scale_60 <= 1.0f) ? 0u : 1u;

        if (part_idx == 0xFFu || part_idx >= model_hdr->part_count_1c) {
            continue;
        }
        if (parts[part_idx].mesh_res == NULL || parts[part_idx].coll_res == NULL) {
            continue;
        }
        if (ObjBehavior_TraceModelSegment(out_hit, &parts[part_idx], anim_packet,
                &segment[0], &segment[1], &poses[slot_idx + 1u].world_mat,
                (u8)mode_flag, cull_flag) != 0) {
            MapGeom_WriteQueryHit(out_hit, NULL, model_hdr, (s32)slot_idx,
                unit, portal_entry, portal_state);
            did_hit = 1;
            if ((u8)mask_byte != 0u) {
                return 1;
            }
        }
    }

    return did_hit;
}

s32 StageCollision_QueryChannelSegmentPointBatch(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *segment,
    u32 entry_index,
    u32 mode_flag,
    u32 mask_byte
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    const StaMapPortalState *portal_state;
    const StaMapPortalEntry *portal_entry;
    const StaMapPortalRuntime *runtime;
    const StaMapModelNode *model_node;
    const StaMapModelHeader *model_hdr;
    const StaMapModelPartEntry *parts;
    const StaAnimBankPacket *anim_packet;
    const StaMapAnimPoseEntry *poses;
    f32 combined_radius;
    s32 did_hit = 0;
    u32 slot_idx;

    if ((u8)mode_flag == 0u) {
        return 0;
    }
    if (MapGeom_BindPortalModel(unit, entry_index, &portal_state, &portal_entry, &runtime,
            &model_node, &model_hdr, &parts, &anim_packet, &poses) == 0) {
        return 0;
    }

    combined_radius = portal_state->bounds_sphere_70.w + segment[0].w;
    if (Particle_DistanceSq3D(&segment[0], &portal_state->bounds_sphere_70) >
            (combined_radius * combined_radius)) {
        return 0;
    }

    for (slot_idx = ((runtime->mode_flags_1e >> 3) & 1u); slot_idx < (u32)model_node->sub_count_06; ++slot_idx) {
        u8 part_idx = poses[slot_idx + 2u].part_index_b2;
        u32 cull_flag = (portal_state->scale_60 <= 1.0f) ? 0u : 1u;

        if (part_idx == 0xFFu || part_idx >= model_hdr->part_count_1c) {
            continue;
        }
        if (parts[part_idx].mesh_res == NULL || parts[part_idx].coll_res == NULL) {
            continue;
        }
        if (ObjBehavior_TraceModelSegmentBatch(out_hit, &parts[part_idx], anim_packet,
                &segment[0], &poses[slot_idx + 1u].world_mat,
                (u8)mode_flag, cull_flag) != 0) {
            MapGeom_WriteQueryHit(out_hit, NULL, model_hdr, (s32)slot_idx,
                unit, portal_entry, portal_state);
            did_hit = 1;
            if ((u8)mask_byte != 0u) {
                return 1;
            }
        }
    }

    return did_hit;
}

static s32 MapGeom_BindUnitModel(
    const StaMapGeomUnit *unit,
    const StaMapModelHeader **out_model_hdr,
    const StaMapModelPartEntry **out_parts,
    const StaAnimBankPacket **out_anim_packet,
    const StaMapAnimPoseEntry **out_poses
) {
    const StaMapModelHeader *hdr;
    const StaAnimBankPacket *packet;
    StaAnimChannelBlock *chan_block;
    void *poses_raw;

    if (unit == NULL || (unit->active_flags_1d8 & 2u) != 0u || (unit->active_flags_1d8 & 1u) == 0u) {
        return 0;
    }
    if (unit->model_ref_04 == NULL) {
        return 0;
    }

    hdr = *unit->model_ref_04;
    if (hdr == NULL) {
        return 0;
    }

    packet = hdr->anim_handle_10->packet;
    chan_block = AnimBank_BindActiveChannel(hdr->anim_handle_10);
    if (chan_block == NULL || hdr->part_count_1c == 0u) {
        return 0;
    }

    poses_raw = chan_block;
    *out_model_hdr = hdr;
    *out_parts = (const void *)(hdr->payload_40 +
        ((u32)hdr->count_14 * 16u) + ((u32)hdr->count_16 * 8u) + ((u32)hdr->count_18 * 4u));
    *out_anim_packet = packet;
    *out_poses = poses_raw;
    return 1;
}

static const StaMapModelPartEntry *MapGeom_GetUnitSlotPart(
    const StaMapGeomUnit *unit,
    const StaMapModelHeader *model_hdr,
    const StaMapModelPartEntry *parts,
    const StaMapAnimPoseEntry *poses,
    u32 slot_idx
) {
    const StaMapGeomSlot *slot = &unit->slots_134[slot_idx];
    u8 draw_flags = unit->scene_refs_178[slot_idx].draw_flags;
    u8 part_idx;

    if (slot->group_idx_1a == -1) {
        return NULL;
    }
    if ((draw_flags & 0x01u) == 0u || ((draw_flags >> 1) & 1u) != 0u) {
        return NULL;
    }

    part_idx = poses[slot_idx + 2u].part_index_b2;
    if (part_idx == 0xFFu || part_idx >= model_hdr->part_count_1c) {
        return NULL;
    }
    if (parts[part_idx].mesh_res == NULL || parts[part_idx].coll_res == NULL) {
        return NULL;
    }

    return &parts[part_idx];
}

s32 StageCollision_QueryChannelPortalRay(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *ray_query,
    u32 active_flag,
    u32 stop_on_first
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    const StaMapModelHeader *model_hdr;
    const StaMapModelPartEntry *parts;
    const StaAnimBankPacket *anim_packet;
    const StaMapAnimPoseEntry *poses;
    StaMapQueryHit scratch_hit;
    f32 best_dist;
    s32 did_hit = 0;
    u32 slot_idx;

    if ((u8)active_flag == 0u ||
        MapGeom_BindUnitModel(unit, &model_hdr, &parts, &anim_packet, &poses) == 0) {
        return 0;
    }

    memset(&scratch_hit, 0, sizeof(scratch_hit));
    best_dist = 1.0f;
    if (ray_query[1].w > 0.0f) {
        best_dist += ray_query[0].w / ray_query[1].w;
    }

    for (slot_idx = 0u; slot_idx < (u32)unit->slot_count_6c; ++slot_idx) {
        const StaMapModelPartEntry *part =
            MapGeom_GetUnitSlotPart(unit, model_hdr, parts, poses, slot_idx);

        if (part == NULL) {
            continue;
        }
        if (ObjBehavior_TraceModelRay(&scratch_hit, part, anim_packet, ray_query,
                &poses[slot_idx + 1u].world_mat, (u8)active_flag, 1u) == 0) {
            continue;
        }
        if (scratch_hit.position.w < best_dist) {
            best_dist = scratch_hit.position.w;
            MapGeom_WriteQueryHit(out_hit, &scratch_hit, model_hdr, (s32)slot_idx,
                unit, NULL, NULL);
            did_hit = 1;
            if ((u8)stop_on_first != 0u) {
                return 1;
            }
        }
    }

    return did_hit;
}

s32 StageCollision_QueryChannelSegment(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *segment,
    u32 active_flag,
    u32 mask_byte
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    const StaMapModelHeader *model_hdr;
    const StaMapModelPartEntry *parts;
    const StaAnimBankPacket *anim_packet;
    const StaMapAnimPoseEntry *poses;
    s32 did_hit = 0;
    u32 slot_idx;

    if ((u8)active_flag == 0u ||
        MapGeom_BindUnitModel(unit, &model_hdr, &parts, &anim_packet, &poses) == 0) {
        return 0;
    }

    for (slot_idx = 0u; slot_idx < (u32)unit->slot_count_6c; ++slot_idx) {
        const StaMapModelPartEntry *part =
            MapGeom_GetUnitSlotPart(unit, model_hdr, parts, poses, slot_idx);

        if (part == NULL) {
            continue;
        }
        if (ObjBehavior_TraceModelSegment(out_hit, part, anim_packet, &segment[0], &segment[1],
                &poses[slot_idx + 1u].world_mat, (u8)active_flag, 1u) != 0) {
            MapGeom_WriteQueryHit(out_hit, NULL, model_hdr, (s32)slot_idx, unit, NULL, NULL);
            did_hit = 1;
            if ((u8)mask_byte != 0u) {
                return 1;
            }
        }
    }

    return did_hit;
}

s32 StageCollision_QueryChannelSegmentBatch(
    StaChannelUnit *unit_arg,
    StaActorOpsTraceHit *out_hit,
    const StaVec4f *segment,
    u32 active_flag,
    u32 mask_byte
) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(unit_arg);
    const StaMapModelHeader *model_hdr;
    const StaMapModelPartEntry *parts;
    const StaAnimBankPacket *anim_packet;
    const StaMapAnimPoseEntry *poses;
    s32 did_hit = 0;
    u32 slot_idx;

    if ((u8)active_flag == 0u ||
        MapGeom_BindUnitModel(unit, &model_hdr, &parts, &anim_packet, &poses) == 0) {
        return 0;
    }

    for (slot_idx = 0u; slot_idx < (u32)unit->slot_count_6c; ++slot_idx) {
        const StaMapModelPartEntry *part =
            MapGeom_GetUnitSlotPart(unit, model_hdr, parts, poses, slot_idx);

        if (part == NULL) {
            continue;
        }
        if (ObjBehavior_TraceModelSegmentBatch(out_hit, part, anim_packet, &segment[0],
                &poses[slot_idx + 1u].world_mat, (u8)active_flag, 1u) != 0) {
            MapGeom_WriteQueryHit(out_hit, NULL, model_hdr, (s32)slot_idx, unit, NULL, NULL);
            did_hit = 1;
            if ((u8)mask_byte != 0u) {
                return 1;
            }
        }
    }

    return did_hit;
}

void MapGeometry_GetSlotBoneTransform(
    const void *model_hdr_raw,
    const void *poses_raw,
    u32 slot_step_idx,
    StaVec4f *out_vec,
    StaMat44 *out_mat
) {
    const StaMapModelHeader *model_hdr = model_hdr_raw;
    const StaMapAnimPoseEntry *poses = poses_raw;
    const StaMapAnimPoseEntry *pose_cur = &poses[slot_step_idx];
    u8 bone_idx = poses[slot_step_idx + 1u].bone_index_b0;
    const u8 *packet_bytes = (const u8 *)model_hdr->anim_handle_10->packet;

    if (bone_idx != 0xFFu) {
        const StaMapModelBoneDesc *bones = (const void *)model_hdr->payload_40;
        const u8 *bone_data = packet_bytes + bones[bone_idx].offset;

        if ((bone_data[0x0Fu] & 1u) != 0u) {
            const void *src_vec_raw = bone_data + 0x10u;
            MapGeom_CopyVec(out_vec, src_vec_raw);
            MapGeom_CopyMat(out_mat, &pose_cur->world_mat);
            return;
        }
    }

    MapGeom_CopyVec(out_vec, &gWorldZeroVec4);
    MapGeom_CopyMat(out_mat, &kIdentityMat44);
}

static void MapGeom_BuildSlotTransform(
    const StaMapGeomSlot *slot,
    StaMapAnimPoseEntry *pose_slot,
    StaMapAnimPoseEntry *pose_next
) {
    StaVec4f pos_vec;
    StaVec4f rot_vec;
    StaVec4f scale_vec;
    StaVec4f anchor_pos;

    pos_vec.x = slot->pos_00.x;
    pos_vec.y = slot->pos_00.y;
    pos_vec.z = slot->pos_00.z;
    pos_vec.w = 1.0f;

    rot_vec.x = kMapGeomScaleUnit * (f32)slot->rot_x_0c;
    rot_vec.y = kMapGeomScaleUnit * (f32)slot->rot_y_0e;
    rot_vec.z = kMapGeomScaleUnit * (f32)slot->rot_z_10;
    rot_vec.w = 0.0f;

    scale_vec.x = kMapGeomScaleUnit * (f32)slot->scale_x_12;
    scale_vec.y = kMapGeomScaleUnit * (f32)slot->scale_y_14;
    scale_vec.z = kMapGeomScaleUnit * (f32)slot->scale_z_16;
    scale_vec.w = 1.0f;

    Math_BuildTransformMatrix(&pose_next->local_mat, &pos_vec, &rot_vec, &scale_vec);
    Math_BuildTransformMatrix(&pose_slot->world_mat, &pos_vec, &rot_vec, &scale_vec);
    PlayerFocus_CopyAnchorPos(&anchor_pos);

    MapGeom_AddVec(&pose_next->local_mat.rows[3], &pose_next->local_mat.rows[3], &anchor_pos);
    MapGeom_AddVec(&pose_slot->world_mat.rows[3], &pose_slot->world_mat.rows[3], &anchor_pos);
    pose_next->local_mat.rows[3].w = 1.0f;
    pose_slot->world_mat.rows[3].w = 1.0f;
}

static void MapGeom_ApplySlotLighting(
    StaMapGeomUnit *unit,
    const StaMapGeomSlot *slot,
    const void *model_hdr,
    StaMapAnimPoseEntry *poses,
    u32 slot_idx
) {
    StaVec4f packed_color;
    StaVec4f bone_pos;
    StaMat44 bone_mat;
    const StaLightRig *light_rig;
    u32 rig_handle = 0u;

    if (((slot->flags_28 >> 5) & 1u) != 0u) {
        const StaStageBank *stage_bank = (const void *)unit;
        const StaMapStageSlot *stage_slot =
            (const void *)StageBank_FindActiveSlot(stage_bank, slot->stage_slot_id_25);

        if (stage_slot != NULL) {
            VoiceBank_PackLightColor(&packed_color, &stage_slot->color_20);
            VoiceBank_SubmitLightPacket(&packed_color, &stage_slot->pos_10);
        } else {
            VoiceBank_SubmitDefaultLightPacket();
        }
    } else {
        VoiceBank_SubmitDefaultLightPacket();
    }

    MapGeometry_GetSlotBoneTransform(model_hdr, poses, slot_idx + 1u, &bone_pos, &bone_mat);
    {
        f32 saved_w = bone_pos.w;
        bone_pos.w = 1.0f;
        MapGeom_ApplyMat(&bone_pos, &bone_mat, &bone_pos);
        bone_pos.w = saved_w;
    }

    light_rig = (slot->light_idx_21 == -1)
        ? &gDefaultLightRig
        : &unit->light_rigs_188[slot->light_idx_21];
    memcpy(&rig_handle, &light_rig, sizeof(rig_handle));
    ShaderFx_ApplyChannelLights(poses, rig_handle, &bone_pos, &bone_mat, 12u, 0u);
}

static s32 MapGeom_IsSlotVisibleForPass(
    const StaMapGeomSlot *slot,
    s16 active_mask_id,
    u32 primary_vis_mask,
    u32 area_vis_mask,
    u32 *collected_vis_mask
) {
    u32 bit_mask = 1u << slot->vis_bit_20;

    if (active_mask_id == -1) {
        if ((slot->mesh_flags_2c & 0x2000u) == 0u) {
            return 0;
        }
        if (slot->area_id_24 != 0u && (u32)slot->area_id_24 != (u32)gSoundTargetAreaId) {
            return 0;
        }
        if ((area_vis_mask & bit_mask) == 0u) {
            return 0;
        }
    } else if ((primary_vis_mask & bit_mask) == 0u) {
        return 0;
    }

    *collected_vis_mask |= bit_mask;
    return 1;
}

static u32 MapGeom_ResolveAreaVisMask(const StaMapGeomUnit *unit) {
    const StaMapGeomUnit *area_unit;
    s16 area_mask_id;

    if (gSoundAreaPackNodePtr == NULL) {
        return 0u;
    }

    area_unit = MapGeom_ToConstUnit(*gSoundAreaPackNodePtr);
    if (area_unit == NULL || area_unit == unit) {
        return 0u;
    }

    area_mask_id = (area_unit->override_8e != -2) ? area_unit->override_8e : area_unit->state_8c;
    if (area_mask_id == -1) {
        return 0u;
    }

    return area_unit->vis_masks_154[area_mask_id + 0x20];
}

void MapGeometry_RenderChannelPass(StaChannelUnit *channel_unit, StaMapGeomSlotPredicate slot_filter) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(channel_unit);
    s16 active_mask_id;
    u32 primary_vis_mask = 0u;
    u32 area_vis_mask;
    u32 collected_vis_mask = 0u;
    void *root_handle;
    StaAnimChannelBlock *chan_block;
    void *poses_raw;
    StaMapAnimPoseEntry *poses;
    const StaMapSceneModelInst *scene_inst;
    const StaMapModelHeader *model_hdr;
    u32 idx;

    if ((unit->active_flags_1d8 & 1u) == 0u) {
        return;
    }

    active_mask_id = (unit->override_8e != -2) ? unit->override_8e : unit->state_8c;
    if (active_mask_id != -1) {
        primary_vis_mask = unit->vis_masks_154[active_mask_id];
    }
    area_vis_mask = MapGeom_ResolveAreaVisMask(unit);

    root_handle = unit->scene_refs_178[0].root;
    chan_block = AnimBank_BindActiveChannel(root_handle);
    poses_raw = chan_block;
    poses = poses_raw;
    scene_inst = unit->scene_refs_178[0].root->inst;
    model_hdr = scene_inst->triple->hdr;

    for (idx = 0u; idx < (u32)unit->slot_count_6c; ++idx) {
        StaMapGeomSlot *slot = &unit->slots_134[idx];
        u32 mesh_flags = slot->mesh_flags_2c;

        if (slot->part_index_18 == -1 || (slot->flags_28 & 1u) != 0u) {
            continue;
        }
        if ((unit->scene_refs_178[idx].draw_flags & 1u) == 0u) {
            continue;
        }

        slot->flags_28 &= (u8)~0x10u;
        if (MapGeom_IsSlotVisibleForPass(
                slot, active_mask_id, primary_vis_mask, area_vis_mask, &collected_vis_mask) == 0) {
            continue;
        }

        slot->flags_28 |= 0x10u;
        if (slot_filter(chan_block, mesh_flags) != 0) {
            continue;
        }

        if (((slot->flags_28 >> 2) & 1u) != 0u) {
            MapGeom_BuildSlotTransform(slot, &poses[idx + 1u], &poses[idx + 2u]);
        }

        MapGeom_ApplySlotLighting(unit, slot, model_hdr, poses, idx);
        ModelRender_DrawPosePart(model_hdr, scene_inst, poses, idx + 1u, mesh_flags);
        unit->drawn_slot_count_88 += 1u;
    }

    GsDma_FlushActivePacket();
    PortalGate_UpdateActiveLinks(unit, slot_filter, primary_vis_mask, collected_vis_mask, active_mask_id);
}

s32 MapGeometry_FilterOpaqueSlot(void *anim_chan, u32 mesh_flags) {
    if ((mesh_flags & 0x04u) == 0u) {
        return 1;
    }
    ShaderFx_FilterSlotPass(anim_chan, mesh_flags, 0u);
    return 0;
}

s32 MapGeometry_FilterAlphaSlot(void *anim_chan, u32 mesh_flags) {
    if ((mesh_flags & 0x08u) != 0u) {
        return 1;
    }
    ShaderFx_FilterSlotPass(anim_chan, mesh_flags, 3u);
    return 0;
}

void MapGeometry_DrawChannel(StaChannelUnit *channel_unit) {
    StaMapGeomUnit *unit = MapGeom_ToUnit(channel_unit);

    unit->drawn_slot_count_88 = 0u;
    unit->reset_counter_8a = 0u;

    if ((unit->active_flags_1d8 & 0x0Cu) != 0u) {
        return;
    }

    PacketDma_SetFovScale((f32)unit->meta_158->fov_scale_ba);
    if ((unit->meta_158->draw_opaque_bc & 1u) != 0u) {
        MapGeometry_RenderChannelPass(channel_unit, MapGeometry_FilterOpaqueSlot);
    }

    MapGeometry_RenderChannelPass(channel_unit, MapGeometry_FilterAlphaSlot);
    ShaderFx_FlushPass();

    if (unit->timer_20 != 0u) {
        unit->timer_20 -= 1u;
    }
}
