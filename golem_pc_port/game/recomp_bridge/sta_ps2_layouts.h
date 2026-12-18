/*
 * Canonical 32-bit PS2 Guest RDRAM Offsets & Safe Accessors for Shadow Tower Abyss (SLPS_252.17).
 *
 * IMPORTANT (64-bit Windows PC Port vs. 32-bit PS2 EE Guest RDRAM):
 * ShadowTowerAbyssPort.exe is a 64-bit (x64) Windows binary hosting a 32-bit PS2 RDRAM
 * buffer (32 MiB, masked with 0x01FFFFFFu). Because host `void *` is 8 bytes on x64 while
 * PS2 pointers are 4 bytes, NEVER cast `rdram + guest_addr` to a decomp C struct
 * containing native C pointer members (`T *` / `void *`).
 */
#ifndef STA_PS2_LAYOUTS_H
#define STA_PS2_LAYOUTS_H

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
static_assert(sizeof(StaGuestPtr32) == 4u, "PS2 guest pointers must remain 32-bit (4 bytes)");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(StaGuestPtr32) == 4u, "PS2 guest pointers must remain 32-bit (4 bytes)");
#endif

/* Verified Shadow Tower Abyss (SLPS_252.17) PS2 RDRAM globals */
#define STA_ADDR_SYNTH_SYSCALL_TABLE     0x00001000u
#define STA_ADDR_KCOPY_HELPER            0x00114718u
#define STA_ADDR_KFINDADDRESS            0x00114750u
#define STA_ADDR_ENTRY_GP                0x00209B70u

#define STA_ADDR_FRAME_COUNTER           0x00201E94u /* u32 gFrameCounter */
#define STA_ADDR_CORE_SESSION_MODE_FLAG  0x00201E98u /* s32 gCoreSessionModeFlag */
#define STA_ADDR_CORE_MODAL_LOCK_FLAG    0x00201E9Cu /* s32 gCoreModalLockFlag */
#define STA_ADDR_PAUSE_MENU_SUB_MODE     0x00202130u /* s32 gPauseMenuSubMode */
#define STA_ADDR_PLAYER_SESSION_PTR      0x002022E4u /* StaPlayerSession *gPlayerSession */
#define STA_ADDR_MOVIE_ACTIVE_PLAYBACK   0x002023ECu /* s32 gMovieActivePlayback */
#define STA_ADDR_STAGE_ENV_TINT_MODE     0x00222A10u /* s8 gStageEnvTintMode */
#define STA_ADDR_PLAYER_MENU_BLOCK_FLAG  0x00222A11u /* u8 gPlayerMenuInputBlockFlag */
#define STA_ADDR_GFX_MAIN_DISPLAY_PAIR   0x002F1390u /* gGfxMainDisplayPair */
#define STA_ADDR_CAMERA_PROJ_MATRIX      0x002F1900u /* gCameraProjectionMatrix */
#define STA_ADDR_SCENE_CONTROL_STATE     0x004A0B20u /* StaSceneControlState gSceneControlState */
#define STA_ADDR_DIALOG_OPENING_MODE     0x004A4390u /* s32 gDialogOpeningStateMode */
#define STA_ADDR_DIALOG_OPENING_STEP     0x004A4394u /* s32 gDialogOpeningStageStep */

/* Verified 32-bit guest offsets inside StaPlayerSession -> sheet -> motion -> pose_state */
#define STA_SESSION_OFS_SHEET_PTR        0x0518u
#define STA_SHEET_OFS_MOTION_BLOCK       0x0180u
#define STA_MOTION_OFS_POSE_STATE_PTR    0x0018u
#define STA_POSE_OFS_FACING_PITCH_F32    0x0020u /* facing_or_rot.x (radians) */
#define STA_POSE_OFS_FACING_YAW_F32      0x0024u /* facing_or_rot.y (radians) */
#define STA_POSE_OFS_CAM_PITCH_F32       0x0030u /* camera_rotation.x (radians) */
#define STA_POSE_OFS_CAM_YAW_F32         0x0034u /* camera_rotation.y (radians) */

/* StaSceneControlState 32-bit offsets */
#define STA_SCENE_CTRL_OFS_MODE          0x0000u
#define STA_SCENE_CTRL_OFS_PENDING_MODE  0x0004u

typedef struct StaGuestReadoutView {
    StaGuestPtr32 session_ptr;
    StaGuestPtr32 pose_ptr;
    uint32_t      frame_counter;
    uint32_t      session_mode_flag;
    float         cam_yaw_rad;
    float         cam_pitch_rad;
    uint32_t      menu_state;
    uint32_t      status_flags;
} StaGuestReadoutView;

#if defined(__cplusplus)
static_assert(sizeof(StaGuestReadoutView) == 32u, "StaGuestReadoutView must stay 32-bit compact (32 bytes)");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(StaGuestReadoutView) == 32u, "StaGuestReadoutView must stay 32-bit compact (32 bytes)");
#endif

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

static inline void sta_rdram_write_u8(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, uint8_t v) {
    rdram[(base + off) & STA_RDRAM_MASK] = v;
}

static inline void sta_rdram_write_s16(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, int16_t v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

static inline void sta_rdram_write_u32(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, uint32_t v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

static inline void sta_rdram_write_f32(uint8_t *rdram, StaGuestPtr32 base, uint32_t off, float v) {
    memcpy(rdram + ((base + off) & STA_RDRAM_MASK), &v, sizeof(v));
}

#ifdef __cplusplus
}
#endif

#endif /* STA_PS2_LAYOUTS_H */
