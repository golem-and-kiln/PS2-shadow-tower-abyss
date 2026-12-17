/* Projectile and scene object behavior callbacks, dispatch tables, and LZ stream-slot wrappers. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "map_object/object_behavior_core.h"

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

#define OBJECT_BEHAVIOR_TABLE_COUNT   29u
#define OBJECT_BEHAVIOR_CORE_COUNT    11u
#define OBJECT_BEHAVIOR_DEG_TO_RAD    0.01745f
#define OBJECT_BEHAVIOR_RAND_SCALE    (1.0f / 65535.0f)
#define OBJECT_BEHAVIOR_INV_TWO_PI    0.15915494f
#define OBJECT_BEHAVIOR_MAX_SPEED     127.0f
#define OBJECT_BEHAVIOR_DEFAULT_PROBE 1000.0f
#define OBJECT_BEHAVIOR_AIM_PROBE     200.0f
#define OBJECT_BEHAVIOR_AIM_DROP_Y    5.0f

static inline void ObjectBehavior_LoadVec(sceVu0FVECTOR dst, const StaVec4f *src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

static inline void ObjectBehavior_StoreVec(StaVec4f *dst, const sceVu0FVECTOR src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

static inline void ObjectBehavior_LoadMat(sceVu0FMATRIX dst, const StaMat44 *src) {
    memcpy(dst, src, sizeof(StaMat44));
}

static inline void ObjectBehavior_StoreMat(StaMat44 *dst, const sceVu0FMATRIX src) {
    memcpy(dst, src, sizeof(StaMat44));
}

static inline StaObjectBehaviorOwner *ObjectBehavior_ResolveOwner(const StaObjectBehavior *obj) {
    void *owner_mem = NULL;
    memcpy(&owner_mem, &obj->owner_ref, sizeof(obj->owner_ref));
    return owner_mem;
}

static inline const StaObjectBehaviorSlotEntry *ObjectBehavior_GetSlotEntry(
    const StaObjectBehaviorOwner *owner,
    u32 slot_index
) {
    void *entry_mem = NULL;
    memcpy(&entry_mem, &owner->slot_entry_refs[slot_index], sizeof(owner->slot_entry_refs[slot_index]));
    return entry_mem;
}

static inline const StaObjectBehaviorProfile *ObjectBehavior_GetSessionProfile(const StaPlayerSession *session) {
    const void *sheet_raw = session->sheet;
    return sheet_raw;
}

static inline const StaObjectBehaviorProfile *ObjectBehavior_GetUnitProfile(const StaUnitController *unit) {
    const void *profile_raw = unit->profile;
    return profile_raw;
}

static const StaVec4f *ObjectBehavior_GetPlayerAnchorOrOrigin(void) {
    if (gPlayerSession != NULL && gPlayerSession->sheet != NULL) {
        return &ObjectBehavior_GetSessionProfile(gPlayerSession)->anchor_pos;
    }
    return &kUnitOriginVec4;
}

static f32 ObjectBehavior_NextRandUnitF32(void) {
    u32 sample = RandomState_Next() & 0xFFFFu;
    return (f32)sample * OBJECT_BEHAVIOR_RAND_SCALE;
}

static f32 ObjectBehavior_WrapAngleCentered(f32 raw_angle) {
    f32 shifted = PI + raw_angle;
    f32 wrap_bias = (shifted < 0.0f) ? TWO_PI : 0.0f;
    f32 turn_count = (f32)(s32)(shifted * OBJECT_BEHAVIOR_INV_TWO_PI);

    return ((shifted - (TWO_PI * turn_count)) + wrap_bias) - PI;
}

static f32 ObjectBehavior_SampleWrappedAngle(f32 scale) {
    f32 sample_bias = PI + (scale * ObjectBehavior_NextRandUnitF32());
    f32 wrap_bias = (sample_bias < 0.0f) ? TWO_PI : 0.0f;
    f32 sample_turn = PI + (scale * ObjectBehavior_NextRandUnitF32());
    f32 turn_count = (f32)(s32)(sample_turn * OBJECT_BEHAVIOR_INV_TWO_PI);
    f32 sample_angle = PI + (scale * ObjectBehavior_NextRandUnitF32());

    return ((sample_angle - (TWO_PI * turn_count)) + wrap_bias) - PI;
}

static void ObjectBehavior_ClearFlagBit1(StaObjectBehavior *obj) {
    obj->flags = (u8)(obj->flags & ~0x2u);
    obj->life_or_active = (f32)((obj->flags >> 1) & 0x1u);
}

static void ObjectBehavior_ClearOwnerFlagBit2(StaObjectBehavior *obj) {
    StaObjectBehaviorOwner *owner = ObjectBehavior_ResolveOwner(obj);
    owner->state_flags_188 = (u8)(owner->state_flags_188 & ~0x4u);
}

static void ObjectBehavior_SetTargetEquipCode(StaObjectBehavior *obj, u32 equip_code) {
    obj->target_equip_code = (u16)(equip_code & 0xFFFFu);
    obj->target_fallback = ((obj->target_equip_code == 0u) && (obj->target_fallback == 1u)) ? 1u : 0u;
    obj->target_pad = 0u;
}

static void ObjectBehavior_ComputeLookOffsetPosition(
    const StaObjectBehavior *obj,
    const StaVec4f *anchor_pos,
    StaVec4f *out_pos
) {
    const void *session_raw = gPlayerSession;
    const StaVec4f *session_vec = session_raw;
    StaVec4f local_vec;
    f32 yaw_angle = 0.0f;
    f32 rot_angle;
    sceVu0FMATRIX id_mat;
    sceVu0FMATRIX rot_mat;
    sceVu0FVECTOR vu_vec;
    sceVu0FVECTOR vu_anchor;

    local_vec.x = obj->param_pos.x;
    local_vec.y = obj->param_pos.y;
    local_vec.z = obj->param_pos.z;
    local_vec.w = 1.0f;

    ActorMath_ExtractLookAngles(session_vec, &yaw_angle, NULL);
    rot_angle = ObjectBehavior_WrapAngleCentered(yaw_angle);

    ObjectBehavior_LoadMat(id_mat, &kIdentityMat44);
    sceVu0RotMatrixY(rot_mat, id_mat, rot_angle);
    ObjectBehavior_LoadVec(vu_vec, &local_vec);
    sceVu0ApplyMatrix(vu_vec, rot_mat, vu_vec);
    ObjectBehavior_LoadVec(vu_anchor, anchor_pos);
    sceVu0AddVector(vu_vec, vu_vec, vu_anchor);
    ObjectBehavior_StoreVec(out_pos, vu_vec);
}

static void ObjectBehavior_SteerVelocityToward(StaObjectBehavior *obj, const StaVec4f *target_pos) {
    sceVu0FVECTOR vu_target;
    sceVu0FVECTOR vu_pos;
    sceVu0FVECTOR vu_vel;
    sceVu0FVECTOR to_target;
    sceVu0FVECTOR steer_dir;
    f32 cur_speed;

    ObjectBehavior_LoadVec(vu_target, target_pos);
    ObjectBehavior_LoadVec(vu_pos, &obj->pos);
    sceVu0SubVector(to_target, vu_target, vu_pos);

    ObjectBehavior_LoadVec(vu_vel, &obj->vel);
    cur_speed = sqrtf(sceVu0InnerProduct(vu_vel, vu_vel));

    sceVu0Normalize(steer_dir, to_target);
    sceVu0ScaleVector(steer_dir, steer_dir, -obj->target_offset.w);
    sceVu0AddVector(vu_vel, vu_vel, steer_dir);
    sceVu0Normalize(vu_vel, vu_vel);
    sceVu0ScaleVector(vu_vel, vu_vel, cur_speed);
    ObjectBehavior_StoreVec(&obj->vel, vu_vel);

    obj->target_offset.w -= obj->range_a;
}

static f32 ObjectBehavior_ComputeTargetHomingWeight(
    const StaObjectBehavior *obj,
    StaUnitController *target
) {
    const void *tail_raw = UnitController_GetTailBlock6F0(target);
    sceVu0FVECTOR target_pos;
    sceVu0FVECTOR obj_pos;
    sceVu0FVECTOR delta;
    f32 dist_xz;

    memcpy(target_pos, tail_raw, sizeof(StaVec4f));
    ObjectBehavior_LoadVec(obj_pos, &obj->pos);
    sceVu0SubVector(delta, target_pos, obj_pos);
    dist_xz = sqrtf((delta[0] * delta[0]) + (delta[2] * delta[2]));
    return ((0.05f - dist_xz) / 0.1f) * 0.001f;
}

static void ObjectBehavior_SyncCamAnchoredPose(StaObjectBehavior *obj) {
    StaVec4f local_pos;
    StaMat44 cam_mat;
    sceVu0FMATRIX vu_cam;
    sceVu0FVECTOR vu_in;
    sceVu0FVECTOR vu_out;

    local_pos.x = obj->param_pos.x;
    local_pos.y = obj->param_pos.y;
    local_pos.z = obj->param_pos.z;
    local_pos.w = 1.0f;

    ActorMath_BuildCameraViewMatrix(gPlayerSession, &cam_mat);
    ObjectBehavior_LoadMat(vu_cam, &cam_mat);
    ObjectBehavior_LoadVec(vu_in, &local_pos);
    sceVu0ApplyMatrix(vu_out, vu_cam, vu_in);
    ObjectBehavior_StoreVec(&obj->pos, vu_out);
    ObjectBehavior_StoreMat(&obj->local_mat, vu_cam);

    ObjectBehavior_LoadVec(vu_in, &kUnitOriginVec4);
    sceVu0CopyVector(vu_out, vu_in);
    ObjectBehavior_StoreVec(&obj->local_mat.rows[3], vu_out);
}

static u32 ObjectBehavior_TraceVerticalFloor(
    const StaVec4f *base_pos,
    f32 extent,
    u32 trace_mask,
    StaVec4f *out_hit_pos
) {
    StaVec4f seg_start;
    StaVec4f seg_end;

    seg_start.x = base_pos->x;
    seg_start.y = base_pos->y - extent;
    seg_start.z = base_pos->z;
    seg_start.w = 1.0f;

    seg_end.x = base_pos->x;
    seg_end.y = base_pos->y + extent;
    seg_end.z = base_pos->z;
    seg_end.w = 1.0f;

    return ActorLos_TraceSegmentPair(&seg_start, &seg_end, trace_mask, 4u, 1u, out_hit_pos);
}

static StaUnitController *ObjectBehavior_FindUnitByEquipCode(u16 equip_code) {
    s32 cursor = 0;
    StaUnitController *unit = UnitRegistry_NextActiveUnit(&cursor);

    while (unit != NULL) {
        u16 unit_head = 0u;
        memcpy(&unit_head, unit, sizeof(unit_head));
        if (unit_head != 0u && (UnitController_GetCompositeEquipCode(unit) & 0xFFFFu) == (u32)equip_code) {
            return unit;
        }
        unit = UnitRegistry_NextActiveUnit(&cursor);
    }
    return NULL;
}

static const StaObjectBehaviorOps kObjectBehaviorCoreOps[OBJECT_BEHAVIOR_CORE_COUNT] = {
    { ObjectBehavior_ResetTargetOrigin, ObjectBehavior_NoopStepB, ObjectBehavior_NoopExit },
    { ObjectBehavior_ResetTargetOrigin, ObjectBehavior_NoopStepA, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitUnitHomingTarget, ObjectBehavior_StepUnitHomingTarget, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitPlayerHomingWeight, ObjectBehavior_StepHomingVelocity, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitPlayerConeDrop, ObjectBehavior_NoopStepB, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitFloorDropSpeedAndYaw, ObjectBehavior_SnapToFloorAndKeepAlive, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitPlayerAimedDrop, ObjectBehavior_NoopStepB, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitRandomVelocityAndSpin, ObjectBehavior_NoopStepB, ObjectBehavior_NoopExit },
    { ObjectBehavior_SetFlagBit3, ObjectBehavior_UpdateDistanceSpeedScale, ObjectBehavior_NoopExit },
    { ObjectBehavior_StepScatterAndOrient, ObjectBehavior_NoopStepB, ObjectBehavior_NoopExit },
    { ObjectBehavior_InitCamAnchoredPose, ObjectBehavior_UpdateCamAnchoredPose, ObjectBehavior_NoopExit }
};

void ObjectBehavior_UpdateCamAnchoredPose(StaObjectBehavior *obj) {
    ObjectBehavior_SyncCamAnchoredPose(obj);
}

void ObjectBehavior_InitCamAnchoredPose(StaObjectBehavior *obj) {
    ObjectBehavior_SyncCamAnchoredPose(obj);
}

void ObjectBehavior_StepScatterAndOrient(StaObjectBehavior *obj) {
    u32 hit = 1u;
    f32 angle_range_deg;
    f32 half_rad;
    f32 angle_z;
    f32 angle_y;
    sceVu0FMATRIX id_mat;
    sceVu0FMATRIX rot_mat;

    obj->pos.x += obj->param_pos.x * (ObjectBehavior_NextRandUnitF32() - 0.5f);
    obj->pos.z += obj->param_pos.z * (ObjectBehavior_NextRandUnitF32() - 0.5f);

    if (obj->range_c == 0.0f) {
        f32 probe_extent = (obj->range_b > 0.0f) ? obj->range_b : OBJECT_BEHAVIOR_DEFAULT_PROBE;
        hit = ObjectBehavior_TraceVerticalFloor(&obj->pos, probe_extent, 3u, &obj->pos);
    }

    obj->pos.y += obj->param_pos.y;
    if (hit == 0u) {
        ObjectBehavior_ClearFlagBit1(obj);
        return;
    }

    angle_range_deg = obj->range_a;
    if (angle_range_deg == 0.0f) {
        return;
    }

    half_rad = 0.5f * ((angle_range_deg == 0.0f) ? 0.0f : (OBJECT_BEHAVIOR_DEG_TO_RAD * angle_range_deg));
    angle_z = ObjectBehavior_SampleWrappedAngle(half_rad);
    ObjectBehavior_LoadMat(id_mat, &kIdentityMat44);
    sceVu0RotMatrixZ(rot_mat, id_mat, angle_z);

    angle_y = ObjectBehavior_SampleWrappedAngle(TWO_PI);
    sceVu0RotMatrixY(rot_mat, rot_mat, angle_y);
    ObjectBehavior_StoreMat(&obj->local_mat, rot_mat);
}

void ObjectBehavior_UpdateDistanceSpeedScale(StaObjectBehavior *obj) {
    StaVec4f probe_pos;
    const StaVec4f *player_anchor;
    f32 dist;
    f32 scale;
    const StaObjectBehaviorOwner *owner;
    const StaObjectBehaviorSlotEntry *slot_entry;

    if (((obj->flags >> 5) & 0x1u) != 0u) {
        StaMat44 world_mat;
        SpriteFx_BuildWorldMatrix(obj, &world_mat);
        probe_pos = world_mat.rows[3];
    } else {
        probe_pos = obj->pos;
    }

    player_anchor = ObjectBehavior_GetPlayerAnchorOrOrigin();
    dist = ActorMath_DistanceBetweenVec3(&probe_pos, player_anchor);

    if (obj->range_c < dist) {
        scale = obj->range_a;
    } else if (dist < obj->range_d) {
        scale = obj->range_b;
    } else {
        scale = obj->range_b + (((obj->range_a - obj->range_b) * (dist - obj->range_d)) / (obj->range_c - obj->range_d));
    }

    owner = ObjectBehavior_ResolveOwner(obj);
    slot_entry = ObjectBehavior_GetSlotEntry(owner, obj->slot_index);
    if ((slot_entry->flags_2a & 0x10u) != 0u) {
        obj->speed_scale *= scale;
    } else {
        obj->speed_scale = scale * slot_entry->scale_ac;
    }

    if (obj->speed_scale > OBJECT_BEHAVIOR_MAX_SPEED) {
        obj->speed_scale = OBJECT_BEHAVIOR_MAX_SPEED;
    }
}

void ObjectBehavior_SetFlagBit3(StaObjectBehavior *obj) {
    obj->flags = (u8)((obj->flags & ~0x8u) | 0x8u);
}

void ObjectBehavior_InitRandomVelocityAndSpin(StaObjectBehavior *obj) {
    f32 ranges[3];
    f32 local_vel[4];
    StaMat44 world_mat;
    sceVu0FMATRIX vu_world;
    sceVu0FVECTOR vu_vel;
    u32 idx;

    ranges[0] = obj->range_a;
    ranges[1] = obj->range_b;
    ranges[2] = obj->range_c;

    for (idx = 0u; idx < 3u; ++idx) {
        local_vel[idx] = ranges[idx] * (ObjectBehavior_NextRandUnitF32() - 0.5f);
    }
    local_vel[3] = 0.0f;

    SpriteFx_BuildWorldMatrix(obj, &world_mat);
    ObjectBehavior_LoadMat(vu_world, &world_mat);
    memcpy(vu_vel, local_vel, sizeof(vu_vel));
    sceVu0ApplyMatrix(vu_vel, vu_world, vu_vel);

    obj->vel.x += vu_vel[0];
    obj->vel.y += vu_vel[1];
    obj->vel.z += vu_vel[2];

    if (obj->range_d == -1.0f) {
        return;
    }

    obj->rot_axis.x = ObjectBehavior_NextRandUnitF32();
    obj->rot_axis.y = ObjectBehavior_NextRandUnitF32();
    obj->rot_axis.z = ObjectBehavior_NextRandUnitF32();

    {
        f32 spin_rad = (obj->range_d == 0.0f) ? 0.0f : (OBJECT_BEHAVIOR_DEG_TO_RAD * obj->range_d);
        obj->rot_axis.w += (ObjectBehavior_NextRandUnitF32() - 0.5f) * spin_rad;
    }
}

void ObjectBehavior_InitPlayerAimedDrop(StaObjectBehavior *obj) {
    f32 max_dist = obj->range_a;
    f32 cone_rad = (obj->range_b == 0.0f) ? 0.0f : (OBJECT_BEHAVIOR_DEG_TO_RAD * obj->range_b);
    StaVec4f cam_dir;
    const StaVec4f *player_anchor;
    StaUnitController *target;
    StaVec4f aim_pos;

    ActorMath_GetSessionForwardXZ(gPlayerSession, &cam_dir);
    player_anchor = ObjectBehavior_GetPlayerAnchorOrOrigin();
    target = ActorLos_FindTargetInCone(player_anchor, &cam_dir, 0u, max_dist, PI, cone_rad);

    if (target != NULL) {
        aim_pos = ObjectBehavior_GetUnitProfile(target)->center_pos;
    } else {
        StaVec4f focus_pos;
        PlayerFocus_UpdateTargetVec(&focus_pos);
        ObjectBehavior_ComputeLookOffsetPosition(obj, &focus_pos, &aim_pos);
    }

    if (ObjectBehavior_TraceVerticalFloor(&aim_pos, OBJECT_BEHAVIOR_AIM_PROBE, 1u, &aim_pos) != 0u) {
        StaMat44 cam_mat;

        obj->pos = aim_pos;
        obj->pos.y -= OBJECT_BEHAVIOR_AIM_DROP_Y;
        ActorMath_BuildCameraViewMatrix(gPlayerSession, &cam_mat);
        ActorMath_BuildYawMatrixFromDirXZ(&obj->local_mat, cam_mat.rows[2].x, cam_mat.rows[2].z);
    } else {
        ObjectBehavior_ClearFlagBit1(obj);
        ObjectBehavior_ClearOwnerFlagBit2(obj);
    }
}

void ObjectBehavior_SnapToFloorAndKeepAlive(StaObjectBehavior *obj) {
    StaVec4f hit_pos;

    if (ObjectBehavior_TraceVerticalFloor(&obj->pos, obj->range_b, 3u, &hit_pos) != 0u) {
        obj->pos = hit_pos;
    } else {
        ObjectBehavior_ClearFlagBit1(obj);
    }
}

void ObjectBehavior_InitFloorDropSpeedAndYaw(StaObjectBehavior *obj) {
    StaVec4f hit_pos;

    if (ObjectBehavior_TraceVerticalFloor(&obj->pos, obj->range_a, 3u, &hit_pos) != 0u) {
        sceVu0FVECTOR vu_vel;
        f32 old_speed;
        f32 xz_len;
        f32 scale;

        obj->pos = hit_pos;
        ObjectBehavior_LoadVec(vu_vel, &obj->vel);
        old_speed = sqrtf(sceVu0InnerProduct(vu_vel, vu_vel));

        obj->vel.y = 0.0f;
        ObjectBehavior_LoadVec(vu_vel, &obj->vel);
        xz_len = sqrtf(sceVu0InnerProduct(vu_vel, vu_vel));
        scale = old_speed / xz_len;

        obj->vel.x *= scale;
        obj->vel.z *= scale;
        ActorMath_BuildYawMatrixFromDirXZ(&obj->local_mat, obj->local_mat.rows[2].x, obj->local_mat.rows[2].z);
    } else {
        ObjectBehavior_ClearFlagBit1(obj);
    }
}

void ObjectBehavior_InitPlayerConeDrop(StaObjectBehavior *obj) {
    f32 max_dist = obj->range_a;
    f32 max_angle = (obj->range_b == 0.0f) ? 0.0f : (OBJECT_BEHAVIOR_DEG_TO_RAD * obj->range_b);
    f32 height_off = obj->range_c;
    const StaVec4f *dir = (gPlayerSession != NULL)
        ? &ObjectBehavior_GetSessionProfile(gPlayerSession)->forward_vec
        : &kUnitZAxisVec4;
    StaUnitController *target = ActorLos_FindNearestUnitInCone(&obj->pos, dir, 0u, max_dist, max_angle, 0.0f);
    StaVec4f aim_pos;
    StaVec4f seg_start;
    StaVec4f seg_end;
    StaVec4f hit_pos;

    if (target != NULL) {
        aim_pos = ObjectBehavior_GetUnitProfile(target)->center_pos;
    } else {
        ObjectBehavior_ComputeLookOffsetPosition(obj, ObjectBehavior_GetPlayerAnchorOrOrigin(), &aim_pos);
    }

    seg_start = *ObjectBehavior_GetPlayerAnchorOrOrigin();
    seg_end = aim_pos;
    seg_end.y += height_off;

    if (ActorLos_TraceSegmentPair(&seg_start, &seg_end, 1u, 0x22u, 0u, &hit_pos) != 0u) {
        ObjectBehavior_ClearFlagBit1(obj);
        ObjectBehavior_ClearOwnerFlagBit2(obj);
    }

    {
        StaMat44 cam_mat;
        StaMat44 yaw_mat;

        obj->pos = seg_end;
        ActorMath_BuildCameraViewMatrix(gPlayerSession, &cam_mat);
        ActorMath_BuildYawMatrixFromDirXZ(&yaw_mat, cam_mat.rows[2].x, cam_mat.rows[2].z);
        obj->local_mat = yaw_mat;
    }
}

void ObjectBehavior_StepHomingVelocity(StaObjectBehavior *obj) {
    const StaVec4f *target_pos = ObjectBehavior_GetPlayerAnchorOrOrigin();
    ObjectBehavior_SteerVelocityToward(obj, target_pos);
}

void ObjectBehavior_InitPlayerHomingWeight(StaObjectBehavior *obj) {
    void *session_raw = gPlayerSession;
    StaUnitController *player_unit = session_raw;

    obj->target_offset.w = ObjectBehavior_ComputeTargetHomingWeight(obj, player_unit);
}

void ObjectBehavior_StepUnitHomingTarget(StaObjectBehavior *obj) {
    u16 target_code = obj->target_equip_code;
    StaUnitController *matched_unit = NULL;
    StaVec4f target_pos;

    if (target_code != 0u) {
        matched_unit = ObjectBehavior_FindUnitByEquipCode(target_code);
    }

    if (matched_unit == NULL || UnitController_IsEquipStateLocked(matched_unit) == 0u) {
        StaMat44 world_mat;
        SpriteFx_BuildWorldMatrix(obj, &world_mat);
        matched_unit = ActorLos_FindTargetInCone(
            &world_mat.rows[3],
            &world_mat.rows[2],
            1u,
            kObjectBehaviorMaxRange,
            HALF_PI,
            HALF_PI
        );
        if (matched_unit != NULL) {
            f32 saved_weight = obj->target_offset.w;
            u32 new_code = UnitController_GetCompositeEquipCode(matched_unit);
            ObjectBehavior_SetTargetEquipCode(obj, new_code);
            obj->target_offset.w = saved_weight;
        }
    }

    if (matched_unit != NULL) {
        const void *tail_raw = UnitController_GetTailBlock6F0(matched_unit);
        memcpy(&target_pos, tail_raw, sizeof(target_pos));
    } else if (obj->target_fallback != 0u) {
        target_pos = obj->target_offset;
        target_pos.w = 1.0f;
    } else {
        return;
    }

    ObjectBehavior_SteerVelocityToward(obj, &target_pos);
}

void ObjectBehavior_InitUnitHomingTarget(StaObjectBehavior *obj) {
    const StaObjectBehaviorOwner *owner = ObjectBehavior_ResolveOwner(obj);
    StaVec4f origin_pos = owner->anchor_pos;
    StaVec4f aim_dir = owner->aim_dir;
    StaUnitController *target;
    f32 homing_weight = 0.0f;
    u32 new_code = 0u;

    obj->target_equip_code = 0u;
    obj->target_fallback = 1u;
    obj->target_pad = 0u;
    origin_pos.w = 1.0f;

    target = ActorLos_FindTargetInCone(&origin_pos, &aim_dir, 1u, kObjectBehaviorMaxRange, HALF_PI, HALF_PI);
    if (target != NULL) {
        homing_weight = ObjectBehavior_ComputeTargetHomingWeight(obj, target);
        new_code = UnitController_GetCompositeEquipCode(target) & 0xFFFFu;
    } else {
        StaMat44 cam_mat;
        sceVu0FMATRIX vu_cam;
        sceVu0FVECTOR vu_param;
        sceVu0FVECTOR vu_out;

        obj->param_pos.w = 1.0f;
        ActorMath_BuildCameraViewMatrix(gPlayerSession, &cam_mat);
        ObjectBehavior_LoadMat(vu_cam, &cam_mat);
        ObjectBehavior_LoadVec(vu_param, &obj->param_pos);
        sceVu0ApplyMatrix(vu_out, vu_cam, vu_param);
        ObjectBehavior_StoreVec(&obj->target_offset, vu_out);
    }

    ObjectBehavior_SetTargetEquipCode(obj, new_code);
    obj->target_offset.w = homing_weight;
}

void ObjectBehavior_GetSubtypeCode(s16 *out_code, u32 behavior_id) {
    u32 idx = behavior_id & 0xFFFFu;
    *out_code = kObjectBehaviorSubtypeTable[idx];
}

u32 ObjectBehavior_DispatchExit(u32 behavior_id, StaObjectBehavior *obj) {
    u32 idx = behavior_id & 0xFFFFu;

    if (idx >= OBJECT_BEHAVIOR_TABLE_COUNT) {
        return 0u;
    }
    if (gObjectBehaviorTable[idx].on_exit != NULL) {
        gObjectBehaviorTable[idx].on_exit(obj);
    } else if (idx < OBJECT_BEHAVIOR_CORE_COUNT && kObjectBehaviorCoreOps[idx].on_exit != NULL) {
        kObjectBehaviorCoreOps[idx].on_exit(obj);
    }
    return 1u;
}

u32 ObjectBehavior_DispatchStep(u32 behavior_id, void *obj) {
    u32 idx = behavior_id & 0xFFFFu;

    if (idx >= OBJECT_BEHAVIOR_TABLE_COUNT) {
        return 0u;
    }
    if (gObjectBehaviorTable[idx].on_step != NULL) {
        gObjectBehaviorTable[idx].on_step(obj);
    } else if (idx < OBJECT_BEHAVIOR_CORE_COUNT && kObjectBehaviorCoreOps[idx].on_step != NULL) {
        kObjectBehaviorCoreOps[idx].on_step(obj);
    }
    return 1u;
}

u32 ObjectBehavior_DispatchInit(u32 behavior_id, void *obj) {
    u32 idx = behavior_id & 0xFFFFu;

    if (idx >= OBJECT_BEHAVIOR_TABLE_COUNT) {
        return 0u;
    }
    if (gObjectBehaviorTable[idx].on_init != NULL) {
        gObjectBehaviorTable[idx].on_init(obj);
    } else if (idx < OBJECT_BEHAVIOR_CORE_COUNT && kObjectBehaviorCoreOps[idx].on_init != NULL) {
        kObjectBehaviorCoreOps[idx].on_init(obj);
    }
    return 1u;
}

void ObjectBehavior_NoopExit(StaObjectBehavior *obj) {
    (void)obj;
}

void ObjectBehavior_NoopStepA(StaObjectBehavior *obj) {
    (void)obj;
}

void ObjectBehavior_NoopStepB(StaObjectBehavior *obj) {
    (void)obj;
}

void ObjectBehavior_ResetTargetOrigin(StaObjectBehavior *obj) {
    obj->target_offset = gWorldZeroVec4;
    obj->target_equip_code = 0u;
    obj->target_fallback = 0u;
    obj->target_pad = 0u;
}

u32 StreamSlot_CalcLzWorkSpace(void *slot) {
    const u8 *slot_bytes = slot;
    const void *lz_raw = slot_bytes + 0x20u;

    return LzStream_CalcWorkSpace(lz_raw);
}

s32 StreamSlot_StepLz(void *slot, u32 step_budget) {
    u8 *slot_bytes = slot;
    void *lz_raw = slot_bytes + 0x20u;

    return LzStream_Step(lz_raw, step_budget);
}

s32 StreamSlot_InitLz(void *slot, void *dst_buf, void *work_buf) {
    u8 *slot_bytes = slot;
    void *lz_raw = slot_bytes + 0x20u;

    return LzStream_Init(lz_raw, dst_buf, work_buf);
}
