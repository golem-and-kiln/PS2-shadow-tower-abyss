#include "sta_port_hooks.h"
#include "sta_menu_mouse.h"
#include "sta_ps2_layouts.h"
#include "ps2_recomp_pc_hooks.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

extern "C" {
#include "eeregs.h"
#include "port/controls.h"
#include "port/debug.h"
#include "port/host.h"
#include "port/overlay.h"
#include "port/platform.h"
#include "port/savestate.h"
#include "port/settings.h"
}

namespace
{
    constexpr uint32_t STA_FUNC_SWAP_DBUFF             = 0x00101028u;
    constexpr uint32_t STA_FUNC_VIEW_SCREEN_MAT        = 0x00102FC0u;
    constexpr uint32_t STA_FUNC_BUILD_CAMERA_MATRICES  = 0x001294A0u;
    constexpr uint32_t STA_FUNC_RUN_SESSION_LOOP       = 0x0012B350u;
    constexpr uint32_t STA_FUNC_RUN_MENU_LOOP          = 0x0012B8E0u;
    constexpr uint32_t STA_FUNC_MOVIE_POLL_STOP        = 0x00180F10u;
    constexpr uint32_t STA_FUNC_PAUSE_QUICK_MENU       = 0x0019E2F0u;
    constexpr uint32_t STA_FUNC_PAUSE_MENU             = 0x0019E810u;
    constexpr uint32_t STA_FUNC_DIALOG_OPENING_MOVIE   = 0x001A3C10u;
    constexpr uint32_t STA_FUNC_DIALOG_INTRO_BACKDROP  = 0x001A3CC0u;
    constexpr uint32_t STA_FUNC_DIALOG_INTRO_INPUT     = 0x001A3EC0u;
    constexpr uint32_t STA_FUNC_PLAYER_MOVE_STEP       = 0x001BEFA0u;
    constexpr uint32_t STA_FUNC_PLAYER_CAMERA_POLL_PAD = 0x001C4760u;
    constexpr uint32_t STA_FUNC_MOVIE_INTRO_OVERLAY    = 0x001ED740u;
    constexpr uint32_t STA_FUNC_MOVIE_MENU_LOGO        = 0x001ED9A0u;

    constexpr float STA_MAX_PITCH_RAD = 1.0471976f;

    std::atomic<uint32_t> g_sta_frame_counter{0u};
    std::atomic<uint32_t> g_last_session_frame{0u};
    std::atomic<uint32_t> g_last_menu_loop_frame{0u};
    std::atomic<uint32_t> g_last_player_poll_frame{0u};
    std::atomic<uint32_t> g_last_pause_frame{0u};
    std::atomic<uint32_t> g_last_movie_frame{0u};
    std::atomic<uint32_t> g_last_logo_frame{0u};
    std::atomic<bool>     g_movie_allow_skip{false};

    float g_mouse_yaw_pending = 0.0f;
    float g_mouse_pitch_pending = 0.0f;
    float g_stick_yaw_pending = 0.0f;
    float g_stick_pitch_pending = 0.0f;

    PS2Runtime::RecompiledFunction s_origSwapDBuff            = nullptr;
    PS2Runtime::RecompiledFunction s_origBuildCameraMatrices  = nullptr;
    PS2Runtime::RecompiledFunction s_origRunSessionLoop       = nullptr;
    PS2Runtime::RecompiledFunction s_origRunMenuLoop          = nullptr;
    PS2Runtime::RecompiledFunction s_origMoviePollStop        = nullptr;
    PS2Runtime::RecompiledFunction s_origPauseQuickMenu       = nullptr;
    PS2Runtime::RecompiledFunction s_origPauseMenu            = nullptr;
    PS2Runtime::RecompiledFunction s_origDialogOpeningMovie   = nullptr;
    PS2Runtime::RecompiledFunction s_origDialogIntroBackdrop  = nullptr;
    PS2Runtime::RecompiledFunction s_origDialogIntroInput     = nullptr;
    PS2Runtime::RecompiledFunction s_origPlayerMoveStep       = nullptr;
    PS2Runtime::RecompiledFunction s_origPlayerCameraPollPad  = nullptr;
    PS2Runtime::RecompiledFunction s_origMovieIntroOverlay    = nullptr;
    PS2Runtime::RecompiledFunction s_origMovieMenuLogo        = nullptr;

    inline PS2Runtime::RecompiledFunction lookupTableSlot(uint32_t addr) noexcept
    {
        if (addr < g_ps2RecompiledFunctionTableBase || addr >= g_ps2RecompiledFunctionTableEnd || (addr & 3u) != 0u)
            return nullptr;
        const uint32_t idx = (addr - g_ps2RecompiledFunctionTableBase) >> 2;
        if (idx >= g_ps2RecompiledFunctionTableSlotCount)
            return nullptr;
        return g_ps2RecompiledFunctionTable[idx];
    }

    inline void installAndSaveOriginal(sta_port_hooks::HookInstaller installer,
                                       uint32_t addr,
                                       PS2Runtime::RecompiledFunction wrapper,
                                       PS2Runtime::RecompiledFunction *savedOut) noexcept
    {
        PS2Runtime::RecompiledFunction orig = lookupTableSlot(addr);
        if (orig && savedOut)
        {
            *savedOut = orig;
            installer(addr, wrapper);
        }
    }

    float readGuestF32(const uint8_t *rdram, uint32_t addr) noexcept
    {
        const uint32_t off = addr & PS2_RAM_MASK;
        if (off + 4u > PS2_RAM_SIZE)
            return 0.0f;
        float f = 0.0f;
        std::memcpy(&f, rdram + off, sizeof(f));
        return f;
    }

    float wrapRadians(float a) noexcept
    {
        constexpr float kPi = 3.14159265358979323846f;
        constexpr float kTwoPi = 6.28318530717958647692f;
        while (a > kPi)
            a -= kTwoPi;
        while (a < -kPi)
            a += kTwoPi;
        return a;
    }

    struct GifPacketArg
    {
        int path;
        const uint64_t *qwords;
        size_t bytes;
    };

    void dmacGifSendCb(void *arg)
    {
        const auto *p = static_cast<const GifPacketArg *>(arg);
        port_gs_gif(p->path, p->qwords, p->bytes);
    }

    void sendGifMarker(uint64_t reg, uint64_t value) noexcept
    {
        alignas(16) uint64_t pkt[4] = {
            1ull | (1ull << 15) | (1ull << 60),
            0xEull,
            value,
            reg,
        };
        GifPacketArg arg{2, pkt, sizeof(pkt)};
        port_dmac_call(dmacGifSendCb, &arg);
    }

    StaGuestPtr32 resolvePlayerPosePtr(const uint8_t *rdram) noexcept
    {
        if (!rdram)
            return 0u;
        const StaGuestPtr32 sessionPtr = sta_rdram_read_u32(rdram, STA_ADDR_PLAYER_SESSION_PTR, 0u);
        if (sessionPtr < 0x00100000u || sessionPtr >= PS2_RAM_SIZE)
            return 0u;
        const StaGuestPtr32 sheetPtr = sta_rdram_read_u32(rdram, sessionPtr, STA_SESSION_OFS_SHEET_PTR);
        if (sheetPtr < 0x00100000u || sheetPtr >= PS2_RAM_SIZE)
            return 0u;
        const StaGuestPtr32 posePtr =
            sta_rdram_read_u32(rdram, sheetPtr + STA_SHEET_OFS_MOTION_BLOCK, STA_MOTION_OFS_POSE_STATE_PTR);
        if (posePtr < 0x00100000u || posePtr >= PS2_RAM_SIZE)
            return 0u;
        return posePtr;
    }

    void applyPendingCameraDeltas(uint8_t *rdram) noexcept
    {
        const StaGuestPtr32 posePtr = resolvePlayerPosePtr(rdram);
        if (posePtr == 0u)
            return;

        if (port_controls_take_camera_recenter() != 0)
        {
            sta_rdram_write_f32(rdram, posePtr, STA_POSE_OFS_FACING_PITCH_F32, 0.0f);
            sta_rdram_write_f32(rdram, posePtr, STA_POSE_OFS_CAM_PITCH_F32, 0.0f);
            g_mouse_pitch_pending = 0.0f;
            g_stick_pitch_pending = 0.0f;
        }

        if (g_mouse_yaw_pending == 0.0f && g_mouse_pitch_pending == 0.0f)
            return;

        const float yawStep = g_mouse_yaw_pending;
        const float pitchStep = g_mouse_pitch_pending;
        g_mouse_yaw_pending = 0.0f;
        g_mouse_pitch_pending = 0.0f;

        const float curFacingYaw = sta_rdram_read_f32(rdram, posePtr, STA_POSE_OFS_FACING_YAW_F32);
        const float curFacingPitch = sta_rdram_read_f32(rdram, posePtr, STA_POSE_OFS_FACING_PITCH_F32);
        const float nextFacingYaw = wrapRadians(curFacingYaw - yawStep);
        const float nextFacingPitch = std::clamp(curFacingPitch + pitchStep, -STA_MAX_PITCH_RAD, STA_MAX_PITCH_RAD);

        sta_rdram_write_f32(rdram, posePtr, STA_POSE_OFS_FACING_YAW_F32, nextFacingYaw);
        sta_rdram_write_f32(rdram, posePtr, STA_POSE_OFS_FACING_PITCH_F32, nextFacingPitch);

        const float curCamYaw = sta_rdram_read_f32(rdram, posePtr, STA_POSE_OFS_CAM_YAW_F32);
        const float curCamPitch = sta_rdram_read_f32(rdram, posePtr, STA_POSE_OFS_CAM_PITCH_F32);
        sta_rdram_write_f32(rdram, posePtr, STA_POSE_OFS_CAM_YAW_F32, wrapRadians(curCamYaw - yawStep));
        sta_rdram_write_f32(
            rdram, posePtr, STA_POSE_OFS_CAM_PITCH_F32,
            std::clamp(curCamPitch + pitchStep, -STA_MAX_PITCH_RAD, STA_MAX_PITCH_RAD));
    }

    void tickFrameCommon(uint8_t *rdram) noexcept
    {
        g_sta_frame_counter.fetch_add(1u, std::memory_order_relaxed);
        ps2_port_hooks::refreshViewScreenMatricesIfChanged(rdram);

        if (port_mpeg_state_busy() == nullptr)
            g_movie_allow_skip.store(false, std::memory_order_relaxed);

        const int inGameplay = sta_port_hooks::isInGameplay(rdram) ? 1 : 0;
        float yawDelta = 0.0f;
        float pitchDelta = 0.0f;
        if (inGameplay)
        {
            port_controls_keep_gameplay();
            (void)port_controls_take_gameplay_wheel();

            if (port_controls_is_modern() && port_settings.camera_mode >= 1)
            {
                g_mouse_yaw_pending = wrapRadians(g_mouse_yaw_pending + g_stick_yaw_pending);
                g_mouse_pitch_pending = std::clamp(g_mouse_pitch_pending + g_stick_pitch_pending, -1.0f, 1.0f);
            }
            g_stick_yaw_pending = 0.0f;
            g_stick_pitch_pending = 0.0f;

            if (port_mouse_look(1, &yawDelta, &pitchDelta))
            {
                g_mouse_yaw_pending = wrapRadians(g_mouse_yaw_pending + yawDelta);
                g_mouse_pitch_pending = std::clamp(g_mouse_pitch_pending + pitchDelta, -1.0f, 1.0f);
            }
        }
        else
        {
            (void)port_mouse_look(0, &yawDelta, &pitchDelta);
            (void)port_controls_take_gameplay_wheel();
            (void)port_controls_take_camera_recenter();
            g_mouse_yaw_pending = 0.0f;
            g_mouse_pitch_pending = 0.0f;
            g_stick_yaw_pending = 0.0f;
            g_stick_pitch_pending = 0.0f;
        }

        sta_menu_mouse::onFrameEnd(rdram);
    }

    void hookSwapDBuff(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        tickFrameCommon(rdram);
        if (s_origSwapDBuff)
            s_origSwapDBuff(rdram, ctx, runtime);
    }

    void hookViewScreenMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t destAddr = getRegU32(ctx, 4);
        const uint32_t sp = getRegU32(ctx, 29);
        const float farz = readGuestF32(rdram, sp);
        ps2_port_hooks::applyViewScreenMatrix(rdram,
                                              destAddr,
                                              ctx->f[12],
                                              ctx->f[13],
                                              ctx->f[14],
                                              ctx->f[15],
                                              ctx->f[16],
                                              ctx->f[17],
                                              ctx->f[18],
                                              ctx->f[19],
                                              farz);
        ctx->pc = getRegU32(ctx, 31);
    }

    void hookBuildCameraMatrices(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (port_widescreen())
        {
            ctx->f[13] *= port_widescreen_x_scale();
        }
        if (s_origBuildCameraMatrices)
            s_origBuildCameraMatrices(rdram, ctx, runtime);
    }

    void hookRunSessionLoop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_session_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        Widescreen_Mark(PORT_WIDESCREEN_3D);
        if (s_origRunSessionLoop)
            s_origRunSessionLoop(rdram, ctx, runtime);
    }

    void hookRunMenuLoop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_menu_loop_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        Widescreen_Mark(PORT_WIDESCREEN_3D);
        if (s_origRunMenuLoop)
            s_origRunMenuLoop(rdram, ctx, runtime);
    }

    void hookMoviePollStop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_movie_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_movie_allow_skip.store(true, std::memory_order_relaxed);
        if (s_origMoviePollStop)
            s_origMoviePollStop(rdram, ctx, runtime);
    }

    void hookDialogOpeningMovie(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_movie_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_movie_allow_skip.store(true, std::memory_order_relaxed);
        if (s_origDialogOpeningMovie)
            s_origDialogOpeningMovie(rdram, ctx, runtime);
    }

    void hookDialogIntroBackdrop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_logo_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origDialogIntroBackdrop)
            s_origDialogIntroBackdrop(rdram, ctx, runtime);
    }

    void hookDialogIntroInput(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_logo_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origDialogIntroInput)
            s_origDialogIntroInput(rdram, ctx, runtime);
    }

    void hookMovieIntroOverlay(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_logo_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origMovieIntroOverlay)
            s_origMovieIntroOverlay(rdram, ctx, runtime);
    }

    void hookMovieMenuLogo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_logo_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origMovieMenuLogo)
            s_origMovieMenuLogo(rdram, ctx, runtime);
    }

    void hookPauseQuickMenu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_pause_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origPauseQuickMenu)
            s_origPauseQuickMenu(rdram, ctx, runtime);
    }

    void hookPauseMenu(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_pause_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origPauseMenu)
            s_origPauseMenu(rdram, ctx, runtime);
    }

    void hookPlayerMoveStep(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        applyPendingCameraDeltas(rdram);
        if (s_origPlayerMoveStep)
            s_origPlayerMoveStep(rdram, ctx, runtime);
    }

    void hookPlayerCameraPollPad(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_last_player_poll_frame.store(g_sta_frame_counter.load(std::memory_order_relaxed), std::memory_order_relaxed);
        if (s_origPlayerCameraPollPad)
            s_origPlayerCameraPollPad(rdram, ctx, runtime);
    }
} // namespace

extern "C" void Widescreen_Mark(int what)
{
    if (!port_widescreen())
        return;
    sendGifMarker(PORT_GS_REG_WIDESCREEN, static_cast<uint64_t>(static_cast<uint32_t>(what)));
}

extern "C" uint32_t sta_game_frame_counter(void)
{
    return g_sta_frame_counter.load(std::memory_order_relaxed);
}

extern "C" int sta_is_in_gameplay_c(void)
{
    return sta_port_hooks::isInGameplay(ee_ram) ? 1 : 0;
}

extern "C" void sta_game_readout(PortGameReadout *out)
{
    if (!out)
        return;
    std::memset(out, 0, sizeof(*out));
    out->frame = g_sta_frame_counter.load(std::memory_order_relaxed);
    const uint32_t guestFrames = sta_rdram_read_u32(ee_ram, STA_ADDR_FRAME_COUNTER, 0u);
    if (guestFrames > out->frame)
        out->frame = guestFrames;

    const uint32_t curFrame = g_sta_frame_counter.load(std::memory_order_relaxed);
    const uint32_t logoFrame = g_last_logo_frame.load(std::memory_order_relaxed);
    const uint32_t movieFrame = g_last_movie_frame.load(std::memory_order_relaxed);
    const uint32_t pauseFrame = g_last_pause_frame.load(std::memory_order_relaxed);
    const uint32_t playerFrame = g_last_player_poll_frame.load(std::memory_order_relaxed);
    if (pauseFrame != 0u && (curFrame - pauseFrame) <= 2u)
        out->menu = 2;
    else if ((logoFrame != 0u && (curFrame - logoFrame) <= 2u) ||
             (movieFrame != 0u && (curFrame - movieFrame) <= 2u))
        out->menu = 1;
    else if (playerFrame != 0u && (curFrame - playerFrame) <= 2u)
        out->menu = 0;
    else
        out->menu = 3;

    const StaGuestPtr32 posePtr = resolvePlayerPosePtr(ee_ram);
    if (posePtr != 0u)
    {
        out->heading = sta_rdram_read_f32(ee_ram, posePtr, STA_POSE_OFS_CAM_YAW_F32);
    }
    out->status = sta_rdram_read_u32(ee_ram, STA_ADDR_SCENE_CONTROL_STATE, STA_SCENE_CTRL_OFS_MODE);
}

namespace sta_port_hooks
{
    void installHooks(HookInstaller installer)
    {
        if (!installer)
            return;

        installAndSaveOriginal(installer, STA_FUNC_SWAP_DBUFF, hookSwapDBuff, &s_origSwapDBuff);
        installer(STA_FUNC_VIEW_SCREEN_MAT, hookViewScreenMatrix);
        installAndSaveOriginal(installer, STA_FUNC_BUILD_CAMERA_MATRICES, hookBuildCameraMatrices, &s_origBuildCameraMatrices);
        installAndSaveOriginal(installer, STA_FUNC_RUN_SESSION_LOOP, hookRunSessionLoop, &s_origRunSessionLoop);
        installAndSaveOriginal(installer, STA_FUNC_RUN_MENU_LOOP, hookRunMenuLoop, &s_origRunMenuLoop);
        installAndSaveOriginal(installer, STA_FUNC_MOVIE_POLL_STOP, hookMoviePollStop, &s_origMoviePollStop);
        installAndSaveOriginal(installer, STA_FUNC_PAUSE_QUICK_MENU, hookPauseQuickMenu, &s_origPauseQuickMenu);
        installAndSaveOriginal(installer, STA_FUNC_PAUSE_MENU, hookPauseMenu, &s_origPauseMenu);
        installAndSaveOriginal(installer, STA_FUNC_DIALOG_OPENING_MOVIE, hookDialogOpeningMovie, &s_origDialogOpeningMovie);
        installAndSaveOriginal(installer, STA_FUNC_DIALOG_INTRO_BACKDROP, hookDialogIntroBackdrop, &s_origDialogIntroBackdrop);
        installAndSaveOriginal(installer, STA_FUNC_DIALOG_INTRO_INPUT, hookDialogIntroInput, &s_origDialogIntroInput);
        installAndSaveOriginal(installer, STA_FUNC_PLAYER_MOVE_STEP, hookPlayerMoveStep, &s_origPlayerMoveStep);
        installAndSaveOriginal(installer, STA_FUNC_PLAYER_CAMERA_POLL_PAD, hookPlayerCameraPollPad, &s_origPlayerCameraPollPad);
        installAndSaveOriginal(installer, STA_FUNC_MOVIE_INTRO_OVERLAY, hookMovieIntroOverlay, &s_origMovieIntroOverlay);
        installAndSaveOriginal(installer, STA_FUNC_MOVIE_MENU_LOGO, hookMovieMenuLogo, &s_origMovieMenuLogo);

        sta_menu_mouse::installHooks(installer);
    }

    bool isInGameplay(const uint8_t *rdram) noexcept
    {
        if (port_mpeg_state_busy() != nullptr)
            return false;
        if (sta_rdram_read_s32(rdram, STA_ADDR_MOVIE_ACTIVE_PLAYBACK, 0u) != 0)
            return false;
        if (sta_rdram_read_u8(rdram, STA_ADDR_PLAYER_MENU_BLOCK_FLAG, 0u) == 0u)
            return false;

        const uint32_t curFrame = g_sta_frame_counter.load(std::memory_order_relaxed);
        const uint32_t playerFrame = g_last_player_poll_frame.load(std::memory_order_relaxed);
        const uint32_t pauseFrame = g_last_pause_frame.load(std::memory_order_relaxed);
        const uint32_t logoFrame = g_last_logo_frame.load(std::memory_order_relaxed);
        const uint32_t movieFrame = g_last_movie_frame.load(std::memory_order_relaxed);

        if (playerFrame == 0u || (curFrame - playerFrame) > 2u)
            return false;
        if ((pauseFrame != 0u && (curFrame - pauseFrame) <= 2u) ||
            (logoFrame != 0u && (curFrame - logoFrame) <= 2u) ||
            (movieFrame != 0u && (curFrame - movieFrame) <= 2u))
            return false;
        return resolvePlayerPosePtr(rdram) != 0u;
    }

    bool isInCutscene(const uint8_t *rdram) noexcept
    {
        (void)rdram;
        return false;
    }

    bool isIntroOrCreditsSkipAllowed() noexcept
    {
        const uint32_t curFrame = g_sta_frame_counter.load(std::memory_order_relaxed);
        const uint32_t movieFrame = g_last_movie_frame.load(std::memory_order_relaxed);
        const uint32_t logoFrame = g_last_logo_frame.load(std::memory_order_relaxed);
        if (port_mpeg_state_busy() != nullptr || (movieFrame != 0u && (curFrame - movieFrame) <= 4u))
            return g_movie_allow_skip.load(std::memory_order_relaxed) || (movieFrame != 0u && (curFrame - movieFrame) <= 4u);
        return logoFrame != 0u && (curFrame - logoFrame) <= 2u;
    }

    bool isOnTitleScreen() noexcept
    {
        if (port_mpeg_state_busy() != nullptr)
            return false;
        return !isInGameplay(ee_ram) && !isIntroOrCreditsSkipAllowed();
    }

    bool isOnPushStartScreen() noexcept
    {
        if (port_mpeg_state_busy() != nullptr)
            return false;
        const uint32_t mode = sta_rdram_read_u32(ee_ram, STA_ADDR_SCENE_CONTROL_STATE, STA_SCENE_CTRL_OFS_MODE);
        const int32_t openStep = sta_rdram_read_s32(ee_ram, STA_ADDR_DIALOG_OPENING_STEP, 0u);
        return !isInGameplay(ee_ram) && !isIntroOrCreditsSkipAllowed() && (openStep == 1 || mode == 22u);
    }

    void applyModernPadHooks(uint8_t *rdram, uint8_t *padBuf) noexcept
    {
        if (!padBuf || padBuf[0] != 0u)
            return;

        sta_menu_mouse::applyPadHooks(rdram, padBuf);

        if (!isInGameplay(rdram))
            return;

        if (port_controls_is_modern() && port_settings.camera_mode >= 1)
        {
            const float rx = (static_cast<float>(padBuf[4]) - 128.0f) / 127.0f;
            const float ry = (static_cast<float>(padBuf[5]) - 128.0f) / 127.0f;
            const float mag = std::sqrt(rx * rx + ry * ry);
            const float dz = std::clamp(port_settings.deadzone, 0.05f, 0.40f);
            if (mag > dz)
            {
                const float norm = std::clamp((mag - dz) / (1.0f - dz), 0.0f, 1.0f);
                const float curved = std::pow(norm, 1.35f);
                const float ux = rx / mag;
                const float uy = ry / mag;
                const float scale =
                    0.055f * std::clamp(static_cast<float>(port_controls_mouse_sensitivity()), 0.25f, 4.0f);
                const float xSign = port_controls_invert_x() ? -1.0f : 1.0f;
                const float ySign = port_controls_mouse_invert() ? 1.0f : -1.0f;
                g_stick_yaw_pending = wrapRadians(g_stick_yaw_pending + ux * xSign * curved * scale);
                g_stick_pitch_pending =
                    std::clamp(g_stick_pitch_pending + uy * ySign * curved * scale, -1.0f, 1.0f);
            }
        }
    }
} // namespace sta_port_hooks
