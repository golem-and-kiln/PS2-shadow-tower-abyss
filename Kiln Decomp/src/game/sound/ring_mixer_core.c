/* Script command handlers for sound, ring mixer, stage slot, and session state queries. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "sound/ring_mixer_core.h"

#include <math.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static inline u32 SoundCmd_GetU32(const StaSoundCommand *cmd, u32 index) {
    return cmd->args[index].raw_value;
}

static inline s32 SoundCmd_GetS32(const StaSoundCommand *cmd, u32 index) {
    return (s32)cmd->args[index].raw_value;
}

static inline u16 SoundCmd_GetU16(const StaSoundCommand *cmd, u32 index) {
    return (u16)cmd->args[index].raw_value;
}

static inline s16 SoundCmd_GetS16(const StaSoundCommand *cmd, u32 index) {
    return (s16)cmd->args[index].raw_value;
}

static inline u8 SoundCmd_GetU8(const StaSoundCommand *cmd, u32 index) {
    return (u8)cmd->args[index].raw_value;
}

static inline f32 SoundCmd_GetF32(const StaSoundCommand *cmd, u32 index) {
    f32 scalar = 0.0f;

    memcpy(&scalar, &cmd->args[index].raw_value, sizeof(scalar));
    return scalar;
}

static inline const StaSoundPlayerMotionLayout *RingMixer_GetPlayerMotionLayout(void) {
    if (gPlayerSession == NULL || gPlayerSession->sheet == NULL) {
        return NULL;
    }
    return (const StaSoundPlayerMotionLayout *)&gPlayerSession->sheet->motion_block;
}

void RingMixer_SetStageSlotParams(StaSoundCommand *cmd) {
    f32 range_value = SoundCmd_GetF32(cmd, 5u);
    f32 param_a = SoundCmd_GetF32(cmd, 9u);
    f32 param_b = SoundCmd_GetF32(cmd, 10u);
    f32 param_c = SoundCmd_GetF32(cmd, 11u);
    f32 param_d = SoundCmd_GetF32(cmd, 12u);
    f32 param_e = SoundCmd_GetF32(cmd, 13u);
    f32 param_f = SoundCmd_GetF32(cmd, 14u);
    f32 param_g = SoundCmd_GetF32(cmd, 15u);
    f32 color_r = SoundCmd_GetF32(cmd, 6u) / 255.0f;
    f32 color_g = SoundCmd_GetF32(cmd, 7u) / 255.0f;
    f32 color_b = SoundCmd_GetF32(cmd, 8u) / 255.0f;
    StaChannelUnit *unit = ChannelRegistry_FindActiveUnit(SoundCmd_GetU32(cmd, 0u));
    StaStageSlot *stage_slot = StageBank_FindActiveSlot((const StaStageBank *)unit, SoundCmd_GetS32(cmd, 1u));
    StaSoundStageSlotParams *slot_params = (StaSoundStageSlotParams *)stage_slot;

    if (slot_params != NULL) {
        slot_params->range_value = range_value;
        slot_params->color_r = color_r;
        slot_params->color_g = color_g;
        slot_params->color_b = color_b;
        slot_params->param_a = param_a;
        slot_params->param_b = param_b;
        slot_params->param_c = param_c;
        slot_params->param_d = param_d;
        slot_params->param_e = param_e;
        slot_params->param_f = param_f;
        slot_params->param_g = param_g;
    }
}

void RingMixer_GetFrameCounter(StaSoundCommand *cmd) {
    u32 *out_counter = (u32 *)ActorScript_ResolveOperandPtr(cmd, 0u);

    if (out_counter != NULL) {
        *out_counter = gFrameCounter;
    }
}

void RingMixer_UpdateControlLock(StaSoundCommand *cmd) {
    u32 raw_mode = SoundCmd_GetU8(cmd, 0u);
    s32 channel_type = SoundCmd_GetS32(cmd, 1u);
    s32 *out_ok = (s32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    s32 fallback_ok = 0;
    s32 op_mode;

    if (out_ok == NULL) {
        out_ok = &fallback_ok;
    } else {
        *out_ok = 1;
    }

    op_mode = (s32)(raw_mode & 0xFFu);
    if (op_mode < 0 || op_mode >= 2) {
        *out_ok = 0;
        return;
    }

    switch (channel_type) {
        case 0:
            if (op_mode == 1) {
                if (gControlLockCount < 0xFF) {
                    gControlLockCount += 1;
                    *out_ok = 1;
                } else {
                    *out_ok = 0;
                }
            } else if (op_mode == 0) {
                if (gControlLockCount > 0) {
                    gControlLockCount -= 1;
                    *out_ok = 1;
                } else {
                    *out_ok = 0;
                }
            }
            break;
        case 1:
            if (op_mode == 1) {
                if (gControlLockCount == 0) {
                    gControlLockCount += 1;
                    *out_ok = 1;
                } else {
                    *out_ok = 0;
                }
            } else if (op_mode == 0) {
                if (gControlLockCount > 0) {
                    gControlLockCount -= 1;
                    *out_ok = 1;
                } else {
                    *out_ok = 0;
                }
            }
            break;
        case 2:
            if (op_mode == 1) {
                if (gControlLockCount < 0xFF) {
                    gControlLockCount += 1;
                    *out_ok = 1;
                } else {
                    *out_ok = 0;
                }
            }
            break;
        default:
            *out_ok = 0;
            break;
    }

    if (gControlLockCount == 0) {
        InputLock_SetState(0);
    } else if (gControlLockCount > 0) {
        InputLock_SetState(1);
    }
}

void RingMixer_SetUnitColor(StaSoundCommand *cmd) {
    ChannelRegistry_SetUnitColor(
        SoundCmd_GetU32(cmd, 0u),
        SoundCmd_GetF32(cmd, 1u),
        SoundCmd_GetF32(cmd, 2u),
        SoundCmd_GetF32(cmd, 3u),
        SoundCmd_GetF32(cmd, 4u)
    );
}

void RingMixer_GetUnitColor(StaSoundCommand *cmd) {
    u32 unit_id = SoundCmd_GetU32(cmd, 0u);
    f32 *out_red = (f32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    f32 *out_green = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    f32 *out_blue = (f32 *)ActorScript_ResolveOperandPtr(cmd, 3u);
    f32 *out_alpha = (f32 *)ActorScript_ResolveOperandPtr(cmd, 4u);

    ChannelRegistry_GetUnitColor(unit_id, out_red, out_green, out_blue, out_alpha);
}

void RingMixer_GetEquipUnitRotationDeg(StaSoundCommand *cmd) {
    f32 *out_x = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    f32 *out_y = (f32 *)ActorScript_ResolveOperandPtr(cmd, 3u);
    f32 *out_z = (f32 *)ActorScript_ResolveOperandPtr(cmd, 4u);
    StaUnitController *unit = UnitRegistry_FindByEquipIds(SoundCmd_GetU8(cmd, 0u), SoundCmd_GetU8(cmd, 1u));
    StaVec4f rot_vec;

    if (unit == NULL) {
        if (out_x != NULL) {
            *out_x = 0.0f;
        }
        if (out_y != NULL) {
            *out_y = 0.0f;
        }
        if (out_z != NULL) {
            *out_z = 0.0f;
        }
        return;
    }

    UnitController_CopyExtraVec20(unit, &rot_vec);
    if (out_x != NULL) {
        *out_x = (180.0f * rot_vec.x) / PI;
    }
    if (out_y != NULL) {
        *out_y = (180.0f * rot_vec.y) / PI;
    }
    if (out_z != NULL) {
        *out_z = (180.0f * rot_vec.z) / PI;
    }
}

void RingMixer_GetEquipUnitPosition(StaSoundCommand *cmd) {
    f32 *out_x = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    f32 *out_y = (f32 *)ActorScript_ResolveOperandPtr(cmd, 3u);
    f32 *out_z = (f32 *)ActorScript_ResolveOperandPtr(cmd, 4u);
    StaUnitController *unit = UnitRegistry_FindByEquipIds(SoundCmd_GetU8(cmd, 0u), SoundCmd_GetU8(cmd, 1u));
    StaVec4f pos_vec;

    if (unit == NULL) {
        if (out_x != NULL) {
            *out_x = 0.0f;
        }
        if (out_y != NULL) {
            *out_y = 0.0f;
        }
        if (out_z != NULL) {
            *out_z = 0.0f;
        }
        return;
    }

    UnitController_CopyExtraPosition(unit, &pos_vec);
    if (out_x != NULL) {
        *out_x = pos_vec.x;
    }
    if (out_y != NULL) {
        *out_y = pos_vec.y;
    }
    if (out_z != NULL) {
        *out_z = pos_vec.z;
    }
}

void RingMixer_SetUnitSlotFlag(StaSoundCommand *cmd) {
    ChannelRegistry_SetSlotFlag(
        SoundCmd_GetU32(cmd, 0u),
        SoundCmd_GetU32(cmd, 1u),
        SoundCmd_GetU16(cmd, 2u)
    );
}

void RingMixer_BlendStagePresets(StaSoundCommand *cmd) {
    f32 blend = SoundCmd_GetF32(cmd, 4u);
    f32 inv_blend = 1.0f - blend;
    u32 unit_id = SoundCmd_GetU32(cmd, 0u);
    s32 dst_preset = SoundCmd_GetS32(cmd, 1u);
    s32 src_a_preset = SoundCmd_GetS32(cmd, 2u);
    s32 src_b_preset = SoundCmd_GetS32(cmd, 3u);
    StaSoundStageSlotParams *dst_slot = (StaSoundStageSlotParams *)StageSlot_GetPresetByIndex(
        (s32)ChannelRegistry_ResolvePresetIndex(unit_id, dst_preset)
    );
    StaSoundStageSlotParams *src_a = (StaSoundStageSlotParams *)StageSlot_GetPresetByIndex(
        (s32)ChannelRegistry_ResolvePresetIndex(unit_id, src_a_preset)
    );
    StaSoundStageSlotParams *src_b = (StaSoundStageSlotParams *)StageSlot_GetPresetByIndex(
        (s32)ChannelRegistry_ResolvePresetIndex(unit_id, src_b_preset)
    );

    if (dst_slot == NULL || src_a == NULL || src_b == NULL) {
        return;
    }

    dst_slot->range_value = (src_a->range_value * inv_blend) + (src_b->range_value * blend);
    dst_slot->color_r = (src_a->color_r * inv_blend) + (src_b->color_r * blend);
    dst_slot->color_g = (src_a->color_g * inv_blend) + (src_b->color_g * blend);
    dst_slot->color_b = (src_a->color_b * inv_blend) + (src_b->color_b * blend);
    dst_slot->param_a = (src_a->param_a * inv_blend) + (src_b->param_a * blend);
    dst_slot->param_b = (src_a->param_b * inv_blend) + (src_b->param_b * blend);
    dst_slot->param_c = (src_a->param_c * inv_blend) + (src_b->param_c * blend);
    dst_slot->param_d = (src_a->param_d * inv_blend) + (src_b->param_d * blend);
    dst_slot->param_e = (src_a->param_e * inv_blend) + (src_b->param_e * blend);
    dst_slot->param_f = (src_a->param_f * inv_blend) + (src_b->param_f * blend);
    dst_slot->param_g = (src_a->param_g * inv_blend) + (src_b->param_g * blend);
}

void RingMixer_DispatchInputAction(StaSoundCommand *cmd) {
    s32 action_key = SoundCmd_GetS32(cmd, 0u);

    if (action_key == 1) {
        InputLock_TriggerAction(0xAu);
    }
    if (action_key == 2) {
        InputLock_TriggerAction(0x1Fu);
    }
    if (action_key == 3) {
        InputLock_TriggerAction(0x80u);
    }
    if (action_key == 4) {
        InputLock_TriggerAction(0x81u);
    }
    if (action_key == 0xF) {
        InputLock_TriggerAction(0x25u);
    }
}

void RingMixer_SetUnitTrackMask(StaSoundCommand *cmd) {
    StaSoundUnitLayout *unit = (StaSoundUnitLayout *)ChannelRegistry_FindActiveUnit((u32)SoundCmd_GetU8(cmd, 0u));
    u16 target_code;
    u32 i;

    if (unit == NULL || unit->track_count == 0u) {
        return;
    }

    target_code = SoundCmd_GetU16(cmd, 1u);
    for (i = 0u; i < unit->track_count; i += 1u) {
        if (unit->track_slots[i].code_id == target_code) {
            u32 word_idx = (u32)target_code >> 5u;
            u32 bit_mask = 1u << ((u32)target_code & 0x1Fu);

            if (SoundCmd_GetU8(cmd, 2u) != 0u) {
                unit->mask_b[word_idx] |= bit_mask;
                unit->mask_a[word_idx] &= ~bit_mask;
            } else {
                unit->mask_b[word_idx] &= ~bit_mask;
            }
            break;
        }
    }
}

void RingMixer_GetSessionControlMask(StaSoundCommand *cmd) {
    u8 *out_mask = (u8 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    u32 lock_state = (u32)InputLock_GetState() & 0xFFu;
    u32 nibble = PlayerSession_GetControlNibble() & 0xFFu;

    if (out_mask != NULL) {
        *out_mask = (u8)(lock_state | nibble);
    }
}

void RingMixer_ComputeSqrt(StaSoundCommand *cmd) {
    f32 input_scalar = SoundCmd_GetF32(cmd, 0u);
    f32 *out_scalar = (f32 *)ActorScript_ResolveOperandPtr(cmd, 1u);

    if (out_scalar != NULL) {
        *out_scalar = sqrtf(input_scalar);
    }
}

void RingMixer_SetEffectPairWeights(StaSoundCommand *cmd) {
    EffectSlot_SetPairWeights(
        SoundCmd_GetU32(cmd, 0u),
        SoundCmd_GetS32(cmd, 1u),
        SoundCmd_GetF32(cmd, 2u),
        SoundCmd_GetF32(cmd, 3u)
    );
}

void RingMixer_AttachUnitEffectModel(StaSoundCommand *cmd) {
    StaVec4f pos_vec;
    StaVec4f rot_vec;
    StaVec4f scale_vec;

    pos_vec.x = SoundCmd_GetF32(cmd, 1u);
    pos_vec.y = SoundCmd_GetF32(cmd, 2u);
    pos_vec.z = SoundCmd_GetF32(cmd, 3u);
    pos_vec.w = 1.0f;

    rot_vec.x = SoundCmd_GetF32(cmd, 4u);
    rot_vec.y = SoundCmd_GetF32(cmd, 5u);
    rot_vec.z = SoundCmd_GetF32(cmd, 6u);
    rot_vec.w = 1.0f;

    scale_vec.x = SoundCmd_GetF32(cmd, 7u);
    scale_vec.y = SoundCmd_GetF32(cmd, 8u);
    scale_vec.z = SoundCmd_GetF32(cmd, 9u);
    scale_vec.w = 1.0f;

    ChannelRegistry_AttachEffectModel(
        SoundCmd_GetU32(cmd, 0u),
        &pos_vec,
        &rot_vec,
        &scale_vec,
        SoundCmd_GetU16(cmd, 10u),
        SoundCmd_GetU16(cmd, 11u),
        SoundCmd_GetU32(cmd, 12u)
    );
}

void RingMixer_GetAbsRandom(StaSoundCommand *cmd) {
    s32 *out_rand = (s32 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    s32 sample = (s32)RandomState_Next();

    if (sample < 0) {
        sample = -sample;
    }
    if (out_rand != NULL) {
        *out_rand = sample;
    }
}

void RingMixer_AccessStageAnchorPos(StaSoundCommand *cmd) {
    s32 write_mode = SoundCmd_GetS32(cmd, 0u);
    f32 in_x = SoundCmd_GetF32(cmd, 1u);
    f32 in_y = SoundCmd_GetF32(cmd, 2u);
    f32 in_z = SoundCmd_GetF32(cmd, 3u);
    f32 *out_x = (f32 *)ActorScript_ResolveOperandPtr(cmd, 4u);
    f32 *out_y = (f32 *)ActorScript_ResolveOperandPtr(cmd, 5u);
    f32 *out_z = (f32 *)ActorScript_ResolveOperandPtr(cmd, 6u);
    StaVec3f *anchor = StageEnv_GetAnchorPosition();

    if (anchor == NULL) {
        return;
    }

    if (write_mode == 0) {
        anchor->x = in_x;
        anchor->y = in_y;
        anchor->z = in_z;
    } else if (out_x != NULL && out_y != NULL && out_z != NULL) {
        *out_x = anchor->x;
        *out_y = anchor->y;
        *out_z = anchor->z;
    }
}

void RingMixer_ClearUnitEffectSlot(StaSoundCommand *cmd) {
    ChannelRegistry_ClearEffectSlot(SoundCmd_GetU16(cmd, 0u), SoundCmd_GetU16(cmd, 1u));
}

void RingMixer_GetSessionPrimaryStatus(StaSoundCommand *cmd) {
    const StaSoundSessionState *session_state = InputPad_GetToggleState();
    s32 *out_status = (s32 *)ActorScript_ResolveOperandPtr(cmd, 0u);

    if (session_state != NULL && out_status != NULL) {
        *out_status = (s32)session_state->primary_status;
    }
}

void RingMixer_TriggerSessionAction(StaSoundCommand *cmd) {
    SessionState_TriggerAction(
        SoundCmd_GetS32(cmd, 0u),
        SoundCmd_GetS32(cmd, 1u),
        SoundCmd_GetS32(cmd, 2u),
        SoundCmd_GetS32(cmd, 3u)
    );
}

void RingMixer_SetSessionSlotMode(StaSoundCommand *cmd) {
    SessionState_SetSlotMode(
        SoundCmd_GetS32(cmd, 0u),
        SoundCmd_GetS32(cmd, 1u),
        SoundCmd_GetU16(cmd, 2u)
    );
}

void RingMixer_GetSessionSlotLevel(StaSoundCommand *cmd) {
    s32 slot_index = SoundCmd_GetS32(cmd, 0u);
    u32 *out_level = (u32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    u32 level = SessionState_GetSlotLevel(slot_index);

    if (out_level != NULL) {
        *out_level = level;
    }
}

void RingMixer_SetSessionSlotValue(StaSoundCommand *cmd) {
    s32 slot_index = SoundCmd_GetS32(cmd, 0u);
    f32 scalar = SoundCmd_GetF32(cmd, 1u);
    s32 mode = SoundCmd_GetS32(cmd, 2u);
    u32 values[7] = { 0u, 0u, 0u, 0u, 0u, 0u, 0u };

    if (slot_index < 0 || slot_index >= 7) {
        return;
    }

    if (mode == 1) {
        values[slot_index] = 0xF4240u;
    } else if (scalar >= 2147483648.0f) {
        values[slot_index] = (u32)(s32)(scalar - 2147483648.0f) | 0x80000000u;
    } else {
        values[slot_index] = (u32)(s32)scalar;
    }

    SessionState_ApplySlotValues(values);
}

void RingMixer_SetPlayerAnchorPos(StaSoundCommand *cmd) {
    StaVec4f pos_vec;

    pos_vec.x = SoundCmd_GetF32(cmd, 0u);
    pos_vec.y = SoundCmd_GetF32(cmd, 1u);
    pos_vec.z = SoundCmd_GetF32(cmd, 2u);
    pos_vec.w = 1.0f;
    PlayerSession_SetAnchorPos(&pos_vec);
}

void RingMixer_DecrementSessionEntry(StaSoundCommand *cmd) {
    SessionState_AdjustEntryCount((s32)SoundCmd_GetS16(cmd, 0u), -1, 0);
}

void RingMixer_IncrementSessionEntry(StaSoundCommand *cmd) {
    SessionState_AdjustEntryCount((s32)SoundCmd_GetS16(cmd, 0u), 1, 0);
}

void RingMixer_GetPlayerRotationDeg(StaSoundCommand *cmd) {
    const StaSoundPlayerMotionLayout *motion = RingMixer_GetPlayerMotionLayout();
    f32 *out_x = (f32 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    f32 *out_y = (f32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    f32 *out_z = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);

    if (motion != NULL) {
        if (out_x != NULL) {
            *out_x = (180.0f * motion->pose->rot_x) / PI;
        }
        if (out_y != NULL) {
            *out_y = (180.0f * motion->pose->rot_y) / PI;
        }
        if (out_z != NULL) {
            *out_z = (180.0f * motion->pose->rot_z) / PI;
        }
    }
}

void RingMixer_SetPlayerRotationDeg(StaSoundCommand *cmd) {
    const StaSoundPlayerMotionLayout *motion = RingMixer_GetPlayerMotionLayout();

    if (motion != NULL) {
        motion->pose->rot_x = (PI * SoundCmd_GetF32(cmd, 0u)) / 180.0f;
        motion->pose->rot_y = (PI * SoundCmd_GetF32(cmd, 1u)) / 180.0f;
        motion->pose->rot_z = (PI * SoundCmd_GetF32(cmd, 2u)) / 180.0f;
    }
}

void RingMixer_SetPlayerPosition(StaSoundCommand *cmd) {
    StaVec4f pos_vec;

    PlayerSession_CopyPositionVec(&pos_vec);
    pos_vec.x = SoundCmd_GetF32(cmd, 0u);
    pos_vec.y = SoundCmd_GetF32(cmd, 1u);
    pos_vec.z = SoundCmd_GetF32(cmd, 2u);
    pos_vec.w = 1.0f;
    PlayerSession_ApplyPositionVec(&pos_vec);
}

void RingMixer_GetChannelDistanceToPlayer(StaSoundCommand *cmd) {
    f32 *out_dist = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    u32 unit_id = SoundCmd_GetU32(cmd, 0u);
    s32 code_mod = SoundCmd_GetS32(cmd, 1u);
    s32 slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaSoundUnitLayout *unit;
    StaSoundUnitChannelSlot *channel_slot;
    StaSoundAnimChannelLayout *anim_layout;
    const StaSoundPlayerMotionLayout *motion;
    sceVu0FVECTOR delta;
    sceVu0FMATRIX channel_mat;
    sceVu0FVECTOR player_pos;
    f32 dist_sq;

    if (slot_index < 0) {
        return;
    }

    unit = (StaSoundUnitLayout *)ChannelRegistry_FindActiveUnit(unit_id);
    if (unit == NULL || unit->channel_slots == NULL) {
        return;
    }

    channel_slot = &unit->channel_slots[slot_index];
    anim_layout = (StaSoundAnimChannelLayout *)AnimBank_BindActiveChannel(channel_slot->anim_handle);
    if (anim_layout == NULL) {
        return;
    }

    motion = RingMixer_GetPlayerMotionLayout();
    if (motion == NULL) {
        return;
    }

    sceVu0CopyVector(player_pos, (const f32 *)&motion->position);
    sceVu0CopyMatrix(channel_mat, (const f32 (*)[4])&anim_layout->transform_matrix);
    sceVu0SubVector(delta, channel_mat[3], player_pos);
    dist_sq = sceVu0InnerProduct(delta, delta);
    if (out_dist != NULL) {
        *out_dist = sqrtf(dist_sq);
    }
}

void RingMixer_GetPlayerActionBit5(StaSoundCommand *cmd) {
    u8 *out_flag = (u8 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    const StaSoundPlayerMotionLayout *motion = (const StaSoundPlayerMotionLayout *)PlayerSession_GetMotionBlock();

    if (out_flag != NULL) {
        if (motion != NULL) {
            *out_flag = (u8)((motion->action_flags >> 5u) & 0x1u);
        } else {
            *out_flag = 0u;
        }
    }
}

void RingMixer_GetSessionMetric(StaSoundCommand *cmd) {
    s32 metric_index = (s32)SoundCmd_GetS16(cmd, 0u);
    s32 *out_metric = (s32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    s16 metric = SessionState_GetMetric(metric_index);

    if (out_metric != NULL) {
        *out_metric = (s32)metric;
    }
}

void RingMixer_GetSessionEntryCount(StaSoundCommand *cmd) {
    s32 entry_index = (s32)SoundCmd_GetS16(cmd, 0u);
    u8 *out_count = (u8 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    const StaSoundSessionEntry *entry = StageState_GetEntryPtr(entry_index);

    if (out_count != NULL) {
        if (entry != NULL) {
            *out_count = entry->count;
        } else {
            *out_count = 0u;
        }
    }
}

void RingMixer_ConvertIntFloatSlot(StaSoundCommand *cmd) {
    s32 *int_slot = (s32 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    f32 *flt_slot = (f32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    s32 mode = SoundCmd_GetS32(cmd, 2u);

    if (mode == 0) {
        if (int_slot != NULL && flt_slot != NULL) {
            *int_slot = (s32)(*flt_slot);
        }
    } else if (mode == 1) {
        if (int_slot != NULL && flt_slot != NULL) {
            *flt_slot = (f32)(*int_slot);
        }
    }
}

void RingMixer_GetPlayerYawDeg(StaSoundCommand *cmd) {
    f32 *out_deg = (f32 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    const StaSoundPlayerMotionLayout *motion = RingMixer_GetPlayerMotionLayout();

    if (motion != NULL && out_deg != NULL) {
        f32 shifted = PI + motion->pose->rot_y;
        f32 wrapped = TWO_PI * (f32)(s32)(shifted * (1.0f / TWO_PI));
        f32 remainder = shifted - wrapped;

        if (shifted < 0.0f) {
            remainder += TWO_PI;
        }
        *out_deg = (180.0f * (remainder - PI)) / PI;
    }
}

void RingMixer_GetSessionSecondaryStatus(StaSoundCommand *cmd) {
    const StaSoundSessionState *session_state = InputPad_GetToggleState();
    s32 *out_status = (s32 *)ActorScript_ResolveOperandPtr(cmd, 0u);

    if (session_state != NULL && out_status != NULL) {
        *out_status = (s32)session_state->secondary_status;
    }
}

void RingMixer_GetPlayerPosition(StaSoundCommand *cmd) {
    f32 *out_x = (f32 *)ActorScript_ResolveOperandPtr(cmd, 0u);
    f32 *out_y = (f32 *)ActorScript_ResolveOperandPtr(cmd, 1u);
    f32 *out_z = (f32 *)ActorScript_ResolveOperandPtr(cmd, 2u);
    StaVec4f pos_vec;

    PlayerSession_CopyPositionVec(&pos_vec);
    if (out_x != NULL) {
        *out_x = pos_vec.x;
    }
    if (out_y != NULL) {
        *out_y = pos_vec.y;
    }
    if (out_z != NULL) {
        *out_z = pos_vec.z;
    }
}

void RingMixer_SetChannelWeight(StaSoundCommand *cmd) {
    u32 unit_id = SoundCmd_GetU32(cmd, 0u);
    s32 code_mod = SoundCmd_GetS32(cmd, 1u);
    f32 weight = SoundCmd_GetF32(cmd, 2u);
    s32 slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaSoundUnitLayout *unit;

    if (slot_index < 0) {
        return;
    }

    unit = (StaSoundUnitLayout *)ChannelRegistry_FindActiveUnit(unit_id);
    if (unit == NULL || unit->channel_slots == NULL) {
        return;
    }

    if (weight >= 0.0f && weight <= 255.0f) {
        unit->channel_slots[slot_index].weight_scalar = weight / 255.0f;
    }
}

void RingMixer_SetChannelBlendFlags(StaSoundCommand *cmd) {
    u32 unit_id = SoundCmd_GetU8(cmd, 0u);
    s32 code_mod = (s32)SoundCmd_GetU16(cmd, 1u);
    u32 mode = SoundCmd_GetU8(cmd, 2u);
    s32 slot_index = ChannelRegistry_FindMotionSlotIndex(unit_id, code_mod);
    StaSoundUnitLayout *unit;
    StaSoundUnitChannelSlot *channel_slot;

    if (slot_index < 0) {
        return;
    }

    unit = (StaSoundUnitLayout *)ChannelRegistry_FindActiveUnit(unit_id);
    if (unit == NULL || unit->channel_slots == NULL) {
        return;
    }

    channel_slot = &unit->channel_slots[slot_index];
    if (mode == 0u) {
        channel_slot->blend_flags = (u8)((channel_slot->blend_flags & 0xF7u) | 0x00u);
        channel_slot->blend_flags = (u8)((channel_slot->blend_flags & 0xEFu) | 0x00u);
    }
    if (mode == 1u) {
        channel_slot->blend_flags = (u8)((channel_slot->blend_flags & 0xF7u) | 0x08u);
        channel_slot->blend_flags = (u8)((channel_slot->blend_flags & 0xEFu) | 0x00u);
    }
    if (mode == 2u) {
        channel_slot->blend_flags = (u8)((channel_slot->blend_flags & 0xF7u) | 0x08u);
        channel_slot->blend_flags = (u8)((channel_slot->blend_flags & 0xEFu) | 0x10u);
    }
}

void RingMixer_RotateChannelMatrix(StaSoundCommand *cmd) {
    u32 unit_id = SoundCmd_GetU32(cmd, 0u);
    s32 code_mod = SoundCmd_GetS32(cmd, 1u);
    f32 angle = SoundCmd_GetF32(cmd, 5u);
    StaVec4f axis_vec;
    StaMat44 src_mat;
    StaMat44 rot_mat;
    StaMat44 out_mat;

    axis_vec.x = SoundCmd_GetF32(cmd, 2u);
    axis_vec.y = SoundCmd_GetF32(cmd, 3u);
    axis_vec.z = SoundCmd_GetF32(cmd, 4u);
    axis_vec.w = 1.0f;

    ChannelRegistry_GetMotionMatrix(unit_id, code_mod, &src_mat);
    Math_BuildAxisRotationMatrix(&rot_mat, &axis_vec, angle);
    rot_mat.rows[3] = src_mat.rows[3];
    out_mat = rot_mat;
    ChannelRegistry_SetMotionMatrix(unit_id, code_mod, &out_mat);
}
