/* Map stream channel loading, actor/sub-slot management, and stage light/fog setup. */
#ifndef MAP_MAP_STREAM_H
#define MAP_MAP_STREAM_H

#include "common.h"
#include "types/sta_types.h"

#define STA_MAP_TAG_STAM 0x4D415453u
#define STA_MAP_TAG_PARP 0x61524150u
#define STA_MAP_TAG_OBJI 0x614A424Fu
#define STA_MAP_TAG_CHRA 0x61524843u
#define STA_MAP_TAG_ITEM 0x61455449u
#define STA_MAP_TAG_LTDL 0x6144544Cu
#define STA_MAP_TAG_FOGA 0x61474F46u
#define STA_MAP_TAG_EFFA 0x61464645u
#define STA_MAP_TAG_LTPL 0x6150544Cu
#define STA_MAP_TAG_SE_A 0x615F4553u
#define STA_MAP_TAG_SFXB 0x62584653u
#define STA_MAP_TAG_GRPA 0x61505247u
#define STA_MAP_TAG_SCRA 0x61524353u
#define STA_MAP_TAG_SYSA 0x61535953u
#define STA_MAP_TAG_ROUT 0x54554F52u
#define STA_MAP_TAG_MSGA 0x6147534Du
#define STA_MAP_TAG_OMDA 0x61444D4Fu

void MapStream_ApplyUnitFovScale(const void *channel_unit);
StaLightEnvSlot *ChannelRegistry_GetLightSlot(const StaChannelUnit *unit, s32 slot_index);
void ChannelRegistry_RebuildUnitLightRigs(StaChannelUnit *unit);
void MapStream_UpdateSubSlotVisibility(void *channel_unit);
void MapStream_UpdateChannelActors(void *channel_unit);
void MapStream_ResetChannelNodes(void *channel_unit);
void MapStream_StepChannelFrame(void *channel_unit, f32 delta_time);
void MapStream_ApplyChannelOffset(void *channel_unit, const StaVec4f *offset);
void MapStream_RebaseWorldOrigin(void);
void MapStream_ResolveHeaderPointers(void *channel_unit);
void MapStream_GetChannelAnchorPos(const void *channel_unit, StaVec4f *out_pos);
void MapStream_TransitionToArea(void *channel_unit, const void *transition_desc, s32 load_now);
void MapStream_ReleaseChannelHandle(void *channel_handle);
void MapStream_ShutdownAllChannels(void);
void PortalGate_ExtractEntryTransform(
    const void *portal_entry,
    StaVec4f *out_position,
    StaVec4f *out_rotation,
    StaVec4f *out_scale
);
void PortalGate_BuildEntryMatrix(StaMat44 *out_matrix, const void *portal_entry);
void MapStream_SpawnChannelSubNodes(void *channel_unit);
void MapStream_SpawnEffectsAndItems(void *channel_unit, void *target_unit);
void MapStream_ClearChannelMasks(void *channel_unit);
void *MapStream_ParseChunkTable(void *channel_unit, void *chunk_root);
void MapStream_InitLoadedChannel(void *channel_unit, void *target_unit);
void MapStream_FinishChannelInit(void *channel_handle);
void MapStream_BindLoadedChannel(void *channel_handle);
void MapStream_FormatAreaPath(s32 area_id, char *out_path, u32 *out_size);
void *MapStream_AllocAreaChannel(s32 area_id);
void MapStream_InitChannelFogVolumes(const void *channel_unit, s32 bank_index);
void MapStream_SyncDefaultStageFog(void);
StaStageSlot *StageBank_GetDefaultSlot(void);
void MapStream_InitChannelStageLights(const void *channel_unit, s32 bank_index);
void MapStream_SetArenas(StaStreamArenaSummary *batch_arena, void *model_arena);
f32 ChannelRegistry_GetPortalAnimTime(u32 unit_id, u32 portal_index, u32 sub_mode);
f32 ChannelRegistry_GetSlotAnimTime(u32 unit_id, s32 code_mod, u32 sub_mode);
StaEventTrackMeta *StageBank_FindTrackMeta(u32 channel_id, s32 slot_mod);
StaStageTrackSlot *StageBank_FindTrackSlot(u32 channel_id, s32 slot_mod);
s32 ChannelRegistry_FindMotionSlotIndex(u32 unit_id, s32 code_mod);
void ChannelRegistry_GetSubSlotBoneMatrix(
    u32 unit_id,
    s32 code_mod,
    u32 bone_index,
    StaMat44 *out_matrix
);
void ChannelRegistry_SetMotionMatrix(u32 unit_id, s32 code_mod, const StaMat44 *matrix);
void ChannelRegistry_GetMotionMatrix(u32 unit_id, s32 code_mod, StaMat44 *out_matrix);
void ChannelRegistry_ResetSlotAction(u32 unit_id, s32 code_mod);
void PortalGate_BreakGateNoDrop(u32 channel_id, u32 portal_index);
void ChannelRegistry_StopSlotAction(u32 unit_id, s32 code_mod);
u16 ChannelRegistry_GetTrackControlByte(u32 unit_id, s32 code_mod);
void ChannelRegistry_SetTrackControlByte(u32 unit_id, s32 code_mod, u8 value);
void PortalGate_StepTriggerProximity(
    const void *portal_entry,
    const void *portal_state,
    u32 unit_id,
    u32 portal_index
);

#endif /* MAP_MAP_STREAM_H */
