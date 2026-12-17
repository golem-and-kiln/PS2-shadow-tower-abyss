/* Scene control state transitions, fade overlays, prompt playback, and save slot UI callbacks. */
#ifndef STA_ENTITY_SCENE_REGISTRY_OPS_H
#define STA_ENTITY_SCENE_REGISTRY_OPS_H

#include "common.h"
#include "types/sta_types.h"

#define STA_SCENE_SLOT_DIM_RGBA 0x80404080u

void SceneOps_InitControlState(u32 initial_pending_mode);
void SceneOps_SetArenaSummary(void *summary);
void SceneOps_StepActiveMode(StaSceneControlState *state);
void SceneOps_StepFadeOverlay(u32 fade_in, f32 *alpha, f32 min_alpha, f32 max_alpha, f32 step);
void SceneOps_UpdateTransitionFade(StaSceneControlState *state);
void SceneOps_UpdateOverlayBars(void);
void SceneOps_PollModeInput(StaSceneControlState *state);
u32 SceneTrack_ControlPlayback(void *track_entry, s32 mode);
void SceneTrack_UpdatePrompt(void);
void SceneOps_SetActiveSummary(void *summary);
u32 SceneTrack_StepPrompt(void *track_entry, s32 mode);
void ScriptSystem_ClearEventFlags(void);
u32 SceneTrack_ShowResourcePrompt(u32 resource_id);
f32 SceneOps_GetSaveMenuAlpha(void);
void SceneOps_InitSaveMenuState(void *menu_state, s32 slot_index, s32 status_mode, void *on_confirm, void *on_update, f32 scale);
void SceneOps_UpdateSaveMenuOverlay(StaSceneControlState *state);
void SceneOps_InvokeSaveConfirmCallback(void);
void SceneOps_ApplySaveMenuState(const void *src_state);
void SceneOps_DrawSaveMenuEntry(void *quad_info, u32 entry_id, u32 slot_id, void *userdata);
s32 SceneOps_GetSaveSlotStateId(s32 card_index);
void SceneOps_SetSaveSlotStateId(s32 card_index, s32 state_id);
void SceneOps_UpdateSaveSlotList(StaSceneControlState *state);
void SceneOps_DrawSaveSlotEntry(void *quad_info, u32 entry_id, u32 slot_id, s32 slot_index);

#endif /* STA_ENTITY_SCENE_REGISTRY_OPS_H */
