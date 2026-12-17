#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_syscalls.h"
#include "ps2_stubs.h"
#include "sta_audio_se.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_set>
#include <vector>

extern "C" {
#include "eekernel.h"
#include "eeregs.h"
#include "libgraph.h"
#include "port/host.h"
#include "port/platform.h"
#include "port/savestate.h"
#include "sifdev.h"
#include "port/audio.h"
#include "sifrpc.h"
}

namespace
{
    constexpr uint32_t kMaxGuestThreads = 64;
    constexpr uint32_t kMaxGuestHandlers = 16;

    struct GuestThreadInfo
    {
        bool used = false;
        int hostTid = 0;
        uint32_t func = 0;
        uint32_t stack = 0;
        uint32_t stackSize = 0;
        uint32_t gp = 0;
        uint32_t prio = 1;
        uint32_t arg = 0;
        bool ownedStack = false;
    };

    GuestThreadInfo g_guestThreads[kMaxGuestThreads];

    void guestThreadEntryTrampoline(void *param)
    {
        auto *info = static_cast<GuestThreadInfo *>(param);
        PS2Runtime *rt = PS2Runtime::instance();
        if (!info || !rt || !rt->hasFunction(info->func))
            return;

        R5900Context ctx;
        ctx.pc = info->func;
        SET_GPR_U32(&ctx, 28, info->gp ? info->gp : rt->defaultGp());
        uint32_t spTop = info->stack + info->stackSize - 0x20u;
        spTop &= ~0xFu;
        SET_GPR_U32(&ctx, 29, spTop);
        SET_GPR_U32(&ctx, 31, PS2_CALLBACK_RETURN_PC);
        SET_GPR_U32(&ctx, 4, info->arg);

        rt->runLoop(ee_ram, &ctx, PS2_CALLBACK_RETURN_PC);
    }

    struct HandlerSlot
    {
        bool used = false;
        int cause = 0;
        int hostId = -1;
        uint32_t func = 0;
        uint32_t gp = 0;
    };

    HandlerSlot g_intcSlots[kMaxGuestHandlers];
    HandlerSlot g_dmacSlots[kMaxGuestHandlers];

    int runGuestHandlerSlot(const HandlerSlot &s, int cause)
    {
        if (!s.used || s.func == 0u)
            return 0;
        PS2Runtime *rt = PS2Runtime::instance();
        if (!rt)
            return 0;
        return static_cast<int>(rt->callGuestFunction(ee_ram, s.func, s.gp, static_cast<uint32_t>(cause)));
    }

    template <int Index>
    int intcTrampoline(int cause)
    {
        return runGuestHandlerSlot(g_intcSlots[Index], cause);
    }

    template <int Index>
    int dmacTrampoline(int channel)
    {
        return runGuestHandlerSlot(g_dmacSlots[Index], channel);
    }

    using HostHandlerFn = int (*)(int);

    constexpr HostHandlerFn kIntcTrampolines[kMaxGuestHandlers] = {
        intcTrampoline<0>,  intcTrampoline<1>,  intcTrampoline<2>,  intcTrampoline<3>,
        intcTrampoline<4>,  intcTrampoline<5>,  intcTrampoline<6>,  intcTrampoline<7>,
        intcTrampoline<8>,  intcTrampoline<9>,  intcTrampoline<10>, intcTrampoline<11>,
        intcTrampoline<12>, intcTrampoline<13>, intcTrampoline<14>, intcTrampoline<15>,
    };

    constexpr HostHandlerFn kDmacTrampolines[kMaxGuestHandlers] = {
        dmacTrampoline<0>,  dmacTrampoline<1>,  dmacTrampoline<2>,  dmacTrampoline<3>,
        dmacTrampoline<4>,  dmacTrampoline<5>,  dmacTrampoline<6>,  dmacTrampoline<7>,
        dmacTrampoline<8>,  dmacTrampoline<9>,  dmacTrampoline<10>, dmacTrampoline<11>,
        dmacTrampoline<12>, dmacTrampoline<13>, dmacTrampoline<14>, dmacTrampoline<15>,
    };

    struct EventFlagSlot
    {
        bool used = false;
        uint32_t bits = 0;
    };
    EventFlagSlot g_eventFlags[64];

    uint32_t g_vsyncFlagAddr = 0;
    uint32_t g_vsyncCountAddr = 0;
    bool g_vsyncHandlerInstalled = false;

    int vsyncFlagIntcHandler(int cause)
    {
        (void)cause;
        if (g_vsyncFlagAddr != 0u)
            sta_bridge::guestWriteU32(ee_ram, g_vsyncFlagAddr, 1u);
        if (g_vsyncCountAddr != 0u)
        {
            uint32_t c = sta_bridge::guestReadU32(ee_ram, g_vsyncCountAddr);
            sta_bridge::guestWriteU32(ee_ram, g_vsyncCountAddr, c + 1u);
        }
        return 0;
    }

    uint32_t g_sifRegs[32] = {};
    uint32_t g_sifSregs[32] = {};
    bool g_sifRegsInited = false;

    void ensureSifRegsInit()
    {
        if (!g_sifRegsInited)
        {
            g_sifRegsInited = true;
            std::memset(g_sifRegs, 0, sizeof(g_sifRegs));
            std::memset(g_sifSregs, 0, sizeof(g_sifSregs));
            g_sifSregs[4] = 0x00070000u; // SIF_STAT_BOOTEND | SIF_STAT_CMDINIT | SIF_STAT_SIFINIT
        }
    }

    uint32_t getSifReg(uint32_t reg)
    {
        ensureSifRegsInit();
        if (reg & 0x80000000u)
        {
            const uint32_t idx = reg & 0x1Fu;
            return g_sifRegs[idx];
        }
        if (reg < 32u)
        {
            if (reg == 4u)
                return g_sifSregs[4] | 0x00070000u;
            return g_sifSregs[reg];
        }
        return 0u;
    }

    void setSifReg(uint32_t reg, uint32_t val)
    {
        ensureSifRegsInit();
        if (reg & 0x80000000u)
            g_sifRegs[reg & 0x1Fu] = val;
        else if (reg < 32u)
            g_sifSregs[reg] = val;
    }

    struct BoundRpcClient
    {
        uint32_t guestAddr = 0;
        unsigned int serverId = 0;
        bool hostBound = false;
        sceSifClientData hostCd{};
    };
    std::mutex g_rpc_client_mutex;
    BoundRpcClient g_rpcClients[32];

    std::mutex g_unknown_syscall_mutex;
    std::unordered_set<int32_t> g_unknown_syscalls;
} // namespace

namespace sta_bridge
{
    int bindRpcClient(uint8_t *rdram, uint32_t guestCdAddr, unsigned int serverId)
    {
        std::lock_guard<std::mutex> lock(g_rpc_client_mutex);
        BoundRpcClient *slot = nullptr;
        for (auto &c : g_rpcClients)
        {
            if (c.guestAddr == guestCdAddr && guestCdAddr != 0u)
            {
                slot = &c;
                break;
            }
            if (!slot && c.guestAddr == 0u)
                slot = &c;
        }
        if (!slot)
            slot = &g_rpcClients[0];

        std::memset(slot, 0, sizeof(*slot));
        slot->guestAddr = guestCdAddr;
        slot->serverId = serverId;
        if (serverId == 0x1010u)
        {
            ::sceSifBindRpc(&slot->hostCd, serverId, 0);
            slot->hostBound = true;
        }
        else if (serverId == 0x101Au || serverId == 0x102Au)
        {
            slot->hostCd.command = serverId;
            slot->hostBound = false;
        }
        else
        {
            static std::unordered_set<unsigned int> warnedServers;
            if (warnedServers.insert(serverId).second)
            {
                std::fprintf(stderr, "[sta-sif] bindRpc(0x%X) using local compatibility server\n", serverId);
            }
            slot->hostCd.command = serverId;
            slot->hostBound = false;
        }

        if (guestCdAddr != 0u)
        {
            sta_bridge::guestWriteU32(rdram, guestCdAddr + 0x10u, serverId);
            sta_bridge::guestWriteU32(rdram, guestCdAddr + 0x24u, 0x80000000u | serverId);
        }
        return 0;
    }

    int callRpcClient(uint8_t *rdram,
                      PS2Runtime *runtime,
                      uint32_t guestCdAddr,
                      unsigned int rpcNum,
                      unsigned int mode,
                      uint32_t sendAddr,
                      int sendSize,
                      uint32_t recvAddr,
                      int recvSize,
                      uint32_t endFunc,
                      uint32_t endParam)
    {
        BoundRpcClient copy{};
        bool found = false;
        {
            std::lock_guard<std::mutex> lock(g_rpc_client_mutex);
            for (const auto &c : g_rpcClients)
            {
                if (c.guestAddr == guestCdAddr && guestCdAddr != 0u)
                {
                    copy = c;
                    found = true;
                    break;
                }
            }
        }
        if (!found && guestCdAddr != 0u)
        {
            const uint32_t sid = sta_bridge::guestReadU32(rdram, guestCdAddr + 0x10u);
            if (sid != 0u)
            {
                bindRpcClient(rdram, guestCdAddr, sid);
                std::lock_guard<std::mutex> lock(g_rpc_client_mutex);
                for (const auto &c : g_rpcClients)
                {
                    if (c.guestAddr == guestCdAddr)
                    {
                        copy = c;
                        found = true;
                        break;
                    }
                }
            }
        }

        void *sendPtr = sta_bridge::guestPtr(rdram, sendAddr);
        void *recvPtr = sta_bridge::guestPtr(rdram, recvAddr);
        if (::getenv("STA_WATCH_BOOT") != nullptr)
        {
            std::fprintf(stderr, "[sta-watch-rpc] enter cd=0x%08X found=%d hostBound=%d sid=0x%X rpcNum=0x%08X mode=%u send=0x%08X(%d) recv=0x%08X(%d) end=0x%08X\n",
                         guestCdAddr, found ? 1 : 0, copy.hostBound ? 1 : 0, copy.serverId,
                         rpcNum, mode, sendAddr, sendSize, recvAddr, recvSize, endFunc);
        }
        int rc = 0;

        if (found && copy.hostBound && copy.hostCd.server != nullptr)
        {
            rc = ::sceSifCallRpc(&copy.hostCd, rpcNum, mode, sendPtr, sendSize, recvPtr, recvSize, nullptr, nullptr);
        }
        else if (found && copy.serverId == 0x101Au)
        {
            // Shadow Tower Abyss unified IOP RPC hub (channel in high nibble, subcmd in low 28 bits).
            // IopRpc_CallRaw passes gIopRpcTransferBuf as BOTH sendPtr and recvPtr, so copy sendPtr BEFORE zeroing recvPtr.
            static std::atomic<int32_t> s_staStreamStatus{0};
            const uint32_t channel = (rpcNum >> 28) & 0xFu;
            const uint32_t subcmd = rpcNum & 0x0FFFFFFFu;
            int32_t replyWord = 1;
            bool wroteRecvDirectly = false;

            uint8_t sendCopy[512] = {};
            const int copyBytes = (sendPtr && sendSize > 0) ? std::min(sendSize, 512) : 0;
            if (copyBytes > 0)
                std::memcpy(sendCopy, sendPtr, static_cast<size_t>(copyBytes));

            if (recvPtr && recvSize > 0)
                std::memset(recvPtr, 0, static_cast<size_t>(recvSize));

            switch (channel)
            {
            case 0u: // SYS
                if (subcmd == 0x00020000u)
                {
                    uint32_t allocSize = 0u;
                    if (copyBytes >= 4)
                        std::memcpy(&allocSize, sendCopy, sizeof(allocSize));
                    const uint32_t iopAddr = ::sceSifAllocIopHeap(allocSize ? allocSize : 16u);
                    replyWord = static_cast<int32_t>(iopAddr);
                }
                else if (subcmd == 0x00030000u)
                {
                    replyWord = 0x00100000; // free IOP memory estimate (1 MiB)
                }
                else if (subcmd == 0x00040000u)
                {
                    // EnbAudio_SetCoreMasterVolume(core, left_vol, right_vol)
                    if (copyBytes >= 12)
                    {
                        uint32_t uargs[3] = {};
                        std::memcpy(uargs, sendCopy, sizeof(uargs));
                        const uint32_t core = uargs[0] & 1u;
                        const uint32_t leftVol = uargs[1] & 0xFFFFu;
                        const uint32_t rightVol = uargs[2] & 0xFFFFu;
                        const uint32_t setLeft[2] = {core | 0x0980u, leftVol};
                        const uint32_t setRight[2] = {core | 0x0A80u, rightVol};
                        (void)::port_sdrdrv_call(0x8010, setLeft);
                        (void)::port_sdrdrv_call(0x8010, setRight);
                    }
                    replyWord = 1;
                }
                break;
            case 3u: // stream_iop (ADX / IOP BGM streamer)
                if (subcmd == 0x020A0000u)
                {
                    s_staStreamStatus.store(3, std::memory_order_relaxed);
                    replyWord = 1;
                }
                else if (subcmd == 0x02010000u)
                {
                    s_staStreamStatus.store(8, std::memory_order_relaxed);
                    replyWord = 1;
                }
                else if (subcmd == 0x02060000u || subcmd == 0x020E0000u || subcmd == 0x00010000u)
                {
                    s_staStreamStatus.store(0, std::memory_order_relaxed);
                    replyWord = 1;
                }
                else if (subcmd == 0x02070000u)
                {
                    replyWord = s_staStreamStatus.load(std::memory_order_relaxed);
                }
                else
                {
                    replyWord = 1;
                }
                break;
            case 4u: // AUDIO -> Shadow Tower Abyss channel 4 sound commands mapped onto FSIOPSND
            {
                if (subcmd == 0x00000100u)
                {
                    ::port_fsiopsnd_call(0x10u, sendCopy, copyBytes, recvPtr, recvSize);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00000400u)
                {
                    // STA master SE volume -> FSIOPSND 0x30 (masterVol in ARG(1)) + Core 0 SE mixer
                    uint32_t mv = 0x3FFFu;
                    if (copyBytes >= 4)
                        std::memcpy(&mv, sendCopy, sizeof(mv));
                    sta_audio_se::SeEngine::instance().setMasterVolume(mv);
                    uint8_t shiftedSend[256] = {};
                    const int shiftCopy = std::min(copyBytes, 252);
                    if (shiftCopy > 0)
                        std::memcpy(shiftedSend + 4, sendCopy, static_cast<size_t>(shiftCopy));
                    ::port_fsiopsnd_call(0x30u, shiftedSend, shiftCopy + 4, recvPtr, recvSize);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00000500u)
                {
                    // STA IopRpc_EnableAudioOutput -> FSIOPSND 0x40 (resume)
                    ::port_fsiopsnd_call(0x40u, nullptr, 0, recvPtr, recvSize);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00000600u)
                {
                    // STA IopRpc_ResetAudioOutput -> FSIOPSND 0x50 (pause/stop)
                    sta_audio_se::SeEngine::instance().keyOffMasks(0xFFFFFFu, 0u);
                    ::port_fsiopsnd_call(0x50u, nullptr, 0, recvPtr, recvSize);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00000800u || subcmd == 0x00000900u ||
                         subcmd == 0x00000A00u || subcmd == 0x00000B00u ||
                         subcmd == 0x00000C00u)
                {
                    // 0x800=trans_status, 0x900=voice_trans, 0xA00=PACKET_ADDR, 0xB00=copy_packet, 0xC00=stereo_mode
                    uint8_t shiftedSend[256] = {};
                    const int shiftCopy = std::min(copyBytes, 252);
                    if (shiftCopy > 0)
                        std::memcpy(shiftedSend + 4, sendCopy, static_cast<size_t>(shiftCopy));
                    ::port_fsiopsnd_call(subcmd >> 4, shiftedSend, shiftCopy + 4, recvPtr, recvSize);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00001100u)
                {
                    sta_audio_se::SeEngine::instance().flushCmdQueue(
                        sendCopy, copyBytes, reinterpret_cast<uint8_t *>(recvPtr), recvSize);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00010100u)
                {
                    if (copyBytes >= 12)
                    {
                        uint32_t uargs[3] = {};
                        std::memcpy(uargs, sendCopy, sizeof(uargs));
                        sta_audio_se::SeEngine::instance().bindHdBank(uargs[0], uargs[1], uargs[2]);
                    }
                    replyWord = 0;
                }
                else if (subcmd == 0x00010300u)
                {
                    uint32_t chanId = 0u;
                    if (copyBytes >= 4)
                        std::memcpy(&chanId, sendCopy, sizeof(chanId));
                    sta_audio_se::SeEngine::instance().allNoteOff(chanId);
                    replyWord = 0;
                }
                else if (subcmd == 0x00010700u)
                {
                    if (copyBytes >= 8)
                    {
                        uint32_t masks[2] = {};
                        std::memcpy(masks, sendCopy, sizeof(masks));
                        sta_audio_se::SeEngine::instance().keyOffMasks(masks[0], masks[1]);
                    }
                    replyWord = 0;
                }
                else if (subcmd == 0x00020000u)
                {
                    if (copyBytes >= 8)
                    {
                        uint32_t uargs[2] = {};
                        std::memcpy(uargs, sendCopy, sizeof(uargs));
                        sta_audio_se::SeEngine::instance().bindSqBank(uargs[0], uargs[1]);
                    }
                    replyWord = 0;
                }
                else if (subcmd == 0x00411C00u)
                {
                    sta_audio_se::SeEngine::instance().flushVoiceUpdates(sendCopy, copyBytes);
                    replyWord = 0;
                }
                else if (subcmd == 0x00010A00u || subcmd == 0x00020A00u)
                {
                    replyWord = 0;
                }
                else if (subcmd == 0x00400800u)
                {
                    // IopRpc_SubmitAudioStreamSlot expects non-zero on submission
                    replyWord = 1;
                }
                else if (subcmd == 0x00020700u)
                {
                    sta_audio_se::SeEngine::instance().pollActiveVoices(
                        reinterpret_cast<uint32_t *>(recvPtr), recvSize / 4);
                    wroteRecvDirectly = true;
                }
                else if (subcmd == 0x00810200u)
                {
                    wroteRecvDirectly = true;
                }
                else
                {
                    replyWord = 0;
                }
                break;
            }
            case 5u: // SOUND / BGM ADS streamer (Channel 5 -> FSIOPSND ADS commands)
            {
                uint8_t shiftedSend[256] = {};
                const int shiftCopy = std::min(copyBytes, 252);
                if (shiftCopy > 0)
                    std::memcpy(shiftedSend + 4, sendCopy, static_cast<size_t>(shiftCopy));
                int32_t adsRet = 0;

                if (subcmd == 0x03020000u) // ENB_IOP_CMD_SND_START(ch, lsn, size) -> adsSetWithLsn (0x30C0)
                {
                    ::port_fsiopsnd_call(0x30C0u, shiftedSend, shiftCopy + 4, &adsRet, sizeof(adsRet));
                    replyWord = (adsRet == 0) ? 1 : 0;
                }
                else if (subcmd == 0x03030000u) // ENB_IOP_CMD_SND_RESET / sync poll -> adsSync (0x30B0)
                {
                    ::port_fsiopsnd_call(0x30B0u, nullptr, 0, &adsRet, sizeof(adsRet));
                    replyWord = adsRet;
                }
                else if (subcmd == 0x03060000u) // ENB_IOP_CMD_SND_QUERY_POS(ch, loop) -> adsStart (0x3020)
                {
                    uint32_t ch = 0u;
                    if (copyBytes >= 4)
                        std::memcpy(&ch, sendCopy, sizeof(ch));
                    ch &= 1u;
                    // Restore Core master volume & AutoDMA + Core 0 mix after PSS movie fade-outs
                    const uint32_t setMmix[2] = {ch | 0x0800u, (ch == 1u) ? 0x0FFCu : 0x0FF0u};
                    const uint32_t setMvolL[2] = {ch | 0x0980u, 0x3FFFu};
                    const uint32_t setMvolR[2] = {ch | 0x0A80u, 0x3FFFu};
                    (void)::port_sdrdrv_call(0x8010, setMmix);
                    (void)::port_sdrdrv_call(0x8010, setMvolL);
                    (void)::port_sdrdrv_call(0x8010, setMvolR);
                    if (ch == 1u)
                    {
                        const uint32_t c1AvolL[2] = {1u | 0x0D80u, 0x7FFFu};
                        const uint32_t c1AvolR[2] = {1u | 0x0E80u, 0x7FFFu};
                        (void)::port_sdrdrv_call(0x8010, c1AvolL);
                        (void)::port_sdrdrv_call(0x8010, c1AvolR);
                    }
                    ::port_fsiopsnd_call(0x3020u, shiftedSend, shiftCopy + 4, &adsRet, sizeof(adsRet));
                    replyWord = (adsRet == 0) ? 1 : 0;
                }
                else if (subcmd == 0x03090000u) // ENB_IOP_CMD_SND_PAN_VOL(ch, l, r) -> adsVolume (0x3070)
                {
                    ::port_fsiopsnd_call(0x3070u, shiftedSend, shiftCopy + 4, &adsRet, sizeof(adsRet));
                    replyWord = (adsRet == 0) ? 1 : 0;
                }
                else if (subcmd == 0x03070000u) // ENB_IOP_CMD_SND_STOP(ch) -> adsStop (0x3050)
                {
                    ::port_fsiopsnd_call(0x3050u, shiftedSend, shiftCopy + 4, &adsRet, sizeof(adsRet));
                    replyWord = (adsRet == 0) ? 1 : 0;
                }
                else if (subcmd == 0x03040000u) // ENB_IOP_CMD_SND_CTRL(ch) -> adsClose (0x3030)
                {
                    ::port_fsiopsnd_call(0x3030u, shiftedSend, shiftCopy + 4, &adsRet, sizeof(adsRet));
                    replyWord = (adsRet == 0) ? 1 : 0;
                }
                else if (subcmd == 0x00030000u) // STA IopRpc_StreamPause
                {
                    ::port_fsiopsnd_call(0x50u, nullptr, 0, &adsRet, sizeof(adsRet));
                    replyWord = 1;
                }
                else if (subcmd == 0x00040000u) // STA IopRpc_StreamResume
                {
                    for (uint32_t core = 0u; core < 2u; ++core)
                    {
                        const uint32_t setMvolL[2] = {core | 0x0980u, 0x3FFFu};
                        const uint32_t setMvolR[2] = {core | 0x0A80u, 0x3FFFu};
                        (void)::port_sdrdrv_call(0x8010, setMvolL);
                        (void)::port_sdrdrv_call(0x8010, setMvolR);
                    }
                    ::port_fsiopsnd_call(0x40u, nullptr, 0, &adsRet, sizeof(adsRet));
                    replyWord = 1;
                }
                else if (subcmd == 0x00050000u) // STA IopRpc_StreamInit(leftVol, rightVol)
                {
                    uint32_t lv = 0x3FFFu, rv = 0x3FFFu;
                    if (copyBytes >= 8)
                    {
                        std::memcpy(&lv, sendCopy + 0, 4);
                        std::memcpy(&rv, sendCopy + 4, 4);
                    }
                    for (uint32_t core = 0u; core < 2u; ++core)
                    {
                        const uint32_t setMmix[2] = {core | 0x0800u, (core == 1u) ? 0x0FFCu : 0x0FF0u};
                        const uint32_t setMvolL[2] = {core | 0x0980u, lv & 0xFFFFu};
                        const uint32_t setMvolR[2] = {core | 0x0A80u, rv & 0xFFFFu};
                        (void)::port_sdrdrv_call(0x8010, setMmix);
                        (void)::port_sdrdrv_call(0x8010, setMvolL);
                        (void)::port_sdrdrv_call(0x8010, setMvolR);
                    }
                    {
                        const uint32_t c1AvolL[2] = {1u | 0x0D80u, 0x7FFFu};
                        const uint32_t c1AvolR[2] = {1u | 0x0E80u, 0x7FFFu};
                        (void)::port_sdrdrv_call(0x8010, c1AvolL);
                        (void)::port_sdrdrv_call(0x8010, c1AvolR);
                    }
                    replyWord = 1;
                }
                else
                {
                    replyWord = 1;
                }
                break;
            }
            default:
                replyWord = 1;
                break;
            }

            if (!wroteRecvDirectly && recvPtr && recvSize >= 4)
                std::memcpy(recvPtr, &replyWord, sizeof(replyWord));
        }
        else
        {
            if (recvPtr && recvSize > 0)
                std::memset(recvPtr, 0, static_cast<size_t>(recvSize));
            if (recvPtr && recvSize >= 4)
            {
                const int32_t ok = 1;
                std::memcpy(recvPtr, &ok, 4);
            }
        }

        if (endFunc != 0u && runtime)
            runtime->callGuestFunction(rdram, endFunc, runtime->defaultGp(), endParam);
        if (::getenv("STA_WATCH_BOOT") != nullptr)
            std::fprintf(stderr, "[sta-watch-rpc] exit rpcNum=0x%08X rc=%d\n", rpcNum, rc);
        return rc;
    }

    int checkStatRpcClient(uint32_t guestCdAddr)
    {
        (void)guestCdAddr;
        return 0;
    }

    void removeRpcClient(uint32_t guestCdAddr)
    {
        std::lock_guard<std::mutex> lock(g_rpc_client_mutex);
        for (auto &c : g_rpcClients)
        {
            if (c.guestAddr == guestCdAddr)
                c.guestAddr = 0u;
        }
    }
} // namespace sta_bridge

void PS2Runtime::handleSyscall(uint8_t *rdram, R5900Context *ctx, uint32_t encodedSyscallId)
{
    int32_t num = static_cast<int32_t>(encodedSyscallId);
    if (num == 0)
        num = getRegS32(ctx, 3); // $v1

    const uint32_t a0 = getRegU32(ctx, 4);
    const uint32_t a1 = getRegU32(ctx, 5);
    const uint32_t a2 = getRegU32(ctx, 6);
    const uint32_t a3 = getRegU32(ctx, 7);
    const uint32_t t0 = getRegU32(ctx, 8);

    switch (num)
    {
    case 0x01: // ResetEE
        setReturnS32(ctx, 0);
        break;
    case 0x02: // SetGsCrt(inter, omode, ffmd)
        ::sceGsResetGraph(0, static_cast<short>(a0), static_cast<short>(a1), static_cast<short>(a2));
        setReturnS32(ctx, 0);
        break;
    case 0x04: // Exit
        ::Exit(static_cast<int>(a0));
        break;
    case 0x06: // LoadExecPS2
    case 0x07: // ExecPS2
        ::Exit(0);
        break;
    case 0x10: // AddIntcHandler(cause, handler, next)
    {
        int id = -1;
        for (int i = 0; i < static_cast<int>(kMaxGuestHandlers); ++i)
        {
            if (!g_intcSlots[i].used)
            {
                g_intcSlots[i].used = true;
                g_intcSlots[i].cause = static_cast<int>(a0);
                g_intcSlots[i].func = a1;
                g_intcSlots[i].gp = getRegU32(ctx, 28);
                id = ::AddIntcHandler(static_cast<int>(a0), kIntcTrampolines[i], static_cast<int>(a2));
                g_intcSlots[i].hostId = id;
                break;
            }
        }
        setReturnS32(ctx, id);
        break;
    }
    case 0x11: // RemoveIntcHandler(cause, id)
    {
        for (auto &s : g_intcSlots)
        {
            if (s.used && s.hostId == static_cast<int>(a1))
                s.used = false;
        }
        setReturnS32(ctx, ::RemoveIntcHandler(static_cast<int>(a0), static_cast<int>(a1)));
        break;
    }
    case 0x12: // AddDmacHandler(channel, handler, next)
    {
        int id = -1;
        for (int i = 0; i < static_cast<int>(kMaxGuestHandlers); ++i)
        {
            if (!g_dmacSlots[i].used)
            {
                g_dmacSlots[i].used = true;
                g_dmacSlots[i].cause = static_cast<int>(a0);
                g_dmacSlots[i].func = a1;
                g_dmacSlots[i].gp = getRegU32(ctx, 28);
                id = ::AddDmacHandler(static_cast<int>(a0), kDmacTrampolines[i], static_cast<int>(a2));
                g_dmacSlots[i].hostId = id;
                break;
            }
        }
        setReturnS32(ctx, id);
        break;
    }
    case 0x13: // RemoveDmacHandler(channel, id)
    {
        for (auto &s : g_dmacSlots)
        {
            if (s.used && s.hostId == static_cast<int>(a1))
                s.used = false;
        }
        setReturnS32(ctx, ::RemoveDmacHandler(static_cast<int>(a0), static_cast<int>(a1)));
        break;
    }
    case 0x14:  // EnableIntc
    case -0x1A: // iEnableIntc
        setReturnS32(ctx, ::EnableIntc(static_cast<int>(a0)));
        break;
    case 0x15:  // DisableIntc
    case -0x1B: // iDisableIntc
        setReturnS32(ctx, ::DisableIntc(static_cast<int>(a0)));
        break;
    case 0x16:  // EnableDmac
    case -0x1C: // iEnableDmac
        setReturnS32(ctx, ::EnableDmac(static_cast<int>(a0)));
        break;
    case 0x17:  // DisableDmac
    case -0x1D: // iDisableDmac
        setReturnS32(ctx, ::DisableDmac(static_cast<int>(a0)));
        break;
    case 0x18:  // SetAlarm
    case -0x1E: // iSetAlarm
        setReturnS32(ctx, 1);
        break;
    case 0x19:  // ReleaseAlarm
    case -0x1F: // iReleaseAlarm
        setReturnS32(ctx, 0);
        break;
    case 0x20: // CreateThread(ee_thread_t*)
    {
        const uint32_t func = sta_bridge::guestReadU32(rdram, a0 + 0x04u);
        uint32_t stack = sta_bridge::guestReadU32(rdram, a0 + 0x08u);
        const int32_t stackSize = static_cast<int32_t>(sta_bridge::guestReadU32(rdram, a0 + 0x0Cu));
        const uint32_t gp = sta_bridge::guestReadU32(rdram, a0 + 0x10u);
        const int prio = static_cast<int>(sta_bridge::guestReadU32(rdram, a0 + 0x14u));
        bool ownedStack = false;
        const uint32_t allocSize = (stackSize > 0) ? static_cast<uint32_t>(stackSize) : 0x4000u;
        if (stack == 0u)
        {
            stack = guestMalloc(allocSize, 16u);
            ownedStack = (stack != 0u);
        }

        int freeSlot = -1;
        for (int i = 2; i < static_cast<int>(kMaxGuestThreads); ++i)
        {
            if (!g_guestThreads[i].used)
            {
                freeSlot = i;
                break;
            }
        }
        if (freeSlot < 0)
        {
            if (ownedStack)
                guestFree(stack);
            setReturnS32(ctx, -1);
            break;
        }

        GuestThreadInfo &info = g_guestThreads[freeSlot];
        info.used = true;
        info.func = func;
        info.stack = stack;
        info.stackSize = allocSize;
        info.gp = gp ? gp : m_defaultGp;
        info.prio = static_cast<uint32_t>(prio);
        info.arg = 0u;
        info.ownedStack = ownedStack;

        struct ThreadParam tp{};
        tp.entry = guestThreadEntryTrampoline;
        tp.stackSize = static_cast<int>(allocSize);
        tp.initPriority = prio;
        tp.currentPriority = prio;
        const int hostTid = ::ee_CreateThread(&tp);
        if (hostTid <= 0)
        {
            info.used = false;
            if (ownedStack)
                guestFree(stack);
            setReturnS32(ctx, -1);
            break;
        }
        info.hostTid = hostTid;
        setReturnS32(ctx, hostTid);
        break;
    }
    case 0x21: // DeleteThread
    {
        const int tid = static_cast<int>(a0);
        const int ret = ::DeleteThread(tid);
        if (ret >= 0)
        {
            for (auto &t : g_guestThreads)
            {
                if (t.used && t.hostTid == tid)
                {
                    if (t.ownedStack)
                        guestFree(t.stack);
                    t.used = false;
                    break;
                }
            }
        }
        setReturnS32(ctx, ret);
        break;
    }
    case 0x22: // StartThread(tid, arg)
    {
        const int tid = static_cast<int>(a0);
        GuestThreadInfo *found = nullptr;
        for (auto &t : g_guestThreads)
        {
            if (t.used && t.hostTid == tid)
            {
                t.arg = a1;
                found = &t;
                break;
            }
        }
        setReturnS32(ctx, ::StartThread(tid, found));
        break;
    }
    case 0x23: // ExitThread
        ::ee_ExitThread();
        break;
    case 0x24: // ExitDeleteThread
        ::ee_ExitThread();
        break;
    case 0x25:  // TerminateThread
    case -0x26: // iTerminateThread
        setReturnS32(ctx, ::ee_TerminateThread(static_cast<int>(a0)));
        break;
    case 0x27:  // DisableDispatchThread
    case -0x27:
    case 0x28:  // EnableDispatchThread
    case -0x28:
        setReturnS32(ctx, 0);
        break;
    case 0x29:  // ChangeThreadPriority
    case -0x2A: // iChangeThreadPriority
        setReturnS32(ctx, ::ChangeThreadPriority(static_cast<int>(a0), static_cast<int>(a1)));
        break;
    case 0x2B:  // RotateThreadReadyQueue
    case -0x2C: // iRotateThreadReadyQueue
        setReturnS32(ctx, ::RotateThreadReadyQueue(static_cast<int>(a0)));
        break;
    case 0x2D:  // ReleaseWaitThread
    case -0x2E:
        setReturnS32(ctx, ::WakeupThread(static_cast<int>(a0)));
        break;
    case 0x2F:  // GetThreadId
    case -0x2F:
        setReturnS32(ctx, ::GetThreadId());
        break;
    case 0x30:  // ReferThreadStatus
    case -0x31:
    {
        if (a1 != 0u)
        {
            const int targetTid = (static_cast<int>(a0) == 0) ? ::GetThreadId() : static_cast<int>(a0);
            uint32_t prio = 1u;
            for (const auto &t : g_guestThreads)
            {
                if (t.used && t.hostTid == targetTid)
                {
                    prio = t.prio;
                    break;
                }
            }
            if (uint8_t *p = sta_bridge::guestPtr(rdram, a1))
                std::memset(p, 0, 0x30u);
            sta_bridge::guestWriteU32(rdram, a1 + 0x00u, 0x01u); // THS_RUN
            sta_bridge::guestWriteU32(rdram, a1 + 0x14u, prio);  // currentPriority
            sta_bridge::guestWriteU32(rdram, a1 + 0x18u, prio);  // initPriority
        }
        setReturnS32(ctx, 1);
        break;
    }
    case 0x32: // SleepThread
        setReturnS32(ctx, ::SleepThread());
        break;
    case 0x33: // WakeupThread
        setReturnS32(ctx, ::WakeupThread(static_cast<int>(a0)));
        break;
    case -0x34: // iWakeupThread
        setReturnS32(ctx, ::iWakeupThread(static_cast<int>(a0)));
        break;
    case 0x35:  // CancelWakeupThread
    case -0x36:
    case 0x37:  // SuspendThread
    case -0x38:
    case 0x39:  // ResumeThread
    case -0x3A:
        setReturnS32(ctx, 0);
        break;
    case 0x3C: // SetupThread(gp, stack, stack_size, args, root_func)
    {
        if (a0 != 0u)
            m_defaultGp = a0;
        // port_kernel_init() runs main at priority 1 (matching EE InitThread), so helper threads
        // created at priority 1 (e.g. EnbMpegDec_ResetAndRestart, EnbIopRpc) can run via RotateThreadReadyQueue(1).
        ::ChangeThreadPriority(::GetThreadId(), 1);
        uint32_t sp = PS2_MAIN_STACK_TOP;
        if (a1 != 0xFFFFFFFFu && a1 != 0u)
        {
            const int32_t ssz = static_cast<int32_t>(a2);
            sp = (ssz > 0) ? (a1 + static_cast<uint32_t>(ssz)) : a1;
        }
        sp &= ~0xFu;
        setReturnU32(ctx, sp);
        break;
    }
    case 0x3D: // SetupHeap(heap_start, heap_size)
    {
        uint32_t limit = PS2_GUEST_HEAP_LIMIT;
        if (a1 != 0u && a1 != 0xFFFFFFFFu)
        {
            const uint64_t cand = static_cast<uint64_t>(a0) + static_cast<uint64_t>(a1);
            if (cand < PS2_GUEST_HEAP_LIMIT)
                limit = static_cast<uint32_t>(cand);
        }
        configureGuestHeap(a0, limit);
        setReturnU32(ctx, a0);
        break;
    }
    case 0x3E: // EndOfHeap
    case 0x3F:
        setReturnU32(ctx, m_guestHeapLimit);
        break;
    case 0x40: // CreateSema(ee_sema_t*)
    {
        struct SemaParam sp{};
        sp.maxCount = static_cast<int>(sta_bridge::guestReadU32(rdram, a0 + 0x04u));
        sp.initCount = static_cast<int>(sta_bridge::guestReadU32(rdram, a0 + 0x08u));
        sp.currentCount = sp.initCount;
        setReturnS32(ctx, ::CreateSema(&sp));
        break;
    }
    case 0x41: // DeleteSema
        setReturnS32(ctx, ::DeleteSema(static_cast<int>(a0)));
        break;
    case 0x42: // SignalSema
        setReturnS32(ctx, ::SignalSema(static_cast<int>(a0)));
        break;
    case -0x43: // iSignalSema
        setReturnS32(ctx, ::iSignalSema(static_cast<int>(a0)));
        break;
    case 0x44: // WaitSema
        setReturnS32(ctx, ::WaitSema(static_cast<int>(a0)));
        break;
    case 0x45:  // PollSema
    case -0x46: // iPollSema
        setReturnS32(ctx, ::PollSema(static_cast<int>(a0)));
        break;
    case 0x47:  // ReferSemaStatus
    case -0x48:
        setReturnS32(ctx, static_cast<int32_t>(a0));
        break;
    case 0x4A: // SetOsdConfigParam
        setReturnS32(ctx, 0);
        break;
    case 0x4B: // GetOsdConfigParam
        if (uint8_t *p = sta_bridge::guestPtr(rdram, a0))
            std::memset(p, 0, 4u);
        setReturnS32(ctx, 0);
        break;
    case 0x5B: // SetVTLBRefillHandler / RFU091
        setReturnS32(ctx, 0);
        break;
    case 0x50: // CreateEventFlag
    {
        int id = -1;
        for (int i = 1; i < 64; ++i)
        {
            if (!g_eventFlags[i].used)
            {
                g_eventFlags[i].used = true;
                g_eventFlags[i].bits = sta_bridge::guestReadU32(rdram, a0 + 0x08u);
                id = i;
                break;
            }
        }
        setReturnS32(ctx, id);
        break;
    }
    case 0x51: // DeleteEventFlag
        if (a0 > 0 && a0 < 64)
            g_eventFlags[a0].used = false;
        setReturnS32(ctx, 0);
        break;
    case 0x52:
    case -0x53:
        if (a0 > 0 && a0 < 64)
            g_eventFlags[a0].bits |= a1;
        setReturnS32(ctx, 0);
        break;
    case 0x54:
    case -0x55:
        if (a0 > 0 && a0 < 64)
            g_eventFlags[a0].bits &= a1;
        setReturnS32(ctx, 0);
        break;
    case 0x56: // WaitEventFlag
    case 0x57: // PollEventFlag
    case -0x58:
        if (a0 > 0 && a0 < 64 && a3 != 0u)
            sta_bridge::guestWriteU32(rdram, a3, g_eventFlags[a0].bits);
        setReturnS32(ctx, 0);
        break;
    case 0x5A: // Copy
    {
        const uint8_t *src = sta_bridge::guestConstPtr(rdram, a1);
        uint8_t *dst = sta_bridge::guestPtr(rdram, a0);
        if (src && dst && a2 > 0u)
            std::memmove(dst, src, a2);
        setReturnS32(ctx, 0);
        break;
    }
    case 0x5C:
    case 0x5D:
    case 0x5E:
    case 0x5F:
        setReturnS32(ctx, 1);
        break;
    case 0x64:  // FlushCache
    case -0x68: // iFlushCache
        ::FlushCache(static_cast<int>(a0));
        setReturnS32(ctx, 0);
        break;
    case 0x66:  // SyncDCache
    case -0x67: // InvalidDCache
    case -0x6A: // iSyncDCache
        ::SyncDCache(sta_bridge::guestPtr(rdram, a0), sta_bridge::guestPtr(rdram, a1));
        setReturnS32(ctx, 0);
        break;
    case 0x70:  // GsGetIMR
    case -0x70: // iGsGetIMR
    {
        const uint64_t imr = *static_cast<volatile uint64_t *>(ee_hw_ptr(0x12001010u));
        setReturnU64(ctx, imr);
        break;
    }
    case 0x71:  // GsPutIMR
    case -0x71: // iGsPutIMR
    {
        auto *reg = static_cast<volatile uint64_t *>(ee_hw_ptr(0x12001010u));
        const uint64_t old = *reg;
        *reg = GPR_U64(ctx, 4);
        setReturnU64(ctx, old);
        break;
    }
    case 0x73: // SetVSyncFlag
        g_vsyncFlagAddr = a0;
        g_vsyncCountAddr = a1;
        if (!g_vsyncHandlerInstalled)
        {
            g_vsyncHandlerInstalled = true;
            ::AddIntcHandler(2, vsyncFlagIntcHandler, 1);
            ::EnableIntc(2);
        }
        setReturnS32(ctx, 0);
        break;
    case 0x74: // SetSyscall
        setReturnS32(ctx, 0);
        break;
    case 0x76:  // sceSifDmaStat
    case -0x76:
        setReturnS32(ctx, ::sceSifDmaStat(a0));
        break;
    case 0x77:  // sceSifSetDma
    case -0x77:
    {
        const int count = std::clamp(static_cast<int>(a1), 0, 64);
        std::vector<sceSifDmaData> xfers(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            const uint32_t base = a0 + static_cast<uint32_t>(i) * 16u;
            const uint32_t src = sta_bridge::guestReadU32(rdram, base + 0x00u);
            const uint32_t dst = sta_bridge::guestReadU32(rdram, base + 0x04u);
            const int32_t size = static_cast<int32_t>(sta_bridge::guestReadU32(rdram, base + 0x08u));
            const int32_t attr = static_cast<int32_t>(sta_bridge::guestReadU32(rdram, base + 0x0Cu));
            xfers[i].data = sta_bridge::guestPtr(rdram, src);
            xfers[i].addr = dst;
            xfers[i].size = size;
            xfers[i].mode = attr;
        }
        setReturnU32(ctx, count > 0 ? ::sceSifSetDma(xfers.data(), count) : 1u);
        break;
    }
    case 0x78:  // sceSifSetDChain
    case -0x78:
        setReturnS32(ctx, 0);
        break;
    case 0x79:  // sceSifSetReg
        setSifReg(a0, a1);
        setReturnS32(ctx, 0);
        break;
    case 0x7A:  // sceSifGetReg
        setReturnU32(ctx, getSifReg(a0));
        break;
    case 0x7E: // MachineType
        setReturnS32(ctx, 0);
        break;
    case 0x7F: // GetMemorySize
        setReturnU32(ctx, PS2_RAM_SIZE);
        break;
    case 0x83: // FindAddress(start, end, target)
    {
        const uint32_t start = (a0 + 3u) & ~3u;
        const uint32_t end = a1 & ~3u;
        const uint32_t targetNorm = sta_bridge::normalizePhys(a2);
        uint32_t found = 0u;
        for (uint32_t addr = start; addr < end; addr += 4u)
        {
            const uint32_t entry = sta_bridge::guestReadU32(rdram, addr);
            if (entry == a2 || sta_bridge::normalizePhys(entry) == targetNorm)
            {
                found = addr;
                break;
            }
        }
        setReturnS32(ctx, static_cast<int32_t>(found));
        break;
    }
    default:
    {
        std::lock_guard<std::mutex> lock(g_unknown_syscall_mutex);
        if (g_unknown_syscalls.insert(num).second)
        {
            std::fprintf(stderr, "[sta-syscall] unhandled syscall %d (0x%X) at PC=0x%08X $ra=0x%08X ($a0=0x%X)\n",
                         num, static_cast<uint32_t>(num), ctx->pc, getRegU32(ctx, 31), a0);
        }
        setReturnS32(ctx, 0);
        break;
    }
    }
    (void)t0;
}

namespace ps2_syscalls
{
    void InitAlarm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void InitTLB(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void InitThread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        ::ChangeThreadPriority(::GetThreadId(), 1);
        setReturnS32(ctx, 0);
    }

    void iRotateThreadReadyQueue(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::RotateThreadReadyQueue(getRegS32(ctx, 4)));
    }

    void sceSifLoadModuleBuffer(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        static std::atomic<int> s_bufModId{200};
        const int argLen = getRegS32(ctx, 5);
        port_event("IOP buffer module (%d arg bytes)", argLen);
        setReturnS32(ctx, s_bufModId.fetch_add(1, std::memory_order_relaxed));
    }

    void SetAlarm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void iWakeupThread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::iWakeupThread(static_cast<int>(getRegU32(ctx, 4))));
    }

    void sceRpcGetPacket(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifCallRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t cdAddr = getRegU32(ctx, 4);
        const uint32_t rpcNum = getRegU32(ctx, 5);
        const uint32_t mode = getRegU32(ctx, 6);
        const uint32_t sendAddr = getRegU32(ctx, 7);
        const int sendSize = getRegS32(ctx, 8);  // $t0
        const uint32_t recvAddr = getRegU32(ctx, 9);  // $t1
        const int recvSize = getRegS32(ctx, 10); // $t2
        const uint32_t endFunc = getRegU32(ctx, 11);  // $t3
        const uint32_t sp = getRegU32(ctx, 29);
        const uint32_t endParam = sta_bridge::guestReadU32(rdram, sp);

        const int rc = sta_bridge::callRpcClient(
            rdram, runtime, cdAddr, rpcNum, mode, sendAddr, sendSize, recvAddr, recvSize, endFunc, endParam);
        setReturnS32(ctx, rc);
    }

    void sceSifLoadElf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, -1);
    }

    void sceSifLoadElfPart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, -1);
    }

    void sceSifLoadModule(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *path = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const int argLen = getRegS32(ctx, 5);
        const char *args = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        if (!path)
        {
            setReturnS32(ctx, -1);
            return;
        }
        if ((path[0] == 'r' || path[0] == 'R') &&
            (path[1] == 'o' || path[1] == 'O') &&
            (path[2] == 'm' || path[2] == 'M') &&
            path[3] == '0' && path[4] == ':')
        {
            static std::atomic<int> romModId{100};
            port_event("IOP rom module %s", path);
            setReturnS32(ctx, romModId.fetch_add(1, std::memory_order_relaxed));
            return;
        }
        setReturnS32(ctx, ::sceSifLoadModule(path, argLen, args));
    }

    void sceSifSendCmd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, 1u);
    }

    void onVBlankStart(uint8_t *rdram) noexcept
    {
        (void)rdram;
    }
} // namespace ps2_syscalls

namespace sta_bridge
{
    void syncSyscallsState(PortStateIo *io)
    {
        PORT_STATE(io, g_guestThreads);
        PORT_STATE(io, g_intcSlots);
        PORT_STATE(io, g_dmacSlots);
        PORT_STATE(io, g_eventFlags);
        PORT_STATE(io, g_vsyncFlagAddr);
        PORT_STATE(io, g_vsyncCountAddr);
        PORT_STATE(io, g_vsyncHandlerInstalled);
        PORT_STATE(io, g_sifRegs);
        PORT_STATE(io, g_sifSregs);
        PORT_STATE(io, g_sifRegsInited);
        {
            std::lock_guard<std::mutex> lock(g_rpc_client_mutex);
            PORT_STATE(io, g_rpcClients);
        }
    }
} // namespace sta_bridge
