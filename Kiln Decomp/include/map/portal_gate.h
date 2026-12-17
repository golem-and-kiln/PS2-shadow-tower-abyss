/* Portal gate, breakable barrier, proximity trigger, and HUD marker declarations. */
#ifndef MAP_PORTAL_GATE_H
#define MAP_PORTAL_GATE_H

#include "common.h"
#include "types/sta_types.h"

void PortalGate_ResetBrokenGate(u32 channel_id, u32 portal_index);
void PortalGate_BreakGate(u32 channel_id, u32 portal_index, u32 drop_on_break);
void AreaEvent_TriggerHitFeedback(void *hit_ctx, const void *extra_param);
void PortalGate_StartPortalAnim(
    void *channel_unit,
    u32 portal_index,
    s32 clip_slot_index,
    u32 anim_flags,
    f32 start_time,
    f32 anim_rate
);
void PortalGate_UpdateActiveLinks(
    void *channel_unit,
    StaMapGeomSlotPredicate slot_filter,
    u32 mask_a,
    u32 vis_mask,
    s32 active_mask_id
);
u32 PortalGate_GetEntrySubFlags(const void *channel_unit, const void *portal_entry);
u32 PortalGate_CheckInteractFlagMask(s32 flag_mode);
u32 PortalGate_TriggerInteractDoors(void);
void *PortalGate_TryPlaceShrineItem(void);
s32 PortalGate_CheckPlayerInteraction(void *channel_unit, u32 portal_index);
s32 PortalGate_CheckAnyActorInRange(
    const StaVec4f *target_pos,
    u32 check_3d,
    f32 max_dist
);
void PortalGate_TriggerCloseInCone(
    const StaVec4f *origin_pos,
    const void *facing_info,
    f32 radius_scale,
    f32 max_y_diff
);
void PortalGate_StepProximityGate(
    void *channel_unit,
    u32 portal_index,
    f32 delta_time,
    f32 unused_time
);
void PortalGate_StepActiveDoorState(
    void *channel_unit,
    u32 portal_index,
    f32 delta_time
);
void PortalGate_StepIdleTrapCooldown(
    void *channel_unit,
    u32 portal_index,
    f32 delta_time
);
void PortalGate_AnimEventCallback(
    void *anim_ctx,
    u32 anim_id,
    u32 sub_idx,
    const void *event_desc,
    const void *payload_words,
    u32 is_start,
    f32 cur_time
);
void PortalGate_ClearAllAnimQueues(void *channel_unit);
void PortalGate_UpdateAllPortals(void *channel_unit, f32 delta_time);
void PortalGate_InitPortalOnFirstTick(void *channel_unit, u32 portal_index);
void PortalGate_SpawnBreakDropItem(
    void *channel_unit,
    u32 portal_index,
    s32 drop_item_id,
    const void *portal_entry,
    u32 offset_height
);
void PortalGate_InitUnitPortals(void *arena_ctx, void *channel_unit, u32 load_meshes);
void PortalGate_DrawHudMarkers(void);

#define PORTAL_FLAG_MASK_A_USE_ALT      0x03u
#define PORTAL_FLAG_MASK_A_ANIM_ACTIVE  0x04u
#define PORTAL_FLAG_MASK_A_ANIM_LOOP    0x08u
#define PORTAL_FLAG_MASK_A_ANIM_DONE    0x10u
#define PORTAL_FLAG_MASK_A_ANIM_REV     0x20u
#define PORTAL_FLAG_MASK_C_VISIBLE      0x01u
#define PORTAL_FLAG_MASK_C_OPENED       0x08u
#define PORTAL_RUNTIME_ALLOW_ALT        0x10u
#define PORTAL_ANIM_FLAG_REVERSE        0x01u
#define PORTAL_ANIM_FLAG_REV_START      0x40u
#define PORTAL_ANIM_FLAG_LOOP           0x80u
#define PORTAL_INV_TWO_PI               0.15915494f
#define PORTAL_ONE_OVER_65535           (1.0f / 65535.0f)
#define PORTAL_FIXED_SCALE_UNIT         (1.0f / 4096.0f)
#define PORTAL_MAX_INTERACT_YAW_RAD     0.5235988f
#define PORTAL_MAX_CONE_YAW_RAD         1.3962635f
#define PORTAL_HUD_Y_EXTENT             224.0f
#define PORTAL_HUD_FADE_FRAMES          56
#define PORTAL_HUD_TOTAL_FRAMES         60

void PortalGate_Vu0CopyVec(StaVec4f *dest_vec, const StaVec4f *source_vec);
void PortalGate_Vu0CopyMat(StaMat44 *dest_mat, const StaMat44 *source_mat);
void PortalGate_Vu0ApplyMat( StaVec4f *dest_vec, const StaMat44 *transform_mat, const StaVec4f *source_vec );
void PortalGate_SetPackedByteBit(u8 *target_byte, u8 bit_mask, s32 enabled);
void PortalGate_SetStateModeBits(StaPortalGateState *portal_state, u32 mode_bits);
void PortalGate_SetRootSyncFrames(StaPortalGateState *portal_state, u32 frame_count);
void PortalGate_ResolveActiveView( const StaPortalChannelUnit *unit_data, u32 portal_index, const StaPortalGateEntry **out_entry, StaPortalGateState **out_state, StaPortalGateRuntime **out_runtime, StaPortalModelLink **out_link, u16 *out_model_index );
const StaPortalAnimHeader *PortalGate_GetValidAnimHeader(const StaPortalAnimInst *anim_inst);
f32 PortalGate_WrapAnglePi(f32 angle_rad);
void PortalGate_ApplyRootTransform( const StaPortalChannelUnit *unit_data, StaPortalGateState *portal_state, StaPortalAnimInst *anim_inst );
void PortalGate_UpdateEffectNodeMatrix( const StaPortalGateRuntime *portal_runtime, const StaPortalGateState *portal_state, const StaPortalAnimInst *anim_inst, const StaPortalPoseSlot *pose_slots );

#endif /* MAP_PORTAL_GATE_H */
