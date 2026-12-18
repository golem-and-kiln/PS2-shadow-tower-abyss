/* Mesh intersection, segment/capsule/triangle sweeps, GfxPool allocators, GS setup, and sphere culling. */
#include "common.h"
#include "collision/mesh_intersect.h"
#include "game_protos.h"
#include "globals.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#define MESH_SUBDIV_BRANCH_LEFT  1
#define MESH_SUBDIV_BRANCH_RIGHT 2
#define MESH_SUBDIV_BRANCH_BOTH  3

static inline void MeshIntersect_LoadVec(sceVu0FVECTOR dst, const void *src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

static inline void MeshIntersect_StoreVec(void *dst, const sceVu0FVECTOR src) {
    memcpy(dst, src, sizeof(StaVec4f));
}

static inline void MeshIntersect_LoadMat(sceVu0FMATRIX dst, const void *src) {
    memcpy(dst, src, sizeof(StaMat44));
}

static inline const void *MeshIntersect_OffsetConst(const void *base, u32 byte_offset) {
    const u8 *bytes = base;
    return bytes + byte_offset;
}

static inline void *MeshIntersect_OffsetMut(void *base, u32 byte_offset) {
    u8 *bytes = base;
    return bytes + byte_offset;
}

static inline StaMeshSweepCapsule *MeshIntersect_CapsuleMut(void *raw) {
    return raw;
}

static inline const StaMeshSweepCapsule *MeshIntersect_CapsuleConst(const void *raw) {
    return raw;
}

static inline StaMeshSlotSweepHit *MeshIntersect_SlotHitMut(void *raw) {
    return raw;
}

static inline StaMeshModelSweepHit *MeshIntersect_ModelHitMut(void *raw) {
    return raw;
}

static inline StaMeshClosestResult *MeshIntersect_ClosestMut(void *raw) {
    return raw;
}

static inline const StaMeshSweepPair *MeshIntersect_SweepPairConst(const void *raw) {
    return raw;
}

static inline const StaMeshHitPair *MeshIntersect_HitPairConst(const void *raw) {
    return raw;
}

static inline const StaMeshModelEntry *MeshIntersect_ModelEntryConst(const void *raw) {
    return raw;
}

static inline StaMeshTriHeader *MeshIntersect_TriHeaderMut(void *raw) {
    return raw;
}

static inline const StaMeshTriHeader *MeshIntersect_TriHeaderConst(const void *raw) {
    return raw;
}

static inline const StaMeshVisActor *MeshIntersect_VisActorConst(const void *raw) {
    return raw;
}

static inline StaGfxPoolSlot *MeshIntersect_GfxPoolMut(void *raw) {
    return raw;
}

static inline void MeshIntersect_BuildCapsulePair(void *out_capsule, const StaVec4f *pos_a, const StaVec4f *pos_b) {
    StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleMut(out_capsule);
    const void *raw_a = pos_a;
    const void *raw_b = pos_b;
    const StaMeshSweepCapsule *seg_a = MeshIntersect_CapsuleConst(raw_a);
    const StaMeshSweepCapsule *seg_b = MeshIntersect_CapsuleConst(raw_b);
    sceVu0FVECTOR pos_vec_a;
    sceVu0FVECTOR pos_vec_b;
    sceVu0FVECTOR dir_vec_a;
    sceVu0FVECTOR dir_vec_b;
    sceVu0FVECTOR half_delta;
    sceVu0FVECTOR start_mid;
    sceVu0FVECTOR end_a;
    sceVu0FVECTOR end_b;
    sceVu0FVECTOR end_mid;
    sceVu0FVECTOR sweep_dir;
    StaVec4f start_v4;
    StaVec4f end_v4;
    f32 sweep_len;

    MeshIntersect_LoadVec(pos_vec_a, seg_a->pos);
    MeshIntersect_LoadVec(pos_vec_b, seg_b->pos);
    MeshIntersect_LoadVec(dir_vec_a, seg_a->dir);
    MeshIntersect_LoadVec(dir_vec_b, seg_b->dir);

    sceVu0SubVector(half_delta, pos_vec_b, pos_vec_a);
    sceVu0ScaleVector(half_delta, half_delta, 0.5f);
    sceVu0AddVector(start_mid, pos_vec_a, half_delta);
    MeshIntersect_StoreVec(capsule->pos, start_mid);

    sceVu0ScaleVector(end_a, dir_vec_a, seg_a->len);
    sceVu0AddVector(end_a, end_a, pos_vec_a);
    sceVu0ScaleVector(end_b, dir_vec_b, seg_b->len);
    sceVu0AddVector(end_b, end_b, pos_vec_b);

    sceVu0SubVector(half_delta, end_b, end_a);
    sceVu0ScaleVector(half_delta, half_delta, 0.5f);
    sceVu0AddVector(end_mid, end_a, half_delta);

    MeshIntersect_StoreVec(&end_v4, end_mid);
    MeshIntersect_StoreVec(&start_v4, start_mid);
    sweep_len = Particle_Distance3D(&end_v4, &start_v4);

    sceVu0SubVector(sweep_dir, end_mid, start_mid);
    sceVu0Normalize(sweep_dir, sweep_dir);
    MeshIntersect_StoreVec(capsule->dir, sweep_dir);
    capsule->len = sweep_len;
    capsule->radius = 1.2f * seg_b->radius;
}

/* 0x00150020 */
void MeshIntersect_BuildSweepCapsule(void *out_capsule, const StaVec4f *pos_a, const StaVec4f *pos_b) {
    MeshIntersect_BuildCapsulePair(out_capsule, pos_a, pos_b);
}

/* 0x00150160 */
void MeshIntersect_BuildSwingCapsule(void *out_capsule, const StaVec4f *pos_a, const StaVec4f *pos_b) {
    MeshIntersect_BuildCapsulePair(out_capsule, pos_a, pos_b);
}

/* 0x001502A0 */
void Collision_ComputeRayBounds(void *out_bounds, const StaVec4f *start, const StaVec4f *end, f32 radius) {
    StaMeshSweepCapsule *bounds = MeshIntersect_CapsuleMut(out_bounds);
    sceVu0FVECTOR vec_start;
    sceVu0FVECTOR vec_end;
    sceVu0FVECTOR diff;
    f32 length;

    MeshIntersect_LoadVec(vec_start, start);
    MeshIntersect_LoadVec(vec_end, end);
    MeshIntersect_StoreVec(bounds->pos, vec_start);

    sceVu0SubVector(diff, vec_end, vec_start);
    length = sqrtf(sceVu0InnerProduct(diff, diff));
    sceVu0ScaleVector(diff, diff, 1.0f / length);

    MeshIntersect_StoreVec(bounds->dir, diff);
    bounds->radius = radius;
    bounds->len = length;
}

static void MeshIntersect_BuildMidCapsule(StaMeshSweepCapsule *out_mid, const StaMeshSweepCapsule *cap_a, const StaMeshSweepCapsule *cap_b) {
    sceVu0FVECTOR pos_sum;
    sceVu0FVECTOR dir_sum;
    sceVu0FVECTOR pos_a;
    sceVu0FVECTOR pos_b;
    sceVu0FVECTOR dir_a;
    sceVu0FVECTOR dir_b;

    MeshIntersect_LoadVec(pos_a, cap_a->pos);
    MeshIntersect_LoadVec(pos_b, cap_b->pos);
    MeshIntersect_LoadVec(dir_a, cap_a->dir);
    MeshIntersect_LoadVec(dir_b, cap_b->dir);

    sceVu0AddVector(pos_sum, pos_a, pos_b);
    sceVu0ScaleVector(pos_sum, pos_sum, 0.5f);
    MeshIntersect_StoreVec(out_mid->pos, pos_sum);
    out_mid->radius = cap_a->radius;

    sceVu0AddVector(dir_sum, dir_a, dir_b);
    sceVu0Normalize(dir_sum, dir_sum);
    MeshIntersect_StoreVec(out_mid->dir, dir_sum);
    out_mid->len = 0.5f * (cap_a->len + cap_b->len);
}

/* 0x00150350 */
s32 MeshIntersect_SweepSegmentPair(void *out_result, const void *pair_a, const void *pair_b, f32 t_min, f32 t_max, f32 step_t) {
    StaMeshSlotSweepHit *hit_out = MeshIntersect_SlotHitMut(out_result);
    const StaMeshSweepPair *caps_a = MeshIntersect_SweepPairConst(pair_a);
    const StaMeshSweepPair *caps_b = MeshIntersect_SweepPairConst(pair_b);
    sceVu0FVECTOR dot_vec_a0;
    sceVu0FVECTOR dot_vec_a1;
    sceVu0FVECTOR dot_vec_b0;
    sceVu0FVECTOR dot_vec_b1;
    StaMeshSweepCapsule mid_a;
    StaMeshSweepCapsule mid_b;
    StaMeshSweepPair sub_pair_a;
    StaMeshSweepPair sub_pair_b;
    f32 dot_a;
    f32 dot_b;
    f32 half_step;
    s32 sub_hit;

    MeshIntersect_LoadVec(dot_vec_a0, caps_a->first->dir);
    dot_vec_a0[3] = 0.0f;
    MeshIntersect_LoadVec(dot_vec_a1, caps_a->second->dir);
    dot_vec_a1[3] = 0.0f;
    MeshIntersect_LoadVec(dot_vec_b0, caps_b->first->dir);
    dot_vec_b0[3] = 0.0f;
    MeshIntersect_LoadVec(dot_vec_b1, caps_b->second->dir);

    dot_a = sceVu0InnerProduct(dot_vec_a0, dot_vec_a1);
    dot_b = sceVu0InnerProduct(dot_vec_b0, dot_vec_b1);
    if ((dot_a < step_t || dot_b < step_t) && t_max > 0.1f) {
        MeshIntersect_BuildMidCapsule(&mid_a, caps_a->first, caps_a->second);
        MeshIntersect_BuildMidCapsule(&mid_b, caps_b->first, caps_b->second);
        half_step = 0.5f * t_max;

        sub_pair_a.first = caps_a->first;
        sub_pair_a.second = &mid_a;
        sub_pair_b.first = caps_b->first;
        sub_pair_b.second = &mid_b;
        sub_hit = MeshIntersect_SweepSegmentPair(out_result, &sub_pair_a, &sub_pair_b, t_min, half_step, step_t);
        if (sub_hit != 0 || hit_out->hit_type == 2) {
            return sub_hit;
        }

        sub_pair_a.first = &mid_a;
        sub_pair_a.second = caps_a->second;
        sub_pair_b.first = &mid_b;
        sub_pair_b.second = caps_b->second;
        sub_hit = MeshIntersect_SweepSegmentPair(out_result, &sub_pair_a, &sub_pair_b, t_min + half_step, half_step, step_t);
        if (sub_hit != 0) {
            return sub_hit;
        }
        return 0;
    }

    MeshIntersect_SweepSlotEndpoints(out_result, caps_a->first, caps_a->second, caps_b->first, caps_b->second);
    if (hit_out->hit_type == 2) {
        hit_out->hit_t = t_min;
    } else if (hit_out->hit_type == 1) {
        hit_out->hit_t = t_min + (hit_out->hit_t * t_max);
    }
    return 0;
}

static void MeshIntersect_RecordBoundsHit(StaMeshSlotSweepHit *hit_out, const StaMeshClosestResult *closest, f32 hit_t) {
    sceVu0FVECTOR pt_a;
    sceVu0FVECTOR pt_b;
    sceVu0FVECTOR interp_pt;
    sceVu0FVECTOR delta_pt;

    MeshIntersect_LoadVec(pt_a, &closest->point_a);
    MeshIntersect_LoadVec(pt_b, &closest->point_b);
    sceVu0InterVector(interp_pt, pt_a, pt_b, closest->frac_b);
    MeshIntersect_StoreVec(&hit_out->pos, interp_pt);
    hit_out->hit_t = hit_t;

    sceVu0SubVector(delta_pt, pt_b, pt_a);
    MeshIntersect_StoreVec(&hit_out->delta, delta_pt);
    hit_out->frac_a = closest->frac_a;
    hit_out->frac_b = closest->frac_b;
}

static s32 MeshIntersect_ClassifySubdivision(const StaMeshClosestResult *closest, const StaMeshHitPair *hit_pair) {
    sceVu0FVECTOR diff0;
    sceVu0FVECTOR diff1;
    sceVu0FVECTOR normal_vec;
    f32 dot0;
    f32 dot1;
    s32 mask = 0;

    if (closest->hit != 0) {
        return 1;
    }

    MeshIntersect_LoadVec(normal_vec, &closest->delta);
    MeshIntersect_LoadVec(diff0, &hit_pair->first->delta);
    MeshIntersect_LoadVec(diff1, &hit_pair->second->delta);
    dot0 = sceVu0InnerProduct(diff0, normal_vec);
    dot1 = sceVu0InnerProduct(diff1, normal_vec);

    if (dot0 > 0.0f && dot1 > 0.0f) {
        return MESH_SUBDIV_BRANCH_BOTH;
    }
    if (dot1 < dot0) {
        mask |= MESH_SUBDIV_BRANCH_RIGHT;
    }
    if (dot1 > dot0) {
        mask |= MESH_SUBDIV_BRANCH_LEFT;
    }
    return mask;
}

/* 0x00150730 */
s32 MeshIntersect_SweepBoundsRecursive(void *out_result, const void *pair_a, const void *pair_b, void *closest_pair, s32 *out_hit_flag, f32 *best_t_ptr, f32 t_min, f32 t_max, f32 step_t) {
    StaMeshSlotSweepHit *hit_out = MeshIntersect_SlotHitMut(out_result);
    const StaMeshSweepPair *caps_a = MeshIntersect_SweepPairConst(pair_a);
    const StaMeshSweepPair *caps_b = MeshIntersect_SweepPairConst(pair_b);
    const StaMeshHitPair *hit_pair = MeshIntersect_HitPairConst(closest_pair);
    StaMeshSweepCapsule mid_a;
    StaMeshSweepCapsule mid_b;
    StaActorOpsTraceHit raw_hit;
    StaMeshClosestResult closest;
    sceVu0FVECTOR vec_a0;
    sceVu0FVECTOR vec_a1;
    sceVu0FVECTOR vec_b0;
    sceVu0FVECTOR vec_b1;
    f32 half_step;
    s32 branch_mask;
    s32 child_status = 0;

    MeshIntersect_LoadVec(vec_a0, caps_a->first->pos);
    MeshIntersect_LoadVec(vec_a1, caps_a->second->pos);
    sceVu0InterVector(vec_a0, vec_a0, vec_a1, 0.5f);
    MeshIntersect_StoreVec(mid_a.pos, vec_a0);

    MeshIntersect_LoadVec(vec_b0, caps_b->first->pos);
    MeshIntersect_LoadVec(vec_b1, caps_b->second->pos);
    sceVu0InterVector(vec_b0, vec_b0, vec_b1, 0.5f);
    MeshIntersect_StoreVec(mid_b.pos, vec_b0);

    MeshIntersect_LoadVec(vec_a0, caps_a->first->dir);
    MeshIntersect_LoadVec(vec_a1, caps_a->second->dir);
    sceVu0InterVector(vec_a0, vec_a0, vec_a1, 0.5f);
    sceVu0Normalize(vec_a0, vec_a0);
    MeshIntersect_StoreVec(mid_a.dir, vec_a0);

    MeshIntersect_LoadVec(vec_b0, caps_b->first->dir);
    MeshIntersect_LoadVec(vec_b1, caps_b->second->dir);
    sceVu0InterVector(vec_b0, vec_b0, vec_b1, 0.5f);
    sceVu0Normalize(vec_b0, vec_b0);
    MeshIntersect_StoreVec(mid_b.dir, vec_b0);

    mid_a.radius = caps_a->first->radius;
    mid_a.len = caps_a->first->len;
    mid_b.radius = caps_b->first->radius;
    mid_b.len = caps_b->first->len;

    gMeshSweepSubdivCount += 1u;
    Collision_TestBoxSweep(&raw_hit, &mid_a, &mid_b);
    memcpy(&closest, &raw_hit, sizeof(closest));

    half_step = 0.5f * t_max;
    if (closest.hit != 0) {
        f32 t_mid = t_min + half_step;
        *out_hit_flag = 2;
        if (t_mid < *best_t_ptr) {
            *best_t_ptr = t_mid;
            MeshIntersect_RecordBoundsHit(hit_out, &closest, t_mid);
        }
    }

    if (half_step < step_t) {
        if (*out_hit_flag == 1) {
            MeshIntersect_RecordBoundsHit(hit_out, &closest, *best_t_ptr);
        }
        return 1;
    }

    branch_mask = MeshIntersect_ClassifySubdivision(&closest, hit_pair);
    if ((branch_mask & MESH_SUBDIV_BRANCH_LEFT) != 0) {
        StaMeshSweepPair left_a;
        StaMeshSweepPair left_b;
        StaMeshHitPair left_hits;

        left_a.first = caps_a->first;
        left_a.second = &mid_a;
        left_b.first = caps_b->first;
        left_b.second = &mid_b;
        left_hits.first = hit_pair->first;
        left_hits.second = &closest;
        child_status = MeshIntersect_SweepBoundsRecursive(out_result, &left_a, &left_b, &left_hits, out_hit_flag, best_t_ptr, t_min, half_step, step_t);
    }

    if (*best_t_ptr > (t_min + half_step) && (branch_mask & MESH_SUBDIV_BRANCH_RIGHT) != 0) {
        StaMeshSweepPair right_a;
        StaMeshSweepPair right_b;
        StaMeshHitPair right_hits;

        right_a.first = &mid_a;
        right_a.second = caps_a->second;
        right_b.first = &mid_b;
        right_b.second = caps_b->second;
        right_hits.first = &closest;
        right_hits.second = hit_pair->second;
        child_status = MeshIntersect_SweepBoundsRecursive(out_result, &right_a, &right_b, &right_hits, out_hit_flag, best_t_ptr, t_min + half_step, half_step, step_t);
    }

    if (child_status == 1) {
        return 2;
    }
    return child_status;
}

static f32 MeshIntersect_ClampUnit(f32 value) {
    if (value < 0.0f) {
        return 0.0f;
    }
    if (value > 1.0f) {
        return 1.0f;
    }
    return value;
}

static void MeshIntersect_WritePlaneContact(const StaMeshSweepCapsule *capsule, const sceVu0FVECTOR normal_vec, f32 frac_t, f32 normal_sign, StaVec4f *out_contact, f32 *out_best_t) {
    sceVu0FVECTOR cap_pos;
    sceVu0FVECTOR cap_dir;
    sceVu0FVECTOR step_vec;
    sceVu0FVECTOR center_pt;
    sceVu0FVECTOR offset_vec;
    sceVu0FVECTOR contact_vec;

    MeshIntersect_LoadVec(cap_pos, capsule->pos);
    MeshIntersect_LoadVec(cap_dir, capsule->dir);
    *out_best_t = MeshIntersect_ClampUnit(frac_t);

    sceVu0ScaleVector(step_vec, cap_dir, (*out_best_t) * capsule->len);
    sceVu0AddVector(center_pt, cap_pos, step_vec);
    sceVu0ScaleVector(offset_vec, normal_vec, normal_sign * capsule->radius);
    sceVu0AddVector(contact_vec, center_pt, offset_vec);
    MeshIntersect_StoreVec(out_contact, contact_vec);
}

/* 0x00150C00 */
s32 MeshIntersect_TestSegmentPlaneSweep(const void *capsule_raw, const StaVec4f *plane_pt, const StaVec4f *plane_normal, StaVec4f *out_contact, f32 *out_best_t, f32 *out_contact_dist) {
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    sceVu0FVECTOR seg_start;
    sceVu0FVECTOR seg_end;
    sceVu0FVECTOR rel_start;
    sceVu0FVECTOR rel_end;
    sceVu0FVECTOR pt_vec;
    sceVu0FVECTOR norm_vec;
    f32 d_start;
    f32 d_end;
    f32 dir_dot;
    f32 pen_dist;
    f32 min_mag_d;
    f32 radius = capsule->radius;

    MeshIntersect_LoadVec(seg_start, capsule->pos);
    MeshIntersect_LoadVec(pt_vec, plane_pt);
    MeshIntersect_LoadVec(norm_vec, plane_normal);
    *out_contact_dist = 0.0f;

    sceVu0SubVector(rel_start, pt_vec, seg_start);
    seg_end[0] = seg_start[0] + (capsule->dir[0] * capsule->len);
    seg_end[1] = seg_start[1] + (capsule->dir[1] * capsule->len);
    seg_end[2] = seg_start[2] + (capsule->dir[2] * capsule->len);
    seg_end[3] = seg_start[3];
    sceVu0SubVector(rel_end, pt_vec, seg_end);

    d_start = (norm_vec[0] * rel_start[0]) + (norm_vec[1] * rel_start[1]) + (norm_vec[2] * rel_start[2]);
    d_end = (norm_vec[0] * rel_end[0]) + (norm_vec[1] * rel_end[1]) + (norm_vec[2] * rel_end[2]);

    if (d_start < -radius && d_end < -radius) {
        return 0;
    }
    if (d_start > radius && d_end > radius) {
        return 0;
    }

    pen_dist = radius + d_end;
    if (pen_dist < 0.0f) {
        pen_dist = 0.0f;
    }
    dir_dot = (norm_vec[0] * capsule->dir[0]) + (norm_vec[1] * capsule->dir[1]) + (norm_vec[2] * capsule->dir[2]);
    if (fabsf(dir_dot) < 0.2f) {
        sceVu0FVECTOR offset_vec;
        sceVu0FVECTOR contact_vec;

        *out_best_t = 0.0f;
        sceVu0ScaleVector(offset_vec, norm_vec, -radius);
        sceVu0AddVector(contact_vec, offset_vec, seg_start);
        MeshIntersect_StoreVec(out_contact, contact_vec);
        *out_contact_dist = pen_dist;
        return 4;
    }

    if ((d_start * d_end) < 0.0f) {
        f32 denom = d_end - d_start;
        f32 raw_t = (fabsf(d_start - d_end) < 1.0e-5f) ? 0.0f : ((fabsf(d_start) - radius) / denom);

        MeshIntersect_WritePlaneContact(capsule, norm_vec, raw_t, -1.0f, out_contact, out_best_t);
        *out_contact_dist = 0.0f;
        return 1;
    }

    min_mag_d = (fabsf(d_start) < fabsf(d_end)) ? d_start : d_end;
    if (fabsf(min_mag_d) >= radius) {
        return 0;
    }

    if (min_mag_d == d_start) {
        f32 denom = d_start - d_end;
        f32 raw_t = (fabsf(denom) < 1.0e-5f) ? 0.0f : ((radius - fabsf(d_start)) / denom);
        f32 sign = (d_start < 0.0f) ? -1.0f : 1.0f;

        MeshIntersect_WritePlaneContact(capsule, norm_vec, raw_t, sign, out_contact, out_best_t);
        *out_contact_dist = pen_dist;
        return 2;
    }

    {
        f32 denom = d_end - d_start;
        f32 raw_t = (fabsf(d_start - d_end) < 1.0e-5f) ? 0.0f : ((fabsf(d_start) - radius) / denom);
        f32 sign = (d_start < 0.0f) ? -1.0f : 1.0f;

        MeshIntersect_WritePlaneContact(capsule, norm_vec, raw_t, sign, out_contact, out_best_t);
        *out_contact_dist = pen_dist;
        return 3;
    }
}

static f32 MeshIntersect_ClampSegLen(f32 value, f32 max_len) {
    if (value < 0.0f) {
        return 0.0f;
    }
    if (value > max_len) {
        return max_len;
    }
    return value;
}

static s32 MeshIntersect_ComputeEdgeClosestT(const StaMeshSweepCapsule *capsule, const sceVu0FVECTOR rel_origin, const sceVu0FVECTOR edge_dir, f32 proj_dir, sceVu0FVECTOR ortho_dir, f32 *out_seg_t, f32 *out_edge_t) {
    f32 ortho_dot_edge;
    f32 ortho_dot_rel;
    f32 cap_dot_rel;
    f32 radius = capsule->radius;

    ortho_dot_edge = sceVu0InnerProduct(ortho_dir, edge_dir);
    ortho_dot_rel = sceVu0InnerProduct(ortho_dir, rel_origin);
    cap_dot_rel = sceVu0InnerProduct(capsule->dir, rel_origin);

    if (ortho_dot_rel < -radius && (ortho_dot_rel + ortho_dot_edge) < -radius) {
        return 0;
    }
    if (ortho_dot_rel > radius && (ortho_dot_rel + ortho_dot_edge) > radius) {
        return 0;
    }

    if (ortho_dot_edge < 0.0f) {
        sceVu0ScaleVector(ortho_dir, ortho_dir, -1.0f);
        ortho_dot_edge = sceVu0InnerProduct(ortho_dir, edge_dir);
        ortho_dot_rel = sceVu0InnerProduct(ortho_dir, rel_origin);
    }

    if (ortho_dot_edge < 1.0e-5f) {
        return 0;
    }

    *out_edge_t = MeshIntersect_ClampUnit(-ortho_dot_rel / ortho_dot_edge);
    *out_seg_t = cap_dot_rel + ((*out_edge_t) * proj_dir);
    return 1;
}

/* 0x001511C0 */
s32 MeshIntersect_TestSegmentEdgeSweep(const void *capsule_raw, const StaVec4f *edge_origin, const StaVec4f *edge_vec, StaVec4f *out_contact, StaVec4f *out_normal, f32 *out_best_t) {
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    sceVu0FVECTOR origin_vec;
    sceVu0FVECTOR edge_dir;
    sceVu0FVECTOR cap_pos;
    sceVu0FVECTOR cap_dir;
    sceVu0FVECTOR ortho_dir;
    sceVu0FVECTOR plane_norm;
    sceVu0FVECTOR rel_origin;
    sceVu0FVECTOR step_vec;
    sceVu0FVECTOR cap_pt;
    sceVu0FVECTOR edge_pt;
    sceVu0FVECTOR diff_vec;
    f32 proj_dir;
    f32 perp_dist;
    f32 seg_t;
    f32 edge_t;
    f32 dist_sq;
    f32 rad_sq;

    MeshIntersect_LoadVec(origin_vec, edge_origin);
    MeshIntersect_LoadVec(edge_dir, edge_vec);
    MeshIntersect_LoadVec(cap_pos, capsule->pos);
    MeshIntersect_LoadVec(cap_dir, capsule->dir);

    proj_dir = sceVu0InnerProduct(edge_dir, cap_dir);
    sceVu0ScaleVector(ortho_dir, edge_dir, proj_dir);
    sceVu0SubVector(ortho_dir, edge_dir, ortho_dir);
    sceVu0Normalize(ortho_dir, ortho_dir);

    sceVu0OuterProduct(plane_norm, ortho_dir, cap_dir);
    sceVu0SubVector(rel_origin, origin_vec, cap_pos);
    perp_dist = sceVu0InnerProduct(plane_norm, rel_origin);
    if (perp_dist < 0.0f) {
        perp_dist = -perp_dist;
    }
    if (perp_dist > capsule->radius) {
        return 0;
    }

    if (MeshIntersect_ComputeEdgeClosestT(capsule, rel_origin, edge_dir, proj_dir, ortho_dir, &seg_t, &edge_t) == 0) {
        return 0;
    }

    rad_sq = (capsule->radius * capsule->radius) - (perp_dist * perp_dist);
    if (seg_t < 0.0f) {
        seg_t = 0.0f;
    } else if (seg_t > capsule->len) {
        seg_t = capsule->len;
    } else {
        if (rad_sq >= 0.0f) {
            seg_t -= sqrtf(rad_sq);
        }
        seg_t = MeshIntersect_ClampSegLen(seg_t, capsule->len);
    }

    sceVu0ScaleVector(step_vec, cap_dir, seg_t);
    sceVu0AddVector(cap_pt, cap_pos, step_vec);
    sceVu0ScaleVector(step_vec, edge_dir, edge_t);
    sceVu0AddVector(edge_pt, origin_vec, step_vec);
    sceVu0SubVector(diff_vec, cap_pt, edge_pt);
    dist_sq = sceVu0InnerProduct(diff_vec, diff_vec);
    if (dist_sq > (capsule->radius * capsule->radius)) {
        return 0;
    }

    if (edge_t > 0.0f && edge_t < 1.0f) {
        sceVu0FVECTOR contact_rel;
        sceVu0FVECTOR alt_pt;
        sceVu0FVECTOR chord;
        f32 clamped_t = MeshIntersect_ClampUnit(edge_t);
        f32 proj_seg;

        sceVu0ScaleVector(step_vec, edge_dir, clamped_t);
        sceVu0AddVector(edge_pt, origin_vec, step_vec);
        sceVu0SubVector(contact_rel, edge_pt, cap_pos);
        proj_seg = sceVu0InnerProduct(contact_rel, cap_dir);
        sceVu0ScaleVector(step_vec, cap_dir, proj_seg);
        sceVu0AddVector(alt_pt, cap_pos, step_vec);
        sceVu0SubVector(chord, edge_pt, alt_pt);
        seg_t = proj_seg - sqrtf((capsule->radius * capsule->radius) - sceVu0InnerProduct(chord, chord));
        seg_t = MeshIntersect_ClampSegLen(seg_t, capsule->len);
        sceVu0ScaleVector(step_vec, cap_dir, seg_t);
        sceVu0AddVector(cap_pt, cap_pos, step_vec);
    } else {
        sceVu0ScaleVector(step_vec, edge_dir, edge_t);
        sceVu0AddVector(edge_pt, origin_vec, step_vec);
    }

    MeshIntersect_StoreVec(out_contact, edge_pt);
    edge_pt[3] = 0.0f;
    sceVu0SubVector(diff_vec, cap_pt, edge_pt);
    diff_vec[3] = 0.0f;
    MeshIntersect_StoreVec(out_normal, diff_vec);
    out_contact->w = 0.0f;
    out_normal->w = 0.0f;
    *out_best_t = seg_t / capsule->len;
    return 1;
}

static void MeshIntersect_BuildTargetCapsule(StaMeshSweepCapsule *out_cap, const sceVu0FVECTOR origin, const sceVu0FVECTOR dir_end, f32 max_len) {
    sceVu0FVECTOR diff;
    f32 length;

    MeshIntersect_StoreVec(out_cap->pos, origin);
    sceVu0SubVector(diff, dir_end, origin);
    length = sqrtf(sceVu0InnerProduct(diff, diff));
    sceVu0ScaleVector(diff, diff, 1.0f / length);
    MeshIntersect_StoreVec(out_cap->dir, diff);
    out_cap->radius = length;
    out_cap->len = max_len;
}

/* 0x00151900 */
void MeshIntersect_SweepSegmentVsSlot(void *out_result, const StaVec4f *pos_a, const StaVec4f *pos_b, const StaVec4f *target_pos, const void *target_slot, f32 scale) {
    StaMeshSlotSweepHit *hit_out = MeshIntersect_SlotHitMut(out_result);
    const StaMeshSweepCapsule *slot_cap = MeshIntersect_CapsuleConst(target_slot);
    const StaMeshSweepCapsule *base_cap = MeshIntersect_CapsuleConst(target_pos);
    StaMeshSweepCapsule cap_b0;
    StaMeshSweepCapsule cap_b1;
    StaActorOpsTraceHit initial_hit;
    sceVu0FVECTOR vec_pa;
    sceVu0FVECTOR vec_pb;
    sceVu0FVECTOR vec_tgt;
    sceVu0FVECTOR vec_slot;

    hit_out->hit_type = 0;
    MeshIntersect_LoadVec(vec_pa, pos_a);
    MeshIntersect_LoadVec(vec_pb, pos_b);
    MeshIntersect_LoadVec(vec_tgt, target_pos);
    MeshIntersect_LoadVec(vec_slot, target_slot);

    MeshIntersect_BuildTargetCapsule(&cap_b1, vec_pa, vec_pb, (slot_cap->len <= base_cap->len) ? slot_cap->len : base_cap->len);
    MeshIntersect_BuildTargetCapsule(&cap_b0, vec_tgt, vec_slot, (base_cap->len <= slot_cap->len) ? base_cap->len : slot_cap->len);

    Collision_TestBoxSweep(&initial_hit, &cap_b1, &cap_b0);
    if (MeshIntersect_ClosestMut(&initial_hit)->hit != 0) {
        StaMeshSweepPair pair_a;
        StaMeshSweepPair pair_b;

        pair_a.first = base_cap;
        pair_a.second = slot_cap;
        pair_b.first = &cap_b0;
        pair_b.second = &cap_b1;
        MeshIntersect_SweepSegmentPair(out_result, &pair_a, &pair_b, 0.0f, 1.0f, scale);
    }
}

static f32 MeshIntersect_ReprojectClamp(const StaMeshSweepCapsule *seg, const sceVu0FVECTOR other_pt, sceVu0FVECTOR out_pt) {
    sceVu0FVECTOR seg_pos;
    sceVu0FVECTOR seg_dir;
    sceVu0FVECTOR rel_vec;
    sceVu0FVECTOR step_vec;
    f32 proj;

    MeshIntersect_LoadVec(seg_pos, seg->pos);
    MeshIntersect_LoadVec(seg_dir, seg->dir);
    sceVu0SubVector(rel_vec, other_pt, seg_pos);
    proj = sceVu0InnerProduct(rel_vec, seg_dir);
    proj = MeshIntersect_ClampSegLen(proj, seg->len);
    sceVu0ScaleVector(step_vec, seg_dir, proj);
    sceVu0AddVector(out_pt, step_vec, seg_pos);
    return proj;
}

/* 0x00151B20 */
void Collision_TestBoxSweep(StaActorOpsTraceHit *out_hit, const void *bounds, const void *box) {
    const StaMeshSweepCapsule *seg_a = MeshIntersect_CapsuleConst(bounds);
    const StaMeshSweepCapsule *seg_b = MeshIntersect_CapsuleConst(box);
    StaMeshClosestResult result;
    sceVu0FVECTOR pos_a;
    sceVu0FVECTOR pos_b;
    sceVu0FVECTOR dir_a;
    sceVu0FVECTOR dir_b;
    sceVu0FVECTOR delta;
    sceVu0FVECTOR pt_a;
    sceVu0FVECTOR pt_b;
    sceVu0FVECTOR diff;
    sceVu0FVECTOR step_vec;
    f32 dir_dot;
    f32 proj_a;
    f32 proj_b;
    f32 denom;
    f32 param_a;
    f32 param_b;
    f32 rad_sum;
    u32 clamp_flags = 0u;

    memcpy(&result, out_hit, sizeof(result));
    MeshIntersect_LoadVec(pos_a, seg_a->pos);
    MeshIntersect_LoadVec(pos_b, seg_b->pos);
    MeshIntersect_LoadVec(dir_a, seg_a->dir);
    MeshIntersect_LoadVec(dir_b, seg_b->dir);

    sceVu0SubVector(delta, pos_b, pos_a);
    dir_dot = sceVu0InnerProduct(dir_a, dir_b);
    proj_a = sceVu0InnerProduct(delta, dir_a);
    proj_b = sceVu0InnerProduct(delta, dir_b);

    denom = 1.0f - (dir_dot * dir_dot);
    param_a = (proj_a - (dir_dot * proj_b)) / denom;
    param_b = ((dir_dot * proj_a) - proj_b) / denom;
    result.raw_t_a = param_a / seg_a->len;
    result.raw_t_b = param_b / seg_b->len;
    result.hit = 0;

    if (param_a < 0.0f) {
        clamp_flags |= 1u;
        param_a = 0.0f;
    } else if (param_a > seg_a->len) {
        clamp_flags |= 2u;
        param_a = seg_a->len;
    }

    if (param_b < 0.0f) {
        clamp_flags |= 4u;
        param_b = 0.0f;
    } else if (param_b > seg_b->len) {
        clamp_flags |= 8u;
        param_b = seg_b->len;
    }

    sceVu0ScaleVector(step_vec, dir_a, param_a);
    sceVu0AddVector(pt_a, step_vec, pos_a);
    sceVu0ScaleVector(step_vec, dir_b, param_b);
    sceVu0AddVector(pt_b, step_vec, pos_b);
    sceVu0SubVector(diff, pt_b, pt_a);

    if (clamp_flags != 0u) {
        if ((clamp_flags & 0xCu) != 0u) {
            param_a = MeshIntersect_ReprojectClamp(seg_a, pt_b, pt_a);
        }
        if ((clamp_flags & 3u) != 0u) {
            param_b = MeshIntersect_ReprojectClamp(seg_b, pt_a, pt_b);
        }
        sceVu0SubVector(diff, pt_b, pt_a);
    }

    MeshIntersect_StoreVec(&result.delta, diff);
    MeshIntersect_StoreVec(&result.point_a, pt_a);
    MeshIntersect_StoreVec(&result.point_b, pt_b);
    result.pad_2c = 0.0f;
    result.frac_a = param_a / seg_a->len;
    result.frac_b = param_b / seg_b->len;
    rad_sum = seg_a->radius + seg_b->radius;
    if (sceVu0InnerProduct(diff, diff) <= (rad_sum * rad_sum)) {
        result.hit = 1;
    }
    memcpy(out_hit, &result, sizeof(result));
}

/* 0x00151E50 */
void MeshIntersect_SweepSlotEndpoints(void *out_result, const void *seg_a_start, const void *seg_a_end, const void *seg_b_start, const void *seg_b_end) {
    StaMeshSlotSweepHit *hit_out = MeshIntersect_SlotHitMut(out_result);
    StaMeshSweepPair pair_a;
    StaMeshSweepPair pair_b;
    StaActorOpsTraceHit raw_hit_start;
    StaActorOpsTraceHit raw_hit_end;
    StaMeshClosestResult *hit_start = MeshIntersect_ClosestMut(&raw_hit_start);
    StaMeshClosestResult *hit_end = MeshIntersect_ClosestMut(&raw_hit_end);
    StaMeshHitPair hit_pair;
    sceVu0FVECTOR norm_a;
    sceVu0FVECTOR norm_b;
    sceVu0FVECTOR delta_a;
    sceVu0FVECTOR delta_b;
    f32 step_t;
    f32 best_t = 1.0f;
    s32 hit_flag = 0;

    hit_out->hit_type = 0;
    pair_a.first = MeshIntersect_CapsuleConst(seg_a_start);
    pair_a.second = MeshIntersect_CapsuleConst(seg_a_end);
    pair_b.first = MeshIntersect_CapsuleConst(seg_b_start);
    pair_b.second = MeshIntersect_CapsuleConst(seg_b_end);

    Collision_TestBoxSweep(&raw_hit_start, pair_a.first, pair_b.first);
    if (hit_start->hit != 0) {
        sceVu0FVECTOR pt_a;
        sceVu0FVECTOR pt_b;
        sceVu0FVECTOR half_a;
        sceVu0FVECTOR half_b;
        sceVu0FVECTOR sum_vec;
        sceVu0FVECTOR diff_vec;

        MeshIntersect_LoadVec(sum_vec, &gWorldZeroVec4);
        MeshIntersect_LoadVec(pt_a, &hit_start->point_a);
        MeshIntersect_LoadVec(pt_b, &hit_start->point_b);
        sceVu0ScaleVector(half_a, pt_a, 0.5f);
        sceVu0AddVector(sum_vec, half_a, sum_vec);
        sceVu0ScaleVector(half_b, pt_b, 0.5f);
        sceVu0AddVector(sum_vec, half_b, sum_vec);
        MeshIntersect_StoreVec(&hit_out->pos, sum_vec);

        MeshIntersect_LoadVec(diff_vec, &hit_start->delta);
        MeshIntersect_StoreVec(&hit_out->delta, diff_vec);
        hit_out->frac_a = 0.0f;
        hit_out->frac_b = 0.0f;
        hit_out->hit_type = 2;
        return;
    }

    Collision_TestBoxSweep(&raw_hit_end, pair_a.second, pair_b.second);
    if (hit_end->hit != 0) {
        hit_flag = 1;
    } else {
        sceVu0FVECTOR diff_start;
        sceVu0FVECTOR diff_end;

        MeshIntersect_LoadVec(diff_start, &hit_start->delta);
        MeshIntersect_LoadVec(diff_end, &hit_end->delta);
        sceVu0Normalize(norm_a, diff_start);
        sceVu0Normalize(norm_b, diff_end);
        if (sceVu0InnerProduct(norm_a, norm_b) >= 0.5f) {
            return;
        }
    }

    hit_pair.first = hit_start;
    hit_pair.second = hit_end;
    MeshIntersect_LoadVec(delta_a, &hit_start->delta);
    MeshIntersect_LoadVec(delta_b, &hit_end->delta);
    step_t = 2.0f / (sqrtf(sceVu0InnerProduct(delta_a, delta_a)) + sqrtf(sceVu0InnerProduct(delta_b, delta_b)));
    if (step_t > 1.0f) {
        step_t = 0.1f;
    }

    gMeshSweepSubdivCount = 0u;
    MeshIntersect_SweepBoundsRecursive(out_result, &pair_a, &pair_b, &hit_pair, &hit_flag, &best_t, 0.0f, 1.0f, step_t);
    if (hit_flag != 0) {
        hit_out->hit_type = 1;
    }
}

static s32 MeshIntersect_SphereOverlapsCapsule(const sceVu0FMATRIX world_mat, const StaVec4f *local_pos, f32 sphere_radius, const StaMeshSweepCapsule *capsule) {
    sceVu0FVECTOR center;
    sceVu0FVECTOR cap_pos;
    sceVu0FVECTOR diff;
    f32 limit;

    MeshIntersect_LoadVec(center, local_pos);
    center[3] = 1.0f;
    sceVu0ApplyMatrix(center, world_mat, center);

    MeshIntersect_LoadVec(cap_pos, capsule->pos);
    sceVu0SubVector(diff, cap_pos, center);
    limit = sphere_radius + capsule->len + capsule->radius;
    return sceVu0InnerProduct(diff, diff) <= (limit * limit);
}

static s32 MeshIntersect_SweepModelPrim(
    void *out_hit,
    const void *model_entry,
    const StaMeshSweepCapsule *capsule,
    s32 plane_only,
    s32 *out_hit_count,
    s32 max_hits,
    void **hit_cursor_ref,
    StaVec4f *best_pos,
    StaVec4f *best_normal,
    const StaMeshPrimDesc *prim_desc,
    u8 *tri_pool_base,
    const void *part_ptr,
    const sceVu0FMATRIX world_mat,
    f32 *best_t_ptr,
    s32 layer_index) {
    void *tri_block = MeshIntersect_OffsetMut(tri_pool_base, prim_desc->tri_offset);
    const StaMeshTriHeader *tri_hdr = MeshIntersect_TriHeaderConst(tri_block);
    s32 double_sided = (tri_hdr->flags_0c & 1u) ? 1 : 0;
    s32 strip_tris = (s32)prim_desc->tri_count - 2;
    StaVec4f tri_verts[3];
    sceVu0FVECTOR vert_pos;
    void *cur_tri_raw;
    s32 tri_idx;

    MeshIntersect_LoadVec(vert_pos, &tri_hdr->v0);
    vert_pos[3] = 1.0f;
    sceVu0ApplyMatrix(vert_pos, world_mat, vert_pos);
    MeshIntersect_StoreVec(&tri_verts[0], vert_pos);

    MeshIntersect_LoadVec(vert_pos, &tri_hdr->normal);
    vert_pos[3] = 1.0f;
    sceVu0ApplyMatrix(vert_pos, world_mat, vert_pos);
    MeshIntersect_StoreVec(&tri_verts[1], vert_pos);

    cur_tri_raw = MeshIntersect_OffsetMut(tri_block, 0x20u);
    for (tri_idx = 0; tri_idx < strip_tris; ++tri_idx) {
        s32 slot = (tri_idx + 2) % 3;
        StaMat44 mat_copy;

        MeshIntersect_LoadVec(vert_pos, cur_tri_raw);
        vert_pos[3] = 1.0f;
        sceVu0ApplyMatrix(vert_pos, world_mat, vert_pos);
        MeshIntersect_StoreVec(&tri_verts[slot], vert_pos);

        if (gMeshDebugSingleTri == -1 || tri_idx == gMeshDebugSingleTri) {
            memcpy(&mat_copy, world_mat, sizeof(mat_copy));
            if (MeshIntersect_SweepTriangleFull(out_hit, model_entry, capsule, plane_only, out_hit_count, max_hits, hit_cursor_ref, best_pos, best_normal, tri_verts, part_ptr, prim_desc, cur_tri_raw, &mat_copy, best_t_ptr, tri_idx, double_sided, layer_index) == 1) {
                return 1;
            }
        }
        cur_tri_raw = MeshIntersect_OffsetMut(cur_tri_raw, sizeof(StaMeshTriHeader));
    }
    return 0;
}

static s32 MeshIntersect_SweepModelGroup(
    void *out_hit,
    const StaMeshModelEntry *entry,
    const StaMeshRenderData *model_desc,
    const StaMeshBoneEntry *bone_table,
    u8 *blob_base,
    const StaMeshFrameBone *frame_bone,
    const StaMeshSweepCapsule *capsule,
    s32 plane_only,
    s32 *out_hit_count,
    s32 max_hits,
    void **hit_cursor_ref,
    StaVec4f *best_pos,
    StaVec4f *best_normal,
    f32 *best_t_ptr,
    u32 layer_bit) {
    u8 bone_idx = frame_bone->bone_idx;
    const StaMeshBoneEntry *bone;
    const StaMeshPartData *part_data;
    const StaMeshPrimDesc *prim_list;
    u8 *tri_pool_base;
    sceVu0FMATRIX world_mat;
    u16 prim_count;
    s32 prim_idx;

    if (bone_idx == 0xFFu || (u16)bone_idx >= model_desc->sub_count_1c) {
        return 0;
    }

    bone = &bone_table[bone_idx];
    if (bone->part_offset == 0u || bone->layer_prim_offsets[layer_bit] == 0u) {
        return 0;
    }

    MeshIntersect_LoadMat(world_mat, &frame_bone->world_mat);
    part_data = MeshIntersect_OffsetConst(blob_base, bone->part_offset);
    prim_list = MeshIntersect_OffsetConst(blob_base, bone->layer_prim_offsets[layer_bit]);
    tri_pool_base = blob_base + bone->tri_base_offset;

    if (!MeshIntersect_SphereOverlapsCapsule(world_mat, &part_data->layer_spheres[layer_bit], part_data->layer_spheres[layer_bit].w, capsule)) {
        return 0;
    }

    prim_count = part_data->prim_counts[layer_bit];
    for (prim_idx = 0; prim_idx < (s32)prim_count; ++prim_idx) {
        const StaMeshPrimDesc *prim = &prim_list[prim_idx];
        StaVec4f prim_center;

        prim_center.x = prim->sphere_pos.x;
        prim_center.y = prim->sphere_pos.y;
        prim_center.z = prim->sphere_pos.z;
        prim_center.w = 1.0f;
        if (MeshIntersect_SphereOverlapsCapsule(world_mat, &prim_center, prim->sphere_radius, capsule)) {
            if (gMeshDebugSinglePrim == -1 || prim_idx == gMeshDebugSinglePrim) {
                if (MeshIntersect_SweepModelPrim(out_hit, entry, capsule, plane_only, out_hit_count, max_hits, hit_cursor_ref, best_pos, best_normal, prim, tri_pool_base, part_data, world_mat, best_t_ptr, (s32)layer_bit) != 0) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* 0x001520E0 */
void MeshIntersect_SweepModelMeshes(void *out_hit, const void *model_entry, const void *capsule_raw, u32 layer_mask, s32 plane_only, s32 *out_hit_count, s32 max_hits, void *hit_list, const void *vis_actor, s32 skip_base_layer) {
    const StaMeshModelEntry *entry = MeshIntersect_ModelEntryConst(model_entry);
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    const StaMeshRenderData *model_desc = *entry->header_ref;
    const StaMeshVisActor *actor_vis = MeshIntersect_VisActorConst(vis_actor);
    u8 *const *blob_ptr = model_desc->tex_bank;
    u8 *blob_base = *blob_ptr;
    const StaMeshBoneEntry *bone_table;
    const StaMeshFrameBone *frame_bones;
    void *hit_cursor = hit_list;
    StaVec4f best_pos;
    StaVec4f best_normal;
    f32 initial_t;
    f32 best_t;
    u32 mask_bits = layer_mask & 0xFFu;
    u32 group_count = entry->group_count;
    u32 start_group = (skip_base_layer != 0) ? 1u : 0u;
    u32 layer_bit;
    s32 found_hit = 0;

    if (out_hit_count != NULL) {
        *out_hit_count = 0;
    }
    memset(out_hit, 0, 0x40u);
    initial_t = 1.0f + (capsule->radius / capsule->len);
    best_t = initial_t;

    bone_table = MeshIntersect_OffsetConst(model_desc, 0x40u + ((u32)model_desc->group_count * 16u) + ((u32)model_desc->sub_count_16 * 8u) + ((u32)model_desc->sub_count_18 * 4u));
    frame_bones = MeshIntersect_OffsetConst(entry->frames_base, (gAnimActiveSlotIndex * ((group_count * 0x140u) + 0x200u)) + 0x200u);

    for (layer_bit = 0u; layer_bit < 8u && found_hit == 0; ++layer_bit) {
        u32 group_idx;

        if ((mask_bits & (1u << layer_bit)) == 0u) {
            continue;
        }
        for (group_idx = start_group; group_idx < group_count; ++group_idx) {
            if (actor_vis != NULL) {
                u8 vis_flags = actor_vis->vis_groups[group_idx].vis_flags;
                if ((vis_flags & 1u) == 0u || (vis_flags & 2u) != 0u) {
                    continue;
                }
            }
            if (MeshIntersect_SweepModelGroup(out_hit, entry, model_desc, bone_table, blob_base, &frame_bones[group_idx], capsule, plane_only, out_hit_count, max_hits, &hit_cursor, &best_pos, &best_normal, &best_t, layer_bit) != 0) {
                found_hit = 1;
                break;
            }
        }
        if (found_hit == 0 && plane_only == 1 && best_t < 1.0f) {
            break;
        }
    }

    if (best_t < initial_t) {
        StaMeshModelSweepHit *hit_out = MeshIntersect_ModelHitMut(out_hit);
        memcpy(&hit_out->pos, &best_pos, sizeof(StaVec4f));
        memcpy(&hit_out->normal, &best_normal, sizeof(StaVec4f));
    }
}

static void MeshIntersect_RecordTriangleHit(
    void *out_hit,
    const void *model_entry,
    s32 plane_only,
    s32 *out_hit_count,
    s32 max_hits,
    void **hit_cursor_ref,
    StaVec4f *out_best_pos,
    StaVec4f *out_best_normal,
    const StaVec4f *hit_pos,
    const StaVec4f *hit_norm,
    f32 hit_t,
    f32 hit_dist,
    const void *part_data,
    const void *prim_desc,
    void *tri_header,
    f32 *best_t_ptr,
    s32 layer_index) {
    const StaMeshModelEntry *entry = MeshIntersect_ModelEntryConst(model_entry);
    StaMeshModelSweepHit *hit_out = MeshIntersect_ModelHitMut(out_hit);
    StaMeshTriHeader *hdr = MeshIntersect_TriHeaderMut(tri_header);
    const u32 *model_id_ptr = MeshIntersect_OffsetConst(*entry->header_ref, 0u);
    u32 model_id = *model_id_ptr;

    if (plane_only > -2 && hit_t < *best_t_ptr) {
        *best_t_ptr = hit_t;
    }

    *out_best_pos = *hit_pos;
    *out_best_normal = *hit_norm;
    out_best_pos->w = hit_t;
    out_best_normal->w = hit_dist;
    hit_out->model_id = model_id;
    hit_out->part_data = part_data;
    hit_out->prim_desc = prim_desc;
    hit_out->tri_header = tri_header;
    hit_out->layer_index = layer_index;
    hdr->frame_stamp = (s16)(gFrameCounter - 1u);

    if (plane_only < -1 && *hit_cursor_ref != NULL && *out_hit_count < max_hits) {
        StaMeshModelSweepHit *slot = MeshIntersect_ModelHitMut(*hit_cursor_ref);
        *out_hit_count += 1;
        memcpy(&slot->pos, out_best_pos, sizeof(StaVec4f));
        memcpy(&slot->normal, out_best_normal, sizeof(StaVec4f));
        slot->model_id = model_id;
        slot->part_data = part_data;
        slot->prim_desc = prim_desc;
        slot->tri_header = tri_header;
        slot->layer_index = layer_index;
        *hit_cursor_ref = slot + 1;
    }
}

static s32 MeshIntersect_TestTrianglePlaneAndAngle(
    const void *capsule_raw,
    const StaMeshTriHeader *hdr,
    const StaMat44 *world_mat,
    const StaVec4f *verts,
    s32 tri_index,
    s32 double_sided,
    sceVu0FVECTOR out_contact,
    sceVu0FVECTOR out_norm,
    f32 *out_plane_t,
    f32 *out_plane_dist) {
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tri_pos;
    sceVu0FVECTOR dir_vecs[3];
    StaVec4f plane_pt_v4;
    StaVec4f plane_norm_v4;
    StaVec4f contact_v4;
    s32 idx_a = tri_index % 3;
    s32 idx_b = (tri_index + 1) % 3;
    s32 idx_c = (tri_index + 2) % 3;
    f32 angle_sum;
    s32 idx;

    MeshIntersect_LoadMat(mat, world_mat);
    MeshIntersect_LoadVec(tri_pos, &hdr->center);
    tri_pos[3] = 1.0f;
    sceVu0ApplyMatrix(tri_pos, mat, tri_pos);

    MeshIntersect_LoadVec(out_norm, &hdr->normal);
    out_norm[3] = 0.0f;
    sceVu0ApplyMatrix(out_norm, mat, out_norm);
    if (double_sided != 0 && ((out_norm[0] * capsule->dir[0]) + (out_norm[1] * capsule->dir[1]) + (out_norm[2] * capsule->dir[2])) > 0.0f) {
        sceVu0ScaleVector(out_norm, out_norm, -1.0f);
    }

    MeshIntersect_StoreVec(&plane_pt_v4, tri_pos);
    plane_pt_v4.w = hdr->plane_w;
    MeshIntersect_StoreVec(&plane_norm_v4, out_norm);
    plane_norm_v4.w = hdr->radius;
    if (MeshIntersect_TestSegmentPlaneSweep(capsule_raw, &plane_pt_v4, &plane_norm_v4, &contact_v4, out_plane_t, out_plane_dist) == 0) {
        return 0;
    }
    MeshIntersect_LoadVec(out_contact, &contact_v4);

    for (idx = 0; idx < 3; ++idx) {
        sceVu0FVECTOR vert_vec;
        const StaVec4f *src_vert = (idx == 0) ? &verts[idx_a] : ((idx == 1) ? &verts[idx_b] : &verts[idx_c]);

        MeshIntersect_LoadVec(vert_vec, src_vert);
        sceVu0SubVector(dir_vecs[idx], vert_vec, out_contact);
        dir_vecs[idx][3] = 0.0f;
        sceVu0Normalize(dir_vecs[idx], dir_vecs[idx]);
    }

    angle_sum = sceVu0InnerProduct(dir_vecs[0], dir_vecs[1]) + sceVu0InnerProduct(dir_vecs[1], dir_vecs[2]) + sceVu0InnerProduct(dir_vecs[2], dir_vecs[0]);
    return (angle_sum < -1.0f) ? 1 : 2;
}

static s32 MeshIntersect_SweepTriangleEdges(
    const void *capsule_raw,
    const StaVec4f *verts,
    s32 tri_index,
    StaVec4f *out_contact,
    StaVec4f *out_normal,
    f32 *out_best_edge_t) {
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    sceVu0FVECTOR edge_vecs[3];
    sceVu0FVECTOR v0;
    sceVu0FVECTOR v1;
    sceVu0FVECTOR v2;
    StaVec4f edge_origins[3];
    StaVec4f edge_contacts[3];
    StaVec4f edge_normals[3];
    f32 edge_ts[3];
    f32 best_t = 2.0f;
    s32 idx_a = tri_index % 3;
    s32 idx_b = (tri_index + 1) % 3;
    s32 idx_c = (tri_index + 2) % 3;
    s32 best_edge = -1;
    s32 idx;

    edge_origins[0] = verts[idx_a];
    edge_origins[1] = verts[idx_b];
    edge_origins[2] = verts[idx_c];
    MeshIntersect_LoadVec(v0, &verts[idx_a]);
    MeshIntersect_LoadVec(v1, &verts[idx_b]);
    MeshIntersect_LoadVec(v2, &verts[idx_c]);
    sceVu0SubVector(edge_vecs[0], v1, v0);
    sceVu0SubVector(edge_vecs[1], v2, v1);
    sceVu0SubVector(edge_vecs[2], v0, v2);

    for (idx = 0; idx < 3; ++idx) {
        StaVec4f edge_dir_v4;

        edge_ts[idx] = 2.0f;
        MeshIntersect_StoreVec(&edge_dir_v4, edge_vecs[idx]);
        MeshIntersect_TestSegmentEdgeSweep(capsule_raw, &edge_origins[idx], &edge_dir_v4, &edge_contacts[idx], &edge_normals[idx], &edge_ts[idx]);
        if (edge_ts[idx] < best_t) {
            best_t = edge_ts[idx];
            best_edge = idx;
        }
    }

    if (best_edge == -1) {
        return 0;
    }

    (void)capsule;
    *out_contact = edge_contacts[best_edge];
    *out_normal = edge_normals[best_edge];
    *out_best_edge_t = best_t;
    return 1;
}

/* 0x00152700 */
s32 MeshIntersect_SweepTriangleFull(
    void *out_hit,
    const void *model_entry,
    const void *capsule_raw,
    s32 plane_only,
    s32 *out_hit_count,
    s32 max_hits,
    void **hit_cursor_ref,
    StaVec4f *out_best_pos,
    StaVec4f *out_best_normal,
    const StaVec4f *verts,
    const void *part_data,
    const void *prim_desc,
    void *tri_header,
    const StaMat44 *world_mat,
    f32 *best_t_ptr,
    s32 tri_index,
    s32 double_sided,
    s32 layer_index) {
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    const StaMeshTriHeader *hdr = MeshIntersect_TriHeaderConst(tri_header);
    sceVu0FVECTOR tri_norm;
    sceVu0FVECTOR contact_pt;
    sceVu0FVECTOR edge_norm_vec;
    StaVec4f edge_contact;
    StaVec4f edge_normal;
    StaVec4f hit_pos_v4;
    StaVec4f hit_norm_v4;
    f32 plane_t;
    f32 plane_dist;
    f32 best_edge_t;
    f32 dist_gap;
    s32 plane_status;

    plane_status = MeshIntersect_TestTrianglePlaneAndAngle(capsule_raw, hdr, world_mat, verts, tri_index, double_sided, contact_pt, tri_norm, &plane_t, &plane_dist);
    if (plane_status == 0) {
        return 0;
    }

    if (plane_status == 1) {
        MeshIntersect_StoreVec(&hit_pos_v4, contact_pt);
        MeshIntersect_StoreVec(&hit_norm_v4, tri_norm);
        MeshIntersect_RecordTriangleHit(out_hit, model_entry, plane_only, out_hit_count, max_hits, hit_cursor_ref, out_best_pos, out_best_normal, &hit_pos_v4, &hit_norm_v4, plane_t, plane_dist, part_data, prim_desc, tri_header, best_t_ptr, layer_index);
        return (plane_only == 0 && plane_t < 1.0f) ? 1 : 0;
    }

    if (plane_only != 0 || *best_t_ptr < 1.0f) {
        return 0;
    }

    if (MeshIntersect_SweepTriangleEdges(capsule_raw, verts, tri_index, &edge_contact, &edge_normal, &best_edge_t) == 0) {
        return 0;
    }
    if (plane_only > -2 && best_edge_t > *best_t_ptr) {
        return 0;
    }

    MeshIntersect_LoadVec(edge_norm_vec, &edge_normal);
    dist_gap = capsule->radius - sqrtf(sceVu0InnerProduct(edge_norm_vec, edge_norm_vec));
    if (dist_gap < 0.0f) {
        dist_gap = 0.0f;
    }
    sceVu0Normalize(edge_norm_vec, edge_norm_vec);
    MeshIntersect_StoreVec(&hit_norm_v4, edge_norm_vec);
    MeshIntersect_RecordTriangleHit(out_hit, model_entry, plane_only, out_hit_count, max_hits, hit_cursor_ref, out_best_pos, out_best_normal, &edge_contact, &hit_norm_v4, best_edge_t, dist_gap, part_data, prim_desc, tri_header, best_t_ptr, layer_index);
    return (plane_only == 0 && *best_t_ptr < 1.0f) ? 1 : 0;
}

/* 0x00152D90 */
s32 MeshIntersect_SweepTriangleSimple(void *out_hit, const void *capsule_raw, const StaVec4f *verts, void *tri_header, const StaMat44 *world_mat, s32 tri_index, s32 double_sided) {
    StaMeshModelSweepHit *hit_out = MeshIntersect_ModelHitMut(out_hit);
    const StaMeshSweepCapsule *capsule = MeshIntersect_CapsuleConst(capsule_raw);
    StaMeshTriHeader *hdr = MeshIntersect_TriHeaderMut(tri_header);
    sceVu0FVECTOR tri_norm;
    sceVu0FVECTOR contact_pt;
    sceVu0FVECTOR edge_norm_vec;
    StaVec4f edge_contact;
    StaVec4f edge_normal;
    f32 plane_t = 0.0f;
    f32 plane_dist = 0.0f;
    f32 best_edge_t = 2.0f;
    f32 dist_gap;
    s32 plane_status;

    plane_status = MeshIntersect_TestTrianglePlaneAndAngle(capsule_raw, hdr, world_mat, verts, tri_index, double_sided, contact_pt, tri_norm, &plane_t, &plane_dist);
    if (plane_status == 0) {
        return 0;
    }

    if (plane_status == 1) {
        MeshIntersect_StoreVec(&hit_out->pos, contact_pt);
        MeshIntersect_StoreVec(&hit_out->normal, tri_norm);
        hit_out->hit_t = plane_t;
        hit_out->dist = plane_dist;
        hdr->frame_stamp = (s16)(gFrameCounter - 1u);
        return 1;
    }

    if (MeshIntersect_SweepTriangleEdges(capsule_raw, verts, tri_index, &edge_contact, &edge_normal, &best_edge_t) == 0) {
        return 0;
    }

    memcpy(&hit_out->pos, &edge_contact, sizeof(StaVec4f));
    memcpy(&hit_out->normal, &edge_normal, sizeof(StaVec4f));
    hit_out->hit_t = best_edge_t;

    MeshIntersect_LoadVec(edge_norm_vec, &hit_out->normal);
    dist_gap = capsule->radius - sqrtf(sceVu0InnerProduct(edge_norm_vec, edge_norm_vec));
    if (dist_gap < 0.0f) {
        dist_gap = 0.0f;
    }
    sceVu0Normalize(edge_norm_vec, edge_norm_vec);
    MeshIntersect_StoreVec(&hit_out->normal, edge_norm_vec);
    hit_out->dist = dist_gap;
    hdr->frame_stamp = (s16)(gFrameCounter - 1u);
    return 1;
}

static u32 GfxPool_GetCount(const StaGfxPoolSlot *pool) {
    return (pool->pool_meta >> 8) & 0x00FFFFFFu;
}

static void GfxPool_SetCount(StaGfxPoolSlot *pool, u32 new_count) {
    pool->pool_meta = (pool->pool_meta & 0xFFu) | ((new_count & 0x00FFFFFFu) << 8);
}

static void GfxPool_MoveBytes(void *dst, const void *src, s32 elem_count, u32 stride, const void *base_ptr) {
    if (((((uintptr_t)base_ptr) | stride) & 0xFu) == 0u) {
        s32 byte_count = (s32)stride * elem_count;
        if (byte_count > 0x1400) {
            FlushCache(0);
            Dma_CopyBuffer(dst, src, byte_count / 16);
            return;
        }
        memcpy(dst, src, (size_t)byte_count);
        return;
    }
    memcpy(dst, src, (size_t)(elem_count * (s32)stride));
}

static void GfxPool_EnsureCapacity(StaGfxPoolSlot *pool) {
    u32 stride = pool->elem_stride;
    u32 count = GfxPool_GetCount(pool);
    u32 cap = pool->byte_size / stride;

    if (count == cap) {
        s32 needed = (s32)(count * 2u) * (s32)stride;
        s32 free_bytes = BatchSummary_GetFreeSpace(pool->summary);

        if (free_bytes < needed) {
            needed = free_bytes;
            if (free_bytes < (s32)(pool->byte_size + stride)) {
                return;
            }
        }
        BatchSummary_GrowOrReallocChunk(pool->summary, pool, needed);
    }
}

/* 0x001531A0 */
void GfxPool_ReleaseChunk(void *pool_ctx, void *chunk_handle) {
    StaGfxPoolSlot *pool = MeshIntersect_GfxPoolMut(pool_ctx);
    u8 pool_type = (u8)(pool->pool_meta & 0xFFu);

    if (pool_type == 1u) {
        const u8 *chunk_bytes = chunk_handle;
        s32 byte_offset = (s32)(chunk_bytes - pool->data_base);
        u32 stride = pool->elem_stride;
        s32 elem_idx = byte_offset / (s32)stride;
        u32 count = GfxPool_GetCount(pool);
        s32 tail_count = (s32)count - elem_idx - 1;

        if (tail_count != 0) {
            u8 *dst = pool->data_base + byte_offset;
            GfxPool_MoveBytes(dst, dst + stride, tail_count, stride, pool->data_base);
        }
        GfxPool_SetCount(pool, count - 1u);
        return;
    }

    if (pool_type == 2u) {
        StaGfxPoolSlot *node = MeshIntersect_GfxPoolMut(chunk_handle);

        if (pool->next == node) {
            pool->next = node->prev;
        }
        node->prev->next = node->next;
        node->next->prev = node->prev;
        BatchSummary_AddChunk(pool->summary, chunk_handle);
        GfxPool_SetCount(pool, GfxPool_GetCount(pool) - 1u);
    }
}

/* 0x00153360 */
void GfxPool_InsertChunk(void *pool_slot, void *insert_pos, void *chunk_handle) {
    StaGfxPoolSlot *pool = MeshIntersect_GfxPoolMut(pool_slot);
    u8 pool_type = (u8)(pool->pool_meta & 0xFFu);

    if (pool_type == 1u) {
        u8 *insert_bytes = insert_pos;
        s32 byte_offset = (s32)(insert_bytes - pool->data_base);
        u32 stride = pool->elem_stride;
        s32 insert_idx;
        u32 count;
        s32 shift_count;

        GfxPool_EnsureCapacity(pool);
        count = GfxPool_GetCount(pool);
        insert_idx = byte_offset / (s32)stride;
        shift_count = (s32)count - insert_idx;
        if (shift_count != 0) {
            u8 *src = pool->data_base + byte_offset;
            GfxPool_MoveBytes(src + stride, src, shift_count, stride, pool->data_base);
        }
        memcpy(pool->data_base + byte_offset, chunk_handle, stride);
        GfxPool_SetCount(pool, count + 1u);
        return;
    }

    if (pool_type == 2u) {
        StaGfxPoolSlot *anchor = MeshIntersect_GfxPoolMut(insert_pos);
        StaGfxPoolSlot *node = MeshIntersect_GfxPoolMut(chunk_handle);

        node->pool_meta = (node->pool_meta & 0xFFFFFF00u) | 2u;
        node->prev = anchor->prev;
        node->next = anchor;
        if (anchor->prev == pool) {
            pool->next = node;
        } else {
            anchor->prev->next = node;
        }
        anchor->prev = node;
        GfxPool_SetCount(pool, GfxPool_GetCount(pool) + 1u);
    }
}

/* 0x001535B0 */
void GfxPool_RegisterChunk(void *pool_ctx, void *chunk_handle) {
    StaGfxPoolSlot *pool = MeshIntersect_GfxPoolMut(pool_ctx);
    u8 pool_type = (u8)(pool->pool_meta & 0xFFu);

    if (pool_type == 1u) {
        u32 count;
        u32 stride = pool->elem_stride;

        GfxPool_EnsureCapacity(pool);
        count = GfxPool_GetCount(pool);
        memcpy(pool->data_base + (count * stride), chunk_handle, stride);
        GfxPool_SetCount(pool, count + 1u);
        return;
    }

    if (pool_type == 2u) {
        GfxPool_InsertChunk(pool_ctx, pool_ctx, chunk_handle);
    }
}

/* 0x001536F0 */
void GfxPool_InitArenaSlot(void *heap_base, void *pool_slot) {
    StaGfxPoolSlot *pool = MeshIntersect_GfxPoolMut(pool_slot);

    pool->pool_meta = (pool->pool_meta & 0xFFFFFF00u) | 2u;
    GfxPool_SetCount(pool, 0u);
    pool->prev = pool;
    pool->next = pool;
    pool->summary = heap_base;
}

static void GfxSetup_EmitQword(u64 low_qword, u64 high_qword) {
    u64 qword_pair[2];
    u8 *dst = gScratchHeapCursor;

    qword_pair[0] = low_qword;
    qword_pair[1] = high_qword;
    gScratchHeapCursor = dst + 0x10;
    memcpy(dst, qword_pair, sizeof(qword_pair));
}

/* 0x00153740 */
void GfxSetup_EmitFrameBegin(void) {
    GfxSetup_BuildDisplayEnvPacket();
    GsDma_EndPacket();
}

/* 0x00153770 */
void GfxSetup_BuildDisplayEnvPacket(void) {
    u64 env_frame;
    u64 env_zbuf;
    u64 env_scissor;
    u8 *packet_base;
    s32 total_qwc;
    s32 payload_qwc;
    u32 vif_qwc;
    u64 dma_words[2];
    u64 gif_words[2];

    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    packet_base = gScratchHeapCursor;
    gScratchHeapPrevCursor = packet_base;
    gScratchHeapCursor = packet_base + 0x20;

    if (gAnimActiveSlotIndex != 0u) {
        env_frame = gGfxMainDisplayPair.frame_env_b;
        env_zbuf = gGfxMainDisplayPair.zbuf_env_b;
        env_scissor = gGfxMainDisplayPair.scissor_env_b;
    } else {
        env_frame = gGfxMainDisplayPair.frame_env_a;
        env_zbuf = gGfxMainDisplayPair.zbuf_env_a;
        env_scissor = gGfxMainDisplayPair.scissor_env_a;
    }

    GfxSetup_EmitQword(env_frame, 0x4Cu);
    GfxSetup_EmitQword(env_zbuf, 0x40u);
    GfxSetup_EmitQword(env_scissor, 0x18u);
    GfxSetup_EmitQword(env_frame, 0x4Du);
    GfxSetup_EmitQword(env_zbuf, 0x41u);
    GfxSetup_EmitQword(env_scissor, 0x19u);

    GfxSetup_EmitQword(0x50000ULL, 0x48ULL);
    GfxSetup_EmitQword(0ULL, 9ULL);
    GfxSetup_EmitQword(0x48ULL, 0x43ULL);

    total_qwc = (s32)(gScratchHeapCursor - packet_base) / 16;
    payload_qwc = total_qwc - 2;
    vif_qwc = (u32)(payload_qwc + 1);

    dma_words[0] = (u64)(0x10000000u | vif_qwc);
    dma_words[1] = (u64)(0x51000000u | vif_qwc) << 32;
    gif_words[0] = 0x1000000000008000ULL | (u64)(u32)payload_qwc;
    gif_words[1] = 0xEu;

    memcpy(packet_base, dma_words, sizeof(dma_words));
    memcpy(packet_base + 0x10, gif_words, sizeof(gif_words));
}

static void GfxSetup_DrawFullscreenQuadWithColor(u32 rgba) {
    u8 *packet_base;
    s32 offset_qwc;

    if (gScratchHeapCursor != NULL) {
        GsDma_FlushActivePacket();
    }

    gGfxLayerTop = gGfxLayerBase + 0x1C0;
    gGfxLayerStack[gGfxLayerDepth] = gGfxLayerTop;
    gGfxLayerDepth += 1;
    offset_qwc = (s32)(gGfxLayerTop - gGfxLayerBase) / 32;
    gGfxAltViewportFlag = ((u32)offset_qwc < 0x660u) ? 1u : 0u;

    if (gScratchHeapCursor == NULL) {
        gScratchHeapCursor = gScratchHeapBase;
    }
    packet_base = gScratchHeapCursor;
    gScratchHeapPrevCursor = packet_base;
    gScratchHeapCursor = packet_base + 0x20;

    GfxSetup_EmitQword(0x30000ULL, 0x47ULL);
    GfxSetup_EmitQword(0x3A000118ULL, 0x4EULL);
    GsDma_EndPacket();

    GfxPacket_EmitColoredRect(0, 0, 640, 448, rgba);
    if (gScratchHeapCursor != NULL) {
        GsDma_FlushActivePacket();
    }

    gGfxLayerDepth -= 1;
    gGfxLayerTop = gGfxLayerStack[gGfxLayerDepth];
    offset_qwc = (s32)(gGfxLayerTop - gGfxLayerBase) / 32;
    gGfxAltViewportFlag = ((u32)offset_qwc < 0x660u) ? 1u : 0u;
    LightTex_ClearActivePacket();
}

/* 0x00153B50 */
void GfxSetup_DrawFullscreenQuad(u32 rgba) {
    GfxSetup_DrawFullscreenQuadWithColor(rgba);
}

/* 0x00153D80 */
void GfxSetup_ClearFullscreenQuad(void) {
    GfxSetup_DrawFullscreenQuadWithColor(gGfxClearQuadRgba);
}

/* 0x00153FA0 */
s32 MeshCull_CheckSphereVis(const StaVec4f *view_sphere) {
    sceVu0FVECTOR pt;
    sceVu0FMATRIX mat;
    f32 radius = view_sphere->w;
    f32 pt_w;
    f32 out_x_pos;
    f32 out_x_neg;
    f32 out_y_pos;
    f32 out_y_neg;
    f32 in_x_pos;
    f32 in_x_neg;
    f32 in_y_pos;
    f32 in_y_neg;

    MeshIntersect_LoadVec(pt, view_sphere);
    pt[3] = 1.0f;
    MeshIntersect_LoadMat(mat, (gGfxAltViewportFlag != 0u) ? &gCullViewMatrixAlt : &gCullViewMatrixMain);
    sceVu0ApplyMatrix(pt, mat, pt);

    pt_w = pt[3];
    out_x_pos = (pt[0] * gFrustumOuterX) + (pt_w * gFrustumOuterXW);
    out_x_neg = (pt[0] * -gFrustumOuterX) + (pt_w * gFrustumOuterXW);
    out_y_pos = (pt[1] * gFrustumOuterY) + (pt_w * gFrustumOuterYW);
    out_y_neg = (pt[1] * -gFrustumOuterY) + (pt_w * gFrustumOuterYW);

    if ((out_x_pos + radius) < 0.0f || (out_x_neg + radius) < 0.0f || (out_y_pos + radius) < 0.0f || (out_y_neg + radius) < 0.0f || (pt_w + radius) < 0.0f) {
        return -1;
    }
    if ((pt_w - radius) > gMeshCullFarDist) {
        return -1;
    }

    if ((out_x_pos - radius) > 0.0f && (out_x_neg - radius) > 0.0f && (out_y_pos - radius) > 0.0f && (out_y_neg - radius) > 0.0f) {
        return 0;
    }

    in_x_pos = (pt[0] * gFrustumInnerX) + (pt_w * gFrustumInnerXW);
    in_x_neg = (pt[0] * -gFrustumInnerX) + (pt_w * gFrustumInnerXW);
    in_y_pos = (pt[1] * gFrustumInnerY) + (pt_w * gFrustumInnerYW);
    in_y_neg = (pt[1] * -gFrustumInnerY) + (pt_w * gFrustumInnerYW);

    if ((in_x_pos - radius) <= 0.0f || (in_x_neg - radius) <= 0.0f || (in_y_pos - radius) <= 0.0f || (in_y_neg - radius) <= 0.0f) {
        return 2;
    }
    return 1;
}
