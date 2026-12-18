/*
 * Canonical 32-bit PS2 Guest RDRAM Offsets & Safe Accessors for Shadow Tower Abyss.
 *
 * IMPORTANT (64-bit Windows PC Port vs. 32-bit Guest RDRAM):
 * Golem's native Windows PC ports are 64-bit (x64) executables hosting a 32-bit
 * console RDRAM buffer (masked with 0x01FFFFFFu). Because host `void *` is 8 bytes on x64
 * while console guest pointers are 4 bytes, NEVER cast `rdram + guest_addr` to a
 * decomp C struct containing native C pointer members (`T *` / `void *`) — every field
 * after the first pointer shifts by +4/+8+ bytes on x64 and corrupts memory.
 *
 * Use explicit `StaGuestPtr32` (uint32_t) guest pointers, verified 32-bit byte-offset
 * constants, `_Static_assert` offset checks, and `sta_rdram_read_*`/`write_*`
 * helpers whenever reading or patching guest RDRAM from PC port hooks or mods.
 */
#ifndef STA_PS2_LAYOUTS_H
#define STA_PS2_LAYOUTS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t StaGuestPtr32;

#ifndef STA_RDRAM_MASK
#define STA_RDRAM_MASK 0x01FFFFFFu
#endif

#if defined(__cplusplus)
#define STA_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define STA_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#else
#define STA_SA_CAT_(a, b) a##b
#define STA_SA_CAT(a, b) STA_SA_CAT_(a, b)
#if defined(__GNUC__) || defined(__clang__)
#define STA_SA_UNUSED __attribute__((unused))
#else
#define STA_SA_UNUSED
#endif
#define STA_STATIC_ASSERT(cond, msg) typedef char STA_SA_CAT(sta_sa_, __LINE__)[(cond) ? 1 : -1] STA_SA_UNUSED
#endif

STA_STATIC_ASSERT(sizeof(StaGuestPtr32) == 4u, "PS2 guest pointers must remain 32-bit (4 bytes)");

/* Safe RDRAM byte-offset read/write helpers (endian-clean, unaligned-safe on x64) */
static inline uint8_t sta_rdram_read_u8(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    return rdram[(base + off) & STA_RDRAM_MASK];
}

static inline int8_t sta_rdram_read_s8(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    return (int8_t)rdram[(base + off) & STA_RDRAM_MASK];
}

static inline uint16_t sta_rdram_read_u16(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    uint16_t v = 0u;
    memcpy(&v, rdram + ((base + off) & STA_RDRAM_MASK), sizeof(v));
    return v;
}

static inline int16_t sta_rdram_read_s16(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    int16_t v = 0;
    memcpy(&v, rdram + ((base + off) & STA_RDRAM_MASK), sizeof(v));
    return v;
}

static inline uint32_t sta_rdram_read_u32(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    uint32_t v = 0u;
    memcpy(&v, rdram + ((base + off) & STA_RDRAM_MASK), sizeof(v));
    return v;
}

static inline int32_t sta_rdram_read_s32(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    int32_t v = 0;
    memcpy(&v, rdram + ((base + off) & STA_RDRAM_MASK), sizeof(v));
    return v;
}

static inline float sta_rdram_read_f32(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    float v = 0.0f;
    memcpy(&v, rdram + ((base + off) & STA_RDRAM_MASK), sizeof(v));
    return v;
}

static inline StaGuestPtr32 sta_rdram_read_ptr32(const uint8_t *rdram, StaGuestPtr32 base, uint32_t off) {
    return (StaGuestPtr32)sta_rdram_read_u32(rdram, base, off);
}

static inline void sta_rdram_write_u8(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, uint8_t v) {
    rdram[(base + off) & STA_RDRAM_MASK] = v;
}

static inline void sta_rdram_write_u16(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, uint16_t v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

static inline void sta_rdram_write_u32(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, uint32_t v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

static inline void sta_rdram_write_s32(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, int32_t v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

static inline void sta_rdram_write_f32(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, float v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

static inline void sta_rdram_write_ptr32(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, StaGuestPtr32 v) {
    sta_rdram_write_u32(rdram, base, off, (uint32_t)v);
}

/* Verified 32-bit PS2 guest struct layouts (every pointer field typed as StaGuestPtr32). */

typedef struct StaGuestEquipProfile {
    uint8_t       padding_head[0x190];
    StaGuestPtr32 primary_state;    /* +0x190 */
    uint32_t      padding_mid;      /* +0x194 */
    StaGuestPtr32 extra_block;      /* +0x198 */
} StaGuestEquipProfile;
STA_STATIC_ASSERT(offsetof(StaGuestEquipProfile, primary_state) == 0x190u, "StaGuestEquipProfile primary_state offset");
STA_STATIC_ASSERT(offsetof(StaGuestEquipProfile, extra_block) == 0x198u, "StaGuestEquipProfile extra_block offset");

typedef struct StaGuestUnitController {
    uint8_t       padding_head[0x81];
    uint8_t       slots_enabled;      /* +0x081 */
    uint8_t       slot_map[0x426];    /* +0x082 */
    uint32_t      slot_aux_word_a;    /* +0x4A8 */
    uint16_t      slot_aux_half;      /* +0x4AC */
    uint16_t      slot_aux_pad;       /* +0x4AE */
    uint32_t      slot_aux_word_b;    /* +0x4B0 */
    uint32_t      slot_values[25];    /* +0x4B4 */
    StaGuestPtr32 profile;            /* +0x518 */
    StaGuestPtr32 equip_slots;        /* +0x51C */
    uint8_t       padding_pre_slot[0x81];
    uint8_t       active_slot_id;     /* +0x5A1 */
    uint8_t       padding_pre_flags[0xE];
    uint8_t       control_flags_a;    /* +0x5B0 */
    uint8_t       status_byte;        /* +0x5B1 */
    uint8_t       control_flags_b;    /* +0x5B2 */
    uint8_t       control_flags_c;    /* +0x5B3 */
    uint8_t       control_flags_d;    /* +0x5B4 */
    uint8_t       control_flags_e;    /* +0x5B5 */
    uint8_t       control_flags_f;    /* +0x5B6 */
    uint8_t       control_flags_pad;  /* +0x5B7 */
    float         motion_scalars[10]; /* +0x5B8 */
    uint8_t       padding_mid_params[0x28];
    int8_t        state_param_a;      /* +0x608 */
    int8_t        state_param_b;      /* +0x609 */
    int8_t        state_param_c;      /* +0x60A */
    uint8_t       state_param_d;      /* +0x60B */
    uint8_t       padding_post_params[0xA8];
    uint16_t      equip_half_slots[8];/* +0x6B4 */
    uint8_t       padding_tail_slots[0x4C];
    uint16_t      equip_word_a;       /* +0x710 */
    uint16_t      equip_word_b;       /* +0x712 */
} StaGuestUnitController;
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, slots_enabled) == 0x081u, "StaGuestUnitController slots_enabled offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, profile) == 0x518u, "StaGuestUnitController profile offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, equip_slots) == 0x51Cu, "StaGuestUnitController equip_slots offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, status_byte) == 0x5B1u, "StaGuestUnitController status_byte offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, motion_scalars) == 0x5B8u, "StaGuestUnitController motion_scalars offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, state_param_a) == 0x608u, "StaGuestUnitController state_param_a offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, equip_half_slots) == 0x6B4u, "StaGuestUnitController equip_half_slots offset");
STA_STATIC_ASSERT(offsetof(StaGuestUnitController, equip_word_a) == 0x710u, "StaGuestUnitController equip_word_a offset");

typedef struct StaGuestTransformLink {
    uint8_t       padding_head[0xC];
    StaGuestPtr32 delegate;         /* +0x0C */
    uint16_t      link_flags;       /* +0x10 */
    uint16_t      padding_mid;      /* +0x12 */
    uint32_t      padding_word;     /* +0x14 */
    StaGuestPtr32 cached_target;    /* +0x18 */
} StaGuestTransformLink;
STA_STATIC_ASSERT(offsetof(StaGuestTransformLink, delegate) == 0x0Cu, "StaGuestTransformLink delegate offset");
STA_STATIC_ASSERT(offsetof(StaGuestTransformLink, link_flags) == 0x10u, "StaGuestTransformLink link_flags offset");
STA_STATIC_ASSERT(offsetof(StaGuestTransformLink, cached_target) == 0x18u, "StaGuestTransformLink cached_target offset");

typedef struct StaGuestStageBank {
    uint8_t       padding_head[0x7C];
    uint16_t      slot_count;       /* +0x07C */
    uint8_t       padding_mid[0xEA];
    StaGuestPtr32 slots;            /* +0x168 */
} StaGuestStageBank;
STA_STATIC_ASSERT(offsetof(StaGuestStageBank, slot_count) == 0x07Cu, "StaGuestStageBank slot_count offset");
STA_STATIC_ASSERT(offsetof(StaGuestStageBank, slots) == 0x168u, "StaGuestStageBank slots offset");

typedef struct StaGuestChannelRegistry {
    uint8_t       padding_head[0x8];
    StaGuestPtr32 primary_slot;     /* +0x08 */
    StaGuestPtr32 secondary_slot;   /* +0x0C */
} StaGuestChannelRegistry;
STA_STATIC_ASSERT(offsetof(StaGuestChannelRegistry, primary_slot) == 0x08u, "StaGuestChannelRegistry primary_slot offset");
STA_STATIC_ASSERT(offsetof(StaGuestChannelRegistry, secondary_slot) == 0x0Cu, "StaGuestChannelRegistry secondary_slot offset");

typedef struct StaGuestAnimBankHandle {
    StaGuestPtr32 packet;           /* +0x00 */
    StaGuestPtr32 cursor;           /* +0x04 */
} StaGuestAnimBankHandle;
STA_STATIC_ASSERT(sizeof(StaGuestAnimBankHandle) == 0x08u, "StaGuestAnimBankHandle size");

typedef struct StaGuestPlayerSession {
    uint8_t       padding_head[0x518];
    StaGuestPtr32 sheet;            /* +0x518 */
} StaGuestPlayerSession;
STA_STATIC_ASSERT(offsetof(StaGuestPlayerSession, sheet) == 0x518u, "StaGuestPlayerSession sheet offset");

typedef struct StaGuestAudioVoice {
    StaGuestPtr32 start_ptr;        /* +0x00 */
    StaGuestPtr32 cursor_ptr;       /* +0x04 */
    uint32_t      bank_id;          /* +0x08 */
    StaGuestPtr32 bank_desc;        /* +0x0C */
    uint16_t      status_flags;     /* +0x10 */
    int16_t       digit_index;      /* +0x12 */
    int32_t       remaining_word;   /* +0x14 */
    uint32_t      active_word;      /* +0x18 */
} StaGuestAudioVoice;
STA_STATIC_ASSERT(sizeof(StaGuestAudioVoice) == 0x1Cu, "StaGuestAudioVoice size");
STA_STATIC_ASSERT(offsetof(StaGuestAudioVoice, active_word) == 0x18u, "StaGuestAudioVoice active_word offset");

typedef struct StaGuestAudioDriver {
    StaGuestPtr32 buffer_base;      /* +0x00 */
    uint8_t       padding_mid[0xC];
    uint16_t      default_flags;    /* +0x10 */
    uint16_t      padding_tail;
} StaGuestAudioDriver;
STA_STATIC_ASSERT(offsetof(StaGuestAudioDriver, default_flags) == 0x10u, "StaGuestAudioDriver default_flags offset");

typedef struct StaGuestActorAiSession {
    uint8_t       padding_head[0x154];
    StaGuestPtr32 unit;             /* +0x154 */
} StaGuestActorAiSession;
STA_STATIC_ASSERT(offsetof(StaGuestActorAiSession, unit) == 0x154u, "StaGuestActorAiSession unit offset");

#ifdef __cplusplus
}
#endif

#endif /* STA_PS2_LAYOUTS_H */
