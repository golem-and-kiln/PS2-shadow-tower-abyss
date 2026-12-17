/* Canonical shared types, math constants, and verified layouts for Shadow Tower Abyss. */
#ifndef STA_TYPES_H
#define STA_TYPES_H

#include <stddef.h>
#include "common.h"

#define ABS(x) ((x) >= 0 ? (x) : -(x))

#define PI          3.1415927f
#define TWO_PI      6.2831855f
#define HALF_PI     1.5707964f
#define DEG_TO_RAD(deg) ((deg) * (PI / 180.0f))
#define RAD_TO_DEG  57.29578f
#define FLT_MAX     3.4028235e38f
#define FLT_EPSILON 1.1920929e-7f
#define RAND_SCALE  (1.0f / 2147483648.0f)

typedef struct StaVec2f {
    f32 x;
    f32 y;
} StaVec2f;

typedef struct StaVec3f {
    f32 x;
    f32 y;
    f32 z;
} StaVec3f;

typedef struct StaVec4f {
    f32 x;
    f32 y;
    f32 z;
    f32 w;
} StaVec4f;

typedef struct StaMat44 {
    StaVec4f rows[4];
} StaMat44;

typedef struct StaFlagCell {
    u32 active;
    u32 value;
} StaFlagCell;

typedef struct StaFlagGrid {
    u8 padding_head[0x36C];
    StaFlagCell rows[16][75];
} StaFlagGrid;

typedef struct StaItemDescriptor {
    u16 code;
} StaItemDescriptor;

typedef struct StaBatchSummary {
    u8 padding_head[0x8];
    u32 total_bytes;
    u8 padding_mid[0x8];
    u32 chunk_count;
} StaBatchSummary;

typedef struct StaBatchChunk {
    u8 padding_head[0x8];
    u32 byte_size;
    u8 padding_mid[0x8];
    u8 status_flags;
    u8 padding_tail[0x3];
} StaBatchChunk;

typedef struct StaEquipSecondary {
    u8 bytes[0x10];
} StaEquipSecondary;

typedef struct StaEquipPrimary {
    u8 bytes[0xD0];
} StaEquipPrimary;

typedef struct StaEquipSlot {
    u8 padding_head[0x80];
    StaEquipSecondary secondary_block;
    StaEquipPrimary primary_block;
    u8 state_flags;
    u8 padding_tail[0xF];
} StaEquipSlot;

typedef struct StaEquipStateBlock {
    u8 padding_head[0x120];
    u8 active_flag;
} StaEquipStateBlock;

typedef struct StaExtraBlock {
    u8 padding_head[0x20];
    u8 payload[0x20];
} StaExtraBlock;

typedef struct StaEquipProfile {
    u8 padding_head[0x190];
    StaEquipStateBlock *primary_state;
    u32 padding_mid;
    StaExtraBlock *extra_block;
} StaEquipProfile;

typedef struct StaUnitController {
    u8 padding_head[0x81];
    u8 slots_enabled;
    u8 slot_map[0x426];
    u32 slot_aux_word_a;
    u16 slot_aux_half;
    u16 slot_aux_pad;
    u32 slot_aux_word_b;
    u32 slot_values[25];
    StaEquipProfile *profile;
    StaEquipSlot *equip_slots;
    u8 padding_pre_slot[0x81];
    u8 active_slot_id;
    u8 padding_pre_flags[0xE];
    u8 control_flags_a;
    u8 status_byte;
    u8 control_flags_b;
    u8 control_flags_c;
    u8 control_flags_d;
    u8 control_flags_e;
    u8 control_flags_f;
    u8 control_flags_pad;
    f32 motion_scalars[10];
    u8 padding_mid_params[0x28];
    s8 state_param_a;
    s8 state_param_b;
    s8 state_param_c;
    u8 state_param_d;
    u8 padding_post_params[0xA8];
    u16 equip_half_slots[8];
    u8 padding_tail_slots[0x4C];
    u16 equip_word_a;
    u16 equip_word_b;
} StaUnitController;

typedef struct StaTransformDelegate {
    u8 padding_head[0xC];
    void *target;
} StaTransformDelegate;

typedef struct StaTransformLink {
    u8 padding_head[0xC];
    StaTransformDelegate *delegate;
    u16 link_flags;
    u16 padding_mid;
    u32 padding_word;
    void *cached_target;
} StaTransformLink;

typedef struct StaStageSlot {
    u8 padding_head[0x38];
    u8 kind;
    s8 slot_id;
    u8 padding_tail[0x6];
} StaStageSlot;

typedef struct StaStageBank {
    u8 padding_head[0x7C];
    u16 slot_count;
    u8 padding_mid[0xEA];
    StaStageSlot *slots;
} StaStageBank;

typedef struct StaSceneEntityBody {
    u8 bytes[0x210];
} StaSceneEntityBody;

typedef struct StaSceneEntity {
    u8 padding_head[0x38];
    void *primary_list;
    void *secondary_list;
    StaSceneEntityBody body;
} StaSceneEntity;

typedef struct StaChannelUnit {
    u32 unit_id;
    u8 padding_mid[0x1D4];
    u8 active_flags;
} StaChannelUnit;

typedef struct StaChannelRegistry {
    u8 padding_head[0x8];
    StaChannelUnit **primary_slot;
    StaChannelUnit **secondary_slot;
} StaChannelRegistry;

typedef struct StaAnimBankPacket {
    u8 header_bytes[0x6];
    u16 sub_count;
    u8 padding_tail[0x38];
    u8 payload[1];
} StaAnimBankPacket;

typedef struct StaAnimBankHandle {
    StaAnimBankPacket *packet;
    u8 *cursor;
} StaAnimBankHandle;

typedef struct StaAnimChannelBlock {
    u8 padding_head[0xB0];
    u32 byte_offset;
} StaAnimChannelBlock;

typedef struct StaRingChannel {
    u8 padding_head[0x48];
    u8 control_flags;
    u8 padding_tail[0x3];
} StaRingChannel;

typedef struct StaResourceTocSlot {
    u32 resource_id;
    u32 byte_offset;
} StaResourceTocSlot;

typedef struct StaResourceDirectory {
    u8 header_bytes[0x4];
    u32 entry_count;
    u8 padding_mid[0x8];
    StaResourceTocSlot entries[1];
} StaResourceDirectory;

typedef struct StaPlayerMotionBlock {
    u8 bytes[0x40];
} StaPlayerMotionBlock;

typedef struct StaPlayerSheet {
    u8 padding_head[0x180];
    StaPlayerMotionBlock motion_block;
} StaPlayerSheet;

typedef struct StaPlayerSession {
    u8 padding_head[0x518];
    StaPlayerSheet *sheet;
} StaPlayerSession;

typedef struct StaAudioBankDesc {
    u8 padding_head[0x3];
    u8 bank_char;
    u8 padding_mid[0x4];
    u32 sample_rate_or_word;
    u8 padding_body[0x8];
    u32 bank_id;
    u32 block_index;
    u32 padding_tail;
} StaAudioBankDesc;

typedef struct StaAudioBankEnvelope {
    u8 padding_head[0x8];
    s32 bank_count;
    u32 padding_mid;
    StaAudioBankDesc entries[32];
} StaAudioBankEnvelope;

typedef struct StaAudioVoice {
    u8 *start_ptr;
    u8 *cursor_ptr;
    u32 bank_id;
    StaAudioBankDesc *bank_desc;
    u16 status_flags;
    s16 digit_index;
    s32 remaining_word;
    u32 active_word;
} StaAudioVoice;

typedef struct StaAudioDriver {
    u8 *buffer_base;
    u8 padding_mid[0xC];
    u16 default_flags;
} StaAudioDriver;

typedef struct StaStreamSlot {
    u32 padding_head;
    u32 poll_ready;
    u32 poll_busy;
    u8 padding_status[0xC];
    u32 channel_status_a;
    u32 channel_status_b;
    u8 padding_mid[0x3A0];
    u32 primary_mask;
    u32 secondary_mask;
    u8 padding_tail[0x38];
} StaStreamSlot;

typedef struct StaAreaFlagRecord {
    u8 padding_head[0x180];
    u32 flag_words[16];
} StaAreaFlagRecord;

typedef struct StaFadeController {
    u8 padding_head[0x80];
    u32 primary_mode;
    u32 sub_mode;
    u32 status_phase;
    u32 frame_counter;
} StaFadeController;

_Static_assert(sizeof(StaVec4f) == 0x10, "StaVec4f size mismatch");
_Static_assert(sizeof(StaMat44) == 0x40, "StaMat44 size mismatch");
_Static_assert(sizeof(StaFlagCell) == 8, "StaFlagCell size mismatch");
_Static_assert(offsetof(StaFlagGrid, rows) == 0x36C, "StaFlagGrid rows mismatch");
_Static_assert(sizeof(StaItemDescriptor) == 0x2, "StaItemDescriptor size mismatch");
_Static_assert(sizeof(StaBatchSummary) == 0x18, "StaBatchSummary size mismatch");
_Static_assert(offsetof(StaBatchSummary, total_bytes) == 0x8, "StaBatchSummary total_bytes mismatch");
_Static_assert(offsetof(StaBatchSummary, chunk_count) == 0x14, "StaBatchSummary chunk_count mismatch");
_Static_assert(sizeof(StaBatchChunk) == 0x18, "StaBatchChunk size mismatch");
_Static_assert(offsetof(StaBatchChunk, byte_size) == 0x8, "StaBatchChunk byte_size mismatch");
_Static_assert(offsetof(StaBatchChunk, status_flags) == 0x14, "StaBatchChunk status_flags mismatch");
_Static_assert(sizeof(StaEquipSlot) == 0x170, "StaEquipSlot size mismatch");
_Static_assert(offsetof(StaEquipSlot, secondary_block) == 0x80, "StaEquipSlot secondary_block mismatch");
_Static_assert(offsetof(StaEquipSlot, primary_block) == 0x90, "StaEquipSlot primary_block mismatch");
_Static_assert(offsetof(StaEquipSlot, state_flags) == 0x160, "StaEquipSlot state_flags mismatch");
_Static_assert(offsetof(StaEquipStateBlock, active_flag) == 0x120, "StaEquipStateBlock active_flag mismatch");
_Static_assert(offsetof(StaExtraBlock, payload) == 0x20, "StaExtraBlock payload mismatch");
_Static_assert(sizeof(StaStageSlot) == 0x40, "StaStageSlot size mismatch");
_Static_assert(offsetof(StaStageSlot, kind) == 0x38, "StaStageSlot kind mismatch");
_Static_assert(offsetof(StaStageSlot, slot_id) == 0x39, "StaStageSlot slot_id mismatch");
_Static_assert(sizeof(StaSceneEntityBody) == 0x210, "StaSceneEntityBody size mismatch");
_Static_assert(offsetof(StaSceneEntity, primary_list) == 0x38, "StaSceneEntity primary_list mismatch");
_Static_assert(offsetof(StaChannelUnit, unit_id) == 0x0, "StaChannelUnit unit_id mismatch");
_Static_assert(offsetof(StaChannelUnit, active_flags) == 0x1D8, "StaChannelUnit active_flags mismatch");
_Static_assert(offsetof(StaAnimBankPacket, sub_count) == 0x6, "StaAnimBankPacket sub_count mismatch");
_Static_assert(offsetof(StaAnimBankPacket, payload) == 0x40, "StaAnimBankPacket payload mismatch");
_Static_assert(offsetof(StaAnimChannelBlock, byte_offset) == 0xB0, "StaAnimChannelBlock byte_offset mismatch");
_Static_assert(sizeof(StaRingChannel) == 0x4C, "StaRingChannel size mismatch");
_Static_assert(offsetof(StaRingChannel, control_flags) == 0x48, "StaRingChannel control_flags mismatch");
_Static_assert(sizeof(StaResourceTocSlot) == 0x8, "StaResourceTocSlot size mismatch");
_Static_assert(offsetof(StaResourceTocSlot, byte_offset) == 0x4, "StaResourceTocSlot byte_offset mismatch");
_Static_assert(offsetof(StaResourceDirectory, entry_count) == 0x4, "StaResourceDirectory entry_count mismatch");
_Static_assert(offsetof(StaResourceDirectory, entries) == 0x10, "StaResourceDirectory entries mismatch");
_Static_assert(offsetof(StaPlayerSheet, motion_block) == 0x180, "StaPlayerSheet motion_block mismatch");
_Static_assert(sizeof(StaAudioBankDesc) == 0x20, "StaAudioBankDesc size mismatch");
_Static_assert(offsetof(StaAudioBankDesc, bank_char) == 0x3, "StaAudioBankDesc bank_char mismatch");
_Static_assert(offsetof(StaAudioBankDesc, sample_rate_or_word) == 0x8, "StaAudioBankDesc sample_rate_or_word mismatch");
_Static_assert(offsetof(StaAudioBankDesc, bank_id) == 0x14, "StaAudioBankDesc bank_id mismatch");
_Static_assert(offsetof(StaAudioBankDesc, block_index) == 0x18, "StaAudioBankDesc block_index mismatch");
_Static_assert(offsetof(StaAudioBankEnvelope, bank_count) == 0x8, "StaAudioBankEnvelope bank_count mismatch");
_Static_assert(offsetof(StaAudioBankEnvelope, entries) == 0x10, "StaAudioBankEnvelope entries mismatch");
_Static_assert(sizeof(StaStreamSlot) == 0x400, "StaStreamSlot size mismatch");
_Static_assert(offsetof(StaStreamSlot, poll_ready) == 0x4, "StaStreamSlot poll_ready mismatch");
_Static_assert(offsetof(StaStreamSlot, poll_busy) == 0x8, "StaStreamSlot poll_busy mismatch");
_Static_assert(offsetof(StaStreamSlot, channel_status_a) == 0x18, "StaStreamSlot channel_status_a mismatch");
_Static_assert(offsetof(StaStreamSlot, channel_status_b) == 0x1C, "StaStreamSlot channel_status_b mismatch");
_Static_assert(offsetof(StaStreamSlot, primary_mask) == 0x3C0, "StaStreamSlot primary_mask mismatch");
_Static_assert(offsetof(StaStreamSlot, secondary_mask) == 0x3C4, "StaStreamSlot secondary_mask mismatch");
_Static_assert(sizeof(StaAreaFlagRecord) == 0x1C0, "StaAreaFlagRecord size mismatch");
_Static_assert(offsetof(StaAreaFlagRecord, flag_words) == 0x180, "StaAreaFlagRecord flag_words mismatch");
_Static_assert(offsetof(StaFadeController, primary_mode) == 0x80, "StaFadeController primary_mode mismatch");
_Static_assert(offsetof(StaFadeController, sub_mode) == 0x84, "StaFadeController sub_mode mismatch");
_Static_assert(offsetof(StaFadeController, status_phase) == 0x88, "StaFadeController status_phase mismatch");
_Static_assert(offsetof(StaFadeController, frame_counter) == 0x8C, "StaFadeController frame_counter mismatch");

typedef struct StaUnitPoseTarget {
    u8 padding_head[0x290];
    f32 aux_scalar;
} StaUnitPoseTarget;

typedef struct StaExtraMotionHeader {
    u8 padding_head[0x4];
    f32 motion_limit;
} StaExtraMotionHeader;

_Static_assert(offsetof(StaUnitPoseTarget, aux_scalar) == 0x290, "StaUnitPoseTarget aux_scalar mismatch");
_Static_assert(offsetof(StaExtraMotionHeader, motion_limit) == 0x4, "StaExtraMotionHeader motion_limit mismatch");

typedef struct StaEquipInitBaseStats {
    u8 bytes[0x200];
} StaEquipInitBaseStats;

typedef struct StaEquipInitMotionData {
    u8 bytes[0x60];
} StaEquipInitMotionData;

typedef struct StaEquipInitFovData {
    u8 padding_head[0x10];
    u16 range_raw;
    u16 half_fov_deg;
    u8 padding_tail[0xC];
} StaEquipInitFovData;

typedef struct StaEquipInitResistData {
    f32 resistance_scale;
    f32 decay_divisor;
    f32 scale_factor;
    f32 padding_0c;
    f32 angle_deg;
    u8 padding_tail[0x10];
} StaEquipInitResistData;

typedef struct StaEquipInitStats {
    u16 base_cap;
    u8 padding_02[0x4];
    u8 kind_flag;
    u8 padding_07[0x9];
    StaEquipInitBaseStats base_stats;
    StaEquipInitMotionData motion_data;
    StaEquipInitFovData fov_data;
    StaEquipInitResistData resist_data;
} StaEquipInitStats;

typedef struct StaEquipInitConfigEntry {
    u8 padding_head[0x1A];
    u16 code_word;
    u8 padding_tail[0x38];
} StaEquipInitConfigEntry;

typedef struct StaEquipInitConfig {
    u32 base_id;
    u8 padding_04[0xC];
    u8 payload[0x12C];
    StaEquipInitConfigEntry *entries;
    u8 padding_140[0x34];
    u32 type_id;
} StaEquipInitConfig;

typedef struct StaEquipInitSlotDesc {
    u8 padding_head[0x24];
    s16 item_id;
    u8 padding_mid[0x4];
    u8 state_index;
    u8 padding_tail[0x5];
} StaEquipInitSlotDesc;

typedef struct StaEquipInitAnimSlot {
    void *anim_bank;
} StaEquipInitAnimSlot;

typedef struct StaEquipInitModelInfo {
    u8 padding_head[0x8];
    u32 state_value;
} StaEquipInitModelInfo;

typedef struct StaEquipInitProfile {
    u8 padding_head[0x16C];
    u32 status_value;
    u8 padding_mid_a[0x1C];
    StaEquipInitAnimSlot *anim_slot;
    StaEquipStateBlock *primary_state;
    u32 padding_mid_b;
    StaExtraBlock *extra_block;
    u8 padding_mid_c[0xC];
    StaEquipInitModelInfo *model_info;
} StaEquipInitProfile;

_Static_assert(sizeof(StaEquipInitBaseStats) == 0x200, "StaEquipInitBaseStats size mismatch");
_Static_assert(sizeof(StaEquipInitMotionData) == 0x60, "StaEquipInitMotionData size mismatch");
_Static_assert(sizeof(StaEquipInitFovData) == 0x20, "StaEquipInitFovData size mismatch");
_Static_assert(offsetof(StaEquipInitFovData, range_raw) == 0x10, "StaEquipInitFovData range_raw mismatch");
_Static_assert(offsetof(StaEquipInitFovData, half_fov_deg) == 0x12, "StaEquipInitFovData half_fov_deg mismatch");
_Static_assert(offsetof(StaEquipInitResistData, resistance_scale) == 0x0, "StaEquipInitResistData resistance_scale mismatch");
_Static_assert(offsetof(StaEquipInitResistData, decay_divisor) == 0x4, "StaEquipInitResistData decay_divisor mismatch");
_Static_assert(offsetof(StaEquipInitResistData, scale_factor) == 0x8, "StaEquipInitResistData scale_factor mismatch");
_Static_assert(offsetof(StaEquipInitResistData, angle_deg) == 0x10, "StaEquipInitResistData angle_deg mismatch");
_Static_assert(offsetof(StaEquipInitStats, kind_flag) == 0x6, "StaEquipInitStats kind_flag mismatch");
_Static_assert(offsetof(StaEquipInitStats, base_stats) == 0x10, "StaEquipInitStats base_stats mismatch");
_Static_assert(offsetof(StaEquipInitStats, motion_data) == 0x210, "StaEquipInitStats motion_data mismatch");
_Static_assert(offsetof(StaEquipInitStats, fov_data) == 0x270, "StaEquipInitStats fov_data mismatch");
_Static_assert(offsetof(StaEquipInitStats, resist_data) == 0x290, "StaEquipInitStats resist_data mismatch");
_Static_assert(sizeof(StaEquipInitConfigEntry) == 0x54, "StaEquipInitConfigEntry size mismatch");
_Static_assert(offsetof(StaEquipInitConfigEntry, code_word) == 0x1A, "StaEquipInitConfigEntry code_word mismatch");
_Static_assert(offsetof(StaEquipInitSlotDesc, item_id) == 0x24, "StaEquipInitSlotDesc item_id mismatch");
_Static_assert(offsetof(StaEquipInitSlotDesc, state_index) == 0x2A, "StaEquipInitSlotDesc state_index mismatch");

typedef u8 *(*StaIopRpcCallback)(u32 cmd, void *recv_data, s32 recv_size, s32 *out_reply_size);

typedef struct StaIopThreadSpec {
    s32 status;
    void *entry;
    void *stack;
    s32 stack_size;
    void *gp_reg;
    s32 init_priority;
    s32 current_priority;
    u32 attr;
    u32 option;
} StaIopThreadSpec;

typedef struct StaIopRpcClient {
    u32 serve_data[9];
    u32 serve_ready;
    u32 reserved_words[2];
} StaIopRpcClient;

typedef struct StaIopStreamBufferSlot {
    u32 iop_addr;
    u32 buf_size;
    u32 ee_addr;
    u32 aux_word_a;
    u32 aux_word_b;
    u16 aux_half_a;
    u16 aux_half_b;
    u8 active_flag;
    u8 reserved_tail[7];
} StaIopStreamBufferSlot;

_Static_assert(sizeof(StaIopRpcClient) == 0x30, "StaIopRpcClient size mismatch");
_Static_assert(offsetof(StaIopRpcClient, serve_ready) == 0x24, "StaIopRpcClient serve_ready mismatch");
_Static_assert(sizeof(StaIopStreamBufferSlot) == 0x20, "StaIopStreamBufferSlot size mismatch");
_Static_assert(offsetof(StaIopStreamBufferSlot, buf_size) == 0x4, "StaIopStreamBufferSlot buf_size mismatch");
_Static_assert(offsetof(StaIopStreamBufferSlot, active_flag) == 0x18, "StaIopStreamBufferSlot active_flag mismatch");

typedef union StaActorAiOperandValue {
    u32 u32_val;
    s32 s32_val;
    f32 f32_val;
} StaActorAiOperandValue;

typedef struct StaActorAiOperand {
    u32 tag;
    StaActorAiOperandValue data;
} StaActorAiOperand;

typedef struct StaActorAiCommand {
    u32 opcode;
    StaActorAiOperand operands[16];
} StaActorAiCommand;

typedef struct StaActorAiSession {
    u8 padding_head[0x154];
    StaUnitController *unit;
} StaActorAiSession;

typedef struct StaActorAiProfile {
    u8 padding_head[0x198];
    StaVec4f *extra_pos;
    u8 padding_mid[0x24];
    StaVec4f shadow_pos;
} StaActorAiProfile;

typedef struct StaActorAiDamageSlots {
    f32 timers[7];
    u8 flags[7];
    u8 padding_tail_byte;
    u16 target_value;
    u16 padding_tail_half;
} StaActorAiDamageSlots;

typedef struct StaActorAiAttackSlot {
    u8 padding_head[0x34];
    u16 min_range_code;
    u16 max_range_code;
    u8 angle_deg;
    u8 priority;
    u8 chance_pct;
    u8 cooldown_tenths;
    u8 padding_tail[0x4];
} StaActorAiAttackSlot;

typedef struct StaActorAiRayResult {
    u8 padding_head[0x24];
    u32 hit_found;
    u8 padding_tail[0x18];
} StaActorAiRayResult;

_Static_assert(sizeof(StaActorAiOperand) == 0x8, "StaActorAiOperand size mismatch");
_Static_assert(sizeof(StaActorAiCommand) == 0x84, "StaActorAiCommand size mismatch");
_Static_assert(offsetof(StaActorAiCommand, operands) == 0x4, "StaActorAiCommand operands mismatch");
_Static_assert(offsetof(StaActorAiProfile, extra_pos) == 0x198, "StaActorAiProfile extra_pos mismatch");
_Static_assert(sizeof(StaActorAiDamageSlots) == 0x28, "StaActorAiDamageSlots size mismatch");
_Static_assert(offsetof(StaActorAiDamageSlots, flags) == 0x1C, "StaActorAiDamageSlots flags mismatch");
_Static_assert(offsetof(StaActorAiDamageSlots, target_value) == 0x24, "StaActorAiDamageSlots target_value mismatch");
_Static_assert(sizeof(StaActorAiAttackSlot) == 0x40, "StaActorAiAttackSlot size mismatch");
_Static_assert(offsetof(StaActorAiAttackSlot, min_range_code) == 0x34, "StaActorAiAttackSlot min_range_code mismatch");
_Static_assert(offsetof(StaActorAiAttackSlot, max_range_code) == 0x36, "StaActorAiAttackSlot max_range_code mismatch");
_Static_assert(offsetof(StaActorAiAttackSlot, angle_deg) == 0x38, "StaActorAiAttackSlot angle_deg mismatch");
_Static_assert(offsetof(StaActorAiAttackSlot, priority) == 0x39, "StaActorAiAttackSlot priority mismatch");
_Static_assert(offsetof(StaActorAiAttackSlot, chance_pct) == 0x3A, "StaActorAiAttackSlot chance_pct mismatch");
_Static_assert(offsetof(StaActorAiAttackSlot, cooldown_tenths) == 0x3B, "StaActorAiAttackSlot cooldown_tenths mismatch");
_Static_assert(sizeof(StaActorAiRayResult) == 0x40, "StaActorAiRayResult size mismatch");
_Static_assert(offsetof(StaActorAiRayResult, hit_found) == 0x24, "StaActorAiRayResult hit_found mismatch");

typedef union StaEnemyActionValue {
    u32 word;
    s32 sword;
    f32 scalar;
    u16 half;
    s16 shalf;
    u8 byte_val;
    s8 sbyte_val;
} StaEnemyActionValue;

typedef struct StaEnemyActionArg {
    u8 kind;
    u8 padding_01[3];
    StaEnemyActionValue value;
} StaEnemyActionArg;

typedef struct StaEnemyAction {
    u32 opcode;
    StaEnemyActionArg args[4];
} StaEnemyAction;

typedef struct StaActorOpsUnitState {
    u8 padding_head[0x610];
    u8 mode_byte;
    u8 active_flag;
    u8 aux_byte;
    u8 extra_byte;
    u32 counter_word;
} StaActorOpsUnitState;

typedef struct StaActorOpsToggleState {
    u16 cur_values[2];
    u16 prev_values[2];
} StaActorOpsToggleState;

typedef struct StaActorOpsPlayerSheet {
    u8 padding_head[0x20];
    StaVec4f pose_vec;
    u8 padding_tail[0x4F1];
    u8 state_flags;
} StaActorOpsPlayerSheet;

typedef struct StaActorOpsPlayerAnimSheet {
    u8 padding_head[0x1A8];
    StaAnimBankPacket *anim_bank_packet;
} StaActorOpsPlayerAnimSheet;

typedef struct StaActorOpsChannelUnit {
    u32 unit_id;
    u8 padding_04[0x6A];
    u16 entry_count;
    u8 padding_70[0x168];
    u8 active_flags;
} StaActorOpsChannelUnit;

typedef struct StaActorOpsTraceHit {
    StaVec3f position;
    f32 distance;
    u8 payload[0x30];
} StaActorOpsTraceHit;

typedef struct StaActorOpsAnimSubRecord {
    u8 padding_head[0xC0];
    StaMat44 transform;
    u8 padding_tail[0x40];
} StaActorOpsAnimSubRecord;

_Static_assert(sizeof(StaEnemyActionArg) == 0x8, "StaEnemyActionArg size mismatch");
_Static_assert(offsetof(StaEnemyAction, args) == 0x4, "StaEnemyAction args mismatch");
_Static_assert(offsetof(StaActorOpsUnitState, mode_byte) == 0x610, "StaActorOpsUnitState mode_byte mismatch");
_Static_assert(offsetof(StaActorOpsUnitState, active_flag) == 0x611, "StaActorOpsUnitState active_flag mismatch");
_Static_assert(offsetof(StaActorOpsUnitState, aux_byte) == 0x612, "StaActorOpsUnitState aux_byte mismatch");
_Static_assert(offsetof(StaActorOpsUnitState, extra_byte) == 0x613, "StaActorOpsUnitState extra_byte mismatch");
_Static_assert(offsetof(StaActorOpsUnitState, counter_word) == 0x614, "StaActorOpsUnitState counter_word mismatch");
_Static_assert(sizeof(StaActorOpsToggleState) == 0x8, "StaActorOpsToggleState size mismatch");
_Static_assert(offsetof(StaActorOpsPlayerSheet, pose_vec) == 0x20, "StaActorOpsPlayerSheet pose_vec mismatch");
_Static_assert(offsetof(StaActorOpsPlayerSheet, state_flags) == 0x521, "StaActorOpsPlayerSheet state_flags mismatch");
_Static_assert(offsetof(StaActorOpsChannelUnit, entry_count) == 0x6E, "StaActorOpsChannelUnit entry_count mismatch");
_Static_assert(offsetof(StaActorOpsChannelUnit, active_flags) == 0x1D8, "StaActorOpsChannelUnit active_flags mismatch");
_Static_assert(sizeof(StaActorOpsTraceHit) == 0x40, "StaActorOpsTraceHit size mismatch");
_Static_assert(offsetof(StaActorOpsTraceHit, distance) == 0x0C, "StaActorOpsTraceHit distance mismatch");
_Static_assert(sizeof(StaActorOpsAnimSubRecord) == 0x140, "StaActorOpsAnimSubRecord size mismatch");
_Static_assert(offsetof(StaActorOpsAnimSubRecord, transform) == 0xC0, "StaActorOpsAnimSubRecord transform mismatch");

#ifndef STA_EQUIP_STATE_TYPES_DEFINED
#define STA_EQUIP_STATE_TYPES_DEFINED

typedef struct StaEquipStateSlotDesc {
    u8 padding_head[0x20];
    u16 max_value;
    u8 padding_22[0x2];
    s16 item_id;
    u8 padding_26[0x4];
    u8 state_index;
    u8 padding_2b[0x2];
    u8 flags;
    u8 padding_tail[0x6];
} StaEquipStateSlotDesc;

typedef struct StaEquipStateEquipSlot {
    u8 padding_head[0x15C];
    u16 slot_value;
    u8 padding_15e[0x2];
    u8 state_flags;
    u8 padding_tail[0xF];
} StaEquipStateEquipSlot;

typedef struct StaEquipStateBoneEntry {
    u8 padding_head[0x130];
    u8 slot_ref_a;
    u8 slot_ref_b;
    u8 padding_tail[0xE];
} StaEquipStateBoneEntry;

typedef struct StaEquipStateBoneTable {
    u8 padding_head[0xC0];
    StaEquipStateBoneEntry entries[1];
} StaEquipStateBoneTable;

typedef struct StaEquipStateProfile {
    u8 padding_head[0xB0];
    StaAnimBankHandle *anim_bank_handle;
    u8 padding_b4[0xB8];
    u32 status_value;
    u8 padding_170[0x20];
    StaEquipStateBlock *primary_state;
    u32 padding_194;
    StaVec4f *pos_vec;
    u8 padding_19c[0x10];
    StaEquipStateBoneTable *bone_table;
} StaEquipStateProfile;

typedef struct StaEquipStateAuxInfo {
    u8 padding_head[0xBD];
    u8 horizontal_range_scale;
    u8 padding_be[0x5];
    u8 vertical_range_scale;
} StaEquipStateAuxInfo;

typedef struct StaEquipStateAuxEntry {
    u8 padding_head[0x1A];
    u16 sub_id;
    u8 padding_1c[0x6];
    u16 bound_width;
    u16 bound_height;
    u8 padding_tail[0x2E];
} StaEquipStateAuxEntry;

typedef struct StaEquipStateAuxTable {
    u32 area_id;
    u8 padding_04[0x138];
    u32 entries_addr;
    u8 padding_140[0x18];
    u32 info_addr;
} StaEquipStateAuxTable;

typedef struct StaEquipStateAuxHandle {
    u32 table_addr;
} StaEquipStateAuxHandle;

typedef struct StaEquipStateUnit {
    u16 unit_kind;
    u8 padding_02[0x76];
    u32 link_count;
    u8 padding_7c[0x5];
    u8 slots_enabled;
    u8 padding_82[0x18];
    u8 linked_slot_ids[0x300];
    u8 equip_slot_indices[0x10E];
    u32 slot_aux_word_a;
    u16 slot_aux_half;
    u16 slot_aux_pad;
    u32 slot_aux_word_b;
    u32 slot_values[25];
    StaEquipProfile *profile;
    StaEquipSlot *equip_slots;
    u8 padding_pre_slot[0x81];
    u8 active_slot_id;
    u8 padding_pre_flags[0xE];
    u8 control_flags_a;
    u8 status_byte;
    u8 control_flags_b;
    u8 control_flags_c;
    u8 control_flags_d;
    u8 control_flags_e;
    u8 control_flags_f;
    u8 control_flags_pad;
    f32 motion_scalars[10];
    u8 padding_mid_params[0x28];
    s8 state_param_a;
    s8 state_param_b;
    s8 state_param_c;
    u8 state_param_d;
    u8 padding_60c[0x54];
    StaVec4f anchor_pos;
    u8 padding_670[0x44];
    u16 equip_half_slots[2];
    u8 state_counter_a;
    u8 state_counter_b;
    s16 last_status_delta;
    f32 bound_ratio;
    u16 equip_half_tail[2];
    u8 padding_6c4[0x1C];
    u8 tail_block_6e0[0x10];
    u8 tail_block_6f0[0x10];
    u8 tail_block_700[0x10];
    u16 equip_word_a;
    u16 equip_word_b;
} StaEquipStateUnit;

_Static_assert(offsetof(StaEquipStateSlotDesc, max_value) == 0x20, "StaEquipStateSlotDesc max_value mismatch");
_Static_assert(offsetof(StaEquipStateSlotDesc, item_id) == 0x24, "StaEquipStateSlotDesc item_id mismatch");
_Static_assert(offsetof(StaEquipStateSlotDesc, state_index) == 0x2A, "StaEquipStateSlotDesc state_index mismatch");
_Static_assert(offsetof(StaEquipStateSlotDesc, flags) == 0x2D, "StaEquipStateSlotDesc flags mismatch");
_Static_assert(sizeof(StaEquipStateEquipSlot) == 0x170, "StaEquipStateEquipSlot size mismatch");
_Static_assert(offsetof(StaEquipStateEquipSlot, slot_value) == 0x15C, "StaEquipStateEquipSlot slot_value mismatch");
_Static_assert(offsetof(StaEquipStateEquipSlot, state_flags) == 0x160, "StaEquipStateEquipSlot state_flags mismatch");
_Static_assert(sizeof(StaEquipStateBoneEntry) == 0x140, "StaEquipStateBoneEntry size mismatch");
_Static_assert(offsetof(StaEquipStateBoneEntry, slot_ref_a) == 0x130, "StaEquipStateBoneEntry slot_ref_a mismatch");
_Static_assert(offsetof(StaEquipStateBoneEntry, slot_ref_b) == 0x131, "StaEquipStateBoneEntry slot_ref_b mismatch");
_Static_assert(offsetof(StaEquipStateBoneTable, entries) == 0xC0, "StaEquipStateBoneTable entries mismatch");
_Static_assert(offsetof(StaEquipStateAuxInfo, horizontal_range_scale) == 0xBD, "StaEquipStateAuxInfo horizontal_range_scale mismatch");
_Static_assert(offsetof(StaEquipStateAuxInfo, vertical_range_scale) == 0xC3, "StaEquipStateAuxInfo vertical_range_scale mismatch");
_Static_assert(sizeof(StaEquipStateAuxEntry) == 0x54, "StaEquipStateAuxEntry size mismatch");
_Static_assert(offsetof(StaEquipStateAuxEntry, bound_width) == 0x22, "StaEquipStateAuxEntry bound_width mismatch");
_Static_assert(offsetof(StaEquipStateAuxEntry, bound_height) == 0x24, "StaEquipStateAuxEntry bound_height mismatch");
_Static_assert(offsetof(StaEquipStateAuxTable, entries_addr) == 0x13C, "StaEquipStateAuxTable entries_addr mismatch");
_Static_assert(offsetof(StaEquipStateAuxTable, info_addr) == 0x158, "StaEquipStateAuxTable info_addr mismatch");

#endif /* STA_EQUIP_STATE_TYPES_DEFINED */

typedef struct StaSoundCommandArg {
    u8 tag;
    u8 padding[3];
    u32 raw_value;
} StaSoundCommandArg;

typedef struct StaSoundCommand {
    u32 opcode_header;
    StaSoundCommandArg args[16];
} StaSoundCommand;

typedef struct StaSoundStageSlotParams {
    u8 padding_head[0xC];
    f32 range_value;
    f32 color_r;
    f32 color_g;
    f32 color_b;
    f32 param_a;
    f32 param_b;
    f32 param_c;
    f32 param_d;
    f32 param_e;
    f32 param_f;
    f32 param_g;
    u8 kind;
    s8 slot_id;
    u8 padding_tail[0x6];
} StaSoundStageSlotParams;

typedef struct StaSoundUnitTrackSlot {
    u8 padding_head[0x1A];
    u16 code_id;
    u8 padding_tail[0x38];
} StaSoundUnitTrackSlot;

typedef struct StaSoundUnitChannelSlot {
    u8 padding_head[0x40];
    StaAnimBankHandle *anim_handle;
    u8 padding_mid[0xE];
    u8 blend_flags;
    u8 padding_weight[0x5];
    f32 weight_scalar;
    u8 padding_tail[0x24];
} StaSoundUnitChannelSlot;

typedef struct StaSoundUnitLayout {
    u32 unit_id;
    u8 padding_04[0x6C];
    u16 track_count;
    u8 padding_72[0x26];
    u32 mask_a[2];
    u32 mask_b[39];
    StaSoundUnitTrackSlot *track_slots;
    u8 padding_140[0x40];
    StaSoundUnitChannelSlot *channel_slots;
} StaSoundUnitLayout;

typedef struct StaSoundAnimChannelLayout {
    u8 padding_head[0x200];
    StaMat44 transform_matrix;
} StaSoundAnimChannelLayout;

typedef struct StaSoundPlayerPose {
    u8 padding_head[0x20];
    f32 rot_x;
    f32 rot_y;
    f32 rot_z;
} StaSoundPlayerPose;

typedef struct StaSoundPlayerMotionLayout {
    u8 padding_head[0x18];
    StaSoundPlayerPose *pose;
    u8 padding_mid[0x24];
    StaVec4f position;
    u8 padding_tail[0x351];
    u8 action_flags;
} StaSoundPlayerMotionLayout;

typedef struct StaSoundSessionEntry {
    u8 padding_head[0x2];
    u8 count;
    u8 padding_tail;
} StaSoundSessionEntry;

typedef struct StaSoundSessionState {
    s16 primary_status;
    u16 padding_02;
    s16 secondary_status;
    u8 padding_06[0x7A];
    s16 metric_table[10];
    u8 padding_94[0xC];
    StaSoundSessionEntry entry_records[1024];
} StaSoundSessionState;

_Static_assert(sizeof(StaSoundCommandArg) == 0x8, "StaSoundCommandArg size mismatch");
_Static_assert(offsetof(StaSoundCommandArg, raw_value) == 0x4, "StaSoundCommandArg raw_value mismatch");
_Static_assert(sizeof(StaSoundCommand) == 0x84, "StaSoundCommand size mismatch");
_Static_assert(offsetof(StaSoundCommand, args) == 0x4, "StaSoundCommand args mismatch");
_Static_assert(sizeof(StaSoundStageSlotParams) == 0x40, "StaSoundStageSlotParams size mismatch");
_Static_assert(offsetof(StaSoundStageSlotParams, range_value) == 0xC, "StaSoundStageSlotParams range_value mismatch");
_Static_assert(offsetof(StaSoundStageSlotParams, param_g) == 0x34, "StaSoundStageSlotParams param_g mismatch");
_Static_assert(sizeof(StaSoundUnitTrackSlot) == 0x54, "StaSoundUnitTrackSlot size mismatch");
_Static_assert(offsetof(StaSoundUnitTrackSlot, code_id) == 0x1A, "StaSoundUnitTrackSlot code_id mismatch");
_Static_assert(offsetof(StaSoundUnitChannelSlot, anim_handle) == 0x40, "StaSoundUnitChannelSlot anim_handle mismatch");
_Static_assert(offsetof(StaSoundUnitLayout, track_count) == 0x70, "StaSoundUnitLayout track_count mismatch");
_Static_assert(offsetof(StaSoundUnitLayout, mask_a) == 0x98, "StaSoundUnitLayout mask_a mismatch");
_Static_assert(offsetof(StaSoundUnitLayout, mask_b) == 0xA0, "StaSoundUnitLayout mask_b mismatch");
_Static_assert(offsetof(StaSoundAnimChannelLayout, transform_matrix) == 0x200, "StaSoundAnimChannelLayout transform_matrix mismatch");
_Static_assert(offsetof(StaSoundPlayerPose, rot_x) == 0x20, "StaSoundPlayerPose rot_x mismatch");
_Static_assert(offsetof(StaSoundPlayerPose, rot_y) == 0x24, "StaSoundPlayerPose rot_y mismatch");
_Static_assert(offsetof(StaSoundPlayerPose, rot_z) == 0x28, "StaSoundPlayerPose rot_z mismatch");
_Static_assert(offsetof(StaSoundPlayerMotionLayout, pose) == 0x18, "StaSoundPlayerMotionLayout pose mismatch");
_Static_assert(sizeof(StaSoundSessionEntry) == 0x4, "StaSoundSessionEntry size mismatch");
_Static_assert(offsetof(StaSoundSessionEntry, count) == 0x2, "StaSoundSessionEntry count mismatch");
_Static_assert(offsetof(StaSoundSessionState, secondary_status) == 0x4, "StaSoundSessionState secondary_status mismatch");
_Static_assert(offsetof(StaSoundSessionState, metric_table) == 0x80, "StaSoundSessionState metric_table mismatch");
_Static_assert(offsetof(StaSoundSessionState, entry_records) == 0xA0, "StaSoundSessionState entry_records mismatch");

typedef struct StaFontAuxTextStyle {
    u32 color;
    s32 bold_enabled;
    s32 italic_enabled;
    s32 sub_mode;
} StaFontAuxTextStyle;

typedef struct StaFontAuxCodeRange {
    u16 start_code;
    u16 end_code;
    u16 base_glyph_index;
} StaFontAuxCodeRange;

typedef struct StaFontAuxGlyph {
    f32 tex_u0;
    f32 tex_v0;
    f32 tex_u1;
    f32 tex_v1;
    s16 bearing_x;
    s16 bearing_y;
    s16 advance_x;
    u16 tex_slot;
} StaFontAuxGlyph;

typedef struct StaFontAuxFontData {
    u32 font_flags;
    u32 pad_04;
    u16 line_height;
    u16 pad_0a;
    u32 pad_0c;
    u16 range_count;
    u16 pad_12;
    u32 range_table_offset;
    u32 glyph_table_offset;
} StaFontAuxFontData;

typedef struct StaFontAuxVertex {
    f32 pos_x;
    f32 pos_y;
    u32 pad_08;
    u32 pad_0c;
    f32 tex_u;
    f32 tex_v;
    u32 color;
    u32 pad_1c;
} StaFontAuxVertex;

typedef struct StaFontAuxGlyphQuad {
    StaFontAuxVertex verts[4];
    u32 tex_slot;
    u32 pad_84[3];
} StaFontAuxGlyphQuad;

typedef struct StaFontAuxDmaQword {
    u64 lo;
    u64 hi;
} StaFontAuxDmaQword;

typedef struct StaFontAuxDrawState {
    f32 origin_x;
    u8 pad_04[0xC];
    StaVec4f cursor_pos;
    f32 sub_x;
    f32 sub_y;
    u32 pad_28;
    u16 active_clut_slot;
    u16 pad_2e;
    f32 scale_x;
    f32 scale_y;
    u8 pad_38[0x8];
    f32 sub_scale_x;
    f32 sub_scale_y;
    u32 default_color;
    u32 active_color;
    s32 bold_enabled;
    s32 italic_enabled;
    s32 sub_mode;
    u32 align_flags;
    f32 italic_slant;
    f32 line_spacing;
    u8 pad_68[0x8];
    f32 clip_min_x;
    f32 clip_min_y;
    f32 clip_max_x;
    f32 clip_max_y;
    u16 escape_char;
    u8 pad_82[0xE];
} StaFontAuxDrawState;

typedef struct StaFontAuxContext {
    u32 ref_count;
    u16 quad_count;
    u16 state_flags;
    StaFontAuxDmaQword *dma_buf_base;
    StaFontAuxDmaQword *dma_cursor;
    u32 dma_buf_size;
    u32 max_quads;
    StaFontAuxGlyphQuad *vertex_buf_base;
    StaFontAuxGlyphQuad *vertex_buf_cursor;
    u32 vertex_buf_size;
    u32 vertex_count;
    const StaFontAuxFontData *font_data;
    u16 active_clut_slot;
    u16 pad_2e;
    u64 tex_regs[16][2];
    u16 text_buf_size;
    u16 pad_132;
    u16 *text_buf;
} StaFontAuxContext;

typedef struct StaFontAuxSheetDesc {
    u32 pad_00;
    u8 kind;
    u8 pad_05[0x3B];
} StaFontAuxSheetDesc;

typedef struct StaFontAuxSheetTexTable {
    u32 tex_offsets[3];
    u32 pad_0c;
    u32 aux_offsets[3];
} StaFontAuxSheetTexTable;

typedef struct StaFontAuxSheet {
    u32 pad_00;
    u32 max_budget;
    u16 entry_count;
    u8 pad_0a;
    u8 video_mode;
    u32 tex_table_offset;
    u8 pad_10[0x10];
    StaFontAuxSheetDesc entries[1];
} StaFontAuxSheet;

typedef struct StaFontAuxTexEntry {
    struct StaFontAuxTexEntry *next;
    const StaFontAuxSheetDesc *desc;
    void (*on_tick)(struct StaFontAuxTexEntry *entry);
    void (*on_upload)(struct StaFontAuxTexEntry *entry);
    u8 pad_10[0xC];
    s32 skip_upload;
    u8 payload[0x60];
} StaFontAuxTexEntry;

typedef struct StaFontAuxTexManager {
    f32 accum_ms;
    f32 frame_ms;
    StaFontAuxSheet *sheet;
    const StaFontAuxSheetDesc *sheet_entries;
    u32 pad_10;
    u8 *arena_cursor;
    StaFontAuxTexEntry *entry_head;
    void *tex_ptrs[3];
    void *tex_bufs[3];
    u32 pad_34;
    u64 tex_slots_a[3];
    u64 tex_slots_b[3];
    u32 pad_68[2];
} StaFontAuxTexManager;

_Static_assert(sizeof(StaFontAuxTextStyle) == 0x10, "StaFontAuxTextStyle size mismatch");
_Static_assert(sizeof(StaFontAuxCodeRange) == 0x6, "StaFontAuxCodeRange size mismatch");
_Static_assert(sizeof(StaFontAuxGlyph) == 0x18, "StaFontAuxGlyph size mismatch");
_Static_assert(sizeof(StaFontAuxFontData) == 0x1C, "StaFontAuxFontData size mismatch");
_Static_assert(offsetof(StaFontAuxFontData, line_height) == 0x8, "StaFontAuxFontData line_height mismatch");
_Static_assert(offsetof(StaFontAuxFontData, range_count) == 0x10, "StaFontAuxFontData range_count mismatch");
_Static_assert(offsetof(StaFontAuxFontData, range_table_offset) == 0x14, "StaFontAuxFontData range_table_offset mismatch");
_Static_assert(offsetof(StaFontAuxFontData, glyph_table_offset) == 0x18, "StaFontAuxFontData glyph_table_offset mismatch");
_Static_assert(sizeof(StaFontAuxVertex) == 0x20, "StaFontAuxVertex size mismatch");
_Static_assert(offsetof(StaFontAuxVertex, tex_u) == 0x10, "StaFontAuxVertex tex_u mismatch");
_Static_assert(offsetof(StaFontAuxVertex, color) == 0x18, "StaFontAuxVertex color mismatch");
_Static_assert(sizeof(StaFontAuxGlyphQuad) == 0x90, "StaFontAuxGlyphQuad size mismatch");
_Static_assert(offsetof(StaFontAuxGlyphQuad, tex_slot) == 0x80, "StaFontAuxGlyphQuad tex_slot mismatch");
_Static_assert(sizeof(StaFontAuxDmaQword) == 0x10, "StaFontAuxDmaQword size mismatch");
_Static_assert(sizeof(StaFontAuxDrawState) == 0x90, "StaFontAuxDrawState size mismatch");
_Static_assert(offsetof(StaFontAuxDrawState, cursor_pos) == 0x10, "StaFontAuxDrawState cursor_pos mismatch");
_Static_assert(offsetof(StaFontAuxDrawState, active_color) == 0x4C, "StaFontAuxDrawState active_color mismatch");
_Static_assert(offsetof(StaFontAuxDrawState, clip_min_x) == 0x70, "StaFontAuxDrawState clip_min_x mismatch");
_Static_assert(offsetof(StaFontAuxDrawState, escape_char) == 0x80, "StaFontAuxDrawState escape_char mismatch");
_Static_assert(sizeof(StaFontAuxSheetDesc) == 0x40, "StaFontAuxSheetDesc size mismatch");
_Static_assert(offsetof(StaFontAuxSheetDesc, kind) == 0x4, "StaFontAuxSheetDesc kind mismatch");
_Static_assert(sizeof(StaFontAuxSheetTexTable) == 0x1C, "StaFontAuxSheetTexTable size mismatch");
_Static_assert(offsetof(StaFontAuxSheet, max_budget) == 0x4, "StaFontAuxSheet max_budget mismatch");
_Static_assert(offsetof(StaFontAuxSheet, entry_count) == 0x8, "StaFontAuxSheet entry_count mismatch");
_Static_assert(offsetof(StaFontAuxSheet, video_mode) == 0xB, "StaFontAuxSheet video_mode mismatch");
_Static_assert(offsetof(StaFontAuxSheet, tex_table_offset) == 0xC, "StaFontAuxSheet tex_table_offset mismatch");
_Static_assert(offsetof(StaFontAuxSheet, entries) == 0x20, "StaFontAuxSheet entries mismatch");

typedef struct StaSoundEmitterSlot {
    s8 active_flag;
    s8 voice_id;
    s8 bank_index;
    s8 stop_pending;
    s16 program_id;
    s16 note_id;
    s16 left_volume;
    s16 right_volume;
    s16 pan;
    s8 play_state;
    s8 loop_flag;
    StaVec4f position;
    u32 target_pos_addr;
    f32 min_distance;
    f32 max_distance;
    u32 padding_2c;
    s32 source_index;
    u32 target_node_addr;
    u8 padding_38[0x04];
    s16 aux_param;
    u8 padding_3e[0x2F];
    s8 saved_play_state;
    s8 fade_step;
    u8 padding_6f[0x11];
} StaSoundEmitterSlot;

_Static_assert(sizeof(StaSoundEmitterSlot) == 0x80, "StaSoundEmitterSlot size mismatch");
_Static_assert(offsetof(StaSoundEmitterSlot, position) == 0x10, "StaSoundEmitterSlot position offset mismatch");
_Static_assert(offsetof(StaSoundEmitterSlot, target_pos_addr) == 0x20, "StaSoundEmitterSlot target_pos_addr offset mismatch");
_Static_assert(offsetof(StaSoundEmitterSlot, target_node_addr) == 0x34, "StaSoundEmitterSlot target_node_addr offset mismatch");
_Static_assert(offsetof(StaSoundEmitterSlot, aux_param) == 0x3C, "StaSoundEmitterSlot aux_param offset mismatch");
_Static_assert(offsetof(StaSoundEmitterSlot, saved_play_state) == 0x6D, "StaSoundEmitterSlot saved_play_state offset mismatch");
_Static_assert(offsetof(StaSoundEmitterSlot, fade_step) == 0x6E, "StaSoundEmitterSlot fade_step offset mismatch");

typedef struct StaSoundEmitterMixSlot {
    s32 volume;
    s32 pan;
    s32 reserved_08;
    s32 aux_param;
} StaSoundEmitterMixSlot;

_Static_assert(sizeof(StaSoundEmitterMixSlot) == 0x10, "StaSoundEmitterMixSlot size mismatch");
_Static_assert(offsetof(StaSoundEmitterMixSlot, pan) == 0x04, "StaSoundEmitterMixSlot pan offset mismatch");
_Static_assert(offsetof(StaSoundEmitterMixSlot, aux_param) == 0x0C, "StaSoundEmitterMixSlot aux_param offset mismatch");

typedef struct StaSoundBankSlotMap {
    s8 primary_ids[8];
    s8 secondary_ids[8];
} StaSoundBankSlotMap;

_Static_assert(sizeof(StaSoundBankSlotMap) == 0x10, "StaSoundBankSlotMap size mismatch");
_Static_assert(offsetof(StaSoundBankSlotMap, secondary_ids) == 0x08, "StaSoundBankSlotMap secondary_ids offset mismatch");

typedef struct StaSysInitPackHeader {
    u32 data_offset;
} StaSysInitPackHeader;

_Static_assert(sizeof(StaSysInitPackHeader) == 0x4, "StaSysInitPackHeader size mismatch");

typedef struct StaSysInitPlayerCtrl {
    u8 padding_head[0x94];
    u8 mode_flags;
    u8 padding_tail[3];
} StaSysInitPlayerCtrl;

_Static_assert(offsetof(StaSysInitPlayerCtrl, mode_flags) == 0x94, "StaSysInitPlayerCtrl mode_flags offset mismatch");

typedef struct StaSysInitSectorBlock {
    u8 *base_data;
} StaSysInitSectorBlock;

typedef struct StaSysInitSectorTable {
    u8 padding_head[0x10];
    StaSysInitSectorBlock *block;
} StaSysInitSectorTable;

typedef struct StaSysInitSectorMeta {
    StaSysInitSectorTable *table;
} StaSysInitSectorMeta;

typedef struct StaSysInitSectorEntry {
    StaSysInitSectorMeta *meta;
} StaSysInitSectorEntry;

typedef struct StaSysInitSectorBundle {
    StaSysInitSectorEntry *entry;
} StaSysInitSectorBundle;

typedef struct StaSysInitStageSector {
    u8 padding_head[0x84];
    StaSysInitSectorBundle *bundle;
} StaSysInitStageSector;

typedef struct StaSysInitPlayerSheet {
    u8 padding_head[0x510];
    StaSysInitPlayerCtrl *player_ctrl;
    u8 padding_514[0x2C];
    StaSysInitStageSector *primary_sector;
    StaSysInitStageSector *alt_sector;
} StaSysInitPlayerSheet;

typedef struct StaSoundChunkHeader {
    u32 tag;
    u32 size;
    u32 data_offset_packed;
    u16 type_id;
    u16 child_count;
} StaSoundChunkHeader;

typedef struct StaSoundSubBlockHeader {
    u32 tag_or_stride;
    u32 data_size;
    u32 reserved_08;
    u32 name_len;
} StaSoundSubBlockHeader;

typedef struct StaSoundTablePair {
    u32 entry_index;
    u32 table_value;
} StaSoundTablePair;

typedef struct StaSoundStreamPayload {
    u16 track_id;
    s16 fade_param;
    s16 pan_param;
    s8 channel_mode;
    s8 priority_flag;
} StaSoundStreamPayload;

typedef struct StaSoundBgmPrepInfo {
    const void *src_data;
    u32 bgm_flags;
    u32 size;
    u16 bgm_rate;
    u16 bgm_channels;
} StaSoundBgmPrepInfo;

typedef struct StaSoundStreamEntry {
    u32 active_flag;
    u32 track_id;
    u16 fade_param;
    u16 pan_param;
    u32 channel_mode;
    u32 priority_flag;
} StaSoundStreamEntry;

typedef struct StaSoundBankSlot {
    u32 state;
    u32 chunk_offset;
    u32 entry_count;
    u8 flags;
    u8 padding_0d[3];
} StaSoundBankSlot;

typedef struct StaSoundSource3D {
    s32 sound_id;
    s32 channel_id;
    f32 min_distance;
    s32 shape_type;
    f32 falloff_range;
    s32 secondary_sound_id;
    s32 secondary_channel;
    s8 volume;
    s8 active;
    s16 kind;
    StaVec4f position;
    StaVec4f ext_position;
    f32 half_extent_x;
    f32 half_extent_y;
    f32 half_extent_z;
    u32 padding_4c;
} StaSoundSource3D;

typedef struct StaSoundSourcePreset {
    StaVec4f position;
    StaVec4f ext_position;
    u16 sound_id;
    u16 kind;
    f32 falloff_range;
    f32 secondary_scalar;
    u32 padding_2c;
    u8 volume;
    u8 shape_type;
    u16 secondary_sound_id;
    f32 half_extent_x;
    f32 half_extent_y;
    f32 half_extent_z;
} StaSoundSourcePreset;

typedef struct StaSoundAreaAudioTable {
    u8 padding_00[0x10];
    StaVec4f origin;
    u8 padding_20[0x5A];
    u16 source_count;
    u8 padding_7c[0xD0];
    const StaSoundSourcePreset *presets;
} StaSoundAreaAudioTable;

typedef struct StaSoundChunkRef {
    const StaSoundChunkHeader *header;
} StaSoundChunkRef;

typedef struct StaSoundStageBankHolder {
    u8 padding_00[0x10];
    const StaSoundChunkRef *chunk_ref;
} StaSoundStageBankHolder;

typedef struct StaSoundStageBankHandle {
    const StaSoundStageBankHolder *holder;
} StaSoundStageBankHandle;

typedef struct StaSoundStageBankInner {
    const StaSoundStageBankHandle *handle;
} StaSoundStageBankInner;

typedef struct StaSoundStageBankNode {
    const StaSoundStageBankInner *inner;
} StaSoundStageBankNode;

typedef struct StaSoundStageBankOwner {
    u8 padding_00[0x84];
    const StaSoundStageBankNode *node;
} StaSoundStageBankOwner;

typedef struct StaSoundStageMount {
    u32 reserved_00;
    const StaSoundStageBankHandle *bank_handle;
} StaSoundStageMount;

typedef struct StaSoundPlayerModeNode {
    u8 padding_00[0x94];
    u8 mode_flags;
} StaSoundPlayerModeNode;

typedef struct StaPlayerAudioSheetLayout {
    u8 padding_00[0x510];
    const StaSoundPlayerModeNode *mode_node;
    u8 padding_514[0x2C];
    const StaSoundStageBankOwner *primary_bank_owner;
    const StaSoundStageBankOwner *secondary_bank_owner;
} StaPlayerAudioSheetLayout;

_Static_assert(sizeof(StaSoundChunkHeader) == 0x10, "StaSoundChunkHeader size mismatch");
_Static_assert(offsetof(StaSoundChunkHeader, data_offset_packed) == 0x8, "StaSoundChunkHeader data_offset_packed mismatch");
_Static_assert(offsetof(StaSoundChunkHeader, type_id) == 0xC, "StaSoundChunkHeader type_id mismatch");
_Static_assert(sizeof(StaSoundSubBlockHeader) == 0x10, "StaSoundSubBlockHeader size mismatch");
_Static_assert(offsetof(StaSoundSubBlockHeader, data_size) == 0x4, "StaSoundSubBlockHeader data_size mismatch");
_Static_assert(offsetof(StaSoundSubBlockHeader, name_len) == 0xC, "StaSoundSubBlockHeader name_len mismatch");
_Static_assert(sizeof(StaSoundTablePair) == 0x8, "StaSoundTablePair size mismatch");
_Static_assert(sizeof(StaSoundStreamPayload) == 0x8, "StaSoundStreamPayload size mismatch");
_Static_assert(sizeof(StaSoundStreamEntry) == 0x14, "StaSoundStreamEntry size mismatch");
_Static_assert(offsetof(StaSoundStreamEntry, track_id) == 0x4, "StaSoundStreamEntry track_id mismatch");
_Static_assert(sizeof(StaSoundBankSlot) == 0x10, "StaSoundBankSlot size mismatch");
_Static_assert(offsetof(StaSoundBankSlot, flags) == 0xC, "StaSoundBankSlot flags mismatch");
_Static_assert(sizeof(StaSoundSource3D) == 0x50, "StaSoundSource3D size mismatch");
_Static_assert(offsetof(StaSoundSource3D, kind) == 0x1E, "StaSoundSource3D kind mismatch");
_Static_assert(offsetof(StaSoundSource3D, position) == 0x20, "StaSoundSource3D position mismatch");
_Static_assert(offsetof(StaSoundSource3D, half_extent_z) == 0x48, "StaSoundSource3D half_extent_z mismatch");
_Static_assert(sizeof(StaSoundSourcePreset) == 0x40, "StaSoundSourcePreset size mismatch");
_Static_assert(offsetof(StaSoundSourcePreset, sound_id) == 0x20, "StaSoundSourcePreset sound_id mismatch");
_Static_assert(offsetof(StaSoundSourcePreset, half_extent_z) == 0x3C, "StaSoundSourcePreset half_extent_z mismatch");
_Static_assert(offsetof(StaSoundPlayerModeNode, mode_flags) == 0x94, "StaSoundPlayerModeNode mode_flags mismatch");

typedef struct StaEquipInitCoreSlot {
    u8 padding_head[0x140];
    u16 anim_id;
    u16 padding_142;
    f32 anim_timer;
    f32 anim_rate;
    u32 padding_14c;
    f32 active_weight;
    u8 padding_tail[0x1C];
} StaEquipInitCoreSlot;

typedef struct StaEquipInitCoreSubEntry {
    u8 anim_id;
    u8 rate_byte;
    u16 flags;
} StaEquipInitCoreSubEntry;

typedef struct StaEquipInitCoreActionEntry {
    u8 anim_id;
    u8 rate_byte;
    u16 blend_packed;
} StaEquipInitCoreActionEntry;

typedef struct StaEquipInitCoreAnimState {
    u8 padding_head[0x8];
    s32 anim_id;
    f32 cur_time;
    f32 prev_time;
    f32 rate;
    f32 blend_in;
    f32 blend_out;
} StaEquipInitCoreAnimState;

typedef struct StaEquipInitCoreSheet {
    u8 padding_head[0x18C];
    StaEquipInitAnimSlot *anim_slot;
    u8 padding_190[0x8];
    StaVec4f *pose_vectors;
    u32 padding_19c;
    StaEquipInitCoreActionEntry *action_table;
    u32 padding_1a4;
    StaEquipInitCoreAnimState *anim_state;
    u8 padding_1ac[0x14];
    StaVec4f motion_pos_vec;
    StaVec4f motion_vel_vec;
} StaEquipInitCoreSheet;

typedef struct StaEquipInitCoreStats {
    u8 padding_head[0x246];
    u16 motion_speed_raw;
} StaEquipInitCoreStats;

typedef struct StaEquipInitCoreUnit {
    u16 unit_kind;
    u8 padding_02[0x76];
    u32 link_count;
    u32 equip_slot_count;
    u8 padding_80;
    u8 slots_enabled;
    u8 slot_map[0x426];
    u32 slot_aux_word_a;
    u16 slot_aux_half;
    u16 slot_aux_pad;
    u32 slot_aux_word_b;
    u32 slot_values[25];
    StaEquipProfile *profile;
    StaEquipSlot *equip_slots;
    u8 padding_pre_slot[0x81];
    u8 active_slot_id;
    u8 padding_pre_flags[0xE];
    u8 control_flags_a;
    u8 status_byte;
    u8 control_flags_b;
    u8 control_flags_c;
    u8 control_flags_d;
    u8 control_flags_e;
    u8 control_flags_f;
    u8 control_flags_pad;
    f32 motion_scalars[10];
    u8 padding_mid_params[0x28];
    s8 state_param_a;
    s8 state_param_b;
    s8 state_param_c;
    u8 state_param_d;
    u8 padding_60c[0x54];
    StaVec4f anchor_pos;
    StaVec4f aux_pos;
    u8 padding_680[0x34];
    u16 equip_half_slots[8];
    u8 padding_6c4[0xC];
    s16 cur_action_id;
    s16 next_action_id;
    s8 next_blend_in;
    s8 next_blend_out;
    u8 next_flags;
    u8 padding_6d7;
    u8 padding_tail_slots[0x38];
    u16 equip_word_a;
    u16 equip_word_b;
} StaEquipInitCoreUnit;

_Static_assert(sizeof(StaEquipInitCoreSlot) == 0x170, "StaEquipInitCoreSlot size mismatch");
_Static_assert(offsetof(StaEquipInitCoreSlot, anim_id) == 0x140, "StaEquipInitCoreSlot anim_id mismatch");
_Static_assert(offsetof(StaEquipInitCoreSlot, anim_timer) == 0x144, "StaEquipInitCoreSlot anim_timer mismatch");
_Static_assert(offsetof(StaEquipInitCoreSlot, anim_rate) == 0x148, "StaEquipInitCoreSlot anim_rate mismatch");
_Static_assert(offsetof(StaEquipInitCoreSlot, active_weight) == 0x150, "StaEquipInitCoreSlot active_weight mismatch");
_Static_assert(sizeof(StaEquipInitCoreSubEntry) == 0x4, "StaEquipInitCoreSubEntry size mismatch");
_Static_assert(sizeof(StaEquipInitCoreActionEntry) == 0x4, "StaEquipInitCoreActionEntry size mismatch");
_Static_assert(offsetof(StaEquipInitCoreAnimState, anim_id) == 0x8, "StaEquipInitCoreAnimState anim_id mismatch");
_Static_assert(offsetof(StaEquipInitCoreAnimState, cur_time) == 0xC, "StaEquipInitCoreAnimState cur_time mismatch");
_Static_assert(offsetof(StaEquipInitCoreAnimState, prev_time) == 0x10, "StaEquipInitCoreAnimState prev_time mismatch");
_Static_assert(offsetof(StaEquipInitCoreAnimState, rate) == 0x14, "StaEquipInitCoreAnimState rate mismatch");
_Static_assert(offsetof(StaEquipInitCoreAnimState, blend_out) == 0x1C, "StaEquipInitCoreAnimState blend_out mismatch");
_Static_assert(offsetof(StaEquipInitCoreStats, motion_speed_raw) == 0x246, "StaEquipInitCoreStats motion_speed_raw mismatch");
_Static_assert(offsetof(StaEquipInitCoreUnit, equip_slot_count) == 0x7C, "StaEquipInitCoreUnit equip_slot_count mismatch");
_Static_assert(offsetof(StaEquipInitCoreUnit, slot_values) == 0x4B4, "StaEquipInitCoreUnit slot_values mismatch");

typedef struct StaIopStreamTransferState {
    s32 state;
    s32 remaining_size;
    u32 iop_cursor_addr;
    u32 iop_buf_addrs[2];
    u32 alloc_chunk_size;
    s32 dma_id;
} StaIopStreamTransferState;

typedef struct StaIopAudioBank {
    u32 iop_addr;
    u32 aux_iop_addr;
    u32 wave_iop_addr;
    u32 iop_size;
    u32 wave_size;
    s16 slot_index;
    s16 sub_slot;
    u8 padding_18[8];
} StaIopAudioBank;

typedef struct StaIopAudioVoice {
    u32 iop_addr;
    u32 buf_size;
    s32 bank_index;
    s32 channel_id;
} StaIopAudioVoice;

typedef struct StaIopAudioChanMap {
    s8 program;
    s8 slot_index;
    s8 active;
    u8 padding_03;
} StaIopAudioChanMap;

typedef struct StaIopAudioStreamSlot {
    s32 handle;
    u32 flags;
    s16 left_vol;
    s16 right_vol;
    s32 pitch_param;
    s32 pan_param;
    s16 aux_left;
    s16 aux_right;
    u8 padding_18[8];
} StaIopAudioStreamSlot;

typedef struct StaIopAudioState {
    StaIopAudioBank banks[16];
    StaIopAudioVoice voices[8];
    StaIopAudioChanMap channel_map[64];
    StaIopAudioStreamSlot stream_slots[5];
    s8 bank_channels[8][32];
} StaIopAudioState;

typedef struct StaIopDmaQueueState {
    u32 iop_dst;
    u32 ee_src;
    s32 remaining;
    u32 aligned_chunk;
    u32 chunk_size;
    s32 dma_id;
    s32 active;
    u32 padding_1c;
} StaIopDmaQueueState;

typedef struct StaSifDmaData {
    u32 src_addr;
    u32 dst_addr;
    u32 size;
    u32 attr;
} StaSifDmaData;

_Static_assert(sizeof(StaIopStreamTransferState) == 0x1C, "StaIopStreamTransferState size mismatch");
_Static_assert(offsetof(StaIopStreamTransferState, dma_id) == 0x18, "StaIopStreamTransferState dma_id mismatch");
_Static_assert(sizeof(StaIopAudioBank) == 0x20, "StaIopAudioBank size mismatch");
_Static_assert(offsetof(StaIopAudioBank, slot_index) == 0x14, "StaIopAudioBank slot_index mismatch");
_Static_assert(offsetof(StaIopAudioBank, sub_slot) == 0x16, "StaIopAudioBank sub_slot mismatch");
_Static_assert(sizeof(StaIopAudioVoice) == 0x10, "StaIopAudioVoice size mismatch");
_Static_assert(offsetof(StaIopAudioVoice, channel_id) == 0xC, "StaIopAudioVoice channel_id mismatch");
_Static_assert(sizeof(StaIopAudioChanMap) == 0x4, "StaIopAudioChanMap size mismatch");
_Static_assert(sizeof(StaIopAudioStreamSlot) == 0x20, "StaIopAudioStreamSlot size mismatch");
_Static_assert(offsetof(StaIopAudioStreamSlot, aux_right) == 0x16, "StaIopAudioStreamSlot aux_right mismatch");
_Static_assert(sizeof(StaIopAudioState) == 0x520, "StaIopAudioState size mismatch");
_Static_assert(offsetof(StaIopAudioState, voices) == 0x200, "StaIopAudioState voices mismatch");
_Static_assert(offsetof(StaIopAudioState, channel_map) == 0x280, "StaIopAudioState channel_map mismatch");
_Static_assert(offsetof(StaIopAudioState, stream_slots) == 0x380, "StaIopAudioState stream_slots mismatch");
_Static_assert(offsetof(StaIopAudioState, bank_channels) == 0x420, "StaIopAudioState bank_channels mismatch");
_Static_assert(sizeof(StaIopDmaQueueState) == 0x20, "StaIopDmaQueueState size mismatch");
_Static_assert(offsetof(StaIopDmaQueueState, active) == 0x18, "StaIopDmaQueueState active mismatch");
_Static_assert(sizeof(StaSifDmaData) == 0x10, "StaSifDmaData size mismatch");

typedef struct StaIopSeqTrackInfo {
    const void *wave_ptr;
    u32 sample_rate;
    u32 wave_bytes;
    u16 left_vol;
    u16 right_vol;
} StaIopSeqTrackInfo;

typedef struct StaIopBgmState {
    u32 iop_addr;
    s32 dma_id;
    u16 left_vol;
    u16 right_vol;
    u8 status;
    u8 pad_0d;
    u8 paused;
    u8 pad_0f;
    u32 buf_size;
    u32 chunk_size;
    u8 padding_tail[0x8];
} StaIopBgmState;

typedef struct StaIopSifDmaData {
    u32 data;
    u32 addr;
    u32 size;
    u32 mode;
    u8 padding_tail[0x30];
} StaIopSifDmaData;

typedef struct StaIopVoiceBatchPacket {
    u16 left_gains[63];
    u16 right_gains[63];
    u16 voice_keys[63];
    u16 flags[63];
    s32 count;
} StaIopVoiceBatchPacket;

typedef struct StaIopVoiceUpdate {
    s32 volume;
    s32 pan;
    u32 reserved;
    u32 flags;
} StaIopVoiceUpdate;

_Static_assert(sizeof(StaIopBgmState) == 0x20, "StaIopBgmState size mismatch");
_Static_assert(offsetof(StaIopBgmState, status) == 0xC, "StaIopBgmState status mismatch");
_Static_assert(offsetof(StaIopBgmState, paused) == 0xE, "StaIopBgmState paused mismatch");
_Static_assert(offsetof(StaIopBgmState, buf_size) == 0x10, "StaIopBgmState buf_size mismatch");
_Static_assert(offsetof(StaIopBgmState, chunk_size) == 0x14, "StaIopBgmState chunk_size mismatch");
_Static_assert(sizeof(StaIopSifDmaData) == 0x40, "StaIopSifDmaData size mismatch");
_Static_assert(sizeof(StaIopVoiceBatchPacket) == 0x1FC, "StaIopVoiceBatchPacket size mismatch");
_Static_assert(offsetof(StaIopVoiceBatchPacket, count) == 0x1F8, "StaIopVoiceBatchPacket count mismatch");
_Static_assert(sizeof(StaIopVoiceUpdate) == 0x10, "StaIopVoiceUpdate size mismatch");
_Static_assert(offsetof(StaIopVoiceUpdate, flags) == 0xC, "StaIopVoiceUpdate flags mismatch");

typedef struct StaPadButtonRepeat {
    u8 initial_delay;
    u8 repeat_interval;
    u8 timer;
    u8 state;
} StaPadButtonRepeat;

typedef struct StaPadSlot {
    u8 dma_buf[0x100];
    u16 header_half;
    u16 buttons;
    u8 payload[0x1C];
    u16 edge_buttons;
    u16 repeat_buttons;
    StaPadButtonRepeat repeat_slots[16];
    u16 repeat_mask;
    u16 pad_166;
    s32 pad_state;
    s32 req_state;
    s32 act_count;
    u8 act_direct[6];
    u8 phase;
    u8 saved_phase;
    u8 mode_id;
    u8 caps;
    u8 ready_status;
    u8 pending_cmd;
    u8 lock_mode;
    u8 target_press;
    u8 actuator_enable;
    u8 pad_tail[0x3D];
} StaPadSlot;

typedef struct StaPadManager {
    StaPadSlot slots[8];
    u8 port_active_mask[2];
    u8 pad_tail[0x3E];
} StaPadManager;

_Static_assert(sizeof(StaPadButtonRepeat) == 0x4, "StaPadButtonRepeat size mismatch");
_Static_assert(sizeof(StaPadSlot) == 0x1C0, "StaPadSlot size mismatch");
_Static_assert(offsetof(StaPadSlot, header_half) == 0x100, "StaPadSlot header_half mismatch");
_Static_assert(offsetof(StaPadSlot, buttons) == 0x102, "StaPadSlot buttons mismatch");
_Static_assert(offsetof(StaPadSlot, edge_buttons) == 0x120, "StaPadSlot edge_buttons mismatch");
_Static_assert(offsetof(StaPadSlot, repeat_buttons) == 0x122, "StaPadSlot repeat_buttons mismatch");
_Static_assert(offsetof(StaPadSlot, repeat_slots) == 0x124, "StaPadSlot repeat_slots mismatch");
_Static_assert(offsetof(StaPadSlot, repeat_mask) == 0x164, "StaPadSlot repeat_mask mismatch");
_Static_assert(offsetof(StaPadSlot, pad_state) == 0x168, "StaPadSlot pad_state mismatch");
_Static_assert(offsetof(StaPadSlot, req_state) == 0x16C, "StaPadSlot req_state mismatch");
_Static_assert(offsetof(StaPadSlot, act_count) == 0x170, "StaPadSlot act_count mismatch");
_Static_assert(offsetof(StaPadSlot, act_direct) == 0x174, "StaPadSlot act_direct mismatch");
_Static_assert(offsetof(StaPadSlot, phase) == 0x17A, "StaPadSlot phase mismatch");
_Static_assert(offsetof(StaPadSlot, saved_phase) == 0x17B, "StaPadSlot saved_phase mismatch");
_Static_assert(offsetof(StaPadSlot, mode_id) == 0x17C, "StaPadSlot mode_id mismatch");
_Static_assert(offsetof(StaPadSlot, caps) == 0x17D, "StaPadSlot caps mismatch");
_Static_assert(offsetof(StaPadSlot, ready_status) == 0x17E, "StaPadSlot ready_status mismatch");
_Static_assert(offsetof(StaPadSlot, pending_cmd) == 0x17F, "StaPadSlot pending_cmd mismatch");
_Static_assert(offsetof(StaPadSlot, lock_mode) == 0x180, "StaPadSlot lock_mode mismatch");
_Static_assert(offsetof(StaPadSlot, target_press) == 0x181, "StaPadSlot target_press mismatch");
_Static_assert(offsetof(StaPadSlot, actuator_enable) == 0x182, "StaPadSlot actuator_enable mismatch");
_Static_assert(sizeof(StaPadManager) == 0xE40, "StaPadManager size mismatch");
_Static_assert(offsetof(StaPadManager, port_active_mask) == 0xE00, "StaPadManager port_active_mask mismatch");

typedef void (*StaStreamQueueCallback)(s32 param);

typedef struct StaStreamQueueSlot {
    u8 status;
    u8 control;
    u16 reserved_02;
    u32 reserved_04;
    u32 remaining_bytes;
    u16 priority;
    u16 stream_flag;
    u8 *base_buf;
    u8 *cur_buf;
    s32 active_index;
} StaStreamQueueSlot;

typedef struct StaStreamQueueOps {
    s32 (*on_open)(StaStreamQueueSlot *slot, void *param);
    s32 (*on_read)(StaStreamQueueSlot *slot, u32 chunk_bytes);
    s32 (*on_close)(StaStreamQueueSlot *slot);
    s32 (*on_poll)(StaStreamQueueSlot *slot);
} StaStreamQueueOps;

typedef struct StaSpatialSoundSlot {
    s32 voice_id;
    f32 timer;
    f32 duration;
    u32 reserved_0c;
    StaVec4f pos;
    StaVec4f vel;
    f32 volume;
    f32 pitch_scale;
    u32 reserved_38[2];
} StaSpatialSoundSlot;

typedef struct StaStreamArenaSummary {
    StaBatchSummary base;
    u8 mode_flags;
    u8 reserved_19[3];
} StaStreamArenaSummary;

typedef struct StaSoundBankChunkRef {
    StaBatchChunk *chunk;
    u32 reserved_04;
    u8 state_flags;
    u8 reserved_09[3];
} StaSoundBankChunkRef;

typedef struct StaSoundStreamBankSlot {
    s32 load_state;
    StaStreamQueueSlot *stream_slot;
    u32 file_size;
    u32 bytes_copied;
    StaBatchChunk *batch_chunk;
    u32 reserved_14;
    u32 active_flag;
    char path[256];
} StaSoundStreamBankSlot;

typedef struct StaStamChunkHeader {
    u32 magic;
    u32 chunk_size;
    u32 header_info;
    u16 reserved_0c;
    u16 child_count;
} StaStamChunkHeader;

typedef struct StaSeBankLoader {
    s32 pending_bank_id;
    s32 active_bank_id;
    s32 bank_mode;
    s32 is_loaded;
    StaStreamQueueSlot *stream_slot;
    u32 total_bytes;
    u32 bytes_loaded;
    u32 reserved_1c;
} StaSeBankLoader;

_Static_assert(offsetof(StaStreamQueueSlot, remaining_bytes) == 0x8, "StaStreamQueueSlot remaining_bytes mismatch");
_Static_assert(offsetof(StaStreamQueueSlot, priority) == 0xC, "StaStreamQueueSlot priority mismatch");
_Static_assert(offsetof(StaStreamQueueSlot, stream_flag) == 0xE, "StaStreamQueueSlot stream_flag mismatch");
_Static_assert(sizeof(StaSpatialSoundSlot) == 0x40, "StaSpatialSoundSlot size mismatch");
_Static_assert(offsetof(StaSpatialSoundSlot, timer) == 0x4, "StaSpatialSoundSlot timer mismatch");
_Static_assert(offsetof(StaSpatialSoundSlot, duration) == 0x8, "StaSpatialSoundSlot duration mismatch");
_Static_assert(offsetof(StaSpatialSoundSlot, pos) == 0x10, "StaSpatialSoundSlot pos mismatch");
_Static_assert(offsetof(StaSpatialSoundSlot, vel) == 0x20, "StaSpatialSoundSlot vel mismatch");
_Static_assert(offsetof(StaSpatialSoundSlot, volume) == 0x30, "StaSpatialSoundSlot volume mismatch");
_Static_assert(offsetof(StaSpatialSoundSlot, pitch_scale) == 0x34, "StaSpatialSoundSlot pitch_scale mismatch");
_Static_assert(sizeof(StaStreamArenaSummary) == 0x1C, "StaStreamArenaSummary size mismatch");
_Static_assert(offsetof(StaStreamArenaSummary, mode_flags) == 0x18, "StaStreamArenaSummary mode_flags mismatch");
_Static_assert(sizeof(StaStamChunkHeader) == 0x10, "StaStamChunkHeader size mismatch");
_Static_assert(offsetof(StaStamChunkHeader, chunk_size) == 0x4, "StaStamChunkHeader chunk_size mismatch");
_Static_assert(offsetof(StaStamChunkHeader, header_info) == 0x8, "StaStamChunkHeader header_info mismatch");
_Static_assert(offsetof(StaStamChunkHeader, child_count) == 0xE, "StaStamChunkHeader child_count mismatch");

typedef s32 (*StaStopCheckFn)(void);

typedef struct StaMovieViBufTag {
    u64 pts;
    u64 dts;
    u32 offset;
    u32 len;
} StaMovieViBufTag;

typedef struct StaMovieViBuf {
    u8 *data;
    u8 padding_04[0xC];
    s32 dma_src_rem;
    s32 dma_n;
    u8 padding_18[0x28];
    s32 sema;
    s32 padding_44;
    u64 total_bytes;
    StaMovieViBufTag *tags;
    s32 tag_max;
    s32 tag_num;
    s32 tag_write_idx;
} StaMovieViBuf;

typedef struct StaMovieMpegHeader {
    u8 padding_00[0x8];
    s32 frame_count;
    u8 padding_0c[0x3C];
} StaMovieMpegHeader;

typedef struct StaMovieVideoDec {
    StaMovieMpegHeader mpeg;
    StaMovieViBuf vi_buf;
    s32 state;
    s32 padding_ac;
} StaMovieVideoDec;

typedef struct StaMovieAudioDec {
    s32 state;
    u8 padding_04[0x40];
    s32 iop_buf;
    s32 total_bytes;
    u8 padding_4c[0x8];
    s32 total_bytes_sent;
    s32 iop_zero_buf;
    s32 padding_5c;
} StaMovieAudioDec;

typedef struct StaMovieReadBuf {
    u8 data[0x50000];
    s32 put_idx;
    s32 count;
    s32 size;
} StaMovieReadBuf;

typedef struct StaMovieStreamCbData {
    u8 padding_00[0x8];
    const u8 *data;
    s32 len;
    u64 pts;
    u64 dts;
} StaMovieStreamCbData;

typedef struct StaMovieStrFile {
    s32 is_dvd_stream;
    s32 size;
    s32 base_sector;
    u8 padding_0c[0x20];
    s32 iop_buf;
    s32 fd;
} StaMovieStrFile;

typedef struct StaMovieVoBuf {
    u8 bytes[0x50];
} StaMovieVoBuf;

typedef struct StaMovieFadeWork {
    u8 bytes[0x64];
} StaMovieFadeWork;

typedef struct StaMovieCscOutputSlot {
    u8 pixels[0x118000];
} StaMovieCscOutputSlot;

typedef struct StaMovieCscInputSlot {
    u32 status;
    u8 padding_04[0x3C];
    u8 frame_top[0x1AB00];
    u8 frame_bottom[0x1AB00];
} StaMovieCscInputSlot;

typedef struct StaMovieOverlayQuad {
    u8 padding_00[0x14];
    f32 scale_x;
    f32 scale_y;
    u8 padding_1c[0x10];
    f32 pos_x;
    f32 pos_y;
    u8 padding_34[0x8];
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} StaMovieOverlayQuad;

typedef struct StaMovieMenuCmd {
    s32 state_id;
    u32 buttons;
    u8 next_mode;
    u8 padding_09[0x3];
    s8 fade_flag;
    u8 padding_0d[0x7];
    u8 screen_flags;
} StaMovieMenuCmd;

typedef struct StaMovieSpriteEntry {
    u32 matrix_index;
    u8 padding_04[0x3B];
    u8 alpha;
} StaMovieSpriteEntry;

typedef struct StaMovieSpriteList {
    u32 count;
    StaMovieSpriteEntry *entries;
} StaMovieSpriteList;

_Static_assert(sizeof(StaMovieViBufTag) == 0x18, "StaMovieViBufTag size mismatch");
_Static_assert(offsetof(StaMovieViBufTag, offset) == 0x10, "StaMovieViBufTag offset mismatch");
_Static_assert(sizeof(StaMovieMpegHeader) == 0x48, "StaMovieMpegHeader size mismatch");
_Static_assert(offsetof(StaMovieMpegHeader, frame_count) == 0x8, "StaMovieMpegHeader frame_count mismatch");
_Static_assert(sizeof(StaMovieAudioDec) == 0x60, "StaMovieAudioDec size mismatch");
_Static_assert(offsetof(StaMovieAudioDec, iop_buf) == 0x44, "StaMovieAudioDec iop_buf mismatch");
_Static_assert(offsetof(StaMovieAudioDec, total_bytes) == 0x48, "StaMovieAudioDec total_bytes mismatch");
_Static_assert(offsetof(StaMovieAudioDec, total_bytes_sent) == 0x54, "StaMovieAudioDec total_bytes_sent mismatch");
_Static_assert(offsetof(StaMovieAudioDec, iop_zero_buf) == 0x58, "StaMovieAudioDec iop_zero_buf mismatch");
_Static_assert(sizeof(StaMovieReadBuf) == 0x5000C, "StaMovieReadBuf size mismatch");
_Static_assert(offsetof(StaMovieReadBuf, put_idx) == 0x50000, "StaMovieReadBuf put_idx mismatch");
_Static_assert(offsetof(StaMovieReadBuf, size) == 0x50008, "StaMovieReadBuf size mismatch");
_Static_assert(sizeof(StaMovieStrFile) == 0x34, "StaMovieStrFile size mismatch");
_Static_assert(offsetof(StaMovieStrFile, iop_buf) == 0x2C, "StaMovieStrFile iop_buf mismatch");
_Static_assert(offsetof(StaMovieStrFile, fd) == 0x30, "StaMovieStrFile fd mismatch");
_Static_assert(sizeof(StaMovieVoBuf) == 0x50, "StaMovieVoBuf size mismatch");
_Static_assert(sizeof(StaMovieFadeWork) == 0x64, "StaMovieFadeWork size mismatch");
_Static_assert(sizeof(StaMovieCscOutputSlot) == 0x118000, "StaMovieCscOutputSlot size mismatch");
_Static_assert(sizeof(StaMovieCscInputSlot) == 0x35640, "StaMovieCscInputSlot size mismatch");
_Static_assert(offsetof(StaMovieCscInputSlot, frame_top) == 0x40, "StaMovieCscInputSlot frame_top mismatch");
_Static_assert(offsetof(StaMovieCscInputSlot, frame_bottom) == 0x1AB40, "StaMovieCscInputSlot frame_bottom mismatch");
_Static_assert(sizeof(StaMovieOverlayQuad) == 0x40, "StaMovieOverlayQuad size mismatch");
_Static_assert(offsetof(StaMovieOverlayQuad, scale_x) == 0x14, "StaMovieOverlayQuad scale_x mismatch");
_Static_assert(offsetof(StaMovieOverlayQuad, pos_x) == 0x2C, "StaMovieOverlayQuad pos_x mismatch");
_Static_assert(offsetof(StaMovieOverlayQuad, alpha) == 0x3F, "StaMovieOverlayQuad alpha mismatch");
_Static_assert(offsetof(StaMovieMenuCmd, fade_flag) == 0xC, "StaMovieMenuCmd fade_flag mismatch");
_Static_assert(offsetof(StaMovieMenuCmd, screen_flags) == 0x14, "StaMovieMenuCmd screen_flags mismatch");
_Static_assert(sizeof(StaMovieSpriteEntry) == 0x40, "StaMovieSpriteEntry size mismatch");
_Static_assert(offsetof(StaMovieSpriteEntry, alpha) == 0x3F, "StaMovieSpriteEntry alpha mismatch");

typedef struct StaRayProbeSegment {
    StaVec4f end_pos;
    StaVec4f start_pos;
} StaRayProbeSegment;

typedef struct StaRayProbeHitResult {
    u8 padding_head[0x24];
    u32 hit_flag;
    u8 padding_tail[0x18];
} StaRayProbeHitResult;

typedef struct StaRayProbeHitDesc {
    u8 padding_head[0x30];
    u8 hit_flags;
    u8 hit_flags_b;
} StaRayProbeHitDesc;

typedef struct StaRayProbeSlotEntry {
    u8 padding_head[0x2A];
    u8 state_index;
    u8 padding_2b;
    u8 flags;
    u8 padding_2d[0x3];
    u16 stats[16];
} StaRayProbeSlotEntry;

typedef struct StaRayProbeSlotDescA {
    u8 padding_head[0x25];
    s8 slot_id_s8;
    u8 padding_26[0x2];
    u8 flags_28;
} StaRayProbeSlotDescA;

typedef struct StaRayProbeSlotDescB {
    u8 padding_head[0x22];
    s8 slot_id_s8;
    u8 padding_23;
    u8 flags_24;
} StaRayProbeSlotDescB;

typedef struct StaRayProbeStageSlotFloats {
    u8 padding_head[0x10];
    f32 values[9];
} StaRayProbeStageSlotFloats;

typedef struct StaRayProbeBoneEntry {
    StaMat44 world_mat;
    StaMat44 local_mat;
    StaMat44 base_mat;
    u8 padding_c0[0x70];
    u8 slot_ref_a;
    u8 slot_ref_b;
    u8 padding_132[0x6];
    u8 bone_flags;
    u8 padding_139[0x7];
} StaRayProbeBoneEntry;

typedef struct StaRayProbeBoneTable {
    u8 padding_head[0x6];
    u16 sub_count;
    u8 padding_08[0x1C];
    u8 mode_flags;
    u8 padding_25[0xB];
    StaVec4f base_offset;
    u8 frame_data[1];
} StaRayProbeBoneTable;

typedef struct StaRayProbeProfile {
    u8 padding_head[0x190];
    StaEquipStateBlock *primary_state;
    u32 padding_mid;
    StaExtraBlock *extra_block;
    u8 *aux_bytes;
    u8 padding_1a0[0x8];
    StaRayProbeBoneTable *bone_table;
} StaRayProbeProfile;

typedef struct StaRayProbeUnit {
    u8 padding_head[0x81];
    u8 slots_enabled;
    u8 slot_map[0x426];
    u32 slot_aux_word_a;
    u16 slot_aux_half;
    u16 slot_aux_pad;
    u32 slot_aux_word_b;
    u32 slot_values[25];
    StaEquipProfile *profile;
    StaEquipSlot *equip_slots;
    u8 padding_520[0x30];
    f32 stage_blend_floats[9];
    u8 padding_574[0x2D];
    u8 active_slot_id;
    u8 padding_5a2[0xE];
    u8 control_flags_a;
    u8 status_byte;
    u8 control_flags_b;
    u8 control_flags_c;
    u8 control_flags_d;
    u8 control_flags_e;
    u8 control_flags_f;
    u8 control_flags_pad;
    f32 motion_scalars[10];
    u8 padding_5e0[0x28];
    s8 state_param_a;
    s8 state_param_b;
    s8 state_param_c;
    u8 state_param_d;
    u8 padding_60c[0x4];
    u8 move_mode;
    u8 state_flag_611;
    u8 turn_mode;
    u8 update_period_tenths;
    f32 ray_timer;
    u8 padding_618[0x8];
    StaVec4f vec_620;
    StaVec4f vec_630;
    StaVec4f vec_640;
    StaVec4f vec_650;
    StaVec4f vec_660;
    StaVec4f vec_670;
    StaVec4f vec_680;
    StaVec4f vec_690;
    StaVec4f vec_6a0;
    u16 base_stat_word_a;
    u16 base_stat_word_b;
    u16 equip_half_slots[6];
    u8 active_portal_id;
    u8 action_state_flags;
    u8 padding_6c2[0xE];
    s16 cur_action_id;
    s16 next_action_id;
    s8 next_blend_in;
    s8 next_blend_out;
    u8 next_flags;
    u8 padding_6d7;
    u8 padding_6d8[0x8];
    StaVec4f tail_vec_6e0;
    StaVec4f tail_vec_6f0;
    StaVec4f tail_vec_700;
    u16 equip_word_a;
    u16 equip_word_b;
} StaRayProbeUnit;

_Static_assert(sizeof(StaRayProbeSegment) == 0x20, "StaRayProbeSegment size mismatch");
_Static_assert(offsetof(StaRayProbeSegment, start_pos) == 0x10, "StaRayProbeSegment start_pos mismatch");
_Static_assert(sizeof(StaRayProbeHitResult) == 0x40, "StaRayProbeHitResult size mismatch");
_Static_assert(offsetof(StaRayProbeHitResult, hit_flag) == 0x24, "StaRayProbeHitResult hit_flag mismatch");
_Static_assert(offsetof(StaRayProbeHitDesc, hit_flags) == 0x30, "StaRayProbeHitDesc hit_flags mismatch");
_Static_assert(offsetof(StaRayProbeHitDesc, hit_flags_b) == 0x31, "StaRayProbeHitDesc hit_flags_b mismatch");
_Static_assert(offsetof(StaRayProbeSlotEntry, state_index) == 0x2A, "StaRayProbeSlotEntry state_index mismatch");
_Static_assert(offsetof(StaRayProbeSlotEntry, flags) == 0x2C, "StaRayProbeSlotEntry flags mismatch");
_Static_assert(offsetof(StaRayProbeSlotEntry, stats) == 0x30, "StaRayProbeSlotEntry stats mismatch");
_Static_assert(offsetof(StaRayProbeSlotDescA, slot_id_s8) == 0x25, "StaRayProbeSlotDescA slot_id_s8 mismatch");
_Static_assert(offsetof(StaRayProbeSlotDescA, flags_28) == 0x28, "StaRayProbeSlotDescA flags_28 mismatch");
_Static_assert(offsetof(StaRayProbeSlotDescB, slot_id_s8) == 0x22, "StaRayProbeSlotDescB slot_id_s8 mismatch");
_Static_assert(offsetof(StaRayProbeSlotDescB, flags_24) == 0x24, "StaRayProbeSlotDescB flags_24 mismatch");
_Static_assert(offsetof(StaRayProbeStageSlotFloats, values) == 0x10, "StaRayProbeStageSlotFloats values mismatch");
_Static_assert(sizeof(StaRayProbeBoneEntry) == 0x140, "StaRayProbeBoneEntry size mismatch");
_Static_assert(offsetof(StaRayProbeBoneEntry, local_mat) == 0x40, "StaRayProbeBoneEntry local_mat mismatch");
_Static_assert(offsetof(StaRayProbeBoneEntry, base_mat) == 0x80, "StaRayProbeBoneEntry base_mat mismatch");
_Static_assert(offsetof(StaRayProbeBoneEntry, slot_ref_a) == 0x130, "StaRayProbeBoneEntry slot_ref_a mismatch");
_Static_assert(offsetof(StaRayProbeBoneEntry, slot_ref_b) == 0x131, "StaRayProbeBoneEntry slot_ref_b mismatch");
_Static_assert(offsetof(StaRayProbeBoneEntry, bone_flags) == 0x138, "StaRayProbeBoneEntry bone_flags mismatch");
_Static_assert(offsetof(StaRayProbeBoneTable, sub_count) == 0x6, "StaRayProbeBoneTable sub_count mismatch");
_Static_assert(offsetof(StaRayProbeBoneTable, mode_flags) == 0x24, "StaRayProbeBoneTable mode_flags mismatch");
_Static_assert(offsetof(StaRayProbeBoneTable, base_offset) == 0x30, "StaRayProbeBoneTable base_offset mismatch");
_Static_assert(offsetof(StaRayProbeBoneTable, frame_data) == 0x40, "StaRayProbeBoneTable frame_data mismatch");
_Static_assert(offsetof(StaRayProbeUnit, slots_enabled) == 0x81, "StaRayProbeUnit slots_enabled mismatch");
_Static_assert(offsetof(StaRayProbeUnit, slot_aux_word_a) == 0x4A8, "StaRayProbeUnit slot_aux_word_a mismatch");
_Static_assert(offsetof(StaRayProbeUnit, slot_values) == 0x4B4, "StaRayProbeUnit slot_values mismatch");
_Static_assert(offsetof(StaRayProbeUnit, profile) == 0x518, "StaRayProbeUnit profile mismatch");

typedef struct StaFogVolumeSlot {
    StaVec4f pos;
    f32 density;
    f32 falloff;
    f32 near_plane;
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
    u16 fog_near;
    u8 fog_far;
    u8 active;
    u8 padding_24[0xC];
} StaFogVolumeSlot;

typedef struct StaFogState {
    f32 accum_values[6];
    u8 padding_18[0x8];
    StaFogVolumeSlot preset_slot;
    StaFogVolumeSlot blended_slot;
    StaFogVolumeSlot default_slot;
    StaFogVolumeSlot banks[2][32];
    u8 padding_cb0[0x4];
    u16 bank_counts[2];
    u8 padding_cb8[0x8];
} StaFogState;

typedef struct StaIopIrxPackHeader {
    u32 magic;
    u32 reserved_04;
    u32 reserved_08;
    u16 module_count;
    u16 reserved_0e;
} StaIopIrxPackHeader;

typedef struct StaIopIrxModuleEntry {
    u32 entry_stride;
    u32 module_size;
    u32 reserved_08;
    u32 name_len;
} StaIopIrxModuleEntry;

typedef struct StaLightRig {
    StaVec4f base_params;
    StaVec4f dir_vecs[4];
    StaVec4f colors[4];
    StaVec4f ambient_color;
} StaLightRig;

typedef struct StaSpatialVoicePair {
    StaVec4f pos;
    StaVec4f vel;
} StaSpatialVoicePair;

typedef struct StaSpatialVoiceSlot {
    StaSpatialVoicePair buffers[2];
    StaVec4f anchor_pos;
    u8 flags;
    u8 padding_51[0x3];
    f32 radius;
    f32 pitch;
    u32 padding_5c;
} StaSpatialVoiceSlot;

typedef struct StaSpatialVoiceBucket {
    u16 count;
    u16 indices[64];
} StaSpatialVoiceBucket;

typedef struct StaSpatialVoiceManager {
    s32 active_count;
    s32 free_count;
    s32 free_stack[256];
    StaSpatialVoiceBucket buckets[8];
    u8 padding_tail[0x8];
} StaSpatialVoiceManager;

typedef struct StaSpatialVifTag {
    u32 dma_tag;
    u32 addr;
    u32 pad_08;
    u32 vif_unpack;
} StaSpatialVifTag;

_Static_assert(sizeof(StaFogVolumeSlot) == 0x30, "StaFogVolumeSlot size mismatch");
_Static_assert(offsetof(StaFogVolumeSlot, density) == 0x10, "StaFogVolumeSlot density mismatch");
_Static_assert(offsetof(StaFogVolumeSlot, red) == 0x1C, "StaFogVolumeSlot red mismatch");
_Static_assert(offsetof(StaFogVolumeSlot, fog_near) == 0x20, "StaFogVolumeSlot fog_near mismatch");
_Static_assert(offsetof(StaFogVolumeSlot, active) == 0x23, "StaFogVolumeSlot active mismatch");
_Static_assert(sizeof(StaFogState) == 0xCC0, "StaFogState size mismatch");
_Static_assert(offsetof(StaFogState, preset_slot) == 0x20, "StaFogState preset_slot mismatch");
_Static_assert(offsetof(StaFogState, blended_slot) == 0x50, "StaFogState blended_slot mismatch");
_Static_assert(offsetof(StaFogState, default_slot) == 0x80, "StaFogState default_slot mismatch");
_Static_assert(offsetof(StaFogState, banks) == 0xB0, "StaFogState banks mismatch");
_Static_assert(offsetof(StaFogState, bank_counts) == 0xCB4, "StaFogState bank_counts mismatch");
_Static_assert(sizeof(StaIopIrxPackHeader) == 0x10, "StaIopIrxPackHeader size mismatch");
_Static_assert(sizeof(StaIopIrxModuleEntry) == 0x10, "StaIopIrxModuleEntry size mismatch");
_Static_assert(sizeof(StaLightRig) == 0xA0, "StaLightRig size mismatch");
_Static_assert(offsetof(StaLightRig, dir_vecs) == 0x10, "StaLightRig dir_vecs mismatch");
_Static_assert(offsetof(StaLightRig, colors) == 0x50, "StaLightRig colors mismatch");
_Static_assert(offsetof(StaLightRig, ambient_color) == 0x90, "StaLightRig ambient_color mismatch");
_Static_assert(sizeof(StaSpatialVoicePair) == 0x20, "StaSpatialVoicePair size mismatch");
_Static_assert(sizeof(StaSpatialVoiceSlot) == 0x60, "StaSpatialVoiceSlot size mismatch");
_Static_assert(offsetof(StaSpatialVoiceSlot, anchor_pos) == 0x40, "StaSpatialVoiceSlot anchor_pos mismatch");
_Static_assert(offsetof(StaSpatialVoiceSlot, flags) == 0x50, "StaSpatialVoiceSlot flags mismatch");
_Static_assert(offsetof(StaSpatialVoiceSlot, radius) == 0x54, "StaSpatialVoiceSlot radius mismatch");
_Static_assert(offsetof(StaSpatialVoiceSlot, pitch) == 0x58, "StaSpatialVoiceSlot pitch mismatch");
_Static_assert(sizeof(StaSpatialVoiceBucket) == 0x82, "StaSpatialVoiceBucket size mismatch");
_Static_assert(sizeof(StaSpatialVoiceManager) == 0x820, "StaSpatialVoiceManager size mismatch");
_Static_assert(offsetof(StaSpatialVoiceManager, free_stack) == 0x8, "StaSpatialVoiceManager free_stack mismatch");
_Static_assert(offsetof(StaSpatialVoiceManager, buckets) == 0x408, "StaSpatialVoiceManager buckets mismatch");
_Static_assert(sizeof(StaSpatialVifTag) == 0x10, "StaSpatialVifTag size mismatch");

typedef struct StaCharLoaderGridHolder {
    StaFlagGrid *grid;
} StaCharLoaderGridHolder;

typedef struct StaCharLoaderExtraBlock {
    StaVec4f pos;
    StaVec4f aux_vec;
    StaVec4f rot;
} StaCharLoaderExtraBlock;

typedef struct StaCharLoaderUnit {
    u8 padding_head[0x4A4];
    StaCharLoaderGridHolder *grid_holder;
    u8 padding_mid[0x70];
    StaEquipProfile *profile;
    u8 padding_post_profile[0x144];
    StaVec4f anchor_pos;
    StaVec4f aux_pos;
    StaVec4f secondary_vec_a;
    StaVec4f secondary_vec_b;
} StaCharLoaderUnit;

_Static_assert(sizeof(StaCharLoaderExtraBlock) == 0x30, "StaCharLoaderExtraBlock size mismatch");
_Static_assert(offsetof(StaCharLoaderExtraBlock, rot) == 0x20, "StaCharLoaderExtraBlock rot mismatch");

typedef struct StaTdicChunkHeader {
    u32 tag;
    u32 size;
    u32 offset_info;
    u16 flags;
    u16 child_count;
    u8 padding_10[0xC];
    u32 payload_size;
    u8 data[16];
} StaTdicChunkHeader;

typedef struct StaLzHeader {
    u8 magic[3];
    s8 mode_char;
    u32 uncomp_size;
    u32 comp_size;
    u32 end_offset;
} StaLzHeader;

typedef struct StaLzBlockHeader {
    u16 block_uncomp_size;
    u16 block_comp_size;
    u16 raw_offset;
    u16 flags;
    u8 data[8];
} StaLzBlockHeader;

typedef struct StaLzStreamState {
    const StaLzHeader *header;
    u8 *dst_cursor;
    const u8 *src_cursor;
    u32 uncomp_size;
    u32 decoded_bytes;
} StaLzStreamState;

typedef struct StaSceneTrackSlot {
    s16 entry_id;
    u16 reserved_02;
    s32 byte_offset;
} StaSceneTrackSlot;

typedef struct StaSceneTrackBank {
    u8 padding_00[0x6];
    s16 entry_count;
    u8 padding_08[0x8];
    StaSceneTrackSlot slots[1];
} StaSceneTrackBank;

typedef struct StaEventTrackMeta {
    u8 padding_00[0xE];
    u16 dist_threshold;
} StaEventTrackMeta;

typedef struct StaStageTrackSlot {
    u8 padding_00[0x1A];
    u16 sub_id;
    u8 padding_1c[0x14];
} StaStageTrackSlot;

typedef struct StaEventCondParams {
    u32 kind;
    s32 param_a;
    s32 param_b;
    s32 param_c;
    u8 padding_10[0xC];
    f32 max_distance;
    u8 padding_20[0xC];
    u32 require_active;
} StaEventCondParams;

typedef struct StaEventScriptCommand {
    u32 opcode;
    StaEnemyActionArg args[5];
} StaEventScriptCommand;

_Static_assert(offsetof(StaTdicChunkHeader, payload_size) == 0x1C, "StaTdicChunkHeader payload_size mismatch");
_Static_assert(offsetof(StaTdicChunkHeader, data) == 0x20, "StaTdicChunkHeader data mismatch");
_Static_assert(sizeof(StaLzHeader) == 0x10, "StaLzHeader size mismatch");
_Static_assert(offsetof(StaLzHeader, mode_char) == 0x3, "StaLzHeader mode_char mismatch");
_Static_assert(offsetof(StaLzHeader, uncomp_size) == 0x4, "StaLzHeader uncomp_size mismatch");
_Static_assert(offsetof(StaLzHeader, comp_size) == 0x8, "StaLzHeader comp_size mismatch");
_Static_assert(offsetof(StaLzHeader, end_offset) == 0xC, "StaLzHeader end_offset mismatch");
_Static_assert(offsetof(StaLzBlockHeader, raw_offset) == 0x4, "StaLzBlockHeader raw_offset mismatch");
_Static_assert(offsetof(StaLzBlockHeader, data) == 0x8, "StaLzBlockHeader data mismatch");
_Static_assert(sizeof(StaSceneTrackSlot) == 0x8, "StaSceneTrackSlot size mismatch");
_Static_assert(offsetof(StaSceneTrackBank, entry_count) == 0x6, "StaSceneTrackBank entry_count mismatch");
_Static_assert(offsetof(StaSceneTrackBank, slots) == 0x10, "StaSceneTrackBank slots mismatch");
_Static_assert(offsetof(StaEventTrackMeta, dist_threshold) == 0xE, "StaEventTrackMeta dist_threshold mismatch");
_Static_assert(sizeof(StaStageTrackSlot) == 0x30, "StaStageTrackSlot size mismatch");
_Static_assert(offsetof(StaStageTrackSlot, sub_id) == 0x1A, "StaStageTrackSlot sub_id mismatch");
_Static_assert(sizeof(StaEventCondParams) == 0x30, "StaEventCondParams size mismatch");
_Static_assert(offsetof(StaEventCondParams, max_distance) == 0x1C, "StaEventCondParams max_distance mismatch");
_Static_assert(offsetof(StaEventCondParams, require_active) == 0x2C, "StaEventCondParams require_active mismatch");
_Static_assert(sizeof(StaEventScriptCommand) == 0x2C, "StaEventScriptCommand size mismatch");
_Static_assert(offsetof(StaEventScriptCommand, args) == 0x4, "StaEventScriptCommand args mismatch");

typedef struct StaAreaMatrixBox {
    f32 rows[4][4];
} StaAreaMatrixBox;

typedef struct StaAreaEnvEntry {
    u8 payload[0x40];
} StaAreaEnvEntry;

typedef struct StaAreaEnvTable {
    u8 header[0x10];
    StaAreaEnvEntry entries[256];
} StaAreaEnvTable;

typedef struct StaAreaOverlaySlot {
    StaVec4f pos;
    StaVec4f rot;
    StaVec4f scale;
    u16 active_flag;
    u8 bone_index;
    u8 padding_33[0xD];
} StaAreaOverlaySlot;

typedef struct StaAreaOverlayData {
    u8 padding_00[0xC];
    u8 status_flags;
    u8 padding_0d[0x2A3];
    StaAreaOverlaySlot slots[8];
} StaAreaOverlayData;

typedef struct StaAreaOverlayNodes {
    u8 padding_00[0x124];
    void *nodes[8];
} StaAreaOverlayNodes;

typedef struct StaAreaPlayerSheet {
    u8 padding_00[0xB0];
    StaAnimBankHandle *anim_bank_handle;
    u8 padding_b4[0xE4];
    StaAreaOverlayNodes *overlay_nodes;
    StaAreaOverlayData *overlay_data;
} StaAreaPlayerSheet;

typedef struct StaAreaUnitProfile {
    u8 padding_00[0xB0];
    StaAnimBankHandle *anim_bank_handle;
} StaAreaUnitProfile;

typedef struct StaAreaEquipSlotMotion {
    u8 padding_00[0xA0];
    f32 pos_a[4];
    f32 pos_b[4];
    StaVec3f axis_lengths;
    u32 padding_cc;
    f32 velocity_vec[4];
    f32 basis_x[4];
    f32 basis_y[4];
    f32 basis_z[4];
    f32 origin_a[4];
    f32 angular_vel[4];
    f32 orientation_quat[4];
    u8 padding_tail[0x30];
} StaAreaEquipSlotMotion;

typedef struct StaAreaUnitView {
    u8 padding_00[0x80];
    u8 active_slot_count;
    u8 padding_81[0x433];
    u32 slot_values[25];
    StaAreaUnitProfile *profile;
    StaAreaEquipSlotMotion *equip_slots;
    u8 active_slot_list[128];
} StaAreaUnitView;

typedef struct StaAreaSavePlayerState {
    u8 padding_00[0xE];
    u8 skip_spawn_apply;
    u8 padding_0f;
    s16 spawn_x;
    s16 spawn_y;
    s16 spawn_z;
    s16 spawn_pitch;
    s16 spawn_yaw;
    u8 padding_1a[0x7E];
    u8 clock_data[8];
    u8 padding_a0[0x1000];
} StaAreaSavePlayerState;

typedef struct StaAreaChunkHeader {
    u32 tag;
    u32 total_size;
    u32 version_flags;
    u16 entry_type;
    u16 entry_flags;
    u32 data_size;
    u32 payload_size;
    u32 reserved_18;
    u32 name_size;
} StaAreaChunkHeader;

typedef struct StaAreaSaveRecord {
    u8 bytes[8];
} StaAreaSaveRecord;

typedef struct StaAreaRecordDef {
    u8 padding_00[0xA];
    u16 mode;
    u8 padding_0c[0x14];
    u16 item_kind;
    u8 padding_22[0x1A];
    u8 initial_byte0;
    u8 padding_3d[0x2];
    u8 bonus_byte3;
    u8 padding_40[0x50];
} StaAreaRecordDef;

typedef struct StaAreaSaveWorkBuffer {
    StaAreaChunkHeader header_pcs;
    StaAreaSavePlayerState player_state;
    StaAreaChunkHeader header_map;
    StaAreaFlagRecord area_flags[42];
    u8 map_extra_flags[0x40];
    StaAreaChunkHeader header_ene;
    u8 enemy_flags[0x80];
    StaAreaChunkHeader header_itm;
    u32 item_flags[0x20];
    StaAreaChunkHeader header_sch;
    StaAreaSaveRecord script_records[1024];
    StaAreaChunkHeader header_end;
} StaAreaSaveWorkBuffer;

typedef struct StaAreaSoundConfig {
    u8 bytes[0x10];
} StaAreaSoundConfig;

typedef struct StaAreaSysSectionBuffer {
    StaAreaChunkHeader header_opt;
    StaAreaSoundConfig options;
    StaAreaChunkHeader header_sys;
    u8 system_data[0x80];
    StaAreaChunkHeader header_end;
    u8 padding_f0[0x10];
} StaAreaSysSectionBuffer;

typedef struct StaAreaPlayerSaveState {
    u8 padding_00[0x8];
    u16 saved_year;
    u8 saved_month;
    u8 saved_day;
    u8 padding_0c[0x8C];
    u8 clock_buf[8];
    u8 padding_a0[0x1000];
} StaAreaPlayerSaveState;

_Static_assert(sizeof(StaAreaEnvEntry) == 0x40, "StaAreaEnvEntry size mismatch");
_Static_assert(offsetof(StaAreaEnvTable, entries) == 0x10, "StaAreaEnvTable entries mismatch");
_Static_assert(sizeof(StaAreaOverlaySlot) == 0x40, "StaAreaOverlaySlot size mismatch");
_Static_assert(offsetof(StaAreaOverlaySlot, active_flag) == 0x30, "StaAreaOverlaySlot active_flag mismatch");
_Static_assert(offsetof(StaAreaOverlaySlot, bone_index) == 0x32, "StaAreaOverlaySlot bone_index mismatch");
_Static_assert(offsetof(StaAreaOverlayData, status_flags) == 0xC, "StaAreaOverlayData status_flags mismatch");
_Static_assert(offsetof(StaAreaOverlayData, slots) == 0x2B0, "StaAreaOverlayData slots mismatch");
_Static_assert(sizeof(StaAreaEquipSlotMotion) == 0x170, "StaAreaEquipSlotMotion size mismatch");
_Static_assert(offsetof(StaAreaEquipSlotMotion, pos_a) == 0xA0, "StaAreaEquipSlotMotion pos_a mismatch");
_Static_assert(offsetof(StaAreaEquipSlotMotion, velocity_vec) == 0xD0, "StaAreaEquipSlotMotion velocity_vec mismatch");
_Static_assert(offsetof(StaAreaEquipSlotMotion, orientation_quat) == 0x130, "StaAreaEquipSlotMotion orientation_quat mismatch");
_Static_assert(sizeof(StaAreaSavePlayerState) == 0x10A0, "StaAreaSavePlayerState size mismatch");
_Static_assert(offsetof(StaAreaSavePlayerState, skip_spawn_apply) == 0xE, "StaAreaSavePlayerState skip_spawn_apply mismatch");
_Static_assert(offsetof(StaAreaSavePlayerState, spawn_x) == 0x10, "StaAreaSavePlayerState spawn_x mismatch");
_Static_assert(offsetof(StaAreaSavePlayerState, clock_data) == 0x98, "StaAreaSavePlayerState clock_data mismatch");
_Static_assert(sizeof(StaAreaChunkHeader) == 0x20, "StaAreaChunkHeader size mismatch");
_Static_assert(sizeof(StaAreaSaveRecord) == 0x8, "StaAreaSaveRecord size mismatch");
_Static_assert(sizeof(StaAreaRecordDef) == 0x90, "StaAreaRecordDef size mismatch");
_Static_assert(offsetof(StaAreaRecordDef, mode) == 0xA, "StaAreaRecordDef mode mismatch");
_Static_assert(offsetof(StaAreaRecordDef, item_kind) == 0x20, "StaAreaRecordDef item_kind mismatch");
_Static_assert(offsetof(StaAreaRecordDef, initial_byte0) == 0x3C, "StaAreaRecordDef initial_byte0 mismatch");
_Static_assert(offsetof(StaAreaRecordDef, bonus_byte3) == 0x3F, "StaAreaRecordDef bonus_byte3 mismatch");
_Static_assert(sizeof(StaAreaSaveWorkBuffer) == 0x7C20, "StaAreaSaveWorkBuffer size mismatch");
_Static_assert(offsetof(StaAreaSaveWorkBuffer, area_flags) == 0x10E0, "StaAreaSaveWorkBuffer area_flags mismatch");
_Static_assert(offsetof(StaAreaSaveWorkBuffer, enemy_flags) == 0x5AC0, "StaAreaSaveWorkBuffer enemy_flags mismatch");
_Static_assert(offsetof(StaAreaSaveWorkBuffer, item_flags) == 0x5B60, "StaAreaSaveWorkBuffer item_flags mismatch");
_Static_assert(offsetof(StaAreaSaveWorkBuffer, script_records) == 0x5C00, "StaAreaSaveWorkBuffer script_records mismatch");
_Static_assert(sizeof(StaAreaSoundConfig) == 0x10, "StaAreaSoundConfig size mismatch");
_Static_assert(sizeof(StaAreaSysSectionBuffer) == 0x100, "StaAreaSysSectionBuffer size mismatch");
_Static_assert(offsetof(StaAreaSysSectionBuffer, options) == 0x20, "StaAreaSysSectionBuffer options mismatch");
_Static_assert(offsetof(StaAreaSysSectionBuffer, system_data) == 0x50, "StaAreaSysSectionBuffer system_data mismatch");
_Static_assert(sizeof(StaAreaPlayerSaveState) == 0x10A0, "StaAreaPlayerSaveState size mismatch");

typedef struct StaLightTexSlot {
    u8 padding_head[0x10];
    u32 tex_base;
} StaLightTexSlot;

typedef struct StaLightTexPacket {
    u32 state_flag;
    u32 tag_param;
    f32 spec_bias;
    f32 diffuse_scale;
    f32 spec_power;
    f32 spec_intensity;
    u8 padding_18[0x8];
    u32 vif_dma_tag;
    u8 padding_24[0x8];
    u32 vif_direct_tag;
    u32 gif_nloop_lo;
    u32 gif_nloop_hi;
    u64 gif_prim_regs;
    u64 frame_value;
    u64 frame_reg;
    u64 bitblt_value;
    u64 bitblt_reg;
    u64 trxpos_value;
    u64 trxpos_reg;
    u64 trxreg_value;
    u64 trxreg_reg;
    u64 trxdir_value;
    u64 trxdir_reg;
    u32 image_qwc;
    u32 image_tag;
    u64 image_pad;
    u32 texels[256];
    u32 flush_gif_lo;
    u32 flush_gif_hi;
    u64 flush_gif_regs;
    u64 flush_frame_val;
    u64 flush_frame_reg;
    u64 flush_pad_val;
    u64 flush_pad_reg;
    u64 flush_texflush_val;
    u64 flush_texflush_reg;
} StaLightTexPacket;

typedef struct StaLightTexBank {
    u32 draw_counts[2];
    u32 reserved[2];
    StaLightTexPacket packets[2][64];
} StaLightTexBank;

typedef struct StaTriggerCallFrame {
    u32 return_offset;
    u32 program_ptr_word;
    u16 saved_stack_base;
    u16 saved_stack_peak;
} StaTriggerCallFrame;

typedef struct StaTriggerThread {
    u32 active;
    u32 code_offset;
    u32 code_ptr_word;
    u16 stack_base;
    u16 stack_peak;
    u32 wait_frames;
    u32 call_depth;
    StaTriggerCallFrame call_stack[16];
    StaFlagCell regs[16];
    u8 stack_mem[0x100];
} StaTriggerThread;

typedef struct StaTriggerScriptGrid {
    u32 header_state;
    u32 thread_count;
    u32 program_base_addr;
    u32 aux_table_addr;
    u32 reserved_10;
    u8 global_data[0x200];
    u8 aux_data[0x80];
    StaTriggerThread threads[16];
} StaTriggerScriptGrid;

_Static_assert(offsetof(StaLightTexSlot, tex_base) == 0x10, "StaLightTexSlot tex_base mismatch");
_Static_assert(sizeof(StaLightTexPacket) == 0x4E0, "StaLightTexPacket size mismatch");
_Static_assert(offsetof(StaLightTexPacket, vif_dma_tag) == 0x20, "StaLightTexPacket vif_dma_tag mismatch");
_Static_assert(offsetof(StaLightTexPacket, vif_direct_tag) == 0x2C, "StaLightTexPacket vif_direct_tag mismatch");
_Static_assert(offsetof(StaLightTexPacket, texels) == 0xA0, "StaLightTexPacket texels mismatch");
_Static_assert(offsetof(StaLightTexPacket, flush_gif_lo) == 0x4A0, "StaLightTexPacket flush_gif_lo mismatch");
_Static_assert(offsetof(StaLightTexPacket, flush_texflush_reg) == 0x4D8, "StaLightTexPacket flush_texflush_reg mismatch");
_Static_assert(sizeof(StaLightTexBank) == 0x27010, "StaLightTexBank size mismatch");
_Static_assert(offsetof(StaLightTexBank, packets) == 0x10, "StaLightTexBank packets mismatch");
_Static_assert(sizeof(StaTriggerCallFrame) == 0xC, "StaTriggerCallFrame size mismatch");
_Static_assert(sizeof(StaTriggerThread) == 0x258, "StaTriggerThread size mismatch");
_Static_assert(offsetof(StaTriggerThread, stack_base) == 0xC, "StaTriggerThread stack_base mismatch");
_Static_assert(offsetof(StaTriggerThread, stack_peak) == 0xE, "StaTriggerThread stack_peak mismatch");
_Static_assert(offsetof(StaTriggerThread, call_depth) == 0x14, "StaTriggerThread call_depth mismatch");
_Static_assert(offsetof(StaTriggerThread, regs) == 0xD8, "StaTriggerThread regs mismatch");
_Static_assert(offsetof(StaTriggerThread, stack_mem) == 0x158, "StaTriggerThread stack_mem mismatch");
_Static_assert(offsetof(StaTriggerScriptGrid, global_data) == 0x14, "StaTriggerScriptGrid global_data mismatch");
_Static_assert(offsetof(StaTriggerScriptGrid, threads) == 0x294, "StaTriggerScriptGrid threads mismatch");

#ifndef STA_MODEL_SKELETON_POSE_TYPES_DEFINED
#define STA_MODEL_SKELETON_POSE_TYPES_DEFINED

typedef struct StaVifCommandPair {
    u64 first_lo;
    u64 first_hi;
    u64 second_lo;
    u64 second_hi;
} StaVifCommandPair;

typedef struct StaDmaWordQuad {
    u32 word0;
    u32 word1;
    u32 word2;
    u32 word3;
} StaDmaWordQuad;

typedef struct StaDmaRefTag {
    u32 dma_ctrl;
    const void *addr;
    u64 pad_08;
} StaDmaRefTag;

typedef struct StaDrawLastKey {
    const void *cmd;
    s32 depth;
} StaDrawLastKey;

typedef struct StaIdxListHead {
    s16 head;
    s16 count;
} StaIdxListHead;

typedef struct StaTexBankReg {
    void *bank;
    s32 tag_offset;
} StaTexBankReg;

typedef struct StaVramBlockNode {
    s16 phys_prev;
    s16 phys_next;
    s16 list_prev;
    s16 list_next;
    u16 block_addr;
    u16 block_size;
    void *owner;
} StaVramBlockNode;

typedef struct StaTexDirHeader {
    u8 pad_00[0x1C];
    u32 name_len;
} StaTexDirHeader;

typedef union StaTexEntryRef {
    void *file_entry;
    u32 dyn_block_addr;
} StaTexEntryRef;

typedef struct StaTexEntry {
    u64 tex0;
    u64 tex1;
    StaTexEntryRef ref;
    u32 dyn_qwords;
    u32 pad_18;
    s16 list_prev;
    s16 list_next;
    u16 sub_index;
    s16 vram_block;
    u32 bank_offset;
    u8 entry_flags;
    u8 pad_29;
    u16 pixel_qwords;
    u16 clut_qwords;
    u16 total_qwords;
} StaTexEntry;

typedef struct StaTexBankRecord {
    u64 name_hash;
    u32 pixel_offset;
    u32 mip_offsets[6];
    u32 clut_offset;
    u64 bitblt_base;
    u64 bitblt_clut;
    StaTexEntry *cached_entry;
    s32 refcount;
    u64 tex0;
    u64 tex1;
} StaTexBankRecord;

typedef struct StaTexSubChunkHeader {
    u32 chunk_tag;
    u32 pad_04;
    u32 record_count;
    u32 pad_0c;
    StaTexBankRecord records[1];
} StaTexSubChunkHeader;

typedef struct StaTexBankHandle {
    u8 *chunk_base;
    u8 *pixel_base;
} StaTexBankHandle;

typedef struct StaEffectLayerSrc {
    u64 tex_hash;
    s16 vel_u;
    s16 vel_v;
    s16 wave_amp_u;
    s16 wave_amp_v;
    s16 rot_speed;
    s16 pad_12;
    u32 prim_rgba;
    f32 scale_u;
    f32 scale_v;
    f32 offset_u;
    f32 offset_v;
    u8 alpha_bits;
    u8 alpha_fix;
    u8 blend_flags;
    u8 pad_2b;
    u32 pad_2c;
} StaEffectLayerSrc;

typedef struct StaEffectLayerRun {
    f32 pos_u;
    f32 pos_v;
    f32 weight_a;
    f32 weight_b;
    f32 phase_a;
    f32 phase_b;
    f32 span_u;
    f32 span_v;
    StaTexEntry *tex_entry;
    u16 tex_w;
    u16 tex_h;
    u16 wrap_flag;
    u16 pad_2a;
} StaEffectLayerRun;

typedef struct StaEffectGroup {
    s32 target_id;
    u32 layer_count;
    s32 ref_count;
    u32 block_qwords;
    u16 tex_width;
    u16 tex_height;
    u32 pad_14;
    u64 tex0;
    u64 tex1;
    StaTexEntry *dyn_tex;
    void *tex_bank;
    StaEffectLayerSrc layers[8];
    StaEffectLayerRun runtime_layers[8];
} StaEffectGroup;

typedef struct StaEffectManager {
    s32 group_count;
    s32 pad_04;
    StaEffectGroup groups[4];
} StaEffectManager;

typedef struct StaEffectQuadPacket {
    s32 tex_u0;
    s32 tex_v0;
    s32 tex_z0;
    s32 pad_0c;
    s32 tex_u1;
    s32 tex_v1;
    s32 tex_z1;
    s32 pad_1c;
    s32 pos_x0;
    s32 pos_y0;
    u64 pad_28;
    s32 pos_x1;
    s32 pos_y1;
    u64 pad_38;
    u32 pad_40;
    u32 prim_rgba;
    u32 pad_48;
    u8 flags;
    u8 pad_4d[3];
} StaEffectQuadPacket;

typedef struct StaDrawQueueNode {
    void *item;
    struct StaDrawQueueNode *next;
    void *dma_tag;
    u32 pad_0c;
} StaDrawQueueNode;

typedef struct StaDrawBucketHead {
    StaDrawQueueNode *head;
    StaDrawQueueNode *tail;
} StaDrawBucketHead;

typedef struct StaModelBoneDesc {
    u32 info_off;
    u32 pad_04;
    u32 mat_a_off;
    u32 mat_b_off;
} StaModelBoneDesc;

typedef struct StaModelDataHeader {
    u8 padding_head[0x10];
    u8 **geom_ptr_table;
    u16 bone_count;
    u8 padding_16[0xC];
    s16 ref_count;
    u8 padding_24[0x18];
    u8 model_flags;
    u8 padding_3d[3];
    StaModelBoneDesc bones[1];
} StaModelDataHeader;

typedef struct StaPoseBoneSlot {
    StaMat44 local_mat;
    u8 padding_40[0x40];
    StaMat44 world_mat;
    u8 padding_c0[0x70];
    u8 bone_idx;
    u8 depth_delta;
    u8 active_idx;
    u8 padding_133;
    f32 blend_weight;
    u8 padding_138[8];
} StaPoseBoneSlot;

typedef struct StaPoseBufferHeader {
    u32 mode_bits;
    u32 zero_04;
    u8 padding_08[0xB8];
    StaMat44 mat_c0;
    u8 padding_100[0x40];
    StaMat44 mat_140;
    u8 padding_180[0x70];
    u8 root_bone_idx;
    u8 padding_1f1;
    u8 root_active_idx;
    u8 padding_1f3;
    f32 scale_1f4;
    u8 padding_1f8[8];
} StaPoseBufferHeader;

typedef struct StaModelInstHeader {
    void *model_handle;
    u16 slot_index;
    u16 bone_count;
    f32 cur_time;
    f32 prev_time;
    f32 anim_rate;
    f32 scale_14;
    f32 blend_out;
    f32 blend_cur;
    u32 anim_id_pack;
    u8 flags_24;
    u8 padding_25[0x1B];
} StaModelInstHeader;

typedef struct StaModelArena {
    void *batch_summary;
    u8 pool_a[0x30];
    u8 pool_b[0x30];
} StaModelArena;

_Static_assert(sizeof(StaTexDirHeader) == 0x20, "StaTexDirHeader size mismatch");
_Static_assert(sizeof(StaVifCommandPair) == 0x20, "StaVifCommandPair size mismatch");
_Static_assert(sizeof(StaDmaWordQuad) == 0x10, "StaDmaWordQuad size mismatch");
_Static_assert(sizeof(StaIdxListHead) == 0x4, "StaIdxListHead size mismatch");
_Static_assert(sizeof(StaEffectLayerSrc) == 0x30, "StaEffectLayerSrc size mismatch");
_Static_assert(offsetof(StaEffectLayerSrc, scale_u) == 0x18, "StaEffectLayerSrc scale_u mismatch");
_Static_assert(offsetof(StaEffectLayerSrc, blend_flags) == 0x2A, "StaEffectLayerSrc blend_flags mismatch");
_Static_assert(sizeof(StaEffectQuadPacket) == 0x50, "StaEffectQuadPacket size mismatch");
_Static_assert(offsetof(StaEffectQuadPacket, pos_x0) == 0x20, "StaEffectQuadPacket pos_x0 mismatch");
_Static_assert(offsetof(StaEffectQuadPacket, prim_rgba) == 0x44, "StaEffectQuadPacket prim_rgba mismatch");
_Static_assert(offsetof(StaEffectQuadPacket, flags) == 0x4C, "StaEffectQuadPacket flags mismatch");
_Static_assert(sizeof(StaModelBoneDesc) == 0x10, "StaModelBoneDesc size mismatch");
_Static_assert(sizeof(StaPoseBoneSlot) == 0x140, "StaPoseBoneSlot size mismatch");
_Static_assert(offsetof(StaPoseBoneSlot, world_mat) == 0x80, "StaPoseBoneSlot world_mat mismatch");
_Static_assert(offsetof(StaPoseBoneSlot, bone_idx) == 0x130, "StaPoseBoneSlot bone_idx mismatch");
_Static_assert(offsetof(StaPoseBoneSlot, blend_weight) == 0x134, "StaPoseBoneSlot blend_weight mismatch");
_Static_assert(sizeof(StaPoseBufferHeader) == 0x200, "StaPoseBufferHeader size mismatch");
_Static_assert(offsetof(StaPoseBufferHeader, mat_c0) == 0xC0, "StaPoseBufferHeader mat_c0 mismatch");
_Static_assert(offsetof(StaPoseBufferHeader, mat_140) == 0x140, "StaPoseBufferHeader mat_140 mismatch");
_Static_assert(offsetof(StaPoseBufferHeader, scale_1f4) == 0x1F4, "StaPoseBufferHeader scale_1f4 mismatch");

#endif /* STA_MODEL_SKELETON_POSE_TYPES_DEFINED */

typedef struct StaMemCardDateTime {
    u8 resv2;
    u8 sec;
    u8 min;
    u8 hour;
    u8 day;
    u8 month;
    u16 year;
} StaMemCardDateTime;

typedef struct StaMemCardDirEntry {
    StaMemCardDateTime create_time;
    StaMemCardDateTime modify_time;
    u32 file_size_byte;
    u16 attr_file;
    u16 reserve1;
    u32 reserve2[2];
    u8 entry_name[32];
} StaMemCardDirEntry;

_Static_assert(sizeof(StaMemCardDateTime) == 0x8, "StaMemCardDateTime size mismatch");
_Static_assert(sizeof(StaMemCardDirEntry) == 0x40, "StaMemCardDirEntry size mismatch");
_Static_assert(offsetof(StaMemCardDirEntry, file_size_byte) == 0x10, "StaMemCardDirEntry file_size_byte mismatch");
_Static_assert(offsetof(StaMemCardDirEntry, entry_name) == 0x20, "StaMemCardDirEntry entry_name mismatch");

typedef void (*StaWorldBoundsAnimCallback)(void *anim_ctx, u32 anim_id, u32 sub_idx, const void *event_desc, const void *payload_words, u32 is_start, f32 cur_time);
typedef void (*StaWorldBoundsUnitStepFn)(StaUnitController *unit, f32 dt_sec);

typedef struct StaWorldBoundsHitResult {
    StaVec4f hit_pos;
    StaVec4f hit_normal;
    u32 hit_meta;
    u32 hit_flag;
    u8 padding_28[0x18];
} StaWorldBoundsHitResult;

typedef struct StaWorldBoundsSweepResult {
    StaVec4f hit_pos;
    StaVec4f hit_normal;
    u8 padding_20[0x8];
    u32 hit_flag;
    u32 padding_2c;
} StaWorldBoundsSweepResult;

typedef struct StaWorldBoundsCapsule {
    StaVec4f center_pos;
    StaVec4f half_dir;
} StaWorldBoundsCapsule;

typedef struct StaWorldBoundsSlotEntry {
    StaVec4f sphere_a;
    StaVec4f sphere_b;
    u8 padding_20[0xA];
    u8 state_index;
    u8 flags_2b;
    u8 flags_2c;
    u8 flags_2d;
    u8 padding_2e[0x7E];
    f32 scale_ac;
} StaWorldBoundsSlotEntry;

typedef struct StaWorldBoundsEquipSlot {
    StaVec4f vec_00;
    StaVec4f vec_10;
    StaVec4f vec_20;
    StaVec4f vec_30;
    StaVec4f vec_40;
    StaVec4f vec_50;
    StaVec4f vec_60;
    StaVec4f vec_70;
    u8 padding_80[0x20];
    StaVec4f vec_a0;
    u8 padding_b0[0x10];
    StaVec4f vec_c0;
    StaVec4f vec_d0;
    StaMat44 mat_e0;
    StaVec4f vec_120;
    StaVec4f vec_130;
    s16 anim_id;
    u16 padding_142;
    f32 anim_timer;
    f32 anim_rate;
    u32 padding_14c;
    f32 active_weight;
    u8 padding_154[0xC];
    u8 state_flags;
    u8 padding_161[0xF];
} StaWorldBoundsEquipSlot;

typedef struct StaWorldBoundsEventDesc {
    u8 padding_00[0x8];
    u16 kind;
    u16 slot_idx;
    u8 sub_offset;
    u8 flags_0d;
    u16 entry_idx;
} StaWorldBoundsEventDesc;

typedef struct StaWorldBoundsDebugPacket {
    StaVec4f vec_a;
    StaVec4f vec_b;
    StaMat44 mat;
    u32 color_flags;
} StaWorldBoundsDebugPacket;

typedef struct StaWorldBoundsChannelUnit {
    u8 padding_00[0x8C];
    s16 active_flag_8c;
    u8 padding_8e[0x1E];
    const void *slot_desc_a;
    const void *slot_desc_b;
} StaWorldBoundsChannelUnit;

typedef struct StaWorldBoundsPrimaryState {
    u8 padding_00[0x10];
    StaVec4f pos_10;
    u8 padding_20[0xA0];
    void *channel_unit;
    void *slot_desc_a;
    void *slot_desc_b;
    void *cell_ptr;
    u8 padding_d0[0x30];
    StaVec4f vec_100;
    u32 prev_cell_flags;
    u32 cur_cell_flags;
} StaWorldBoundsPrimaryState;

typedef struct StaWorldBoundsExtraBlock {
    StaVec4f pos;
    StaVec4f aux_vec;
    u8 padding_20[0x20];
    StaVec4f vel;
    u8 padding_50[0x10];
    StaMat44 mat_60;
    StaVec4f vec_a0;
    u8 padding_b0[0x4];
    u8 bone_idx_a;
    u8 bone_idx_b;
    u8 bone_idx_c;
    u8 bone_idx_d;
} StaWorldBoundsExtraBlock;

typedef struct StaWorldBoundsBoneTable {
    u8 padding_00[0x6];
    u16 sub_count;
    u8 padding_08[0x38];
    u8 frame_data[0x240];
    StaMat44 base_mat;
} StaWorldBoundsBoneTable;

typedef struct StaWorldBoundsProfile {
    u8 padding_000[0x184];
    f32 scale_04;
    u32 padding_188;
    StaEquipInitAnimSlot *anim_slot;
    StaWorldBoundsPrimaryState *primary_state;
    StaWorldBoundsEquipSlot *slot_poses;
    StaWorldBoundsExtraBlock *extra_block;
    u8 padding_19c[0x8];
    void *aux_channel_1a4;
    void *anim_state;
    StaWorldBoundsBoneTable *bone_table;
    u8 padding_1b0[0x10];
    StaVec4f motion_pos_vec;
    StaVec4f motion_vel_vec;
    u8 padding_1e0[0x40];
    StaVec4f vec_a0;
    StaVec4f sweep_start_vec;
    StaVec4f sweep_end_vec;
    StaWorldBoundsHitResult sweep_result;
} StaWorldBoundsProfile;

typedef struct StaWorldBoundsProfileAlt {
    u8 padding_000[0x27C];
    const u8 *extra_desc_27c;
} StaWorldBoundsProfileAlt;

typedef struct StaWorldBoundsUnit {
    u8 padding_00[0x7C];
    u32 equip_slot_count;
    u8 active_slot_count;
    u8 slots_enabled;
    u8 slot_map[0x426];
    u32 slot_aux_word_a;
    u16 slot_aux_half;
    u16 slot_aux_pad;
    u32 slot_aux_word_b;
    u32 slot_values[25];
    StaWorldBoundsProfile *profile;
    StaWorldBoundsEquipSlot *equip_slots;
    u8 active_slot_indices[0x18];
    StaWorldBoundsUnitStepFn custom_pose_fn;
    StaWorldBoundsUnitStepFn custom_bounds_fn;
    StaWorldBoundsUnitStepFn custom_ai_fn;
    StaWorldBoundsUnitStepFn custom_yaw_fn;
    StaWorldBoundsAnimCallback custom_anim_cb;
    u8 padding_54c[0x34];
    StaVec4f vec_580;
    u8 padding_590[0x10];
    u8 control_flags_a;
    u8 active_slot_id;
    u8 padding_5a2[0x11];
    u8 control_flags_c;
    u8 padding_5b4[0x3];
    u8 control_flags_pad;
    u8 padding_5b8[0x68];
    StaVec4f vec_620;
    StaVec4f vec_630;
    StaVec4f vec_640;
    StaVec4f vec_650;
    StaVec4f vec_660;
    StaVec4f vec_670;
    StaVec4f vec_680;
    StaVec4f vec_690;
    StaVec4f vec_6a0;
} StaWorldBoundsUnit;

_Static_assert(sizeof(StaWorldBoundsHitResult) == 0x40, "StaWorldBoundsHitResult size mismatch");
_Static_assert(offsetof(StaWorldBoundsHitResult, hit_flag) == 0x24, "StaWorldBoundsHitResult hit_flag mismatch");
_Static_assert(sizeof(StaWorldBoundsSweepResult) == 0x30, "StaWorldBoundsSweepResult size mismatch");
_Static_assert(offsetof(StaWorldBoundsSweepResult, hit_flag) == 0x28, "StaWorldBoundsSweepResult hit_flag mismatch");
_Static_assert(sizeof(StaWorldBoundsCapsule) == 0x20, "StaWorldBoundsCapsule size mismatch");
_Static_assert(offsetof(StaWorldBoundsSlotEntry, state_index) == 0x2A, "StaWorldBoundsSlotEntry state_index mismatch");
_Static_assert(offsetof(StaWorldBoundsSlotEntry, flags_2c) == 0x2C, "StaWorldBoundsSlotEntry flags_2c mismatch");
_Static_assert(offsetof(StaWorldBoundsSlotEntry, flags_2d) == 0x2D, "StaWorldBoundsSlotEntry flags_2d mismatch");
_Static_assert(offsetof(StaWorldBoundsSlotEntry, scale_ac) == 0xAC, "StaWorldBoundsSlotEntry scale_ac mismatch");
_Static_assert(sizeof(StaWorldBoundsEquipSlot) == 0x170, "StaWorldBoundsEquipSlot size mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, vec_40) == 0x40, "StaWorldBoundsEquipSlot vec_40 mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, vec_60) == 0x60, "StaWorldBoundsEquipSlot vec_60 mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, vec_a0) == 0xA0, "StaWorldBoundsEquipSlot vec_a0 mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, vec_d0) == 0xD0, "StaWorldBoundsEquipSlot vec_d0 mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, mat_e0) == 0xE0, "StaWorldBoundsEquipSlot mat_e0 mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, vec_120) == 0x120, "StaWorldBoundsEquipSlot vec_120 mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, anim_id) == 0x140, "StaWorldBoundsEquipSlot anim_id mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, active_weight) == 0x150, "StaWorldBoundsEquipSlot active_weight mismatch");
_Static_assert(offsetof(StaWorldBoundsEquipSlot, state_flags) == 0x160, "StaWorldBoundsEquipSlot state_flags mismatch");
_Static_assert(sizeof(StaWorldBoundsEventDesc) == 0x10, "StaWorldBoundsEventDesc size mismatch");
_Static_assert(offsetof(StaWorldBoundsEventDesc, kind) == 0x8, "StaWorldBoundsEventDesc kind mismatch");
_Static_assert(offsetof(StaWorldBoundsEventDesc, entry_idx) == 0xE, "StaWorldBoundsEventDesc entry_idx mismatch");
_Static_assert(sizeof(StaWorldBoundsDebugPacket) == 0x64, "StaWorldBoundsDebugPacket size mismatch");
_Static_assert(offsetof(StaWorldBoundsDebugPacket, color_flags) == 0x60, "StaWorldBoundsDebugPacket color_flags mismatch");
_Static_assert(sizeof(StaWorldBoundsExtraBlock) == 0xB8, "StaWorldBoundsExtraBlock size mismatch");
_Static_assert(offsetof(StaWorldBoundsExtraBlock, mat_60) == 0x60, "StaWorldBoundsExtraBlock mat_60 mismatch");
_Static_assert(offsetof(StaWorldBoundsExtraBlock, bone_idx_a) == 0xB4, "StaWorldBoundsExtraBlock bone_idx_a mismatch");
_Static_assert(offsetof(StaWorldBoundsBoneTable, sub_count) == 0x6, "StaWorldBoundsBoneTable sub_count mismatch");
_Static_assert(offsetof(StaWorldBoundsBoneTable, base_mat) == 0x280, "StaWorldBoundsBoneTable base_mat mismatch");

typedef struct StaNoiseFbmParams {
    u8 perm_indices[4];
    u8 use_fbm;
    u8 use_smooth_window;
    u8 padding_06[2];
    f32 fade_in_width;
    f32 fade_out_width;
    f32 bias;
    f32 amplitude;
    f32 time_scale;
    f32 base_offset;
} StaNoiseFbmParams;

typedef struct StaInputPadState {
    u16 buttons;
    u16 prev_buttons;
    u16 latched_buttons;
    u16 latched_prev_buttons;
    u16 edge_buttons;
    u16 repeat_buttons;
    f32 right_stick_x;
    f32 right_stick_y;
    f32 left_stick_x;
    f32 left_stick_y;
    f32 pressure[12];
    u32 padding_4c;
    u16 repeat_mask;
    u8 repeat_interval;
    u8 mode_flags;
    u8 inhibit_frames;
    u8 padding_55[3];
} StaInputPadState;

typedef struct StaRumbleChannel {
    f32 time_scale;
    f32 base_bias;
    f32 amplitude;
    f32 duration;
    f32 base_offset;
    f32 elapsed;
    u8 motor_index;
    u8 active;
    u8 padding_1a[6];
} StaRumbleChannel;

_Static_assert(sizeof(StaNoiseFbmParams) == 0x20, "StaNoiseFbmParams size mismatch");
_Static_assert(offsetof(StaNoiseFbmParams, use_fbm) == 0x4, "StaNoiseFbmParams use_fbm mismatch");
_Static_assert(offsetof(StaNoiseFbmParams, fade_in_width) == 0x8, "StaNoiseFbmParams fade_in_width mismatch");
_Static_assert(offsetof(StaNoiseFbmParams, bias) == 0x10, "StaNoiseFbmParams bias mismatch");
_Static_assert(offsetof(StaNoiseFbmParams, base_offset) == 0x1C, "StaNoiseFbmParams base_offset mismatch");
_Static_assert(sizeof(StaInputPadState) == 0x58, "StaInputPadState size mismatch");
_Static_assert(offsetof(StaInputPadState, edge_buttons) == 0x8, "StaInputPadState edge_buttons mismatch");
_Static_assert(offsetof(StaInputPadState, right_stick_x) == 0xC, "StaInputPadState right_stick_x mismatch");
_Static_assert(offsetof(StaInputPadState, pressure) == 0x1C, "StaInputPadState pressure mismatch");
_Static_assert(offsetof(StaInputPadState, repeat_mask) == 0x50, "StaInputPadState repeat_mask mismatch");
_Static_assert(offsetof(StaInputPadState, inhibit_frames) == 0x54, "StaInputPadState inhibit_frames mismatch");
_Static_assert(sizeof(StaRumbleChannel) == 0x20, "StaRumbleChannel size mismatch");
_Static_assert(offsetof(StaRumbleChannel, duration) == 0xC, "StaRumbleChannel duration mismatch");
_Static_assert(offsetof(StaRumbleChannel, elapsed) == 0x14, "StaRumbleChannel elapsed mismatch");
_Static_assert(offsetof(StaRumbleChannel, motor_index) == 0x18, "StaRumbleChannel motor_index mismatch");
_Static_assert(offsetof(StaRumbleChannel, active) == 0x19, "StaRumbleChannel active mismatch");

typedef struct StaNavPortalTable {
    u8 padding_head[0x10];
    u8 next_hop[256][256];
    StaVec4f portals[256];
} StaNavPortalTable;

typedef struct StaCharLoaderSweepResult {
    StaVec4f hit_pos;
    u8 padding_10[0x14];
    u32 hit_found;
    u8 padding_28[0x18];
} StaCharLoaderSweepResult;

_Static_assert(offsetof(StaNavPortalTable, next_hop) == 0x10, "StaNavPortalTable next_hop mismatch");
_Static_assert(offsetof(StaNavPortalTable, portals) == 0x10010, "StaNavPortalTable portals mismatch");
_Static_assert(sizeof(StaNavPortalTable) == 0x11010, "StaNavPortalTable size mismatch");
_Static_assert(sizeof(StaCharLoaderSweepResult) == 0x40, "StaCharLoaderSweepResult size mismatch");
_Static_assert(offsetof(StaCharLoaderSweepResult, hit_found) == 0x24, "StaCharLoaderSweepResult hit_found mismatch");

typedef struct StaGfxGsQword {
    u32 words[4];
} StaGfxGsQword;

typedef struct StaGfxShadowDmaNode {
    u32 qwc;
    u32 prim_count;
    u32 next_offset;
    u32 reserved_0c;
} StaGfxShadowDmaNode;

typedef struct StaGfxShadowCasterHeader {
    u8 padding_00[0x1E];
    u16 part_count;
} StaGfxShadowCasterHeader;

typedef struct StaGfxShadowCasterParams {
    const StaGfxShadowCasterHeader *header;
    u32 padding_04;
    u32 padding_08;
    const StaGfxShadowDmaNode *dma_node;
    StaVec4f color;
    f32 offset_x;
    f32 offset_y;
    u32 data_offset;
} StaGfxShadowCasterParams;

typedef struct StaRayProbeHitRates {
    u8 padding_00[0x10];
    s32 rate_a;
    u32 padding_14;
    s32 rate_b;
    s32 rate_c;
    u32 padding_20;
    s32 rate_d;
} StaRayProbeHitRates;

_Static_assert(sizeof(StaGfxGsQword) == 0x10, "StaGfxGsQword size mismatch");
_Static_assert(sizeof(StaGfxShadowDmaNode) == 0x10, "StaGfxShadowDmaNode size mismatch");
_Static_assert(offsetof(StaGfxShadowDmaNode, prim_count) == 0x4, "StaGfxShadowDmaNode prim_count mismatch");
_Static_assert(offsetof(StaGfxShadowDmaNode, next_offset) == 0x8, "StaGfxShadowDmaNode next_offset mismatch");
_Static_assert(offsetof(StaGfxShadowCasterHeader, part_count) == 0x1E, "StaGfxShadowCasterHeader part_count mismatch");
_Static_assert(offsetof(StaRayProbeHitRates, rate_a) == 0x10, "StaRayProbeHitRates rate_a mismatch");
_Static_assert(offsetof(StaRayProbeHitRates, rate_b) == 0x18, "StaRayProbeHitRates rate_b mismatch");
_Static_assert(offsetof(StaRayProbeHitRates, rate_c) == 0x1C, "StaRayProbeHitRates rate_c mismatch");
_Static_assert(offsetof(StaRayProbeHitRates, rate_d) == 0x24, "StaRayProbeHitRates rate_d mismatch");

typedef struct StaAreaAttackDesc {
    u16 attack_values[6];
    f32 guard_mult;
} StaAreaAttackDesc;

typedef struct StaAreaBatchContext {
    StaBatchSummary summary;
    u8 flags_18;
    u8 padding_19[3];
} StaAreaBatchContext;

typedef struct StaAreaStreamChunk {
    u8 *data_00;
    u8 padding_04[0x14];
} StaAreaStreamChunk;

typedef struct StaAreaModelInstHandle {
    StaModelInstHeader *header_00;
} StaAreaModelInstHandle;

typedef struct StaAreaLoadedModelEntry {
    void *model_data_00;
    u8 padding_04[0xC];
    void *header_10;
} StaAreaLoadedModelEntry;

typedef struct StaAreaStageItemRecord {
    u8 padding_00[0xA];
    u16 anim_mode_0a;
    u16 sound_id_0c;
    u8 padding_0e[0x42];
    u16 sub_sound_id_50;
    u8 padding_52[0x6];
    s16 bank_sound_ids_58[2];
    s8 bank_flags_5c[4];
    f32 local_pos_60[4];
    f32 local_rot_70[4];
    f32 local_scale_80[4];
} StaAreaStageItemRecord;

typedef struct StaAreaStageItemSlot {
    f32 matrix_00[4][4];
    f32 local_pos_40[4];
    f32 rot_50[4];
    f32 scale_60[4];
    f32 offset_70[4];
    u32 render_flags;
    StaAreaModelInstHandle *model_inst_84;
    u32 bounds_data_addr;
    u32 **anchor_ref_8c;
    u32 mesh_offset_90;
    u8 padding_94[0x8];
    s16 item_id_9c;
    s16 kind_9e;
    u8 padding_a0[0x8];
    u8 flags_a8;
    u8 flags_a9;
    u16 sub_key_aa;
    u8 padding_ac[0xC];
    void *sound_node_b8;
    void *sub_sound_node_bc;
    void *bank_nodes_c0[4];
} StaAreaStageItemSlot;

_Static_assert(sizeof(StaAreaAttackDesc) == 0x10, "StaAreaAttackDesc size mismatch");
_Static_assert(offsetof(StaAreaAttackDesc, guard_mult) == 0xC, "StaAreaAttackDesc guard_mult mismatch");
_Static_assert(sizeof(StaAreaBatchContext) == 0x1C, "StaAreaBatchContext size mismatch");
_Static_assert(offsetof(StaAreaBatchContext, flags_18) == 0x18, "StaAreaBatchContext flags_18 mismatch");
_Static_assert(sizeof(StaAreaStageItemRecord) == 0x90, "StaAreaStageItemRecord size mismatch");
_Static_assert(offsetof(StaAreaStageItemRecord, anim_mode_0a) == 0xA, "StaAreaStageItemRecord anim_mode_0a mismatch");
_Static_assert(offsetof(StaAreaStageItemRecord, sound_id_0c) == 0xC, "StaAreaStageItemRecord sound_id_0c mismatch");
_Static_assert(offsetof(StaAreaStageItemRecord, sub_sound_id_50) == 0x50, "StaAreaStageItemRecord sub_sound_id_50 mismatch");
_Static_assert(offsetof(StaAreaStageItemRecord, bank_sound_ids_58) == 0x58, "StaAreaStageItemRecord bank_sound_ids_58 mismatch");
_Static_assert(offsetof(StaAreaStageItemRecord, bank_flags_5c) == 0x5C, "StaAreaStageItemRecord bank_flags_5c mismatch");
_Static_assert(offsetof(StaAreaStageItemRecord, local_pos_60) == 0x60, "StaAreaStageItemRecord local_pos_60 mismatch");

typedef void (*StaTriggerOpHandler)(const StaActorAiCommand *cmd);

typedef struct StaTriggerLabelCacheEntry {
    u16 label_id;
    u16 word_offset;
} StaTriggerLabelCacheEntry;

typedef struct StaScenePartSubDesc {
    u8 kind_flags;
    u8 padding_01[0x3];
    u32 flags_word;
    u8 padding_08[0x8];
} StaScenePartSubDesc;

typedef struct StaScenePartDesc {
    u8 padding_00[0xA];
    u8 fade_flags;
    u8 padding_0b[0x5];
    StaScenePartSubDesc sub_desc;
    u8 padding_20[0x24];
    f32 alpha_scale;
} StaScenePartDesc;

typedef struct StaSceneNodePartState {
    u8 padding_00[0x8];
    u16 sprite_head;
    u8 padding_0a[0x6];
    void *tex_entry;
    u8 padding_tail[0x6C];
} StaSceneNodePartState;

typedef struct StaSceneNodeOwner {
    u8 padding_00[0x94];
    u8 control_flags;
} StaSceneNodeOwner;

typedef struct StaSceneNode {
    StaMat44 transform;
    u8 padding_40[0x110];
    u8 aux_payload[0x20];
    void **entry_handle;
    u8 padding_174[0x8];
    f32 aux_scalar;
    f32 scale;
    u8 padding_184[0x4];
    u8 flags_lo;
    u8 flags_hi;
    u8 flags_extra;
    u8 padding_18b[0x85];
    StaSceneNodeOwner *owner_unit;
    StaScenePartDesc *part_slots[0x37];
    StaSceneNodePartState part_states[23];
    u8 padding_e70[0x10];
    u8 tail_data[0x40];
    u8 padding_tail[0x10];
} StaSceneNode;

typedef struct StaSceneSpriteEntry {
    StaVec4f pos;
    u8 padding_10[0x60];
    f32 scale_x;
    f32 scale_y;
    f32 scale_z;
    u8 padding_7c[0x8];
    f32 anim_speed;
    u8 padding_88[0x78];
    StaVec4f aux_pos;
    u8 padding_110[0x4];
    u8 flags;
    u8 padding_tail[0xB];
} StaSceneSpriteEntry;

typedef struct StaSceneModelHeader {
    StaVec4f *origin_pos;
    u8 padding_04[0x12];
    u16 anim_enabled;
} StaSceneModelHeader;

typedef struct StaSceneModelNode {
    StaSceneModelHeader *header;
} StaSceneModelNode;

typedef struct StaSceneModelHandle {
    StaSceneModelNode *node;
} StaSceneModelHandle;

typedef struct StaSceneAnimChannel {
    u8 padding_00[0x10];
    StaVec4f vec_slots[10];
    u8 padding_b0[0x10];
    StaMat44 world_mat;
} StaSceneAnimChannel;

typedef struct StaSceneSpriteDrawSlot {
    StaVec3f pos;
    void *draw_handle;
    u8 padding_10[0x18];
    u8 color_rgba[4];
    u8 padding_2c;
    u8 flags_2d;
    u8 padding_2e[0x2];
} StaSceneSpriteDrawSlot;

typedef struct StaSceneSpriteDrawEntry {
    StaSceneSpriteDrawSlot slots[2];
} StaSceneSpriteDrawEntry;

typedef struct StaSceneSpriteLink {
    u16 prev_idx;
    u16 next_idx;
    u16 chain_next;
} StaSceneSpriteLink;

typedef struct StaSceneStageRange {
    u8 padding_00[0x20];
    f32 near_min;
    f32 near_max;
    f32 alpha_min;
    f32 alpha_max;
} StaSceneStageRange;

typedef struct StaScenePlayerSheet {
    u8 padding_00[0x1C0];
    StaVec4f anchor_pos;
} StaScenePlayerSheet;

_Static_assert(sizeof(StaTriggerLabelCacheEntry) == 0x4, "StaTriggerLabelCacheEntry size mismatch");
_Static_assert(sizeof(StaScenePartSubDesc) == 0x10, "StaScenePartSubDesc size mismatch");
_Static_assert(offsetof(StaScenePartDesc, fade_flags) == 0xA, "StaScenePartDesc fade_flags mismatch");
_Static_assert(offsetof(StaScenePartDesc, sub_desc) == 0x10, "StaScenePartDesc sub_desc mismatch");
_Static_assert(offsetof(StaScenePartDesc, alpha_scale) == 0x44, "StaScenePartDesc alpha_scale mismatch");
_Static_assert(offsetof(StaSceneNodeOwner, control_flags) == 0x94, "StaSceneNodeOwner control_flags mismatch");
_Static_assert(offsetof(StaSceneNode, transform) == 0x0, "StaSceneNode transform mismatch");
_Static_assert(offsetof(StaSceneNode, aux_payload) == 0x150, "StaSceneNode aux_payload mismatch");
_Static_assert(sizeof(StaSceneSpriteEntry) == 0x120, "StaSceneSpriteEntry size mismatch");
_Static_assert(offsetof(StaSceneSpriteEntry, scale_x) == 0x70, "StaSceneSpriteEntry scale_x mismatch");
_Static_assert(offsetof(StaSceneSpriteEntry, anim_speed) == 0x84, "StaSceneSpriteEntry anim_speed mismatch");
_Static_assert(offsetof(StaSceneSpriteEntry, aux_pos) == 0x100, "StaSceneSpriteEntry aux_pos mismatch");
_Static_assert(offsetof(StaSceneSpriteEntry, flags) == 0x114, "StaSceneSpriteEntry flags mismatch");
_Static_assert(sizeof(StaSceneAnimChannel) == 0x100, "StaSceneAnimChannel size mismatch");
_Static_assert(offsetof(StaSceneAnimChannel, vec_slots) == 0x10, "StaSceneAnimChannel vec_slots mismatch");
_Static_assert(offsetof(StaSceneAnimChannel, world_mat) == 0xC0, "StaSceneAnimChannel world_mat mismatch");
_Static_assert(sizeof(StaSceneSpriteLink) == 0x6, "StaSceneSpriteLink size mismatch");
_Static_assert(offsetof(StaSceneStageRange, near_min) == 0x20, "StaSceneStageRange near_min mismatch");
_Static_assert(offsetof(StaSceneStageRange, alpha_max) == 0x2C, "StaSceneStageRange alpha_max mismatch");
_Static_assert(offsetof(StaScenePlayerSheet, anchor_pos) == 0x1C0, "StaScenePlayerSheet anchor_pos mismatch");

#ifndef STA_MODEL_MESH_RENDER_TYPES_DEFINED
#define STA_MODEL_MESH_RENDER_TYPES_DEFINED

typedef struct StaMeshGroupRange {
    u32 start_off;
    u32 end_off;
    u32 pad_08;
    u32 pad_0c;
} StaMeshGroupRange;
_Static_assert(sizeof(StaMeshGroupRange) == 0x10, "StaMeshGroupRange size mismatch");

typedef struct StaMeshRenderData {
    StaVec4f bounds;
    void *tex_bank;
    u16 group_count;
    u16 sub_count_16;
    u16 sub_count_18;
    u16 sub_count_1a;
    u16 sub_count_1c;
    u16 draw_flag_1e;
    u16 sub_count_20;
    u16 pad_22;
    u32 mat_table_offset;
    u32 aux_offset;
    void *tex_override;
    u8 pad_30[0xC];
    u8 flags_3c;
    u8 pad_3d[3];
} StaMeshRenderData;

typedef struct StaMeshMaterialDesc {
    u8 pad_00[0x18];
    s16 fx_offset_x;
    s16 fx_offset_y;
    s16 fx_offset_z;
    u16 pad_1e;
    u32 pad_20;
    u8 blend_bits_lo;
    u8 blend_bits_hi;
    u16 pad_26;
    u64 tex_hash;
    u64 aux_hash;
    StaTexEntry *tex_entry;
    u32 pad_3c;
} StaMeshMaterialDesc;

typedef struct StaMeshFileHeader {
    u16 group_count;
    u16 sub_count_16;
    u16 pad_04;
    u16 sub_count_18;
    u16 sub_count_1a;
    u8 sub_count_1c;
    u8 sub_count_20;
    u8 mode_byte;
    u8 extra_byte;
    u8 draw_flag_1e;
    u8 pad_0f;
} StaMeshFileHeader;
_Static_assert(sizeof(StaMeshFileHeader) == 0x10, "StaMeshFileHeader size mismatch");

typedef struct StaMeshChunkHeader {
    u32 tag;
    u32 byte_size;
    u32 child_off;
    u16 pad_0c;
    u16 child_count;
    u8 pad_10[0x8];
    u32 anim_val;
    u32 name_len;
} StaMeshChunkHeader;
_Static_assert(sizeof(StaMeshChunkHeader) == 0x20, "StaMeshChunkHeader size mismatch");

typedef struct StaMeshBatchHeader {
    u16 prim_count;
    u16 tex_sub_02;
    u8 pad_04;
    u8 bone_idx;
    u8 bone_indices[4];
    u16 mat_id;
    u16 pad_0c;
    u8 flags_0e;
    u8 flags_0f;
} StaMeshBatchHeader;
_Static_assert(sizeof(StaMeshBatchHeader) == 0x10, "StaMeshBatchHeader size mismatch");

typedef struct StaMeshBatchBounds {
    StaMeshBatchHeader hdr;
    StaVec4f bounds;
} StaMeshBatchBounds;
_Static_assert(sizeof(StaMeshBatchBounds) == 0x20, "StaMeshBatchBounds size mismatch");

typedef struct StaMeshPrimFlat {
    u16 mat_id;
    u16 blend_slot;
    u16 qword_offset;
    u16 pad_06;
    u16 vif_imm;
    u16 pad_0a;
    u32 pad_0c;
} StaMeshPrimFlat;
_Static_assert(sizeof(StaMeshPrimFlat) == 0x10, "StaMeshPrimFlat size mismatch");

typedef struct StaMeshPrimCulled {
    StaMeshPrimFlat flat;
    StaVec4f bounds;
} StaMeshPrimCulled;
_Static_assert(sizeof(StaMeshPrimCulled) == 0x20, "StaMeshPrimCulled size mismatch");

typedef struct StaMeshShadowDesc {
    const void *mesh;
    const void *inst;
    u32 group_index;
    const void *extra_data;
    StaVec4f light_dir_range;
    f32 min_w;
    f32 max_w;
    u32 tex_offset;
    u32 pad_2c;
} StaMeshShadowDesc;

#endif /* STA_MODEL_MESH_RENDER_TYPES_DEFINED */

typedef struct StaEquipItemStatEntry {
    u8 pad_00[0x0A];
    u16 category;
    u8 pad_0C[0x14];
    u16 kind_id;
    u8 pad_22[0x04];
    union {
        struct {
            u8 pad_26[0x04];
            u8 elem_resists[6];
            u16 defense_stats[6];
        } weapon;
        struct {
            u8 elem_resists[6];
            u16 defense_stats[8];
        } armor;
        struct {
            u8 pad_26[0x06];
            u16 scaled_stats[8];
        } scale;
    } view;
    u8 max_durability;
    u8 pad_3D[0x03];
    union {
        struct {
            f32 vec[4];
        } invalid_vec;
        struct {
            u8 pad_40[0x0A];
            u16 stats[6];
        } shield;
    } tail;
    u8 pad_58[0x38];
} StaEquipItemStatEntry;

typedef struct StaProjVoiceSlot {
    u16 voice_id;
    u16 voice_flags;
} StaProjVoiceSlot;

typedef struct StaProjSubEntry {
    u16 start_trigger;
    u16 event_kind;
    u16 mode;
    u16 pad_06;
    u32 env_id_a;
    u32 attach_mode;
    u32 pad_10;
    s32 env_id_b;
    StaProjVoiceSlot voices[4];
} StaProjSubEntry;

typedef struct StaProjHitMaskEntry {
    f32 hit_chance;
    f32 bounce_scale;
    u32 pad_08;
    u8 byte_c;
    u8 byte_d;
    u8 byte_e;
    u8 byte_f;
} StaProjHitMaskEntry;

_Static_assert(sizeof(StaEquipItemStatEntry) == 0x90, "StaEquipItemStatEntry size mismatch");
_Static_assert(offsetof(StaEquipItemStatEntry, category) == 0x0A, "StaEquipItemStatEntry category mismatch");
_Static_assert(offsetof(StaEquipItemStatEntry, kind_id) == 0x20, "StaEquipItemStatEntry kind_id mismatch");
_Static_assert(offsetof(StaEquipItemStatEntry, max_durability) == 0x3C, "StaEquipItemStatEntry max_durability mismatch");
_Static_assert(offsetof(StaEquipItemStatEntry, tail) == 0x40, "StaEquipItemStatEntry tail mismatch");
_Static_assert(sizeof(StaProjVoiceSlot) == 0x04, "StaProjVoiceSlot size mismatch");
_Static_assert(sizeof(StaProjSubEntry) == 0x28, "StaProjSubEntry size mismatch");
_Static_assert(offsetof(StaProjSubEntry, env_id_a) == 0x08, "StaProjSubEntry env_id_a mismatch");
_Static_assert(offsetof(StaProjSubEntry, env_id_b) == 0x14, "StaProjSubEntry env_id_b mismatch");
_Static_assert(offsetof(StaProjSubEntry, voices) == 0x18, "StaProjSubEntry voices mismatch");
_Static_assert(sizeof(StaProjHitMaskEntry) == 0x10, "StaProjHitMaskEntry size mismatch");
_Static_assert(offsetof(StaProjHitMaskEntry, byte_c) == 0x0C, "StaProjHitMaskEntry byte_c mismatch");
_Static_assert(offsetof(StaProjHitMaskEntry, byte_d) == 0x0D, "StaProjHitMaskEntry byte_d mismatch");

#ifndef STA_COLLISION_MESH_INTERSECT_TYPES_DEFINED
#define STA_COLLISION_MESH_INTERSECT_TYPES_DEFINED

typedef struct StaMeshSweepCapsule {
    f32 pos[3];
    f32 radius;
    f32 dir[3];
    f32 len;
} StaMeshSweepCapsule;
_Static_assert(sizeof(StaMeshSweepCapsule) == 0x20, "StaMeshSweepCapsule size mismatch");
_Static_assert(offsetof(StaMeshSweepCapsule, radius) == 0xC, "StaMeshSweepCapsule radius mismatch");
_Static_assert(offsetof(StaMeshSweepCapsule, dir) == 0x10, "StaMeshSweepCapsule dir mismatch");
_Static_assert(offsetof(StaMeshSweepCapsule, len) == 0x1C, "StaMeshSweepCapsule len mismatch");

typedef struct StaMeshClosestResult {
    StaVec3f point_a;
    f32 frac_a;
    StaVec3f point_b;
    f32 frac_b;
    StaVec3f delta;
    f32 pad_2c;
    s32 hit;
    f32 raw_t_a;
    f32 raw_t_b;
    u32 tail_3c;
} StaMeshClosestResult;
_Static_assert(sizeof(StaMeshClosestResult) == 0x40, "StaMeshClosestResult size mismatch");
_Static_assert(offsetof(StaMeshClosestResult, hit) == 0x30, "StaMeshClosestResult hit mismatch");
_Static_assert(offsetof(StaMeshClosestResult, raw_t_a) == 0x34, "StaMeshClosestResult raw_t_a mismatch");
_Static_assert(offsetof(StaMeshClosestResult, raw_t_b) == 0x38, "StaMeshClosestResult raw_t_b mismatch");

typedef struct StaMeshSweepPair {
    const StaMeshSweepCapsule *first;
    const StaMeshSweepCapsule *second;
} StaMeshSweepPair;

typedef struct StaMeshHitPair {
    const StaMeshClosestResult *first;
    const StaMeshClosestResult *second;
} StaMeshHitPair;

typedef struct StaMeshSlotSweepHit {
    StaVec3f pos;
    f32 hit_t;
    StaVec3f delta;
    f32 gap;
    f32 frac_a;
    f32 frac_b;
    s32 hit_type;
    u32 pad_2c;
} StaMeshSlotSweepHit;
_Static_assert(sizeof(StaMeshSlotSweepHit) == 0x30, "StaMeshSlotSweepHit size mismatch");
_Static_assert(offsetof(StaMeshSlotSweepHit, hit_type) == 0x28, "StaMeshSlotSweepHit hit_type mismatch");

typedef struct StaMeshModelSweepHit {
    StaVec3f pos;
    f32 hit_t;
    StaVec3f normal;
    f32 dist;
    u32 model_id;
    const void *part_data;
    const void *prim_desc;
    void *tri_header;
    u32 aux_30;
    u32 aux_34;
    u32 aux_38;
    s32 layer_index;
} StaMeshModelSweepHit;

typedef struct StaMeshTriHeader {
    StaVec3f v0;
    u8 flags_0c;
    u8 pad_0d;
    s16 frame_stamp;
    StaVec3f normal;
    f32 radius;
    StaVec3f center;
    f32 plane_w;
} StaMeshTriHeader;
_Static_assert(sizeof(StaMeshTriHeader) == 0x30, "StaMeshTriHeader size mismatch");
_Static_assert(offsetof(StaMeshTriHeader, frame_stamp) == 0xE, "StaMeshTriHeader frame_stamp mismatch");
_Static_assert(offsetof(StaMeshTriHeader, normal) == 0x10, "StaMeshTriHeader normal mismatch");
_Static_assert(offsetof(StaMeshTriHeader, center) == 0x20, "StaMeshTriHeader center mismatch");

typedef struct StaMeshPrimDesc {
    u16 tri_count;
    u16 pad_02;
    u32 tri_offset;
    u8 pad_08[0x8];
    StaVec3f sphere_pos;
    f32 sphere_radius;
} StaMeshPrimDesc;
_Static_assert(sizeof(StaMeshPrimDesc) == 0x20, "StaMeshPrimDesc size mismatch");
_Static_assert(offsetof(StaMeshPrimDesc, sphere_radius) == 0x1C, "StaMeshPrimDesc sphere_radius mismatch");

typedef struct StaMeshPartData {
    u16 prim_counts[8];
    u8 pad_10[0x10];
    StaVec4f layer_spheres[8];
} StaMeshPartData;
_Static_assert(sizeof(StaMeshPartData) == 0xA0, "StaMeshPartData size mismatch");
_Static_assert(offsetof(StaMeshPartData, layer_spheres) == 0x20, "StaMeshPartData layer_spheres mismatch");

typedef struct StaMeshBoneEntry {
    u32 part_offset;
    u32 tri_base_offset;
    u8 pad_08[0x8];
    u32 layer_prim_offsets[8];
    u8 pad_30[0x20];
} StaMeshBoneEntry;
_Static_assert(sizeof(StaMeshBoneEntry) == 0x50, "StaMeshBoneEntry size mismatch");
_Static_assert(offsetof(StaMeshBoneEntry, layer_prim_offsets) == 0x10, "StaMeshBoneEntry layer_prim_offsets mismatch");

typedef struct StaMeshModelEntry {
    const StaMeshRenderData *const *header_ref;
    u16 pad_04;
    u16 group_count;
    u8 pad_08[0x38];
    u8 frames_base[1];
} StaMeshModelEntry;

typedef struct StaMeshFrameBone {
    StaMat44 world_mat;
    u8 pad_40[0xF2];
    u8 bone_idx;
    u8 pad_133[0xD];
} StaMeshFrameBone;
_Static_assert(sizeof(StaMeshFrameBone) == 0x140, "StaMeshFrameBone size mismatch");
_Static_assert(offsetof(StaMeshFrameBone, bone_idx) == 0x132, "StaMeshFrameBone bone_idx mismatch");

typedef struct StaMeshVisGroupFlag {
    u32 pad_00;
    u8 vis_flags;
    u8 pad_05[3];
} StaMeshVisGroupFlag;
_Static_assert(sizeof(StaMeshVisGroupFlag) == 0x8, "StaMeshVisGroupFlag size mismatch");

typedef struct StaMeshVisActor {
    u8 pad_00[0x178];
    const StaMeshVisGroupFlag *vis_groups;
} StaMeshVisActor;

typedef struct StaGfxPoolSlot {
    u8 *data_base;
    u32 pad_04;
    u32 byte_size;
    u8 pad_0c[0xC];
    u32 pool_meta;
    void *summary;
    struct StaGfxPoolSlot *prev;
    struct StaGfxPoolSlot *next;
    u32 pad_28;
    u32 elem_stride;
} StaGfxPoolSlot;

#endif

#ifndef STA_EFFECT_PARTICLE_EMIT_TYPES_DEFINED
#define STA_EFFECT_PARTICLE_EMIT_TYPES_DEFINED

typedef struct StaParticleVecTrackDesc {
    StaVec3f base_val;
    u16 key_offset;
    u8 key_count;
    u8 noise_index;
} StaParticleVecTrackDesc;
_Static_assert(sizeof(StaParticleVecTrackDesc) == 0x10, "StaParticleVecTrackDesc size mismatch");

typedef struct StaParticleScalarTrackDesc {
    f32 base_val;
    u16 key_offset;
    u8 key_count;
    u8 noise_index;
} StaParticleScalarTrackDesc;
_Static_assert(sizeof(StaParticleScalarTrackDesc) == 0x8, "StaParticleScalarTrackDesc size mismatch");

typedef struct StaParticleVec3Keyframe {
    f32 time;
    StaVec3f value;
} StaParticleVec3Keyframe;
_Static_assert(sizeof(StaParticleVec3Keyframe) == 0x10, "StaParticleVec3Keyframe size mismatch");

typedef struct StaParticleScalarKeyframe {
    f32 time;
    f32 value;
} StaParticleScalarKeyframe;
_Static_assert(sizeof(StaParticleScalarKeyframe) == 0x8, "StaParticleScalarKeyframe size mismatch");

typedef struct StaParticleNoiseDesc {
    u8 seed_index;
    u8 flags;
    u8 pad_02[2];
    f32 time_scale;
    f32 amplitude;
    f32 base_offset;
    f32 bias;
} StaParticleNoiseDesc;
_Static_assert(sizeof(StaParticleNoiseDesc) == 0x14, "StaParticleNoiseDesc size mismatch");

typedef struct StaParticleEmitterParams {
    StaVec4f spawn_pos;
    StaVec3f emit_dir;
    f32 spread_angle_deg;
    f32 spawn_rate;
    f32 particle_lifetime;
    f32 spread_exponent;
    f32 parent_vel_inherit;
} StaParticleEmitterParams;
_Static_assert(sizeof(StaParticleEmitterParams) == 0x30, "StaParticleEmitterParams size mismatch");

typedef struct StaParticleSpawnShapeParams {
    StaVec4f basis_x;
    StaVec4f basis_y;
    StaVec4f basis_z;
    StaVec4f center_pos;
    StaVec4f box_min;
    StaVec4f box_max;
    f32 sphere_radius_min;
    f32 sphere_radius_max;
    f32 sphere_exp_min;
    f32 sphere_exp_max;
    f32 extra_scalar;
    u8 pad_74[0x0C];
} StaParticleSpawnShapeParams;
_Static_assert(sizeof(StaParticleSpawnShapeParams) == 0x80, "StaParticleSpawnShapeParams size mismatch");

typedef struct StaParticleSpawnZone {
    StaVec3f base_offset;
    f32 radius;
    StaVec3f span_dir;
    f32 span_scale;
} StaParticleSpawnZone;
_Static_assert(sizeof(StaParticleSpawnZone) == 0x20, "StaParticleSpawnZone size mismatch");

typedef struct StaParticleLayerDesc {
    u16 anim_frame_count;
    u8 pad_02[2];
    u8 shape_and_key_byte;
    u8 pad_05[2];
    u8 flags_07;
    u16 behavior_id;
    u8 pad_0a[6];
    u8 render_type;
    u8 pad_11;
    u8 uv_flags_12;
    u8 uv_flags_13;
    u8 pool_flags_14;
    u8 pad_15[0x0B];
    u16 cell_width;
    u16 cell_height;
    u16 uv_frame_count;
    u16 pad_26;
    u16 emitter_track_mask;
    u16 particle_track_mask;
    StaParticleScalarTrackDesc spawn_rate_track;
    StaParticleVecTrackDesc spawn_offset_track;
    StaParticleScalarTrackDesc lifetime_track;
    StaParticleVecTrackDesc emit_dir_track;
    StaParticleScalarTrackDesc speed_track;
    StaParticleScalarTrackDesc spread_exp_track;
    StaParticleScalarTrackDesc parent_inherit_track;
    StaParticleVecTrackDesc scale_track;
    StaParticleVecTrackDesc rot_axis_track;
    StaParticleScalarTrackDesc angular_vel_track;
    StaParticleVecTrackDesc color_rgb_track;
    StaParticleScalarTrackDesc alpha_track;
    StaParticleScalarTrackDesc drag_track;
    StaParticleScalarTrackDesc anim_speed_track;
    StaParticleVecTrackDesc vel_track;
    StaParticleVecTrackDesc aux_vec_track;
    StaParticleScalarTrackDesc attr_x_track;
    StaParticleScalarTrackDesc attr_y_track;
    StaParticleScalarTrackDesc attr_z_track;
    StaParticleScalarTrackDesc attr_w_track;
    u32 pad_104;
} StaParticleLayerDesc;
_Static_assert(sizeof(StaParticleLayerDesc) == 0x108, "StaParticleLayerDesc size mismatch");

typedef struct StaParticleShapeDesc {
    u8 pad_00[4];
    u8 spawn_shape_mode;
    u8 pad_05;
    u8 key_data_blocks;
    u8 pad_07[3];
    u16 track_mask;
    StaParticleVecTrackDesc basis_x_track;
    StaParticleVecTrackDesc basis_y_track;
    StaParticleVecTrackDesc basis_z_track;
    StaParticleVecTrackDesc center_pos_track;
    StaParticleVecTrackDesc box_min_track;
    StaParticleVecTrackDesc box_max_track;
    StaParticleScalarTrackDesc radius_min_track;
    StaParticleScalarTrackDesc radius_max_track;
    StaParticleScalarTrackDesc exp_min_track;
    StaParticleScalarTrackDesc exp_max_track;
    StaParticleScalarTrackDesc extra_scalar_track;
    u32 pad_94;
} StaParticleShapeDesc;
_Static_assert(sizeof(StaParticleShapeDesc) == 0x98, "StaParticleShapeDesc size mismatch");

typedef struct StaParticleSprite {
    StaVec4f pos;
    StaVec4f vel;
    StaVec4f accel;
    StaVec3f rot_axis;
    f32 angular_vel_rad;
    f32 color_r;
    f32 color_g;
    f32 color_b;
    f32 color_a;
    StaVec4f aux_vec;
    f32 custom_param_x;
    f32 custom_param_y;
    f32 custom_param_z;
    f32 custom_param_w;
    f32 scale_x;
    f32 scale_y;
    f32 scale_z;
    u32 pad_7c;
    f32 drag;
    f32 anim_speed;
    f32 remaining_life;
    f32 elapsed_time;
    u32 emitter_bank_addr;
    u16 layer_idx;
    u8 child_spawn_accum[8];
    u16 self_slot_idx;
    u16 parent_slot_idx;
    u16 pad_a2;
    f32 rot_angle_rad;
    u8 pad_a8[0x18];
    StaMat44 local_mat;
    StaVec4f aux_pos;
    s32 trigger_slot;
    u8 flags;
    u8 pad_tail[0x0B];
} StaParticleSprite;
_Static_assert(sizeof(StaParticleSprite) == 0x120, "StaParticleSprite size mismatch");
_Static_assert(offsetof(StaParticleSprite, rot_angle_rad) == 0xA4, "StaParticleSprite rot_angle_rad mismatch");
_Static_assert(offsetof(StaParticleSprite, local_mat) == 0xC0, "StaParticleSprite local_mat mismatch");
_Static_assert(offsetof(StaParticleSprite, aux_pos) == 0x100, "StaParticleSprite aux_pos mismatch");
_Static_assert(offsetof(StaParticleSprite, flags) == 0x114, "StaParticleSprite flags mismatch");

typedef struct StaParticleDrawSlot {
    StaVec3f pos;
    union {
        f32 angle_cos;
        u32 model_inst_addr;
    } draw_param;
    union {
        struct {
            f32 u0;
            f32 v0;
            f32 u1;
            f32 v1;
        } uv;
        struct {
            u32 aux_x;
            u32 aux_y;
            u32 aux_z;
            u32 aux_w;
        } raw;
    } uv_or_pad;
    union {
        struct {
            f32 half_w;
            f32 half_h;
        } sprite_size;
        struct {
            s16 scale_x;
            s16 scale_y;
            s16 scale_z;
            u16 pad_26;
        } model_scale;
    } extent;
    u32 rgba_packed;
    u8 flags_2c;
    u8 flags_2d;
    u8 flags_2e;
    u8 pad_2f;
} StaParticleDrawSlot;
_Static_assert(sizeof(StaParticleDrawSlot) == 0x30, "StaParticleDrawSlot size mismatch");

typedef struct StaParticleLayerState {
    u32 pad_00;
    f32 spawn_accum;
    u16 head_sprite_idx;
    u16 active_count;
    s8 child_layer_idx;
    s8 sibling_layer_idx;
    u16 pad_0e;
    u32 model_handle_addr;
    u8 pad_14[0x0C];
    StaParticleDrawSlot template_draw_slot;
    StaParticleEmitterParams base_params;
} StaParticleLayerState;
_Static_assert(sizeof(StaParticleLayerState) == 0x80, "StaParticleLayerState size mismatch");

typedef struct StaParticleEmitterBank {
    StaMat44 world_mat;
    u8 pad_40[0x110];
    StaParticleSpawnZone spawn_zone;
    u32 pad_170;
    f32 emitter_time;
    u32 pad_178;
    f32 alpha_scale;
    f32 size_scale;
    f32 spawn_rate_scale;
    u8 flags_188;
    u8 flags_189;
    u8 active_flag_18A;
    u8 pad_18b[5];
    StaParticleSpawnShapeParams base_shape;
    u32 desc_addrs[24];
    StaParticleLayerState layer_states[1];
} StaParticleEmitterBank;
_Static_assert(offsetof(StaParticleEmitterBank, spawn_zone) == 0x150, "StaParticleEmitterBank spawn_zone mismatch");
_Static_assert(offsetof(StaParticleEmitterBank, base_shape) == 0x190, "StaParticleEmitterBank base_shape mismatch");
_Static_assert(offsetof(StaParticleEmitterBank, desc_addrs) == 0x210, "StaParticleEmitterBank desc_addrs mismatch");
_Static_assert(offsetof(StaParticleEmitterBank, layer_states) == 0x270, "StaParticleEmitterBank layer_states mismatch");

typedef struct StaParticleModelHeapSummary {
    u8 pad_00[0x10];
    s32 free_instance_slots;
} StaParticleModelHeapSummary;
_Static_assert(offsetof(StaParticleModelHeapSummary, free_instance_slots) == 0x10, "StaParticleModelHeapSummary offset mismatch");

typedef struct StaParticleDmaCallTag {
    u32 dma_tag;
    u32 addr;
    u32 pad_08;
    u32 pad_0c;
} StaParticleDmaCallTag;
_Static_assert(sizeof(StaParticleDmaCallTag) == 0x10, "StaParticleDmaCallTag size mismatch");

typedef struct StaParticleLightFxRig {
    StaVec4f header_vec;
    StaMat44 light_dirs;
    StaMat44 light_colors;
} StaParticleLightFxRig;
_Static_assert(sizeof(StaParticleLightFxRig) == 0x90, "StaParticleLightFxRig size mismatch");

#endif /* STA_EFFECT_PARTICLE_EMIT_TYPES_DEFINED */

typedef struct StaSceneTextDrawDesc {
    f32 pos_x;
    f32 pos_y;
    u8 flags;
    u8 padding_09[3];
    s16 letter_spacing;
    u16 max_width;
    u16 char_count;
    u16 is_wide;
    f32 start_alpha;
    f32 alpha_scale;
    f32 alpha_step;
    f32 scale_x;
    f32 scale_y;
    void *text;
} StaSceneTextDrawDesc;

typedef union StaSceneFontRangeRef {
    u32 offset;
    StaFontAuxCodeRange *table;
} StaSceneFontRangeRef;

typedef union StaSceneFontGlyphRef {
    u32 offset;
    StaFontAuxGlyph *entries;
} StaSceneFontGlyphRef;

typedef struct StaSceneFontTable {
    u8 padding_head[0x10];
    u16 range_count;
    u16 padding_12;
    StaSceneFontRangeRef ranges;
    StaSceneFontGlyphRef glyphs;
} StaSceneFontTable;

typedef struct StaSceneGlyphQuad {
    StaTexEntry *tex_entry;
    f32 pos_x0;
    f32 pos_y0;
    f32 pos_x1;
    f32 pos_y1;
    s16 tex_u0;
    s16 tex_v0;
    s16 tex_u1;
    s16 tex_v1;
    u32 rgba;
} StaSceneGlyphQuad;

typedef struct StaSceneTexSlot {
    u32 slot_id;
    void *tex_entry;
    u64 tex_hash;
    u8 padding_tail[0x20];
} StaSceneTexSlot;

typedef struct StaSceneTexGroup {
    u32 tex_count;
    StaSceneTexSlot *slots;
} StaSceneTexGroup;

typedef struct StaSceneTexTable {
    StaSceneTexGroup groups[64];
} StaSceneTexTable;

typedef struct StaSceneAssetEntry {
    u32 tex_group_index;
    u8 padding_04[0x3C];
} StaSceneAssetEntry;

typedef struct StaSceneAssetGroup {
    u32 entry_count;
    StaSceneAssetEntry *entries;
    u32 padding_08[2];
} StaSceneAssetGroup;

typedef struct StaScenePackSectionHeader {
    u32 count;
    u32 padding_04[3];
} StaScenePackSectionHeader;

typedef struct StaSceneAssetChunkHandle {
    void *data;
} StaSceneAssetChunkHandle;

typedef struct StaSceneEntityLayout {
    StaSceneAssetGroup *asset_groups[16];
    StaSceneTexTable tex_table;
    void *raw_data;
    StaBatchChunk *chunk;
    u32 asset_group_count;
    u32 flags;
} StaSceneEntityLayout;

typedef struct StaSceneControlState {
    u32 mode;
    u32 input_buttons;
    u8 pending_mode;
    u8 reserved_09;
    u8 overlay_fade_active;
    u8 suspend_update;
    s8 sub_mode;
    u8 reserved_0d;
    u8 init_mode;
    u8 action_cue;
    void *arena_summary;
    u8 flags;
    u8 padding_15[3];
} StaSceneControlState;

typedef void (*StaSceneModeHandler)(StaSceneControlState *state);

_Static_assert(offsetof(StaSceneTextDrawDesc, flags) == 0x08, "StaSceneTextDrawDesc flags mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, letter_spacing) == 0x0C, "StaSceneTextDrawDesc letter_spacing mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, max_width) == 0x0E, "StaSceneTextDrawDesc max_width mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, char_count) == 0x10, "StaSceneTextDrawDesc char_count mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, is_wide) == 0x12, "StaSceneTextDrawDesc is_wide mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, start_alpha) == 0x14, "StaSceneTextDrawDesc start_alpha mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, alpha_scale) == 0x18, "StaSceneTextDrawDesc alpha_scale mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, alpha_step) == 0x1C, "StaSceneTextDrawDesc alpha_step mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, scale_x) == 0x20, "StaSceneTextDrawDesc scale_x mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, scale_y) == 0x24, "StaSceneTextDrawDesc scale_y mismatch");
_Static_assert(offsetof(StaSceneTextDrawDesc, text) == 0x28, "StaSceneTextDrawDesc text mismatch");
_Static_assert(offsetof(StaSceneFontTable, range_count) == 0x10, "StaSceneFontTable range_count mismatch");
_Static_assert(sizeof(StaSceneAssetEntry) == 0x40, "StaSceneAssetEntry size mismatch");
_Static_assert(sizeof(StaScenePackSectionHeader) == 0x10, "StaScenePackSectionHeader size mismatch");
_Static_assert(offsetof(StaSceneControlState, mode) == 0x00, "StaSceneControlState mode mismatch");
_Static_assert(offsetof(StaSceneControlState, input_buttons) == 0x04, "StaSceneControlState input_buttons mismatch");
_Static_assert(offsetof(StaSceneControlState, pending_mode) == 0x08, "StaSceneControlState pending_mode mismatch");
_Static_assert(offsetof(StaSceneControlState, overlay_fade_active) == 0x0A, "StaSceneControlState overlay_fade_active mismatch");
_Static_assert(offsetof(StaSceneControlState, suspend_update) == 0x0B, "StaSceneControlState suspend_update mismatch");
_Static_assert(offsetof(StaSceneControlState, sub_mode) == 0x0C, "StaSceneControlState sub_mode mismatch");
_Static_assert(offsetof(StaSceneControlState, init_mode) == 0x0E, "StaSceneControlState init_mode mismatch");
_Static_assert(offsetof(StaSceneControlState, action_cue) == 0x0F, "StaSceneControlState action_cue mismatch");
_Static_assert(offsetof(StaSceneControlState, arena_summary) == 0x10, "StaSceneControlState arena_summary mismatch");

typedef struct StaStagePresetParams {
    StaVec3f pos;
    f32 range_value;
    StaVec3f color;
    f32 params[7];
    u8 kind;
    s8 slot_id;
    u8 padding_tail[0x6];
} StaStagePresetParams;

typedef struct StaLightEnvSlot {
    StaVec4f rot0;
    StaVec4f rot1;
    StaVec4f rot2;
    StaVec4f rot3;
    StaVec4f color0;
    StaVec4f color1;
    u8 padding_60[0x20];
} StaLightEnvSlot;

typedef struct StaChannelTrackMeta {
    u8 padding_00[0x1C];
    u16 sub_id;
    u8 padding_1e[0x12];
} StaChannelTrackMeta;

typedef struct StaChannelTrackFlag {
    u32 padding_00;
    u8 flags;
    u8 padding_05[0x3];
} StaChannelTrackFlag;

typedef struct StaLightChannelSlot {
    u8 padding_00[0x50];
    u8 flags_50;
    u8 padding_51;
    u8 flags_52;
    u8 padding_53[0x2D];
} StaLightChannelSlot;

typedef struct StaLightChannelUnit {
    u32 unit_id;
    u8 padding_04[0x68];
    u16 track_meta_count;
    u8 padding_6e[0x6];
    u16 light_slot_count;
    u8 padding_76[0xBE];
    StaChannelTrackMeta *track_meta_slots;
    u8 padding_138[0xC];
    StaLightEnvSlot *light_slots;
    u8 padding_148[0x30];
    StaChannelTrackFlag *track_flag_slots;
    u32 padding_17c;
    StaLightChannelSlot *channel_slots;
    u8 padding_184[0x54];
    u8 active_flags;
    u8 padding_1d9[0x3];
} StaLightChannelUnit;

_Static_assert(sizeof(StaStagePresetParams) == 0x40, "StaStagePresetParams size mismatch");
_Static_assert(offsetof(StaStagePresetParams, range_value) == 0xC, "StaStagePresetParams range_value mismatch");
_Static_assert(offsetof(StaStagePresetParams, color) == 0x10, "StaStagePresetParams color mismatch");
_Static_assert(offsetof(StaStagePresetParams, params) == 0x1C, "StaStagePresetParams params mismatch");
_Static_assert(offsetof(StaStagePresetParams, kind) == 0x38, "StaStagePresetParams kind mismatch");
_Static_assert(offsetof(StaStagePresetParams, slot_id) == 0x39, "StaStagePresetParams slot_id mismatch");
_Static_assert(sizeof(StaLightEnvSlot) == 0x80, "StaLightEnvSlot size mismatch");
_Static_assert(offsetof(StaLightEnvSlot, rot1) == 0x10, "StaLightEnvSlot rot1 mismatch");
_Static_assert(offsetof(StaLightEnvSlot, rot3) == 0x30, "StaLightEnvSlot rot3 mismatch");
_Static_assert(offsetof(StaLightEnvSlot, color0) == 0x40, "StaLightEnvSlot color0 mismatch");
_Static_assert(offsetof(StaLightEnvSlot, color1) == 0x50, "StaLightEnvSlot color1 mismatch");
_Static_assert(sizeof(StaChannelTrackMeta) == 0x30, "StaChannelTrackMeta size mismatch");
_Static_assert(offsetof(StaChannelTrackMeta, sub_id) == 0x1C, "StaChannelTrackMeta sub_id mismatch");
_Static_assert(sizeof(StaChannelTrackFlag) == 0x8, "StaChannelTrackFlag size mismatch");
_Static_assert(offsetof(StaChannelTrackFlag, flags) == 0x4, "StaChannelTrackFlag flags mismatch");
_Static_assert(sizeof(StaLightChannelSlot) == 0x80, "StaLightChannelSlot size mismatch");
_Static_assert(offsetof(StaLightChannelSlot, flags_50) == 0x50, "StaLightChannelSlot flags_50 mismatch");
_Static_assert(offsetof(StaLightChannelSlot, flags_52) == 0x52, "StaLightChannelSlot flags_52 mismatch");
_Static_assert(offsetof(StaLightChannelUnit, track_meta_count) == 0x6C, "StaLightChannelUnit track_meta_count mismatch");
_Static_assert(offsetof(StaLightChannelUnit, light_slot_count) == 0x74, "StaLightChannelUnit light_slot_count mismatch");

typedef s32 (*StaMapGeomSlotPredicate)(void *anim_chan, u32 mesh_flags);

typedef struct StaMapStreamDataBlock {
    u8 *buffer;
} StaMapStreamDataBlock;

typedef struct StaMapModelHeader StaMapModelHeader;

typedef struct StaMapModelTriplePtr {
    const StaMapModelHeader *hdr;
} StaMapModelTriplePtr;

typedef struct StaMapSceneModelInst {
    const StaMapModelTriplePtr *triple;
    u8 padding_04[0x20];
    u8 render_flags_24;
    u8 padding_25[3];
} StaMapSceneModelInst;

typedef struct StaMapSceneRootLink {
    StaMapSceneModelInst *inst;
} StaMapSceneRootLink;

typedef struct StaMapSceneNodeSlot {
    StaMapSceneRootLink *root;
    u8 draw_flags;
    u8 padding_05[3];
} StaMapSceneNodeSlot;

typedef struct StaMapModelBoneDesc {
    u32 offset;
    u8 padding_04[0xC];
} StaMapModelBoneDesc;

typedef struct StaMapModelPartEntry {
    void *mesh_res;
    u32 reserved_04;
    void *coll_res;
    u8 padding_0c[0x44];
} StaMapModelPartEntry;

typedef struct StaMapModelSectionPtrs {
    const void *section_0;
    const void *section_1;
    const void *section_2;
    const StaMapModelPartEntry *section_3;
    const void *section_4;
    const void *section_5;
} StaMapModelSectionPtrs;

struct StaMapModelHeader {
    u8 padding_00[0x10];
    StaAnimBankHandle *anim_handle_10;
    u16 count_14;
    u16 count_16;
    u16 count_18;
    u16 part_count_1c;
    u8 padding_1e[0x22];
    u8 payload_40[1];
};

typedef struct StaMapModelHolder {
    const StaMapModelHeader *model_00;
} StaMapModelHolder;

typedef struct StaMapModelNode {
    const StaMapModelHolder *holder;
    u8 padding_04[0x2];
    u16 sub_count_06;
} StaMapModelNode;

typedef struct StaMapModelChainLink {
    const StaMapModelNode *node;
} StaMapModelChainLink;

typedef struct StaMapHeaderMeta {
    u8 padding_00[0xB6];
    u8 color_r_b6;
    u8 color_g_b7;
    u8 color_b_b8;
    u8 color_a_b9;
    u16 fov_scale_ba;
    u8 draw_opaque_bc;
    u8 padding_bd[3];
} StaMapHeaderMeta;

typedef struct StaMapGeomSlot {
    StaVec3f pos_00;
    s16 rot_x_0c;
    s16 rot_y_0e;
    s16 rot_z_10;
    u16 scale_x_12;
    u16 scale_y_14;
    u16 scale_z_16;
    s16 part_index_18;
    s16 group_idx_1a;
    u16 slot_key_1c;
    u8 padding_1e[2];
    u8 vis_bit_20;
    s8 light_idx_21;
    u8 padding_22[2];
    u8 area_id_24;
    s8 stage_slot_id_25;
    u8 padding_26[2];
    u8 flags_28;
    u8 padding_29[3];
    u32 mesh_flags_2c;
} StaMapGeomSlot;

typedef struct StaMapPortalEntry {
    u8 padding_00[0x18];
    u16 runtime_idx_18;
    u16 trigger_code_1a;
    u8 padding_1c[0x14];
} StaMapPortalEntry;

typedef struct StaMapPortalRuntime {
    u8 padding_00[0x12];
    u8 active_flag_12;
    u8 padding_13[0xB];
    u8 mode_flags_1e;
    u8 padding_1f[0x21];
} StaMapPortalRuntime;

typedef struct StaMapPortalState {
    u8 padding_00[0x40];
    StaMapModelChainLink *model_ref_40;
    u8 padding_44[0xC];
    u8 state_flags_50;
    u8 padding_51;
    u8 mask_flags_52;
    u8 padding_53[0xD];
    f32 scale_60;
    u8 padding_64[0xC];
    StaVec4f bounds_sphere_70;
} StaMapPortalState;

typedef struct StaMapEffectEntry {
    u8 padding_00[0x1C];
    u16 slot_id_1c;
    u8 padding_1e[0xA];
} StaMapEffectEntry;

typedef struct StaMapTrackEntry {
    u8 padding_00[0x20];
    u16 track_code_20;
    u8 padding_22[0xE];
} StaMapTrackEntry;

typedef struct StaMapTrackValue {
    u16 value;
    u16 padding_02;
} StaMapTrackValue;

typedef struct StaMapSubSlotEntry {
    u8 padding_00[0x1A];
    u16 sub_id_1a;
    u8 padding_1c[0x10];
} StaMapSubSlotEntry;

typedef struct StaMapSubSlotNode {
    StaSceneNode *node;
    u8 flags;
    u8 padding_05[3];
} StaMapSubSlotNode;

typedef struct StaMapEffectNodeSlot {
    void *node_ptr;
    u32 padding_04;
} StaMapEffectNodeSlot;

typedef struct StaMapAnimPoseEntry {
    StaMat44 local_mat;
    u8 padding_40[0x70];
    u8 bone_index_b0;
    u8 padding_b1;
    u8 part_index_b2;
    u8 padding_b3[0xD];
    StaMat44 world_mat;
    u8 padding_100[0x40];
} StaMapAnimPoseEntry;

typedef struct StaMapStageSlot {
    u8 padding_00[0x10];
    StaVec4f pos_10;
    StaVec4f color_20;
    u8 padding_30[0x10];
} StaMapStageSlot;

typedef struct StaMapPlayerPoseBlock {
    u8 padding_00[0x24];
    f32 yaw_24;
} StaMapPlayerPoseBlock;

typedef struct StaMapPlayerSheet {
    u8 padding_00[0x198];
    const StaMapPlayerPoseBlock *pose_ptr_198;
    u8 padding_19c[0x24];
    StaVec4f world_pos_1c0;
} StaMapPlayerSheet;

typedef struct StaMapEventCondParams {
    u32 kind;
    s32 param_a;
    s32 param_b;
    s32 param_c;
    StaVec4f delta_vec;
    f32 player_yaw_deg;
    f32 to_portal_deg;
    f32 portal_facing_deg;
    u32 confirm_pressed;
} StaMapEventCondParams;

typedef struct StaMapQueryHit {
    StaVec4f position;
    StaVec4f aux_vec;
    void *model_node_20;
    void *poly_24;
    u32 hit_aux_28;
    u32 hit_aux_2c;
    void *channel_unit_30;
    void *portal_entry_34;
    void *portal_state_38;
    s32 slot_idx_3c;
} StaMapQueryHit;

typedef struct StaMapGeomUnit {
    u32 unit_id;
    StaMapModelHeader *const *model_ref_04;
    u32 padding_08;
    StaFlagGrid **owner_unit_0c;
    StaVec4f anchor_pos_10;
    u32 timer_20;
    StaMapStreamDataBlock *data_block_24;
    u8 padding_28[0x44];
    u16 slot_count_6c;
    u16 portal_count_6e;
    u16 padding_70;
    u16 effect_count_72;
    u16 padding_74;
    u16 track_count_76;
    u16 sub_slot_count_78;
    u8 padding_7a[0xE];
    u16 drawn_slot_count_88;
    u16 reset_counter_8a;
    s16 state_8c;
    s16 override_8e;
    u8 padding_90[0x1C];
    const StaMapGeomSlot *active_slot_ptr_ac;
    const StaMapPortalEntry *active_portal_ptr_b0;
    u8 padding_b4[0x80];
    StaMapGeomSlot *slots_134;
    StaMapPortalEntry *portals_138;
    u32 padding_13c;
    StaMapEffectEntry *effects_140;
    u32 padding_144;
    StaMapTrackEntry *track_entries_148;
    u32 padding_14c;
    StaMapSubSlotEntry *sub_slots_150;
    u32 *vis_masks_154;
    StaMapHeaderMeta *meta_158;
    u8 padding_15c[0x14];
    StaMapPortalRuntime *portal_runtime_170;
    u32 padding_174;
    StaMapSceneNodeSlot *scene_refs_178;
    u32 padding_17c;
    StaMapPortalState *portal_states_180;
    StaMapEffectNodeSlot *effect_nodes_184;
    StaLightRig *light_rigs_188;
    StaMapTrackValue *track_values_18c;
    StaMapSubSlotNode *sub_slot_nodes_190;
    u8 padding_194[0x44];
    u8 active_flags_1d8;
    u8 padding_1d9[3];
} StaMapGeomUnit;

typedef struct StaMapStreamLoaderState {
    StaVec4f pending_pos;
    u8 padding_10[0x10];
    s32 target_area_id;
    s32 active_area_id;
    s32 force_reload;
    s16 loaded_flag;
    s16 lz_initialized;
    void *stream_slot;
    StaMapGeomUnit **channel_handle;
    u32 stream_size;
    u32 stream_offset;
} StaMapStreamLoaderState;

typedef struct StaMapStreamStatus {
    StaVec4f pending_pos;
    s32 active_area_id;
    u8 status_byte;
    u8 padding_15[3];
    void *channel_handle;
} StaMapStreamStatus;

_Static_assert(sizeof(StaMapModelBoneDesc) == 0x10, "StaMapModelBoneDesc size mismatch");
_Static_assert(offsetof(StaMapModelHeader, anim_handle_10) == 0x10, "StaMapModelHeader anim_handle_10 mismatch");
_Static_assert(sizeof(StaMapHeaderMeta) == 0xC0, "StaMapHeaderMeta size mismatch");
_Static_assert(offsetof(StaMapHeaderMeta, color_r_b6) == 0xB6, "StaMapHeaderMeta color_r_b6 mismatch");
_Static_assert(offsetof(StaMapHeaderMeta, fov_scale_ba) == 0xBA, "StaMapHeaderMeta fov_scale_ba mismatch");
_Static_assert(offsetof(StaMapHeaderMeta, draw_opaque_bc) == 0xBC, "StaMapHeaderMeta draw_opaque_bc mismatch");
_Static_assert(sizeof(StaMapGeomSlot) == 0x30, "StaMapGeomSlot size mismatch");
_Static_assert(offsetof(StaMapGeomSlot, rot_x_0c) == 0x0C, "StaMapGeomSlot rot_x_0c mismatch");
_Static_assert(offsetof(StaMapGeomSlot, part_index_18) == 0x18, "StaMapGeomSlot part_index_18 mismatch");
_Static_assert(offsetof(StaMapGeomSlot, slot_key_1c) == 0x1C, "StaMapGeomSlot slot_key_1c mismatch");
_Static_assert(offsetof(StaMapGeomSlot, vis_bit_20) == 0x20, "StaMapGeomSlot vis_bit_20 mismatch");
_Static_assert(offsetof(StaMapGeomSlot, flags_28) == 0x28, "StaMapGeomSlot flags_28 mismatch");
_Static_assert(offsetof(StaMapGeomSlot, mesh_flags_2c) == 0x2C, "StaMapGeomSlot mesh_flags_2c mismatch");
_Static_assert(sizeof(StaMapPortalEntry) == 0x30, "StaMapPortalEntry size mismatch");
_Static_assert(offsetof(StaMapPortalEntry, runtime_idx_18) == 0x18, "StaMapPortalEntry runtime_idx_18 mismatch");
_Static_assert(offsetof(StaMapPortalEntry, trigger_code_1a) == 0x1A, "StaMapPortalEntry trigger_code_1a mismatch");
_Static_assert(sizeof(StaMapPortalRuntime) == 0x40, "StaMapPortalRuntime size mismatch");
_Static_assert(offsetof(StaMapPortalRuntime, active_flag_12) == 0x12, "StaMapPortalRuntime active_flag_12 mismatch");
_Static_assert(offsetof(StaMapPortalRuntime, mode_flags_1e) == 0x1E, "StaMapPortalRuntime mode_flags_1e mismatch");
_Static_assert(offsetof(StaMapPortalState, model_ref_40) == 0x40, "StaMapPortalState model_ref_40 mismatch");
_Static_assert(sizeof(StaMapEffectEntry) == 0x28, "StaMapEffectEntry size mismatch");
_Static_assert(offsetof(StaMapEffectEntry, slot_id_1c) == 0x1C, "StaMapEffectEntry slot_id_1c mismatch");
_Static_assert(sizeof(StaMapTrackEntry) == 0x30, "StaMapTrackEntry size mismatch");
_Static_assert(offsetof(StaMapTrackEntry, track_code_20) == 0x20, "StaMapTrackEntry track_code_20 mismatch");
_Static_assert(sizeof(StaMapTrackValue) == 0x4, "StaMapTrackValue size mismatch");
_Static_assert(sizeof(StaMapSubSlotEntry) == 0x2C, "StaMapSubSlotEntry size mismatch");
_Static_assert(offsetof(StaMapSubSlotEntry, sub_id_1a) == 0x1A, "StaMapSubSlotEntry sub_id_1a mismatch");
_Static_assert(sizeof(StaMapAnimPoseEntry) == 0x140, "StaMapAnimPoseEntry size mismatch");
_Static_assert(offsetof(StaMapAnimPoseEntry, bone_index_b0) == 0xB0, "StaMapAnimPoseEntry bone_index_b0 mismatch");
_Static_assert(offsetof(StaMapAnimPoseEntry, part_index_b2) == 0xB2, "StaMapAnimPoseEntry part_index_b2 mismatch");
_Static_assert(offsetof(StaMapAnimPoseEntry, world_mat) == 0xC0, "StaMapAnimPoseEntry world_mat mismatch");
_Static_assert(sizeof(StaMapStageSlot) == 0x40, "StaMapStageSlot size mismatch");
_Static_assert(offsetof(StaMapStageSlot, pos_10) == 0x10, "StaMapStageSlot pos_10 mismatch");
_Static_assert(offsetof(StaMapStageSlot, color_20) == 0x20, "StaMapStageSlot color_20 mismatch");
_Static_assert(offsetof(StaMapPlayerPoseBlock, yaw_24) == 0x24, "StaMapPlayerPoseBlock yaw_24 mismatch");
_Static_assert(offsetof(StaMapPlayerSheet, pose_ptr_198) == 0x198, "StaMapPlayerSheet pose_ptr_198 mismatch");
_Static_assert(sizeof(StaMapEventCondParams) == 0x30, "StaMapEventCondParams size mismatch");
_Static_assert(offsetof(StaMapEventCondParams, delta_vec) == 0x10, "StaMapEventCondParams delta_vec mismatch");
_Static_assert(offsetof(StaMapEventCondParams, confirm_pressed) == 0x2C, "StaMapEventCondParams confirm_pressed mismatch");
_Static_assert(offsetof(StaMapQueryHit, model_node_20) == 0x20, "StaMapQueryHit model_node_20 mismatch");
_Static_assert(offsetof(StaMapStreamLoaderState, target_area_id) == 0x20, "StaMapStreamLoaderState target_area_id mismatch");
_Static_assert(offsetof(StaMapStreamLoaderState, active_area_id) == 0x24, "StaMapStreamLoaderState active_area_id mismatch");
_Static_assert(offsetof(StaMapStreamLoaderState, force_reload) == 0x28, "StaMapStreamLoaderState force_reload mismatch");
_Static_assert(offsetof(StaMapStreamLoaderState, loaded_flag) == 0x2C, "StaMapStreamLoaderState loaded_flag mismatch");
_Static_assert(offsetof(StaMapStreamLoaderState, lz_initialized) == 0x2E, "StaMapStreamLoaderState lz_initialized mismatch");
_Static_assert(offsetof(StaMapStreamLoaderState, stream_slot) == 0x30, "StaMapStreamLoaderState stream_slot mismatch");
_Static_assert(offsetof(StaMapStreamStatus, active_area_id) == 0x10, "StaMapStreamStatus active_area_id mismatch");
_Static_assert(offsetof(StaMapStreamStatus, status_byte) == 0x14, "StaMapStreamStatus status_byte mismatch");
_Static_assert(offsetof(StaMapStreamStatus, channel_handle) == 0x18, "StaMapStreamStatus channel_handle mismatch");

typedef struct StaObjectBehavior {
    StaVec4f pos;
    StaVec4f vel;
    u8 padding_20[0x10];
    StaVec4f rot_axis;
    u8 padding_40[0xC];
    f32 speed_scale;
    StaVec4f param_pos;
    f32 range_a;
    f32 range_b;
    f32 range_c;
    f32 range_d;
    u8 padding_70[0x18];
    f32 life_or_active;
    u32 padding_8c;
    u32 owner_ref;
    u16 slot_index;
    u8 padding_96[0x12];
    u16 target_equip_code;
    u8 target_fallback;
    u8 target_pad;
    u32 padding_ac;
    StaVec4f target_offset;
    StaMat44 local_mat;
    StaVec4f aux_pos;
    u32 padding_110;
    u8 flags;
    u8 padding_tail[0xB];
} StaObjectBehavior;

typedef struct StaObjectBehaviorSlotEntry {
    u8 padding_00[0x2A];
    u16 flags_2a;
    u8 padding_2c[0x80];
    f32 scale_ac;
} StaObjectBehaviorSlotEntry;

typedef struct StaObjectBehaviorOwner {
    u8 padding_00[0x20];
    StaVec4f aim_dir;
    StaVec4f anchor_pos;
    u8 padding_40[0x148];
    u8 state_flags_188;
    u8 padding_189[0x87];
    u32 slot_entry_refs[1];
} StaObjectBehaviorOwner;

typedef struct StaObjectBehaviorProfile {
    u8 padding_00[0x20];
    StaVec4f forward_vec;
    u8 padding_30[0x60];
    StaVec4f center_pos;
    u8 padding_a0[0x120];
    StaVec4f anchor_pos;
} StaObjectBehaviorProfile;

typedef void (*StaObjectBehaviorCallback)(StaObjectBehavior *obj);

typedef struct StaObjectBehaviorOps {
    StaObjectBehaviorCallback on_init;
    StaObjectBehaviorCallback on_step;
    StaObjectBehaviorCallback on_exit;
} StaObjectBehaviorOps;

_Static_assert(sizeof(StaObjectBehavior) == 0x120, "StaObjectBehavior size mismatch");
_Static_assert(offsetof(StaObjectBehavior, speed_scale) == 0x4C, "StaObjectBehavior speed_scale mismatch");
_Static_assert(offsetof(StaObjectBehavior, param_pos) == 0x50, "StaObjectBehavior param_pos mismatch");
_Static_assert(offsetof(StaObjectBehavior, range_a) == 0x60, "StaObjectBehavior range_a mismatch");
_Static_assert(offsetof(StaObjectBehavior, life_or_active) == 0x88, "StaObjectBehavior life_or_active mismatch");
_Static_assert(offsetof(StaObjectBehavior, owner_ref) == 0x90, "StaObjectBehavior owner_ref mismatch");
_Static_assert(offsetof(StaObjectBehavior, slot_index) == 0x94, "StaObjectBehavior slot_index mismatch");
_Static_assert(offsetof(StaObjectBehavior, target_equip_code) == 0xA8, "StaObjectBehavior target_equip_code mismatch");
_Static_assert(offsetof(StaObjectBehavior, target_fallback) == 0xAA, "StaObjectBehavior target_fallback mismatch");
_Static_assert(offsetof(StaObjectBehavior, target_offset) == 0xB0, "StaObjectBehavior target_offset mismatch");
_Static_assert(offsetof(StaObjectBehavior, local_mat) == 0xC0, "StaObjectBehavior local_mat mismatch");
_Static_assert(offsetof(StaObjectBehavior, aux_pos) == 0x100, "StaObjectBehavior aux_pos mismatch");
_Static_assert(offsetof(StaObjectBehavior, flags) == 0x114, "StaObjectBehavior flags mismatch");
_Static_assert(offsetof(StaObjectBehaviorSlotEntry, flags_2a) == 0x2A, "StaObjectBehaviorSlotEntry flags_2a mismatch");
_Static_assert(offsetof(StaObjectBehaviorSlotEntry, scale_ac) == 0xAC, "StaObjectBehaviorSlotEntry scale_ac mismatch");
_Static_assert(offsetof(StaObjectBehaviorOwner, aim_dir) == 0x20, "StaObjectBehaviorOwner aim_dir mismatch");
_Static_assert(offsetof(StaObjectBehaviorOwner, anchor_pos) == 0x30, "StaObjectBehaviorOwner anchor_pos mismatch");
_Static_assert(offsetof(StaObjectBehaviorOwner, state_flags_188) == 0x188, "StaObjectBehaviorOwner state_flags_188 mismatch");
_Static_assert(offsetof(StaObjectBehaviorOwner, slot_entry_refs) == 0x210, "StaObjectBehaviorOwner slot_entry_refs mismatch");
_Static_assert(offsetof(StaObjectBehaviorProfile, forward_vec) == 0x20, "StaObjectBehaviorProfile forward_vec mismatch");
_Static_assert(offsetof(StaObjectBehaviorProfile, center_pos) == 0x90, "StaObjectBehaviorProfile center_pos mismatch");
_Static_assert(offsetof(StaObjectBehaviorProfile, anchor_pos) == 0x1C0, "StaObjectBehaviorProfile anchor_pos mismatch");

#ifndef STA_MODEL_ANIM_PLAYER_TYPES_DEFINED
#define STA_MODEL_ANIM_PLAYER_TYPES_DEFINED

typedef struct StaAnimSeqEntry {
    u32 seq_offset;
    u16 track_start_idx;
    u16 pad_06;
} StaAnimSeqEntry;

typedef struct StaAnimHitBoxEntry {
    u32 hit_header_off;
    u32 hit_data_off;
    u32 hit_offsets[8];
    u32 box_header_off;
    u32 pad_2c;
    u32 box_offsets[8];
} StaAnimHitBoxEntry;

typedef struct StaAnimEffectEntry {
    u32 effect_offset;
    u16 layer_count;
    u16 target_id;
} StaAnimEffectEntry;

typedef struct StaAnimPoseNode {
    StaMat44 final_mat;
    StaMat44 alt_mat;
    StaMat44 anim_mat;
    StaMat44 blend_src_mat;
    u8 pad_100[0x10];
    f32 morph_weights[8];
    u8 pad_130;
    u8 parent_idx;
    u8 pad_132[2];
    f32 max_scale;
    u8 flags[8];
} StaAnimPoseNode;

typedef struct StaAnimInstHeader {
    void *model_handle;
    u16 slot_index;
    u16 bone_count;
    f32 cur_time;
    f32 prev_time;
    f32 rate;
    f32 blend_in;
    f32 blend_out;
    f32 blend_cur;
    s16 anim_id;
    u16 pad_22;
    u8 flags_24;
    u8 flags_25;
    u8 pad_26[0x0A];
    StaVec4f root_offset;
} StaAnimInstHeader;

_Static_assert(sizeof(StaAnimSeqEntry) == 0x8, "StaAnimSeqEntry size mismatch");
_Static_assert(sizeof(StaAnimHitBoxEntry) == 0x50, "StaAnimHitBoxEntry size mismatch");
_Static_assert(offsetof(StaAnimHitBoxEntry, box_header_off) == 0x28, "StaAnimHitBoxEntry box_header_off mismatch");
_Static_assert(offsetof(StaAnimHitBoxEntry, box_offsets) == 0x30, "StaAnimHitBoxEntry box_offsets mismatch");
_Static_assert(sizeof(StaAnimEffectEntry) == 0x8, "StaAnimEffectEntry size mismatch");
_Static_assert(sizeof(StaAnimPoseNode) == 0x140, "StaAnimPoseNode size mismatch");
_Static_assert(offsetof(StaAnimPoseNode, anim_mat) == 0x80, "StaAnimPoseNode anim_mat mismatch");
_Static_assert(offsetof(StaAnimPoseNode, blend_src_mat) == 0xC0, "StaAnimPoseNode blend_src_mat mismatch");
_Static_assert(offsetof(StaAnimPoseNode, morph_weights) == 0x110, "StaAnimPoseNode morph_weights mismatch");
_Static_assert(offsetof(StaAnimPoseNode, parent_idx) == 0x131, "StaAnimPoseNode parent_idx mismatch");
_Static_assert(offsetof(StaAnimPoseNode, max_scale) == 0x134, "StaAnimPoseNode max_scale mismatch");
_Static_assert(offsetof(StaAnimPoseNode, flags) == 0x138, "StaAnimPoseNode flags mismatch");
_Static_assert(sizeof(StaAnimInstHeader) == sizeof(StaModelInstHeader), "StaAnimInstHeader size mismatch");

#endif /* STA_MODEL_ANIM_PLAYER_TYPES_DEFINED */

typedef struct StaMovieGifQw {
    u32 w0;
    u32 w1;
    u32 w2;
    u32 w3;
} StaMovieGifQw;
_Static_assert(sizeof(StaMovieGifQw) == 0x10, "StaMovieGifQw size mismatch");

typedef struct StaMovieTimeStamp {
    s64 pts;
    s64 dts;
} StaMovieTimeStamp;
_Static_assert(sizeof(StaMovieTimeStamp) == 0x10, "StaMovieTimeStamp size mismatch");

typedef struct StaMovieCbTimeStamp {
    u32 type;
    u32 pad;
    s64 pts;
    s64 dts;
} StaMovieCbTimeStamp;
_Static_assert(sizeof(StaMovieCbTimeStamp) == 0x18, "StaMovieCbTimeStamp size mismatch");

typedef struct StaMovieViBufState {
    u8 *data;
    u32 tag_buf_addr;
    s32 n_frames;
    s32 read_idx;
    s32 dma_src_rem;
    s32 dma_n;
    s32 total_buf_bytes;
    u32 saved_madr;
    u32 saved_tadr;
    u32 saved_qwc;
    u32 saved_chcr;
    u32 paused_madr;
    u32 paused_tadr;
    u32 paused_chcr;
    u32 saved_ipu_bp;
    u32 saved_ipu_ctrl;
    s32 sema;
    s32 active_flag;
    u64 total_bytes;
    StaMovieViBufTag *tags;
    s32 tag_max;
    s32 tag_num;
    s32 tag_write_idx;
} StaMovieViBufState;
_Static_assert(sizeof(StaMovieViBufState) == sizeof(StaMovieViBuf), "StaMovieViBufState size mismatch");

typedef struct StaMovieVoBufState {
    u8 disp_env[0x28];
    u32 fbp_field0;
    u32 fbp_field1;
    s32 pos_x;
    s32 pos_y;
    s32 width;
    s32 height;
    s32 src_x;
    s32 src_y;
    u32 pad_48;
    u32 pad_4c;
} StaMovieVoBufState;
_Static_assert(sizeof(StaMovieVoBufState) == 0x50, "StaMovieVoBufState size mismatch");

typedef struct StaMovieAudioDecState {
    s32 state;
    u8 header_buf[0x28];
    s32 header_read_pos;
    u32 ee_buf_addr;
    s32 ee_buf_put;
    s32 ee_buf_count;
    s32 ee_buf_size;
    s32 total_bytes_fed;
    u32 iop_buf;
    s32 iop_buf_size;
    s32 iop_write_pos;
    s32 iop_phase;
    s32 total_bytes_sent;
    u32 iop_zero_buf;
    s32 pad_5c;
} StaMovieAudioDecState;
_Static_assert(sizeof(StaMovieAudioDecState) == 0x60, "StaMovieAudioDecState size mismatch");

typedef struct StaSifDmaDesc {
    u32 data;
    u32 addr;
    u32 size;
    u32 mode;
} StaSifDmaDesc;
_Static_assert(sizeof(StaSifDmaDesc) == 0x10, "StaSifDmaDesc size mismatch");

typedef struct StaSemaParamLocal {
    s32 count;
    s32 max_count;
    s32 init_count;
    s32 wait_threads;
    u32 attr;
    u32 option;
} StaSemaParamLocal;
_Static_assert(sizeof(StaSemaParamLocal) == 0x18, "StaSemaParamLocal size mismatch");

#ifndef STA_EFFECT_SHADER_FX_TYPES_DEFINED
#define STA_EFFECT_SHADER_FX_TYPES_DEFINED

typedef struct StaShaderFxPoolSummary {
    u8 raw_bytes[0x30];
} StaShaderFxPoolSummary;
_Static_assert(sizeof(StaShaderFxPoolSummary) == 0x30, "StaShaderFxPoolSummary size mismatch");

typedef struct StaShaderFxChunkHeader {
    u32 chunk_tag;
    u32 byte_size;
    u32 header_offset_packed;
    u16 padding_0c;
    u16 child_count;
    u8 padding_10[0x8];
    u32 effect_id;
    u32 payload_size;
} StaShaderFxChunkHeader;
_Static_assert(sizeof(StaShaderFxChunkHeader) == 0x20, "StaShaderFxChunkHeader size mismatch");
_Static_assert(offsetof(StaShaderFxChunkHeader, child_count) == 0x0E, "StaShaderFxChunkHeader child_count mismatch");
_Static_assert(offsetof(StaShaderFxChunkHeader, effect_id) == 0x18, "StaShaderFxChunkHeader effect_id mismatch");
_Static_assert(offsetof(StaShaderFxChunkHeader, payload_size) == 0x1C, "StaShaderFxChunkHeader payload_size mismatch");

typedef struct StaShaderFxModelHeader {
    StaVec4f *origin_position;
    u8 padding_04[0x1E];
    s16 ref_count;
} StaShaderFxModelHeader;
#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
_Static_assert(offsetof(StaShaderFxModelHeader, ref_count) == 0x22, "StaShaderFxModelHeader ref_count mismatch");
#endif

typedef struct StaShaderFxModelHandle {
    StaShaderFxModelHeader *header;
} StaShaderFxModelHandle;

typedef struct StaShaderFxShapeDesc {
    u16 frame_count;
    u8 padding_02[0xA];
    f32 basis_x_x;
    f32 basis_x_y;
    f32 basis_x_z;
    u8 padding_18[0x4];
    f32 basis_y_x;
    f32 basis_y_y;
    f32 basis_y_z;
    u8 padding_28[0x4];
    f32 basis_z_x;
    f32 basis_z_y;
    f32 basis_z_z;
    u8 padding_38[0x4];
    f32 center_x;
    f32 center_y;
    f32 center_z;
    u8 padding_48[0x4];
    f32 lower_x;
    f32 lower_y;
    f32 lower_z;
    u8 padding_58[0x4];
    f32 upper_x;
    f32 upper_y;
    f32 upper_z;
    u8 padding_68[0x4];
    f32 radius_lower;
    u8 padding_70[0x4];
    f32 radius_upper;
    u8 padding_78[0x14];
    f32 alpha_scale;
    u8 padding_90[0x4];
    u8 loop_flags;
    u8 padding_95[0x3];
} StaShaderFxShapeDesc;
_Static_assert(sizeof(StaShaderFxShapeDesc) == 0x98, "StaShaderFxShapeDesc size mismatch");
_Static_assert(offsetof(StaShaderFxShapeDesc, lower_x) == 0x4C, "StaShaderFxShapeDesc lower_x mismatch");
_Static_assert(offsetof(StaShaderFxShapeDesc, alpha_scale) == 0x8C, "StaShaderFxShapeDesc alpha_scale mismatch");
_Static_assert(offsetof(StaShaderFxShapeDesc, loop_flags) == 0x94, "StaShaderFxShapeDesc loop_flags mismatch");

typedef struct StaShaderFxLayerDesc {
    u16 frame_count;
    u8 padding_02[0x5];
    u8 flags_07;
    u16 behavior_id;
    u8 fade_flags;
    u8 padding_0b[0x5];
    u8 sub_flags_0;
    u8 sub_flags_1;
    u8 sub_flags_2;
    u8 sub_flags_3;
    u8 pool_flags;
    u8 padding_15[0x3];
    u64 tex_hash;
    u16 uv_u0;
    u16 uv_v0;
    u16 uv_u1;
    u16 uv_v1;
    u8 padding_28[0x4];
    f32 scalar_2c;
    u8 padding_30[0x4];
    f32 base_pos_x;
    f32 base_pos_y;
    f32 base_pos_z;
    u8 padding_40[0x4];
    f32 scalar_44;
    u8 padding_48[0x4];
    f32 base_rot_x;
    f32 base_rot_y;
    f32 base_rot_z;
    u8 padding_58[0x4];
    f32 scalar_5c;
    u8 padding_60[0x4];
    f32 scalar_64;
    u8 padding_68[0x4];
    f32 scalar_6c;
    u8 padding_70[0x4];
    f32 extent_w;
    f32 extent_h;
    f32 extent_d;
    u8 padding_80[0xC];
    f32 alpha_scale;
    u8 padding_90[0xC];
    f32 color_r;
    f32 color_g;
    f32 color_b;
    u8 padding_a8[0x4];
    f32 color_a;
    u8 padding_b0[0x58];
} StaShaderFxLayerDesc;
_Static_assert(sizeof(StaShaderFxLayerDesc) == 0x108, "StaShaderFxLayerDesc size mismatch");
_Static_assert(offsetof(StaShaderFxLayerDesc, sub_flags_0) == 0x10, "StaShaderFxLayerDesc sub_flags_0 mismatch");
_Static_assert(offsetof(StaShaderFxLayerDesc, tex_hash) == 0x18, "StaShaderFxLayerDesc tex_hash mismatch");
_Static_assert(offsetof(StaShaderFxLayerDesc, uv_u0) == 0x20, "StaShaderFxLayerDesc uv_u0 mismatch");
_Static_assert(offsetof(StaShaderFxLayerDesc, alpha_scale) == 0x8C, "StaShaderFxLayerDesc alpha_scale mismatch");
_Static_assert(offsetof(StaShaderFxLayerDesc, color_a) == 0xAC, "StaShaderFxLayerDesc color_a mismatch");

typedef struct StaShaderFxLayerState {
    u32 desc_offset;
    f32 spawn_accum;
    u16 head_sprite_index;
    u16 active_count;
    s8 child_layer_index;
    s8 sibling_layer_index;
    u16 padding_0e;
    void *model_handle;
    u8 padding_14[0x0C];
    StaParticleDrawSlot template_draw_slot;
    StaVec4f param_pos;
    StaVec3f param_rot;
    f32 param_extra;
    f32 param_scale_x;
    f32 param_scale_y;
    f32 param_scale_z;
    f32 param_scalar_7c;
} StaShaderFxLayerState;
#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
_Static_assert(sizeof(StaShaderFxLayerState) == 0x80, "StaShaderFxLayerState size mismatch");
_Static_assert(offsetof(StaShaderFxLayerState, head_sprite_index) == 0x08, "StaShaderFxLayerState head_sprite_index mismatch");
_Static_assert(offsetof(StaShaderFxLayerState, template_draw_slot) == 0x20, "StaShaderFxLayerState template_draw_slot mismatch");
_Static_assert(offsetof(StaShaderFxLayerState, param_pos) == 0x50, "StaShaderFxLayerState param_pos mismatch");
_Static_assert(offsetof(StaShaderFxLayerState, param_extra) == 0x6C, "StaShaderFxLayerState param_extra mismatch");
#endif

typedef struct StaShaderFxEmitterNode {
    StaMat44 world_matrix;
    u8 padding_40[0x110];
    u8 spawn_zone[0x20];
    void **desc_handle;
    f32 emitter_time;
    f32 base_scale;
    f32 alpha_scale;
    f32 size_scale;
    f32 spawn_rate_scale;
    u8 flags_lo;
    u8 flags_hi;
    u8 flags_extra;
    u8 padding_18b[0x5];
    StaVec4f shape_vecs[6];
    f32 radius_lower;
    f32 radius_upper;
    u8 padding_1f8[0x8];
    f32 saved_alpha_scale;
    u32 saved_word_204;
    u8 padding_208[0x8];
    void *layer_desc_ptrs[24];
    StaShaderFxLayerState layer_states[24];
    void **bank_handle;
    void *tex_bank;
    u32 sfxm_offset;
    u32 attr_offset;
    u8 aux_work[0x40];
    StaVec4f saved_position;
} StaShaderFxEmitterNode;
#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
_Static_assert(sizeof(StaShaderFxEmitterNode) == 0xED0, "StaShaderFxEmitterNode size mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, emitter_time) == 0x174, "StaShaderFxEmitterNode emitter_time mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, flags_lo) == 0x188, "StaShaderFxEmitterNode flags_lo mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, shape_vecs) == 0x190, "StaShaderFxEmitterNode shape_vecs mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, layer_desc_ptrs) == 0x210, "StaShaderFxEmitterNode layer_desc_ptrs mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, layer_states) == 0x270, "StaShaderFxEmitterNode layer_states mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, bank_handle) == 0xE70, "StaShaderFxEmitterNode bank_handle mismatch");
_Static_assert(offsetof(StaShaderFxEmitterNode, saved_position) == 0xEC0, "StaShaderFxEmitterNode saved_position mismatch");
#endif

typedef struct StaShaderFxAnimChanSlot {
    u8 padding_00[0xB0];
    u32 offset_word;
    u8 padding_b4[0x3C];
    StaVec4f probe_offset;
} StaShaderFxAnimChanSlot;
_Static_assert(sizeof(StaShaderFxAnimChanSlot) == 0x100, "StaShaderFxAnimChanSlot size mismatch");
_Static_assert(offsetof(StaShaderFxAnimChanSlot, offset_word) == 0xB0, "StaShaderFxAnimChanSlot offset_word mismatch");
_Static_assert(offsetof(StaShaderFxAnimChanSlot, probe_offset) == 0xF0, "StaShaderFxAnimChanSlot probe_offset mismatch");

typedef struct StaShaderFxAnimChanHeader {
    StaVec4f *origin_position_ptr;
    u16 padding_04;
    u16 sub_count;
    u8 padding_08[0x38];
} StaShaderFxAnimChanHeader;
#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
_Static_assert(sizeof(StaShaderFxAnimChanHeader) == 0x40, "StaShaderFxAnimChanHeader size mismatch");
_Static_assert(offsetof(StaShaderFxAnimChanHeader, sub_count) == 0x06, "StaShaderFxAnimChanHeader sub_count mismatch");
#endif

typedef struct StaShaderFxAnimChanRef {
    StaShaderFxAnimChanHeader *header;
    u8 *cursor;
} StaShaderFxAnimChanRef;

typedef struct StaShaderFxLightChannel {
    union {
        StaVec4f header_vec;
        struct {
            u32 header_tag;
            s32 voice_count;
            u32 reserved_08;
            u32 reserved_0c;
        } fields;
    } header;
    StaVec4f light_vecs[10];
    u32 table_offset;
    u8 padding_tail[0x0C];
} StaShaderFxLightChannel;
_Static_assert(sizeof(StaShaderFxLightChannel) == 0xC0, "StaShaderFxLightChannel size mismatch");
_Static_assert(offsetof(StaShaderFxLightChannel, table_offset) == 0xB0, "StaShaderFxLightChannel table_offset mismatch");

#endif /* STA_EFFECT_SHADER_FX_TYPES_DEFINED */

#ifndef STA_ENEMY_ACTOR_AI_COMBAT_TYPES_DEFINED
#define STA_ENEMY_ACTOR_AI_COMBAT_TYPES_DEFINED

typedef struct StaActorCombatPlayerPose {
    StaVec4f position;
    u8 padding_10[0x10];
    f32 rot_x;
    f32 rot_y;
    f32 rot_z;
} StaActorCombatPlayerPose;

typedef struct StaActorCombatPlayerSheet {
    u8 padding_00[0x60];
    StaMat44 view_mat;
    u8 padding_a0[0xF8];
    u32 pose_ref;
    u8 padding_19c[0x24];
    StaVec4f anchor_pos;
} StaActorCombatPlayerSheet;

typedef struct StaActorCombatProfile {
    u8 padding_00[0x90];
    StaVec4f shadow_pos;
    u8 padding_a0[0xEA];
    u8 env_flags;
    u8 padding_18b[0x1D];
    u32 bone_table_ref;
    u8 padding_1ac[0xCD4];
    StaMat44 env_hit_mat;
} StaActorCombatProfile;

typedef struct StaActorCombatBoundsMeta {
    u8 padding_00[0xA];
    u16 capsule_radius_a;
    u16 padding_0c;
    u16 capsule_radius_b;
} StaActorCombatBoundsMeta;

typedef struct StaActorCombatUnit {
    u16 unit_kind;
    u8 padding_02[0x7A];
    s32 part_count;
    u8 padding_80[0x430];
    u32 bounds_meta_ref;
    u32 part_def_refs[25];
    u32 profile_ref;
    u32 equip_slots_ref;
    u8 padding_520[0x1B0];
    u16 cur_action_id;
    u16 padding_6d2;
} StaActorCombatUnit;

typedef struct StaActorCombatPlayerUnit {
    u8 padding_00[0x518];
    u32 sheet_ref;
    u32 equip_slots_ref;
} StaActorCombatPlayerUnit;

typedef struct StaActorCombatSlotOffset {
    StaVec4f offset_vec;
    u8 padding_tail[0x70];
} StaActorCombatSlotOffset;

typedef struct StaActorCombatOwner {
    u8 padding_00[0x170];
    u32 unit_handle_slot_ref;
    u8 padding_174[0x14C];
    StaActorCombatSlotOffset slot_offsets[1];
} StaActorCombatOwner;

typedef struct StaActorCombatBehavior {
    StaVec4f actor_pos;
    u8 padding_10[0x40];
    StaVec4f param_pos;
    f32 range_a;
    f32 range_b;
    f32 range_c;
    f32 range_d;
    f32 padding_70;
    f32 dist_to_target;
    u8 padding_78[0x10];
    f32 life_or_active;
    u32 padding_8c;
    u32 owner_ref;
    u16 slot_index;
    u8 padding_96[0x12];
    u32 track_node_ref;
    u32 padding_ac;
    f32 pitch_offset;
    f32 yaw_offset;
    u8 padding_b8[0x8];
    StaMat44 local_mat;
    u8 padding_100[0x14];
    u8 flags;
    u8 padding_tail[0xB];
} StaActorCombatBehavior;

typedef struct StaActorCombatEnvDesc {
    u32 header_word;
    u32 env_flags;
    u32 padding_08[2];
    StaVec4f row_zero;
    StaVec4f row_one;
    StaVec4f row_two;
} StaActorCombatEnvDesc;

typedef struct StaActorCombatEnvHitBlock {
    StaVec4f row_zero;
    StaVec4f row_one;
    StaVec4f row_two;
    u32 env_flags;
    u32 padding_34[3];
} StaActorCombatEnvHitBlock;

_Static_assert(offsetof(StaActorCombatPlayerPose, rot_x) == 0x20, "StaActorCombatPlayerPose rot_x mismatch");
_Static_assert(offsetof(StaActorCombatPlayerPose, rot_y) == 0x24, "StaActorCombatPlayerPose rot_y mismatch");
_Static_assert(offsetof(StaActorCombatPlayerSheet, view_mat) == 0x60, "StaActorCombatPlayerSheet view_mat mismatch");
_Static_assert(offsetof(StaActorCombatPlayerSheet, pose_ref) == 0x198, "StaActorCombatPlayerSheet pose_ref mismatch");
_Static_assert(offsetof(StaActorCombatPlayerSheet, anchor_pos) == 0x1C0, "StaActorCombatPlayerSheet anchor_pos mismatch");
_Static_assert(offsetof(StaActorCombatProfile, shadow_pos) == 0x90, "StaActorCombatProfile shadow_pos mismatch");
_Static_assert(offsetof(StaActorCombatProfile, env_flags) == 0x18A, "StaActorCombatProfile env_flags mismatch");
_Static_assert(offsetof(StaActorCombatProfile, bone_table_ref) == 0x1A8, "StaActorCombatProfile bone_table_ref mismatch");
_Static_assert(offsetof(StaActorCombatProfile, env_hit_mat) == 0xE80, "StaActorCombatProfile env_hit_mat mismatch");
_Static_assert(offsetof(StaActorCombatBoundsMeta, capsule_radius_a) == 0xA, "StaActorCombatBoundsMeta capsule_radius_a mismatch");
_Static_assert(offsetof(StaActorCombatBoundsMeta, capsule_radius_b) == 0xE, "StaActorCombatBoundsMeta capsule_radius_b mismatch");
_Static_assert(offsetof(StaActorCombatUnit, part_count) == 0x7C, "StaActorCombatUnit part_count mismatch");
_Static_assert(offsetof(StaActorCombatUnit, bounds_meta_ref) == 0x4B0, "StaActorCombatUnit bounds_meta_ref mismatch");
_Static_assert(offsetof(StaActorCombatUnit, part_def_refs) == 0x4B4, "StaActorCombatUnit part_def_refs mismatch");
_Static_assert(offsetof(StaActorCombatUnit, profile_ref) == 0x518, "StaActorCombatUnit profile_ref mismatch");
_Static_assert(offsetof(StaActorCombatUnit, equip_slots_ref) == 0x51C, "StaActorCombatUnit equip_slots_ref mismatch");
_Static_assert(offsetof(StaActorCombatUnit, cur_action_id) == 0x6D0, "StaActorCombatUnit cur_action_id mismatch");
_Static_assert(offsetof(StaActorCombatPlayerUnit, sheet_ref) == 0x518, "StaActorCombatPlayerUnit sheet_ref mismatch");
_Static_assert(offsetof(StaActorCombatPlayerUnit, equip_slots_ref) == 0x51C, "StaActorCombatPlayerUnit equip_slots_ref mismatch");
_Static_assert(sizeof(StaActorCombatSlotOffset) == 0x80, "StaActorCombatSlotOffset size mismatch");
_Static_assert(offsetof(StaActorCombatOwner, unit_handle_slot_ref) == 0x170, "StaActorCombatOwner unit_handle_slot_ref mismatch");
_Static_assert(offsetof(StaActorCombatOwner, slot_offsets) == 0x2C0, "StaActorCombatOwner slot_offsets mismatch");
_Static_assert(sizeof(StaActorCombatBehavior) == sizeof(StaObjectBehavior), "StaActorCombatBehavior size mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, dist_to_target) == 0x74, "StaActorCombatBehavior dist_to_target mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, life_or_active) == 0x88, "StaActorCombatBehavior life_or_active mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, owner_ref) == 0x90, "StaActorCombatBehavior owner_ref mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, slot_index) == 0x94, "StaActorCombatBehavior slot_index mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, track_node_ref) == 0xA8, "StaActorCombatBehavior track_node_ref mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, pitch_offset) == 0xB0, "StaActorCombatBehavior pitch_offset mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, yaw_offset) == 0xB4, "StaActorCombatBehavior yaw_offset mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, local_mat) == 0xC0, "StaActorCombatBehavior local_mat mismatch");
_Static_assert(offsetof(StaActorCombatBehavior, flags) == 0x114, "StaActorCombatBehavior flags mismatch");
_Static_assert(sizeof(StaActorCombatEnvDesc) == 0x40, "StaActorCombatEnvDesc size mismatch");
_Static_assert(offsetof(StaActorCombatEnvDesc, env_flags) == 0x4, "StaActorCombatEnvDesc env_flags mismatch");
_Static_assert(offsetof(StaActorCombatEnvDesc, row_zero) == 0x10, "StaActorCombatEnvDesc row_zero mismatch");
_Static_assert(sizeof(StaActorCombatEnvHitBlock) == 0x40, "StaActorCombatEnvHitBlock size mismatch");
_Static_assert(offsetof(StaActorCombatEnvHitBlock, env_flags) == 0x30, "StaActorCombatEnvHitBlock env_flags mismatch");

#endif /* STA_ENEMY_ACTOR_AI_COMBAT_TYPES_DEFINED */

#ifndef STA_ENTITY_SCENE_REGISTRY_OPS_TYPES_DEFINED
#define STA_ENTITY_SCENE_REGISTRY_OPS_TYPES_DEFINED

typedef void (*StaSceneSaveConfirmCallback)(void);
typedef void (*StaSceneSaveUpdateCallback)(StaSceneControlState *state);

typedef struct StaSceneSaveMenuState {
    s32 slot_index;
    s32 status_mode;
    StaSceneSaveConfirmCallback on_confirm;
    StaSceneSaveUpdateCallback on_update;
    f32 scale;
    f32 offset_x;
    f32 offset_y;
    s32 fade_alpha;
    f32 extra_scalar;
} StaSceneSaveMenuState;

typedef struct StaSceneModeSubCounter {
    s16 sub_value;
    u8 padding_02[0x1A];
} StaSceneModeSubCounter;

typedef struct StaSceneSaveSlotSummary {
    s16 hp_current;
    s16 mp_current;
    s16 hp_max;
    s16 mp_max;
    u16 play_hours;
    u8 play_minutes;
    u8 play_seconds;
    u16 reserved_0c;
    u8 cleared_flag;
    u8 slot_status;
} StaSceneSaveSlotSummary;

typedef struct StaSceneSaveCardCache {
    u8 header_bytes[0x50];
    StaSceneSaveSlotSummary slots[10];
} StaSceneSaveCardCache;

typedef struct StaSceneAssetQuadInfo {
    StaVec4f screen_rect;
    StaVec4f uv_rect;
    f32 scale_x;
    f32 scale_y;
    void *tex_entry;
    u8 color_rgba[4];
    f32 quad_pos_x;
    f32 quad_pos_y;
    f32 badge_pos_x;
    f32 badge_pos_y;
} StaSceneAssetQuadInfo;

typedef struct StaSceneSaveSlotEntry {
    u32 tex_group_index;
    u8 padding_04[0x28];
    f32 offset_x;
    f32 offset_y;
    u8 padding_34[0x8];
    u8 tint_rgba[4];
} StaSceneSaveSlotEntry;

_Static_assert(offsetof(StaSceneSaveMenuState, status_mode) == 0x04, "StaSceneSaveMenuState status_mode mismatch");
_Static_assert(offsetof(StaSceneSaveMenuState, on_confirm) == 0x08, "StaSceneSaveMenuState on_confirm mismatch");
_Static_assert(sizeof(StaSceneModeSubCounter) == 0x1C, "StaSceneModeSubCounter size mismatch");
_Static_assert(sizeof(StaSceneSaveSlotSummary) == 0x10, "StaSceneSaveSlotSummary size mismatch");
_Static_assert(offsetof(StaSceneSaveSlotSummary, mp_max) == 0x06, "StaSceneSaveSlotSummary mp_max mismatch");
_Static_assert(offsetof(StaSceneSaveSlotSummary, play_hours) == 0x08, "StaSceneSaveSlotSummary play_hours mismatch");
_Static_assert(offsetof(StaSceneSaveSlotSummary, cleared_flag) == 0x0E, "StaSceneSaveSlotSummary cleared_flag mismatch");
_Static_assert(offsetof(StaSceneSaveSlotSummary, slot_status) == 0x0F, "StaSceneSaveSlotSummary slot_status mismatch");
_Static_assert(sizeof(StaSceneSaveCardCache) == 0xF0, "StaSceneSaveCardCache size mismatch");
_Static_assert(offsetof(StaSceneSaveCardCache, slots) == 0x50, "StaSceneSaveCardCache slots mismatch");
_Static_assert(offsetof(StaSceneAssetQuadInfo, uv_rect) == 0x10, "StaSceneAssetQuadInfo uv_rect mismatch");
_Static_assert(offsetof(StaSceneAssetQuadInfo, scale_x) == 0x20, "StaSceneAssetQuadInfo scale_x mismatch");
_Static_assert(offsetof(StaSceneAssetQuadInfo, tex_entry) == 0x28, "StaSceneAssetQuadInfo tex_entry mismatch");
_Static_assert(sizeof(StaSceneSaveSlotEntry) == 0x40, "StaSceneSaveSlotEntry size mismatch");
_Static_assert(offsetof(StaSceneSaveSlotEntry, offset_x) == 0x2C, "StaSceneSaveSlotEntry offset_x mismatch");
_Static_assert(offsetof(StaSceneSaveSlotEntry, offset_y) == 0x30, "StaSceneSaveSlotEntry offset_y mismatch");
_Static_assert(offsetof(StaSceneSaveSlotEntry, tint_rgba) == 0x3C, "StaSceneSaveSlotEntry tint_rgba mismatch");

#endif /* STA_ENTITY_SCENE_REGISTRY_OPS_TYPES_DEFINED */

#ifndef STA_GFX_PACKET_DMA_TYPES_DEFINED
#define STA_GFX_PACKET_DMA_TYPES_DEFINED

typedef struct StaGfxDmaSlot {
    u32 head_dma_tag;
    u32 head_next_addr;
    u32 head_pad_08;
    u32 head_pad_0c;
    u32 tail_pad_10;
    u32 tail_pad_14;
    u32 tail_slot_addr;
    u32 tail_next_addr;
} StaGfxDmaSlot;

typedef struct StaGfxDisplayPair {
    u8 draw_header_bytes[0x60];
    u64 frame_env_a;
    u8 pad_68[0x18];
    u64 scissor_env_a;
    u8 pad_88[0x08];
    u64 zbuf_env_a;
    u8 pad_98[0x68];
    u64 clear_zero_rgbaq;
    u8 pad_108[0x48];
    u64 frame_env_b;
    u8 pad_158[0x18];
    u64 scissor_env_b;
    u8 pad_178[0x08];
    u64 zbuf_env_b;
    u8 pad_188[0x68];
    u64 clear_one_rgbaq;
    u8 clear_one_tail[0x38];
} StaGfxDisplayPair;

typedef struct StaGfxTriScreenVertex {
    s32 screen_x;
    s32 screen_y;
    s32 screen_z;
    s32 vertex_pad_0c;
} StaGfxTriScreenVertex;

typedef struct StaGfxTriTexCoord {
    u32 coord_u;
    u32 coord_v;
    u32 coord_q;
    u32 coord_pad_0c;
} StaGfxTriTexCoord;

typedef struct StaGfxTrianglePacket {
    StaGfxTriScreenVertex screen_verts[3];
    u8 reserved_bytes_30[0x10];
    u32 prim_flags;
    u8 reserved_bytes_44[0x0C];
    StaGfxTriTexCoord tex_coords[3];
    u32 vertex_colors[3];
    u32 reserved_pad_8c;
} StaGfxTrianglePacket;

typedef struct StaStageRippleCell {
    s16 offset_x;
    s16 offset_y;
} StaStageRippleCell;

typedef struct StaStageRippleGrid {
    StaStageRippleCell rows[8][11];
} StaStageRippleGrid;

typedef struct StaStageEnvRippleBank {
    u8 env_reserved_00[0x130];
    StaVec4f anchor_pos;
    StaStageRippleGrid pos_grids[2];
    StaStageRippleGrid vel_grids[2];
} StaStageEnvRippleBank;

_Static_assert(sizeof(StaGfxDmaSlot) == 0x20, "StaGfxDmaSlot size mismatch");
_Static_assert(offsetof(StaGfxDmaSlot, tail_slot_addr) == 0x18, "StaGfxDmaSlot tail_slot_addr mismatch");
_Static_assert(sizeof(StaGfxDisplayPair) == 0x230, "StaGfxDisplayPair size mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, clear_zero_rgbaq) == 0x100, "StaGfxDisplayPair clear_zero_rgbaq mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, clear_one_rgbaq) == 0x1F0, "StaGfxDisplayPair clear_one_rgbaq mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, frame_env_a) == 0x60, "StaGfxDisplayPair frame_env_a mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, scissor_env_a) == 0x80, "StaGfxDisplayPair scissor_env_a mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, zbuf_env_a) == 0x90, "StaGfxDisplayPair zbuf_env_a mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, frame_env_b) == 0x150, "StaGfxDisplayPair frame_env_b mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, scissor_env_b) == 0x170, "StaGfxDisplayPair scissor_env_b mismatch");
_Static_assert(offsetof(StaGfxDisplayPair, zbuf_env_b) == 0x180, "StaGfxDisplayPair zbuf_env_b mismatch");
_Static_assert(sizeof(StaGfxTrianglePacket) == 0x90, "StaGfxTrianglePacket size mismatch");
_Static_assert(offsetof(StaGfxTrianglePacket, prim_flags) == 0x40, "StaGfxTrianglePacket prim_flags mismatch");
_Static_assert(offsetof(StaGfxTrianglePacket, tex_coords) == 0x50, "StaGfxTrianglePacket tex_coords mismatch");
_Static_assert(offsetof(StaGfxTrianglePacket, vertex_colors) == 0x80, "StaGfxTrianglePacket vertex_colors mismatch");
_Static_assert(sizeof(StaStageRippleGrid) == 0x160, "StaStageRippleGrid size mismatch");
_Static_assert(sizeof(StaStageEnvRippleBank) == 0x6C0, "StaStageEnvRippleBank size mismatch");
_Static_assert(offsetof(StaStageEnvRippleBank, anchor_pos) == 0x130, "StaStageEnvRippleBank anchor_pos mismatch");
_Static_assert(offsetof(StaStageEnvRippleBank, pos_grids) == 0x140, "StaStageEnvRippleBank pos_grids mismatch");
_Static_assert(offsetof(StaStageEnvRippleBank, vel_grids) == 0x400, "StaStageEnvRippleBank vel_grids mismatch");

#endif /* STA_GFX_PACKET_DMA_TYPES_DEFINED */

#ifndef STA_INPUT_PAD_HANDLER_TYPES_DEFINED
#define STA_INPUT_PAD_HANDLER_TYPES_DEFINED

typedef struct StaPadToggleItemEntry {
    u8 durability;
    u8 wear_accum;
    u8 item_count;
    u8 aux_charges;
} StaPadToggleItemEntry;

typedef struct StaPadToggleState {
    s16 max_hp;
    s16 max_mp;
    s16 cur_hp;
    s16 cur_mp;
    u8 pad_08[0x28];
    u32 status_active[7];
    u8 pad_4c[0x4];
    u32 status_inhibit[7];
    u8 pad_6c[0x4];
    u16 aux_timers[6];
    u8 pad_7c[0x4];
    s16 equip_slots[10];
    u8 hand_flags;
    u8 pad_95[0xB];
    StaPadToggleItemEntry item_entries[1024];
} StaPadToggleState;

typedef struct StaPadItemDefEntry {
    u8 pad_00[0x4];
    u16 weight;
    u8 pad_06[0x4];
    u16 category;
    u8 pad_0c[0x14];
    u16 kind_id;
    u8 param_ids[2];
    u8 param_values[2];
    u8 threshold_bytes[6];
    u8 pad_2c[0x4];
    u16 stat_weights[6];
    u8 pad_3c[0x2];
    u8 wear_step_cap;
    u8 gauge_cap;
    u16 special_active;
    u16 special_rate;
    u8 pad_44[0x4C];
} StaPadItemDefEntry;

typedef struct StaPadPlayerMotionState {
    u8 pad_00[0x374];
    f32 stamina_drain_timer;
    u8 pad_378[0x1C];
    s8 primary_gauge_max;
    s8 secondary_gauge_max;
    s8 primary_gauge_cur;
    s8 secondary_gauge_cur;
    s16 primary_gauge_tick;
    s16 secondary_gauge_tick;
    u8 active_weapon_kind;
    u8 pad_39d[0x5];
    u8 motion_status_flags;
    u8 pad_3a3[0x75];
    s16 current_weight;
    u16 max_weight;
    u8 pad_41c[0x2];
    s16 action_state_half;
    u8 pad_420[0x40];
    u16 base_stats[8];
    u16 total_defense_stats[6];
    f32 weapon_scale_word;
    s32 total_elem_resists[8];
    s32 armor_elem_resists[8];
} StaPadPlayerMotionState;

_Static_assert(sizeof(StaPadToggleItemEntry) == 0x4, "StaPadToggleItemEntry size mismatch");
_Static_assert(sizeof(StaPadToggleState) == 0x10A0, "StaPadToggleState size mismatch");
_Static_assert(offsetof(StaPadToggleState, status_active) == 0x30, "StaPadToggleState status_active mismatch");
_Static_assert(offsetof(StaPadToggleState, status_inhibit) == 0x50, "StaPadToggleState status_inhibit mismatch");
_Static_assert(offsetof(StaPadToggleState, aux_timers) == 0x70, "StaPadToggleState aux_timers mismatch");
_Static_assert(offsetof(StaPadToggleState, equip_slots) == 0x80, "StaPadToggleState equip_slots mismatch");
_Static_assert(offsetof(StaPadToggleState, hand_flags) == 0x94, "StaPadToggleState hand_flags mismatch");
_Static_assert(offsetof(StaPadToggleState, item_entries) == 0xA0, "StaPadToggleState item_entries mismatch");
_Static_assert(sizeof(StaPadItemDefEntry) == 0x90, "StaPadItemDefEntry size mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, weight) == 0x4, "StaPadItemDefEntry weight mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, category) == 0xA, "StaPadItemDefEntry category mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, kind_id) == 0x20, "StaPadItemDefEntry kind_id mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, param_ids) == 0x22, "StaPadItemDefEntry param_ids mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, threshold_bytes) == 0x26, "StaPadItemDefEntry threshold_bytes mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, stat_weights) == 0x30, "StaPadItemDefEntry stat_weights mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, wear_step_cap) == 0x3E, "StaPadItemDefEntry wear_step_cap mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, gauge_cap) == 0x3F, "StaPadItemDefEntry gauge_cap mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, special_active) == 0x40, "StaPadItemDefEntry special_active mismatch");
_Static_assert(offsetof(StaPadItemDefEntry, special_rate) == 0x42, "StaPadItemDefEntry special_rate mismatch");
_Static_assert(sizeof(StaPadPlayerMotionState) == 0x4C0, "StaPadPlayerMotionState size mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, stamina_drain_timer) == 0x374, "StaPadPlayerMotionState stamina_drain_timer mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, primary_gauge_max) == 0x394, "StaPadPlayerMotionState primary_gauge_max mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, active_weapon_kind) == 0x39C, "StaPadPlayerMotionState active_weapon_kind mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, motion_status_flags) == 0x3A2, "StaPadPlayerMotionState motion_status_flags mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, current_weight) == 0x418, "StaPadPlayerMotionState current_weight mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, max_weight) == 0x41A, "StaPadPlayerMotionState max_weight mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, action_state_half) == 0x41E, "StaPadPlayerMotionState action_state_half mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, base_stats) == 0x460, "StaPadPlayerMotionState base_stats mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, total_defense_stats) == 0x470, "StaPadPlayerMotionState total_defense_stats mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, weapon_scale_word) == 0x47C, "StaPadPlayerMotionState weapon_scale_word mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, total_elem_resists) == 0x480, "StaPadPlayerMotionState total_elem_resists mismatch");
_Static_assert(offsetof(StaPadPlayerMotionState, armor_elem_resists) == 0x4A0, "StaPadPlayerMotionState armor_elem_resists mismatch");

#endif /* STA_INPUT_PAD_HANDLER_TYPES_DEFINED */

#ifndef STA_MAP_PORTAL_GATE_TYPES_DEFINED
#define STA_MAP_PORTAL_GATE_TYPES_DEFINED

typedef struct StaPortalStageSlot {
    u8 padding_00[0x10];
    StaVec4f light_position;
    StaVec4f packed_color;
    u8 padding_30[0x10];
} StaPortalStageSlot;

typedef struct StaPortalModelSlot {
    void *mesh_resource;
    u32 clip_count;
    const u8 *clip_ids;
    u32 anim_offset;
} StaPortalModelSlot;

typedef struct StaPortalModelSlotRes {
    void *mesh_handle;
} StaPortalModelSlotRes;

typedef struct StaPortalAnimHeader {
    StaVec4f bounds_center;
    StaAnimBankHandle *anim_handle;
    u16 pose_count;
    u16 clip_count;
} StaPortalAnimHeader;

typedef struct StaPortalModelTriple {
    const StaPortalAnimHeader *anim_header;
} StaPortalModelTriple;

typedef struct StaPortalAnimInst {
    const StaPortalModelTriple *model_triple;
    u32 padding_04;
    u16 clip_slot_index;
    u16 bone_count;
    f32 current_time;
    f32 previous_time;
    f32 anim_rate;
    f32 blend_in;
    f32 blend_out;
    f32 blend_current;
    u8 flags_24;
    u8 flags_25;
    u8 padding_26[0x0A];
    StaVec4f root_offset;
} StaPortalAnimInst;

typedef struct StaPortalModelLink {
    StaPortalAnimInst *anim_inst;
} StaPortalModelLink;

typedef struct StaPortalGateEntry {
    StaVec3f origin_coords;
    s16 euler_x;
    s16 euler_y;
    s16 euler_z;
    u16 scale_x;
    u16 scale_y;
    u16 scale_z;
    u16 runtime_index;
    u16 trigger_code;
    u8 padding_1c[4];
    u8 vis_bit;
    s8 light_index;
    s8 stage_slot_id;
    u8 padding_23;
    u8 entry_flags_a;
    u8 entry_flags_b;
    u8 padding_26[2];
    s16 drop_item_id;
    u16 trigger_distance;
    u8 padding_2c[4];
} StaPortalGateEntry;

typedef struct StaPortalGateRuntime {
    u16 model_index;
    u8 pose_index;
    u8 padding_03;
    u16 gate_kind;
    u16 alt_runtime_index;
    u16 effect_id;
    u16 padding_0a;
    u16 maximum_angle_deg;
    u16 maximum_distance;
    u16 padding_10;
    u8 active_flags;
    u8 sub_flags;
    u16 damage_threshold;
    u8 damage_params[6];
    u32 mesh_flags;
    StaVec3f center_offset;
    f32 bounds_radius;
    u8 padding_30[0x10];
} StaPortalGateRuntime;

typedef struct StaPortalGateState {
    StaMat44 world_transform;
    StaPortalModelLink *model_link;
    StaPortalModelLink *alt_model_link;
    s32 sequence_id;
    u32 pose_count;
    u8 state_flags_a;
    u8 state_flags_b;
    u8 mask_flags;
    u8 state_flags_c;
    void *effect_node;
    f32 weight_value;
    f32 cooldown_timer;
    f32 model_scale;
    u8 padding_64[0x0C];
    StaVec4f bounds_sphere;
} StaPortalGateState;

typedef struct StaPortalChannelUnit {
    u32 unit_id;
    const StaPortalModelTriple *model_triple;
    u8 padding_08[0x08];
    StaVec4f anchor_position;
    u32 timer_ticks;
    void *data_block;
    u8 padding_28[0x46];
    u16 portal_count;
    u8 padding_70[0x10];
    u16 model_part_count;
    u8 padding_82[0x08];
    u16 reset_counter;
    u8 padding_8c[0x28];
    u8 event_anchor[0x84];
    StaPortalGateEntry *portals;
    u8 padding_13c[0x34];
    StaPortalGateRuntime *portal_runtimes;
    u8 padding_174[0x0C];
    StaPortalGateState *portal_states;
    u32 padding_184;
    StaLightRig *light_rigs;
    u8 padding_18c[0x08];
    StaPortalModelSlot *model_slots;
    u8 padding_198[0x40];
    u8 active_flags;
    u8 padding_1d9[3];
} StaPortalChannelUnit;

typedef struct StaPortalPoseSlot {
    u8 header_bytes[0x10];
    StaLightRig inline_light_rig;
    u8 padding_b0[0x10];
    StaMat44 world_mat;
    u8 padding_100[0x40];
} StaPortalPoseSlot;

typedef struct StaPortalPlayerPoseState {
    StaVec4f origin_position;
    u8 padding_10[0x10];
    f32 pitch_rad;
    f32 yaw_rad;
    f32 roll_rad;
} StaPortalPlayerPoseState;

typedef struct StaPortalPlayerMotion {
    u8 padding_00[0x18];
    const StaPortalPlayerPoseState *pose_state;
} StaPortalPlayerMotion;

typedef struct StaPortalPlacedItemNode {
    u8 padding_00[0x8C];
    void *channel_slot_handle;
    u8 padding_90[0x19];
    u8 flags_a9;
    u8 padding_aa[2];
    s16 portal_index;
    u8 padding_ae[2];
} StaPortalPlacedItemNode;

typedef struct StaPortalHudTexSlot {
    u64 tex0_reg;
} StaPortalHudTexSlot;

typedef struct StaPortalMotionSheet {
    u8 padding_00[0x448];
    StaPortalHudTexSlot *hud_tex_slots[3];
} StaPortalMotionSheet;

typedef struct StaPortalHudMarker {
    s32 timer_frames;
    s32 delay_frames;
    s32 duration_frames;
    f32 center_x;
    f32 center_y;
    f32 scale_x;
    f32 scale_y;
    s32 tex_span_u;
    s32 tex_span_v;
    s32 tex_slot_index;
    u8 color_red;
    u8 color_green;
    u8 color_blue;
    u8 color_alpha;
} StaPortalHudMarker;

typedef struct StaPortalAnimEventDesc {
    u8 padding_00[0x08];
    u16 event_kind;
} StaPortalAnimEventDesc;

typedef struct StaPortalUnitHeader {
    u16 unit_kind;
} StaPortalUnitHeader;

typedef struct StaPortalHitQuery {
    u8 padding_00[0x30];
    void *channel_unit;
    const void *portal_entry;
    const void *portal_state;
} StaPortalHitQuery;

_Static_assert(sizeof(StaPortalStageSlot) == 0x40, "StaPortalStageSlot size mismatch");
_Static_assert(offsetof(StaPortalStageSlot, light_position) == 0x10, "StaPortalStageSlot light_position mismatch");
_Static_assert(offsetof(StaPortalStageSlot, packed_color) == 0x20, "StaPortalStageSlot packed_color mismatch");
_Static_assert(sizeof(StaPortalGateEntry) == 0x30, "StaPortalGateEntry size mismatch");
_Static_assert(offsetof(StaPortalGateEntry, runtime_index) == 0x18, "StaPortalGateEntry runtime_index mismatch");
_Static_assert(offsetof(StaPortalGateEntry, vis_bit) == 0x20, "StaPortalGateEntry vis_bit mismatch");
_Static_assert(offsetof(StaPortalGateEntry, entry_flags_a) == 0x24, "StaPortalGateEntry entry_flags_a mismatch");
_Static_assert(offsetof(StaPortalGateEntry, drop_item_id) == 0x28, "StaPortalGateEntry drop_item_id mismatch");
_Static_assert(offsetof(StaPortalGateEntry, trigger_distance) == 0x2A, "StaPortalGateEntry trigger_distance mismatch");
_Static_assert(sizeof(StaPortalGateRuntime) == 0x40, "StaPortalGateRuntime size mismatch");
_Static_assert(offsetof(StaPortalGateRuntime, gate_kind) == 0x04, "StaPortalGateRuntime gate_kind mismatch");
_Static_assert(offsetof(StaPortalGateRuntime, maximum_distance) == 0x0E, "StaPortalGateRuntime maximum_distance mismatch");
_Static_assert(offsetof(StaPortalGateRuntime, active_flags) == 0x12, "StaPortalGateRuntime active_flags mismatch");
_Static_assert(offsetof(StaPortalGateRuntime, mesh_flags) == 0x1C, "StaPortalGateRuntime mesh_flags mismatch");
_Static_assert(offsetof(StaPortalGateRuntime, center_offset) == 0x20, "StaPortalGateRuntime center_offset mismatch");
_Static_assert(sizeof(StaPortalPoseSlot) == 0x140, "StaPortalPoseSlot size mismatch");
_Static_assert(offsetof(StaPortalPoseSlot, inline_light_rig) == 0x10, "StaPortalPoseSlot inline_light_rig mismatch");
_Static_assert(offsetof(StaPortalPoseSlot, world_mat) == 0xC0, "StaPortalPoseSlot world_mat mismatch");
_Static_assert(sizeof(StaPortalHudMarker) == 0x2C, "StaPortalHudMarker size mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaPortalModelSlot) == 0x10, "StaPortalModelSlot size mismatch");
_Static_assert(offsetof(StaPortalAnimHeader, anim_handle) == 0x10, "StaPortalAnimHeader anim_handle mismatch");
_Static_assert(offsetof(StaPortalAnimHeader, pose_count) == 0x14, "StaPortalAnimHeader pose_count mismatch");
_Static_assert(offsetof(StaPortalAnimHeader, clip_count) == 0x16, "StaPortalAnimHeader clip_count mismatch");
_Static_assert(sizeof(StaPortalAnimInst) == 0x40, "StaPortalAnimInst size mismatch");
_Static_assert(offsetof(StaPortalAnimInst, current_time) == 0x0C, "StaPortalAnimInst current_time mismatch");
_Static_assert(offsetof(StaPortalAnimInst, blend_current) == 0x20, "StaPortalAnimInst blend_current mismatch");
_Static_assert(offsetof(StaPortalAnimInst, flags_24) == 0x24, "StaPortalAnimInst flags_24 mismatch");
_Static_assert(offsetof(StaPortalAnimInst, root_offset) == 0x30, "StaPortalAnimInst root_offset mismatch");
_Static_assert(sizeof(StaPortalGateState) == 0x80, "StaPortalGateState size mismatch");
_Static_assert(offsetof(StaPortalGateState, model_link) == 0x40, "StaPortalGateState model_link mismatch");
_Static_assert(offsetof(StaPortalGateState, state_flags_a) == 0x50, "StaPortalGateState state_flags_a mismatch");
_Static_assert(offsetof(StaPortalGateState, effect_node) == 0x54, "StaPortalGateState effect_node mismatch");
_Static_assert(offsetof(StaPortalGateState, bounds_sphere) == 0x70, "StaPortalGateState bounds_sphere mismatch");
_Static_assert(sizeof(StaPortalChannelUnit) == 0x1DC, "StaPortalChannelUnit size mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, portal_count) == 0x6E, "StaPortalChannelUnit portal_count mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, event_anchor) == 0xB4, "StaPortalChannelUnit event_anchor mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, portals) == 0x138, "StaPortalChannelUnit portals mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, portal_runtimes) == 0x170, "StaPortalChannelUnit portal_runtimes mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, portal_states) == 0x180, "StaPortalChannelUnit portal_states mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, light_rigs) == 0x188, "StaPortalChannelUnit light_rigs mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, model_slots) == 0x194, "StaPortalChannelUnit model_slots mismatch");
_Static_assert(offsetof(StaPortalChannelUnit, active_flags) == 0x1D8, "StaPortalChannelUnit active_flags mismatch");
_Static_assert(offsetof(StaPortalPlacedItemNode, channel_slot_handle) == 0x8C, "StaPortalPlacedItemNode channel_slot_handle mismatch");
_Static_assert(offsetof(StaPortalPlacedItemNode, flags_a9) == 0xA9, "StaPortalPlacedItemNode flags_a9 mismatch");
_Static_assert(offsetof(StaPortalPlacedItemNode, portal_index) == 0xAC, "StaPortalPlacedItemNode portal_index mismatch");
_Static_assert(offsetof(StaPortalMotionSheet, hud_tex_slots) == 0x448, "StaPortalMotionSheet hud_tex_slots mismatch");
_Static_assert(offsetof(StaPortalHitQuery, channel_unit) == 0x30, "StaPortalHitQuery channel_unit mismatch");
#endif

#endif /* STA_MAP_PORTAL_GATE_TYPES_DEFINED */

#ifndef STA_MAP_OBJECT_BEHAVIOR_OPS_TYPES_DEFINED
#define STA_MAP_OBJECT_BEHAVIOR_OPS_TYPES_DEFINED

typedef struct StaStreamQueueFileSlot {
    StaStreamQueueSlot base_slot;
    void *file_handle;
    u32 file_info[5];
    u32 open_frame;
} StaStreamQueueFileSlot;

typedef struct StaObjCollisionBone {
    u32 part_offset;
    u32 tri_base_offset;
    u32 layer_bound_offset;
    u32 reserved_0c;
    u32 layer_prim_offsets[8];
    u32 layer_aabb_offsets[8];
} StaObjCollisionBone;

typedef struct StaObjAabbPair {
    StaVec4f bounds_min;
    StaVec4f bounds_max;
} StaObjAabbPair;

typedef struct StaObjLayerBoundsHeader {
    StaObjAabbPair total_bounds;
    StaObjAabbPair layer_bounds[8];
} StaObjLayerBoundsHeader;

typedef struct StaObjTriStripBlock {
    StaVec3f vertex_zero;
    u8 surface_flags;
    u8 reserved_0d[3];
    StaVec3f vertex_one;
    u32 reserved_1c;
    StaMeshTriHeader strip_tris[1];
} StaObjTriStripBlock;

_Static_assert(offsetof(StaStreamQueueFileSlot, base_slot) == 0x0, "StaStreamQueueFileSlot base_slot mismatch");
_Static_assert(sizeof(StaObjCollisionBone) == 0x50, "StaObjCollisionBone size mismatch");
_Static_assert(offsetof(StaObjCollisionBone, layer_bound_offset) == 0x8, "StaObjCollisionBone layer_bound_offset mismatch");
_Static_assert(offsetof(StaObjCollisionBone, layer_prim_offsets) == 0x10, "StaObjCollisionBone layer_prim_offsets mismatch");
_Static_assert(offsetof(StaObjCollisionBone, layer_aabb_offsets) == 0x30, "StaObjCollisionBone layer_aabb_offsets mismatch");
_Static_assert(sizeof(StaObjAabbPair) == 0x20, "StaObjAabbPair size mismatch");
_Static_assert(offsetof(StaObjAabbPair, bounds_max) == 0x10, "StaObjAabbPair bounds_max mismatch");
_Static_assert(offsetof(StaObjLayerBoundsHeader, layer_bounds) == 0x20, "StaObjLayerBoundsHeader layer_bounds mismatch");
_Static_assert(offsetof(StaObjTriStripBlock, surface_flags) == 0xC, "StaObjTriStripBlock surface_flags mismatch");
_Static_assert(offsetof(StaObjTriStripBlock, vertex_one) == 0x10, "StaObjTriStripBlock vertex_one mismatch");
_Static_assert(offsetof(StaObjTriStripBlock, strip_tris) == 0x20, "StaObjTriStripBlock strip_tris mismatch");

#endif /* STA_MAP_OBJECT_BEHAVIOR_OPS_TYPES_DEFINED */

#ifndef STA_SOUND_RING_MIXER_OPS_TYPES_DEFINED
#define STA_SOUND_RING_MIXER_OPS_TYPES_DEFINED

typedef struct StaRingOpsUnitAuxSlot {
    u8 padding_00[0x1C];
    u16 sub_id;
    u8 padding_1e[0x3];
    u8 slot_mode;
    u8 padding_22[0xE];
} StaRingOpsUnitAuxSlot;

typedef struct StaRingOpsUnitTrackSlot {
    u8 padding_00[0x1A];
    u16 track_code;
    u8 padding_1c[0x10];
} StaRingOpsUnitTrackSlot;

typedef struct StaRingOpsTrackMountRef {
    void *target_obj;
    u32 reserved_tag;
} StaRingOpsTrackMountRef;

typedef struct StaRingOpsChannelUnit {
    u32 unit_id;
    u8 padding_04[0x68];
    u16 sub_slot_count;
    u8 padding_6e[0xA];
    u16 track_count;
    u8 padding_7a[0xBA];
    StaRingOpsUnitAuxSlot *sub_slots;
    u8 padding_138[0x18];
    StaRingOpsUnitTrackSlot *track_slots;
    u8 padding_154[0x24];
    void *aux_slots;
    u8 padding_17c[0x4];
    StaSoundUnitChannelSlot *channel_slots;
    u8 padding_184[0xC];
    StaRingOpsTrackMountRef *track_mounts;
    u8 padding_194[0x44];
    u8 active_flags;
    u8 padding_1d9[0x3];
} StaRingOpsChannelUnit;

typedef struct StaRingOpsOverlaySprite {
    u32 matrix_index;
    u32 sprite_key_id;
    u8 padding_08[0x24];
    f32 pos_x;
    f32 pos_y;
    u8 padding_34[0x8];
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} StaRingOpsOverlaySprite;

typedef struct StaRingOpsOverlayLayer {
    u32 sprite_count;
    StaRingOpsOverlaySprite *sprite_items;
} StaRingOpsOverlayLayer;

typedef struct StaRingOpsBodySlot {
    u8 raw_bytes[0x8];
} StaRingOpsBodySlot;

typedef struct StaRingOpsKeyframe {
    f32 time_sec;
    u32 key_id;
} StaRingOpsKeyframe;

typedef struct StaRingOpsEvalCursor {
    s32 slot_id;
    u32 selected_key_id;
    u32 active_flag;
} StaRingOpsEvalCursor;

typedef struct StaRingOpsChannelTarget {
    s32 scene_slot_index;
    s32 layer_index;
    u32 sprite_entry_index;
    const StaRingOpsKeyframe *keyframes;
    u32 keyframe_count;
    f32 current_time;
    StaRingOpsEvalCursor *eval_cursor;
    void (*draw_callback)(void *, u32, u32, void *);
} StaRingOpsChannelTarget;

typedef struct StaRingOpsChannelDesc {
    const u32 *slot_ids;
    s32 slot_count;
    f32 start_time;
    u32 (*map_active_fn)(u32);
    u32 (*get_sprite_fn)(u32);
    void (*step_fn)(s32);
    void (*eval_time_fn)(s32, void *, const void *);
    u32 reserved_tag;
} StaRingOpsChannelDesc;

typedef struct StaRingOpsChannel {
    StaRingOpsChannelTarget target;
    StaRingOpsChannelDesc desc;
    f32 current_time;
    f32 rate_step;
    u8 control_flags;
    u8 padding_tail[0x3];
} StaRingOpsChannel;

typedef struct StaRingOpsBatchChunk {
    void *buffer_ptr;
    u32 reserved_tag;
    u32 byte_size;
    u8 padding_mid[0x8];
    u8 status_flags;
    u8 padding_tail[0x3];
} StaRingOpsBatchChunk;

typedef struct StaRingOpsBatchSummary {
    StaBatchSummary summary;
    u8 extra_storage[0x18];
} StaRingOpsBatchSummary;

_Static_assert(sizeof(StaRingOpsUnitAuxSlot) == 0x30, "StaRingOpsUnitAuxSlot size mismatch");
_Static_assert(offsetof(StaRingOpsUnitAuxSlot, sub_id) == 0x1C, "StaRingOpsUnitAuxSlot sub_id mismatch");
_Static_assert(offsetof(StaRingOpsUnitAuxSlot, slot_mode) == 0x21, "StaRingOpsUnitAuxSlot slot_mode mismatch");
_Static_assert(sizeof(StaRingOpsUnitTrackSlot) == 0x2C, "StaRingOpsUnitTrackSlot size mismatch");
_Static_assert(offsetof(StaRingOpsUnitTrackSlot, track_code) == 0x1A, "StaRingOpsUnitTrackSlot track_code mismatch");
_Static_assert(sizeof(StaRingOpsOverlaySprite) == 0x40, "StaRingOpsOverlaySprite size mismatch");
_Static_assert(offsetof(StaRingOpsOverlaySprite, pos_x) == 0x2C, "StaRingOpsOverlaySprite pos_x mismatch");
_Static_assert(offsetof(StaRingOpsOverlaySprite, red) == 0x3C, "StaRingOpsOverlaySprite red mismatch");
_Static_assert(sizeof(StaRingOpsBodySlot) == 0x8, "StaRingOpsBodySlot size mismatch");
_Static_assert(sizeof(StaRingOpsKeyframe) == 0x8, "StaRingOpsKeyframe size mismatch");
_Static_assert(sizeof(StaRingOpsEvalCursor) == 0xC, "StaRingOpsEvalCursor size mismatch");
_Static_assert(sizeof(StaRingOpsBatchSummary) == 0x30, "StaRingOpsBatchSummary size mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(offsetof(StaRingOpsChannelUnit, sub_slots) == 0x134, "StaRingOpsChannelUnit sub_slots mismatch");
_Static_assert(offsetof(StaRingOpsChannelUnit, track_slots) == 0x150, "StaRingOpsChannelUnit track_slots mismatch");
_Static_assert(offsetof(StaRingOpsChannelUnit, aux_slots) == 0x178, "StaRingOpsChannelUnit aux_slots mismatch");
_Static_assert(offsetof(StaRingOpsChannelUnit, channel_slots) == 0x180, "StaRingOpsChannelUnit channel_slots mismatch");
_Static_assert(offsetof(StaRingOpsChannelUnit, track_mounts) == 0x190, "StaRingOpsChannelUnit track_mounts mismatch");
_Static_assert(offsetof(StaRingOpsChannelUnit, active_flags) == 0x1D8, "StaRingOpsChannelUnit active_flags mismatch");
_Static_assert(sizeof(StaRingOpsChannelTarget) == 0x20, "StaRingOpsChannelTarget size mismatch");
_Static_assert(sizeof(StaRingOpsChannelDesc) == 0x20, "StaRingOpsChannelDesc size mismatch");
_Static_assert(sizeof(StaRingOpsChannel) == sizeof(StaRingChannel), "StaRingOpsChannel size mismatch");
_Static_assert(offsetof(StaRingOpsChannel, current_time) == 0x40, "StaRingOpsChannel current_time mismatch");
_Static_assert(offsetof(StaRingOpsChannel, control_flags) == 0x48, "StaRingOpsChannel control_flags mismatch");
#endif

#endif /* STA_SOUND_RING_MIXER_OPS_TYPES_DEFINED */

#ifndef STA_ENEMY_ACTOR_MOTION_TYPES_DEFINED
#define STA_ENEMY_ACTOR_MOTION_TYPES_DEFINED

typedef struct StaActorMotionBehavior {
    StaVec4f actor_pos;
    StaVec4f velocity;
    u8 padding_20[0x2C];
    f32 speed_scale;
    StaVec4f param_pos;
    f32 range_first;
    f32 range_second;
    f32 range_third;
    f32 range_fourth;
    StaVec4f scale_vec;
    u8 padding_80[0x8];
    f32 life_or_active;
    f32 step_timer;
    u32 owner_ref;
    u16 slot_index;
    u8 padding_96[0x12];
    u32 state_word;
    u32 padding_ac;
    StaVec4f motion_vec;
    StaMat44 local_mat;
    StaVec4f aux_pos;
    u32 padding_110;
    u8 flags;
    u8 padding_tail[0xB];
} StaActorMotionBehavior;

typedef struct StaActorMotionSlotTrackHeader {
    u16 duration_frames;
    u16 padding_02;
    u8 count_alpha;
    u8 count_beta;
    u8 count_gamma;
    u8 track_flags;
    u8 padding_08[0x6C];
    u8 track_desc[4];
    f32 start_y;
    u8 padding_7c[0x8C];
    u8 payload_base[4];
} StaActorMotionSlotTrackHeader;

typedef struct StaActorMotionBoundsMeta {
    u8 padding_00[0x4];
    u16 bound_scale_raw;
    u8 padding_06[0x2];
} StaActorMotionBoundsMeta;

_Static_assert(sizeof(StaActorMotionBehavior) == 0x120, "StaActorMotionBehavior size mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, velocity) == 0x10, "StaActorMotionBehavior velocity mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, speed_scale) == 0x4C, "StaActorMotionBehavior speed_scale mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, param_pos) == 0x50, "StaActorMotionBehavior param_pos mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, range_first) == 0x60, "StaActorMotionBehavior range_first mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, scale_vec) == 0x70, "StaActorMotionBehavior scale_vec mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, life_or_active) == 0x88, "StaActorMotionBehavior life_or_active mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, step_timer) == 0x8C, "StaActorMotionBehavior step_timer mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, owner_ref) == 0x90, "StaActorMotionBehavior owner_ref mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, slot_index) == 0x94, "StaActorMotionBehavior slot_index mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, state_word) == 0xA8, "StaActorMotionBehavior state_word mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, motion_vec) == 0xB0, "StaActorMotionBehavior motion_vec mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, local_mat) == 0xC0, "StaActorMotionBehavior local_mat mismatch");
_Static_assert(offsetof(StaActorMotionBehavior, flags) == 0x114, "StaActorMotionBehavior flags mismatch");
_Static_assert(offsetof(StaActorMotionSlotTrackHeader, track_flags) == 0x7, "StaActorMotionSlotTrackHeader track_flags mismatch");
_Static_assert(offsetof(StaActorMotionSlotTrackHeader, track_desc) == 0x74, "StaActorMotionSlotTrackHeader track_desc mismatch");
_Static_assert(offsetof(StaActorMotionSlotTrackHeader, start_y) == 0x78, "StaActorMotionSlotTrackHeader start_y mismatch");
_Static_assert(offsetof(StaActorMotionSlotTrackHeader, payload_base) == 0x108, "StaActorMotionSlotTrackHeader payload_base mismatch");
_Static_assert(offsetof(StaActorMotionBoundsMeta, bound_scale_raw) == 0x4, "StaActorMotionBoundsMeta bound_scale_raw mismatch");

#endif /* STA_ENEMY_ACTOR_MOTION_TYPES_DEFINED */

#ifndef STA_MAP_STREAM_TYPES_DEFINED
#define STA_MAP_STREAM_TYPES_DEFINED

typedef struct StaMapStreamStageSlot {
    StaVec4f header_vec;
    StaVec4f color_vec;
    StaVec4f pos_vec;
    f32 scale_val;
    f32 aux_val;
    u32 pad_38[2];
} StaMapStreamStageSlot;

typedef struct StaMapStreamStagePreset {
    StaVec4f pad_00;
    StaVec4f color_vec;
    StaVec4f pos_vec;
    f32 scale_val;
    u32 pad_34[3];
} StaMapStreamStagePreset;

typedef struct StaMapStreamTransitionDesc {
    u16 target_area_id;
    s16 offset_x;
    s16 offset_y;
    s16 offset_z;
} StaMapStreamTransitionDesc;

typedef struct StaMapStreamLightEntry {
    StaVec4f dir_primary;
    StaVec4f color_primary;
    StaVec4f dir_secondary;
    StaVec4f color_secondary;
    StaVec4f ambient_color;
    StaVec4f base_params;
    u8 pad_60[0x20];
} StaMapStreamLightEntry;

typedef struct StaMapStreamStageLightEntry {
    StaVec3f position;
    f32 radius;
    StaVec4f color_primary;
    StaVec4f color_secondary;
    f32 intensity_scale;
    f32 attenuation_bias;
    u8 disabled_flag;
    u8 pad_39[7];
} StaMapStreamStageLightEntry;

typedef struct StaMapStreamFogEntry {
    StaVec3f position;
    f32 radius;
    f32 density;
    f32 falloff;
    f32 near_plane;
    u8 color_red;
    u8 color_green;
    u8 color_blue;
    u8 color_alpha;
    u16 fog_near;
    u8 fog_far;
    u8 pad_23[0xD];
} StaMapStreamFogEntry;

typedef struct StaMapStreamSoundEntry {
    StaVec3f position;
    f32 volume;
    StaVec3f velocity;
    f32 pitch;
    u16 pad_20;
    u8 flags;
    u8 pad_23[0xD];
} StaMapStreamSoundEntry;

typedef struct StaMapStreamSubSlotEntry {
    StaVec3f position;
    s16 rot_x;
    s16 rot_y;
    s16 rot_z;
    u16 scale_x;
    u16 scale_y;
    u16 scale_z;
    u16 effect_id;
    u16 aux_code;
    u8 vis_bit;
    u8 pad_1d[0xD];
    u8 flags;
    u8 pad_2b;
} StaMapStreamSubSlotEntry;

typedef struct StaMapStreamActorEntry {
    StaVec3f position;
    u8 pad_0c[0x0C];
    u16 unit_kind;
    u16 code_id;
    u16 pad_1c;
    u16 spawn_dy;
    u16 spawn_dist;
    u8 pad_22[4];
    u16 despawn_dy;
    u16 despawn_dist;
    u16 spawn_chance;
    u8 spawn_limit;
    u8 pad_2d[3];
    u8 flags;
    u8 pad_31[0x23];
} StaMapStreamActorEntry;

typedef struct StaMapStreamEffectEntry {
    u8 pad_00[0x18];
    s16 item_id;
    u8 pad_1a[6];
    u8 flags;
    u8 pad_21[7];
} StaMapStreamEffectEntry;

typedef struct StaMapStreamGeomPartSlot {
    StaVec3f position;
    s16 rot_x;
    s16 rot_y;
    s16 rot_z;
    u16 scale_x;
    u16 scale_y;
    u16 scale_z;
    s16 part_index;
    s16 bone_index;
    u8 pad_1c[0x14];
} StaMapStreamGeomPartSlot;

typedef struct StaMapStreamPortalEntry {
    StaVec3f position;
    s16 rot_x;
    s16 rot_y;
    s16 rot_z;
    u16 scale_x;
    u16 scale_y;
    u16 scale_z;
    u16 runtime_idx;
    u16 trigger_code;
    u8 pad_1c[0x14];
} StaMapStreamPortalEntry;

typedef struct StaMapStreamPortalRuntime {
    u8 pad_00[0x06];
    u16 alt_track_idx;
    u8 pad_08[0x0A];
    u8 active_flags;
    u8 sub_flags;
    u8 pad_14[0x2C];
} StaMapStreamPortalRuntime;

typedef struct StaMapStreamHeaderMeta {
    u8 pad_00[0xBA];
    u16 fov_scale;
    u8 pad_bc[8];
    u8 max_active_actors;
    u8 pad_c5[3];
} StaMapStreamHeaderMeta;

typedef struct StaMapStreamChunkRecord {
    u32 tag;
    u32 next_offset;
    u32 pad_08[2];
    u32 pad_10;
    u32 aux_flag;
    u32 item_count;
    u32 header_extra_size;
} StaMapStreamChunkRecord;

typedef struct StaMapStreamChunkHeader {
    u32 magic;
    u32 next_offset;
    u32 offset_word;
    u16 pad_0c;
    u16 sub_count;
} StaMapStreamChunkHeader;

typedef struct StaMapStreamModelHeader {
    u8 pad_00[0x10];
    void **data_handle;
    u16 bone_count;
    u16 pose_count;
    u8 pad_18[0x24];
    u8 flags_3c;
    u8 pad_3d[3];
} StaMapStreamModelHeader;

typedef struct StaMapStreamModelHolder {
    StaMapStreamModelHeader *model_hdr;
} StaMapStreamModelHolder;

typedef struct StaMapStreamModelNode {
    StaMapStreamModelHolder *holder;
} StaMapStreamModelNode;

typedef struct StaMapStreamModelChainLink {
    StaMapStreamModelNode *node;
} StaMapStreamModelChainLink;

typedef struct StaMapStreamSceneInst {
    StaMapStreamModelChainLink *triple;
    u8 pad_04[0x20];
    u8 flags_24;
    u8 pad_25[0x0B];
    StaVec4f root_offset;
} StaMapStreamSceneInst;

typedef struct StaMapStreamSceneLink {
    StaMapStreamSceneInst *inst;
} StaMapStreamSceneLink;

typedef struct StaMapStreamSceneRefSlot {
    StaMapStreamSceneLink *root;
    u8 draw_flags;
    u8 pad_05[3];
} StaMapStreamSceneRefSlot;

typedef struct StaMapStreamActorSlot {
    void **unit_handle;
    s32 seq_id;
} StaMapStreamActorSlot;

typedef struct StaMapStreamPortalState {
    StaMat44 world_transform;
    StaMapStreamModelChainLink *model_link;
    StaMapStreamModelChainLink *alt_model_link;
    u8 pad_48[8];
    u32 packed_flags_50;
    void *effect_node;
    u8 pad_58[0x28];
} StaMapStreamPortalState;

typedef struct StaMapStreamEffectNodeSlot {
    void *node_ptr;
    u32 pad_04;
} StaMapStreamEffectNodeSlot;

typedef struct StaMapStreamSubSlotNode {
    StaSceneNode *node;
    u8 flags;
    u8 pad_05[3];
} StaMapStreamSubSlotNode;

typedef struct StaMapStreamOmdEntry {
    u32 pad_00;
    u32 slot_count;
    u8 *channel_ids;
    u32 offset_val;
} StaMapStreamOmdEntry;

typedef struct StaMapStreamUnit {
    u32 unit_id;
    StaMapStreamModelHolder *model_res;
    u8 **runtime_block;
    StaTriggerScriptGrid **trigger_grid;
    StaVec4f anchor_pos;
    u32 state_flag;
    u8 **data_block;
    u32 off_parts;
    u32 off_portals;
    u32 off_actors;
    u32 off_effects;
    u32 off_lights;
    u32 off_sounds;
    u32 off_se_entries;
    u32 pad_44;
    u32 off_sub_slots;
    u32 off_vis_masks;
    u32 off_meta;
    u32 off_stage_lights;
    u32 off_fogs;
    u32 off_portal_runtimes;
    u32 off_routes;
    u32 off_scripts;
    u32 off_msgs;
    u16 part_count;
    u16 portal_count;
    u16 actor_count;
    u16 effect_count;
    u16 light_count;
    u16 sound_count;
    u16 sub_slot_count;
    u16 se_entry_count;
    u16 stage_light_count;
    u16 fog_count;
    u16 omd_count;
    u16 extra_unit_count;
    u8 pad_84[8];
    s16 active_slot;
    s16 override_slot;
    u32 spawned_masks[2];
    u32 active_masks[2];
    u32 ready_masks[2];
    u32 active_actor_count;
    u8 pad_ac[8];
    void *shader_models[32];
    StaMapStreamGeomPartSlot *part_slots;
    StaMapStreamPortalEntry *portals;
    StaMapStreamActorEntry *actor_entries;
    StaMapStreamEffectEntry *effect_entries;
    StaMapStreamLightEntry *light_entries;
    StaMapStreamSoundEntry *sound_entries;
    void *se_entries;
    StaMapStreamSubSlotEntry *sub_slots;
    u32 *vis_masks;
    StaMapStreamHeaderMeta *meta;
    void *meta_extra;
    void *route_data;
    void *script_data;
    StaMapStreamStageLightEntry *stage_lights;
    StaMapStreamFogEntry *fog_entries;
    StaMapStreamPortalRuntime *portal_runtimes;
    void *msg_data;
    StaMapStreamSceneRefSlot *scene_refs;
    StaMapStreamActorSlot *actor_slots;
    StaMapStreamPortalState *portal_states;
    StaMapStreamEffectNodeSlot *effect_nodes;
    StaLightRig *light_rigs;
    s32 *sound_voice_ids;
    StaMapStreamSubSlotNode *sub_slot_nodes;
    StaMapStreamOmdEntry *omd_entries;
    void *extra_units[16];
    u8 active_flags;
    u8 pad_1d9[3];
} StaMapStreamUnit;

typedef struct StaMapStreamChannelRegistry {
    u32 reserved_00;
    s32 active_slot_index;
    StaMapStreamUnit **slots[2];
} StaMapStreamChannelRegistry;

typedef struct StaMapStreamActorCtrl {
    u8 pad_00[0x5A0];
    u8 unit_flags;
    u8 pad_5a1[3];
} StaMapStreamActorCtrl;

_Static_assert(offsetof(StaMapStreamActorCtrl, unit_flags) == 0x5A0, "StaMapStreamActorCtrl unit_flags mismatch");

_Static_assert(sizeof(StaMapStreamStageSlot) == 0x40, "StaMapStreamStageSlot size mismatch");
_Static_assert(sizeof(StaMapStreamStagePreset) == 0x40, "StaMapStreamStagePreset size mismatch");
_Static_assert(sizeof(StaMapStreamTransitionDesc) == 0x8, "StaMapStreamTransitionDesc size mismatch");
_Static_assert(sizeof(StaMapStreamLightEntry) == 0x80, "StaMapStreamLightEntry size mismatch");
_Static_assert(sizeof(StaMapStreamStageLightEntry) == 0x40, "StaMapStreamStageLightEntry size mismatch");
_Static_assert(sizeof(StaMapStreamFogEntry) == 0x30, "StaMapStreamFogEntry size mismatch");
_Static_assert(sizeof(StaMapStreamSoundEntry) == 0x30, "StaMapStreamSoundEntry size mismatch");
_Static_assert(sizeof(StaMapStreamSubSlotEntry) == 0x2C, "StaMapStreamSubSlotEntry size mismatch");
_Static_assert(sizeof(StaMapStreamActorEntry) == 0x54, "StaMapStreamActorEntry size mismatch");
_Static_assert(sizeof(StaMapStreamEffectEntry) == 0x28, "StaMapStreamEffectEntry size mismatch");
_Static_assert(sizeof(StaMapStreamGeomPartSlot) == 0x30, "StaMapStreamGeomPartSlot size mismatch");
_Static_assert(sizeof(StaMapStreamPortalEntry) == 0x30, "StaMapStreamPortalEntry size mismatch");
_Static_assert(sizeof(StaMapStreamPortalRuntime) == 0x40, "StaMapStreamPortalRuntime size mismatch");
_Static_assert(offsetof(StaMapStreamHeaderMeta, fov_scale) == 0xBA, "StaMapStreamHeaderMeta fov_scale mismatch");
_Static_assert(offsetof(StaMapStreamHeaderMeta, max_active_actors) == 0xC4, "StaMapStreamHeaderMeta max_active_actors mismatch");
_Static_assert(sizeof(StaMapStreamChunkRecord) == 0x20, "StaMapStreamChunkRecord size mismatch");
_Static_assert(sizeof(StaMapStreamChunkHeader) == 0x10, "StaMapStreamChunkHeader size mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaMapStreamModelHeader) == 0x40, "StaMapStreamModelHeader size mismatch");
_Static_assert(sizeof(StaMapStreamSceneInst) == 0x40, "StaMapStreamSceneInst size mismatch");
_Static_assert(sizeof(StaMapStreamSceneRefSlot) == 0x8, "StaMapStreamSceneRefSlot size mismatch");
_Static_assert(sizeof(StaMapStreamActorSlot) == 0x8, "StaMapStreamActorSlot size mismatch");
_Static_assert(sizeof(StaMapStreamPortalState) == 0x80, "StaMapStreamPortalState size mismatch");
_Static_assert(offsetof(StaMapStreamPortalState, packed_flags_50) == 0x50, "StaMapStreamPortalState packed_flags_50 mismatch");
_Static_assert(offsetof(StaMapStreamPortalState, effect_node) == 0x54, "StaMapStreamPortalState effect_node mismatch");
_Static_assert(sizeof(StaMapStreamOmdEntry) == 0x10, "StaMapStreamOmdEntry size mismatch");
_Static_assert(sizeof(StaMapStreamUnit) == 0x1DC, "StaMapStreamUnit size mismatch");
_Static_assert(offsetof(StaMapStreamUnit, part_slots) == 0x134, "StaMapStreamUnit part_slots mismatch");
_Static_assert(offsetof(StaMapStreamUnit, portal_states) == 0x180, "StaMapStreamUnit portal_states mismatch");
_Static_assert(offsetof(StaMapStreamUnit, active_flags) == 0x1D8, "StaMapStreamUnit active_flags mismatch");
_Static_assert(sizeof(StaMapStreamChannelRegistry) == 0x10, "StaMapStreamChannelRegistry size mismatch");
#endif

#endif /* STA_MAP_STREAM_TYPES_DEFINED */

#ifndef STA_PLAYER_CAMERA_TYPES_DEFINED
#define STA_PLAYER_CAMERA_TYPES_DEFINED

typedef struct {
    f32 axes[12];
    u32 edge_buttons;
    u32 buttons;
} StaCameraInputWeights;
_Static_assert(sizeof(StaCameraInputWeights) == 0x38, "StaCameraInputWeights size");
_Static_assert(offsetof(StaCameraInputWeights, edge_buttons) == 0x30, "StaCameraInputWeights edge_buttons");
_Static_assert(offsetof(StaCameraInputWeights, buttons) == 0x34, "StaCameraInputWeights buttons");

typedef struct {
    StaVec4f origin_pos;
    f32 padding_10;
    f32 eye_height;
    u8 padding_18[8];
    f32 pitch_rad;
    f32 yaw_rad;
    f32 roll_rad;
} StaCameraPoseState;
_Static_assert(offsetof(StaCameraPoseState, eye_height) == 0x14, "StaCameraPoseState eye_height");
_Static_assert(offsetof(StaCameraPoseState, pitch_rad) == 0x20, "StaCameraPoseState pitch_rad");
_Static_assert(offsetof(StaCameraPoseState, yaw_rad) == 0x24, "StaCameraPoseState yaw_rad");
_Static_assert(offsetof(StaCameraPoseState, roll_rad) == 0x28, "StaCameraPoseState roll_rad");

typedef struct {
    const StaPortalModelTriple *model_triple;
    u32 padding_04;
    u16 clip_slot_index;
    u16 bone_count;
    f32 cur_time;
    f32 prev_time;
    f32 rate;
    f32 blend_in;
    f32 blend_out;
    f32 blend_cur;
    u8 flags_24;
    u8 flags_25;
    u8 padding_26[0x0A];
    StaVec4f root_offset;
} StaCameraAnimInst;
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(offsetof(StaCameraAnimInst, clip_slot_index) == 0x08, "StaCameraAnimInst clip_slot_index");
_Static_assert(offsetof(StaCameraAnimInst, bone_count) == 0x0A, "StaCameraAnimInst bone_count");
_Static_assert(offsetof(StaCameraAnimInst, cur_time) == 0x0C, "StaCameraAnimInst cur_time");
_Static_assert(offsetof(StaCameraAnimInst, prev_time) == 0x10, "StaCameraAnimInst prev_time");
_Static_assert(offsetof(StaCameraAnimInst, rate) == 0x14, "StaCameraAnimInst rate");
_Static_assert(offsetof(StaCameraAnimInst, blend_cur) == 0x20, "StaCameraAnimInst blend_cur");
_Static_assert(offsetof(StaCameraAnimInst, flags_24) == 0x24, "StaCameraAnimInst flags_24");
_Static_assert(offsetof(StaCameraAnimInst, flags_25) == 0x25, "StaCameraAnimInst flags_25");
_Static_assert(offsetof(StaCameraAnimInst, root_offset) == 0x30, "StaCameraAnimInst root_offset");
#endif

typedef struct {
    u8 header_bytes[0xC0];
    StaAnimPoseNode nodes[32];
} StaCameraChannelBlock;
_Static_assert(offsetof(StaCameraChannelBlock, nodes[0].final_mat) == 0xC0, "StaCameraChannelBlock nodes[0].final_mat");
_Static_assert(offsetof(StaCameraChannelBlock, nodes[0].flags) == 0x1F8, "StaCameraChannelBlock nodes[0].flags");
_Static_assert(offsetof(StaCameraChannelBlock, nodes[1].anim_mat) == 0x280, "StaCameraChannelBlock nodes[1].anim_mat");
_Static_assert(offsetof(StaCameraChannelBlock, nodes[2].anim_mat) == 0x3C0, "StaCameraChannelBlock nodes[2].anim_mat");
_Static_assert(offsetof(StaCameraChannelBlock, nodes[16].final_mat) == 0x14C0, "StaCameraChannelBlock nodes[16].final_mat");
_Static_assert(offsetof(StaCameraChannelBlock, nodes[30].final_mat) == 0x2640, "StaCameraChannelBlock nodes[30].final_mat");

typedef struct {
    u8 padding_00[0x10];
    StaVec4f origin_pos;
    StaVec4f facing_or_rot;
    f32 pitch_rad;
    u8 padding_34[0x2C];
    StaMat44 camera_mat;
    StaVec4f step_offset;
} StaCameraOwnerSheet;
_Static_assert(offsetof(StaCameraOwnerSheet, origin_pos) == 0x10, "StaCameraOwnerSheet origin_pos");
_Static_assert(offsetof(StaCameraOwnerSheet, facing_or_rot) == 0x20, "StaCameraOwnerSheet facing_or_rot");
_Static_assert(offsetof(StaCameraOwnerSheet, pitch_rad) == 0x30, "StaCameraOwnerSheet pitch_rad");
_Static_assert(offsetof(StaCameraOwnerSheet, camera_mat) == 0x60, "StaCameraOwnerSheet camera_mat");
_Static_assert(offsetof(StaCameraOwnerSheet, step_offset) == 0xA0, "StaCameraOwnerSheet step_offset");

typedef struct {
    StaMat44 world_mat;
    u8 padding_40[0x44];
    StaPortalModelLink *model_link;
    const StaVec4f *swing_ray_pair;
    u8 padding_8c[0x10];
    s16 item_id;
    u8 padding_9e[0x0A];
    u8 node_flags;
} StaCameraEquipNode;
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(offsetof(StaCameraEquipNode, model_link) == 0x84, "StaCameraEquipNode model_link");
_Static_assert(offsetof(StaCameraEquipNode, swing_ray_pair) == 0x88, "StaCameraEquipNode swing_ray_pair");
_Static_assert(offsetof(StaCameraEquipNode, item_id) == 0x9C, "StaCameraEquipNode item_id");
_Static_assert(offsetof(StaCameraEquipNode, node_flags) == 0xA8, "StaCameraEquipNode node_flags");
#endif

typedef struct {
    u8 padding_00[0x2C];
    u8 slot_flags;
} StaCameraArmorSlot;
_Static_assert(offsetof(StaCameraArmorSlot, slot_flags) == 0x2C, "StaCameraArmorSlot slot_flags");

typedef struct {
    StaVec4f hit_pos;
    StaVec4f hit_normal;
    u32 padding_20;
    s32 hit_found;
    u8 padding_28[0x18];
} StaCameraTraceHit;
_Static_assert(sizeof(StaCameraTraceHit) == 0x40, "StaCameraTraceHit size");
_Static_assert(offsetof(StaCameraTraceHit, hit_normal) == 0x10, "StaCameraTraceHit hit_normal");
_Static_assert(offsetof(StaCameraTraceHit, hit_found) == 0x24, "StaCameraTraceHit hit_found");

typedef struct {
    u8 padding_000[0x0C];
    const StaPortalModelTriple *anim_triple;
    const StaCameraPoseState *pose_state;
    u32 padding_014;
    StaCameraOwnerSheet *owner_sheet;
    u32 padding_01c;
    const u8 *action_table;
    u32 padding_024;
    StaCameraAnimInst *anim_inst;
    StaCameraChannelBlock *pose_slots;
    u8 padding_030[0x10];
    StaVec4f target_pos;
    u8 padding_050[0x60];
    StaVec4f sweep_start_pos;
    StaVec4f sweep_end_pos;
    StaCameraTraceHit sweep_hit;
    StaVec4f probe_end_pos;
    u8 padding_120[0x10];
    StaCameraTraceHit probe_hit;
    u8 padding_170[0x210];
    f32 recoil_pitch_rad;
    u8 padding_384[0x0C];
    StaPadToggleState *toggle_state;
    u8 padding_394[0x08];
    u8 active_weapon_kind;
    u8 weapon_bits_39d;
    u8 weapon_bits_39e;
    u8 weapon_bits_39f;
    u8 padding_3a0;
    u8 action_mode_flags;
    u8 motion_status_flags;
    u8 padding_3a3[0x0A];
    s8 rand_jitter_x;
    s8 rand_jitter_y;
    u8 padding_3af[0x11];
    StaCameraEquipNode *primary_hand_node;
    StaCameraEquipNode *secondary_hand_node;
    StaCameraEquipNode *equip_extra_node;
    s8 action_param_3cc;
    s8 swing_hand_dir;
    s8 swing_queued_dir;
    s8 swing_step_kind;
    u8 padding_3d0[0x04];
    u8 combo_counter;
    u8 swing_phase;
    u8 action_flags;
    u8 anim_phase_flags;
    u8 padding_3d8[0x08];
    u16 alert_unit_ids[8];
    u8 padding_3f0[0x70];
    u16 base_stats[8];
    u8 padding_470[0x44];
    const StaCameraArmorSlot *armor_slots[25];
} StaCameraMotionState;
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(offsetof(StaCameraMotionState, anim_triple) == 0x00C, "StaCameraMotionState anim_triple");
_Static_assert(offsetof(StaCameraMotionState, pose_state) == 0x010, "StaCameraMotionState pose_state");
_Static_assert(offsetof(StaCameraMotionState, owner_sheet) == 0x018, "StaCameraMotionState owner_sheet");
_Static_assert(offsetof(StaCameraMotionState, action_table) == 0x020, "StaCameraMotionState action_table");
_Static_assert(offsetof(StaCameraMotionState, anim_inst) == 0x028, "StaCameraMotionState anim_inst");
_Static_assert(offsetof(StaCameraMotionState, pose_slots) == 0x02C, "StaCameraMotionState pose_slots");
_Static_assert(offsetof(StaCameraMotionState, target_pos) == 0x040, "StaCameraMotionState target_pos");
_Static_assert(offsetof(StaCameraMotionState, sweep_start_pos) == 0x0B0, "StaCameraMotionState sweep_start_pos");
_Static_assert(offsetof(StaCameraMotionState, sweep_end_pos) == 0x0C0, "StaCameraMotionState sweep_end_pos");
_Static_assert(offsetof(StaCameraMotionState, sweep_hit) == 0x0D0, "StaCameraMotionState sweep_hit");
_Static_assert(offsetof(StaCameraMotionState, probe_end_pos) == 0x110, "StaCameraMotionState probe_end_pos");
_Static_assert(offsetof(StaCameraMotionState, probe_hit) == 0x130, "StaCameraMotionState probe_hit");
_Static_assert(offsetof(StaCameraMotionState, recoil_pitch_rad) == 0x380, "StaCameraMotionState recoil_pitch_rad");
_Static_assert(offsetof(StaCameraMotionState, toggle_state) == 0x390, "StaCameraMotionState toggle_state");
_Static_assert(offsetof(StaCameraMotionState, active_weapon_kind) == 0x39C, "StaCameraMotionState active_weapon_kind");
_Static_assert(offsetof(StaCameraMotionState, primary_hand_node) == 0x3C0, "StaCameraMotionState primary_hand_node");
_Static_assert(offsetof(StaCameraMotionState, alert_unit_ids) == 0x3E0, "StaCameraMotionState alert_unit_ids");
_Static_assert(offsetof(StaCameraMotionState, base_stats) == 0x460, "StaCameraMotionState base_stats");
_Static_assert(offsetof(StaCameraMotionState, armor_slots) == 0x4B4, "StaCameraMotionState armor_slots");
#endif

typedef struct {
    u8 padding_00[0x180];
    StaCameraMotionState motion_block;
} StaCameraPlayerSheet;
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(offsetof(StaCameraPlayerSheet, motion_block) == 0x180, "StaCameraPlayerSheet motion_block");
#endif

typedef struct {
    u8 padding_00[0x40];
    StaVec4f sweep_start_vec;
    StaVec4f sweep_end_vec;
    StaVec4f sweep_prev_vec;
    u8 padding_70[0x10];
} StaCameraEquipSlotView;
_Static_assert(offsetof(StaCameraEquipSlotView, sweep_start_vec) == 0x40, "StaCameraEquipSlotView sweep_start_vec");
_Static_assert(offsetof(StaCameraEquipSlotView, sweep_end_vec) == 0x50, "StaCameraEquipSlotView sweep_end_vec");
_Static_assert(offsetof(StaCameraEquipSlotView, sweep_prev_vec) == 0x60, "StaCameraEquipSlotView sweep_prev_vec");

typedef struct {
    u16 defense_stats[8];
    s32 elem_resists[8];
    u8 flags_30;
    u8 flags_31;
    u8 padding_32[0x0E];
} StaCameraHitDescriptor;
_Static_assert(sizeof(StaCameraHitDescriptor) == 0x40, "StaCameraHitDescriptor size");
_Static_assert(offsetof(StaCameraHitDescriptor, elem_resists) == 0x10, "StaCameraHitDescriptor elem_resists");
_Static_assert(offsetof(StaCameraHitDescriptor, flags_30) == 0x30, "StaCameraHitDescriptor flags_30");
_Static_assert(offsetof(StaCameraHitDescriptor, flags_31) == 0x31, "StaCameraHitDescriptor flags_31");

typedef struct {
    u8 padding_00[0x08];
    u16 event_kind;
} StaCameraEventDesc;
_Static_assert(offsetof(StaCameraEventDesc, event_kind) == 0x08, "StaCameraEventDesc event_kind");

typedef struct {
    u16 unit_kind;
    u16 unit_id;
} StaCameraUnitHeader;

#endif /* STA_PLAYER_CAMERA_TYPES_DEFINED */

#ifndef STA_PLAYER_COMBAT_CORE_TYPES_DEFINED
#define STA_PLAYER_COMBAT_CORE_TYPES_DEFINED

typedef struct StaPlayerCombatPoseState {
    StaVec4f origin_position;
    u8 padding_10[0x10];
    f32 pitch_rad;
    f32 yaw_rad;
    f32 roll_rad;
    u32 padding_2c;
    f32 aim_pitch_rad;
    f32 aim_yaw_rad;
    u8 padding_38[0x48];
    StaVec4f forward_vec;
    StaVec4f world_position;
} StaPlayerCombatPoseState;

typedef struct StaPlayerCombatItemDef {
    u8 padding_00[0x40];
    u16 special_track_id;
    u16 special_mp_cost;
    u8 special_resists[6];
    u8 padding_4a[0x0C];
    u8 special_cooldown;
    u8 special_stat_divisor;
    u8 padding_58[0x38];
} StaPlayerCombatItemDef;

typedef struct StaPlayerCombatStageItem {
    StaMat44 world_matrix;
    u8 padding_40[0x4C];
    u32 **anchor_ref;
    u8 padding_90[0x0C];
    s16 item_id;
    s16 item_kind;
    u8 padding_a0[0x08];
    u8 flags_primary;
    u8 flags_secondary;
    u16 trigger_sub_key;
    u16 area_flag_index;
    u8 padding_ae[0x22];
} StaPlayerCombatStageItem;

typedef struct StaPlayerCombatStageRecord {
    u8 padding_00[0x54];
    s16 equip_item_id;
    s16 attack_track_id;
    u8 padding_58[0x38];
} StaPlayerCombatStageRecord;

typedef struct StaPlayerCombatStageSurface {
    u8 padding_00[0x0C];
    u8 surface_flags;
    u8 padding_0d[0x03];
    StaVec3f surface_normal;
} StaPlayerCombatStageSurface;

typedef struct StaPlayerCombatTraceHit {
    StaVec3f hit_position;
    f32 hit_distance;
    u8 padding_10[0x14];
    u32 hit_valid;
    u32 padding_28;
    const StaPlayerCombatStageSurface *hit_surface;
    u8 padding_30[0x10];
} StaPlayerCombatTraceHit;

typedef struct StaPlayerCombatInputState {
    u8 padding_00[0x2C];
    f32 trigger_analog;
    u32 pressed_mask;
    u32 held_mask;
} StaPlayerCombatInputState;

typedef struct StaPlayerCombatTailPacket {
    u16 defense_stats[6];
    u32 padding_0c;
    s32 elem_resists[8];
    u8 tail_flags_a;
    u8 tail_flags_b;
    u8 padding_32[0x0E];
} StaPlayerCombatTailPacket;

typedef struct StaPlayerCombatMotionState {
    u8 padding_000[0x18];
    const StaPlayerCombatPoseState *pose_state;
    u8 padding_01c[0x358];
    f32 stamina_drain_timer;
    void *special_node;
    u8 padding_37c[0x14];
    StaPadToggleState *toggle_state;
    s8 primary_gauge_max;
    s8 secondary_gauge_max;
    s8 primary_gauge_cur;
    s8 secondary_gauge_cur;
    s16 primary_gauge_tick;
    s16 secondary_gauge_tick;
    u32 combat_flags_word;
    u8 motion_flags_3a0;
    u8 motion_flags_3a1;
    u8 motion_status_flags;
    u8 padding_3a3;
    f32 aim_pitch_offset;
    u8 padding_3a8[0x17];
    u8 wall_climb_state;
    StaPlayerCombatStageItem *right_hand_slot;
    StaPlayerCombatStageItem *left_hand_slot;
    u8 padding_3c8[0x05];
    s8 equip_mask_override;
    u8 padding_3ce[0x02];
    f32 attack_charge_ratio;
    u8 combo_window_timer;
    u8 action_mode;
    u8 action_status_flags;
    u8 padding_3d7[0x09];
    u16 gauge_tick_slots[8];
    u8 padding_3f0[0x24];
    void *pickup_item_slot;
    s16 current_weight;
    u16 max_weight;
    u8 padding_41c[0x4E];
    u16 special_wear_amount;
    u8 padding_46c[0x04];
    u16 total_defense_stats[6];
    f32 weapon_scale_word;
    s32 total_elem_resists[8];
    s32 armor_elem_resists[8];
} StaPlayerCombatMotionState;

typedef struct StaPlayerCombatSheet {
    u8 padding_000[0x180];
    StaPlayerCombatMotionState motion_state;
} StaPlayerCombatSheet;

typedef struct StaPlayerCombatSession {
    u8 padding_000[0x518];
    StaPlayerCombatSheet *sheet;
} StaPlayerCombatSession;

_Static_assert(sizeof(StaPlayerCombatPoseState) == 0xA0, "StaPlayerCombatPoseState size mismatch");
_Static_assert(offsetof(StaPlayerCombatPoseState, pitch_rad) == 0x20, "StaPlayerCombatPoseState pitch_rad mismatch");
_Static_assert(offsetof(StaPlayerCombatPoseState, aim_pitch_rad) == 0x30, "StaPlayerCombatPoseState aim_pitch_rad mismatch");
_Static_assert(offsetof(StaPlayerCombatPoseState, forward_vec) == 0x80, "StaPlayerCombatPoseState forward_vec mismatch");
_Static_assert(offsetof(StaPlayerCombatPoseState, world_position) == 0x90, "StaPlayerCombatPoseState world_position mismatch");
_Static_assert(sizeof(StaPlayerCombatItemDef) == 0x90, "StaPlayerCombatItemDef size mismatch");
_Static_assert(offsetof(StaPlayerCombatItemDef, special_track_id) == 0x40, "StaPlayerCombatItemDef special_track_id mismatch");
_Static_assert(offsetof(StaPlayerCombatItemDef, special_cooldown) == 0x56, "StaPlayerCombatItemDef special_cooldown mismatch");
_Static_assert(sizeof(StaPlayerCombatStageRecord) == 0x90, "StaPlayerCombatStageRecord size mismatch");
_Static_assert(offsetof(StaPlayerCombatStageRecord, equip_item_id) == 0x54, "StaPlayerCombatStageRecord equip_item_id mismatch");
_Static_assert(sizeof(StaPlayerCombatStageSurface) == 0x1C, "StaPlayerCombatStageSurface size mismatch");
_Static_assert(offsetof(StaPlayerCombatStageSurface, surface_normal) == 0x10, "StaPlayerCombatStageSurface surface_normal mismatch");
_Static_assert(sizeof(StaPlayerCombatInputState) == 0x38, "StaPlayerCombatInputState size mismatch");
_Static_assert(offsetof(StaPlayerCombatInputState, pressed_mask) == 0x30, "StaPlayerCombatInputState pressed_mask mismatch");
_Static_assert(sizeof(StaPlayerCombatTailPacket) == 0x40, "StaPlayerCombatTailPacket size mismatch");
_Static_assert(offsetof(StaPlayerCombatTailPacket, elem_resists) == 0x10, "StaPlayerCombatTailPacket elem_resists mismatch");
_Static_assert(offsetof(StaPlayerCombatTailPacket, tail_flags_a) == 0x30, "StaPlayerCombatTailPacket tail_flags_a mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaPlayerCombatStageItem) == 0xD0, "StaPlayerCombatStageItem size mismatch");
_Static_assert(offsetof(StaPlayerCombatStageItem, anchor_ref) == 0x8C, "StaPlayerCombatStageItem anchor_ref mismatch");
_Static_assert(offsetof(StaPlayerCombatStageItem, item_id) == 0x9C, "StaPlayerCombatStageItem item_id mismatch");
_Static_assert(offsetof(StaPlayerCombatStageItem, flags_primary) == 0xA8, "StaPlayerCombatStageItem flags_primary mismatch");
_Static_assert(sizeof(StaPlayerCombatTraceHit) == 0x40, "StaPlayerCombatTraceHit size mismatch");
_Static_assert(offsetof(StaPlayerCombatTraceHit, hit_valid) == 0x24, "StaPlayerCombatTraceHit hit_valid mismatch");
_Static_assert(offsetof(StaPlayerCombatTraceHit, hit_surface) == 0x2C, "StaPlayerCombatTraceHit hit_surface mismatch");
_Static_assert(sizeof(StaPlayerCombatMotionState) == 0x4C0, "StaPlayerCombatMotionState size mismatch");
_Static_assert(offsetof(StaPlayerCombatMotionState, stamina_drain_timer) == 0x374, "StaPlayerCombatMotionState stamina_drain_timer mismatch");
_Static_assert(offsetof(StaPlayerCombatMotionState, combat_flags_word) == 0x39C, "StaPlayerCombatMotionState combat_flags_word mismatch");
_Static_assert(offsetof(StaPlayerCombatMotionState, wall_climb_state) == 0x3BF, "StaPlayerCombatMotionState wall_climb_state mismatch");
_Static_assert(offsetof(StaPlayerCombatMotionState, pickup_item_slot) == 0x414, "StaPlayerCombatMotionState pickup_item_slot mismatch");
_Static_assert(offsetof(StaPlayerCombatMotionState, total_defense_stats) == 0x470, "StaPlayerCombatMotionState total_defense_stats mismatch");
_Static_assert(offsetof(StaPlayerCombatSheet, motion_state) == 0x180, "StaPlayerCombatSheet motion_state mismatch");
_Static_assert(offsetof(StaPlayerCombatSession, sheet) == 0x518, "StaPlayerCombatSession sheet mismatch");
#endif

#endif /* STA_PLAYER_COMBAT_CORE_TYPES_DEFINED */

#ifndef STA_PLAYER_EQUIP_CORE_TYPES_DEFINED
#define STA_PLAYER_EQUIP_CORE_TYPES_DEFINED

typedef struct StaPlayerEquipHitDesc {
    u16 attack_values[4];
    u16 hit_power;
    u16 aux_power;
    f32 guard_mult;
    u32 slot_values[6];
    u8 padding_28[0x8];
    u8 hit_flags_low;
    u8 hit_flags_high;
    u8 padding_32[0xE];
} StaPlayerEquipHitDesc;

typedef struct StaPlayerEquipPose {
    StaVec4f origin_position;
    StaVec4f anchor_position;
    StaVec4f body_rotation;
    StaVec4f camera_rotation;
    StaVec4f velocity_vector;
    u8 padding_50[0x4A0];
    u32 active_state_word;
    u8 padding_4f4[0x1C];
    StaPadToggleState *toggle_state;
    u8 padding_514[0x24];
    s16 slot_tag_a;
    s16 slot_tag_b;
} StaPlayerEquipPose;

typedef struct StaPlayerEquipMotion {
    u8 padding_000[0x18];
    StaPlayerEquipPose *pose_state;
    u8 padding_01c[0x24];
    StaVec4f world_position;
    u8 padding_050[0x320];
    f32 camera_height;
    u8 padding_374[0x8];
    f32 focus_blend_factor;
    u8 padding_380[0x10];
    StaPadToggleState *toggle_state;
    u8 padding_394[0x8];
    u32 control_bits_word;
    u8 motion_flags_a0;
    u8 motion_flags_a1;
    u8 motion_flags_a2;
    u8 padding_3a3;
    f32 camera_pitch_bias;
    StaBatchChunk *tex_bank;
    u32 padding_3ac;
    void *reticle_tex_main;
    void *reticle_tex_alt;
    u8 padding_3b8[0x6];
    u8 action_timer_flag;
    u8 padding_3bf[0x11];
    f32 weapon_fov_offset;
    u8 padding_3d4[0x2];
    u8 control_flags_d6;
    u8 padding_3d7[0x19];
    StaVec4f anchor_position;
    StaVec4f focus_target_pos;
    s32 last_damage_taken;
    u8 padding_414[0x1C];
    f32 shake_offset_x;
    f32 shake_offset_y;
    f32 shake_amp_x;
    f32 shake_amp_y;
    f32 shake_decay;
    f32 shake_duration;
    void *hud_tex_slots[3];
    f32 frame_delta_sec;
    u8 padding_458[0x8];
    u16 base_stats[8];
    u8 padding_470[0x30];
    s32 armor_elem_resists[8];
} StaPlayerEquipMotion;

typedef struct StaPlayerEquipAnimSlot {
    StaAnimInstHeader *anim_inst;
} StaPlayerEquipAnimSlot;

typedef struct StaPlayerEquipSheet {
    u8 padding_head[0xB0];
    StaPlayerEquipAnimSlot *anim_slot;
    u8 padding_b4[0xCC];
    StaPlayerEquipMotion motion;
} StaPlayerEquipSheet;

typedef struct StaPlayerEquipSession {
    u8 padding_head[0x4AE];
    s16 session_flag;
    u8 padding_4b0[0x68];
    StaPlayerEquipSheet *sheet;
    u8 padding_51c[0x1C];
    void (*on_update_swing)(void *session, f32 delta_time);
    void (*on_update_collision)(void *session);
    void (*on_update_move)(StaPlayerSession *session, f32 delta_time);
    void (*on_apply_hit_impulse)(StaPlayerSession *session);
    void (*on_anim_event)(void *anim_ctx, u32 anim_id, u32 sub_index, const void *event_desc, const void *payload_words, u32 is_start, f32 cur_time);
} StaPlayerEquipSession;

typedef struct StaPlayerEquipUnitProfile {
    u8 padding_head[0xC];
    u8 part_flags;
    u8 padding_tail[3];
} StaPlayerEquipUnitProfile;

typedef struct StaPlayerEquipSpawnNode {
    u8 padding_head[0x158];
    const StaVec4f *spawn_vec;
} StaPlayerEquipSpawnNode;

typedef struct StaPlayerEquipAreaOffset {
    u8 padding_head[0x10];
    StaVec3f origin_offset;
} StaPlayerEquipAreaOffset;

typedef struct StaPlayerEquipSaveHeader {
    u8 padding_head[0xF];
    s8 area_id_byte;
    s16 spawn_x;
    s16 spawn_y;
    s16 spawn_z;
    s16 spawn_pitch;
    s16 spawn_yaw;
} StaPlayerEquipSaveHeader;

_Static_assert(sizeof(StaPlayerEquipHitDesc) == 0x40, "StaPlayerEquipHitDesc size mismatch");
_Static_assert(offsetof(StaPlayerEquipHitDesc, hit_power) == 0x8, "StaPlayerEquipHitDesc hit_power mismatch");
_Static_assert(offsetof(StaPlayerEquipHitDesc, slot_values) == 0x10, "StaPlayerEquipHitDesc slot_values mismatch");
_Static_assert(offsetof(StaPlayerEquipHitDesc, hit_flags_low) == 0x30, "StaPlayerEquipHitDesc hit_flags_low mismatch");
_Static_assert(offsetof(StaPlayerEquipHitDesc, hit_flags_high) == 0x31, "StaPlayerEquipHitDesc hit_flags_high mismatch");
_Static_assert(sizeof(StaPlayerEquipUnitProfile) == 0x10, "StaPlayerEquipUnitProfile size mismatch");
_Static_assert(offsetof(StaPlayerEquipUnitProfile, part_flags) == 0xC, "StaPlayerEquipUnitProfile part_flags mismatch");
_Static_assert(sizeof(StaPlayerEquipAreaOffset) == 0x1C, "StaPlayerEquipAreaOffset size mismatch");
_Static_assert(offsetof(StaPlayerEquipAreaOffset, origin_offset) == 0x10, "StaPlayerEquipAreaOffset origin_offset mismatch");
_Static_assert(sizeof(StaPlayerEquipSaveHeader) == 0x1A, "StaPlayerEquipSaveHeader size mismatch");
_Static_assert(offsetof(StaPlayerEquipSaveHeader, area_id_byte) == 0xF, "StaPlayerEquipSaveHeader area_id_byte mismatch");
_Static_assert(offsetof(StaPlayerEquipSaveHeader, spawn_x) == 0x10, "StaPlayerEquipSaveHeader spawn_x mismatch");
_Static_assert(offsetof(StaPlayerEquipSaveHeader, spawn_yaw) == 0x18, "StaPlayerEquipSaveHeader spawn_yaw mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaPlayerEquipPose) == 0x53C, "StaPlayerEquipPose size mismatch");
_Static_assert(offsetof(StaPlayerEquipPose, active_state_word) == 0x4F0, "StaPlayerEquipPose active_state_word mismatch");
_Static_assert(offsetof(StaPlayerEquipPose, toggle_state) == 0x510, "StaPlayerEquipPose toggle_state mismatch");
_Static_assert(offsetof(StaPlayerEquipPose, slot_tag_a) == 0x538, "StaPlayerEquipPose slot_tag_a mismatch");
_Static_assert(sizeof(StaPlayerEquipMotion) == 0x4C0, "StaPlayerEquipMotion size mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, pose_state) == 0x18, "StaPlayerEquipMotion pose_state mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, world_position) == 0x40, "StaPlayerEquipMotion world_position mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, toggle_state) == 0x390, "StaPlayerEquipMotion toggle_state mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, control_bits_word) == 0x39C, "StaPlayerEquipMotion control_bits_word mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, hud_tex_slots) == 0x448, "StaPlayerEquipMotion hud_tex_slots mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, base_stats) == 0x460, "StaPlayerEquipMotion base_stats mismatch");
_Static_assert(offsetof(StaPlayerEquipMotion, armor_elem_resists) == 0x4A0, "StaPlayerEquipMotion armor_elem_resists mismatch");
_Static_assert(sizeof(StaPlayerEquipAnimSlot) == 0x4, "StaPlayerEquipAnimSlot size mismatch");
_Static_assert(offsetof(StaPlayerEquipSheet, anim_slot) == 0xB0, "StaPlayerEquipSheet anim_slot mismatch");
_Static_assert(offsetof(StaPlayerEquipSheet, motion) == 0x180, "StaPlayerEquipSheet motion mismatch");
_Static_assert(offsetof(StaPlayerEquipSession, session_flag) == 0x4AE, "StaPlayerEquipSession session_flag mismatch");
_Static_assert(offsetof(StaPlayerEquipSession, sheet) == 0x518, "StaPlayerEquipSession sheet mismatch");
_Static_assert(offsetof(StaPlayerEquipSession, on_update_swing) == 0x538, "StaPlayerEquipSession on_update_swing mismatch");
_Static_assert(offsetof(StaPlayerEquipSpawnNode, spawn_vec) == 0x158, "StaPlayerEquipSpawnNode spawn_vec mismatch");
#endif

#endif /* STA_PLAYER_EQUIP_CORE_TYPES_DEFINED */

typedef struct StaFontTexBounds {
    u16 rect_x;
    u16 rect_y;
    u16 rect_width;
    u16 rect_height;
} StaFontTexBounds;

typedef union StaFontTexSheetMeta {
    StaFontTexBounds bounds;
    u32 font_slot;
} StaFontTexSheetMeta;

typedef struct StaFontTexSheetDesc {
    u16 track_counts[2];
    u8 kind;
    u8 align_flags;
    u16 pad_06;
    u32 track_offsets[2];
    u32 text_data_offset;
    u32 start_time_ms;
    u32 pad_18[2];
    StaFontTexSheetMeta region_meta;
    f32 line_spacing;
    s8 use_static_color;
    u8 pad_2d[0x13];
} StaFontTexSheetDesc;

typedef struct StaFontTexAnimVert {
    f32 pos_x;
    f32 pos_y;
    f32 pos_z;
    f32 pos_w;
    u32 color_word;
    f32 tex_u;
    f32 tex_v;
} StaFontTexAnimVert;

typedef struct StaFontTexColorBytes {
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} StaFontTexColorBytes;

typedef union StaFontTexKeyPayload {
    StaVec4f vec;
    StaFontTexColorBytes rgba;
} StaFontTexKeyPayload;

typedef struct StaFontTexKeyframe {
    u32 time_ms;
    u32 pad_04;
    u8 hold_flag;
    u8 ease_type;
    u16 pad_0a;
    u32 pad_0c;
    StaFontTexKeyPayload payload;
} StaFontTexKeyframe;

typedef struct StaFontTexAnimPayload {
    StaVec2f quad_pos[4];
    StaFontTexColorBytes quad_colors[4];
    StaVec2f quad_uv[4];
    u8 pad_50[0x10];
} StaFontTexAnimPayload;

typedef struct StaFontTexStaticPayload {
    StaVec2f draw_pos;
    u8 pad_08[0x8];
    u8 text_color[4];
    u8 init_flags;
    u8 pad_15[0xB];
    StaVec2f trail_history[8];
} StaFontTexStaticPayload;

typedef struct StaFontTexImageHeader {
    u32 pad_00;
    u32 clut_offset;
    u32 pad_08;
    u32 pad_0c;
    u64 tex0;
    u64 tex1;
    u8 pixel_data[8];
} StaFontTexImageHeader;

typedef struct StaSaveDirEntry {
    u8 entry_head[0x10];
    u32 file_size;
    u8 entry_pad[0x0C];
    char file_name[0x20];
} StaSaveDirEntry;

typedef struct StaSaveSlotState {
    s32 active_flag;
    u32 poll_ready;
    u32 poll_busy;
    s32 dir_scanned;
    s32 has_system_data;
    s32 free_blocks;
    u32 channel_status_a;
    u32 channel_status_b;
    s32 dir_entry_count;
    u8 pad_24[0x1C];
    StaSaveDirEntry dir_entries[14];
    u32 primary_mask;
    u32 secondary_mask;
    u8 pad_3c8[0x38];
} StaSaveSlotState;

_Static_assert(sizeof(StaFontTexSheetDesc) == sizeof(StaFontAuxSheetDesc), "StaFontTexSheetDesc size mismatch");
_Static_assert(sizeof(StaFontTexAnimVert) == 0x1C, "StaFontTexAnimVert size mismatch");
_Static_assert(sizeof(StaFontTexKeyframe) == 0x20, "StaFontTexKeyframe size mismatch");
_Static_assert(sizeof(StaFontTexAnimPayload) == 0x60, "StaFontTexAnimPayload size mismatch");
_Static_assert(sizeof(StaFontTexStaticPayload) == 0x60, "StaFontTexStaticPayload size mismatch");
_Static_assert(offsetof(StaFontTexImageHeader, pixel_data) == 0x20, "StaFontTexImageHeader pixel_data mismatch");
_Static_assert(sizeof(StaSaveDirEntry) == 0x40, "StaSaveDirEntry size mismatch");
_Static_assert(sizeof(StaSaveSlotState) == sizeof(StaStreamSlot), "StaSaveSlotState size mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaFontAuxTexEntry) == 0x80, "StaFontAuxTexEntry 32-bit size mismatch");
#endif

#ifndef STA_SOUND_VOICE_BANK_TYPES_DEFINED
#define STA_SOUND_VOICE_BANK_TYPES_DEFINED

typedef struct StaStageBlurOffset {
    s32 shift_x;
    s32 shift_y;
    s16 use_front_fb;
    u8 add_alpha;
    u8 sub_alpha;
} StaStageBlurOffset;

typedef struct StaStageLensEffect {
    u32 tex_base;
    u16 width;
    u16 height;
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
    s16 center_x;
    s16 center_y;
    s16 sample_x;
    s16 sample_y;
    u16 radius;
    u16 angle_phase;
    u16 angle_step;
    u8 ring_count;
    u8 alpha_decay;
    s8 use_front_fb;
    s8 draw_pass_enabled;
    s8 angle_delta;
    s8 blend_enabled;
} StaStageLensEffect;

typedef struct StaStagePostFxState {
    s32 layer_id;
    u32 reserved_04[3];
    StaStageBlurOffset primary_blur;
    StaStageBlurOffset secondary_blur;
    s32 ripple_sub_flag;
    s32 ripple_active_flag;
    f32 blur_focus_dist;
    u8 reserved_34[0x64];
    s16 distortion_mode;
    u16 reserved_9a[3];
    StaVec4f distortion_pos;
    StaStageLensEffect primary_lens;
    StaStageLensEffect secondary_lens;
    StaVec4f tint_cur;
    StaVec4f tint_target;
    StaVec4f tint_start;
    f32 tint_elapsed;
    f32 tint_duration;
    u32 reserved_128[2];
} StaStagePostFxState;

typedef struct StaVoiceBankArchiveEntry {
    u8 reserved_00[3];
    u8 bank_char;
    u32 uncomp_size;
    u32 comp_size;
    u32 stream_size;
    u32 reserved_10;
    u32 bank_id;
    u32 block_index;
    u32 reserved_1c;
} StaVoiceBankArchiveEntry;

typedef struct StaVoiceBankArchiveHeader {
    u32 header_tag;
    u32 archive_size;
    s32 entry_count;
    u32 reserved_0c;
} StaVoiceBankArchiveHeader;

typedef struct StaStageLightSlot {
    StaVec4f header_vec;
    StaVec4f color_vec;
} StaStageLightSlot;

typedef struct StaStageLightEntry {
    StaVec4f light_pos;
    StaVec4f light_color;
    StaVec4f aux_vec;
    f32 intensity_val;
    f32 exponent_val;
    u8 active_flags;
    u8 reserved_39[7];
} StaStageLightEntry;

typedef struct StaStageLightState {
    StaStageLightSlot frame_slots[2];
    StaStageLightEntry preset_slot;
    StaStageLightEntry blended_slot;
    StaStageLightEntry default_slot;
    StaStageLightEntry banks[2][64];
    u16 cursors[2];
    u16 counts[2];
    u32 reserved_2108[2];
} StaStageLightState;

_Static_assert(sizeof(StaStageBlurOffset) == 0x0C, "StaStageBlurOffset size mismatch");
_Static_assert(sizeof(StaStageLensEffect) == 0x20, "StaStageLensEffect size mismatch");
_Static_assert(sizeof(StaStagePostFxState) == 0x130, "StaStagePostFxState size mismatch");
_Static_assert(offsetof(StaStagePostFxState, distortion_mode) == 0x98, "StaStagePostFxState distortion_mode mismatch");
_Static_assert(offsetof(StaStagePostFxState, primary_lens) == 0xB0, "StaStagePostFxState primary_lens mismatch");
_Static_assert(offsetof(StaStagePostFxState, tint_cur) == 0xF0, "StaStagePostFxState tint_cur mismatch");
_Static_assert(offsetof(StaStagePostFxState, tint_elapsed) == 0x120, "StaStagePostFxState tint_elapsed mismatch");
_Static_assert(sizeof(StaVoiceBankArchiveEntry) == 0x20, "StaVoiceBankArchiveEntry size mismatch");
_Static_assert(sizeof(StaVoiceBankArchiveHeader) == 0x10, "StaVoiceBankArchiveHeader size mismatch");
_Static_assert(sizeof(StaStageLightSlot) == 0x20, "StaStageLightSlot size mismatch");
_Static_assert(sizeof(StaStageLightEntry) == 0x40, "StaStageLightEntry size mismatch");
_Static_assert(sizeof(StaStageLightState) == 0x2110, "StaStageLightState size mismatch");
_Static_assert(offsetof(StaStageLightState, preset_slot) == 0x40, "StaStageLightState preset_slot mismatch");
_Static_assert(offsetof(StaStageLightState, blended_slot) == 0x80, "StaStageLightState blended_slot mismatch");
_Static_assert(offsetof(StaStageLightState, default_slot) == 0xC0, "StaStageLightState default_slot mismatch");
_Static_assert(offsetof(StaStageLightState, banks) == 0x100, "StaStageLightState banks mismatch");
_Static_assert(offsetof(StaStageLightState, cursors) == 0x2100, "StaStageLightState cursors mismatch");
_Static_assert(offsetof(StaStageLightState, counts) == 0x2104, "StaStageLightState counts mismatch");

#endif /* STA_SOUND_VOICE_BANK_TYPES_DEFINED */

#ifndef STA_MAP_WORLD_SECTOR_TYPES_DEFINED
#define STA_MAP_WORLD_SECTOR_TYPES_DEFINED

typedef s32 (*StaWorldSectorFilterFn)(void *model_inst, u32 render_flags);

typedef struct StaWorldSectorPoseNode {
    StaMat44 final_mat;
    u8 pad_40[0xF8];
    u8 flags[8];
} StaWorldSectorPoseNode;

typedef struct StaWorldSectorPoseBank {
    u8 header_pad[0x200];
    StaWorldSectorPoseNode nodes[17];
} StaWorldSectorPoseBank;

typedef struct StaWorldSectorBoundsData {
    StaVec4f min_vec;
    u8 pad_10[0x30];
    StaVec4f max_vec;
    u8 pad_50[0x10];
    StaVec4f ray_start;
    StaVec4f ray_end;
} StaWorldSectorBoundsData;

typedef struct StaWorldSectorModelHeader {
    u8 pad_00[0x10];
    u8 **geom_table;
    u16 bone_count;
    u16 clip_count;
    u8 pad_18[0x28];
} StaWorldSectorModelHeader;

typedef struct StaWorldSectorModelHolder {
    StaWorldSectorModelHeader *model_hdr;
} StaWorldSectorModelHolder;

typedef struct StaWorldSectorModelInst {
    StaWorldSectorModelHolder *holder;
    u32 pad_04;
    u16 clip_id;
    u16 pad_0a;
    f32 cur_time;
    f32 prev_time;
    f32 rate;
} StaWorldSectorModelInst;

typedef struct StaWorldSectorModelHandle {
    StaWorldSectorModelInst *inst;
} StaWorldSectorModelHandle;

typedef struct StaWorldSectorChannelUnit {
    u32 unit_id;
    u8 pad_04[0x88];
    s16 active_slot;
    s16 override_slot;
    u8 pad_90[0xC4];
    u32 *vis_masks;
    u8 pad_158[0x30];
    StaLightRig *light_rigs;
    u8 pad_18c[0x4C];
    u8 active_flags;
    u8 pad_1d9[3];
} StaWorldSectorChannelUnit;

typedef struct StaWorldSectorSlot {
    StaMat44 world_mat;
    StaVec4f local_pos;
    StaVec4f local_rot;
    StaVec4f local_scale;
    StaVec4f anchor_offset;
    u32 render_flags;
    StaWorldSectorModelHandle *model_handle;
    const StaWorldSectorBoundsData *bounds_data;
    StaWorldSectorChannelUnit **channel_ref;
    u32 anim_bank_offset;
    u8 pad_94[8];
    s16 item_id;
    s16 slot_kind;
    f32 fall_velocity;
    u8 lockout_timer;
    u8 pad_a5;
    s8 light_rig_index;
    s8 stage_light_id;
    u8 flags_a8;
    u8 flags_a9;
    u16 sub_key;
    s16 area_flag_index;
    s16 vis_bit;
    f32 floor_y_limit;
    f32 fade_alpha;
    void *sound_node;
    void *sub_sound_node;
    void *bank_nodes[4];
} StaWorldSectorSlot;

typedef struct StaWorldSectorRecordMode1 {
    u8 attr_bytes[4];
    u8 elem_bytes[6];
    u16 value_halves[8];
    u8 tag_bytes[4];
} StaWorldSectorRecordMode1;

typedef struct StaWorldSectorRecordMode2 {
    u8 attr_bytes[4];
    u16 range_halves[2];
    u8 elem_bytes[6];
    u16 value_halves[6];
    u8 tag_bytes[4];
} StaWorldSectorRecordMode2;

typedef struct StaWorldSectorStageRecord {
    u8 pad_00[4];
    u16 model_code;
    u8 category_06;
    u8 subtype_07;
    u16 max_pool_count;
    u16 anim_mode;
    u16 sound_id;
    u16 pad_0e;
    u32 render_flags;
    u8 pad_14[0x0E];
    union {
        StaWorldSectorRecordMode1 mode1;
        StaWorldSectorRecordMode2 mode2;
    } mode_params;
    u16 pad_40;
    u16 ext_code;
    u8 ext_bytes[6];
    u16 ext_halves[3];
    u16 sub_sound_id;
    s8 sub_sound_bone;
    u8 pad_53;
    u16 ext_tail_half;
    u8 ext_flag_56;
    u8 ext_count_57;
    s16 bank_sound_ids[2];
    s8 bank_bone_indices[4];
    StaVec4f local_pos;
    StaVec4f local_rot;
    StaVec4f local_scale;
} StaWorldSectorStageRecord;

typedef struct StaWorldSectorPatchEntry {
    s16 item_id;
    u16 model_code;
    u8 attr_bytes[4];
    u8 category;
    u8 tag_bytes[4];
    u8 ext_flag;
    u16 ext_code;
    u8 elem_bytes[6];
    u16 pad_16;
    u16 value_halves[8];
    u8 ext_bytes[6];
    u16 pad_2e;
    u16 ext_halves[6];
    u8 ext_count;
    u8 subtype;
    u16 pad_3e;
} StaWorldSectorPatchEntry;

typedef struct StaWorldSectorPatchTable {
    u32 pad_00;
    u32 entry_count;
    u32 pad_08[2];
    StaWorldSectorPatchEntry entries[1];
} StaWorldSectorPatchTable;

typedef struct StaWorldSectorEffectEntry {
    u8 transform_data[0x18];
    s32 item_id;
    u16 sub_key;
    u16 pad_1e;
    u8 flags;
    u8 pad_21;
    u16 vis_bit;
    u32 pad_24;
} StaWorldSectorEffectEntry;

typedef struct StaWorldSectorEventDesc {
    u8 pad_00[8];
    u16 event_kind;
    u16 hit_flag;
} StaWorldSectorEventDesc;

typedef struct StaWorldSectorRayHit {
    StaVec4f position;
    u8 pad_10[0x14];
    u32 hit_found;
    u8 pad_28[0x18];
} StaWorldSectorRayHit;

typedef struct StaWorldSectorChunkHdr {
    u32 magic;
    u8 pad_04[0x18];
    u32 name_size;
    u8 payload[1];
} StaWorldSectorChunkHdr;

typedef struct StaWorldSectorSlotRegistry {
    s16 area_item_counts[2];
    s16 channel_item_counts[2];
    StaAreaStageItemSlot *channel_items[2][16];
} StaWorldSectorSlotRegistry;

_Static_assert(sizeof(StaWorldSectorPoseNode) == 0x140, "StaWorldSectorPoseNode size mismatch");
_Static_assert(offsetof(StaWorldSectorPoseNode, flags) == 0x138, "StaWorldSectorPoseNode flags mismatch");
_Static_assert(offsetof(StaWorldSectorPoseBank, nodes) == 0x200, "StaWorldSectorPoseBank nodes mismatch");
_Static_assert(sizeof(StaWorldSectorBoundsData) == 0x80, "StaWorldSectorBoundsData size mismatch");
_Static_assert(offsetof(StaWorldSectorBoundsData, max_vec) == 0x40, "StaWorldSectorBoundsData max_vec mismatch");
_Static_assert(offsetof(StaWorldSectorBoundsData, ray_start) == 0x60, "StaWorldSectorBoundsData ray_start mismatch");
_Static_assert(offsetof(StaWorldSectorBoundsData, ray_end) == 0x70, "StaWorldSectorBoundsData ray_end mismatch");
_Static_assert(sizeof(StaWorldSectorRecordMode1) == 0x1E, "StaWorldSectorRecordMode1 size mismatch");
_Static_assert(sizeof(StaWorldSectorRecordMode2) == 0x1E, "StaWorldSectorRecordMode2 size mismatch");
_Static_assert(sizeof(StaWorldSectorStageRecord) == 0x90, "StaWorldSectorStageRecord size mismatch");
_Static_assert(offsetof(StaWorldSectorStageRecord, render_flags) == 0x10, "StaWorldSectorStageRecord render_flags mismatch");
_Static_assert(offsetof(StaWorldSectorStageRecord, mode_params) == 0x22, "StaWorldSectorStageRecord mode_params mismatch");
_Static_assert(offsetof(StaWorldSectorStageRecord, sub_sound_id) == 0x50, "StaWorldSectorStageRecord sub_sound_id mismatch");
_Static_assert(offsetof(StaWorldSectorStageRecord, sub_sound_bone) == 0x52, "StaWorldSectorStageRecord sub_sound_bone mismatch");
_Static_assert(offsetof(StaWorldSectorStageRecord, bank_bone_indices) == 0x5C, "StaWorldSectorStageRecord bank_bone_indices mismatch");
_Static_assert(offsetof(StaWorldSectorStageRecord, local_pos) == 0x60, "StaWorldSectorStageRecord local_pos mismatch");
_Static_assert(sizeof(StaWorldSectorPatchEntry) == 0x40, "StaWorldSectorPatchEntry size mismatch");
_Static_assert(offsetof(StaWorldSectorPatchTable, entries) == 0x10, "StaWorldSectorPatchTable entries mismatch");
_Static_assert(sizeof(StaWorldSectorEffectEntry) == 0x28, "StaWorldSectorEffectEntry size mismatch");
_Static_assert(offsetof(StaWorldSectorEventDesc, event_kind) == 0x8, "StaWorldSectorEventDesc event_kind mismatch");
_Static_assert(sizeof(StaWorldSectorRayHit) == 0x40, "StaWorldSectorRayHit size mismatch");
_Static_assert(offsetof(StaWorldSectorRayHit, hit_found) == 0x24, "StaWorldSectorRayHit hit_found mismatch");
_Static_assert(offsetof(StaWorldSectorChunkHdr, name_size) == 0x1C, "StaWorldSectorChunkHdr name_size mismatch");
_Static_assert(offsetof(StaWorldSectorChunkHdr, payload) == 0x20, "StaWorldSectorChunkHdr payload mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaWorldSectorModelHeader) == 0x40, "StaWorldSectorModelHeader size mismatch");
_Static_assert(offsetof(StaWorldSectorModelHeader, geom_table) == 0x10, "StaWorldSectorModelHeader geom_table mismatch");
_Static_assert(offsetof(StaWorldSectorModelHeader, bone_count) == 0x14, "StaWorldSectorModelHeader bone_count mismatch");
_Static_assert(offsetof(StaWorldSectorModelHeader, clip_count) == 0x16, "StaWorldSectorModelHeader clip_count mismatch");
_Static_assert(sizeof(StaWorldSectorModelInst) == 0x18, "StaWorldSectorModelInst size mismatch");
_Static_assert(sizeof(StaWorldSectorChannelUnit) == 0x1DC, "StaWorldSectorChannelUnit size mismatch");
_Static_assert(offsetof(StaWorldSectorChannelUnit, vis_masks) == 0x154, "StaWorldSectorChannelUnit vis_masks mismatch");
_Static_assert(offsetof(StaWorldSectorChannelUnit, light_rigs) == 0x188, "StaWorldSectorChannelUnit light_rigs mismatch");
_Static_assert(offsetof(StaWorldSectorChannelUnit, active_flags) == 0x1D8, "StaWorldSectorChannelUnit active_flags mismatch");
_Static_assert(sizeof(StaWorldSectorSlot) == 0xD0, "StaWorldSectorSlot size mismatch");
_Static_assert(offsetof(StaWorldSectorSlot, model_handle) == 0x84, "StaWorldSectorSlot model_handle mismatch");
_Static_assert(offsetof(StaWorldSectorSlot, bounds_data) == 0x88, "StaWorldSectorSlot bounds_data mismatch");
_Static_assert(offsetof(StaWorldSectorSlot, channel_ref) == 0x8C, "StaWorldSectorSlot channel_ref mismatch");
_Static_assert(offsetof(StaWorldSectorSlot, item_id) == 0x9C, "StaWorldSectorSlot item_id mismatch");
_Static_assert(offsetof(StaWorldSectorSlot, flags_a8) == 0xA8, "StaWorldSectorSlot flags_a8 mismatch");
_Static_assert(offsetof(StaWorldSectorSlot, fade_alpha) == 0xB4, "StaWorldSectorSlot fade_alpha mismatch");
_Static_assert(sizeof(StaWorldSectorSlotRegistry) == 0x88, "StaWorldSectorSlotRegistry size mismatch");
#endif

#endif /* STA_MAP_WORLD_SECTOR_TYPES_DEFINED */

#ifndef STA_PLAYER_COMBAT_OPS_TYPES_DEFINED
#define STA_PLAYER_COMBAT_OPS_TYPES_DEFINED

typedef struct StaPlayerCombatOpsSurface {
    u8 padding_00[0x0C];
    u8 surface_flags;
    u8 surface_mode;
    u8 padding_0e[0x02];
    StaVec3f surface_normal;
} StaPlayerCombatOpsSurface;

typedef struct StaPlayerCombatOpsTraceHit {
    StaVec4f hit_pos;
    StaVec4f hit_normal;
    u32 padding_20;
    u32 hit_valid;
    u32 padding_28;
    const StaPlayerCombatOpsSurface *hit_surface;
    u8 padding_30[0x10];
} StaPlayerCombatOpsTraceHit;

typedef struct StaPlayerCombatOpsMotionState {
    u8 padding_000[0x18];
    StaCameraOwnerSheet *owner_sheet;
    u8 padding_01c[0x24];
    StaVec4f world_position;
    StaVec4f velocity_vec;
    u8 padding_060[0xD0];
    StaPlayerCombatOpsTraceHit probe_hit;
    u8 padding_170[0x210];
    f32 head_bob_value;
    f32 head_bob_vert;
    f32 head_bob_phase;
    u32 head_bob_step;
    StaPadToggleState *toggle_state;
    s8 primary_gauge_max;
    s8 secondary_gauge_max;
    s8 primary_gauge_cur;
    s8 secondary_gauge_cur;
    s16 primary_gauge_tick;
    s16 secondary_gauge_tick;
    u8 active_weapon_kind;
    u8 lean_step_flags;
    u16 climb_state_bits;
    u16 air_state_bits;
    u8 footstep_flags;
    u8 padding_3a3;
    f32 roll_angle_rad;
    u8 padding_3a8[0x17];
    u8 wall_climb_state;
    u8 padding_3c0[0x0C];
    s8 unarmed_action_dir;
    s8 swing_hand_dir;
    u8 padding_3ce[0x07];
    u8 action_mode;
    u8 action_status_flags;
    u8 padding_3d7[0x09];
    u16 gauge_tick_slots[8];
    u8 padding_3f0[0x38];
    f32 move_speed_blend;
    f32 turn_rate_blend;
    u8 padding_430[0x24];
    f32 prev_head_bob;
    u8 padding_458[0x68];
} StaPlayerCombatOpsMotionState;

typedef struct StaPlayerCombatOpsSheet {
    u8 padding_000[0x180];
    StaPlayerCombatOpsMotionState motion_state;
} StaPlayerCombatOpsSheet;

typedef struct StaPlayerCombatOpsSession {
    u8 padding_000[0x518];
    StaPlayerCombatOpsSheet *sheet;
} StaPlayerCombatOpsSession;

_Static_assert(sizeof(StaPlayerCombatOpsSurface) == 0x1C, "StaPlayerCombatOpsSurface size mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsSurface, surface_flags) == 0x0C, "StaPlayerCombatOpsSurface surface_flags mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsSurface, surface_mode) == 0x0D, "StaPlayerCombatOpsSurface surface_mode mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsSurface, surface_normal) == 0x10, "StaPlayerCombatOpsSurface surface_normal mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaPlayerCombatOpsTraceHit) == 0x40, "StaPlayerCombatOpsTraceHit size mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsTraceHit, hit_valid) == 0x24, "StaPlayerCombatOpsTraceHit hit_valid mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsTraceHit, hit_surface) == 0x2C, "StaPlayerCombatOpsTraceHit hit_surface mismatch");
_Static_assert(sizeof(StaPlayerCombatOpsMotionState) == 0x4C0, "StaPlayerCombatOpsMotionState size mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, owner_sheet) == 0x018, "StaPlayerCombatOpsMotionState owner_sheet mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, world_position) == 0x040, "StaPlayerCombatOpsMotionState world_position mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, velocity_vec) == 0x050, "StaPlayerCombatOpsMotionState velocity_vec mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, probe_hit) == 0x130, "StaPlayerCombatOpsMotionState probe_hit mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, head_bob_value) == 0x380, "StaPlayerCombatOpsMotionState head_bob_value mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, toggle_state) == 0x390, "StaPlayerCombatOpsMotionState toggle_state mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, primary_gauge_cur) == 0x396, "StaPlayerCombatOpsMotionState primary_gauge_cur mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, active_weapon_kind) == 0x39C, "StaPlayerCombatOpsMotionState active_weapon_kind mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, climb_state_bits) == 0x39E, "StaPlayerCombatOpsMotionState climb_state_bits mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, air_state_bits) == 0x3A0, "StaPlayerCombatOpsMotionState air_state_bits mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, footstep_flags) == 0x3A2, "StaPlayerCombatOpsMotionState footstep_flags mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, roll_angle_rad) == 0x3A4, "StaPlayerCombatOpsMotionState roll_angle_rad mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, wall_climb_state) == 0x3BF, "StaPlayerCombatOpsMotionState wall_climb_state mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, unarmed_action_dir) == 0x3CC, "StaPlayerCombatOpsMotionState unarmed_action_dir mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, swing_hand_dir) == 0x3CD, "StaPlayerCombatOpsMotionState swing_hand_dir mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, action_mode) == 0x3D5, "StaPlayerCombatOpsMotionState action_mode mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, gauge_tick_slots) == 0x3E0, "StaPlayerCombatOpsMotionState gauge_tick_slots mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, move_speed_blend) == 0x428, "StaPlayerCombatOpsMotionState move_speed_blend mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, turn_rate_blend) == 0x42C, "StaPlayerCombatOpsMotionState turn_rate_blend mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsMotionState, prev_head_bob) == 0x454, "StaPlayerCombatOpsMotionState prev_head_bob mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsSheet, motion_state) == 0x180, "StaPlayerCombatOpsSheet motion_state mismatch");
_Static_assert(offsetof(StaPlayerCombatOpsSession, sheet) == 0x518, "StaPlayerCombatOpsSession sheet mismatch");
#endif

#endif /* STA_PLAYER_COMBAT_OPS_TYPES_DEFINED */

#ifndef STA_PLAYER_EQUIP_OPS_TYPES_DEFINED
#define STA_PLAYER_EQUIP_OPS_TYPES_DEFINED

typedef struct StaEquipOpsToggleState {
    s16 max_hp;
    s16 max_mp;
    s16 cur_hp;
    s16 cur_mp;
    u8 padding_08[0x4];
    s16 item_one_mirror;
    u8 padding_0e[0x12];
    s16 base_attrs[8];
    u32 status_active[7];
    u8 padding_4c[0x4];
    u32 status_inhibit[7];
    u8 padding_6c[0x4];
    u16 aux_timers[6];
    u8 padding_7c[0x4];
    s16 equip_slots[10];
    u8 hand_flags;
    u8 padding_95[0xB];
    StaPadToggleItemEntry item_entries[1024];
} StaEquipOpsToggleState;

typedef struct StaEquipOpsItemDef {
    u8 padding_00[0xA];
    u16 category;
    u8 padding_0c[0x14];
    u16 kind_id;
    s16 hp_restore;
    s16 mp_restore;
    u8 usable_flags_low;
    u8 usable_flags_high;
    u8 padding_28;
    u8 use_kind;
    u8 max_ammo_per_pack;
    u8 padding_2b[0x11];
    u8 max_durability;
    u8 padding_3d;
    u8 wear_step_cap;
    u8 gauge_cap;
    u8 padding_40[0x50];
} StaEquipOpsItemDef;

typedef struct StaEquipOpsOverlayNode {
    StaMat44 world_matrix;
    StaVec4f interp_origin;
    u8 padding_50[0x3C];
    void **anchor_ref;
    u8 padding_90[0x0C];
    s16 item_id;
    u8 padding_9e[0x0A];
    u8 flags_primary;
    u8 padding_a9[0x27];
} StaEquipOpsOverlayNode;

typedef struct StaEquipOpsMotionState {
    u8 padding_000[0x390];
    StaEquipOpsToggleState *toggle_state;
    u8 padding_394[0x8C];
    s8 status_cue_kind;
    s8 status_cue_tier;
    u8 padding_422[0x9E];
} StaEquipOpsMotionState;

_Static_assert(sizeof(StaEquipOpsToggleState) == 0x10A0, "StaEquipOpsToggleState size mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, item_one_mirror) == 0xC, "StaEquipOpsToggleState item_one_mirror mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, base_attrs) == 0x20, "StaEquipOpsToggleState base_attrs mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, status_active) == 0x30, "StaEquipOpsToggleState status_active mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, status_inhibit) == 0x50, "StaEquipOpsToggleState status_inhibit mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, aux_timers) == 0x70, "StaEquipOpsToggleState aux_timers mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, equip_slots) == 0x80, "StaEquipOpsToggleState equip_slots mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, hand_flags) == 0x94, "StaEquipOpsToggleState hand_flags mismatch");
_Static_assert(offsetof(StaEquipOpsToggleState, item_entries) == 0xA0, "StaEquipOpsToggleState item_entries mismatch");
_Static_assert(sizeof(StaEquipOpsItemDef) == 0x90, "StaEquipOpsItemDef size mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, category) == 0xA, "StaEquipOpsItemDef category mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, kind_id) == 0x20, "StaEquipOpsItemDef kind_id mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, hp_restore) == 0x22, "StaEquipOpsItemDef hp_restore mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, usable_flags_low) == 0x26, "StaEquipOpsItemDef usable_flags_low mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, use_kind) == 0x29, "StaEquipOpsItemDef use_kind mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, max_ammo_per_pack) == 0x2A, "StaEquipOpsItemDef max_ammo_per_pack mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, max_durability) == 0x3C, "StaEquipOpsItemDef max_durability mismatch");
_Static_assert(offsetof(StaEquipOpsItemDef, gauge_cap) == 0x3F, "StaEquipOpsItemDef gauge_cap mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaEquipOpsOverlayNode) == 0xD0, "StaEquipOpsOverlayNode size mismatch");
_Static_assert(offsetof(StaEquipOpsOverlayNode, interp_origin) == 0x40, "StaEquipOpsOverlayNode interp_origin mismatch");
_Static_assert(offsetof(StaEquipOpsOverlayNode, anchor_ref) == 0x8C, "StaEquipOpsOverlayNode anchor_ref mismatch");
_Static_assert(offsetof(StaEquipOpsOverlayNode, item_id) == 0x9C, "StaEquipOpsOverlayNode item_id mismatch");
_Static_assert(offsetof(StaEquipOpsOverlayNode, flags_primary) == 0xA8, "StaEquipOpsOverlayNode flags_primary mismatch");
_Static_assert(sizeof(StaEquipOpsMotionState) == 0x4C0, "StaEquipOpsMotionState size mismatch");
_Static_assert(offsetof(StaEquipOpsMotionState, toggle_state) == 0x390, "StaEquipOpsMotionState toggle_state mismatch");
_Static_assert(offsetof(StaEquipOpsMotionState, status_cue_kind) == 0x420, "StaEquipOpsMotionState status_cue_kind mismatch");
_Static_assert(offsetof(StaEquipOpsMotionState, status_cue_tier) == 0x421, "StaEquipOpsMotionState status_cue_tier mismatch");
#endif

#endif /* STA_PLAYER_EQUIP_OPS_TYPES_DEFINED */

#ifndef STA_PLAYER_MOVE_TYPES_DEFINED
#define STA_PLAYER_MOVE_TYPES_DEFINED

typedef struct StaPlayerMoveOverlaySpec {
    u8 red;
    u8 green;
    u8 blue;
    u8 base_alpha;
    u8 low_alpha;
    u8 high_alpha;
    u8 enabled;
    u8 reserved_pad;
} StaPlayerMoveOverlaySpec;

typedef struct StaPlayerMoveRayOwner {
    StaVec3f ray_origin;
    f32 ray_radius;
    StaVec4f ray_target;
    u8 reserved_body[0x40];
    u32 group_draw_flags;
    u8 reserved_tail[0x1DC];
    u32 base_pass_flags;
} StaPlayerMoveRayOwner;

typedef struct StaPlayerMoveEquipSlot {
    u8 reserved_head[0x160];
    u8 slot_state_flags;
    u8 reserved_mid[0x3];
    StaSceneNode *scene_node;
    u8 reserved_tail[0x8];
} StaPlayerMoveEquipSlot;

typedef struct StaPlayerMoveEquipNode {
    u8 reserved_head[0xA8];
    u8 primary_flags;
    u8 secondary_flags;
} StaPlayerMoveEquipNode;

typedef struct StaPlayerMoveChannelBlock {
    u8 header_bytes[0x10];
    StaLightRig inline_light_rig;
    u8 reserved_mid[0x10];
    StaAnimPoseNode nodes[32];
} StaPlayerMoveChannelBlock;

typedef struct StaPlayerMoveAnimInst {
    const StaPortalModelTriple *model_triple;
    u8 reserved_mid[0x20];
    u8 playback_flags;
} StaPlayerMoveAnimInst;

typedef struct StaPlayerMoveAnimSlot {
    StaPlayerMoveAnimInst *anim_inst;
} StaPlayerMoveAnimSlot;

typedef struct StaPlayerMoveSurfaceDesc {
    u8 reserved_head[0xC];
    u8 surface_sub_kind;
    u8 surface_type_flags;
} StaPlayerMoveSurfaceDesc;

typedef struct StaPlayerMoveTraceHit {
    StaVec4f hit_pos;
    StaVec4f hit_normal;
    u32 reserved_20;
    s32 hit_found;
    u32 reserved_28;
    const StaPlayerMoveSurfaceDesc *hit_surface;
    u8 reserved_30[0x10];
} StaPlayerMoveTraceHit;

typedef struct StaPlayerMoveActivePolygon {
    u8 reserved_head[0x1E];
    s16 transition_index;
    u8 reserved_20;
    s8 fallback_light_index;
    s8 primary_light_index;
    u8 reserved_23[0x5];
    u8 transition_flags;
} StaPlayerMoveActivePolygon;

typedef struct StaPlayerMoveTransitionEntry {
    u8 bytes[8];
} StaPlayerMoveTransitionEntry;

typedef struct StaPlayerMoveChannelInfo {
    u8 reserved_head[0x36];
    StaPlayerMoveTransitionEntry transitions[16];
    u8 fog_color_bytes[4];
    u8 reserved_ba[4];
    u16 sky_pitch_raw;
    u16 sky_yaw_raw;
    u8 overlay_alpha_target;
} StaPlayerMoveChannelInfo;

typedef struct StaPlayerMoveChannelUnit {
    u32 unit_id;
    u8 reserved_04[0x6A];
    u16 portal_count;
    u8 reserved_70[0xE8];
    const StaPlayerMoveChannelInfo *channel_info;
    u8 reserved_15c[0x2C];
    const StaLightRig *light_rigs;
} StaPlayerMoveChannelUnit;

typedef struct StaPlayerMovePoseAux {
    u8 reserved_head[0x26];
    s16 transition_index;
} StaPlayerMovePoseAux;

typedef struct StaPlayerMovePoseBlock {
    u8 reserved_00[0x14];
    f32 eye_height;
    u8 reserved_18[0xA8];
    StaPlayerMoveChannelUnit *channel_unit;
    u8 reserved_c4[0x4];
    const StaPlayerMovePoseAux *pose_aux;
    u8 reserved_cc[0x34];
    StaVec4f aim_origin;
} StaPlayerMovePoseBlock;

typedef struct StaPlayerMoveViewPose {
    StaVec4f origin_position;
    u8 reserved_10[0x10];
    f32 pitch_rad;
    f32 yaw_rad;
} StaPlayerMoveViewPose;

typedef struct StaPlayerMoveMotionState {
    u8 reserved_000[0x10];
    StaPlayerMovePoseBlock *pose_block;
    u8 reserved_014[0x4];
    StaPlayerMoveViewPose *view_pose;
    u8 reserved_01c[0x24];
    StaVec4f world_position;
    StaVec4f velocity_vec;
    u8 reserved_060[0x70];
    StaPlayerMoveTraceHit sweep_hit;
    u8 reserved_110[0x20];
    StaPlayerMoveTraceHit probe_hit;
    u8 reserved_170[0x204];
    f32 stamina_drain_timer;
    u8 reserved_378[0x4];
    f32 focus_blend_factor;
    u8 reserved_380[0x10];
    StaPadToggleState *toggle_state;
    s8 stat_monitor_a;
    s8 stat_monitor_b;
    u8 weapon_sub_kind;
    u8 reserved_397[0x5];
    u8 active_weapon_kind;
    u8 control_bits_high;
    u16 climb_state_half;
    u16 motion_state_half;
    u8 motion_mode_flags;
    u8 reserved_3a3;
    f32 recoil_pitch_offset;
    u8 reserved_3a8[0x4];
    u8 ripple_cooldown_timer;
    u8 step_flag_alpha;
    u8 step_flag_beta;
    u8 input_lock_timer;
    void *reticle_tex_main;
    void *reticle_tex_alt;
    s16 cached_right_item_id;
    s16 cached_left_item_id;
    s16 cached_extra_item_id;
    u8 damage_flash_timer;
    u8 wall_climb_surface_id;
    StaPlayerMoveEquipNode *primary_hand_node;
    StaPlayerMoveEquipNode *secondary_hand_node;
    StaPlayerMoveEquipNode *equip_extra_node;
    s8 swing_param_alpha;
    s8 swing_hand_dir;
    s8 swing_queued_dir;
    s8 swing_step_kind;
    f32 weapon_fov_offset;
    u8 guard_active_flag;
    u8 action_status_flags;
    u8 action_anim_flags;
    u8 reserved_3d7[0x19];
    StaVec4f saved_impulse_vec;
    StaVec4f focus_target_pos;
    u8 reserved_410[0xE];
    u16 fall_recovery_timer;
    s8 overlay_effect_kind;
    s8 overlay_effect_mode;
    u16 overlay_effect_timer;
    u8 reserved_424[0xC];
    f32 shake_offset_x;
    f32 shake_offset_y;
    f32 shake_amp_x;
    f32 shake_amp_y;
    f32 shake_decay;
    f32 shake_duration;
    void *hud_tex_slots[3];
    u8 reserved_454[0x6C];
} StaPlayerMoveMotionState;

typedef struct StaPlayerMoveSheet {
    u8 reserved_000[0x24];
    f32 facing_yaw_rad;
    u8 reserved_028[0x88];
    StaPlayerMoveAnimSlot *anim_slot;
    u8 reserved_0b4[0xCC];
    StaPlayerMoveMotionState motion;
} StaPlayerMoveSheet;

typedef struct StaPlayerMoveSession {
    u8 reserved_000[0x78];
    s32 part_count;
    u8 reserved_07c[0x11E];
    u8 part_slots_a[0x100];
    u8 part_slots_b[0x216];
    const StaPlayerMoveRayOwner *base_part_slot;
    const StaPlayerMoveRayOwner *part_slots[25];
    StaPlayerMoveSheet *sheet;
    StaPlayerMoveEquipSlot *equip_slots;
    u8 reserved_520[0x80];
    u16 view_flags_half;
} StaPlayerMoveSession;

_Static_assert(sizeof(StaPlayerMoveOverlaySpec) == 0x8, "StaPlayerMoveOverlaySpec size mismatch");
_Static_assert(offsetof(StaPlayerMoveRayOwner, ray_radius) == 0xC, "StaPlayerMoveRayOwner ray_radius mismatch");
_Static_assert(offsetof(StaPlayerMoveRayOwner, ray_target) == 0x10, "StaPlayerMoveRayOwner ray_target mismatch");
_Static_assert(offsetof(StaPlayerMoveRayOwner, group_draw_flags) == 0x60, "StaPlayerMoveRayOwner group_draw_flags mismatch");
_Static_assert(offsetof(StaPlayerMoveRayOwner, base_pass_flags) == 0x240, "StaPlayerMoveRayOwner base_pass_flags mismatch");
_Static_assert(offsetof(StaPlayerMoveEquipNode, primary_flags) == 0xA8, "StaPlayerMoveEquipNode primary_flags mismatch");
_Static_assert(offsetof(StaPlayerMoveEquipNode, secondary_flags) == 0xA9, "StaPlayerMoveEquipNode secondary_flags mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelBlock, inline_light_rig) == 0x10, "StaPlayerMoveChannelBlock inline_light_rig mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelBlock, nodes) == 0xC0, "StaPlayerMoveChannelBlock nodes mismatch");
_Static_assert(offsetof(StaPlayerMoveSurfaceDesc, surface_sub_kind) == 0xC, "StaPlayerMoveSurfaceDesc surface_sub_kind mismatch");
_Static_assert(offsetof(StaPlayerMoveSurfaceDesc, surface_type_flags) == 0xD, "StaPlayerMoveSurfaceDesc surface_type_flags mismatch");
_Static_assert(offsetof(StaPlayerMoveActivePolygon, transition_index) == 0x1E, "StaPlayerMoveActivePolygon transition_index mismatch");
_Static_assert(offsetof(StaPlayerMoveActivePolygon, primary_light_index) == 0x22, "StaPlayerMoveActivePolygon primary_light_index mismatch");
_Static_assert(offsetof(StaPlayerMoveActivePolygon, transition_flags) == 0x28, "StaPlayerMoveActivePolygon transition_flags mismatch");
_Static_assert(sizeof(StaPlayerMoveTransitionEntry) == 0x8, "StaPlayerMoveTransitionEntry size mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelInfo, transitions) == 0x36, "StaPlayerMoveChannelInfo transitions mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelInfo, fog_color_bytes) == 0xB6, "StaPlayerMoveChannelInfo fog_color_bytes mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelInfo, sky_pitch_raw) == 0xBE, "StaPlayerMoveChannelInfo sky_pitch_raw mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelInfo, sky_yaw_raw) == 0xC0, "StaPlayerMoveChannelInfo sky_yaw_raw mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelInfo, overlay_alpha_target) == 0xC2, "StaPlayerMoveChannelInfo overlay_alpha_target mismatch");
_Static_assert(offsetof(StaPlayerMovePoseAux, transition_index) == 0x26, "StaPlayerMovePoseAux transition_index mismatch");
_Static_assert(offsetof(StaPlayerMoveViewPose, pitch_rad) == 0x20, "StaPlayerMoveViewPose pitch_rad mismatch");
_Static_assert(offsetof(StaPlayerMoveViewPose, yaw_rad) == 0x24, "StaPlayerMoveViewPose yaw_rad mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaPlayerMoveEquipSlot) == 0x170, "StaPlayerMoveEquipSlot size mismatch");
_Static_assert(offsetof(StaPlayerMoveEquipSlot, slot_state_flags) == 0x160, "StaPlayerMoveEquipSlot slot_state_flags mismatch");
_Static_assert(offsetof(StaPlayerMoveEquipSlot, scene_node) == 0x164, "StaPlayerMoveEquipSlot scene_node mismatch");
_Static_assert(offsetof(StaPlayerMoveAnimInst, playback_flags) == 0x24, "StaPlayerMoveAnimInst playback_flags mismatch");
_Static_assert(sizeof(StaPlayerMoveTraceHit) == 0x40, "StaPlayerMoveTraceHit size mismatch");
_Static_assert(offsetof(StaPlayerMoveTraceHit, hit_found) == 0x24, "StaPlayerMoveTraceHit hit_found mismatch");
_Static_assert(offsetof(StaPlayerMoveTraceHit, hit_surface) == 0x2C, "StaPlayerMoveTraceHit hit_surface mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelUnit, portal_count) == 0x6E, "StaPlayerMoveChannelUnit portal_count mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelUnit, channel_info) == 0x158, "StaPlayerMoveChannelUnit channel_info mismatch");
_Static_assert(offsetof(StaPlayerMoveChannelUnit, light_rigs) == 0x188, "StaPlayerMoveChannelUnit light_rigs mismatch");
_Static_assert(offsetof(StaPlayerMovePoseBlock, eye_height) == 0x14, "StaPlayerMovePoseBlock eye_height mismatch");
_Static_assert(offsetof(StaPlayerMovePoseBlock, channel_unit) == 0xC0, "StaPlayerMovePoseBlock channel_unit mismatch");
_Static_assert(offsetof(StaPlayerMovePoseBlock, pose_aux) == 0xC8, "StaPlayerMovePoseBlock pose_aux mismatch");
_Static_assert(offsetof(StaPlayerMovePoseBlock, aim_origin) == 0x100, "StaPlayerMovePoseBlock aim_origin mismatch");
_Static_assert(sizeof(StaPlayerMoveMotionState) == 0x4C0, "StaPlayerMoveMotionState size mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, pose_block) == 0x10, "StaPlayerMoveMotionState pose_block mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, view_pose) == 0x18, "StaPlayerMoveMotionState view_pose mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, world_position) == 0x40, "StaPlayerMoveMotionState world_position mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, sweep_hit) == 0xD0, "StaPlayerMoveMotionState sweep_hit mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, probe_hit) == 0x130, "StaPlayerMoveMotionState probe_hit mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, toggle_state) == 0x390, "StaPlayerMoveMotionState toggle_state mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, active_weapon_kind) == 0x39C, "StaPlayerMoveMotionState active_weapon_kind mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, control_bits_high) == 0x39D, "StaPlayerMoveMotionState control_bits_high mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, climb_state_half) == 0x39E, "StaPlayerMoveMotionState climb_state_half mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, motion_state_half) == 0x3A0, "StaPlayerMoveMotionState motion_state_half mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, primary_hand_node) == 0x3C0, "StaPlayerMoveMotionState primary_hand_node mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, weapon_fov_offset) == 0x3D0, "StaPlayerMoveMotionState weapon_fov_offset mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, overlay_effect_kind) == 0x420, "StaPlayerMoveMotionState overlay_effect_kind mismatch");
_Static_assert(offsetof(StaPlayerMoveMotionState, hud_tex_slots) == 0x448, "StaPlayerMoveMotionState hud_tex_slots mismatch");
_Static_assert(offsetof(StaPlayerMoveSheet, facing_yaw_rad) == 0x24, "StaPlayerMoveSheet facing_yaw_rad mismatch");
_Static_assert(offsetof(StaPlayerMoveSheet, anim_slot) == 0xB0, "StaPlayerMoveSheet anim_slot mismatch");
_Static_assert(offsetof(StaPlayerMoveSheet, motion) == 0x180, "StaPlayerMoveSheet motion mismatch");
_Static_assert(offsetof(StaPlayerMoveSession, part_count) == 0x78, "StaPlayerMoveSession part_count mismatch");
_Static_assert(offsetof(StaPlayerMoveSession, base_part_slot) == 0x4B0, "StaPlayerMoveSession base_part_slot mismatch");
_Static_assert(offsetof(StaPlayerMoveSession, part_slots) == 0x4B4, "StaPlayerMoveSession part_slots mismatch");
_Static_assert(offsetof(StaPlayerMoveSession, sheet) == 0x518, "StaPlayerMoveSession sheet mismatch");
_Static_assert(offsetof(StaPlayerMoveSession, equip_slots) == 0x51C, "StaPlayerMoveSession equip_slots mismatch");
_Static_assert(offsetof(StaPlayerMoveSession, view_flags_half) == 0x5A0, "StaPlayerMoveSession view_flags_half mismatch");
#endif

#endif /* STA_PLAYER_MOVE_TYPES_DEFINED */

#ifndef STA_UI_DIALOG_PANEL_TYPES_DEFINED
#define STA_UI_DIALOG_PANEL_TYPES_DEFINED

typedef struct StaDialogItemRecord {
    u8 padding_00[0x06];
    u8 upgrade_cost;
    u8 identify_cost;
    u8 padding_08[0x02];
    u16 entry_mode;
    u8 padding_0c[0x14];
    u16 equip_category;
    u8 padding_22[0x1A];
    u8 max_durability;
    u8 repair_unit_cost;
    u8 padding_3e[0x52];
} StaDialogItemRecord;

typedef struct StaDialogSaveEntry {
    u8 padding_00[0x02];
    u8 stock_limit;
    u8 padding_03;
    u8 stored_count;
    u8 slot_state;
} StaDialogSaveEntry;

typedef struct StaDialogStageEntry {
    u8 durability_pct;
    u8 padding_01;
    u8 carried_count;
    u8 padding_03;
} StaDialogStageEntry;

typedef struct StaDialogStatBlock {
    s16 values[8];
} StaDialogStatBlock;

typedef struct StaDialogMotionSnapshot {
    u8 padding_00[0x460];
    StaDialogStatBlock primary_stats;
    StaDialogStatBlock secondary_stats;
} StaDialogMotionSnapshot;

typedef struct StaDialogIntroEntry {
    u32 tex_group_index;
    u8 padding_04[0x38];
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} StaDialogIntroEntry;

typedef struct StaDialogIntroGroup {
    u32 entry_count;
    StaDialogIntroEntry *entries;
} StaDialogIntroGroup;

typedef struct StaDialogIntroSlot {
    u8 padding_00[0x08];
    StaDialogIntroGroup *intro_group;
} StaDialogIntroSlot;

_Static_assert(sizeof(StaDialogItemRecord) == 0x90, "StaDialogItemRecord size mismatch");
_Static_assert(offsetof(StaDialogItemRecord, upgrade_cost) == 0x06, "StaDialogItemRecord upgrade_cost mismatch");
_Static_assert(offsetof(StaDialogItemRecord, identify_cost) == 0x07, "StaDialogItemRecord identify_cost mismatch");
_Static_assert(offsetof(StaDialogItemRecord, entry_mode) == 0x0A, "StaDialogItemRecord entry_mode mismatch");
_Static_assert(offsetof(StaDialogItemRecord, equip_category) == 0x20, "StaDialogItemRecord equip_category mismatch");
_Static_assert(offsetof(StaDialogItemRecord, max_durability) == 0x3C, "StaDialogItemRecord max_durability mismatch");
_Static_assert(offsetof(StaDialogItemRecord, repair_unit_cost) == 0x3D, "StaDialogItemRecord repair_unit_cost mismatch");
_Static_assert(sizeof(StaDialogSaveEntry) == 0x06, "StaDialogSaveEntry size mismatch");
_Static_assert(offsetof(StaDialogSaveEntry, stock_limit) == 0x02, "StaDialogSaveEntry stock_limit mismatch");
_Static_assert(offsetof(StaDialogSaveEntry, stored_count) == 0x04, "StaDialogSaveEntry stored_count mismatch");
_Static_assert(offsetof(StaDialogSaveEntry, slot_state) == 0x05, "StaDialogSaveEntry slot_state mismatch");
_Static_assert(sizeof(StaDialogStageEntry) == 0x04, "StaDialogStageEntry size mismatch");
_Static_assert(offsetof(StaDialogStageEntry, durability_pct) == 0x00, "StaDialogStageEntry durability_pct mismatch");
_Static_assert(offsetof(StaDialogStageEntry, carried_count) == 0x02, "StaDialogStageEntry carried_count mismatch");
_Static_assert(sizeof(StaDialogStatBlock) == 0x10, "StaDialogStatBlock size mismatch");
_Static_assert(sizeof(StaDialogMotionSnapshot) == 0x480, "StaDialogMotionSnapshot size mismatch");
_Static_assert(offsetof(StaDialogMotionSnapshot, primary_stats) == 0x460, "StaDialogMotionSnapshot primary_stats mismatch");
_Static_assert(offsetof(StaDialogMotionSnapshot, secondary_stats) == 0x470, "StaDialogMotionSnapshot secondary_stats mismatch");
_Static_assert(sizeof(StaDialogIntroEntry) == 0x40, "StaDialogIntroEntry size mismatch");
_Static_assert(offsetof(StaDialogIntroEntry, tex_group_index) == 0x00, "StaDialogIntroEntry tex_group_index mismatch");
_Static_assert(offsetof(StaDialogIntroEntry, red) == 0x3C, "StaDialogIntroEntry red mismatch");
_Static_assert(offsetof(StaDialogIntroEntry, alpha) == 0x3F, "StaDialogIntroEntry alpha mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaDialogIntroGroup) == 0x08, "StaDialogIntroGroup size mismatch");
_Static_assert(offsetof(StaDialogIntroGroup, entries) == 0x04, "StaDialogIntroGroup entries mismatch");
_Static_assert(sizeof(StaDialogIntroSlot) == 0x0C, "StaDialogIntroSlot size mismatch");
_Static_assert(offsetof(StaDialogIntroSlot, intro_group) == 0x08, "StaDialogIntroSlot intro_group mismatch");
#endif

#endif /* STA_UI_DIALOG_PANEL_TYPES_DEFINED */

#ifndef STA_UI_EQUIP_MENU_TYPES_DEFINED
#define STA_UI_EQUIP_MENU_TYPES_DEFINED

typedef struct StaEquipMenuEvalCursor {
    s32 slot_id;
    u32 selected_key_id;
    const char *label_text;
} StaEquipMenuEvalCursor;

typedef struct StaEquipMenuCmd {
    s32 state_id;
    u32 buttons;
    u8 next_mode;
    u8 reserved_09;
    u8 confirm_flag;
    u8 overlay_flag;
    s8 fade_flag;
    u8 reserved_0d;
    u8 sound_volume;
    u8 reserved_0f[5];
    u8 screen_flags;
} StaEquipMenuCmd;

typedef struct StaEquipSceneEntityBody {
    u8 bytes_head[0x84];
    StaSceneTexSlot *arrow_pair;
    u8 bytes_mid_a[0xC];
    StaSceneTexSlot *header_slot;
    u8 bytes_mid_b[0x14];
    StaSceneTexSlot *card_slot;
    u8 bytes_tail[0x160];
} StaEquipSceneEntityBody;

_Static_assert(sizeof(StaEquipMenuCmd) == 0x18, "StaEquipMenuCmd size mismatch");
_Static_assert(offsetof(StaEquipMenuCmd, buttons) == 0x4, "StaEquipMenuCmd buttons mismatch");
_Static_assert(offsetof(StaEquipMenuCmd, next_mode) == 0x8, "StaEquipMenuCmd next_mode mismatch");
_Static_assert(offsetof(StaEquipMenuCmd, confirm_flag) == 0xA, "StaEquipMenuCmd confirm_flag mismatch");
_Static_assert(offsetof(StaEquipMenuCmd, overlay_flag) == 0xB, "StaEquipMenuCmd overlay_flag mismatch");
_Static_assert(offsetof(StaEquipMenuCmd, sound_volume) == 0xE, "StaEquipMenuCmd sound_volume mismatch");

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaEquipMenuEvalCursor) == 0xC, "StaEquipMenuEvalCursor size mismatch");
_Static_assert(offsetof(StaEquipMenuEvalCursor, label_text) == 0x8, "StaEquipMenuEvalCursor label_text mismatch");
_Static_assert(sizeof(StaEquipSceneEntityBody) == 0x210, "StaEquipSceneEntityBody size mismatch");
_Static_assert(offsetof(StaEquipSceneEntityBody, arrow_pair) == 0x84, "StaEquipSceneEntityBody arrow_pair mismatch");
_Static_assert(offsetof(StaEquipSceneEntityBody, header_slot) == 0x94, "StaEquipSceneEntityBody header_slot mismatch");
_Static_assert(offsetof(StaEquipSceneEntityBody, card_slot) == 0xAC, "StaEquipSceneEntityBody card_slot mismatch");
#endif

#endif /* STA_UI_EQUIP_MENU_TYPES_DEFINED */

#ifndef STA_UI_HUD_STATUS_TYPES_DEFINED
#define STA_UI_HUD_STATUS_TYPES_DEFINED

typedef struct StaHudDebugColorSpan {
    s32 char_index;
    u8 rgba[4];
} StaHudDebugColorSpan;

typedef struct StaHudDebugTextPos {
    s16 pos_x;
    s16 pos_y;
} StaHudDebugTextPos;

typedef struct StaHudRgbaColor {
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} StaHudRgbaColor;

typedef struct StaHudGifQword {
    u32 word0;
    u32 word1;
    u32 word2;
    u32 word3;
} StaHudGifQword;

typedef struct StaHudQuadVertex {
    StaHudGifQword uv;
    StaHudGifQword xyz;
} StaHudQuadVertex;

typedef struct StaHudQuadPacket {
    StaHudGifQword color;
    StaHudQuadVertex verts[4];
} StaHudQuadPacket;

typedef struct StaHudSpriteDesc {
    u32 matrix_index;
    u32 sprite_key_id;
    u32 flags_08;
    f32 offset_x;
    f32 offset_y;
    f32 scale_x;
    f32 scale_y;
    f32 reserved_1c;
    f32 reserved_20;
    f32 rot_angle;
    f32 reserved_28;
    f32 pos_x;
    f32 pos_y;
    f32 pivot_scale_x;
    f32 pivot_scale_y;
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} StaHudSpriteDesc;

typedef struct StaHudTexSlotLayout {
    u32 slot_id;
    void *tex_entry;
    u64 tex_hash;
    StaVec4f screen_rect;
    StaVec4f uv_rect;
} StaHudTexSlotLayout;

typedef struct StaHudTexGroupLayout {
    u32 tex_count;
    StaHudTexSlotLayout *slots;
} StaHudTexGroupLayout;

typedef struct StaHudTexTableLayout {
    StaHudTexGroupLayout groups[64];
} StaHudTexTableLayout;

typedef struct StaHudGsLoadImageWork {
    u8 bytes[0x60];
} StaHudGsLoadImageWork;

_Static_assert(sizeof(StaHudDebugColorSpan) == 0x8, "StaHudDebugColorSpan size mismatch");
_Static_assert(sizeof(StaHudDebugTextPos) == 0x4, "StaHudDebugTextPos size mismatch");
_Static_assert(sizeof(StaHudRgbaColor) == 0x4, "StaHudRgbaColor size mismatch");
_Static_assert(sizeof(StaHudGifQword) == 0x10, "StaHudGifQword size mismatch");
_Static_assert(sizeof(StaHudQuadVertex) == 0x20, "StaHudQuadVertex size mismatch");
_Static_assert(sizeof(StaHudQuadPacket) == 0x90, "StaHudQuadPacket size mismatch");
_Static_assert(sizeof(StaHudSpriteDesc) == 0x40, "StaHudSpriteDesc size mismatch");
_Static_assert(offsetof(StaHudSpriteDesc, pos_x) == 0x2C, "StaHudSpriteDesc pos_x mismatch");
_Static_assert(offsetof(StaHudSpriteDesc, red) == 0x3C, "StaHudSpriteDesc red mismatch");
_Static_assert(sizeof(StaHudGsLoadImageWork) == 0x60, "StaHudGsLoadImageWork size mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaHudTexSlotLayout) == 0x30, "StaHudTexSlotLayout size mismatch");
_Static_assert(offsetof(StaHudTexSlotLayout, tex_entry) == 0x4, "StaHudTexSlotLayout tex_entry mismatch");
_Static_assert(offsetof(StaHudTexSlotLayout, screen_rect) == 0x10, "StaHudTexSlotLayout screen_rect mismatch");
_Static_assert(offsetof(StaHudTexSlotLayout, uv_rect) == 0x20, "StaHudTexSlotLayout uv_rect mismatch");
_Static_assert(sizeof(StaHudTexGroupLayout) == 0x8, "StaHudTexGroupLayout size mismatch");
#endif

#endif /* STA_UI_HUD_STATUS_TYPES_DEFINED */

#ifndef STA_UI_SHOP_MENU_CORE_TYPES_DEFINED
#define STA_UI_SHOP_MENU_CORE_TYPES_DEFINED

typedef struct StaShopTextSlot {
    u32 entry_id;
    u32 offset_primary;
    u32 offset_secondary;
} StaShopTextSlot;

typedef struct StaShopTextDir {
    u8 header_bytes[0x4];
    u32 entry_count;
    u8 padding_08[0x8];
    StaShopTextSlot entries[1];
} StaShopTextDir;

typedef struct StaShopCreatureEntry {
    u32 entry_id;
    u8 payload[0x2C];
} StaShopCreatureEntry;

typedef struct StaShopCreatureTable {
    u8 header_bytes[0x4];
    u32 entry_count;
    u8 padding_08[0x8];
    StaShopCreatureEntry entries[1];
} StaShopCreatureTable;

typedef struct StaShopAreaMapEntry {
    s16 mapped_id;
    s16 target_id;
} StaShopAreaMapEntry;

_Static_assert(sizeof(StaShopTextSlot) == 0xC, "StaShopTextSlot size mismatch");
_Static_assert(offsetof(StaShopTextDir, entry_count) == 0x4, "StaShopTextDir entry_count mismatch");
_Static_assert(offsetof(StaShopTextDir, entries) == 0x10, "StaShopTextDir entries mismatch");
_Static_assert(sizeof(StaShopCreatureEntry) == 0x30, "StaShopCreatureEntry size mismatch");
_Static_assert(offsetof(StaShopCreatureTable, entry_count) == 0x4, "StaShopCreatureTable entry_count mismatch");
_Static_assert(offsetof(StaShopCreatureTable, entries) == 0x10, "StaShopCreatureTable entries mismatch");
_Static_assert(sizeof(StaShopAreaMapEntry) == 0x4, "StaShopAreaMapEntry size mismatch");

#endif /* STA_UI_SHOP_MENU_CORE_TYPES_DEFINED */

#ifndef STA_CORE_MAIN_LOOP_TYPES_DEFINED
#define STA_CORE_MAIN_LOOP_TYPES_DEFINED

typedef struct StaMainLoopPoolNode {
    u8 *cur_pos;
    u8 *end_pos;
    u32 free_bytes;
    struct StaMainLoopPoolNode *next_node;
    u8 status_flags;
    u8 pad_11[0x1F];
} StaMainLoopPoolNode;

typedef struct StaMainLoopPoolSummary {
    u8 *heap_base;
    u32 heap_size;
    u32 free_bytes;
    u32 max_chunks;
    u32 free_chunks;
    u32 active_chunks;
    u8 status_flags;
    u8 pad_19[3];
    StaMainLoopPoolNode *active_head;
    StaMainLoopPoolNode *active_tail;
    StaMainLoopPoolNode *free_head;
    StaMainLoopPoolNode *sentinel_node;
    u32 pad_2c;
} StaMainLoopPoolSummary;

typedef struct StaMainLoopChannelRegistry {
    u8 *arena_base;
    u32 active_bank_idx;
    StaChannelUnit **primary_slot;
    StaChannelUnit **secondary_slot;
} StaMainLoopChannelRegistry;

typedef struct StaMainLoopMcIconSys {
    char magic_head[4];
    u16 icon_type;
    u16 newline_pos;
    u32 reserved_08;
    u32 bg_alpha;
    s32 bg_colors[4][4];
    f32 light_dirs[3][4];
    f32 light_colors[3][4];
    f32 light_ambient[4];
    char title_sjis[0x44];
    char file_name_view[0x40];
    char file_name_copy[0x40];
    char file_name_delete[0x40];
    u8 reserved_tail[0x200];
} StaMainLoopMcIconSys;

typedef struct StaMainLoopDisplayEnv {
    u64 pmode;
    u64 smode2;
    u64 dispfb;
    u64 display;
    u64 bgcolor;
} StaMainLoopDisplayEnv;

typedef struct StaMainLoopDrawEnvBlock {
    u64 frame_addr_hi;
    u64 frame_mask;
    u64 zbuf_addr_hi;
    u64 zbuf_tag;
    u64 xyoff_data;
    u64 xyoff_tag;
    u64 scissor_data;
    u64 scissor_tag;
    u64 prmode_data;
    u64 prmode_tag;
    u64 colclamp_data;
    u64 colclamp_tag;
    u64 dthe_data;
    u64 dthe_tag;
    u64 test_data;
    u64 test_tag;
} StaMainLoopDrawEnvBlock;

typedef struct StaMainLoopClearBlock {
    u64 gif_tag_lo;
    u64 gif_tag_hi;
    u64 test_on_data;
    u64 test_on_tag;
    u64 rgbaq_data;
    u64 rgbaq_tag;
    u64 xyz_a_data;
    u64 xyz_a_tag;
    u64 xyz_b_data;
    u64 xyz_b_tag;
    u64 test_off_data;
    u64 test_off_tag;
} StaMainLoopClearBlock;

typedef struct StaMainLoopDisplayPair {
    StaMainLoopDisplayEnv disp_a;
    StaMainLoopDisplayEnv disp_b;
    u64 gif_a_lo;
    u64 gif_a_hi;
    StaMainLoopDrawEnvBlock draw_a;
    StaMainLoopClearBlock clear_a;
    u64 gif_b_lo;
    u64 gif_b_hi;
    StaMainLoopDrawEnvBlock draw_b;
    StaMainLoopClearBlock clear_b;
} StaMainLoopDisplayPair;

typedef struct StaMainLoopPlayerSession {
    u8 pad_00[0x550];
    StaVec4f light_aux_vec;
    StaVec4f light_color_vec;
    f32 light_intensity_scale;
    u8 pad_574[0x2C];
    u16 stage_flags;
} StaMainLoopPlayerSession;

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaMainLoopPoolNode) == 0x30, "StaMainLoopPoolNode size mismatch");
_Static_assert(offsetof(StaMainLoopPoolNode, free_bytes) == 0x8, "StaMainLoopPoolNode free_bytes mismatch");
_Static_assert(offsetof(StaMainLoopPoolNode, next_node) == 0xC, "StaMainLoopPoolNode next_node mismatch");
_Static_assert(offsetof(StaMainLoopPoolNode, status_flags) == 0x10, "StaMainLoopPoolNode status_flags mismatch");
_Static_assert(sizeof(StaMainLoopPoolSummary) == 0x30, "StaMainLoopPoolSummary size mismatch");
_Static_assert(offsetof(StaMainLoopPoolSummary, status_flags) == 0x18, "StaMainLoopPoolSummary status_flags mismatch");
_Static_assert(offsetof(StaMainLoopPoolSummary, active_head) == 0x1C, "StaMainLoopPoolSummary active_head mismatch");
_Static_assert(offsetof(StaMainLoopPoolSummary, active_tail) == 0x20, "StaMainLoopPoolSummary active_tail mismatch");
_Static_assert(offsetof(StaMainLoopPoolSummary, free_head) == 0x24, "StaMainLoopPoolSummary free_head mismatch");
_Static_assert(offsetof(StaMainLoopPoolSummary, sentinel_node) == 0x28, "StaMainLoopPoolSummary sentinel_node mismatch");
_Static_assert(sizeof(StaMainLoopChannelRegistry) == sizeof(StaChannelRegistry), "StaMainLoopChannelRegistry size mismatch");
#endif

_Static_assert(sizeof(StaMainLoopMcIconSys) == 0x3C4, "StaMainLoopMcIconSys size mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, bg_colors) == 0x10, "StaMainLoopMcIconSys bg_colors mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, light_dirs) == 0x50, "StaMainLoopMcIconSys light_dirs mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, light_colors) == 0x80, "StaMainLoopMcIconSys light_colors mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, light_ambient) == 0xB0, "StaMainLoopMcIconSys light_ambient mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, title_sjis) == 0xC0, "StaMainLoopMcIconSys title_sjis mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, file_name_view) == 0x104, "StaMainLoopMcIconSys file_name_view mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, file_name_copy) == 0x144, "StaMainLoopMcIconSys file_name_copy mismatch");
_Static_assert(offsetof(StaMainLoopMcIconSys, file_name_delete) == 0x184, "StaMainLoopMcIconSys file_name_delete mismatch");
_Static_assert(sizeof(StaMainLoopDisplayPair) == 0x230, "StaMainLoopDisplayPair size mismatch");
_Static_assert(offsetof(StaMainLoopDisplayPair, draw_a) == 0x60, "StaMainLoopDisplayPair draw_a mismatch");
_Static_assert(offsetof(StaMainLoopDisplayPair, draw_b) == 0x150, "StaMainLoopDisplayPair draw_b mismatch");
_Static_assert(offsetof(StaMainLoopPlayerSession, light_aux_vec) == 0x550, "StaMainLoopPlayerSession light_aux_vec mismatch");
_Static_assert(offsetof(StaMainLoopPlayerSession, light_color_vec) == 0x560, "StaMainLoopPlayerSession light_color_vec mismatch");
_Static_assert(offsetof(StaMainLoopPlayerSession, light_intensity_scale) == 0x570, "StaMainLoopPlayerSession light_intensity_scale mismatch");
_Static_assert(offsetof(StaMainLoopPlayerSession, stage_flags) == 0x5A0, "StaMainLoopPlayerSession stage_flags mismatch");

#endif /* STA_CORE_MAIN_LOOP_TYPES_DEFINED */

#ifndef STA_MAP_ZONE_LAYOUT_TYPES_DEFINED
#define STA_MAP_ZONE_LAYOUT_TYPES_DEFINED

typedef void (*StaZoneUnitInitFn)(StaPlayerSession *session);

typedef struct StaZoneUnitStreamSlot {
    s32 unit_kind;
    s32 state_loaded;
    StaStreamQueueSlot *stream_slot;
    s32 ref_count;
    u32 file_size;
    u32 bytes_copied;
    void **data_chunk;
    void **mesh_handle;
    s32 lz_initialized;
    u32 pad_24;
} StaZoneUnitStreamSlot;

typedef struct StaZoneModelDataHeader {
    u8 pad_00[0x10];
    void **data_handle;
    u16 part_count;
    u8 pad_16[0x08];
    u16 shadow_flag_1e;
    u8 pad_20[0x1C];
    u8 flags_3c;
    u8 pad_3d[3];
} StaZoneModelDataHeader;

typedef struct StaZoneStamChunkHeader {
    u32 tag_id;
    u32 chunk_size;
    u32 header_info;
    u16 reserved_0c;
    u16 child_count;
} StaZoneStamChunkHeader;

typedef struct StaZoneAdbcSubEntry {
    u8 pad_00[0x0C];
    u32 align_size;
} StaZoneAdbcSubEntry;

typedef struct StaZoneChildChunkHeader {
    u32 tag_id;
    u32 chunk_size;
    u8 pad_08[0x08];
    u32 adbc_offset;
    u32 arcs_nonempty;
    u32 pad_18;
    u32 payload_head_size;
} StaZoneChildChunkHeader;

typedef struct StaZoneAtpcRecord {
    u8 pad_00[0x2A];
    u8 start_part;
    u8 span_count;
    u8 pad_2c;
    u8 flags_2d;
    u16 pad_2e;
} StaZoneAtpcRecord;

typedef struct StaZonePartSlot {
    StaVec3f sweep_start;
    f32 sweep_radius;
    StaVec4f sweep_end;
    u16 entry_id;
    u8 pad_22[0x08];
    u8 attach_group;
    u8 pad_2b;
    u32 packed_flags;
    u8 pad_30[0x30];
    u32 mesh_flags;
    u8 pad_64[0x48];
    f32 active_radius;
} StaZonePartSlot;

typedef struct StaZoneEffectEntry {
    u16 effect_id;
    u8 attach_part_index;
    u8 pad_03[0x3D];
} StaZoneEffectEntry;

typedef struct StaZoneBaseStats {
    u16 unit_id;
    u8 pad_02[0x0A];
    u8 flags_0c;
    u8 pad_0d[0x233];
    u32 default_mesh_flags;
    u16 scale_x_raw;
    u16 scale_y_raw;
    u16 scale_z_raw;
    u8 pad_24a[0x16];
    u16 drop_item_ids[4];
    u16 drop_chances[4];
    u8 pad_270[0x70];
    StaZoneEffectEntry effect_entries[8];
} StaZoneBaseStats;

typedef struct StaZoneEquipSlot {
    u8 pad_00[0x8C];
    f32 neg_bound_a;
    u8 pad_90[0x0C];
    f32 neg_bound_b;
    u8 pad_a0[0xBC];
    u16 entry_id;
    u8 pad_15e[0x02];
    u8 state_flags;
    u8 pad_161[0x03];
    StaSceneNode *node;
    u8 pad_168[0x08];
} StaZoneEquipSlot;

typedef struct StaZonePortalRef {
    u8 pad_00[0x20];
    u8 bit_index;
    s8 light_id;
    u8 pad_22[0x02];
    u8 area_id;
    u8 pad_25[0x08];
    u8 flags_2d;
    u8 pad_2e[0x02];
} StaZonePortalRef;

typedef struct StaZoneMapMeta {
    u8 pad_00[0xBC];
    u8 shadow_pass_flag;
    u8 pad_bd[0x03];
} StaZoneMapMeta;

typedef struct StaZoneAimAnimSource {
    u8 pad_00[0x40];
    StaAnimBankHandle *anim_bank;
} StaZoneAimAnimSource;

typedef struct StaZoneAimChannelContext {
    u8 pad_00[0xC0];
    StaAnimPoseNode *pose_node;
    u32 pad_c4;
    u8 *portal_entry_cursor;
    StaZoneAimAnimSource *anim_source;
    StaMat44 local_mat;
    u32 state_a;
    u32 state_b;
} StaZoneAimChannelContext;

typedef struct StaZoneAimSheet {
    u8 pad_00[0x10];
    StaZoneAimChannelContext *aim_ctx;
} StaZoneAimSheet;

typedef struct StaZoneAnimChannel {
    u8 pad_00[0x10];
    StaLightRig light_rig;
    u8 pad_b0[0x150];
    StaAnimPoseNode pose_nodes[64];
} StaZoneAnimChannel;

typedef struct StaZoneUnitSheet {
    StaVec4f pos;
    StaVec4f prev_pos;
    StaVec4f rot;
    StaVec4f prev_rot;
    StaVec4f aux_vec;
    StaVec4f scale;
    StaMat44 world_mat;
    StaVec4f zero_vec;
    StaAnimBankHandle *anim_bank;
    u8 slot_type_a;
    u8 slot_type_b;
    u8 slot_idx_a;
    u8 slot_idx_b;
    u8 pad_b8[0x08];
    StaMapStreamUnit *cur_channel_unit;
    StaZonePortalRef *portal_ref_a;
    StaZonePortalRef *portal_ref_b;
    u8 clear_block_cc[0x34];
    StaVec4f shift_pos_100;
    u8 clear_block_110[0x10];
    u16 overlay_flags;
    u16 pad_122;
    StaSceneNode *overlay_nodes[8];
    u8 clear_block_144[0x28];
    u32 unit_id_word;
    f32 bone_height_delta;
    u8 pad_174[0x0C];
    f32 scale_factor_x;
    f32 scale_factor_y;
    f32 scale_factor_z;
    void **tail_mesh_handle;
    struct StaZoneUnitSheet *tail_sheet;
    StaZoneEquipSlot *tail_equip_slots;
    struct StaZoneUnitSheet *tail_sheet_dup;
    StaZoneBaseStats *tail_base_stats;
    void *tail_script_table;
    StaAnimBankHandle *tail_anim_bank;
    void *tail_anim_model;
    StaAnimChannelBlock *tail_anim_channel;
    u8 pad_1b0[0x10];
    StaVec4f tail_aux_a;
    StaVec4f tail_aux_b;
    StaMat44 tail_rot_mat;
    StaVec4f tail_zero_vec;
    u8 pad_230[0x44];
    u32 tail_zero_flag;
    u8 pad_278[0x3C8];
} StaZoneUnitSheet;

typedef struct StaZoneUnit {
    u16 unit_kind;
    u16 slot_index;
    void **mesh_handle;
    StaBatchChunk *runtime_chunk;
    void **data_chunk;
    u32 off_base_stats;
    u32 off_script_table;
    u32 off_parts[24];
    s32 part_count;
    s32 equip_slot_count;
    u8 pad_80;
    u8 active_slot_count;
    u8 active_slot_indices[24];
    u8 part_map_a[256];
    u8 part_map_b[256];
    u8 part_map_c[256];
    u8 part_map_d[256];
    u8 pad_49a[2];
    StaBatchChunk *aux_chunk;
    u32 arcs_offset;
    StaTriggerScriptGrid **trigger_grid;
    StaMapStreamUnit **channel_handle;
    u16 spawn_index;
    s16 portal_override_id;
    StaZoneBaseStats *base_stats;
    StaZonePartSlot *part_slots[24];
    void *script_table;
    StaZoneUnitSheet *sheet;
    StaZoneEquipSlot *equip_slots;
    u8 runtime_block_520[0x18];
    u8 pad_538[0x18];
    StaVec4f ambient_color;
    StaVec4f diffuse_color;
    u8 pad_570[0x10];
    void *shader_models[8];
    u8 flags_low;
    u8 flags_high;
    u8 pad_5a2[0x1AE];
} StaZoneUnit;

_Static_assert(sizeof(StaZoneStamChunkHeader) == 0x10, "StaZoneStamChunkHeader size mismatch");
_Static_assert(sizeof(StaZoneAdbcSubEntry) == 0x10, "StaZoneAdbcSubEntry size mismatch");
_Static_assert(sizeof(StaZoneChildChunkHeader) == 0x20, "StaZoneChildChunkHeader size mismatch");
_Static_assert(sizeof(StaZoneAtpcRecord) == 0x30, "StaZoneAtpcRecord size mismatch");
_Static_assert(sizeof(StaZonePartSlot) == 0xB0, "StaZonePartSlot size mismatch");
_Static_assert(offsetof(StaZonePartSlot, active_radius) == 0xAC, "StaZonePartSlot active_radius mismatch");
_Static_assert(sizeof(StaZoneEffectEntry) == 0x40, "StaZoneEffectEntry size mismatch");
_Static_assert(sizeof(StaZoneBaseStats) == 0x4E0, "StaZoneBaseStats size mismatch");
_Static_assert(offsetof(StaZoneBaseStats, effect_entries) == 0x2E0, "StaZoneBaseStats effect_entries mismatch");
_Static_assert(sizeof(StaZonePortalRef) == 0x30, "StaZonePortalRef size mismatch");
_Static_assert(offsetof(StaZonePortalRef, flags_2d) == 0x2D, "StaZonePortalRef flags_2d mismatch");
_Static_assert(sizeof(StaZoneMapMeta) == 0xC0, "StaZoneMapMeta size mismatch");

#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(StaZoneUnitStreamSlot) == 0x28, "StaZoneUnitStreamSlot size mismatch");
_Static_assert(sizeof(StaZoneModelDataHeader) == 0x40, "StaZoneModelDataHeader size mismatch");
_Static_assert(sizeof(StaZoneEquipSlot) == 0x170, "StaZoneEquipSlot size mismatch");
_Static_assert(offsetof(StaZoneEquipSlot, node) == 0x164, "StaZoneEquipSlot node mismatch");
_Static_assert(sizeof(StaZoneAimAnimSource) == 0x44, "StaZoneAimAnimSource size mismatch");
_Static_assert(sizeof(StaZoneAimChannelContext) == 0x118, "StaZoneAimChannelContext size mismatch");
_Static_assert(sizeof(StaZoneAimSheet) == 0x14, "StaZoneAimSheet size mismatch");
_Static_assert(offsetof(StaZoneAnimChannel, light_rig) == 0x10, "StaZoneAnimChannel light_rig mismatch");
_Static_assert(offsetof(StaZoneAnimChannel, pose_nodes) == 0x200, "StaZoneAnimChannel pose_nodes mismatch");
_Static_assert(sizeof(StaZoneUnitSheet) == 0x640, "StaZoneUnitSheet size mismatch");
_Static_assert(offsetof(StaZoneUnitSheet, cur_channel_unit) == 0xC0, "StaZoneUnitSheet cur_channel_unit mismatch");
_Static_assert(offsetof(StaZoneUnitSheet, overlay_flags) == 0x120, "StaZoneUnitSheet overlay_flags mismatch");
_Static_assert(offsetof(StaZoneUnitSheet, overlay_nodes) == 0x124, "StaZoneUnitSheet overlay_nodes mismatch");
_Static_assert(offsetof(StaZoneUnitSheet, scale_factor_x) == 0x180, "StaZoneUnitSheet scale_factor_x mismatch");
_Static_assert(offsetof(StaZoneUnitSheet, tail_zero_flag) == 0x274, "StaZoneUnitSheet tail_zero_flag mismatch");
_Static_assert(sizeof(StaZoneUnit) == 0x750, "StaZoneUnit size mismatch");
_Static_assert(offsetof(StaZoneUnit, part_count) == 0x78, "StaZoneUnit part_count mismatch");
_Static_assert(offsetof(StaZoneUnit, part_map_a) == 0x9A, "StaZoneUnit part_map_a mismatch");
_Static_assert(offsetof(StaZoneUnit, part_map_b) == 0x19A, "StaZoneUnit part_map_b mismatch");
_Static_assert(offsetof(StaZoneUnit, part_map_c) == 0x29A, "StaZoneUnit part_map_c mismatch");
_Static_assert(offsetof(StaZoneUnit, part_map_d) == 0x39A, "StaZoneUnit part_map_d mismatch");
_Static_assert(offsetof(StaZoneUnit, base_stats) == 0x4B0, "StaZoneUnit base_stats mismatch");
_Static_assert(offsetof(StaZoneUnit, script_table) == 0x514, "StaZoneUnit script_table mismatch");
_Static_assert(offsetof(StaZoneUnit, sheet) == 0x518, "StaZoneUnit sheet mismatch");
_Static_assert(offsetof(StaZoneUnit, equip_slots) == 0x51C, "StaZoneUnit equip_slots mismatch");
_Static_assert(offsetof(StaZoneUnit, ambient_color) == 0x550, "StaZoneUnit ambient_color mismatch");
_Static_assert(offsetof(StaZoneUnit, shader_models) == 0x580, "StaZoneUnit shader_models mismatch");
_Static_assert(offsetof(StaZoneUnit, flags_low) == 0x5A0, "StaZoneUnit flags_low mismatch");
#endif

#endif /* STA_MAP_ZONE_LAYOUT_TYPES_DEFINED */

#ifndef STA_UI_SHOP_MENU_OPS_TYPES_DEFINED
#define STA_UI_SHOP_MENU_OPS_TYPES_DEFINED

typedef struct StaShopItemMenuGroup {
    s16 entry_count;
    s8 slots[14];
} StaShopItemMenuGroup;

typedef struct StaShopCreatureRecord {
    u32 entry_id;
    u16 hp_value;
    u16 reserved_06;
    s16 primary_stats[8];
    s16 secondary_stats[6];
    u8 reserved_24[0x0C];
} StaShopCreatureRecord;

typedef struct StaShopItemRecord {
    u8 padding_00[0x04];
    u16 weight_tenths;
    u8 upgrade_cost;
    u8 identify_cost;
    u8 padding_08[0x02];
    u16 entry_mode;
    u8 padding_0c[0x14];
    u16 equip_category;
    u8 padding_22[0x1A];
    u8 max_durability;
    u8 repair_unit_cost;
    u8 padding_3e[0x52];
} StaShopItemRecord;

_Static_assert(sizeof(StaShopItemMenuGroup) == 0x10, "StaShopItemMenuGroup size mismatch");
_Static_assert(offsetof(StaShopItemMenuGroup, slots) == 0x2, "StaShopItemMenuGroup slots mismatch");
_Static_assert(sizeof(StaShopCreatureRecord) == sizeof(StaShopCreatureEntry), "StaShopCreatureRecord size mismatch");
_Static_assert(offsetof(StaShopCreatureRecord, hp_value) == 0x4, "StaShopCreatureRecord hp_value mismatch");
_Static_assert(offsetof(StaShopCreatureRecord, primary_stats) == 0x8, "StaShopCreatureRecord primary_stats mismatch");
_Static_assert(offsetof(StaShopCreatureRecord, secondary_stats) == 0x18, "StaShopCreatureRecord secondary_stats mismatch");
_Static_assert(sizeof(StaShopItemRecord) == sizeof(StaDialogItemRecord), "StaShopItemRecord size mismatch");
_Static_assert(offsetof(StaShopItemRecord, weight_tenths) == 0x4, "StaShopItemRecord weight_tenths mismatch");
_Static_assert(offsetof(StaShopItemRecord, entry_mode) == 0xA, "StaShopItemRecord entry_mode mismatch");
_Static_assert(offsetof(StaShopItemRecord, equip_category) == 0x20, "StaShopItemRecord equip_category mismatch");
_Static_assert(offsetof(StaShopItemRecord, max_durability) == 0x3C, "StaShopItemRecord max_durability mismatch");

#endif /* STA_UI_SHOP_MENU_OPS_TYPES_DEFINED */

#ifndef STA_UI_STATUS_MENU_TYPES_DEFINED
#define STA_UI_STATUS_MENU_TYPES_DEFINED

typedef struct StaStatusRingTransform {
    u8 padding_00[0x14];
    f32 slot_offset;
} StaStatusRingTransform;

typedef struct StaStatusRingEvalState {
    s32 slot_id;
    u32 selected_key_id;
    f32 base_offset;
} StaStatusRingEvalState;

typedef struct StaStatusEntitySlot {
    StaRingOpsOverlayLayer *primary_layer;
    u8 padding_04[0x18];
    StaRingOpsOverlayLayer *area_layer;
} StaStatusEntitySlot;

typedef struct StaStatusAreaQuadItem {
    StaVec4f quad_rect;
    StaVec4f uv_rect;
    u8 padding_20[0x8];
    void *tex_entry;
    u8 rgba[4];
    f32 pos_x;
    f32 pos_y;
    f32 badge_x;
    f32 badge_y;
} StaStatusAreaQuadItem;

typedef struct StaStatusPrimaryWidget {
    u8 padding_00[0x394];
    void *tex_entry;
    u8 padding_398[0x8];
    StaVec4f quad_rect;
    StaVec4f uv_rect;
} StaStatusPrimaryWidget;

typedef struct StaStatusPrimaryEntityBody {
    u8 padding_00[0x54];
    StaStatusPrimaryWidget *widget;
    u8 padding_58[0x1B8];
} StaStatusPrimaryEntityBody;

typedef struct StaStatusPadItemAttr {
    u8 bytes[4];
} StaStatusPadItemAttr;

typedef struct StaStatusPadState {
    u8 padding_00[0x4];
    s16 hp_display;
    s16 mp_display;
    u8 padding_08[0x6];
    u8 area_overlay_flag;
    u8 padding_0f[0x71];
    s16 equip_slots[10];
    u8 equip_set_flags;
    u8 padding_95[0x0B];
    StaStatusPadItemAttr item_attrs[1];
} StaStatusPadState;

typedef struct StaStatusMotionSnapshot {
    s16 hp_max;
    s16 mp_max;
    s16 hp_cur;
    s16 mp_cur;
} StaStatusMotionSnapshot;

typedef struct StaStatusPlayerCounters {
    u8 padding_00[0x394];
    s8 status_counts[4];
} StaStatusPlayerCounters;

typedef struct StaStatusStageEntry {
    u8 durability_pct;
    u8 padding_01;
    u8 carried_count;
    u8 stored_count;
} StaStatusStageEntry;

typedef struct StaStatusItemRecord {
    u8 padding_00[0x0A];
    u16 entry_mode;
    u8 padding_0c[0x14];
    u16 equip_category;
    u8 padding_22[0x0A];
    u16 primary_stats[8];
    u8 padding_3c[0x0E];
    u16 secondary_stats[6];
    u8 padding_56[0x3A];
} StaStatusItemRecord;

typedef struct StaStatusEquipSlotEntry {
    u8 padding_00[0x8];
    f32 glow_level;
    u8 padding_0c[0x4];
} StaStatusEquipSlotEntry;

typedef struct StaStatusHudBadgeSlot {
    s32 primary_key_id;
    s32 secondary_key_id;
    u8 badge_mode;
    u8 padding_09[0x7];
} StaStatusHudBadgeSlot;

typedef struct StaStatusGaugeTransform {
    u8 padding_00[0x28];
    f32 bar_width;
} StaStatusGaugeTransform;

typedef struct StaStatusBodySlot {
    u32 slot_flags;
    StaStatusGaugeTransform *gauge_transform;
} StaStatusBodySlot;

typedef struct StaStatusEquipStats {
    s16 values[8];
} StaStatusEquipStats;

_Static_assert(sizeof(StaStatusRingTransform) == 0x18, "StaStatusRingTransform size mismatch");
_Static_assert(offsetof(StaStatusRingTransform, slot_offset) == 0x14, "StaStatusRingTransform slot_offset mismatch");
_Static_assert(sizeof(StaStatusRingEvalState) == 0xC, "StaStatusRingEvalState size mismatch");
_Static_assert(offsetof(StaStatusRingEvalState, base_offset) == 0x8, "StaStatusRingEvalState base_offset mismatch");
_Static_assert(sizeof(StaStatusPadItemAttr) == 0x4, "StaStatusPadItemAttr size mismatch");
_Static_assert(offsetof(StaStatusPadState, hp_display) == 0x4, "StaStatusPadState hp_display mismatch");
_Static_assert(offsetof(StaStatusPadState, mp_display) == 0x6, "StaStatusPadState mp_display mismatch");
_Static_assert(offsetof(StaStatusPadState, area_overlay_flag) == 0xE, "StaStatusPadState area_overlay_flag mismatch");
_Static_assert(offsetof(StaStatusPadState, equip_slots) == 0x80, "StaStatusPadState equip_slots mismatch");
_Static_assert(offsetof(StaStatusPadState, equip_set_flags) == 0x94, "StaStatusPadState equip_set_flags mismatch");
_Static_assert(offsetof(StaStatusPadState, item_attrs) == 0xA0, "StaStatusPadState item_attrs mismatch");
_Static_assert(sizeof(StaStatusMotionSnapshot) == 0x8, "StaStatusMotionSnapshot size mismatch");
_Static_assert(offsetof(StaStatusPlayerCounters, status_counts) == 0x394, "StaStatusPlayerCounters status_counts mismatch");
_Static_assert(sizeof(StaStatusStageEntry) == 0x4, "StaStatusStageEntry size mismatch");
_Static_assert(sizeof(StaStatusItemRecord) == 0x90, "StaStatusItemRecord size mismatch");
_Static_assert(offsetof(StaStatusItemRecord, entry_mode) == 0xA, "StaStatusItemRecord entry_mode mismatch");
_Static_assert(offsetof(StaStatusItemRecord, equip_category) == 0x20, "StaStatusItemRecord equip_category mismatch");
_Static_assert(offsetof(StaStatusItemRecord, primary_stats) == 0x2C, "StaStatusItemRecord primary_stats mismatch");
_Static_assert(offsetof(StaStatusItemRecord, secondary_stats) == 0x4A, "StaStatusItemRecord secondary_stats mismatch");
_Static_assert(sizeof(StaStatusEquipSlotEntry) == 0x10, "StaStatusEquipSlotEntry size mismatch");
_Static_assert(offsetof(StaStatusEquipSlotEntry, glow_level) == 0x8, "StaStatusEquipSlotEntry glow_level mismatch");
_Static_assert(sizeof(StaStatusHudBadgeSlot) == 0x10, "StaStatusHudBadgeSlot size mismatch");
_Static_assert(offsetof(StaStatusHudBadgeSlot, badge_mode) == 0x8, "StaStatusHudBadgeSlot badge_mode mismatch");
_Static_assert(sizeof(StaStatusGaugeTransform) == 0x2C, "StaStatusGaugeTransform size mismatch");
_Static_assert(offsetof(StaStatusGaugeTransform, bar_width) == 0x28, "StaStatusGaugeTransform bar_width mismatch");
_Static_assert(sizeof(StaStatusEquipStats) == 0x10, "StaStatusEquipStats size mismatch");
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 4
_Static_assert(offsetof(StaStatusEntitySlot, primary_layer) == 0x0, "StaStatusEntitySlot primary_layer mismatch");
_Static_assert(offsetof(StaStatusEntitySlot, area_layer) == 0x1C, "StaStatusEntitySlot area_layer mismatch");
_Static_assert(sizeof(StaStatusAreaQuadItem) == 0x40, "StaStatusAreaQuadItem size mismatch");
_Static_assert(offsetof(StaStatusAreaQuadItem, tex_entry) == 0x28, "StaStatusAreaQuadItem tex_entry mismatch");
_Static_assert(offsetof(StaStatusAreaQuadItem, rgba) == 0x2C, "StaStatusAreaQuadItem rgba mismatch");
_Static_assert(offsetof(StaStatusAreaQuadItem, pos_x) == 0x30, "StaStatusAreaQuadItem pos_x mismatch");
_Static_assert(offsetof(StaStatusAreaQuadItem, badge_x) == 0x38, "StaStatusAreaQuadItem badge_x mismatch");
_Static_assert(offsetof(StaStatusPrimaryWidget, tex_entry) == 0x394, "StaStatusPrimaryWidget tex_entry mismatch");
_Static_assert(offsetof(StaStatusPrimaryWidget, quad_rect) == 0x3A0, "StaStatusPrimaryWidget quad_rect mismatch");
_Static_assert(offsetof(StaStatusPrimaryWidget, uv_rect) == 0x3B0, "StaStatusPrimaryWidget uv_rect mismatch");
_Static_assert(sizeof(StaStatusPrimaryEntityBody) == 0x210, "StaStatusPrimaryEntityBody size mismatch");
_Static_assert(offsetof(StaStatusPrimaryEntityBody, widget) == 0x54, "StaStatusPrimaryEntityBody widget mismatch");
_Static_assert(sizeof(StaStatusBodySlot) == 0x8, "StaStatusBodySlot size mismatch");
#endif

#endif /* STA_UI_STATUS_MENU_TYPES_DEFINED */

#ifndef STA_ITEM_EQUIP_ACCESSORS_AUX_TYPES_DEFINED
#define STA_ITEM_EQUIP_ACCESSORS_AUX_TYPES_DEFINED

typedef struct StaAuxEquipEntry {
    u8 padding_head[0x1A];
    u16 sub_id;
    u8 padding_mid[0x11];
    u8 slot_flags;
    u8 padding_flag_gap;
    u8 aux_status;
    u8 padding_tail[0x24];
} StaAuxEquipEntry;

typedef struct StaAuxEquipTable {
    u32 header_word;
    u8 padding_head[0x138];
    u32 entries_addr;
} StaAuxEquipTable;

typedef struct StaAuxEquipHandle {
    u32 table_addr;
} StaAuxEquipHandle;

_Static_assert(sizeof(StaAuxEquipEntry) == 0x54u, "StaAuxEquipEntry size mismatch");
_Static_assert(offsetof(StaAuxEquipEntry, sub_id) == 0x1Au, "StaAuxEquipEntry sub_id mismatch");
_Static_assert(offsetof(StaAuxEquipEntry, slot_flags) == 0x2Du, "StaAuxEquipEntry slot_flags mismatch");
_Static_assert(offsetof(StaAuxEquipEntry, aux_status) == 0x2Fu, "StaAuxEquipEntry aux_status mismatch");
_Static_assert(offsetof(StaAuxEquipTable, entries_addr) == 0x13Cu, "StaAuxEquipTable entries_addr mismatch");

#endif /* STA_ITEM_EQUIP_ACCESSORS_AUX_TYPES_DEFINED */

#endif /* STA_TYPES_H */
