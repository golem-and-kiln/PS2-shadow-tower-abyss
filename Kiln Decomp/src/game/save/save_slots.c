/* Clean-room C99 semantic decompilation for save/save_slots. */
#include "common.h"
#include "globals.h"
#include "game_protos.h"
#include "hw/ee_regs.h"
#include "save/save_slots.h"

#include <stdio.h>
#include <string.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-non-prototype"
#endif
#include "sdk/ee_sdk.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif


typedef f32 (*FontTexEaseFn)(const StaFontTexKeyframe *keyframe, u32 time_ms);

static const FontTexEaseFn sFontTexEaseTable[6] = {
    FontTex_EaseLinear,
    FontTex_EaseOutQuad,
    FontTex_EaseInQuad,
    FontTex_EaseOutCubic,
    FontTex_EaseInCubic,
    NULL
};

static u16 sFontTexEmptyWide[4] = { 0u, 0u, 0u, 0u };

const StaFontTexSheetDesc *FontTex_GetSheetDesc(const StaFontAuxTexEntry *entry) {
    return (const StaFontTexSheetDesc *)(const void *)entry->desc;
}

u16 *FontTex_GetDescTextWords(const StaFontTexSheetDesc *sheet_desc) {
    const u8 *desc_bytes = (const u8 *)sheet_desc;
    const u8 *text_bytes = desc_bytes + sheet_desc->text_data_offset;
    return (u16 *)(void *)text_bytes;
}

/* Write the three legacy 32-bit offset words into entry->pad_10 on 32-bit layouts. */
static void FontTex_StoreCachedOffsets(StaFontAuxTexEntry *entry, const StaFontTexSheetDesc *sheet_desc) {
    const u8 *desc_bytes = (const u8 *)sheet_desc;
    u32 track_a_word = (u32)(size_t)(desc_bytes + sheet_desc->track_offsets[0]);
    u32 track_b_word = (u32)(size_t)(desc_bytes + sheet_desc->track_offsets[1]);
    u32 text_word = (u32)(size_t)(desc_bytes + sheet_desc->text_data_offset);

    memcpy(&entry->pad_10[0], &track_a_word, sizeof(u32));
    memcpy(&entry->pad_10[4], &track_b_word, sizeof(u32));
    memcpy(&entry->pad_10[8], &text_word, sizeof(u32));
}

StaFontTexAnimPayload *FontTex_GetAnimPayload(StaFontAuxTexEntry *entry) {
    return (StaFontTexAnimPayload *)(void *)entry->payload;
}

/* Resolve an entry's payload pointer as the static text overlay. */
static StaFontTexStaticPayload *FontTex_GetStaticPayload(StaFontAuxTexEntry *entry) {
    return (StaFontTexStaticPayload *)(void *)entry->payload;
}

/* Allocate aligned scratch memory from the font texture arena. */
void *FontTex_AllocScratch(u32 size, s32 align) {
    u8 *cursor = gFontTexManager.arena_cursor;
    u32 cursor_low;
    u32 aligned_low;
    u32 align_delta;

    if (align != 0) {
        cursor_low = (u32)(size_t)cursor;
        aligned_low = FontTex_AlignUp(cursor_low, 16u);
        align_delta = aligned_low - cursor_low;
        cursor += align_delta;
    }
    gFontTexManager.arena_cursor = cursor + size;
    return cursor;
}

/* Configure a texture entry for static text rendering. */
void FontTex_SetupEntryStatic(StaFontAuxTexEntry *entry) {
    const StaFontTexSheetDesc *sheet_desc = FontTex_GetSheetDesc(entry);

    entry->on_tick = FontTex_StepStaticEntry;
    entry->on_upload = FontTex_DrawStaticEntry;
    entry->skip_upload = 1;
    FontTex_StoreCachedOffsets(entry, sheet_desc);
}

/* Configure a texture entry for animated quad rendering and compute normalized UVs. */
void FontTex_SetupEntryAnimated(StaFontAuxTexEntry *entry) {
    const StaFontTexSheetDesc *sheet_desc = FontTex_GetSheetDesc(entry);
    StaFontTexAnimPayload *anim_payload = FontTex_GetAnimPayload(entry);
    const u8 *desc_bytes = (const u8 *)sheet_desc;
    u32 track_a_word = (u32)(size_t)(desc_bytes + sheet_desc->track_offsets[0]);
    u32 text_word = (u32)(size_t)(desc_bytes + sheet_desc->text_data_offset);
    f32 left_coord;
    f32 right_coord;
    f32 top_coord;
    f32 bottom_coord;

    entry->on_tick = FontTex_StepAnimatedEntry;
    entry->on_upload = FontTex_DrawAnimatedEntry;
    entry->skip_upload = 1;
    memcpy(&entry->pad_10[0], &track_a_word, sizeof(u32));
    memcpy(&entry->pad_10[8], &text_word, sizeof(u32));

    left_coord = (f32)sheet_desc->region_meta.bounds.rect_x / 1000.0f;
    right_coord = (f32)(sheet_desc->region_meta.bounds.rect_x + sheet_desc->region_meta.bounds.rect_width) / 1000.0f;
    top_coord = (f32)sheet_desc->region_meta.bounds.rect_y / 1000.0f;
    bottom_coord = (f32)(sheet_desc->region_meta.bounds.rect_y + sheet_desc->region_meta.bounds.rect_height) / 1000.0f;

    anim_payload->quad_uv[0].x = left_coord;
    anim_payload->quad_uv[0].y = top_coord;
    anim_payload->quad_uv[1].x = right_coord;
    anim_payload->quad_uv[1].y = top_coord;
    anim_payload->quad_uv[2].x = left_coord;
    anim_payload->quad_uv[2].y = bottom_coord;
    anim_payload->quad_uv[3].x = right_coord;
    anim_payload->quad_uv[3].y = bottom_coord;
}

/* Evaluate keyframes for an animated quad entry and store vertex positions/colors. */
void FontTex_StepAnimatedEntry(StaFontAuxTexEntry *entry) {
    StaFontTexAnimVert frame_verts[4];
    const StaFontTexSheetDesc *sheet_desc = FontTex_GetSheetDesc(entry);
    StaFontTexAnimPayload *anim_payload = FontTex_GetAnimPayload(entry);
    s32 eval_active;
    s32 vert_index;

    memset(frame_verts, 0, sizeof(frame_verts));
    eval_active = FontTex_EvalAnimFrame((u32)gFontTexManager.accum_ms, sheet_desc, frame_verts);
    entry->skip_upload = (eval_active != 0) ? 0 : 1;

    for (vert_index = 0; vert_index < 4; vert_index = vert_index + 1) {
        u32 color_word = frame_verts[vert_index].color_word;
        anim_payload->quad_pos[vert_index].x = frame_verts[vert_index].pos_x;
        anim_payload->quad_pos[vert_index].y = frame_verts[vert_index].pos_y;
        anim_payload->quad_colors[vert_index].red = (u8)(color_word & 0xFFu);
        anim_payload->quad_colors[vert_index].green = (u8)((color_word >> 8) & 0xFFu);
        anim_payload->quad_colors[vert_index].blue = (u8)((color_word >> 16) & 0xFFu);
        anim_payload->quad_colors[vert_index].alpha = (u8)((color_word >> 24) & 0xFFu);
    }
}

/* Evaluate keyframes for a static text entry and update draw cursor and color. */
void FontTex_StepStaticEntry(StaFontAuxTexEntry *entry) {
    StaFontTexAnimVert frame_verts[4];
    const StaFontTexSheetDesc *sheet_desc = FontTex_GetSheetDesc(entry);
    StaFontTexStaticPayload *static_payload = FontTex_GetStaticPayload(entry);
    const StaVec2f *callback_cursor = (const StaVec2f *)(const void *)&gFontTexCallbackState;
    s32 eval_active;
    s32 history_index;
    u32 color_word;

    memset(frame_verts, 0, sizeof(frame_verts));
    eval_active = FontTex_EvalAnimFrame((u32)gFontTexManager.accum_ms, sheet_desc, frame_verts);
    if (eval_active == 0) {
        entry->skip_upload = 1;
        return;
    }
    entry->skip_upload = 0;

    if (sheet_desc->use_static_color != 0) {
        static_payload->draw_pos.x = frame_verts[0].pos_x;
        static_payload->draw_pos.y = frame_verts[0].pos_y;
    } else {
        const u16 *text_words = FontTex_GetDescTextWords(sheet_desc);
        static_payload->draw_pos.x = (text_words[0] == 0x0Au) ? frame_verts[0].pos_x : callback_cursor->x;
        static_payload->draw_pos.y = callback_cursor->y;
    }

    if ((static_payload->init_flags & 1u) == 0u) {
        static_payload->init_flags = (u8)(static_payload->init_flags | 1u);
        for (history_index = 0; history_index < 8; history_index = history_index + 1) {
            static_payload->trail_history[history_index] = static_payload->draw_pos;
        }
    }

    color_word = frame_verts[0].color_word;
    static_payload->text_color[0] = (u8)(color_word & 0xFFu);
    static_payload->text_color[1] = (u8)((color_word >> 8) & 0xFFu);
    static_payload->text_color[2] = (u8)((color_word >> 16) & 0xFFu);
    static_payload->text_color[3] = (u8)((color_word >> 24) & 0xFFu);
}

/* Submit an animated quad entry for GIF packet drawing. */
void FontTex_DrawAnimatedEntry(StaFontAuxTexEntry *entry) {
    StaFontTexAnimPayload *anim_payload = FontTex_GetAnimPayload(entry);
    s32 rect_coords[4];
    f32 uv_coords[4];

    rect_coords[0] = (s32)anim_payload->quad_pos[0].x;
    rect_coords[1] = (s32)anim_payload->quad_pos[0].y;
    rect_coords[2] = (s32)anim_payload->quad_pos[3].x;
    rect_coords[3] = (s32)anim_payload->quad_pos[3].y;

    uv_coords[0] = anim_payload->quad_uv[0].x;
    uv_coords[1] = anim_payload->quad_uv[0].y;
    uv_coords[2] = anim_payload->quad_uv[3].x;
    uv_coords[3] = anim_payload->quad_uv[3].y;

    FontTex_DrawQuadPacket(rect_coords, uv_coords, entry);
}

/* Compute the font-aux alignment flags from a sheet descriptor byte. */
static u32 FontTex_ComputeAlignFlags(u8 raw_align_flags) {
    u32 low_nibble = (u32)(raw_align_flags & 0xFu);
    u32 high_nibble = (u32)(raw_align_flags >> 4);
    u32 align_mode = 0u;

    if (low_nibble == 0u) {
        align_mode = 2u;
    } else if (low_nibble == 2u) {
        align_mode = 1u;
    }
    return (high_nibble != 0u) ? align_mode : (align_mode | 4u);
}

/* Draw ghosted trail passes and primary text for a visible static text entry. */
static void FontTex_DrawStaticVisibleText(
    StaFontTexStaticPayload *static_payload,
    const StaVec2f *base_pos,
    u16 *text_words
) {
    u32 rgba_packed = ((u32)static_payload->text_color[0])
        | ((u32)static_payload->text_color[1] << 8)
        | ((u32)static_payload->text_color[2] << 16)
        | ((u32)static_payload->text_color[3] << 24);
    s32 trail_count = gFontTexMode[0];

    if (trail_count != 0) {
        u8 orig_alpha = static_payload->text_color[3];
        u8 step_alpha = (u8)((u32)orig_alpha / (u32)((trail_count + 1) & 0xFF));
        u32 trail_color = (rgba_packed & 0x00FFFFFFu) | ((u32)step_alpha << 24);
        s32 step_weight = trail_count + 1;
        s32 trail_index;

        Font_SetColor(trail_color);
        for (trail_index = trail_count - 1; trail_index >= 0; trail_index = trail_index - 1) {
            StaVec2f offset_pos;
            f32 delta_y = (f32)(step_weight / 2) * 0.8f;

            offset_pos.x = base_pos->x;
            offset_pos.y = ((trail_index & 1) == 0) ? (base_pos->y + delta_y) : (base_pos->y - delta_y);
            Font_DrawWideText(&offset_pos, text_words);
            step_weight -= 1;
        }
        rgba_packed = (rgba_packed & 0x00FFFFFFu) | ((u32)(u8)(orig_alpha - (u8)(step_alpha * trail_count)) << 24);
    }

    Font_SetColor(rgba_packed);
    Font_DrawWideText(base_pos, text_words);
}

/* Draw a static text entry using the font renderer and update trail history. */
void FontTex_DrawStaticEntry(StaFontAuxTexEntry *entry) {
    const StaFontTexSheetDesc *sheet_desc = FontTex_GetSheetDesc(entry);
    StaFontTexStaticPayload *static_payload = FontTex_GetStaticPayload(entry);
    StaVec2f base_pos = static_payload->draw_pos;
    u32 font_slot = (sheet_desc->region_meta.font_slot < 3u) ? sheet_desc->region_meta.font_slot : 2u;
    u16 *text_words = FontTex_GetDescTextWords(sheet_desc);
    StaVec2f *cursor_out = (StaVec2f *)(void *)&gFontTexCallbackState;
    s32 trail_count;
    s32 history_index;

    Font_SetFace((const StaFontAuxFontData *)gFontTexManager.tex_ptrs[font_slot]);
    Font_SetTexSlot(0u, gFontTexManager.tex_slots_a[font_slot], gFontTexManager.tex_slots_b[font_slot]);
    Font_BeginBatch();
    FontAux_SetAlignFlags(FontTex_ComputeAlignFlags(sheet_desc->align_flags));
    Font_SetLineSpacing(sheet_desc->line_spacing);

    if (text_words[0] == 0x0Au) {
        Font_DrawWideText(&base_pos, text_words);
        FontAux_GetCursorPos(cursor_out);
        cursor_out->x = base_pos.x;
        Font_EndBatch();
        return;
    }

    {
        f32 measured_width = 0.0f;
        f32 measured_height = 0.0f;
        FontAux_MeasureTextBounds(text_words, &measured_width, &measured_height, 1);

        if (base_pos.x > 640.0f
            || (base_pos.x + (f32)(s32)measured_width) < 0.0f
            || base_pos.y > 448.0f
            || (base_pos.y + (f32)(s32)measured_height) < 0.0f) {
            Font_DrawWideText(&base_pos, sFontTexEmptyWide);
        } else {
            FontTex_DrawStaticVisibleText(static_payload, &base_pos, text_words);
        }
    }

    trail_count = gFontTexMode[0];
    for (history_index = trail_count - 1; history_index >= 0; history_index = history_index - 1) {
        if (history_index == 0) {
            static_payload->trail_history[0] = base_pos;
        } else {
            static_payload->trail_history[history_index] = static_payload->trail_history[history_index - 1];
        }
    }
    FontAux_GetCursorPos(cursor_out);
    Font_EndBatch();
}

/* Round a byte value up to the next multiple of align. */
u32 FontTex_AlignUp(u32 value, u32 align) {
    s32 rounded_units;

    if (align == 0u) {
        return value;
    }
    rounded_units = ((s32)value + (s32)align - 1) / (s32)align;
    return (u32)(rounded_units * (s32)align);
}

/* Evaluate position and color animation tracks at time_ms into out_verts. */
s32 FontTex_EvalAnimFrame(u32 time_ms, const StaFontTexSheetDesc *sheet_desc, StaFontTexAnimVert *out_verts) {
    const u8 *desc_bytes = (const u8 *)sheet_desc;
    u32 elapsed_ms;
    s32 track_index;

    if (time_ms < sheet_desc->start_time_ms) {
        return 0;
    }
    elapsed_ms = time_ms - sheet_desc->start_time_ms;

    for (track_index = 0; track_index < 2; track_index = track_index + 1) {
        u32 track_offset = sheet_desc->track_offsets[track_index];
        const StaFontTexKeyframe *keyframe;
        u32 remaining_keys;

        if (track_offset == 0u) {
            continue;
        }
        keyframe = (const StaFontTexKeyframe *)(const void *)(desc_bytes + track_offset);
        remaining_keys = (u32)sheet_desc->track_counts[track_index] - 1u;

        while (remaining_keys != 0u) {
            if (elapsed_ms < keyframe[1].time_ms) {
                break;
            }
            keyframe += 1;
            remaining_keys -= 1u;
        }

        if (remaining_keys == 0u) {
            return 0;
        }
        if (keyframe->hold_flag == 1u) {
            return 1;
        }
        if (track_index == 0) {
            FontTex_EvalPosTrack(elapsed_ms, keyframe, out_verts, sheet_desc->align_flags);
        } else {
            FontTex_EvalColorTrack(elapsed_ms, keyframe, out_verts);
        }
    }
    return 1;
}

/* Evaluate the position keyframe track and populate the four quad vertices. */
void FontTex_EvalPosTrack(
    u32 time_ms,
    const StaFontTexKeyframe *keyframe,
    StaFontTexAnimVert *out_verts,
    u8 align_flags
) {
    StaVec4f rect_vec;
    u32 horiz_mode = (u32)(align_flags & 0xFu);
    u32 vert_mode = (u32)(align_flags >> 4);
    f32 left_coord;
    f32 top_coord;
    f32 right_coord;
    f32 bottom_coord;

    FontTex_InterpolatePosKeyframe(&rect_vec, time_ms, keyframe);

    if (horiz_mode == 1u) {
        left_coord = rect_vec.x;
    } else if (horiz_mode == 2u) {
        left_coord = rect_vec.x - rect_vec.z;
    } else {
        left_coord = rect_vec.x - (rect_vec.z * 0.5f);
    }

    if (vert_mode == 1u) {
        top_coord = rect_vec.y;
    } else if (vert_mode == 2u) {
        top_coord = rect_vec.y - rect_vec.w;
    } else {
        top_coord = rect_vec.y - (rect_vec.w * 0.5f);
    }

    right_coord = (left_coord + rect_vec.z) - 0.5f;
    bottom_coord = (top_coord + rect_vec.w) - 0.5f;
    left_coord -= 0.5f;
    top_coord -= 0.5f;

    out_verts[0].pos_x = left_coord;
    out_verts[0].pos_y = top_coord;
    out_verts[0].pos_z = 0.0f;
    out_verts[0].pos_w = 1.0f;

    out_verts[1].pos_x = right_coord;
    out_verts[1].pos_y = top_coord;
    out_verts[1].pos_z = 0.0f;
    out_verts[1].pos_w = 1.0f;

    out_verts[2].pos_x = left_coord;
    out_verts[2].pos_y = bottom_coord;
    out_verts[2].pos_z = 0.0f;
    out_verts[2].pos_w = 1.0f;

    out_verts[3].pos_x = right_coord;
    out_verts[3].pos_y = bottom_coord;
    out_verts[3].pos_z = 0.0f;
    out_verts[3].pos_w = 1.0f;
}

/* Interpolate a vec4 position/size pair across two keyframes. */
StaVec4f *FontTex_InterpolatePosKeyframe(
    StaVec4f *out_vec,
    u32 time_ms,
    const StaFontTexKeyframe *keyframe
) {
    FontTexEaseFn ease_fn = sFontTexEaseTable[keyframe[0].ease_type];
    StaVec4f result_vec = keyframe[0].payload.vec;

    if (ease_fn != NULL) {
        f32 factor = ease_fn(keyframe, time_ms);
        result_vec.x = keyframe[0].payload.vec.x + (factor * (keyframe[1].payload.vec.x - keyframe[0].payload.vec.x));
        result_vec.y = keyframe[0].payload.vec.y + (factor * (keyframe[1].payload.vec.y - keyframe[0].payload.vec.y));
        result_vec.z = keyframe[0].payload.vec.z + (factor * (keyframe[1].payload.vec.z - keyframe[0].payload.vec.z));
        result_vec.w = keyframe[0].payload.vec.w + (factor * (keyframe[1].payload.vec.w - keyframe[0].payload.vec.w));
    }
    *out_vec = result_vec;
    return out_vec;
}

/* Evaluate the color keyframe track and apply the swapped color to all 4 vertices. */
void FontTex_EvalColorTrack(u32 time_ms, const StaFontTexKeyframe *keyframe, StaFontTexAnimVert *out_verts) {
    u32 color_val = FontTex_InterpolateColorKeyframe(time_ms, keyframe);
    u32 swapped_color = (color_val & 0xFF00FF00u)
        | ((color_val & 0xFFu) << 16)
        | ((color_val >> 16) & 0xFFu);

    out_verts[0].color_word = swapped_color;
    out_verts[1].color_word = swapped_color;
    out_verts[2].color_word = swapped_color;
    out_verts[3].color_word = swapped_color;
}

/* Interpolate RGBA channels across two keyframes and return packed bytes. */
u32 FontTex_InterpolateColorKeyframe(u32 time_ms, const StaFontTexKeyframe *keyframe) {
    FontTexEaseFn ease_fn = sFontTexEaseTable[keyframe[0].ease_type];
    u8 channel_bytes[4] = { 0u, 0u, 0u, 0u };
    f32 factor;

    if (ease_fn != NULL) {
        factor = ease_fn(keyframe, time_ms);
        channel_bytes[0] = (u8)(u32)((f32)keyframe[0].payload.rgba.red
            + (factor * ((f32)keyframe[1].payload.rgba.red - (f32)keyframe[0].payload.rgba.red)));
        channel_bytes[1] = (u8)(u32)((f32)keyframe[0].payload.rgba.green
            + (factor * ((f32)keyframe[1].payload.rgba.green - (f32)keyframe[0].payload.rgba.green)));
        channel_bytes[2] = (u8)(u32)((f32)keyframe[0].payload.rgba.blue
            + (factor * ((f32)keyframe[1].payload.rgba.blue - (f32)keyframe[0].payload.rgba.blue)));
        channel_bytes[3] = (u8)(u32)((f32)keyframe[0].payload.rgba.alpha
            + (factor * ((f32)keyframe[1].payload.rgba.alpha - (f32)keyframe[0].payload.rgba.alpha)));
    }

    return ((u32)channel_bytes[0])
        | ((u32)channel_bytes[1] << 8)
        | ((u32)channel_bytes[2] << 16)
        | ((u32)channel_bytes[3] << 24);
}

/* Compute linear normalized keyframe progress in [0, 1]. */
f32 FontTex_EaseLinear(const StaFontTexKeyframe *keyframe, u32 time_ms) {
    f32 elapsed = (f32)(u32)(time_ms - keyframe[0].time_ms);
    f32 duration = (f32)(u32)(keyframe[1].time_ms - keyframe[0].time_ms);
    return elapsed / duration;
}

/* Compute quadratic ease-out keyframe progress. */
f32 FontTex_EaseOutQuad(const StaFontTexKeyframe *keyframe, u32 time_ms) {
    f32 elapsed = (f32)(u32)(time_ms - keyframe[0].time_ms);
    f32 duration = (f32)(u32)(keyframe[1].time_ms - keyframe[0].time_ms);
    f32 ratio = elapsed / duration;
    return ratio * (2.0f - ratio);
}

/* Compute quadratic ease-in keyframe progress. */
f32 FontTex_EaseInQuad(const StaFontTexKeyframe *keyframe, u32 time_ms) {
    f32 elapsed = (f32)(u32)(time_ms - keyframe[0].time_ms);
    f32 duration = (f32)(u32)(keyframe[1].time_ms - keyframe[0].time_ms);
    f32 ratio = elapsed / duration;
    return ratio * ratio;
}

/* Compute cubic ease-out keyframe progress. */
f32 FontTex_EaseOutCubic(const StaFontTexKeyframe *keyframe, u32 time_ms) {
    f32 elapsed = (f32)(u32)(time_ms - keyframe[0].time_ms);
    f32 duration = (f32)(u32)(keyframe[1].time_ms - keyframe[0].time_ms);
    f32 ratio = elapsed / duration;
    return ratio * ((ratio * (ratio - 3.0f)) + 3.0f);
}

/* Compute cubic ease-in keyframe progress. */
f32 FontTex_EaseInCubic(const StaFontTexKeyframe *keyframe, u32 time_ms) {
    f32 elapsed = (f32)(u32)(time_ms - keyframe[0].time_ms);
    f32 duration = (f32)(u32)(keyframe[1].time_ms - keyframe[0].time_ms);
    f32 ratio = elapsed / duration;
    return ratio * (ratio * ratio);
}

/* Emit a 128-bit DMA tag at packet_cursor and advance by 16 bytes. */
void *FontTex_WriteDmaTag(void *packet_cursor, u32 qword_count, u32 tag_id) {
    u64 *tag_words = (u64 *)packet_cursor;
    u8 *next_cursor = (u8 *)packet_cursor + 16;

    tag_words[1] = 0ull;
    tag_words[0] = (u64)((qword_count & 0xFFFFu) | ((tag_id & 7u) << 28));
    return next_cursor;
}

/* Emit a 128-bit GIF tag at packet_cursor and advance by 16 bytes. */
void *FontTex_WriteGifTag(
    void *packet_cursor,
    u32 nloop,
    u32 eop_flag,
    u32 prim_code,
    u32 gif_mode,
    u32 reg_count,
    u64 regs_desc
) {
    u64 *tag_words = (u64 *)packet_cursor;
    u8 *next_cursor = (u8 *)packet_cursor + 16;
    u64 tag_low = ((u64)(nloop & 0x7FFFu))
        | (((u64)(eop_flag & 1u)) << 15)
        | ((prim_code != 0u) ? (1ull << 46) : 0ull)
        | (((u64)(prim_code & 0x7FFu)) << 47)
        | (((u64)(gif_mode & 3u)) << 58)
        | (((u64)(reg_count & 0xFu)) << 60);

    tag_words[1] = regs_desc;
    tag_words[0] = tag_low;
    return next_cursor;
}

/* Emit a GIF A+D register pair at packet_cursor and advance by 16 bytes. */
void *FontTex_WriteGifAdPair(void *packet_cursor, u64 reg_addr, u64 reg_value) {
    u64 *pair_words = (u64 *)packet_cursor;
    u8 *next_cursor = (u8 *)packet_cursor + 16;

    pair_words[0] = reg_value;
    pair_words[1] = reg_addr;
    return next_cursor;
}

/* Emit four 32-bit GIF data words at packet_cursor and advance by 16 bytes. */
void *FontTex_WriteGifQuadWords(
    void *packet_cursor,
    u32 word_a,
    u32 word_b,
    u32 word_c,
    u32 word_d
) {
    u32 *quad_words = (u32 *)packet_cursor;
    u8 *next_cursor = (u8 *)packet_cursor + 16;

    quad_words[0] = word_a;
    quad_words[1] = word_b;
    quad_words[2] = word_c;
    quad_words[3] = word_d;
    return next_cursor;
}
