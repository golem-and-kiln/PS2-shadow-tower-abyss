/* Ray probe, line-of-sight, portal navigation, and collision queries. */
#include "common.h"
#include "collision/ray_probe.h"
#include "game_protos.h"
#include "globals.h"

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


void RayProbe_LoadVec(f32 * dst, const void *src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

void RayProbe_StoreVec(void *dst, const f32 * src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

static inline u16 RayProbe_ReadU16(const void *base, u32 byte_off) {
    const u8 *bytes = base;
    u16 value_u16 = 0u;
    memcpy(&value_u16, &bytes[byte_off], sizeof(value_u16));
    return value_u16;
}

StaRayProbeUnit *RayProbe_GetUnitView(StaUnitController *unit) {
    void *raw = unit;
    return raw;
}

static inline f32 RayProbe_WrapAnglePi(f32 angle) {
    f32 shifted = kRayProbePi + angle;
    f32 wrap_bias = (shifted < 0.0f) ? kRayProbeTwoPi : 0.0f;
    f32 turns = (f32)(s32)(kRayProbeInvTwoPi * shifted);
    f32 wrapped = (shifted - (kRayProbeTwoPi * turns)) + wrap_bias;
    return wrapped - kRayProbePi;
}

static inline f32 RayProbe_ClampAvoidanceStep(f32 dist) {
    if (dist < 300.0f) {
        dist = 500.0f;
    }
    if (dist > 600.0f) {
        dist = 400.0f;
    }
    return dist;
}

static inline void RayProbe_WritePortalLookTarget(StaUnitController *unit, StaRayProbeUnit *probe) {
    u32 type_id = UnitController_GetConfigTypeId(unit);
    void *payload = UnitController_GetConfigPayload(unit);
    UnitController_CopyAuxPositionVec(unit, &probe->vec_620);
    if (type_id != 0u) {
        const StaVec4f *extra_pos = UnitController_GetExtraBlockPtr(unit);
        u32 portal_id = NavPortal_FindStepPortal(type_id, payload, extra_pos) & 0xFFu;
        if (portal_id != 0xFFu) {
            StaVec4f *portal_vec = NavPortal_GetPortalCenter(type_id, portal_id);
            sceVu0FVECTOR portal_local;
            sceVu0FVECTOR out_vec;

            RayProbe_LoadVec(portal_local, portal_vec);
            sceVu0AddVector(out_vec, portal_local, payload);
            RayProbe_StoreVec(&probe->vec_620, out_vec);
        }
    }
}

static inline void RayProbe_ApplyLookCaseCommon(StaUnitController *unit, StaRayProbeUnit *probe, u32 look_case) {
    switch (look_case) {
        case 1u:
            ActorAiOps_CopyPlayerPoseVector(&probe->vec_630);
            break;
        case 2u:
            UnitController_CopyExtraVec20(unit, &probe->vec_630);
            break;
        case 3u: {
            sceVu0FVECTOR focus_vec;
            sceVu0FVECTOR extra_pos;
            sceVu0FVECTOR diff_vec;
            StaVec4f diff_sta;

            RayProbe_LoadVec(focus_vec, ActorAiOps_GetUpdatedFocusPoint());
            RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
            sceVu0SubVector(diff_vec, focus_vec, extra_pos);
            diff_vec[1] = 0.0f;
            RayProbe_StoreVec(&diff_sta, diff_vec);
            probe->vec_630.y = UnitController_ComputeVecYawAngle(&diff_sta);
            break;
        }
        case 4u: {
            sceVu0FVECTOR extra_pos;
            sceVu0FVECTOR focus_vec;
            sceVu0FVECTOR diff_vec;
            StaVec4f diff_sta;

            RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
            RayProbe_LoadVec(focus_vec, ActorAiOps_GetUpdatedFocusPoint());
            sceVu0SubVector(diff_vec, extra_pos, focus_vec);
            diff_vec[1] = 0.0f;
            RayProbe_StoreVec(&diff_sta, diff_vec);
            probe->vec_630.y = UnitController_ComputeVecYawAngle(&diff_sta);
            break;
        }
        case 6u:
            UnitController_CopySecondaryPositionVec(unit, &probe->vec_630);
            break;
        case 7u:
            UnitController_CopySecondaryVecB(unit, &probe->vec_630);
            break;
        default:
            break;
    }
}

u32 RayProbe_UpdateYawAndDetectRange(StaUnitController *unit, f32 dt_sec) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    f32 angle_rate = UnitController_GetStatsAngleRadians(unit);
    f32 turn_scale = 0.0f;
    sceVu0FVECTOR delta_vec;
    sceVu0FVECTOR extra_pos;
    sceVu0FVECTOR src_vec;
    f32 raw_yaw;
    f32 target_yaw;
    f32 cur_yaw;
    f32 delta_yaw;
    f32 max_turn;
    f32 yaw_step;
    f32 *extra_floats;
    f32 dist;

    switch (probe->turn_mode) {
        case 0u:
            turn_scale = 0.0f;
            break;
        case 1u:
            turn_scale = 0.5f;
            break;
        case 2u:
            turn_scale = 1.0f;
            break;
        case 3u:
            turn_scale = 1.5f;
            break;
        default:
            break;
    }

    RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
    if (((probe->control_flags_e >> 6) & 1u) != 0u && CharLoader_CheckDamageEffectActive(unit) != 0u) {
        RayProbe_LoadVec(src_vec, &probe->vec_680);
    } else {
        RayProbe_LoadVec(src_vec, &probe->vec_640);
    }
    sceVu0SubVector(delta_vec, src_vec, extra_pos);

    if (UnitController_GetControlDFlagBit1(unit) != 0u) {
        sceVu0FVECTOR vec_6a0;
        RayProbe_LoadVec(vec_6a0, &probe->vec_6a0);
        if (sceVu0InnerProduct(vec_6a0, vec_6a0) > 0.1f) {
            sceVu0FVECTOR norm_delta;
            sceVu0FVECTOR norm_6a0;
            sceVu0FVECTOR blended;
            StaVec4f blended_sta;

            sceVu0Normalize(norm_delta, delta_vec);
            sceVu0Normalize(norm_6a0, vec_6a0);
            sceVu0InterVector(blended, norm_delta, norm_6a0, 0.7f);
            RayProbe_StoreVec(&blended_sta, blended);
            raw_yaw = UnitController_ComputeVecYawAngle(&blended_sta);
        } else {
            StaVec4f delta_sta;
            RayProbe_StoreVec(&delta_sta, delta_vec);
            raw_yaw = UnitController_ComputeVecYawAngle(&delta_sta);
        }
    } else {
        StaVec4f delta_sta;
        RayProbe_StoreVec(&delta_sta, delta_vec);
        raw_yaw = UnitController_ComputeVecYawAngle(&delta_sta);
    }

    target_yaw = RayProbe_WrapAnglePi(raw_yaw);
    extra_floats = UnitController_GetExtraPayload(unit);
    cur_yaw = RayProbe_WrapAnglePi(extra_floats[1]);
    delta_yaw = target_yaw - cur_yaw;

    if (delta_yaw > kRayProbePi) {
        delta_yaw -= kRayProbeTwoPi;
    }
    if (delta_yaw < -kRayProbePi) {
        delta_yaw += kRayProbeTwoPi;
    }

    max_turn = turn_scale * angle_rate * dt_sec;
    if (delta_yaw > max_turn) {
        delta_yaw = max_turn;
    }
    if (delta_yaw < -max_turn) {
        delta_yaw = -max_turn;
    }

    yaw_step = RayProbe_WrapAnglePi(delta_yaw);
    extra_floats = UnitController_GetExtraPayload(unit);
    extra_floats[1] += yaw_step;

    if (probe->active_portal_id == 0xFFu) {
        delta_vec[1] = 0.0f;
        dist = sqrtf(sceVu0InnerProduct(delta_vec, delta_vec));
        if (dist < 100.0f) {
            return 2u;
        }
        if (dist < 300.0f) {
            return 1u;
        }
        return 0u;
    }

    {
        u32 type_id = UnitController_GetConfigTypeId(unit);
        void *payload = UnitController_GetConfigPayload(unit);
        const StaVec4f *pos_ptr = UnitController_GetExtraBlockPtr(unit);

        if ((NavPortal_IsPointInsidePortal(type_id, payload, pos_ptr, probe->active_portal_id) & 0xFFu) != 0u) {
            return 2u;
        }
    }
    return 0u;
}

void RayProbe_StepAvoidanceOffset(StaUnitController *unit, StaVec4f *pos, const StaVec4f *target_vec) {
    sceVu0FVECTOR pos_vec;
    sceVu0FVECTOR extra_pos;
    sceVu0FVECTOR diff_vec;
    sceVu0FVECTOR fwd_vec;
    sceVu0FVECTOR side_vec;
    f32 *extra_floats;
    f32 dist;
    f32 dot;
    u8 dir_mode;

    RayProbe_LoadVec(pos_vec, pos);
    RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
    sceVu0SubVector(diff_vec, pos_vec, extra_pos);
    diff_vec[1] = 0.0f;
    dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));

    extra_floats = UnitController_GetExtraPayload(unit);
    if (dist == 0.0f && (target_vec->y - extra_floats[1]) == 0.0f) {
        return;
    }
    if (dist != 0.0f) {
        diff_vec[0] /= dist;
        diff_vec[1] /= dist;
        diff_vec[2] /= dist;
    }

    {
        StaVec4f fwd_sta;
        UnitController_GetForwardVec(unit, &fwd_sta);
        RayProbe_LoadVec(fwd_vec, &fwd_sta);
        (void)fwd_vec;
    }

    dir_mode = gRayProbeAvoidDirMode;
    side_vec[0] = 0.0f;
    side_vec[1] = 0.0f;
    side_vec[2] = 0.0f;
    side_vec[3] = 0.0f;
    if (dir_mode == 0u) {
        side_vec[0] = sinf(target_vec->y);
        side_vec[1] = 0.0f;
        side_vec[2] = cosf(target_vec->y);
    } else if (dir_mode == 1u) {
        side_vec[0] = -sinf(target_vec->y);
        side_vec[1] = 0.0f;
        side_vec[2] = -cosf(target_vec->y);
    } else if (dir_mode == 2u) {
        side_vec[0] = cosf(target_vec->y);
        side_vec[1] = 0.0f;
        side_vec[2] = -sinf(target_vec->y);
    } else if (dir_mode == 3u) {
        side_vec[0] = -cosf(target_vec->y);
        side_vec[1] = 0.0f;
        side_vec[2] = sinf(target_vec->y);
    }

    dot = sceVu0InnerProduct(side_vec, diff_vec);
    if (dot < -kRayProbeCos45) {
        f32 orig_x = side_vec[0];
        f32 rot_dot;

        side_vec[0] = -side_vec[2];
        side_vec[1] = 0.0f;
        side_vec[2] = orig_x;
        rot_dot = sceVu0InnerProduct(side_vec, diff_vec);
        dist = RayProbe_ClampAvoidanceStep(dist);
        if (rot_dot < 0.0f) {
            pos->x += side_vec[0] * dist;
            pos->z += side_vec[2] * dist;
        } else {
            pos->x -= side_vec[0] * dist;
            pos->z -= side_vec[2] * dist;
        }
    } else if (dot < kRayProbeCos45) {
        dist = RayProbe_ClampAvoidanceStep(dist);
        pos->x -= side_vec[0] * dist;
        pos->z -= side_vec[2] * dist;
    }
}

u32 RayProbe_UpdateMoveTarget(StaUnitController *unit) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    StaVec4f move_target = probe->vec_620;
    StaVec4f look_target = probe->vec_630;
    sceVu0FVECTOR diff_vec;
    sceVu0FVECTOR extra_pos;
    u32 type_id;
    void *payload;
    f32 dist;

    switch (probe->move_mode) {
        case 0u:
            UnitController_CopyExtraVec20(unit, &look_target);
            break;
        case 1u:
            RayProbe_StepAvoidanceOffset(unit, &move_target, &look_target);
            break;
        case 2u: {
            f32 *extra_floats = UnitController_GetExtraPayload(unit);
            f32 angle = 0.17453292f + extra_floats[1];
            f32 shifted_angle = angle - kRayProbePi;

            move_target.x = 200.0f * sinf(shifted_angle);
            move_target.z = 200.0f * cosf(shifted_angle);
            look_target.y = RayProbe_WrapAnglePi(angle);
            break;
        }
        case 3u: {
            sceVu0FVECTOR move_vec;
            f32 len;

            RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
            RayProbe_LoadVec(move_vec, &move_target);
            sceVu0SubVector(diff_vec, move_vec, extra_pos);
            diff_vec[1] = 0.0f;
            len = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
            diff_vec[0] = (diff_vec[0] / len) * 8.0f;
            diff_vec[1] = (diff_vec[1] / len) * 8.0f;
            diff_vec[2] = (diff_vec[2] / len) * 8.0f;
            RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
            sceVu0SubVector(move_vec, extra_pos, diff_vec);
            RayProbe_StoreVec(&move_target, move_vec);
            break;
        }
        default:
            break;
    }

    type_id = UnitController_GetConfigTypeId(unit);
    payload = UnitController_GetConfigPayload(unit);
    if (type_id != 0u) {
        const StaVec4f *pos_ptr = UnitController_GetExtraBlockPtr(unit);
        u32 portal_a = NavPortal_FindPortalForPoint(type_id, payload, pos_ptr) & 0xFFu;
        u32 portal_b = NavPortal_FindPortalForPoint(type_id, payload, &move_target) & 0xFFu;

        if (portal_a != 0xFFu && portal_b != 0xFFu && portal_a != portal_b) {
            u32 next_portal = NavPortal_GetNextPortalHop(type_id, portal_a, portal_b) & 0xFFu;
            const StaVec4f *cur_pos = UnitController_GetExtraBlockPtr(unit);

            if (NavPortal_CheckPortalTransition(type_id, payload, cur_pos, portal_a, next_portal) == 0u) {
                next_portal = portal_a;
            }
            if (next_portal == portal_b) {
                next_portal = 0xFFu;
            }
            if (next_portal != 0xFFu) {
                StaVec4f *portal_vec = NavPortal_GetPortalCenter(type_id, next_portal);
                if (portal_vec != NULL) {
                    sceVu0FVECTOR out_target;
                    sceVu0FVECTOR portal_local;

                    RayProbe_LoadVec(portal_local, portal_vec);
                    sceVu0AddVector(out_target, portal_local, payload);
                    RayProbe_StoreVec(&move_target, out_target);
                }
            }
            probe->active_portal_id = (u8)next_portal;
        } else {
            probe->active_portal_id = 0xFFu;
        }
    } else {
        probe->active_portal_id = 0xFFu;
    }

    probe->vec_640 = move_target;
    probe->vec_650 = look_target;

    {
        sceVu0FVECTOR target_vec;
        RayProbe_LoadVec(extra_pos, UnitController_GetExtraBlockPtr(unit));
        RayProbe_LoadVec(target_vec, &probe->vec_620);
        sceVu0SubVector(diff_vec, target_vec, extra_pos);
        diff_vec[1] = 0.0f;
        dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
    }

    if (dist < 100.0f) {
        return 2u;
    }
    if (dist < 300.0f) {
        return 1u;
    }
    return 0u;
}

void RayProbe_SelectMoveAndLookState(StaUnitController *unit, u32 flags) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    f32 offset_x = 0.0f;
    f32 offset_z = 0.0f;
    f32 target_yaw = 0.0f;
    u32 packed = CharLoader_QueryStateFlag2024(unit, flags, &offset_x, &offset_z, &target_yaw);
    u32 move_case = packed & 0xFFu;
    u32 look_case = (packed >> 8) & 0xFFu;
    StaVec4f dir_vec;

    switch (move_case) {
        case 0u: {
            void *payload;
            UnitController_CopyExtraPosition(unit, &probe->vec_620);
            payload = UnitController_GetConfigPayload(unit);
            probe->vec_620.x = offset_x;
            probe->vec_620.z = offset_z;
            if (payload != NULL) {
                const f32 *payload_floats = payload;
                probe->vec_620.x += payload_floats[0];
                probe->vec_620.z += payload_floats[2];
            }
            break;
        }
        case 1u:
            ActorAiOps_UpdateFocusPoint(&probe->vec_620);
            break;
        case 2u:
            UnitController_CopyExtraPosition(unit, &probe->vec_620);
            break;
        case 3u:
            ActorAiOps_UpdateFocusPoint(&probe->vec_620);
            probe->vec_620.x += offset_x;
            probe->vec_620.z += offset_z;
            break;
        case 4u:
            UnitController_CopyExtraPosition(unit, &probe->vec_620);
            probe->vec_620.x += offset_x;
            probe->vec_620.z += offset_z;
            break;
        case 5u:
            ActorAiOps_UpdateFocusPoint(&probe->vec_620);
            ActorAiOps_GetPlayerForwardVector(&dir_vec);
            probe->vec_620.x += dir_vec.x * offset_x;
            probe->vec_620.z += dir_vec.z * offset_x;
            ActorAiOps_GetPlayerRightVector(&dir_vec);
            probe->vec_620.x += dir_vec.x * offset_z;
            probe->vec_620.z += dir_vec.z * offset_z;
            break;
        case 6u:
            UnitController_CopyExtraPosition(unit, &probe->vec_620);
            UnitController_GetForwardVec(unit, &dir_vec);
            probe->vec_620.x += dir_vec.x * offset_x;
            probe->vec_620.z += dir_vec.z * offset_x;
            UnitController_GetRightVec(unit, &dir_vec);
            probe->vec_620.x += dir_vec.x * offset_z;
            probe->vec_620.z += dir_vec.z * offset_z;
            break;
        case 8u:
            UnitController_CopyAuxPositionVec(unit, &probe->vec_620);
            break;
        case 9u:
            UnitController_CopyAuxPositionVec(unit, &probe->vec_620);
            probe->vec_620.x += offset_x;
            probe->vec_620.z += offset_z;
            break;
        case 10u:
            UnitController_CopyAuxPositionVec(unit, &probe->vec_620);
            UnitController_GetForwardVec(unit, &dir_vec);
            probe->vec_620.x += dir_vec.x * offset_x;
            probe->vec_620.z += dir_vec.z * offset_x;
            UnitController_GetRightVec(unit, &dir_vec);
            probe->vec_620.x += dir_vec.x * offset_z;
            probe->vec_620.z += dir_vec.z * offset_z;
            break;
        case 11u:
            UnitController_CopySecondaryVecA(unit, &probe->vec_620);
            break;
        case 12u:
            RayProbe_WritePortalLookTarget(unit, probe);
            break;
        default:
            break;
    }

    if (look_case == 0u) {
        UnitController_CopyExtraVec20(unit, &probe->vec_630);
        probe->vec_630.y = target_yaw;
    } else {
        RayProbe_ApplyLookCaseCommon(unit, probe, look_case);
    }
}

void RayProbe_SelectAltMoveAndLookState(StaUnitController *unit, u32 flags) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    f32 offset_x = 0.0f;
    f32 offset_z = 0.0f;
    f32 target_yaw = 0.0f;
    u32 packed = CharLoader_QueryStateFlag2013(unit, flags, &offset_x, &offset_z, &target_yaw);
    u32 move_case = packed & 0xFFu;
    u32 look_case = (packed >> 8) & 0xFFu;

    (void)offset_x;
    (void)offset_z;
    (void)target_yaw;

    switch (move_case) {
        case 1u:
            ActorAiOps_UpdateFocusPoint(&probe->vec_620);
            break;
        case 2u:
            UnitController_CopyExtraPosition(unit, &probe->vec_620);
            break;
        case 8u:
            UnitController_CopyAuxPositionVec(unit, &probe->vec_620);
            break;
        case 11u:
            UnitController_CopySecondaryVecA(unit, &probe->vec_620);
            break;
        case 12u:
            RayProbe_WritePortalLookTarget(unit, probe);
            break;
        default:
            break;
    }

    RayProbe_ApplyLookCaseCommon(unit, probe, look_case);
}

u32 RayProbe_DetectTargetInConeOrChannel(StaUnitController *unit, f32 *out_dist, f32 *out_dot, f32 *out_abs_dy) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    u32 param_d = UnitController_GetStateParamD(unit) & 0xFFu;
    StaUnitController *matched_unit = NULL;
    s32 iter_cursor;

    if (param_d == 0u) {
        return RayProbe_CheckPlayerLineOfSight(unit, out_dist, out_dot, out_abs_dy);
    }

    UnitController_SetControlFFlagBit4(unit, 0u);
    if (param_d == 1u) {
        u32 comp_code = UnitController_GetCompositeEquipCode(unit) & 0xFFFFu;
        u16 target_codes[4];
        StaUnitController *cand;

        memcpy(target_codes, kRayProbeDefaultEquipCodes, sizeof(target_codes));
        if (comp_code == 0x1079u) {
            target_codes[0] = 0x1078u;
        } else if (comp_code == 0x1078u) {
            target_codes[0] = (u16)comp_code;
        } else if (comp_code == 0x106Du) {
            target_codes[0] = 0x106Bu;
            target_codes[1] = 0x106Au;
            target_codes[2] = 0x1069u;
            target_codes[3] = 0x1068u;
        } else if (comp_code == 0x106Cu) {
            target_codes[0] = 0x106Bu;
            target_codes[1] = 0x1068u;
            target_codes[2] = 0x1069u;
            target_codes[3] = 0x106Au;
        } else if (comp_code == 0x106Bu || comp_code == 0x106Au) {
            target_codes[0] = 0x106Du;
            target_codes[1] = 0x106Cu;
        } else if (comp_code == 0x1069u || comp_code == 0x1068u) {
            target_codes[0] = 0x106Cu;
            target_codes[1] = 0x106Du;
        }

        iter_cursor = 0;
        cand = UnitRegistry_NextActiveUnit(&iter_cursor);
        while (cand != NULL) {
            const void *cand_raw = cand;
            const StaItemDescriptor *cand_desc = cand_raw;

            if (ItemDescriptor_IsEmpty(cand_desc) == 0 && UnitController_GetSheetFlag(cand) == 0u) {
                u32 cand_code = UnitController_GetCompositeEquipCode(cand) & 0xFFFFu;
                u32 idx;

                for (idx = 0u; idx < 4u; ++idx) {
                    if (cand_code == (u32)target_codes[idx]) {
                        UnitController_CopyExtraPosition(cand, &probe->vec_680);
                        matched_unit = cand;
                        UnitController_CopyExtraVec20(cand, &probe->vec_690);
                        break;
                    }
                }
            }
            if (matched_unit != NULL) {
                break;
            }
            cand = UnitRegistry_NextActiveUnit(&iter_cursor);
        }
    } else if (param_d == 2u) {
        f32 best_dist_sq = 1000000.0f;
        StaUnitController *cand;

        iter_cursor = 0;
        cand = UnitRegistry_NextActiveUnit(&iter_cursor);
        while (cand != NULL) {
            const void *cand_raw = cand;
            const StaItemDescriptor *cand_desc = cand_raw;

            if (ItemDescriptor_IsEmpty(cand_desc) == 0 && UnitController_GetSheetFlag(cand) == 0u) {
                u32 category = ItemDescriptor_GetCategory(cand_desc) & 0xFFu;
                if (category >= 0x33u && category <= 0x35u) {
                    s8 param_a = (s8)(UnitController_GetStateParamA(cand) & 0xFF);
                    if (param_a == 15) {
                        sceVu0FVECTOR cand_pos;
                        sceVu0FVECTOR unit_pos;
                        sceVu0FVECTOR diff_vec;
                        f32 dist_sq;

                        RayProbe_LoadVec(cand_pos, UnitController_GetExtraBlockPtr(cand));
                        RayProbe_LoadVec(unit_pos, UnitController_GetExtraBlockPtr(unit));
                        sceVu0SubVector(diff_vec, cand_pos, unit_pos);
                        dist_sq = sceVu0InnerProduct(diff_vec, diff_vec);
                        if (dist_sq < best_dist_sq) {
                            best_dist_sq = dist_sq;
                            UnitController_CopyExtraPosition(cand, &probe->vec_680);
                            matched_unit = cand;
                            UnitController_CopyExtraVec20(cand, &probe->vec_690);
                        }
                    }
                }
            }
            cand = UnitRegistry_NextActiveUnit(&iter_cursor);
        }
    }

    if (matched_unit == NULL) {
        return RayProbe_CheckPlayerLineOfSight(unit, out_dist, out_dot, out_abs_dy);
    }

    {
        sceVu0FVECTOR found_pos;
        sceVu0FVECTOR unit_pos;
        sceVu0FVECTOR diff_vec;
        sceVu0FVECTOR fwd_vec;
        StaVec4f fwd_sta;
        f32 abs_dy;
        f32 horiz_dist;
        f32 dot_fwd;

        RayProbe_LoadVec(found_pos, UnitController_GetExtraBlockPtr(matched_unit));
        RayProbe_LoadVec(unit_pos, UnitController_GetExtraBlockPtr(unit));
        sceVu0SubVector(diff_vec, found_pos, unit_pos);
        abs_dy = diff_vec[1];
        if (abs_dy < 0.0f) {
            abs_dy = -abs_dy;
        }
        diff_vec[1] = 0.0f;
        horiz_dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
        if (horiz_dist > 0.0f) {
            diff_vec[0] /= horiz_dist;
            diff_vec[1] /= horiz_dist;
            diff_vec[2] /= horiz_dist;
        }
        UnitController_GetForwardVec(unit, &fwd_sta);
        RayProbe_LoadVec(fwd_vec, &fwd_sta);
        dot_fwd = sceVu0InnerProduct(diff_vec, fwd_vec);
        if (out_dist != NULL) {
            *out_dist = horiz_dist;
        }
        if (out_dot != NULL) {
            *out_dot = dot_fwd;
        }
        if (out_abs_dy != NULL) {
            *out_abs_dy = abs_dy;
        }
    }

    if (param_d == 1u) {
        const StaVec4f *unit_pos = UnitController_GetExtraBlockPtr(unit);
        const StaVec4f *focus_pos = ActorAiOps_GetUpdatedFocusPoint();
        f32 delta_y = unit_pos->y - focus_pos->y;
        if (delta_y < -500.0f || delta_y > 500.0f) {
            return 0u;
        }
    }
    return 1u;
}

u32 RayProbe_CheckPlayerLineOfSight(StaUnitController *unit, f32 *out_dist, f32 *out_dot, f32 *out_abs_dy) {
    StaRayProbeUnit *probe = RayProbe_GetUnitView(unit);
    StaEquipInitFovData *fov = UnitController_GetFovData(unit);
    f32 scale_a = 0.0f;
    f32 scale_b = 0.0f;
    f32 scale_c = 0.0f;
    f32 scale_d = 0.0f;
    f32 scale_e = 0.0f;
    sceVu0FVECTOR focus_pos;
    sceVu0FVECTOR unit_pos;
    sceVu0FVECTOR diff_vec;
    sceVu0FVECTOR fwd_vec;
    StaVec4f fwd_sta;
    f32 abs_dy;
    f32 dist_3d;
    f32 horiz_dist;
    f32 dot_fwd;
    u32 hit = 0u;

    UnitController_SetControlFFlagBit4(unit, 1u);
    CharLoader_QueryStateFlag2011(unit, &scale_a, &scale_b, &scale_c, &scale_d, &scale_e);

    RayProbe_LoadVec(focus_pos, ActorAiOps_GetUpdatedFocusPoint());
    RayProbe_LoadVec(unit_pos, UnitController_GetExtraBlockPtr(unit));
    sceVu0SubVector(diff_vec, focus_pos, unit_pos);
    dist_3d = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
    abs_dy = diff_vec[1];
    if (abs_dy < 0.0f) {
        abs_dy = -abs_dy;
    }
    diff_vec[1] = 0.0f;
    horiz_dist = sqrtf(sceVu0InnerProduct(diff_vec, diff_vec));
    if (horiz_dist > 0.0f) {
        diff_vec[0] /= horiz_dist;
        diff_vec[1] /= horiz_dist;
        diff_vec[2] /= horiz_dist;
    }

    UnitController_GetForwardVec(unit, &fwd_sta);
    RayProbe_LoadVec(fwd_vec, &fwd_sta);
    dot_fwd = sceVu0InnerProduct(diff_vec, fwd_vec);

    if (dist_3d < ((f32)RayProbe_ReadU16(fov, 0x14u) * scale_e)) {
        hit = 1u;
    }
    if (hit == 0u) {
        if (PlayerState_IsControlFlagA0Set() != 0u ||
            PlayerState_IsControlFlagB4Set() != 0u ||
            ActorAiOps_IsPlayerSheetFlag5Set() != 0u) {
            if (dist_3d < ((f32)RayProbe_ReadU16(fov, 0x08u) * scale_b)) {
                hit = 1u;
            }
        }
    }
    if (hit == 0u && UnitController_GetControlFlagDBit2(unit) != 0u) {
        f32 max_horiz = (f32)RayProbe_ReadU16(fov, 0x00u) * scale_a;
        f32 max_dy = (f32)RayProbe_ReadU16(fov, 0x04u);
        f32 half_fov_rad = (kRayProbePi * (f32)RayProbe_ReadU16(fov, 0x02u)) / 180.0f;

        if (horiz_dist < max_horiz && abs_dy < max_dy && dot_fwd > cosf(half_fov_rad)) {
            StaRayProbeSegment ray_seg;
            StaRayProbeHitResult ray_hit;

            ray_seg.end_pos = *UnitController_GetExtraBlockPtr(unit);
            ray_seg.end_pos.y -= 100.0f;
            ray_seg.end_pos.w = 1.0f;
            ray_seg.start_pos = *ActorAiOps_GetUpdatedFocusPoint();
            ray_seg.start_pos.y -= 100.0f;
            ray_seg.start_pos.w = 1.0f;
            memset(&ray_hit, 0, sizeof(ray_hit));

            if (gChannelRegistry.primary_slot != NULL) {
                CollisionQuery_CheckChannelHit(*gChannelRegistry.primary_slot, &ray_hit, &ray_seg.end_pos, 6, 7u);
            }
            if (ray_hit.hit_flag == 0u && gChannelRegistry.secondary_slot != NULL) {
                CollisionQuery_CheckChannelHit(*gChannelRegistry.secondary_slot, &ray_hit, &ray_seg.end_pos, 6, 7u);
            }
            if (ray_hit.hit_flag == 0u) {
                hit = 1u;
            }
        }
    }

    if (out_dist != NULL) {
        *out_dist = horiz_dist;
    }
    if (out_dot != NULL) {
        *out_dot = dot_fwd;
    }
    if (out_abs_dy != NULL) {
        *out_abs_dy = abs_dy;
    }
    if (UnitController_GetControlFlagDBit4(unit) != 0u) {
        hit = 0u;
    }
    ActorAiOps_UpdateFocusPoint(&probe->vec_680);
    ActorAiOps_CopyPlayerPoseVector(&probe->vec_690);
    return hit & 0xFFu;
}

void RayProbe_DispatchStatusProbe(StaUnitController *unit, u32 mode, u8 *out_a, u8 *out_b, u8 *out_c, u8 *out_d) {
    u32 masked_mode = mode & 0xFFu;

    *out_a = 0u;
    *out_b = 0u;
    *out_c = 0u;
    *out_d = 0u;

    if (masked_mode == 1u) {
        StatusProbe_AnalyzePairA(unit, mode, out_a, out_b, out_c, out_d);
    } else if (masked_mode == 0u) {
        StatusProbe_AnalyzePairB(unit, mode, out_a, out_b, out_c, out_d);
    }
}
