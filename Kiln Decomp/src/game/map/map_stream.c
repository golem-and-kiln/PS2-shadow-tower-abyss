/* Map stream channel loading, actor/sub-slot management, and stage light/fog setup. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map/map_stream.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

static const f32 kMapStreamFixedScaleUnit = 1.0f / 4096.0f;
static const f32 kMapStreamAnimFps = 30.0f;
static const f32 kMapStreamColorScale = 255.0f;

static void MapStream_CopyVec(StaVec4f *dst_vec, const StaVec4f *src_vec) {
    sceVu0CopyVector(&dst_vec->x, &src_vec->x);
}

static void MapStream_AddVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0AddVector(&dst_vec->x, &lhs_vec->x, &rhs_vec->x);
}

static void MapStream_SubVec(StaVec4f *dst_vec, const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    sceVu0SubVector(&dst_vec->x, &lhs_vec->x, &rhs_vec->x);
}

static void MapStream_ScaleVec(StaVec4f *dst_vec, const StaVec4f *src_vec, f32 scalar_value) {
    sceVu0ScaleVector(&dst_vec->x, &src_vec->x, scalar_value);
}

static f32 MapStream_DotVec(const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    return sceVu0InnerProduct(&lhs_vec->x, &rhs_vec->x);
}

static void MapStream_CopyMat(StaMat44 *dst_mat, const StaMat44 *src_mat) {
    void *dst_raw = dst_mat;
    const void *src_raw = src_mat;
    sceVu0CopyMatrix(dst_raw, src_raw);
}

static s32 MapStream_GetRegistryActiveSlot(void) {
    s32 slot_index = 0;
    memcpy(&slot_index, &gChannelRegistry.padding_head[4], sizeof(slot_index));
    return slot_index;
}

static void MapStream_SetRegistryActiveSlot(s32 slot_index) {
    memcpy(&gChannelRegistry.padding_head[4], &slot_index, sizeof(slot_index));
}

static void *MapStream_GetRegistrySlotPtr(s32 slot_index) {
    if (slot_index == 0) {
        return gChannelRegistry.primary_slot;
    }
    return gChannelRegistry.secondary_slot;
}

static void MapStream_SetRegistrySlotPtr(s32 slot_index, void *slot_handle) {
    if (slot_index == 0) {
        gChannelRegistry.primary_slot = slot_handle;
    } else {
        gChannelRegistry.secondary_slot = slot_handle;
    }
}

static s32 MapStream_FindUnitSlotIndex(const StaMapStreamUnit *stream_unit) {
    if (gChannelRegistry.primary_slot != NULL &&
        (const void *)(*gChannelRegistry.primary_slot) == (const void *)stream_unit) {
        return 0;
    }
    if (gChannelRegistry.secondary_slot != NULL &&
        (const void *)(*gChannelRegistry.secondary_slot) == (const void *)stream_unit) {
        return 1;
    }
    return -1;
}

static u32 MapStream_MakeTagFromChars(char char_a, char char_b, char char_c, char char_d) {
    u32 byte_a = (u32)(u8)char_a;
    u32 byte_b = (u32)(u8)char_b << 8;
    u32 byte_c = (u32)(u8)char_c << 16;
    u32 byte_d = (u32)(u8)char_d << 24;
    return byte_a | byte_b | byte_c | byte_d;
}

static void MapStream_SetPackedBit(u8 *target_byte, u32 bit_mask, u32 enabled) {
    if (enabled != 0u) {
        *target_byte = (u8)((*target_byte & ~bit_mask) | bit_mask);
    } else {
        *target_byte = (u8)(*target_byte & ~bit_mask);
    }
}

static s32 MapStream_VectorsDiffer(const StaVec4f *lhs_vec, const StaVec4f *rhs_vec) {
    if ((lhs_vec->x - rhs_vec->x) != 0.0f) {
        return 1;
    }
    if ((lhs_vec->y - rhs_vec->y) != 0.0f) {
        return 1;
    }
    if ((lhs_vec->z - rhs_vec->z) != 0.0f) {
        return 1;
    }
    return 0;
}

static void MapStream_UnpackEntryVectors(
    const StaMapStreamPortalEntry *entry_data,
    StaVec4f *out_position,
    StaVec4f *out_rotation,
    StaVec4f *out_scale
) {
    out_position->x = entry_data->position.x;
    out_position->y = entry_data->position.y;
    out_position->z = entry_data->position.z;
    out_position->w = 1.0f;

    out_rotation->x = kMapStreamFixedScaleUnit * (f32)entry_data->rot_x;
    out_rotation->y = kMapStreamFixedScaleUnit * (f32)entry_data->rot_y;
    out_rotation->z = kMapStreamFixedScaleUnit * (f32)entry_data->rot_z;
    out_rotation->w = 0.0f;

    out_scale->x = kMapStreamFixedScaleUnit * (f32)entry_data->scale_x;
    out_scale->y = kMapStreamFixedScaleUnit * (f32)entry_data->scale_y;
    out_scale->z = kMapStreamFixedScaleUnit * (f32)entry_data->scale_z;
    out_scale->w = 1.0f;
}

static s32 MapStream_IsActorWithinRange(
    const StaMapStreamUnit *stream_unit,
    const StaVec3f *local_origin,
    u32 max_delta_y,
    u32 max_dist_xz
) {
    StaVec4f player_target;
    StaVec4f world_origin;
    f32 delta_y;
    f32 dist_xz;

    PlayerFocus_UpdateTargetVec(&player_target);
    world_origin.x = local_origin->x;
    world_origin.y = local_origin->y;
    world_origin.z = local_origin->z;
    world_origin.w = 1.0f;
    MapStream_AddVec(&world_origin, &world_origin, &stream_unit->anchor_pos);

    delta_y = fabsf(world_origin.y - player_target.y);
    dist_xz = Particle_DistanceXZ(&world_origin, &player_target);
    if ((f32)max_delta_y < delta_y) {
        return 0;
    }
    if (max_dist_xz != 0u && dist_xz > (f32)max_dist_xz) {
        return 0;
    }
    return 1;
}

static void MapStream_SpawnActorsInRange(StaMapStreamUnit *stream_unit, s32 unit_slot_index) {
    StaMapStreamUnit **registry_slot = MapStream_GetRegistrySlotPtr(unit_slot_index);
    u32 loop_index;

    for (loop_index = 0u; loop_index < (u32)stream_unit->actor_count; loop_index++) {
        const StaMapStreamActorEntry *actor_entry = &stream_unit->actor_entries[loop_index];
        StaMapStreamActorSlot *actor_slot = &stream_unit->actor_slots[loop_index];
        u32 code_mod = (u32)actor_entry->code_id % 100u;
        u32 word_index = code_mod >> 5;
        u32 bit_mask = 1u << (code_mod & 0x1Fu);
        u32 slot_status = AreaFlag_GetAreaSlotStatus((s32)stream_unit->unit_id, (s32)(u16)code_mod);
        void *allocated_unit;

        if (slot_status >= (u32)actor_entry->spawn_limit) {
            continue;
        }
        if ((stream_unit->spawned_masks[word_index] & bit_mask) != 0u) {
            continue;
        }
        if (MapStream_IsActorWithinRange(
                stream_unit,
                &actor_entry->position,
                actor_entry->spawn_dy,
                actor_entry->spawn_dist
            ) == 0) {
            continue;
        }

        actor_slot->seq_id = EffectCore_NextSequenceId();
        allocated_unit = ZoneUnit_AllocSlot(actor_entry->unit_kind);
        actor_slot->unit_handle = allocated_unit;
        ZoneUnit_BindSpawnEntry(*actor_slot->unit_handle, *registry_slot, loop_index & 0xFFFFu);
        stream_unit->spawned_masks[word_index] |= bit_mask;
    }
}

static void MapStream_DeactivateActorEntry(
    StaMapStreamUnit *stream_unit,
    const StaMapStreamActorEntry *actor_entry,
    void *unit_ptr,
    u32 word_index,
    u32 bit_mask
) {
    ZoneUnit_Deactivate(unit_ptr);
    if (((actor_entry->flags >> 3) & 1u) == 0u && stream_unit->active_actor_count != 0u) {
        stream_unit->active_actor_count -= 1u;
    }
    stream_unit->active_masks[word_index] |= bit_mask;
}

static void MapStream_ActivateActorEntry(
    StaMapStreamUnit *stream_unit,
    const StaMapStreamActorEntry *actor_entry,
    void *unit_ptr
) {
    ZoneLayout_ActivateSessionState(unit_ptr);
    if (((actor_entry->flags >> 3) & 1u) == 0u) {
        stream_unit->active_actor_count += 1u;
    }
}

static void MapStream_StepSingleActor(StaMapStreamUnit *stream_unit, u32 loop_index) {
    const StaMapStreamActorEntry *actor_entry = &stream_unit->actor_entries[loop_index];
    void **actor_handle = stream_unit->actor_slots[loop_index].unit_handle;
    u32 code_mod = (u32)actor_entry->code_id % 100u;
    u32 word_index = code_mod >> 5;
    u32 bit_mask = 1u << (code_mod & 0x1Fu);
    void *unit_raw;
    StaMapStreamActorCtrl *actor_ctrl;

    if (actor_handle == NULL || *actor_handle == NULL) {
        return;
    }
    unit_raw = *actor_handle;
    actor_ctrl = unit_raw;
    if ((actor_ctrl->unit_flags & 1u) == 0u) {
        return;
    }

    if (((actor_ctrl->unit_flags >> 2) & 1u) != 0u) {
        if ((UnitController_GetControlBFlagBit3(unit_raw) & 0xFFu) == 1u) {
            MapStream_DeactivateActorEntry(stream_unit, actor_entry, unit_raw, word_index, bit_mask);
        } else if (((actor_entry->flags >> 3) & 1u) == 0u &&
                   MapStream_IsActorWithinRange(
                       stream_unit,
                       &actor_entry->position,
                       actor_entry->despawn_dy,
                       actor_entry->despawn_dist
                   ) == 0) {
            MapStream_DeactivateActorEntry(stream_unit, actor_entry, unit_raw, word_index, bit_mask);
        }
        return;
    }

    if (AreaFlag_GetAreaSlotStatus((s32)stream_unit->unit_id, (s32)(u16)code_mod) >=
        (u32)actor_entry->spawn_limit) {
        return;
    }
    if ((actor_entry->flags & 3u) == 2u && (stream_unit->ready_masks[word_index] & bit_mask) == 0u) {
        return;
    }
    if (MapStream_IsActorWithinRange(
            stream_unit,
            &actor_entry->position,
            actor_entry->despawn_dy,
            actor_entry->despawn_dist
        ) == 0) {
        stream_unit->active_masks[word_index] &= ~bit_mask;
        return;
    }

    if (((actor_entry->flags >> 3) & 1u) == 0u &&
        stream_unit->active_actor_count >= (u32)stream_unit->meta->max_active_actors) {
        if (((actor_entry->flags >> 4) & 1u) == 0u) {
            stream_unit->active_masks[word_index] |= bit_mask;
        }
        return;
    }

    if ((actor_entry->flags & 3u) == 1u) {
        MapStream_ActivateActorEntry(stream_unit, actor_entry, unit_raw);
    } else if ((stream_unit->active_masks[word_index] & bit_mask) == 0u) {
        if ((RandomState_Next() % 100u) < (u32)actor_entry->spawn_chance) {
            MapStream_ActivateActorEntry(stream_unit, actor_entry, unit_raw);
        }
        stream_unit->active_masks[word_index] |= bit_mask;
    }
}

/* 0x001B40B0 */
void MapStream_ApplyUnitFovScale(const void *channel_unit) {
    const StaMapStreamUnit *stream_unit = channel_unit;
    PacketDma_SetFovScale((f32)stream_unit->meta->fov_scale);
}

/* 0x001B40F0 */
StaLightEnvSlot *ChannelRegistry_GetLightSlot(const StaChannelUnit *unit, s32 slot_index) {
    const void *unit_raw = unit;
    const StaMapStreamUnit *stream_unit = unit_raw;
    void *entry_raw = &stream_unit->light_entries[slot_index];
    return entry_raw;
}

/* 0x001B4100 */
void ChannelRegistry_RebuildUnitLightRigs(StaChannelUnit *unit) {
    void *unit_raw = unit;
    StaMapStreamUnit *stream_unit = unit_raw;
    u32 loop_index;

    for (loop_index = 0u; loop_index < (u32)stream_unit->light_count; loop_index++) {
        const StaMapStreamLightEntry *light_entry = &stream_unit->light_entries[loop_index];
        LightRig_BuildFromAngles(
            &stream_unit->light_rigs[loop_index],
            &light_entry->dir_primary,
            &light_entry->dir_secondary,
            &gWorldZeroVec4,
            &gWorldZeroVec4,
            &light_entry->color_primary,
            &light_entry->color_secondary,
            &gWorldZeroVec4,
            &gWorldZeroVec4,
            &light_entry->base_params,
            &light_entry->ambient_color
        );
    }
}

/* 0x001B41C0 */
void MapStream_UpdateSubSlotVisibility(void *channel_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    s32 slot_index;
    u32 unit_vis_mask = 0u;
    u32 pack_vis_mask = 0u;
    u32 loop_index;

    if (stream_unit == NULL || (stream_unit->active_flags & 1u) == 0u) {
        return;
    }

    slot_index = (stream_unit->override_slot != -2)
        ? (s32)stream_unit->override_slot
        : (s32)stream_unit->active_slot;
    if (slot_index != -1) {
        unit_vis_mask = stream_unit->vis_masks[slot_index];
    }

    if (gSoundAreaPackNodePtr != NULL) {
        const void *pack_raw = *gSoundAreaPackNodePtr;
        const StaMapStreamUnit *pack_unit = pack_raw;
        if (pack_unit != NULL && pack_unit != stream_unit && pack_unit->active_slot != -1) {
            pack_vis_mask = pack_unit->vis_masks[pack_unit->active_slot + 32];
        }
    }

    for (loop_index = 0u; loop_index < (u32)stream_unit->sub_slot_count; loop_index++) {
        StaMapStreamSubSlotNode *sub_node = &stream_unit->sub_slot_nodes[loop_index];
        u32 vis_bit;
        s32 enable_node;

        if (sub_node->node == NULL || ((sub_node->flags >> 1) & 1u) != 0u) {
            continue;
        }
        SceneNode_SetFlagBit2(sub_node->node, 0u);
        vis_bit = stream_unit->sub_slots[loop_index].vis_bit;
        if (vis_bit < 0x20u) {
            u32 active_mask = (slot_index == -1) ? pack_vis_mask : unit_vis_mask;
            enable_node = ((active_mask & (1u << vis_bit)) != 0u) ? 1 : 0;
        } else {
            enable_node = (slot_index != -1) ? 1 : 0;
        }
        if (enable_node != 0) {
            SceneNode_SetFlagBit2(sub_node->node, 1u);
        }
    }
}

/* 0x001B43A0 */
void MapStream_UpdateChannelActors(void *channel_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    s32 slot_index = MapStream_FindUnitSlotIndex(stream_unit);
    u32 loop_index;

    if (stream_unit->actor_count > 0u) {
        MapStream_SpawnActorsInRange(stream_unit, slot_index);
    }
    for (loop_index = 0u; loop_index < (u32)stream_unit->actor_count; loop_index++) {
        MapStream_StepSingleActor(stream_unit, loop_index);
    }
}

/* 0x001B4AF0 */
void MapStream_ResetChannelNodes(void *channel_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    if (stream_unit != NULL && stream_unit->scene_refs != NULL) {
        AnimPlayer_ApplyRootTransform(stream_unit->scene_refs[0].root->inst, &kIdentityMat44);
        PortalGate_ClearAllAnimQueues(stream_unit);
    }
}

/* 0x001B4B50 */
void MapStream_StepChannelFrame(void *channel_unit, f32 delta_time) {
    StaMapStreamUnit *stream_unit = channel_unit;
    AnimPlayer_ApplyRootTransform(stream_unit->scene_refs[0].root->inst, &kIdentityMat44);
    PortalGate_UpdateAllPortals(stream_unit, delta_time);
    MapStream_UpdateChannelActors(stream_unit);
    MapStream_UpdateSubSlotVisibility(stream_unit);
    if (stream_unit->trigger_grid != NULL) {
        TriggerScript_StepAllThreads(*stream_unit->trigger_grid);
    }
}

/* 0x001B4BD0 */
void MapStream_ApplyChannelOffset(void *channel_unit, const StaVec4f *offset) {
    StaMapStreamUnit *stream_unit = channel_unit;
    if (MapStream_VectorsDiffer(&stream_unit->anchor_pos, offset) != 0) {
        MapStream_CopyVec(&stream_unit->anchor_pos, offset);
        stream_unit->anchor_pos.w = 0.0f;
        stream_unit->state_flag = 2u;
        if ((stream_unit->active_flags & 1u) != 0u) {
            MapStream_CopyVec(&stream_unit->scene_refs[0].root->inst->root_offset, &stream_unit->anchor_pos);
        }
    }
}

/* 0x001B4CB0 */
void MapStream_RebaseWorldOrigin(void) {
    s32 other_slot = (MapStream_GetRegistryActiveSlot() == 0) ? 1 : 0;
    StaVec4f rebase_offset;
    StaMapStreamUnit **other_handle;
    StaMapStreamUnit **primary_handle;

    if (gCameraWorldDirtyFlag == 0) {
        return;
    }

    MapStream_CopyVec(&rebase_offset, &gWorldCameraOriginVec);
    other_handle = MapStream_GetRegistrySlotPtr(other_slot);
    if (other_handle != NULL && *other_handle != NULL) {
        MapStream_ApplyChannelOffset(*other_handle, &gWorldZeroVec4);
    }

    MapStream_ScaleVec(&rebase_offset, &rebase_offset, -1.0f);
    primary_handle = MapStream_GetRegistrySlotPtr((other_slot != 0) ? 0 : 1);
    if (primary_handle != NULL && *primary_handle != NULL) {
        MapStream_ApplyChannelOffset(*primary_handle, &rebase_offset);
    }

    ZoneUnit_ShiftAllPositions(&rebase_offset);
    StageItem_ShiftAllPositions(&rebase_offset);
    SceneNode_ShiftAllPositions(&rebase_offset);
    GfxFade_ShiftTargetPosition(&rebase_offset);
    StageSlot_ShiftLightPositions(&rebase_offset);
    FogVolume_ShiftAllPositions(&rebase_offset);
    Sound3D_ShiftAllVoicePositions(&rebase_offset);
    SoundSource3D_ApplyWorldOffset(&rebase_offset);
    gCameraWorldDirtyFlag = -1;
}

/* 0x001B4F20 */
void MapStream_ResolveHeaderPointers(void *channel_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    void *data_raw = *stream_unit->model_res->model_hdr->data_handle;
    u8 *data_bytes = data_raw;
    u8 *runtime_bytes = *stream_unit->runtime_block;
    u32 runtime_offset = 0u;
    u32 loop_index;

    if (stream_unit->part_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_parts];
        stream_unit->part_slots = field_raw;
    }
    if (stream_unit->portal_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_portals];
        stream_unit->portals = field_raw;
    }
    if (stream_unit->actor_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_actors];
        stream_unit->actor_entries = field_raw;
    }
    if (stream_unit->effect_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_effects];
        stream_unit->effect_entries = field_raw;
    }
    if (stream_unit->light_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_lights];
        stream_unit->light_entries = field_raw;
    }
    if (stream_unit->sound_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_sounds];
        stream_unit->sound_entries = field_raw;
    }
    if (stream_unit->se_entry_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_se_entries];
        stream_unit->se_entries = field_raw;
    }
    if (stream_unit->sub_slot_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_sub_slots];
        stream_unit->sub_slots = field_raw;
    }
    if (stream_unit->stage_light_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_stage_lights];
        stream_unit->stage_lights = field_raw;
    }
    if (stream_unit->fog_count != 0u) {
        void *field_raw = &data_bytes[stream_unit->off_fogs];
        stream_unit->fog_entries = field_raw;
    }

    stream_unit->route_data = (stream_unit->off_scripts != 0u) ? &data_bytes[stream_unit->off_scripts] : NULL;
    stream_unit->script_data = (stream_unit->off_msgs != 0u) ? &data_bytes[stream_unit->off_msgs] : NULL;
    stream_unit->vis_masks = (void *)&data_bytes[stream_unit->off_vis_masks];
    stream_unit->meta = (void *)&data_bytes[stream_unit->off_meta];
    stream_unit->portal_runtimes = (void *)&data_bytes[stream_unit->off_portal_runtimes];
    stream_unit->msg_data = (stream_unit->off_routes != 0u) ? &data_bytes[stream_unit->off_routes] : NULL;
    stream_unit->meta_extra = (void *)(&data_bytes[stream_unit->off_meta + 0x36u]);

    if (stream_unit->part_count != 0u) {
        stream_unit->scene_refs = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset += (u32)stream_unit->part_count * 8u;
    if (stream_unit->actor_count != 0u) {
        stream_unit->actor_slots = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset += (u32)stream_unit->actor_count * 8u;
    if (stream_unit->effect_count != 0u) {
        stream_unit->effect_nodes = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset = (runtime_offset + ((u32)stream_unit->effect_count * 8u) + 15u) & ~15u;
    if (stream_unit->portal_count != 0u) {
        stream_unit->portal_states = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset = (runtime_offset + ((u32)stream_unit->portal_count * 0x80u) + 15u) & ~15u;
    if (stream_unit->light_count != 0u) {
        stream_unit->light_rigs = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset += (u32)stream_unit->light_count * 0xA0u;
    if (stream_unit->sound_count != 0u) {
        stream_unit->sound_voice_ids = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset += (u32)stream_unit->sound_count * 4u;
    if (stream_unit->sub_slot_count != 0u) {
        stream_unit->sub_slot_nodes = (void *)&runtime_bytes[runtime_offset];
    }
    runtime_offset += (u32)stream_unit->sub_slot_count * 8u;
    if (stream_unit->omd_count != 0u) {
        stream_unit->omd_entries = (void *)&runtime_bytes[runtime_offset];
    }

    for (loop_index = 0u; loop_index < (u32)stream_unit->omd_count; loop_index++) {
        stream_unit->omd_entries[loop_index].channel_ids =
            &data_bytes[stream_unit->omd_entries[loop_index].offset_val];
    }
}

/* 0x001B51E0 */
void MapStream_GetChannelAnchorPos(const void *channel_unit, StaVec4f *out_pos) {
    const StaMapStreamUnit *stream_unit = channel_unit;
    MapStream_CopyVec(out_pos, &stream_unit->anchor_pos);
}

static void MapStream_ApplyTransitionCameraOffset(s32 cur_slot_index) {
    StaVec4f anchor_copy;
    StaMapStreamUnit **slot_handle = MapStream_GetRegistrySlotPtr(cur_slot_index);

    if (MapStream_GetRegistryActiveSlot() == ((cur_slot_index > 0) ? 0 : 1)) {
        return;
    }
    if (slot_handle == NULL || *slot_handle == NULL) {
        return;
    }
    MapStream_CopyVec(&anchor_copy, &(*slot_handle)->anchor_pos);
    if (anchor_copy.x != 0.0f || anchor_copy.y != 0.0f || anchor_copy.z != 0.0f) {
        gCameraWorldDirtyFlag = 1;
        anchor_copy.w = 0.0f;
        MapStream_CopyVec(&gWorldCameraOriginVec, &anchor_copy);
    }
}

static void MapStream_ActivateLoadedTransition(
    StaMapStreamUnit *loaded_unit,
    s32 target_slot,
    const StaVec4f *base_offset
) {
    StaVec4f anchor_pos;
    u32 loop_index;

    MapStream_CopyVec(&anchor_pos, &loaded_unit->anchor_pos);
    StageSlot_ClearBankSlots(target_slot);
    for (loop_index = 0u; loop_index < (u32)loaded_unit->stage_light_count; loop_index++) {
        const StaMapStreamStageLightEntry *light_entry = &loaded_unit->stage_lights[loop_index];
        StaVec4f light_pos;

        if (light_entry->disabled_flag != 0u) {
            continue;
        }
        light_pos.x = light_entry->position.x;
        light_pos.y = light_entry->position.y;
        light_pos.z = light_entry->position.z;
        light_pos.w = 1.0f;
        MapStream_AddVec(&light_pos, &light_pos, &anchor_pos);
        StageSlot_AllocLightEntry(
            target_slot,
            &light_pos,
            &light_entry->color_primary,
            &light_entry->color_secondary,
            light_entry->radius,
            light_entry->intensity_scale,
            light_entry->attenuation_bias,
            0.0f
        );
    }

    MapStream_CopyVec(&anchor_pos, &loaded_unit->anchor_pos);
    FogVolume_ClearBank((u32)target_slot);
    for (loop_index = 0u; loop_index < (u32)loaded_unit->fog_count; loop_index++) {
        const StaMapStreamFogEntry *fog_entry = &loaded_unit->fog_entries[loop_index];
        StaVec4f fog_pos;

        fog_pos.x = fog_entry->position.x;
        fog_pos.y = fog_entry->position.y;
        fog_pos.z = fog_entry->position.z;
        fog_pos.w = 1.0f;
        MapStream_AddVec(&fog_pos, &fog_pos, &anchor_pos);
        FogVolume_AllocSlot(
            (u32)target_slot,
            &fog_pos,
            fog_entry->color_red,
            fog_entry->color_green,
            fog_entry->color_blue,
            fog_entry->color_alpha,
            fog_entry->fog_near,
            fog_entry->fog_far,
            fog_entry->radius,
            fog_entry->near_plane,
            fog_entry->density,
            fog_entry->falloff
        );
    }
    (void)base_offset;
}

/* 0x001B51F0 */
void MapStream_TransitionToArea(void *channel_unit, const void *transition_desc, s32 load_now) {
    const StaMapStreamUnit *stream_unit = channel_unit;
    const StaMapStreamTransitionDesc *desc = transition_desc;
    s32 cur_slot_index;
    s32 target_slot;
    StaMapStreamUnit **target_handle;
    StaVec4f world_offset;
    StaVec4f anchor_copy;
    StaMapStreamStatus load_status;
    s32 loader_state;

    if (stream_unit->unit_id == (u32)desc->target_area_id) {
        return;
    }

    cur_slot_index = MapStream_FindUnitSlotIndex(stream_unit);
    target_slot = (cur_slot_index > 0) ? 0 : 1;
    MapStream_ApplyTransitionCameraOffset(cur_slot_index);

    if (gChannelRegistry.primary_slot != NULL) {
        MapStream_CopyVec(&anchor_copy, &((const StaMapStreamUnit *)(const void *)(*gChannelRegistry.primary_slot))->anchor_pos);
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        MapStream_CopyVec(&anchor_copy, &((const StaMapStreamUnit *)(const void *)(*gChannelRegistry.secondary_slot))->anchor_pos);
    }

    MapStream_SetRegistryActiveSlot(target_slot);
    world_offset.x = -1.0f * (f32)desc->offset_x;
    world_offset.y = -1.0f * (f32)desc->offset_y;
    world_offset.z = -1.0f * (f32)desc->offset_z;
    world_offset.w = 0.0f;

    target_handle = MapStream_GetRegistrySlotPtr(target_slot);
    if (target_handle != NULL && *target_handle != NULL) {
        StaMapStreamUnit *existing_unit = *target_handle;
        if (existing_unit->unit_id == (u32)desc->target_area_id) {
            return;
        }
        if (((existing_unit->active_flags >> 3) & 1u) == 0u) {
            MapStream_SetPackedBit(&existing_unit->active_flags, 0x08u, 1u);
            return;
        }
        StageSlot_ClearBankSlots(target_slot);
        FogVolume_ClearBank((u32)target_slot);
        MapStream_ReleaseChannelHandle(target_handle);
        MapStream_SetRegistrySlotPtr(target_slot, NULL);
        return;
    }

    loader_state = MapStream_GetLoadStatus(&load_status);
    if (load_status.active_area_id == -1) {
        MapStream_RequestAreaLoad((s32)desc->target_area_id, &world_offset, 0);
        return;
    }
    if (load_status.active_area_id != (s32)desc->target_area_id) {
        MapStream_ReleaseChannelHandle(load_status.channel_handle);
        MapStream_ResetLoaderState();
        return;
    }
    if (load_now != 0 && (loader_state & 0xFF) != 0 && (loader_state & 0xFF) != 2) {
        MapStream_FlushAndFinalize();
        MapStream_SetRegistrySlotPtr(target_slot, load_status.channel_handle);
        MapStream_ActivateLoadedTransition(
            (StaMapStreamUnit *)(void *)(*(StaMapStreamUnit **)load_status.channel_handle),
            target_slot,
            &world_offset
        );
    }
}

/* 0x001B5640 */
void MapStream_ReleaseChannelHandle(void *channel_handle) {
    StaMapStreamUnit **unit_handle = channel_handle;
    StaMapStreamUnit *stream_unit;
    void *model_res;
    u32 loop_index;

    if (unit_handle == NULL || *unit_handle == NULL) {
        return;
    }
    stream_unit = *unit_handle;
    if ((void **)gSoundAreaPackNodePtr == (void **)unit_handle) {
        gSoundAreaPackNodePtr = NULL;
    }
    model_res = stream_unit->model_res;

    if ((stream_unit->active_flags & 1u) == 0u) {
        if (model_res != NULL) {
            ModelData_ReleaseEffects(model_res);
            if ((stream_unit->model_res->model_hdr->flags_3c & 0x10u) != 0u) {
                TexDict_UnregisterSlot(*stream_unit->model_res->model_hdr->data_handle);
            }
            ModelData_ReleaseHandle(gMapStreamModelArena, model_res);
        } else if (stream_unit->data_block != NULL) {
            BatchSummary_AddChunk(&gSeBankArena->base, (void *)stream_unit->data_block);
        }
        BatchSummary_AddChunk(&gSeBankArena->base, channel_handle);
        return;
    }

    MapStream_ResolveHeaderPointers(stream_unit);
    for (loop_index = 0u; loop_index < (u32)stream_unit->portal_count; loop_index++) {
        StaMapStreamPortalState *portal_state = &stream_unit->portal_states[loop_index];
        if (portal_state->effect_node != NULL) {
            SceneNode_ReleaseIfPooled(portal_state->effect_node);
        }
        ModelInstance_Destroy(gMapStreamModelArena, portal_state->model_link);
        if (portal_state->alt_model_link != NULL) {
            ModelInstance_Destroy(gMapStreamModelArena, portal_state->alt_model_link);
        }
    }
    for (loop_index = 0u; loop_index < (u32)stream_unit->extra_unit_count; loop_index++) {
        ZoneLayout_ReleaseUnitSlots(stream_unit->extra_units[loop_index]);
    }
    for (loop_index = 0u; loop_index < (u32)stream_unit->actor_count; loop_index++) {
        if (stream_unit->actor_slots[loop_index].unit_handle != NULL) {
            ZoneLayout_ReleaseUnitSlots(stream_unit->actor_slots[loop_index].unit_handle);
        }
    }
    WorldSector_ClearChannelItems(unit_handle);
    for (loop_index = 0u; loop_index < (u32)stream_unit->sub_slot_count; loop_index++) {
        if (stream_unit->sub_slot_nodes[loop_index].node != NULL) {
            SceneNode_ReleaseIfPooled(stream_unit->sub_slot_nodes[loop_index].node);
        }
    }
    ShaderFx_ReleaseModelArray(stream_unit->shader_models, 0x20u);
    for (loop_index = 0u; loop_index < (u32)stream_unit->sound_count; loop_index++) {
        Sound3D_StopVoice(stream_unit->sound_voice_ids[loop_index]);
    }

    ModelData_ReleaseEffects(model_res);
    if ((stream_unit->model_res->model_hdr->flags_3c & 0x10u) != 0u) {
        TexDict_UnregisterSlot(*stream_unit->model_res->model_hdr->data_handle);
    }
    ModelInstance_Destroy(gMapStreamModelArena, stream_unit->scene_refs[0].root);
    if (stream_unit->trigger_grid != NULL) {
        BatchSummary_AddChunk(&gSeBankArena->base, (void *)stream_unit->trigger_grid);
    }
    BatchSummary_AddChunk(&gSeBankArena->base, (void *)stream_unit->runtime_block);
    BatchSummary_AddChunk(&gSeBankArena->base, channel_handle);
}

/* 0x001B5940 */
void MapStream_ShutdownAllChannels(void) {
    StaMapStreamStatus load_status;

    MapStream_GetLoadStatus(&load_status);
    if (load_status.channel_handle != NULL) {
        MapStream_ReleaseChannelHandle(load_status.channel_handle);
    }
    MapStream_ResetLoaderState();

    if (gChannelRegistry.primary_slot != NULL) {
        FogVolume_ClearBank(0u);
        StageSlot_ClearBankSlots(0);
        MapStream_ReleaseChannelHandle(gChannelRegistry.primary_slot);
        gChannelRegistry.primary_slot = NULL;
    }
    if (gChannelRegistry.secondary_slot != NULL) {
        FogVolume_ClearBank(1u);
        StageSlot_ClearBankSlots(1);
        MapStream_ReleaseChannelHandle(gChannelRegistry.secondary_slot);
        gChannelRegistry.secondary_slot = NULL;
    }

    SoundSource3D_ReleaseAndClearAll();
    SeBank_Unload();
    gSoundTargetAreaId = 0;
}

/* 0x001B59E0 */
void PortalGate_ExtractEntryTransform(
    const void *portal_entry,
    StaVec4f *out_position,
    StaVec4f *out_rotation,
    StaVec4f *out_scale
) {
    const StaMapStreamPortalEntry *entry_data = portal_entry;
    MapStream_UnpackEntryVectors(entry_data, out_position, out_rotation, out_scale);
}

/* 0x001B5B30 */
void PortalGate_BuildEntryMatrix(StaMat44 *out_matrix, const void *portal_entry) {
    const StaMapStreamPortalEntry *entry_data = portal_entry;
    StaVec4f entry_position;
    StaVec4f entry_rotation;
    StaVec4f entry_scale;

    MapStream_UnpackEntryVectors(entry_data, &entry_position, &entry_rotation, &entry_scale);
    Math_BuildTransformMatrix(out_matrix, &entry_position, &entry_rotation, &entry_scale);
}

/* 0x001B5CA0 */
void MapStream_SpawnChannelSubNodes(void *channel_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    StaVec4f anchor_pos;
    u32 loop_index;

    MapStream_CopyVec(&anchor_pos, &stream_unit->anchor_pos);
    for (loop_index = 0u; loop_index < (u32)stream_unit->sub_slot_count; loop_index++) {
        const StaMapStreamSubSlotEntry *sub_entry = &stream_unit->sub_slots[loop_index];
        StaMapStreamSubSlotNode *sub_node = &stream_unit->sub_slot_nodes[loop_index];
        StaVec4f local_pos;
        StaVec4f local_rot;
        StaVec4f local_scale;
        StaMat44 world_mat;

        if (EffectSfx_IsStandaloneType(sub_entry->effect_id) != 0u) {
            s32 track_handle = Sound_PlayTrackCommand(
                sub_entry->effect_id,
                (s32)(sub_entry->flags & 1u),
                (s32)((sub_entry->flags >> 1) & 1u),
                (s32)((sub_entry->flags >> 2) & 1u)
            );
            void *track_node = NULL;
            memcpy(&track_node, &track_handle, sizeof(track_handle));
            sub_node->node = track_node;
            MapStream_SetPackedBit(&sub_node->flags, 0x01u, 1u);
        } else {
            sub_node->node = EffectSfx_SpawnAttached(
                sub_entry->effect_id,
                *stream_unit->model_res->model_hdr->data_handle,
                stream_unit->shader_models,
                sub_entry->flags & 1u,
                (sub_entry->flags >> 1) & 1u,
                (sub_entry->flags >> 2) & 1u
            );
            MapStream_SetPackedBit(&sub_node->flags, 0x01u, 0u);
        }
        if ((sub_entry->flags & 1u) != 0u) {
            MapStream_SetPackedBit(&sub_node->flags, 0x02u, 1u);
        }
        if (sub_node->node == NULL) {
            continue;
        }

        local_pos.x = sub_entry->position.x;
        local_pos.y = sub_entry->position.y;
        local_pos.z = sub_entry->position.z;
        local_pos.w = 1.0f;
        local_rot.x = kMapStreamFixedScaleUnit * (f32)sub_entry->rot_x;
        local_rot.y = kMapStreamFixedScaleUnit * (f32)sub_entry->rot_y;
        local_rot.z = kMapStreamFixedScaleUnit * (f32)sub_entry->rot_z;
        local_rot.w = 0.0f;
        local_scale.x = kMapStreamFixedScaleUnit * (f32)sub_entry->scale_x;
        local_scale.y = kMapStreamFixedScaleUnit * (f32)sub_entry->scale_y;
        local_scale.z = kMapStreamFixedScaleUnit * (f32)sub_entry->scale_z;
        local_scale.w = 1.0f;

        Math_BuildTransformMatrix(&world_mat, &local_pos, &local_rot, &local_scale);
        MapStream_AddVec(&world_mat.rows[3], &world_mat.rows[3], &anchor_pos);
        SceneNode_ApplyTransform(sub_node->node, &world_mat);
    }
}

/* 0x001B5FB0 */
void MapStream_SpawnEffectsAndItems(void *channel_unit, void *target_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    StaVec4f anchor_pos;
    u32 loop_index;

    MapStream_CopyVec(&anchor_pos, &stream_unit->anchor_pos);
    for (loop_index = 0u; loop_index < (u32)stream_unit->effect_count; loop_index++) {
        const StaMapStreamEffectEntry *effect_entry = &stream_unit->effect_entries[loop_index];
        StaMapStreamEffectNodeSlot *effect_slot = (StaMapStreamEffectNodeSlot *)stream_unit->effect_nodes;
        s16 item_id = effect_entry->item_id;

        if ((effect_entry->flags & 1u) != 0u && SaveWork_GetSkipSpawnApply() == 0u) {
            continue;
        }
        if (AreaFlag_TestSubFlagBit((s32)stream_unit->unit_id, (s32)(s16)loop_index) != 0u) {
            continue;
        }
        if (Inventory_ConsumeItem(item_id, 0) == 0) {
            continue;
        }
        effect_slot[loop_index].pad_04 = (u32)EffectCore_NextSequenceId();
        effect_slot[loop_index].node_ptr = WorldSector_SpawnChannelEffect(
            target_unit,
            effect_entry,
            loop_index & 0xFFFFu,
            &anchor_pos
        );
    }

    for (loop_index = 0u; loop_index < 0x10u; loop_index++) {
        StaVec4f item_pos;
        StaVec4f item_rot;
        s32 slot_item_id = AreaFlag_GetAreaSlotTransform(
            (s32)stream_unit->unit_id,
            (s32)loop_index,
            &item_pos,
            &item_rot
        );
        if (slot_item_id > 0 && Inventory_ConsumeItem(slot_item_id, 0) != 0) {
            WorldSector_SpawnAreaSlotItem(target_unit, slot_item_id, &item_pos, &item_rot, &anchor_pos);
        }
    }
}

/* 0x001B6130 */
void MapStream_ClearChannelMasks(void *channel_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    u32 loop_index;

    stream_unit->spawned_masks[0] = 0u;
    stream_unit->spawned_masks[1] = 0u;
    stream_unit->active_masks[0] = 0u;
    stream_unit->active_masks[1] = 0u;
    stream_unit->ready_masks[0] = 0u;
    stream_unit->ready_masks[1] = 0u;
    stream_unit->active_actor_count = 0u;

    for (loop_index = 0u; loop_index < (u32)stream_unit->actor_count; loop_index++) {
        stream_unit->actor_slots[loop_index].unit_handle = NULL;
    }
}

static void MapStream_ParseStmiContainer(
    StaMapStreamUnit *stream_unit,
    u8 *chunk_bytes,
    u32 sub_offset,
    const StaMapStreamChunkHeader *sub_hdr
) {
    u32 rec_offset = sub_offset + (((u32)sub_hdr->offset_word) >> 8);
    u32 rec_index;

    for (rec_index = 0u; rec_index < (u32)sub_hdr->sub_count; rec_index++) {
        const void *rec_raw = &chunk_bytes[rec_offset];
        const StaMapStreamChunkRecord *rec = rec_raw;
        u32 data_offset = rec_offset + 0x20u + ((rec->header_extra_size + 15u) & ~15u);

        switch (rec->tag) {
            case STA_MAP_TAG_PARP:
                stream_unit->off_parts = data_offset;
                stream_unit->part_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_OBJI:
                stream_unit->off_portals = data_offset;
                stream_unit->portal_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_CHRA:
                stream_unit->off_actors = data_offset;
                stream_unit->actor_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_ITEM:
                stream_unit->off_effects = data_offset;
                stream_unit->effect_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_LTDL:
                stream_unit->off_lights = data_offset;
                stream_unit->light_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_EFFA:
                stream_unit->off_stage_lights = data_offset;
                stream_unit->stage_light_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_FOGA:
                stream_unit->off_fogs = data_offset;
                stream_unit->fog_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_LTPL:
                stream_unit->off_sounds = data_offset;
                stream_unit->sound_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_SE_A:
                stream_unit->off_sub_slots = data_offset;
                stream_unit->sub_slot_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_SFXB:
                stream_unit->off_se_entries = data_offset;
                stream_unit->se_entry_count = (u16)rec->item_count;
                break;
            case STA_MAP_TAG_GRPA:
                stream_unit->off_vis_masks = data_offset;
                break;
            case STA_MAP_TAG_SCRA:
                stream_unit->off_scripts = (rec->aux_flag != 0u) ? data_offset : 0u;
                break;
            case STA_MAP_TAG_SYSA: {
                void *meta_raw = &chunk_bytes[data_offset];
                StaMapStreamHeaderMeta *meta_hdr = meta_raw;
                stream_unit->off_meta = data_offset;
                if (meta_hdr->fov_scale == 0u) {
                    meta_hdr->fov_scale = 0xBB8u;
                }
                break;
            }
            case STA_MAP_TAG_ROUT:
                stream_unit->off_routes = (rec->aux_flag != 0u) ? data_offset : 0u;
                break;
            default:
                break;
        }
        rec_offset += rec->next_offset;
    }
}

static void MapStream_ParseStemAndStoiContainer(
    StaMapStreamUnit *stream_unit,
    const u8 *chunk_bytes,
    u32 sub_offset,
    const StaMapStreamChunkHeader *sub_hdr,
    u32 match_tag
) {
    u32 rec_offset = sub_offset + (((u32)sub_hdr->offset_word) >> 8);
    u32 rec_index;

    for (rec_index = 0u; rec_index < (u32)sub_hdr->sub_count; rec_index++) {
        const void *rec_raw = &chunk_bytes[rec_offset];
        const StaMapStreamChunkRecord *rec = rec_raw;
        u32 data_offset = rec_offset + 0x20u + ((rec->header_extra_size + 15u) & ~15u);

        if (rec->tag == match_tag) {
            if (match_tag == STA_MAP_TAG_MSGA) {
                stream_unit->off_msgs = data_offset;
            } else if (match_tag == STA_MAP_TAG_OMDA) {
                stream_unit->off_portal_runtimes = data_offset;
                stream_unit->omd_count = (u16)rec->item_count;
            }
        }
        rec_offset += rec->next_offset;
    }
}

/* 0x001B6190 */
void *MapStream_ParseChunkTable(void *channel_unit, void *chunk_root) {
    StaMapStreamUnit *stream_unit = channel_unit;
    u8 *chunk_bytes = chunk_root;
    const StaMapStreamChunkHeader *root_hdr = chunk_root;
    void *stoi_chunk = NULL;
    u32 cur_offset;
    u32 sub_index;
    u32 tag_stmi;
    u32 tag_stem;
    u32 tag_stoi;

    if (root_hdr->magic != STA_MAP_TAG_STAM || root_hdr->sub_count == 0u) {
        return NULL;
    }

    tag_stmi = MapStream_MakeTagFromChars('S', 'T', 'M', 'I');
    tag_stem = MapStream_MakeTagFromChars('S', 'T', 'E', 'M');
    tag_stoi = MapStream_MakeTagFromChars('S', 'T', 'O', 'I');
    cur_offset = ((u32)root_hdr->offset_word) >> 8;

    for (sub_index = 0u; sub_index < (u32)root_hdr->sub_count; sub_index++) {
        void *sub_raw = &chunk_bytes[cur_offset];
        const StaMapStreamChunkHeader *sub_hdr = sub_raw;

        if (sub_hdr->magic == tag_stmi) {
            MapStream_ParseStmiContainer(stream_unit, chunk_bytes, cur_offset, sub_hdr);
        }
        if (sub_hdr->magic == tag_stem) {
            MapStream_ParseStemAndStoiContainer(stream_unit, chunk_bytes, cur_offset, sub_hdr, STA_MAP_TAG_MSGA);
        }
        if (sub_hdr->magic == tag_stoi) {
            stoi_chunk = sub_raw;
            MapStream_ParseStemAndStoiContainer(stream_unit, chunk_bytes, cur_offset, sub_hdr, STA_MAP_TAG_OMDA);
        }
        cur_offset += sub_hdr->next_offset;
    }
    return stoi_chunk;
}

static void MapStream_InitPartPoses(StaMapStreamUnit *stream_unit) {
    void *root_raw = stream_unit->scene_refs[0].root;
    void *poses_raw = AnimBank_BindActiveChannel(root_raw);
    StaMapAnimPoseEntry *pose_entries = poses_raw;
    u32 flags_bits = (u32)(stream_unit->model_res->model_hdr->flags_3c & 7u);
    u32 zero_word = 0u;
    u32 loop_index;

    MapStream_CopyMat(&pose_entries[0].world_mat, &kIdentityMat44);
    MapStream_CopyMat(&pose_entries[0].local_mat, &kIdentityMat44);
    pose_entries[1].bone_index_b0 = 0xFFu;
    memcpy(&pose_entries[0].local_mat.rows[0].x, &flags_bits, sizeof(flags_bits));
    memcpy(&pose_entries[0].local_mat.rows[0].y, &zero_word, sizeof(zero_word));
    for (loop_index = 0u; loop_index < (u32)stream_unit->part_count; loop_index++) {
        const StaMapStreamGeomPartSlot *part_slot = &stream_unit->part_slots[loop_index];
        StaVec4f part_pos;
        StaVec4f part_rot;
        StaVec4f part_scale;
        StaVec4f alt_pos;
        StaVec4f alt_rot;
        StaVec4f alt_scale;

        part_pos.x = part_slot->position.x;
        part_pos.y = part_slot->position.y;
        part_pos.z = part_slot->position.z;
        part_pos.w = 1.0f;
        part_rot.x = kMapStreamFixedScaleUnit * (f32)part_slot->rot_x;
        part_rot.y = kMapStreamFixedScaleUnit * (f32)part_slot->rot_y;
        part_rot.z = kMapStreamFixedScaleUnit * (f32)part_slot->rot_z;
        part_rot.w = 0.0f;
        part_scale.x = kMapStreamFixedScaleUnit * (f32)part_slot->scale_x;
        part_scale.y = kMapStreamFixedScaleUnit * (f32)part_slot->scale_y;
        part_scale.z = kMapStreamFixedScaleUnit * (f32)part_slot->scale_z;
        part_scale.w = 1.0f;
        Math_BuildTransformMatrix(&pose_entries[loop_index + 2u].local_mat, &part_pos, &part_rot, &part_scale);

        alt_pos = part_pos;
        alt_rot = part_rot;
        alt_scale = part_scale;
        Math_BuildTransformMatrix(&pose_entries[loop_index + 1u].world_mat, &alt_pos, &alt_rot, &alt_scale);

        pose_entries[loop_index + 2u].bone_index_b0 = (part_slot->part_index == -1) ? 0xFFu : (u8)part_slot->part_index;
        pose_entries[loop_index + 2u].part_index_b2 = (part_slot->bone_index == -1) ? 0xFFu : (u8)part_slot->bone_index;
        pose_entries[loop_index + 2u].padding_b1 = 0u;
    }
    AnimPlayer_ApplyRootTransform(stream_unit->scene_refs[0].root->inst, &kIdentityMat44);
}

static void MapStream_InitSoundsAndTriggers(StaMapStreamUnit *stream_unit) {
    StaVec4f anchor_pos;
    u32 loop_index;

    MapStream_CopyVec(&anchor_pos, &stream_unit->anchor_pos);
    for (loop_index = 0u; loop_index < (u32)stream_unit->sound_count; loop_index++) {
        const StaMapStreamSoundEntry *sound_entry = &stream_unit->sound_entries[loop_index];
        StaVec4f sound_pos;

        sound_pos.x = sound_entry->position.x;
        sound_pos.y = sound_entry->position.y;
        sound_pos.z = sound_entry->position.z;
        sound_pos.w = 1.0f;
        MapStream_AddVec(&sound_pos, &sound_pos, &anchor_pos);
        stream_unit->sound_voice_ids[loop_index] = Sound3D_AllocVoice(
            (s32)sound_entry->flags,
            &sound_pos,
            &sound_entry->velocity,
            sound_entry->volume,
            sound_entry->pitch
        );
    }

    if (stream_unit->off_scripts != 0u) {
        u32 program_addr = 0u;
        void *flag_grid_raw;
        stream_unit->trigger_grid = BatchSummary_AllocChunk(&gSeBankArena->base, 0x963Cu);
        memcpy(&program_addr, &stream_unit->data_block, sizeof(program_addr));
        TriggerScript_InitGrid(stream_unit->trigger_grid, program_addr, stream_unit->off_scripts, 0x3Fu);
        flag_grid_raw = *stream_unit->trigger_grid;
        FlagGrid_AllocSlot(flag_grid_raw, 0x7FFFu, NULL);
    }
}

/* 0x001B6800 */
void MapStream_InitLoadedChannel(void *channel_unit, void *target_unit) {
    StaMapStreamUnit *stream_unit = channel_unit;
    void *stoi_chunk = MapStream_ParseChunkTable(stream_unit, *stream_unit->model_res->model_hdr->data_handle);
    u32 runtime_bytes;
    u32 saved_anim_slot;
    u32 pass_index;
    u32 loop_index;
    u32 load_meshes;

    ShaderFx_LoadModelsFromBank(*stream_unit->model_res->model_hdr->data_handle, stream_unit->shader_models, 0x20u);
    runtime_bytes = ((((u32)stream_unit->part_count + (u32)stream_unit->actor_count + (u32)stream_unit->effect_count) * 8u + 15u) & ~15u);
    runtime_bytes = ((runtime_bytes + (u32)stream_unit->portal_count * 0x80u + 15u) & ~15u);
    runtime_bytes += (u32)stream_unit->light_count * 0xA0u + (u32)stream_unit->sound_count * 4u;
    runtime_bytes += (u32)stream_unit->sub_slot_count * 8u + (u32)stream_unit->omd_count * 0x10u;

    stream_unit->runtime_block = BatchSummary_AllocChunk(&gSeBankArena->base, runtime_bytes);
    memset(*stream_unit->runtime_block, 0, runtime_bytes);
    MapStream_ResolveHeaderPointers(stream_unit);

    saved_anim_slot = gAnimActiveSlotIndex;
    stream_unit->scene_refs[0].root = ModelInstance_Create(
        gMapStreamModelArena,
        stream_unit->model_res,
        -1,
        stream_unit->part_count
    );
    MapStream_CopyVec(&stream_unit->scene_refs[0].root->inst->root_offset, &stream_unit->anchor_pos);
    stream_unit->scene_refs[0].root->inst->flags_24 &= (u8)~0x04u;

    for (pass_index = 0u; pass_index < 2u; pass_index++) {
        gAnimActiveSlotIndex = pass_index;
        MapStream_InitPartPoses(stream_unit);
    }
    for (loop_index = 0u; loop_index < (u32)stream_unit->part_count; loop_index++) {
        MapStream_SetPackedBit(&stream_unit->scene_refs[loop_index].draw_flags, 0x01u, 1u);
        MapStream_SetPackedBit(&stream_unit->scene_refs[loop_index].draw_flags, 0x02u, 0u);
    }

    MapStream_ClearChannelMasks(stream_unit);
    load_meshes = (stoi_chunk != NULL) ? 1u : 0u;
    PortalGate_InitUnitPortals(gMapStreamModelArena, stream_unit, load_meshes);
    MapStream_SpawnEffectsAndItems(stream_unit, target_unit);
    MapStream_SpawnChannelSubNodes(stream_unit);
    MapStream_InitSoundsAndTriggers(stream_unit);
    ChannelRegistry_RebuildUnitLightRigs((StaChannelUnit *)(void *)stream_unit);

    gAnimActiveSlotIndex = saved_anim_slot;
    MapStream_SetPackedBit(&stream_unit->active_flags, 0x01u, 1u);
    stream_unit->active_slot = 0;
    stream_unit->override_slot = -2;
}

/* 0x001B6FB0 */
void MapStream_FinishChannelInit(void *channel_handle) {
    void **unit_ptr = channel_handle;
    MapStream_InitLoadedChannel(*unit_ptr, channel_handle);
}

/* 0x001B6FC0 */
void MapStream_BindLoadedChannel(void *channel_handle) {
    StaMapStreamUnit **unit_ptr = channel_handle;
    StaMapStreamUnit *stream_unit = *unit_ptr;
    void *model_raw = ModelData_CreateMesh(gMapStreamModelArena, stream_unit->data_block);
    StaMapStreamModelHolder *model_holder = model_raw;

    stream_unit->model_res = model_holder;
    MapStream_CopyVec(&stream_unit->anchor_pos, &gWorldZeroVec4);
    if ((model_holder->model_hdr->flags_3c & 0x10u) != 0u &&
        model_holder->model_hdr->data_handle != NULL) {
        TexDict_RegisterSlot(model_holder->model_hdr->data_handle);
    }
    ModelData_AcquireEffects(model_raw);
}

/* 0x001B7050 */
void MapStream_FormatAreaPath(s32 area_id, char *out_path, u32 *out_size) {
    char path_buffer[256];

    sprintf(path_buffer, "map/m%4.04dm.stm", area_id);
    if (out_path != NULL) {
        strcpy(out_path, path_buffer);
    }
    if (out_size != NULL) {
        u32 path_hash = StreamPath_HashName(path_buffer);
        StaAudioVoice *file_voice = AudioVoice_AllocateFromBank(path_hash);
        void *size_result = TransformLink_ResolveTarget((const StaTransformLink *)(const void *)file_voice);
        u32 size_bytes = 0u;
        memcpy(&size_bytes, &size_result, sizeof(size_bytes));
        *out_size = size_bytes;
        StreamFile_CloseHandle(file_voice);
    }
}

/* 0x001B70E0 */
void *MapStream_AllocAreaChannel(s32 area_id) {
    char path_buffer[256];
    u32 path_hash;
    StaAudioVoice *file_voice;
    void *size_result;
    u32 data_bytes = 0u;
    StaMapStreamUnit **unit_handle;
    StaMapStreamUnit *stream_unit;

    sprintf(path_buffer, "map/m%4.04dm.stm", area_id);
    path_hash = StreamPath_HashName(path_buffer);
    file_voice = AudioVoice_AllocateFromBank(path_hash);
    size_result = TransformLink_ResolveTarget((const StaTransformLink *)(const void *)file_voice);
    memcpy(&data_bytes, &size_result, sizeof(data_bytes));
    StreamFile_CloseHandle(file_voice);

    gMapStreamLastAreaId = area_id;
    unit_handle = BatchSummary_AllocChunk(&gSeBankArena->base, 0x1E0u);
    stream_unit = *unit_handle;
    memset(stream_unit, 0, 0x1E0u);
    stream_unit->data_block = BatchSummary_AllocChunk(&gSeBankArena->base, data_bytes);
    stream_unit->unit_id = (u32)area_id;
    return unit_handle;
}

/* 0x001B7190 */
void MapStream_InitChannelFogVolumes(const void *channel_unit, s32 bank_index) {
    const StaMapStreamUnit *stream_unit = channel_unit;
    StaVec4f anchor_pos;
    u32 loop_index;

    MapStream_CopyVec(&anchor_pos, &stream_unit->anchor_pos);
    FogVolume_ClearBank((u32)bank_index);
    for (loop_index = 0u; loop_index < (u32)stream_unit->fog_count; loop_index++) {
        const StaMapStreamFogEntry *fog_entry = &stream_unit->fog_entries[loop_index];
        StaVec4f fog_pos;

        fog_pos.x = fog_entry->position.x;
        fog_pos.y = fog_entry->position.y;
        fog_pos.z = fog_entry->position.z;
        fog_pos.w = 1.0f;
        MapStream_AddVec(&fog_pos, &fog_pos, &anchor_pos);
        FogVolume_AllocSlot(
            (u32)bank_index,
            &fog_pos,
            fog_entry->color_red,
            fog_entry->color_green,
            fog_entry->color_blue,
            fog_entry->color_alpha,
            fog_entry->fog_near,
            fog_entry->fog_far,
            fog_entry->radius,
            fog_entry->near_plane,
            fog_entry->density,
            fog_entry->falloff
        );
    }
}

/* 0x001B7290 */
void MapStream_SyncDefaultStageFog(void) {
    void *preset_raw = StageSlot_GetPresetByIndex(-1);
    const StaMapStreamStagePreset *stage_preset = preset_raw;

    MapStream_CopyVec(&gStageDefaultSlot.pos_vec, &stage_preset->pos_vec);
    MapStream_ScaleVec(&gStageDefaultSlot.color_vec, &stage_preset->color_vec, kMapStreamColorScale);
    gStageDefaultSlot.scale_val = stage_preset->scale_val;
}

/* 0x001B72F0 */
StaStageSlot *StageBank_GetDefaultSlot(void) {
    void *slot_raw = &gStageDefaultSlot;
    return slot_raw;
}

/* 0x001B7380 */
void MapStream_InitChannelStageLights(const void *channel_unit, s32 bank_index) {
    const StaMapStreamUnit *stream_unit = channel_unit;
    StaVec4f anchor_pos;
    u32 loop_index;

    MapStream_CopyVec(&anchor_pos, &stream_unit->anchor_pos);
    StageSlot_ClearBankSlots(bank_index);
    for (loop_index = 0u; loop_index < (u32)stream_unit->stage_light_count; loop_index++) {
        const StaMapStreamStageLightEntry *light_entry = &stream_unit->stage_lights[loop_index];
        StaVec4f light_pos;

        if (light_entry->disabled_flag != 0u) {
            continue;
        }
        light_pos.x = light_entry->position.x;
        light_pos.y = light_entry->position.y;
        light_pos.z = light_entry->position.z;
        light_pos.w = 1.0f;
        MapStream_AddVec(&light_pos, &light_pos, &anchor_pos);
        StageSlot_AllocLightEntry(
            bank_index,
            &light_pos,
            &light_entry->color_primary,
            &light_entry->color_secondary,
            light_entry->radius,
            light_entry->intensity_scale,
            light_entry->attenuation_bias,
            0.0f
        );
    }
}

/* 0x001B7470 */
void MapStream_SetArenas(StaStreamArenaSummary *batch_arena, void *model_arena) {
    gSeBankArena = batch_arena;
    gMapStreamModelArena = model_arena;
}

/* 0x001B7480 */
f32 ChannelRegistry_GetPortalAnimTime(u32 unit_id, u32 portal_index, u32 sub_mode) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    const StaMapStreamPortalEntry *portal_entry;
    const StaMapStreamPortalState *portal_state;
    const StaMapStreamModelChainLink *model_link;
    const StaMapStreamModelHeader *model_hdr;
    const StaMapStreamOmdEntry *omd_entry;
    u32 track_index;
    u32 channel_byte;

    if (stream_unit == NULL) {
        return 0.0f;
    }

    portal_entry = &stream_unit->portals[portal_index];
    portal_state = &stream_unit->portal_states[portal_index];
    track_index = portal_entry->runtime_idx;
    model_link = portal_state->model_link;

    if ((portal_state->packed_flags_50 & 3u) != 0u) {
        const StaMapStreamPortalRuntime *portal_rt = &stream_unit->portal_runtimes[track_index];
        if (((portal_rt->active_flags >> 3) & 1u) != 0u) {
            u16 alt_track_id = 0u;
            memcpy(&alt_track_id, &stream_unit->portal_runtimes[portal_rt->alt_track_idx], sizeof(alt_track_id));
            track_index = alt_track_id;
            model_link = portal_state->alt_model_link;
        }
    }

    if (model_link == NULL || model_link->node == NULL ||
        model_link->node->holder == NULL || model_link->node->holder->model_hdr == NULL) {
        return 0.0f;
    }
    model_hdr = model_link->node->holder->model_hdr;
    if (model_hdr->pose_count <= 0u) {
        return 0.0f;
    }

    omd_entry = &stream_unit->omd_entries[track_index];
    if (sub_mode >= omd_entry->slot_count) {
        return 0.0f;
    }
    channel_byte = omd_entry->channel_ids[sub_mode];
    if (channel_byte == 0xFFu) {
        return 0.0f;
    }
    return AnimPlayer_GetChannelScale(model_hdr, channel_byte) * kMapStreamAnimFps;
}

/* 0x001B7610 */
f32 ChannelRegistry_GetSlotAnimTime(u32 unit_id, s32 code_mod, u32 sub_mode) {
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    if (portal_index < 0) {
        return 0.0f;
    }
    return ChannelRegistry_GetPortalAnimTime(unit_id, (u32)portal_index, sub_mode);
}

/* 0x001B76C0 */
StaEventTrackMeta *StageBank_FindTrackMeta(u32 channel_id, s32 slot_mod) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(channel_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    const StaMapStreamPortalEntry *portal_entry;
    void *track_meta_raw;

    portal_entry = (const StaMapStreamPortalEntry *)(const void *)StageBank_FindTrackSlot(channel_id, slot_mod);
    if (stream_unit == NULL || portal_entry == NULL) {
        return NULL;
    }
    track_meta_raw = &stream_unit->portal_runtimes[portal_entry->runtime_idx];
    return track_meta_raw;
}

/* 0x001B77A0 */
StaStageTrackSlot *StageBank_FindTrackSlot(u32 channel_id, s32 slot_mod) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(channel_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(channel_id, slot_mod);
    void *track_slot_raw;

    if (stream_unit == NULL || portal_index < 0) {
        return NULL;
    }
    track_slot_raw = &stream_unit->portals[portal_index];
    return track_slot_raw;
}

/* 0x001B7840 */
s32 ChannelRegistry_FindMotionSlotIndex(u32 unit_id, s32 code_mod) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    u32 loop_index;

    if (stream_unit == NULL) {
        return -1;
    }
    for (loop_index = 0u; loop_index < (u32)stream_unit->portal_count; loop_index++) {
        if ((s32)(stream_unit->portals[loop_index].trigger_code % 100u) == code_mod) {
            return (s32)loop_index;
        }
    }
    return -1;
}

/* 0x001B78D0 */
void ChannelRegistry_GetSubSlotBoneMatrix(
    u32 unit_id,
    s32 code_mod,
    u32 bone_index,
    StaMat44 *out_matrix
) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    const StaMapStreamModelChainLink *model_link;
    const StaMapStreamModelHeader *model_hdr;
    const void *hdr_raw;
    void *poses_raw;
    const StaMapAnimPoseEntry *pose_entries;

    if (stream_unit == NULL || portal_index < 0 || (u32)portal_index >= (u32)stream_unit->portal_count) {
        return;
    }
    model_link = stream_unit->portal_states[portal_index].model_link;
    if (model_link == NULL || model_link->node == NULL ||
        model_link->node->holder == NULL || model_link->node->holder->model_hdr == NULL) {
        return;
    }
    model_hdr = model_link->node->holder->model_hdr;
    hdr_raw = model_hdr;
    poses_raw = AnimBank_BindActiveChannel(hdr_raw);
    pose_entries = poses_raw;
    if (bone_index < (u32)model_hdr->bone_count) {
        MapStream_CopyMat(out_matrix, &pose_entries[bone_index + 1u].world_mat);
    }
}

/* 0x001B7A30 */
void ChannelRegistry_SetMotionMatrix(u32 unit_id, s32 code_mod, const StaMat44 *matrix) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaMapStreamPortalState *portal_state;

    if (stream_unit == NULL || portal_index < 0 || (u32)portal_index >= (u32)stream_unit->portal_count) {
        return;
    }
    portal_state = &stream_unit->portal_states[portal_index];
    MapStream_CopyMat(&portal_state->world_transform, matrix);
    portal_state->packed_flags_50 = (portal_state->packed_flags_50 & ~(1u << 10)) | (1u << 10);
}

/* 0x001B7B30 */
void ChannelRegistry_GetMotionMatrix(u32 unit_id, s32 code_mod, StaMat44 *out_matrix) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);

    if (stream_unit == NULL || portal_index < 0 || (u32)portal_index >= (u32)stream_unit->portal_count) {
        return;
    }
    MapStream_CopyMat(out_matrix, &stream_unit->portal_states[portal_index].world_transform);
}

/* 0x001B7C10 */
void ChannelRegistry_ResetSlotAction(u32 unit_id, s32 code_mod) {
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    PortalGate_ResetBrokenGate(unit_id, (u32)portal_index);
}

/* 0x001B7CC0 */
void PortalGate_BreakGateNoDrop(u32 channel_id, u32 portal_index) {
    PortalGate_BreakGate(channel_id, portal_index, 0u);
}

/* 0x001B7CD0 */
void ChannelRegistry_StopSlotAction(u32 unit_id, s32 code_mod) {
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    PortalGate_BreakGate(unit_id, (u32)portal_index, 0u);
}

/* 0x001B7D80 */
u16 ChannelRegistry_GetTrackControlByte(u32 unit_id, s32 code_mod) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);

    if (stream_unit == NULL || portal_index < 0 || portal_index >= (s32)stream_unit->portal_count) {
        return 0u;
    }
    return (u16)((stream_unit->portal_states[portal_index].packed_flags_50 >> 11) & 0xFFu);
}

/* 0x001B7E80 */
void ChannelRegistry_SetTrackControlByte(u32 unit_id, s32 code_mod, u8 value) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    s32 portal_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaMapStreamPortalState *portal_state;

    if (stream_unit == NULL || portal_index < 0 || portal_index >= (s32)stream_unit->portal_count) {
        return;
    }
    portal_state = &stream_unit->portal_states[portal_index];
    portal_state->packed_flags_50 =
        (portal_state->packed_flags_50 & ~(0xFFu << 11)) | (((u32)value & 0xFFu) << 11);
}

/* 0x001B7F90 */
void PortalGate_StepTriggerProximity(
    const void *portal_entry,
    const void *portal_state,
    u32 unit_id,
    u32 portal_index
) {
    void *unit_raw = ChannelRegistry_FindActiveUnit(unit_id);
    const StaMapStreamUnit *stream_unit = unit_raw;
    const StaMapStreamPortalEntry *entry_data = portal_entry;
    const StaMapStreamPortalState *state_data = portal_state;
    const StaMapStreamPortalRuntime *portal_rt;
    const void *model_link_raw;
    void *poses_raw;
    const StaMapAnimPoseEntry *pose_entries;
    StaVec4f delta_vec;
    StaEventCondParams cond_params;

    if (stream_unit == NULL || (entry_data->trigger_code % 100u) == 0u) {
        return;
    }
    portal_rt = &stream_unit->portal_runtimes[entry_data->runtime_idx];
    model_link_raw = state_data->model_link;
    poses_raw = AnimBank_BindActiveChannel(model_link_raw);
    pose_entries = poses_raw;

    PlayerFocus_UpdateTargetVec(&delta_vec);
    MapStream_SubVec(&delta_vec, &delta_vec, &pose_entries[1].world_mat.rows[3]);
    if (((portal_rt->sub_flags >> 3) & 1u) == 0u) {
        delta_vec.y = 0.0f;
    }

    memset(&cond_params, 0, sizeof(cond_params));
    cond_params.kind = 0u;
    cond_params.param_a = (s32)(entry_data->trigger_code % 100u);
    cond_params.param_b = (s32)unit_id;
    cond_params.param_c = (s32)portal_index;
    cond_params.max_distance = sqrtf(MapStream_DotVec(&delta_vec, &delta_vec));
    EventTrigger_EvaluateCondition(&cond_params);
}
