/* Scene text layout, font glyph lookup, asset/texture registry, and frame dispatch. */
#ifndef STA_ENTITY_SCENE_REGISTRY_CORE_H
#define STA_ENTITY_SCENE_REGISTRY_CORE_H

#include "common.h"
#include "types/sta_types.h"

u32 SceneText_DrawString(const StaSceneTextDrawDesc *desc, u32 rgba);
void SceneFont_Init(StaBatchSummary *summary);
StaFontAuxGlyph *SceneFont_FindGlyph(const StaSceneFontTable *font, u32 char_code);
f32 SceneFont_MeasureLineWidth(u16 *text, s32 letter_spacing, f32 scale_x, f32 scale_y);
u16 *SceneFont_ConsumeColorTags(u16 *text, u8 *out_rgba);
u16 *SceneFont_ParseColorCode(u16 *text, u8 *out_rgba);
void Scene_RenderFrameStep(void);
void Scene_AdvanceFrameTimer(void);
u8 *Scene_GetScratchPairBuf(void);
u32 *Script_GetStackBuffer(s32 select_primary);
void SceneRegistry_ReleaseStageTextures(void);
void SceneRegistry_ReloadStageExtraBank(void);
void SceneRegistry_ReleaseAllTextures(void);
void SceneRegistry_LoadSystemTextures(void);
void SceneRegistry_LoadEntityAssets(StaSceneEntity *entity, u32 asset_hash);
void SceneRegistry_InitWorldAssets(StaBatchSummary *summary);
s32 SceneRegistry_BindTextureGroup(StaSceneAssetGroup *group, StaSceneTexTable *tex_table, void *tex_bank);
void ScriptStack_Reset(void);
void GfxFade_SetScreenTint(const StaVec4f *tint);
void Scene_RenderFrame(void);
void Scene_UpdateFrame(void);
void Scene_SetOverlayMaskBits(u32 mask_bits);
u32 Scene_GetPendingMode(void);
void SoundUi_PlayActionCue(u32 action_code);

#endif /* STA_ENTITY_SCENE_REGISTRY_CORE_H */
