/* Scene text layout, font glyph lookup, asset/texture registry, and frame dispatch. */
#include "common.h"
#include "types/sta_types.h"
#include "globals.h"
#include "game_protos.h"
#include "entity/scene_registry_core.h"

#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

static u8 *AsByteBuffer(void *opaque) {
    return opaque;
}

static StaFontAuxCodeRange *AsCodeRangeTable(void *opaque) {
    return opaque;
}

static StaFontAuxGlyph *AsGlyphTable(void *opaque) {
    return opaque;
}

static StaScenePackSectionHeader *AsPackSectionHeader(void *opaque) {
    return opaque;
}

static StaSceneTexSlot *AsSceneTexSlotArray(void *opaque) {
    return opaque;
}

static StaSceneAssetGroup *AsSceneAssetGroup(void *opaque) {
    return opaque;
}

static StaSceneAssetEntry *AsSceneAssetEntryArray(void *opaque) {
    return opaque;
}

static StaSceneEntityLayout *AsSceneEntityLayout(StaSceneEntity *entity) {
    void *opaque = entity;
    return opaque;
}

static StaStreamArenaSummary *AsStreamArenaSummary(StaBatchSummary *summary) {
    void *opaque = summary;
    return opaque;
}

static s32 ParseHexNibble(u16 code) {
    if (code >= 0x0030u && code <= 0x0039u) {
        return (s32)(code - 0x0030u);
    }
    if (code >= 0x0061u && code <= 0x0066u) {
        return (s32)(code - 0x0057u);
    }
    if (code >= 0x0041u && code <= 0x0046u) {
        return (s32)(code - 0x0037u);
    }
    return -1;
}

static f32 SceneText_ComputeLineOffsetX(const StaSceneTextDrawDesc *desc, u16 *line_start) {
    u32 align_mode = (u32)(desc->flags & 0x7u);

    if (align_mode == 0u) {
        return 4.0f;
    }
    if (align_mode == 1u) {
        f32 line_width = SceneFont_MeasureLineWidth(line_start, desc->letter_spacing, desc->scale_x, desc->scale_y);
        return 4.0f - (0.5f * line_width);
    }
    if (align_mode == 2u) {
        f32 line_width = SceneFont_MeasureLineWidth(line_start, desc->letter_spacing, desc->scale_x, desc->scale_y);
        return 4.0f - line_width;
    }
    return 0.0f;
}

static u8 SceneText_ComputeCharAlpha(const StaSceneTextDrawDesc *desc, s32 char_index, u8 base_alpha) {
    f32 factor = desc->alpha_scale * (desc->start_alpha - ((f32)char_index * desc->alpha_step));
    f32 scaled_alpha;

    if (factor > 1.0f) {
        factor = 1.0f;
    }
    if (factor < 0.0f) {
        factor = 0.0f;
    }
    scaled_alpha = (f32)base_alpha * factor;
    return (u8)(u32)scaled_alpha;
}

static void SceneText_EmitGlyphQuad(
    const StaSceneTextDrawDesc *desc,
    const StaFontAuxGlyph *glyph,
    f32 offset_x,
    f32 offset_y,
    u32 packed_rgba
) {
    f32 font_scale = gSceneFontDesignSize / 22.0f;
    f32 quad_x0 = desc->pos_x + offset_x;
    f32 quad_y0 = desc->pos_y + offset_y;
    f32 glyph_w = (f32)(u16)glyph->advance_x;
    f32 quad_x1 = quad_x0 + (font_scale * (desc->scale_y * (glyph_w * desc->scale_x)));
    f32 quad_y1 = quad_y0 + (gSceneFontDesignSize * desc->scale_x);
    StaTexEntry *tex_entry = gSceneFontTexEntries[glyph->tex_slot];
    f32 tex_w = (f32)(1u << (u32)((tex_entry->tex0 >> 26) & 0xFu));
    f32 tex_h = (f32)(1u << (u32)((tex_entry->tex0 >> 30) & 0xFu));
    StaSceneGlyphQuad *quad = &gSceneGlyphQuads[gSceneGlyphQuadCount];

    quad->tex_entry = tex_entry;
    quad->pos_x0 = quad_x0;
    quad->pos_y0 = quad_y0;
    quad->pos_x1 = quad_x1;
    quad->pos_y1 = quad_y1;
    quad->tex_u0 = (s16)(s32)(glyph->tex_u0 * tex_w);
    quad->tex_v0 = (s16)(s32)(glyph->tex_v0 * tex_h);
    quad->tex_u1 = (s16)(s32)((tex_w * (glyph->tex_u1 - glyph->tex_u0)) - 0.5f);
    quad->tex_v1 = (s16)(s32)((tex_h * (glyph->tex_v1 - glyph->tex_v0)) - 0.5f);
    quad->rgba = packed_rgba;
    gSceneGlyphQuadCount += 1;
}

static f32 SceneText_AdvanceCursorX(const StaSceneTextDrawDesc *desc, const StaFontAuxGlyph *glyph, f32 offset_x) {
    if ((desc->flags & 0x10u) != 0u) {
        return offset_x + (f32)desc->letter_spacing;
    }
    {
        f32 font_scale = gSceneFontDesignSize / 22.0f;
        f32 glyph_w = (f32)(u16)glyph->advance_x;
        f32 scaled_w = font_scale * (desc->scale_y * (glyph_w * desc->scale_x));
        return offset_x + (f32)(desc->letter_spacing + 2) + scaled_w;
    }
}

u32 SceneText_DrawString(const StaSceneTextDrawDesc *desc, u32 rgba) {
    u16 *cursor = NULL;
    u8 rgba_bytes[4];
    f32 offset_x;
    f32 offset_y = 0.0f;
    s32 char_index = 0;
    u32 has_partial_alpha = 0u;
    u16 code = 0xFFFFu;

    if (desc->char_count == 0u || desc->text == NULL) {
        return 0u;
    }
    memcpy(rgba_bytes, &rgba, sizeof(rgba_bytes));

    if (desc->is_wide == 0u) {
        Font_ConvertAsciiToWide(gSceneFontWideBuf, 0x800, desc->text, (s32)desc->char_count);
        cursor = gSceneFontWideBuf;
    } else if (desc->is_wide == 1u) {
        cursor = desc->text;
    }

    offset_x = SceneText_ComputeLineOffsetX(desc, cursor);

    while (code != 0u) {
        u8 saved_alpha = rgba_bytes[3];
        u32 packed_rgba;

        cursor = SceneFont_ConsumeColorTags(cursor, rgba_bytes);
        code = *cursor;
        rgba_bytes[3] = SceneText_ComputeCharAlpha(desc, char_index, saved_alpha);
        has_partial_alpha = (rgba_bytes[3] < 0x80u) ? 1u : 0u;

        if ((desc->flags & 0x08u) == 0u && code == 0x000Au) {
            offset_x = SceneText_ComputeLineOffsetX(desc, cursor + 1);
            offset_y += 24.0f * desc->scale_x;
            cursor += 1;
            continue;
        }
        if (desc->max_width != 0u && offset_x > (f32)desc->max_width) {
            offset_x = SceneText_ComputeLineOffsetX(desc, cursor);
            offset_y += 24.0f * desc->scale_x;
        }
        if (code != 0u) {
            StaFontAuxGlyph *glyph = SceneFont_FindGlyph(gSceneFontTable, code);

            char_index += 1;
            if (glyph == NULL) {
                glyph = SceneFont_FindGlyph(gSceneFontTable, 0xFF1Fu);
            }
            if (glyph != NULL) {
                memcpy(&packed_rgba, rgba_bytes, sizeof(packed_rgba));
                SceneText_EmitGlyphQuad(desc, glyph, offset_x, offset_y, packed_rgba);
                offset_x = SceneText_AdvanceCursorX(desc, glyph, offset_x);
            }
            rgba_bytes[3] = saved_alpha;
            if ((desc->flags & 0x08u) == 0u && code == 0x3002u) {
                offset_x = SceneText_ComputeLineOffsetX(desc, cursor + 1);
                offset_y += 24.0f * desc->scale_x;
            }
        }
        cursor += 1;
    }
    return has_partial_alpha;
}

void SceneFont_Init(StaBatchSummary *summary) {
    u32 out_flags = 0u;
    u8 *font_bytes;

    gSceneFontArchiveSummary = summary;
    Archive_LoadAssetByHash(0x84A34CE9u, summary, &gSceneFontTexBank, &out_flags);
    Archive_LoadAssetByHash(0x84A23D27u, summary, &gSceneFontDataHandle, &out_flags);

    gSceneFontTexEntries[0] = TexManager_FindInBank(Tex_HashName("sta_font_00"), gSceneFontTexBank);
    gSceneFontTexEntries[1] = TexManager_FindInBank(Tex_HashName("sta_font_01"), gSceneFontTexBank);
    gSceneFontTexEntries[2] = TexManager_FindInBank(Tex_HashName("sta_font_02"), gSceneFontTexBank);

    gSceneFontTable = *gSceneFontDataHandle;
    font_bytes = AsByteBuffer(gSceneFontTable);
    gSceneFontTable->ranges.table = AsCodeRangeTable(font_bytes + gSceneFontTable->ranges.offset);
    gSceneFontTable->glyphs.entries = AsGlyphTable(font_bytes + gSceneFontTable->glyphs.offset);
}

StaFontAuxGlyph *SceneFont_FindGlyph(const StaSceneFontTable *font, u32 char_code) {
    u32 code = char_code & 0xFFFFu;
    s32 low;
    s32 high;

    if (font == NULL) {
        return NULL;
    }
    low = 0;
    high = (s32)font->range_count - 1;
    while (low <= high) {
        s32 mid = (low + high) / 2;
        const StaFontAuxCodeRange *range = &font->ranges.table[mid];

        if (code < range->start_code) {
            high = mid - 1;
        } else if (code > range->end_code) {
            low = mid + 1;
        } else {
            u32 glyph_index = (u32)range->base_glyph_index + (code - (u32)range->start_code);
            return &font->glyphs.entries[glyph_index];
        }
    }
    return NULL;
}

f32 SceneFont_MeasureLineWidth(u16 *text, s32 letter_spacing, f32 scale_x, f32 scale_y) {
    f32 total_width = 0.0f;

    while (*text != 0x000Au && *text != 0u) {
        u8 tag_rgba[4];
        StaFontAuxGlyph *glyph;

        text = SceneFont_ConsumeColorTags(text, tag_rgba);
        glyph = SceneFont_FindGlyph(gSceneFontTable, *text);
        if (glyph == NULL) {
            glyph = SceneFont_FindGlyph(gSceneFontTable, 0xFF1Fu);
        }
        if (glyph != NULL) {
            f32 font_scale = gSceneFontDesignSize / 22.0f;
            f32 glyph_w = (f32)(u16)glyph->advance_x;
            f32 char_w = (f32)(letter_spacing + 2) + (font_scale * (scale_y * (glyph_w * scale_x)));

            total_width += char_w;
        }
        text += 1;
    }
    return total_width;
}

u16 *SceneFont_ConsumeColorTags(u16 *text, u8 *out_rgba) {
    while (text[0] == '#') {
        u16 next = text[1];

        text += 1;
        if (next == '#') {
            return text;
        }
        if (next == 'c' || next == 'C') {
            text = SceneFont_ParseColorCode(text + 1, out_rgba);
        } else {
            return text;
        }
    }
    return text;
}

u16 *SceneFont_ParseColorCode(u16 *text, u8 *out_rgba) {
    u16 first = text[0];

    if ((u16)(first - 0x0100u) < 0x0100u) {
        s32 channel;

        for (channel = 3; channel >= 0; channel--) {
            u16 token = text[0];

            if ((u16)(token - 0x0100u) >= 0x0100u) {
                return text;
            }
            out_rgba[channel] = (u8)(token - 0x0100u);
            text += 1;
        }
        return text;
    }
    {
        s32 first_nibble = ParseHexNibble(first);
        u8 nibbles[8];
        s32 idx;

        if (first_nibble < 0) {
            return text;
        }
        memset(nibbles, 0, sizeof(nibbles));
        nibbles[0] = (u8)first_nibble;
        text += 1;
        for (idx = 1; idx < 8; idx++) {
            s32 nibble = ParseHexNibble(text[0]);

            if (nibble < 0) {
                return text;
            }
            nibbles[idx] = (u8)nibble;
            text += 1;
        }
        out_rgba[0] = (u8)((nibbles[0] << 4) | nibbles[1]);
        out_rgba[1] = (u8)((nibbles[2] << 4) | nibbles[3]);
        out_rgba[2] = (u8)((nibbles[4] << 4) | nibbles[5]);
        out_rgba[3] = (u8)((nibbles[6] << 4) | nibbles[7]);
        return text;
    }
}

void Scene_RenderFrameStep(void) {
    Scene_RenderFrame();
}

void Scene_AdvanceFrameTimer(void) {
    gSceneTargetFps = 60;
    gSceneElapsedFrames += 60.0f / (f32)(u32)gSceneTargetFps;
    Scene_UpdateFrame();
}

u8 *Scene_GetScratchPairBuf(void) {
    return gSceneScratchPairBuf;
}

u32 *Script_GetStackBuffer(s32 select_primary) {
    if (select_primary != 0) {
        return &gScriptStack[8];
    }
    return &gScriptStack[72];
}

static void ReleaseEntityTextureEntries(StaSceneEntity *entity) {
    StaSceneEntityLayout *layout = AsSceneEntityLayout(entity);
    u32 group_idx;

    for (group_idx = 0u; group_idx < layout->asset_group_count; group_idx++) {
        StaSceneAssetGroup *group = layout->asset_groups[group_idx];
        u32 entry_idx;

        if (group == NULL) {
            continue;
        }
        for (entry_idx = 0u; entry_idx < group->entry_count; entry_idx++) {
            u32 tex_group_idx = group->entries[entry_idx].tex_group_index;
            StaSceneTexGroup *tex_group = &layout->tex_table.groups[tex_group_idx];
            u32 tex_idx;

            for (tex_idx = 0u; tex_idx < tex_group->tex_count; tex_idx++) {
                void *tex_entry = tex_group->slots[tex_idx].tex_entry;

                if (tex_entry != NULL) {
                    TexManager_ReleaseEntry(tex_entry);
                }
            }
        }
    }
    BatchSummary_AddChunk(gSceneAssetSummary, layout->chunk);
}

static void ReloadEntityTextureBank(StaSceneEntity *entity, u32 tex_bank_hash) {
    StaSceneEntityLayout *layout = AsSceneEntityLayout(entity);
    StaBatchChunk *tex_chunk = NULL;
    u32 chunk_flags = 0u;
    u32 group_idx;

    Archive_LoadAssetByHash(tex_bank_hash, gSceneAssetSummary, &tex_chunk, &chunk_flags);
    for (group_idx = 0u; group_idx < layout->asset_group_count; group_idx++) {
        SceneRegistry_BindTextureGroup(layout->asset_groups[group_idx], &layout->tex_table, tex_chunk);
    }
    layout->chunk = tex_chunk;
    layout->flags = chunk_flags;
}

void SceneRegistry_ReleaseStageTextures(void) {
    ReleaseEntityTextureEntries(&gSceneEntities[3]);
}

void SceneRegistry_ReloadStageExtraBank(void) {
    ReloadEntityTextureBank(&gSceneEntities[3], 0x45E87010u);
}

void SceneRegistry_ReleaseAllTextures(void) {
    ReleaseEntityTextureEntries(&gSceneEntities[2]);
    ReleaseEntityTextureEntries(&gSceneEntities[1]);
    ReleaseEntityTextureEntries(&gSceneEntities[6]);
}

void SceneRegistry_LoadSystemTextures(void) {
    ReloadEntityTextureBank(&gSceneEntities[2], 0x0EBC6141u);
    ReloadEntityTextureBank(&gSceneEntities[1], 0xF732041Du);
    ReloadEntityTextureBank(&gSceneEntities[6], 0x90BC19D0u);
}

void SceneRegistry_LoadEntityAssets(StaSceneEntity *entity, u32 asset_hash) {
    StaSceneEntityLayout *layout = AsSceneEntityLayout(entity);
    StaSceneAssetChunkHandle *chunk_handle = NULL;
    u32 out_flags = 0u;
    StaScenePackSectionHeader *tex_section;
    StaScenePackSectionHeader *asset_section;
    u8 *cursor;
    u32 tex_group_count;
    u32 asset_group_count;
    u32 idx;

    Archive_LoadAssetByHash(asset_hash, gSceneAssetSummary, &chunk_handle, &out_flags);
    tex_section = AsPackSectionHeader(chunk_handle->data);
    tex_group_count = tex_section->count;
    cursor = AsByteBuffer(tex_section + 1);

    for (idx = 0u; idx < tex_group_count; idx++) {
        StaScenePackSectionHeader *group_header = AsPackSectionHeader(cursor);
        StaSceneTexSlot *slots = AsSceneTexSlotArray(group_header + 1);

        layout->tex_table.groups[idx].tex_count = group_header->count;
        layout->tex_table.groups[idx].slots = slots;
        cursor = AsByteBuffer(slots + group_header->count);
    }

    asset_section = AsPackSectionHeader(cursor);
    asset_group_count = asset_section->count;
    cursor = AsByteBuffer(asset_section + 1);

    for (idx = 0u; idx < asset_group_count; idx++) {
        StaSceneAssetGroup *group = AsSceneAssetGroup(cursor);
        StaSceneAssetEntry *entries = AsSceneAssetEntryArray(group + 1);

        layout->asset_groups[idx] = group;
        group->entries = entries;
        cursor = AsByteBuffer(entries + group->entry_count);
    }

    layout->asset_group_count = asset_group_count;
    layout->raw_data = chunk_handle;
}

void SceneRegistry_InitWorldAssets(StaBatchSummary *summary) {
    gSceneAssetSummary = summary;

    SceneRegistry_LoadEntityAssets(&gSceneEntities[0], 0x13BCC6E4u);
    ReloadEntityTextureBank(&gSceneEntities[0], 0x13BD5472u);

    SceneRegistry_LoadEntityAssets(&gSceneEntities[5], 0x9D2D9756u);
    ReloadEntityTextureBank(&gSceneEntities[5], 0x9D2C05C0u);

    SceneRegistry_LoadEntityAssets(&gSceneEntities[4], 0x0178F67Du);
    ReloadEntityTextureBank(&gSceneEntities[4], 0x017964EBu);

    SceneRegistry_LoadEntityAssets(&gSceneEntities[2], 0x0EBDF3D7u);
    SceneRegistry_LoadEntityAssets(&gSceneEntities[1], 0xF733968Bu);
    SceneRegistry_LoadEntityAssets(&gSceneEntities[6], 0x90BD8B46u);
    SceneRegistry_LoadEntityAssets(&gSceneEntities[3], 0x45E9E286u);

    HudStatus_SetArenaHandle(gSceneAssetSummary);
    SceneOps_SetArenaSummary(gSceneAssetSummary);
    SceneOps_SetActiveSummary(gSceneAssetSummary);
    HudStatus_NoopStub();
    SoundBank_SetArena(AsStreamArenaSummary(gSceneAssetSummary));
}

s32 SceneRegistry_BindTextureGroup(StaSceneAssetGroup *group, StaSceneTexTable *tex_table, void *tex_bank) {
    u32 entry_idx;

    if (group == NULL) {
        return 1;
    }
    for (entry_idx = 0u; entry_idx < group->entry_count; entry_idx++) {
        u32 tex_group_idx = group->entries[entry_idx].tex_group_index;
        StaSceneTexGroup *tex_group = &tex_table->groups[tex_group_idx];
        u32 tex_idx;

        for (tex_idx = 0u; tex_idx < tex_group->tex_count; tex_idx++) {
            StaSceneTexSlot *slot = &tex_group->slots[tex_idx];
            u64 tex_hash = slot->tex_hash;

            slot->tex_entry = NULL;
            if (tex_hash != 0xFFFFFFFFFFFFFFFFULL && tex_hash != 0ULL) {
                if (tex_bank != NULL) {
                    slot->tex_entry = TexManager_FindInBank(tex_hash, tex_bank);
                } else {
                    slot->tex_entry = TexManager_FindGlobal(tex_hash);
                }
            }
        }
    }
    return 0;
}

void ScriptStack_Reset(void) {
    gScriptStackDepth = 0;
}

void GfxFade_SetScreenTint(const StaVec4f *tint) {
    gSceneScreenTint.x = tint->x;
    gSceneScreenTint.y = tint->y;
    gSceneScreenTint.z = tint->z;
    gSceneScreenTint.w = tint->w;
}

static void DispatchSceneRenderCallback(StaSceneModeHandler handler) {
    if (handler != NULL) {
        gSceneDrawSlotA = 0u;
        gSceneDrawSlotB = 0u;
        handler(&gSceneControlState);
        MovieUi_FlushDrawQueue();
    }
}

void Scene_RenderFrame(void) {
    u32 primary_fade_in;
    u32 sub_fade_in;

    GsDma_BeginPacketLayer(5, 0u);
    ScratchAllocator_AdvanceMarker();
    GsDma_WriteRegPair(0x42u, 0x44u);
    GsDma_EndPacket();

    primary_fade_in = (gSceneCurrentMode == 0x12 || gSceneCurrentMode == 0x28) ? 0u : 1u;
    SceneOps_StepFadeOverlay(primary_fade_in, &gScenePrimaryFadeAlpha, 0.0f, 64.0f, 4.0f);

    sub_fade_in = ((u32)gSceneControlState.flags >> 4) & 1u;
    SceneOps_StepFadeOverlay(sub_fade_in, &gSceneSubFadeAlpha, 0.0f, 128.0f, 2.0f);

    DispatchSceneRenderCallback(gSceneModePreDrawTable[gSceneCurrentMode]);

    SceneOps_UpdateOverlayBars();
    HudGauge_DrawModeLabel(gSceneCurrentMode, (s32)gSceneControlState.sub_mode);
    MovieUi_FlushDrawQueue();

    DispatchSceneRenderCallback(gSceneModeDrawTable[gSceneCurrentMode]);

    if ((gSceneControlState.flags & 0x08u) != 0u) {
        gSceneControlState.flags = (u8)(gSceneControlState.flags & ~0x08u);
    } else {
        u32 brightness = ((((SystemConfig_GetOptionByte0() & 0xFFu) - 0x20u) << 1) + 0x80u) & 0xFFu;

        SceneOps_StepFadeOverlay((u32)gSceneControlState.overlay_fade_active, &gSceneMasterFadeAlpha, 0.0f, 64.0f, 4.0f);
        if (gSceneControlState.overlay_fade_active != 0u) {
            gSceneModeDrawTable[0](&gSceneControlState);
            MovieUi_DrawLogoFrame(0);
            MovieUi_FlushDrawQueue();
        }
        SceneOps_UpdateTransitionFade(&gSceneControlState);
        MovieUi_DrawLogoFrame(0);
        MovieUi_FlushDrawQueue();
        GsDma_DrawScreenBrightness(brightness);

        if (gSceneScreenTint.w > 0.0f) {
            u8 tint_rgba[4];

            tint_rgba[0] = (u8)(s32)(gSceneScreenTint.x / 2.0f);
            tint_rgba[1] = (u8)(s32)(gSceneScreenTint.y / 2.0f);
            tint_rgba[2] = (u8)(s32)(gSceneScreenTint.z / 2.0f);
            tint_rgba[3] = (u8)(s32)(gSceneScreenTint.w / 2.0f);
            MovieUi_DrawFullscreenQuad(0, gMovieOverlaySrcRect, gMovieOverlayTexRect, tint_rgba, 0, 0.0f);
            MovieUi_FlushDrawQueue();
        }
    }
    DrawLayer_Pop();
}

void Scene_UpdateFrame(void) {
    LoadingScreen_BeginTimer();
    SceneOps_PollModeInput(&gSceneControlState);

    if (gSceneControlState.mode == 0u) {
        gSceneControlState.input_buttons = 0u;
    }
    if (gSceneControlState.suspend_update == 0u) {
        gSceneModeUpdateTable[gSceneCurrentMode](&gSceneControlState);
    }
    if (gSceneControlState.overlay_fade_active != 0u) {
        gSceneModeUpdateTable[0](&gSceneControlState);
    }

    gSceneControlState.input_buttons = 0u;
    SceneOps_StepActiveMode(&gSceneControlState);
    MovieSound_UpdateStream();
    LoadingScreen_EndTimer();
}

void Scene_SetOverlayMaskBits(u32 mask_bits) {
    gSceneOverlayMask |= mask_bits;
}

u32 Scene_GetPendingMode(void) {
    return (u32)gSceneControlState.pending_mode;
}

void SoundUi_PlayActionCue(u32 action_code) {
    if (gSceneCurrentMode == 0x12) {
        gSceneControlState.action_cue = (u8)action_code;
    }
}
