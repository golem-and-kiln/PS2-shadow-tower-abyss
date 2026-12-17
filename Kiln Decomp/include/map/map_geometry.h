/* Map streaming, channel registry accessors, stage collision queries, and geometry rendering. */
#ifndef MAP_MAP_GEOMETRY_H
#define MAP_MAP_GEOMETRY_H

#include "common.h"
#include "types/sta_types.h"

void MapStream_TickLoader(void);
void MapStream_ResetLoaderState(void);
void MapStream_FlushAndFinalize(void);
s32 MapStream_GetLoadStatus(StaMapStreamStatus *out_status);
void MapStream_RequestAreaLoad(s32 area_id, const StaVec4f *offset, s32 force_reload);
void MapStream_InitLoader(void);

void ChannelRegistry_ClearEffectSlot(u16 entry_id, u16 slot_id);
void ChannelRegistry_AttachEffectModel(u32 unit_id, const StaVec4f *pos, const StaVec4f *rot, const StaVec4f *scale, u16 model_id, u16 entry_id, u32 flags);
void ChannelRegistry_TriggerUnitSlotFlag(StaChannelUnit *channel_unit, s32 use_alt);
void *ChannelRegistry_FindUnitSlot(const void *channel_unit);
void ChannelRegistry_SetUnitHalf8E(s32 unit_id, s32 value);
s16 ChannelRegistry_ResolvePresetIndex(u32 unit_id, s32 preset_id);
u16 ChannelRegistry_GetTrackSlotValue(u32 unit_id, s32 code_mod);
void ChannelRegistry_SpawnTrackEffectNode(s32 unit_id, s32 track_id, StaVec4f *pos, const StaVec4f *rot);
void ChannelRegistry_ApplySubSlotTransform(u32 unit_id, s32 code_mod, const StaMat44 *matrix);
void ChannelRegistry_CopySubSlotTransform(u32 unit_id, s32 code_mod, StaMat44 *out_matrix);
void ChannelRegistry_TriggerSubSlotFlag2(u32 unit_id, s32 code_mod, u32 enabled);
s32 ChannelRegistry_SetUnitColor(u32 unit_id, f32 red, f32 green, f32 blue, f32 alpha);
s32 ChannelRegistry_GetUnitColor(u32 unit_id, f32 *out_red, f32 *out_green, f32 *out_blue, f32 *out_alpha);
s32 ChannelRegistry_SetSlotFlag(u32 unit_id, u32 slot_key, u16 flag_value);

s32 SoundAreaPack_GetActiveSlotCode(u32 *out_unit_id);
s32 SoundAreaPack_GetActiveSubSlotCode(u32 *out_unit_id);
u32 MapGeometry_EvaluateUnitPortalTrigger(StaChannelUnit *channel_unit, u32 portal_index, u32 cond_kind);
void *MapGeometry_FindNearestCell(void *channel_unit, const StaVec4f *pos, void **out_cell);
void *MapGeometry_FindActivePolygon(void *channel_unit, const StaVec4f *pos);

void StageCollision_QueryChannelRayList(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *ray_query, u32 active_flag, s32 hit_limit, s32 *out_count, s32 list_cap, StaActorOpsTraceHit *hit_list);
void StageCollision_QueryChannelRaySimple(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *ray_query, u32 active_flag, s32 hit_limit);
s32 StageCollision_QueryChannelCapsule(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *capsule, u32 mask_param, u32 mode_flags);
s32 StageCollision_QueryChannelRay(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *ray_query, u32 entry_index, u32 mode_flag, u32 mask_byte);
s32 StageCollision_QueryChannelSegmentPoint(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *segment, u32 entry_index, u32 mode_flag, u32 mask_byte);
s32 StageCollision_QueryChannelSegmentPointBatch(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *segment, u32 entry_index, u32 mode_flag, u32 mask_byte);
s32 StageCollision_QueryChannelPortalRay(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *ray_query, u32 active_flag, u32 stop_on_first);
s32 StageCollision_QueryChannelSegment(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *segment, u32 active_flag, u32 mask_byte);
s32 StageCollision_QueryChannelSegmentBatch(StaChannelUnit *unit, StaActorOpsTraceHit *out_hit, const StaVec4f *segment, u32 active_flag, u32 mask_byte);

void MapGeometry_GetSlotBoneTransform(const void *model_hdr, const void *poses, u32 slot_step_idx, StaVec4f *out_vec, StaMat44 *out_mat);
void MapGeometry_RenderChannelPass(StaChannelUnit *channel_unit, StaMapGeomSlotPredicate slot_filter);
s32 MapGeometry_FilterOpaqueSlot(void *anim_chan, u32 mesh_flags);
s32 MapGeometry_FilterAlphaSlot(void *anim_chan, u32 mesh_flags);
void MapGeometry_DrawChannel(StaChannelUnit *channel_unit);

#endif /* MAP_MAP_GEOMETRY_H */
