#include "ps2_stubs.h"
#include "sta_port_hooks.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_recomp_pc_hooks.h"
#include "ps2_syscalls.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

extern "C" {
#include "eekernel.h"
#include "eeregs.h"
#include "libcdvd.h"
#include "libdma.h"
#include "libgraph.h"
#include "libmc.h"
#include "libmpeg.h"
#include "libpad.h"
#include "libsdr.h"
#include "libvu0.h"
#include "port/audio.h"
#include "port/host.h"
#include "port/platform.h"
#include "port/savestate.h"
#include "port/vu_float.h"
#include "sifdev.h"
#include "sifrpc.h"

int ps2___ieee754_rem_pio2f(float x, float *y);
float ps2___kernel_cosf(float x, float y);
float ps2___kernel_sinf(float x, float y);
}

static_assert(sizeof(sceGsDispEnv) == 0x28, "sceGsDispEnv size mismatch");
static_assert(sizeof(sceGsDrawEnv) == 0x80, "sceGsDrawEnv size mismatch");
static_assert(sizeof(sceGsClear) == 0x60, "sceGsClear size mismatch");
static_assert(sizeof(sceGsDBuff) == 0x230, "sceGsDBuff size mismatch");
static_assert(sizeof(sceGsLoadImage) == 0x60, "sceGsLoadImage size mismatch");
static_assert(sizeof(sceGsStoreImage) == 0x70, "sceGsStoreImage size mismatch");
static_assert(sizeof(sceCdlFILE) == 32, "sceCdlFILE size mismatch");
static_assert(sizeof(sceCdCLOCK) == 8, "sceCdCLOCK size mismatch");
static_assert(sizeof(sceMcTblGetDir) == 64, "sceMcTblGetDir size mismatch");

namespace
{
    inline uint32_t getArgU32(const R5900Context *ctx, const uint8_t *rdram, int idx) noexcept
    {
        if (idx < 8)
            return getRegU32(ctx, 4 + idx);
        const uint32_t sp = getRegU32(ctx, 29);
        return sta_bridge::guestReadU32(rdram, sp + static_cast<uint32_t>((idx - 8) * 4));
    }

    inline int32_t getArgS32(const R5900Context *ctx, const uint8_t *rdram, int idx) noexcept
    {
        return static_cast<int32_t>(getArgU32(ctx, rdram, idx));
    }

    inline uint64_t getArgU64(const R5900Context *ctx, const uint8_t *rdram, int idx) noexcept
    {
        if (idx < 8)
            return GPR_U64(ctx, 4 + idx);
        const uint32_t sp = getRegU32(ctx, 29);
        const uint32_t lo = sta_bridge::guestReadU32(rdram, sp + static_cast<uint32_t>((idx - 8) * 4));
        const uint32_t hi = sta_bridge::guestReadU32(rdram, sp + static_cast<uint32_t>((idx - 7) * 4));
        return static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
    }

    inline float getFloatArg(const R5900Context *ctx, const uint8_t *rdram, int fIdx, int stackWordIdx) noexcept
    {
        if (fIdx < 8)
            return ctx->f[12 + fIdx];
        const uint32_t sp = getRegU32(ctx, 29);
        const uint32_t bits = sta_bridge::guestReadU32(rdram, sp + static_cast<uint32_t>(stackWordIdx * 4));
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    }

    inline uint32_t hostToGuestAddr(const uint8_t *rdram, const void *ptr) noexcept
    {
        if (!ptr || !rdram)
            return 0u;
        const auto *p = static_cast<const uint8_t *>(ptr);
        if (p >= rdram && p < rdram + PS2_RAM_SIZE)
            return static_cast<uint32_t>(p - rdram);
        return 0u;
    }

    // ---- Varargs / printf formatting over MIPS EABI64 guest args ----
    struct FormatArgCursor
    {
        uint8_t *rdram = nullptr;
        const R5900Context *ctx = nullptr;
        bool useVaList = false;
        int regIdx = 0;
        uint32_t stackAddr = 0;

        uint32_t nextU32() noexcept
        {
            if (useVaList)
            {
                const uint32_t v = sta_bridge::guestReadU32(rdram, stackAddr);
                stackAddr += 4u;
                return v;
            }
            const uint32_t v = getArgU32(ctx, rdram, regIdx);
            ++regIdx;
            return v;
        }

        uint64_t nextU64() noexcept
        {
            if (useVaList)
            {
                stackAddr = (stackAddr + 7u) & ~7u;
                const uint32_t lo = sta_bridge::guestReadU32(rdram, stackAddr);
                const uint32_t hi = sta_bridge::guestReadU32(rdram, stackAddr + 4u);
                stackAddr += 8u;
                return static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
            }
            if (regIdx < 8)
            {
                const uint64_t v = GPR_U64(ctx, 4 + regIdx);
                ++regIdx;
                return v;
            }
            const uint64_t v = getArgU64(ctx, rdram, regIdx);
            regIdx += 2;
            return v;
        }

        double nextDouble() noexcept
        {
            if (useVaList)
            {
                stackAddr = (stackAddr + 7u) & ~7u;
                const uint32_t lo = sta_bridge::guestReadU32(rdram, stackAddr);
                const uint32_t hi = sta_bridge::guestReadU32(rdram, stackAddr + 4u);
                stackAddr += 8u;
                const uint64_t bits = static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
                double d = 0.0;
                std::memcpy(&d, &bits, sizeof(d));
                return d;
            }
            // EE-GCC promotes variadic float to double or passes float bits in GP/FP regs.
            const uint64_t raw = nextU64();
            double d = 0.0;
            std::memcpy(&d, &raw, sizeof(d));
            return d;
        }
    };

    std::string formatGuestPrintf(const char *fmt, FormatArgCursor &cur)
    {
        if (!fmt)
            return {};

        std::string out;
        out.reserve(128);
        for (const char *p = fmt; *p != '\0';)
        {
            if (*p != '%')
            {
                out.push_back(*p++);
                continue;
            }
            const char *specStart = p++;
            if (*p == '%')
            {
                out.push_back('%');
                ++p;
                continue;
            }

            // Collect single format specifier flags/width/precision/length.
            while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0')
                ++p;
            if (*p == '*')
            {
                const int w = static_cast<int>(cur.nextU32());
                ++p;
                (void)w;
            }
            else
            {
                while (*p >= '0' && *p <= '9')
                    ++p;
            }
            if (*p == '.')
            {
                ++p;
                if (*p == '*')
                {
                    const int pr = static_cast<int>(cur.nextU32());
                    ++p;
                    (void)pr;
                }
                else
                {
                    while (*p >= '0' && *p <= '9')
                        ++p;
                }
            }

            int lengthMod = 0; // 0: int, 1: l, 2: ll
            if (*p == 'h')
            {
                ++p;
                if (*p == 'h')
                    ++p;
            }
            else if (*p == 'l')
            {
                ++p;
                lengthMod = 1;
                if (*p == 'l')
                {
                    ++p;
                    lengthMod = 2;
                }
            }
            else if (*p == 'z' || *p == 't')
            {
                ++p;
            }

            if (*p == '\0')
                break;

            const char conv = *p++;
            std::string subFmt(specStart, static_cast<size_t>(p - specStart));
            char tmp[256];

            switch (conv)
            {
            case 's':
            {
                const uint32_t strAddr = cur.nextU32();
                const char *s = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(cur.rdram, strAddr));
                out.append(s ? s : "(null)");
                break;
            }
            case 'c':
            {
                const int ch = static_cast<int>(cur.nextU32() & 0xFFu);
                std::snprintf(tmp, sizeof(tmp), subFmt.c_str(), ch);
                out.append(tmp);
                break;
            }
            case 'd':
            case 'i':
            {
                if (lengthMod == 2)
                {
                    const long long v = static_cast<long long>(cur.nextU64());
                    std::snprintf(tmp, sizeof(tmp), subFmt.c_str(), v);
                }
                else
                {
                    const int v = static_cast<int>(cur.nextU32());
                    std::snprintf(tmp, sizeof(tmp), subFmt.c_str(), v);
                }
                out.append(tmp);
                break;
            }
            case 'u':
            case 'o':
            case 'x':
            case 'X':
            case 'p':
            {
                if (conv == 'p')
                {
                    const uint32_t ptrVal = cur.nextU32();
                    std::snprintf(tmp, sizeof(tmp), "0x%x", ptrVal);
                }
                else if (lengthMod == 2)
                {
                    const unsigned long long v = static_cast<unsigned long long>(cur.nextU64());
                    std::snprintf(tmp, sizeof(tmp), subFmt.c_str(), v);
                }
                else
                {
                    const unsigned int v = cur.nextU32();
                    std::snprintf(tmp, sizeof(tmp), subFmt.c_str(), v);
                }
                out.append(tmp);
                break;
            }
            case 'f':
            case 'F':
            case 'e':
            case 'E':
            case 'g':
            case 'G':
            {
                const double d = cur.nextDouble();
                std::snprintf(tmp, sizeof(tmp), subFmt.c_str(), d);
                out.append(tmp);
                break;
            }
            case 'n':
            {
                const uint32_t outAddr = cur.nextU32();
                sta_bridge::guestWriteU32(cur.rdram, outAddr, static_cast<uint32_t>(out.size()));
                break;
            }
            default:
                out.append(subFmt);
                break;
            }
        }
        return out;
    }

    // ---- Rand LCG state (Newlib PS2 standard) ----
    std::atomic<uint32_t> g_randSeed{1u};

    // ---- DMA helpers ----
    constexpr uint32_t kDmaChannelBases[10] = {
        0x10008000u, 0x10009000u, 0x1000A000u, 0x1000B000u, 0x1000B400u,
        0x1000C000u, 0x1000C400u, 0x1000C800u, 0x1000D000u, 0x1000D400u,
    };

    DmaChan *guestDmaChan(uint32_t guestChanAddr, int *outChannelId = nullptr) noexcept
    {
        const uint32_t phys = sta_bridge::normalizePhys(guestChanAddr);
        for (int i = 0; i < 10; ++i)
        {
            if (phys == kDmaChannelBases[i])
            {
                if (outChannelId)
                    *outChannelId = i;
                return EE_HW(DmaChan *, phys);
            }
        }
        if (outChannelId)
            *outChannelId = -1;
        return nullptr;
    }

    // ---- CDVD callback / stream compat state ----
    std::atomic<uint32_t> g_cdCallbackFunc{0u};
    std::atomic<uint32_t> g_cdCallbackGp{0u};
    std::atomic<uint32_t> g_cdEeCbFunc{0u};
    std::atomic<uint32_t> g_cdLastReason{1u};

    void maybeFireCdCallback(uint8_t *rdram, PS2Runtime *runtime, int reason)
    {
        const uint32_t cb = g_cdCallbackFunc.load(std::memory_order_acquire);
        if (cb != 0u && runtime)
        {
            const uint32_t gp = g_cdCallbackGp.load(std::memory_order_acquire);
            runtime->callGuestFunction(rdram, cb, gp ? gp : runtime->defaultGp(), static_cast<uint32_t>(reason));
        }
        const uint32_t eeCb = g_cdEeCbFunc.load(std::memory_order_acquire);
        if (eeCb != 0u && runtime)
        {
            runtime->callGuestFunction(rdram, eeCb, runtime->defaultGp(), static_cast<uint32_t>(reason));
        }
    }

    uint8_t toBcd(uint32_t v) noexcept
    {
        return static_cast<uint8_t>(((v / 10u) << 4) | (v % 10u));
    }

    uint32_t fromBcd(uint8_t b) noexcept
    {
        return static_cast<uint32_t>((b >> 4) * 10u + (b & 0x0Fu));
    }

    // ---- Memory card async tracking ----
    std::mutex g_mcCompatMutex;
    int g_mcCompatPendingCmd = 0;
    int g_mcCompatPendingRes = 0;
    bool g_mcCompatHasPending = false;

    // ---- libmpeg 32-bit <-> 64-bit host bridge ----
    constexpr int kMaxMpegSlots = 8;
    constexpr int kMpegCbCount = 7;
    constexpr int kMaxMpegStreams = 64;

    struct MpegStreamGuestCb
    {
        bool used = false;
        int type = 0;
        int ch = 0;
        uint32_t func = 0;
        uint32_t data = 0;
        uint32_t gp = 0;
    };

    struct MpegBridgeSlot
    {
        bool used = false;
        uint32_t guestMpAddr = 0;
        uint32_t cbScratchGuest = 0;
        sceMpeg hostMp{};
        uint32_t cbFuncs[kMpegCbCount] = {};
        uint32_t cbData[kMpegCbCount] = {};
        uint32_t cbGp[kMpegCbCount] = {};
        MpegStreamGuestCb streams[kMaxMpegStreams]{};
    };

    std::mutex g_mpegMutex;
    MpegBridgeSlot g_mpegSlots[kMaxMpegSlots];

    void syncMpegToGuest(uint8_t *rdram, const MpegBridgeSlot &slot)
    {
        const uint32_t a = slot.guestMpAddr;
        if (a == 0u)
            return;
        uint8_t *g = sta_bridge::guestPtr(rdram, a);
        if (!g)
            return;
        auto writeS32 = [&](uint32_t off, int32_t v) {
            std::memcpy(g + off, &v, 4);
        };
        auto writeS64 = [&](uint32_t off, int64_t v) {
            std::memcpy(g + off, &v, 8);
        };
        writeS32(0x00u, slot.hostMp.width);
        writeS32(0x04u, slot.hostMp.height);
        writeS32(0x08u, slot.hostMp.frameCount);
        writeS64(0x10u, slot.hostMp.pts);
        writeS64(0x18u, slot.hostMp.dts);
        writeS64(0x20u, slot.hostMp.flags);
        writeS64(0x28u, slot.hostMp.pts2nd);
        writeS64(0x30u, slot.hostMp.dts2nd);
        writeS64(0x38u, slot.hostMp.flags2nd);
        if (slot.cbScratchGuest != 0u)
        {
            const uint32_t sysGuest = slot.cbScratchGuest + 0x80u;
            sta_bridge::guestWriteU32(rdram, a + 0x40u, sysGuest);
            auto *hostMp = const_cast<sceMpeg *>(&slot.hostMp);
            const int32_t isEnd = ::sceMpegIsEnd(hostMp);
            const int32_t refNonEmpty = ::sceMpegIsRefBuffEmpty(hostMp) ? 0 : 1;
            sta_bridge::guestWriteU32(rdram, sysGuest + 0x00u, static_cast<uint32_t>(isEnd));
            sta_bridge::guestWriteU32(rdram, sysGuest + 0x04u, static_cast<uint32_t>(refNonEmpty));
        }
    }

    MpegBridgeSlot *findMpegSlot(uint32_t guestAddr) noexcept
    {
        for (auto &s : g_mpegSlots)
        {
            if (s.used && s.guestMpAddr == guestAddr)
                return &s;
        }
        return nullptr;
    }

    MpegBridgeSlot *slotFromHostMp(sceMpeg *mp) noexcept
    {
        for (auto &s : g_mpegSlots)
        {
            if (s.used && &s.hostMp == mp)
                return &s;
        }
        return nullptr;
    }

    uint32_t ensureMpegScratch(MpegBridgeSlot &slot, PS2Runtime *runtime)
    {
        if (slot.cbScratchGuest == 0u && runtime)
            slot.cbScratchGuest = runtime->guestMalloc(0x100u, 16u);
        return slot.cbScratchGuest;
    }

    int hostMpegSimpleCb(sceMpeg *mp, void *cbdata, void *anyData)
    {
        const auto typeIdx = reinterpret_cast<uintptr_t>(anyData);
        if (typeIdx >= kMpegCbCount)
            return 1;
        MpegBridgeSlot *slot = slotFromHostMp(mp);
        PS2Runtime *rt = PS2Runtime::instance();
        if (!slot || !rt)
            return 1;

        const uint32_t fn = slot->cbFuncs[typeIdx];
        if (fn == 0u)
            return 1;

        syncMpegToGuest(ee_ram, *slot);
        const uint32_t cbGuest = ensureMpegScratch(*slot, rt);
        if (cbGuest == 0u)
            return 1;

        auto *hdr = static_cast<const sceMpegCbData *>(cbdata);
        const int type = hdr ? hdr->type : static_cast<int>(typeIdx);
        uint8_t *cbPtr = sta_bridge::guestPtr(ee_ram, cbGuest);
        if (cbPtr)
            std::memset(cbPtr, 0, 0x40u);
        sta_bridge::guestWriteU32(ee_ram, cbGuest, static_cast<uint32_t>(type));

        if (type == 5) // CB_TIMESTAMP
        {
            const auto *ts = static_cast<const sceMpegCbDataTimeStamp *>(cbdata);
            if (cbPtr && ts)
            {
                std::memcpy(cbPtr + 0x08u, &ts->pts, 8);
                std::memcpy(cbPtr + 0x10u, &ts->dts, 8);
            }
        }

        const uint32_t gp = slot->cbGp[typeIdx] ? slot->cbGp[typeIdx] : rt->defaultGp();
        const uint32_t ret = rt->callGuestFunction(ee_ram, fn, gp, slot->guestMpAddr, cbGuest, slot->cbData[typeIdx]);

        if (type == 5 && cbPtr)
        {
            auto *ts = static_cast<sceMpegCbDataTimeStamp *>(cbdata);
            if (ts)
            {
                std::memcpy(&ts->pts, cbPtr + 0x08u, 8);
                std::memcpy(&ts->dts, cbPtr + 0x10u, 8);
            }
        }
        return static_cast<int>(ret);
    }

    int hostMpegStrCb(sceMpeg *mp, void *cbdata, void *anyData)
    {
        const uintptr_t strIdx = reinterpret_cast<uintptr_t>(anyData);
        if (strIdx >= kMaxMpegStreams)
            return 1;
        MpegBridgeSlot *slot = slotFromHostMp(mp);
        PS2Runtime *rt = PS2Runtime::instance();
        if (!slot || !rt)
            return 1;

        const MpegStreamGuestCb &st = slot->streams[strIdx];
        if (!st.used || st.func == 0u)
            return 1;

        syncMpegToGuest(ee_ram, *slot);
        const uint32_t cbGuest = ensureMpegScratch(*slot, rt);
        if (cbGuest == 0u)
            return 1;

        const auto *str = static_cast<const sceMpegCbDataStr *>(cbdata);
        uint8_t *cbPtr = sta_bridge::guestPtr(ee_ram, cbGuest);
        if (cbPtr && str)
        {
            std::memset(cbPtr, 0, 0x30u);
            const int32_t t = str->type;
            const uint32_t hdrGuest = hostToGuestAddr(ee_ram, str->header);
            const uint32_t datGuest = hostToGuestAddr(ee_ram, str->data);
            const uint32_t len = str->len;
            std::memcpy(cbPtr + 0x00u, &t, 4);
            std::memcpy(cbPtr + 0x04u, &hdrGuest, 4);
            std::memcpy(cbPtr + 0x08u, &datGuest, 4);
            std::memcpy(cbPtr + 0x0Cu, &len, 4);
            std::memcpy(cbPtr + 0x10u, &str->pts, 8);
            std::memcpy(cbPtr + 0x18u, &str->dts, 8);
        }

        const uint32_t gp = st.gp ? st.gp : rt->defaultGp();
        const uint32_t ret = rt->callGuestFunction(ee_ram, st.func, gp, slot->guestMpAddr, cbGuest, st.data);
        return static_cast<int>(ret);
    }
} // namespace

namespace sta_bridge
{
    void deleteMpegByGuestAddr(uint8_t *rdram, uint32_t mpAddr)
    {
        {
            std::lock_guard<std::mutex> lock(g_mpegMutex);
            MpegBridgeSlot *slot = findMpegSlot(mpAddr);
            if (slot)
            {
                if (slot->hostMp.sys != nullptr)
                    ::sceMpegDelete(&slot->hostMp);
                const uint32_t savedScratch = slot->cbScratchGuest;
                *slot = MpegBridgeSlot{};
                slot->cbScratchGuest = savedScratch;
            }
        }
        if (rdram && mpAddr != 0u)
            sta_bridge::guestWriteU32(rdram, mpAddr + 0x40u, 0u);
    }
} // namespace sta_bridge

namespace ps2_stubs
{
    // ---- C / Newlib / Compiler runtime ----
    void __divdi3(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const int64_t a = GPR_S64(ctx, 4);
        const int64_t b = GPR_S64(ctx, 5);
        const int64_t q = (b == 0) ? 0 : (a / b);
        setReturnU64(ctx, static_cast<uint64_t>(q));
    }

    void malloc_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        const uint32_t size = getRegU32(ctx, 5); // ($a0=reent, $a1=size)
        setReturnU32(ctx, runtime ? runtime->guestMalloc(size, 16u) : 0u);
    }

    void calloc_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        const uint32_t n = getRegU32(ctx, 5);
        const uint32_t sz = getRegU32(ctx, 6);
        setReturnU32(ctx, runtime ? runtime->guestCalloc(n, sz, 16u) : 0u);
    }

    void free_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        const uint32_t ptr = getRegU32(ctx, 5);
        if (runtime)
            runtime->guestFree(ptr);
        setReturnS32(ctx, 0);
    }

    void malloc_extend_top(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void malloc_trim_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void mbtowc_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t pwc = getRegU32(ctx, 5);
        const uint32_t s = getRegU32(ctx, 6);
        const uint32_t n = getRegU32(ctx, 7);
        const char *str = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, s));
        if (!str)
        {
            setReturnS32(ctx, 0);
            return;
        }
        if (n == 0u)
        {
            setReturnS32(ctx, -1);
            return;
        }
        const unsigned char c = static_cast<unsigned char>(*str);
        if (pwc != 0u)
            sta_bridge::guestWriteU32(rdram, pwc, c);
        setReturnS32(ctx, c == 0 ? 0 : 1);
    }

    void memchr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t ptr = getRegU32(ctx, 4);
        const uint8_t target = static_cast<uint8_t>(getRegU32(ctx, 5) & 0xFFu);
        const uint32_t n = getRegU32(ctx, 6);
        const uint8_t *src = sta_bridge::guestConstPtr(rdram, ptr);
        if (!src || n == 0u)
        {
            setReturnU32(ctx, 0u);
            return;
        }
        for (uint32_t i = 0; i < n; ++i)
        {
            if (src[i] == target)
            {
                setReturnU32(ctx, ptr + i);
                return;
            }
        }
        setReturnU32(ctx, 0u);
    }

    void memclr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        const uint32_t n = getRegU32(ctx, 5);
        if (uint8_t *dst = sta_bridge::guestPtr(rdram, dstAddr))
            std::memset(dst, 0, n);
        setReturnU32(ctx, dstAddr);
    }

    void memcpy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        const uint32_t srcAddr = getRegU32(ctx, 5);
        const uint32_t n = getRegU32(ctx, 6);
        uint8_t *dst = sta_bridge::guestPtr(rdram, dstAddr);
        const uint8_t *src = sta_bridge::guestConstPtr(rdram, srcAddr);
        if (dst && src && n > 0u)
            std::memmove(dst, src, n);
        setReturnU32(ctx, dstAddr);
    }

    void memmove(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        memcpy(rdram, ctx, runtime);
    }

    void memset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        const int val = getRegS32(ctx, 5) & 0xFF;
        const uint32_t n = getRegU32(ctx, 6);
        if (uint8_t *dst = sta_bridge::guestPtr(rdram, dstAddr))
            std::memset(dst, val, n);
        setReturnU32(ctx, dstAddr);
    }

    void strcmp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *a = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const char *b = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        if (!a || !b)
        {
            setReturnS32(ctx, (a == b) ? 0 : (a ? 1 : -1));
            return;
        }
        setReturnS32(ctx, std::strcmp(a, b));
    }

    void strcpy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, dstAddr));
        const char *src = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        if (dst && src)
            std::strcpy(dst, src);
        setReturnU32(ctx, dstAddr);
    }

    void strcat(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, dstAddr));
        const char *src = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        if (dst && src)
            std::strcat(dst, src);
        setReturnU32(ctx, dstAddr);
    }

    void strncpy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, dstAddr));
        const char *src = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const uint32_t n = getRegU32(ctx, 6);
        if (dst && src && n > 0u)
            std::strncpy(dst, src, n);
        setReturnU32(ctx, dstAddr);
    }

    void strlen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *s = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        setReturnU32(ctx, s ? static_cast<uint32_t>(std::strlen(s)) : 0u);
    }

    void rand(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        uint32_t s = g_randSeed.load(std::memory_order_relaxed);
        s = s * 1103515245u + 12345u;
        g_randSeed.store(s, std::memory_order_relaxed);
        setReturnS32(ctx, static_cast<int32_t>((s >> 16) & 0x7FFFu));
    }

    void printf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *fmt = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        FormatArgCursor cur{rdram, ctx, false, 1, 0u};
        const std::string s = formatGuestPrintf(fmt, cur);
        if (!s.empty())
            std::fwrite(s.data(), 1, s.size(), stderr);
        setReturnS32(ctx, static_cast<int32_t>(s.size()));
    }

    void printf_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *fmt = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        FormatArgCursor cur{rdram, ctx, false, 2, 0u};
        const std::string s = formatGuestPrintf(fmt, cur);
        if (!s.empty())
            std::fwrite(s.data(), 1, s.size(), stderr);
        setReturnS32(ctx, static_cast<int32_t>(s.size()));
    }

    void scePrintf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        printf(rdram, ctx, runtime);
    }

    void sprintf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const char *fmt = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        FormatArgCursor cur{rdram, ctx, false, 2, 0u};
        const std::string s = formatGuestPrintf(fmt, cur);
        if (dst)
            std::memcpy(dst, s.c_str(), s.size() + 1u);
        setReturnS32(ctx, static_cast<int32_t>(s.size()));
    }

    void vsprintf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const char *fmt = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const uint32_t ap = getRegU32(ctx, 6);
        FormatArgCursor cur{rdram, ctx, true, 0, ap};
        const std::string s = formatGuestPrintf(fmt, cur);
        if (dst)
            std::memcpy(dst, s.c_str(), s.size() + 1u);
        setReturnS32(ctx, static_cast<int32_t>(s.size()));
    }

    void fflush(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        std::fflush(stdout);
        std::fflush(stderr);
        setReturnS32(ctx, 0);
    }

    void read(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        sceRead(rdram, ctx, runtime);
    }

    void write(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        sceWrite(rdram, ctx, runtime);
    }

    // ---- PS2 Newlib libm ----
    void __ieee754_rem_pio2f(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const float x = ctx->f[12];
        float y[2] = {0.0f, 0.0f};
        const int n = ps2___ieee754_rem_pio2f(x, y);
        const uint32_t yAddr = getRegU32(ctx, 4);
        if (uint8_t *yp = sta_bridge::guestPtr(rdram, yAddr))
            std::memcpy(yp, y, sizeof(y));
        setReturnS32(ctx, n);
    }

    void __kernel_cosf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnF32(ctx, ps2___kernel_cosf(ctx->f[12], ctx->f[13]));
    }

    void __kernel_sinf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnF32(ctx, ps2___kernel_sinf(ctx->f[12], ctx->f[13]));
    }

    // ---- libdma ----
    void sceDmaReset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceDmaReset(getRegS32(ctx, 4)));
    }

    void sceDmaGetChan(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const unsigned int id = getRegU32(ctx, 4);
        if (id >= 10u)
        {
            setReturnU32(ctx, 0u);
            return;
        }
        port_dmac_wait(static_cast<int>(id));
        setReturnU32(ctx, kDmaChannelBases[id]);
    }

    void sceDmaSend(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        DmaChan *ch = guestDmaChan(getRegU32(ctx, 4));
        void *addr = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (ch && addr)
            ::sceDmaSend(ch, addr);
        setReturnS32(ctx, 0);
    }

    void sceDmaSendI(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        sceDmaSend(rdram, ctx, runtime);
    }

    void sceDmaSendN(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        DmaChan *ch = guestDmaChan(getRegU32(ctx, 4));
        void *addr = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const int qwc = getRegS32(ctx, 6);
        if (ch && addr)
            ::sceDmaSendN(ch, addr, qwc);
        setReturnS32(ctx, 0);
    }

    void sceDmaSync(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        DmaChan *ch = guestDmaChan(getRegU32(ctx, 4));
        const int mode = getRegS32(ctx, 5);
        const int timeout = getRegS32(ctx, 6);
        setReturnS32(ctx, ch ? ::sceDmaSync(ch, mode, timeout) : 0);
    }

    void sceDmaRecv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        DmaChan *ch = guestDmaChan(getRegU32(ctx, 4));
        if (ch)
            ch->chcr &= ~0x100;
        setReturnS32(ctx, 0);
    }

    void sceDmaRecvI(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        sceDmaRecv(rdram, ctx, runtime);
    }

    void sceDmaRecvN(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        int id = -1;
        DmaChan *ch = guestDmaChan(getRegU32(ctx, 4), &id);
        uint8_t *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const int qwc = getRegS32(ctx, 6);
        if (ch && id == 8 && dst && qwc > 0) // fromSPR
        {
            const uint32_t saddr = (*EE_HW(volatile uint32_t *, kDmaChannelBases[8] + 0x80u)) & 0x3FF0u;
            const size_t bytes = std::min<size_t>(static_cast<size_t>(qwc) * 16u, 0x4000u - saddr);
            std::memcpy(dst, ee_scratchpad + saddr, bytes);
        }
        if (ch)
            ch->chcr &= ~0x100;
        setReturnS32(ctx, 0);
    }

    void sceDmaGetEnv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t dstAddr = getRegU32(ctx, 4);
        if (uint8_t *p = sta_bridge::guestPtr(rdram, dstAddr))
        {
            const uint32_t dCtrl = static_cast<uint32_t>(*D_CTRL);
            const uint32_t dStat = static_cast<uint32_t>(*D_STAT);
            const uint32_t dPcr = static_cast<uint32_t>(*D_PCR);
            const uint32_t dSqwc = static_cast<uint32_t>(*D_SQWC);
            const uint32_t dRbsr = static_cast<uint32_t>(*D_RBSR);
            const uint32_t dRbor = static_cast<uint32_t>(*D_RBOR);
            std::memset(p, 0, 16u);
            p[0] = static_cast<uint8_t>(dCtrl & 1u);
            p[1] = static_cast<uint8_t>((dCtrl >> 1) & 1u);
            p[2] = static_cast<uint8_t>((dCtrl >> 2) & 3u);
            p[3] = static_cast<uint8_t>((dCtrl >> 4) & 3u);
            p[4] = static_cast<uint8_t>((dCtrl >> 6) & 3u);
            p[5] = static_cast<uint8_t>((dCtrl >> 8) & 7u);
            p[6] = static_cast<uint8_t>((dSqwc >> 16) & 0xFFu);
            p[7] = static_cast<uint8_t>(dSqwc & 0xFFu);
            std::memcpy(p + 8u, &dRbor, 4);
            std::memcpy(p + 12u, &dRbsr, 4);
            (void)dStat;
            (void)dPcr;
        }
        setReturnU32(ctx, dstAddr);
    }

    void sceDmaPutEnv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const uint8_t *p = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4));
        if (p)
        {
            *D_CTRL = (p[0] & 1) | ((p[1] & 1) << 1) | ((p[2] & 3) << 2) | ((p[3] & 3) << 4) |
                      ((p[4] & 3) << 6) | ((p[5] & 7) << 8);
        }
        setReturnS32(ctx, 0);
    }

    void sceDmaPutStallAddr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        *D_STADR = static_cast<int>(sta_bridge::normalizePhys(getRegU32(ctx, 4)));
        setReturnS32(ctx, 0);
    }

    void sceDmaWatch(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    // ---- libgraph ----
    void sceGsResetGraph(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        ::sceGsResetGraph(static_cast<short>(getRegS32(ctx, 4)),
                          static_cast<short>(getRegS32(ctx, 5)),
                          static_cast<short>(getRegS32(ctx, 6)),
                          static_cast<short>(getRegS32(ctx, 7)));
        setReturnS32(ctx, 0);
    }

    void sceGsResetPath(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        ::sceGsResetPath();
        setReturnS32(ctx, 0);
    }

    void sceGsSetDefDispEnv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *env = reinterpret_cast<sceGsDispEnv *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        if (env)
        {
            ::sceGsSetDefDispEnv(env,
                                 static_cast<short>(getRegS32(ctx, 5)),
                                 static_cast<short>(getRegS32(ctx, 6)),
                                 static_cast<short>(getRegS32(ctx, 7)),
                                 static_cast<short>(getRegS32(ctx, 8)),
                                 static_cast<short>(getRegS32(ctx, 9)));
        }
        setReturnS32(ctx, 0);
    }

    void sceGsSetDefDrawEnv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *env = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        const int r = env ? ::sceGsSetDefDrawEnv(env,
                                                 static_cast<short>(getRegS32(ctx, 5)),
                                                 static_cast<short>(getRegS32(ctx, 6)),
                                                 static_cast<short>(getRegS32(ctx, 7)),
                                                 static_cast<short>(getRegS32(ctx, 8)),
                                                 static_cast<short>(getRegS32(ctx, 9)))
                          : 0;
        setReturnS32(ctx, r);
    }

    void sceGsSetDefClear(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *cl = reinterpret_cast<sceGsClear *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const int r = cl ? ::sceGsSetDefClear(cl,
                                              static_cast<short>(getArgS32(ctx, rdram, 1)),
                                              static_cast<short>(getArgS32(ctx, rdram, 2)),
                                              static_cast<short>(getArgS32(ctx, rdram, 3)),
                                              static_cast<short>(getArgS32(ctx, rdram, 4)),
                                              static_cast<short>(getArgS32(ctx, rdram, 5)),
                                              static_cast<unsigned char>(getArgU32(ctx, rdram, 6)),
                                              static_cast<unsigned char>(getArgU32(ctx, rdram, 7)),
                                              static_cast<unsigned char>(getArgU32(ctx, rdram, 8)),
                                              static_cast<unsigned char>(getArgU32(ctx, rdram, 9)),
                                              getArgU32(ctx, rdram, 10))
                         : 0;
        setReturnS32(ctx, r);
    }

    void sceGsSetDefDBuff(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        if (buf)
        {
            ::sceGsSetDefDBuff(buf,
                               static_cast<short>(getRegS32(ctx, 5)),
                               static_cast<short>(getRegS32(ctx, 6)),
                               static_cast<short>(getRegS32(ctx, 7)),
                               static_cast<short>(getRegS32(ctx, 8)),
                               static_cast<short>(getRegS32(ctx, 9)),
                               static_cast<short>(getRegS32(ctx, 10)));
        }
        setReturnS32(ctx, 0);
    }

    void sceGsSetDefLoadImage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *img = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        const int r = img ? ::sceGsSetDefLoadImage(img,
                                                   static_cast<short>(getRegS32(ctx, 5)),
                                                   static_cast<short>(getRegS32(ctx, 6)),
                                                   static_cast<short>(getRegS32(ctx, 7)),
                                                   static_cast<short>(getRegS32(ctx, 8)),
                                                   static_cast<short>(getRegS32(ctx, 9)),
                                                   static_cast<short>(getRegS32(ctx, 10)),
                                                   static_cast<short>(getRegS32(ctx, 11)))
                          : 0;
        setReturnS32(ctx, r);
    }

    void sceGsSetDefStoreImage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *img = reinterpret_cast<sceGsStoreImage *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        if (img)
        {
            ::sceGsSetDefStoreImage(img,
                                    static_cast<short>(getRegS32(ctx, 5)),
                                    static_cast<short>(getRegS32(ctx, 6)),
                                    static_cast<short>(getRegS32(ctx, 7)),
                                    static_cast<short>(getRegS32(ctx, 8)),
                                    static_cast<short>(getRegS32(ctx, 9)),
                                    static_cast<short>(getRegS32(ctx, 10)),
                                    static_cast<short>(getRegS32(ctx, 11)));
        }
        setReturnS32(ctx, img ? 6 : 0);
    }

    void sceGsPutDispEnv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *env = reinterpret_cast<sceGsDispEnv *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        if (env)
            ::sceGsPutDispEnv(env);
        setReturnS32(ctx, 0);
    }

    void sceGsPutDrawEnv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *pkt = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        setReturnS32(ctx, pkt ? ::sceGsPutDrawEnv(pkt) : 0);
    }

    void sceGsSwapDBuff(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *db = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        const int id = getRegS32(ctx, 5);
        setReturnS32(ctx, db ? ::sceGsSwapDBuff(db, id) : 0);
    }

    void sceGsExecLoadImage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *lp = reinterpret_cast<sceGsLoadImage *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (lp && src)
            ::sceGsExecLoadImage(lp, src);
        setReturnS32(ctx, 0);
    }

    void sceGsExecStoreImage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *sp = reinterpret_cast<sceGsStoreImage *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        setReturnS32(ctx, (sp && dst) ? ::sceGsExecStoreImage(sp, dst) : 0);
    }

    void sceGsSyncPath(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const int mode = getRegS32(ctx, 4);
        const unsigned short timeout = static_cast<unsigned short>(getRegU32(ctx, 5));
        setReturnS32(ctx, ::sceGsSyncPath(mode, timeout));
    }

    void sceGsSyncV(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        ps2_port_hooks::refreshViewScreenMatricesIfChanged(rdram);
        setReturnS32(ctx, ::sceGsSyncV(getRegS32(ctx, 4)));
    }

    void sceGszbufaddr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceGszbufaddr(static_cast<short>(getRegS32(ctx, 4)),
                                          static_cast<short>(getRegS32(ctx, 5)),
                                          static_cast<short>(getRegS32(ctx, 6))));
    }

    // ---- libcdvd ----
    void sceCdInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdInit(getRegS32(ctx, 4)));
    }

    void sceCdMmode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdMmode(getRegS32(ctx, 4)));
    }

    void sceCdSearchFile(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *fp = reinterpret_cast<sceCdlFILE *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const char *name = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        setReturnS32(ctx, (fp && name) ? ::sceCdSearchFile(fp, name) : 0);
    }

    void sceCdRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const unsigned int lsn = getRegU32(ctx, 4);
        const unsigned int sectors = getRegU32(ctx, 5);
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        auto *mode = reinterpret_cast<sceCdRMode *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 7)));
        const int r = buf ? ::sceCdRead(lsn, sectors, buf, mode) : 0;
        g_cdLastReason.store(1u, std::memory_order_relaxed);
        maybeFireCdCallback(rdram, runtime, 1);
        setReturnS32(ctx, r);
    }

    void sceCdReadIOPm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const unsigned int lsn = getRegU32(ctx, 4);
        const unsigned int sectors = getRegU32(ctx, 5);
        const uint32_t iopAddr = getRegU32(ctx, 6) & (IOP_RAM_SIZE - 1u);
        void *buf = port_iop_ptr(iopAddr);
        const int ok = (buf && iopAddr + sectors * DISC_SECTOR_SIZE <= IOP_RAM_SIZE &&
                        port_disc_read(lsn, sectors, buf))
                           ? 1
                           : 0;
        g_cdLastReason.store(1u, std::memory_order_relaxed);
        maybeFireCdCallback(rdram, runtime, 1);
        setReturnS32(ctx, ok);
    }

    void sceCdReadChain(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t chainAddr = getRegU32(ctx, 4);
        auto *mode = reinterpret_cast<sceCdRMode *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 5)));
        int ok = 1;
        for (uint32_t i = 0; i < 64u; ++i)
        {
            const uint32_t entryAddr = chainAddr + i * 12u;
            const uint32_t lsn = sta_bridge::guestReadU32(rdram, entryAddr + 0u);
            const uint32_t sectors = sta_bridge::guestReadU32(rdram, entryAddr + 4u);
            const uint32_t bufAddr = sta_bridge::guestReadU32(rdram, entryAddr + 8u);
            if (lsn == 0xFFFFFFFFu || sectors == 0u)
                break;
            if (bufAddr & 0x80000000u)
            {
                const uint32_t iopAddr = bufAddr & (IOP_RAM_SIZE - 1u);
                if (!port_disc_read(lsn, sectors, port_iop_ptr(iopAddr)))
                {
                    ok = 0;
                    break;
                }
            }
            else if (void *buf = sta_bridge::guestPtr(rdram, bufAddr))
            {
                if (!::sceCdRead(lsn, sectors, buf, mode))
                {
                    ok = 0;
                    break;
                }
            }
        }
        g_cdLastReason.store(1u, std::memory_order_relaxed);
        maybeFireCdCallback(rdram, runtime, 1);
        setReturnS32(ctx, ok);
    }

    void sceCdSync(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdSync(getRegS32(ctx, 4)));
    }

    void sceCdSyncS(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        setReturnS32(ctx, 0);
    }

    void sceCdGetError(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdGetError());
    }

    void sceCdDiskReady(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdDiskReady(getRegS32(ctx, 4)));
    }

    void sceCdNcmdDiskReady(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdDiskReady(getRegS32(ctx, 4)));
    }

    void sceCdBreak(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdBreak());
    }

    void sceCdGetDiskType(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0x14); // SCECdPS2DVD
    }

    void sceCdStatus(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0x02); // SCECdStatPause
    }

    void sceCdGetReadPos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, 0u);
    }

    void sceCdGetToc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        if (uint8_t *toc = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)))
            std::memset(toc, 0, 1024u);
        setReturnS32(ctx, 1);
    }

    void sceCdReadClock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *clk = reinterpret_cast<sceCdCLOCK *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        setReturnS32(ctx, clk ? ::sceCdReadClock(clk) : 0);
    }

    void sceCdIntToPos(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t lsn = getRegU32(ctx, 4);
        const uint32_t outAddr = getRegU32(ctx, 5);
        const uint32_t frames = lsn + 150u;
        const uint32_t sec = frames % 75u;
        const uint32_t totalSec = frames / 75u;
        const uint32_t minute = totalSec / 60u;
        const uint32_t second = totalSec % 60u;
        if (uint8_t *p = sta_bridge::guestPtr(rdram, outAddr))
        {
            p[0] = toBcd(minute);
            p[1] = toBcd(second);
            p[2] = toBcd(sec);
            p[3] = 0u;
        }
        setReturnU32(ctx, outAddr);
    }

    void sceCdPosToInt(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint8_t *p = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4));
        if (!p)
        {
            setReturnU32(ctx, 0u);
            return;
        }
        const uint32_t m = fromBcd(p[0]);
        const uint32_t s = fromBcd(p[1]);
        const uint32_t f = fromBcd(p[2]);
        const uint32_t total = (m * 60u + s) * 75u + f;
        setReturnU32(ctx, (total >= 150u) ? (total - 150u) : 0u);
    }

    void sceCdSeek(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_cdLastReason.store(4u, std::memory_order_relaxed);
        maybeFireCdCallback(rdram, runtime, 4);
        setReturnS32(ctx, 1);
    }

    void sceCdStandby(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        maybeFireCdCallback(rdram, runtime, 5);
        setReturnS32(ctx, 1);
    }

    void sceCdStop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        maybeFireCdCallback(rdram, runtime, 6);
        setReturnS32(ctx, 1);
    }

    void sceCdPause(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        maybeFireCdCallback(rdram, runtime, 7);
        setReturnS32(ctx, 1);
    }

    void sceCdTrayReq(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        sta_bridge::guestWriteU32(rdram, getRegU32(ctx, 5), 0u);
        setReturnS32(ctx, 1);
    }

    void sceCdRI(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        if (uint8_t *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)))
            std::memset(buf, 0, 8u);
        sta_bridge::guestWriteU32(rdram, getRegU32(ctx, 5), 0u);
        setReturnS32(ctx, 1);
    }

    void sceCdRM(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        if (char *buf = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4))))
            std::strncpy(buf, "ER-PC", 16);
        sta_bridge::guestWriteU32(rdram, getRegU32(ctx, 5), 0u);
        setReturnS32(ctx, 1);
    }

    void sceCdCallback(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const uint32_t newCb = getRegU32(ctx, 4);
        g_cdCallbackGp.store(getRegU32(ctx, 28), std::memory_order_release);
        const uint32_t prev = g_cdCallbackFunc.exchange(newCb, std::memory_order_acq_rel);
        setReturnU32(ctx, prev);
    }

    void sceCdInitEeCB(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        setReturnS32(ctx, 1);
    }

    void sceCdStInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const unsigned int bufmax = getRegU32(ctx, 4);
        const unsigned int bankmax = getRegU32(ctx, 5);
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        setReturnS32(ctx, ::sceCdStInit(bufmax, bankmax, buf));
    }

    void sceCdStStart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const unsigned int lsn = getRegU32(ctx, 4);
        auto *mode = reinterpret_cast<sceCdRMode *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 5)));
        setReturnS32(ctx, ::sceCdStStart(lsn, mode));
    }

    void sceCdStRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const unsigned int sectors = getRegU32(ctx, 4);
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const unsigned int mode = getRegU32(ctx, 6);
        unsigned int err = 0;
        const int r = buf ? ::sceCdStRead(sectors, buf, mode, &err) : 0;
        sta_bridge::guestWriteU32(rdram, getRegU32(ctx, 7), err);
        setReturnS32(ctx, r);
    }

    void sceCdStSeek(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdStSeek(getRegU32(ctx, 4)));
    }

    void sceCdStStop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceCdStStop());
    }

    void sceCdStPause(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void sceCdStResume(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void sceCdStStat(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceCdStream(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const unsigned int lsn = getRegU32(ctx, 4);
        const unsigned int nsectors = getRegU32(ctx, 5);
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        const unsigned int cmd = getRegU32(ctx, 7);
        if (cmd == 0u) // START
        {
            setReturnS32(ctx, ::sceCdStStart(lsn, nullptr));
            return;
        }
        if (cmd == 1u && buf) // READ
        {
            unsigned int err = 0;
            setReturnS32(ctx, ::sceCdStRead(nsectors, buf, 0, &err));
            return;
        }
        setReturnS32(ctx, 1);
    }

    // ---- File I/O, SIF, RPC, Sound Driver, TTY, DECI2 ----
    void sceFsInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void sceOpen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *name = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const int flags = getRegS32(ctx, 5);
        setReturnS32(ctx, name ? ::sceOpen(name, flags) : -1);
    }

    void sceClose(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceClose(getRegS32(ctx, 4)));
    }

    void sceRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const int fd = getRegS32(ctx, 4);
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const int size = getRegS32(ctx, 6);
        setReturnS32(ctx, buf ? ::sceRead(fd, buf, size) : -1);
    }

    void sceWrite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const int fd = getRegS32(ctx, 4);
        const void *buf = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5));
        const int size = getRegS32(ctx, 6);
        if (fd == 1 || fd == 2)
        {
            if (buf && size > 0)
                std::fwrite(buf, 1, static_cast<size_t>(size), stderr);
            setReturnS32(ctx, size);
            return;
        }
        setReturnS32(ctx, buf ? ::sceWrite(fd, buf, size) : -1);
    }

    void sceLseek(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceLseek(getRegS32(ctx, 4), getRegS32(ctx, 5), getRegS32(ctx, 6)));
    }

    void sceIoctl(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifInitRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        ::sceSifInitRpc(getRegS32(ctx, 4));
        setReturnS32(ctx, 0);
    }

    void sceSifBindRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        setReturnS32(ctx, sta_bridge::bindRpcClient(rdram, getRegU32(ctx, 4), getRegU32(ctx, 5)));
    }

    void sceSifCheckStatRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, sta_bridge::checkStatRpcClient(getRegU32(ctx, 4)));
    }

    void sceSifRemoveRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const uint32_t sd = getRegU32(ctx, 4);
        sta_bridge::removeRpcClient(sd);
        setReturnU32(ctx, sd);
    }

    void sceSifAllocIopHeap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceSifAllocIopHeap(getRegS32(ctx, 4)));
    }

    void sceSifInitIopHeap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceSifInitIopHeap());
    }

    void sceSifLoadIopHeap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *path = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const int iopAddr = getRegS32(ctx, 5);
        setReturnS32(ctx, path ? ::sceSifLoadIopHeap(path, iopAddr) : -1);
    }

    void sceSifIsAliveIop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void sceSifRebootIop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        setReturnS32(ctx, 1);
    }

    void sceSifResetIop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        setReturnS32(ctx, 1);
    }

    void sceSifSyncIop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        setReturnS32(ctx, 1);
    }

    void sceSifAddCmdHandler(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifRemoveCmdHandler(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifInitCmd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifExitCmd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifCmdIntrHdlr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifGetIopAddr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, 0u);
    }

    void sceSifSetIopAddr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, 0u);
    }

    void sceSifGetOtherData(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t srcIop = getRegU32(ctx, 5);
        void *dstEe = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        const int size = getRegS32(ctx, 7);
        const uint32_t iopMasked = srcIop & (IOP_RAM_SIZE - 1u);
        if (dstEe && size > 0 && iopMasked + static_cast<uint32_t>(size) <= IOP_RAM_SIZE)
            std::memcpy(dstEe, port_iop_ptr(iopMasked), static_cast<size_t>(size));
        setReturnS32(ctx, 0);
    }

    void sceSifRegisterRpc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, getRegU32(ctx, 4));
    }

    void sceSifSetRpcQueue(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, getRegU32(ctx, 4));
    }

    void sceSifRemoveRpcQueue(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, getRegU32(ctx, 4));
    }

    void sceSifGetNextRequest(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnU32(ctx, 0u);
    }

    void sceSifExecRequest(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifRpcLoop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifWriteBackDCache(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceRpcGetFPacket(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceRpcGetFPacket2(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSdRemoteInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSdRemote(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const int command = getRegS32(ctx, 5); // ($a0=mode, $a1=command)
        const int argc = std::clamp(port_sdrdrv_arg_count(command), 0, 8);
        uint32_t args[8] = {};
        for (int i = 0; i < argc; ++i)
            args[i] = getArgU32(ctx, rdram, 2 + i);
        if (argc == 4 && (args[1] & 3u) == 3u)
            args[4] = getArgU32(ctx, rdram, 6);
        setReturnS32(ctx, port_sdrdrv_call(command, args));
    }

    void sceSdTransToIOP(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint8_t *eePtr = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4));
        const uint32_t iopAddr = getRegU32(ctx, 5) & (IOP_RAM_SIZE - 1u);
        const uint32_t size = getRegU32(ctx, 6);
        const uint32_t isSend = getRegU32(ctx, 7);
        if (size > 0u && iopAddr + size <= IOP_RAM_SIZE)
        {
            if (isSend == 0u && eePtr)
                std::memcpy(port_iop_ptr(iopAddr), eePtr, size);
            else if (uint8_t *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)))
                std::memcpy(dst, port_iop_ptr(iopAddr), size);
        }
        setReturnS32(ctx, static_cast<int32_t>(size));
    }

    void sceTtyInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }
    void sceTtyHandler(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }
    void sceTtyRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }
    void sceTtyWrite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const void *buf = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4));
        const int sz = getRegS32(ctx, 5);
        if (buf && sz > 0)
            std::fwrite(buf, 1, static_cast<size_t>(sz), stderr);
        setReturnS32(ctx, sz);
    }

    void sceDeci2Open(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, -1); }
    void sceDeci2Close(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2ReqSend(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2Poll(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2ExRecv(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2ExSend(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2ExReqSend(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2ExLock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDeci2ExUnLock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceIDC(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceSDC(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceDevVif0Reset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceVpu0Reset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }

    // ---- libpad ----
    void scePadInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadInit(getRegS32(ctx, 4)));
    }

    void scePadInit2(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        scePadInit(rdram, ctx, runtime);
    }

    void scePadEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void scePadPortOpen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const int port = getRegS32(ctx, 4);
        const int slot = getRegS32(ctx, 5);
        void *dmaBuf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        if (dmaBuf)
            std::memset(dmaBuf, 0, 0x100u);
        setReturnS32(ctx, ::scePadPortOpen(port, slot, dmaBuf));
    }

    void scePadPortClose(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 1);
    }

    void scePadGetState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadGetState(getRegS32(ctx, 4), getRegS32(ctx, 5)));
    }

    void scePadRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const int port = getRegS32(ctx, 4);
        const int slot = getRegS32(ctx, 5);
        auto *out = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        const int len = out ? ::scePadRead(port, slot, out) : 0;
        if (len > 0 && out && port == 0 && slot == 0)
            sta_port_hooks::applyModernPadHooks(rdram, out);
        setReturnS32(ctx, len);
    }

    void scePadGetReqState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadGetReqState(getRegS32(ctx, 4), getRegS32(ctx, 5)));
    }

    void scePadSetReqState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, 0);
    }

    void scePadInfoMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadInfoMode(getRegS32(ctx, 4), getRegS32(ctx, 5), getRegS32(ctx, 6), getRegS32(ctx, 7)));
    }

    void scePadSetMainMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadSetMainMode(getRegS32(ctx, 4), getRegS32(ctx, 5), getRegS32(ctx, 6), getRegS32(ctx, 7)));
    }

    void scePadInfoAct(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadInfoAct(getRegS32(ctx, 4), getRegS32(ctx, 5), getRegS32(ctx, 6), getRegS32(ctx, 7)));
    }

    void scePadSetActAlign(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const unsigned char *data = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6));
        setReturnS32(ctx, data ? ::scePadSetActAlign(getRegS32(ctx, 4), getRegS32(ctx, 5), data) : 1);
    }

    void scePadSetActDirect(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const unsigned char *data = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6));
        setReturnS32(ctx, data ? ::scePadSetActDirect(getRegS32(ctx, 4), getRegS32(ctx, 5), data) : 1);
    }

    void scePadInfoPressMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::scePadInfoPressMode(getRegS32(ctx, 4), getRegS32(ctx, 5)));
    }

    void scePadInfoComb(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void scePadSetButtonInfo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 1); }
    void scePadGetButtonMask(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnU32(ctx, 0xFFFFu); }
    void scePadSetVrefParam(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 1); }
    void scePadGetPortMax(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 2); }
    void scePadGetSlotMax(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 1); }
    void scePadGetModVersion(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0x100); }
    void scePadGetDmaStr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }

    void scePadStateIntToStr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 5)));
        if (dst)
            std::strcpy(dst, "STABLE");
        setReturnU32(ctx, getRegU32(ctx, 5));
    }

    // ---- libmc ----
    void sceMcInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceMcInit());
    }

    void sceMcGetInfo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        int type = 0, freeC = 0, fmt = 0;
        const int r = ::sceMcGetInfo(getRegS32(ctx, 4), getRegS32(ctx, 5), &type, &freeC, &fmt);
        if (const uint32_t ta = getRegU32(ctx, 6))
            sta_bridge::guestWriteU32(rdram, ta, static_cast<uint32_t>(type));
        if (const uint32_t fa = getRegU32(ctx, 7))
            sta_bridge::guestWriteU32(rdram, fa, static_cast<uint32_t>(freeC));
        if (const uint32_t fmta = getRegU32(ctx, 8))
            sta_bridge::guestWriteU32(rdram, fmta, static_cast<uint32_t>(fmt));
        setReturnS32(ctx, r);
    }

    void sceMcOpen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *name = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        setReturnS32(ctx, name ? ::sceMcOpen(getRegS32(ctx, 4), getRegS32(ctx, 5), name, getRegS32(ctx, 7)) : -1);
    }

    void sceMcClose(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceMcClose(getRegS32(ctx, 4)));
    }

    void sceMcRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        setReturnS32(ctx, buf ? ::sceMcRead(getRegS32(ctx, 4), buf, getRegS32(ctx, 6)) : -1);
    }

    void sceMcWrite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const void *buf = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5));
        setReturnS32(ctx, buf ? ::sceMcWrite(getRegS32(ctx, 4), buf, getRegS32(ctx, 6)) : -1);
    }

    void sceMcSeek(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceMcSeek(getRegS32(ctx, 4), getRegS32(ctx, 5), getRegS32(ctx, 6)));
    }

    void sceMcMkdir(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *name = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        setReturnS32(ctx, name ? ::sceMcMkdir(getRegS32(ctx, 4), getRegS32(ctx, 5), name) : -1);
    }

    void sceMcChdir(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *newDir = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        char *oldDir = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 7)));
        setReturnS32(ctx, newDir ? ::sceMcChdir(getRegS32(ctx, 4), getRegS32(ctx, 5), newDir, oldDir) : -1);
    }

    void sceMcGetDir(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *name = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        const unsigned int mode = getRegU32(ctx, 7);
        const int maxEnt = getRegS32(ctx, 8);
        auto *tbl = reinterpret_cast<sceMcTblGetDir *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 9)));
        setReturnS32(ctx, name ? ::sceMcGetDir(getRegS32(ctx, 4), getRegS32(ctx, 5), name, mode, maxEnt, tbl) : -1);
    }

    void sceMcFormat(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        setReturnS32(ctx, ::sceMcFormat(getRegS32(ctx, 4), getRegS32(ctx, 5)));
    }

    void sceMcDelete(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *name = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        setReturnS32(ctx, name ? ::sceMcDelete(getRegS32(ctx, 4), getRegS32(ctx, 5), name) : -1);
    }

    void sceMcSync(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        {
            std::lock_guard<std::mutex> lock(g_mcCompatMutex);
            if (g_mcCompatHasPending)
            {
                g_mcCompatHasPending = false;
                if (const uint32_t ca = getRegU32(ctx, 5))
                    sta_bridge::guestWriteU32(rdram, ca, static_cast<uint32_t>(g_mcCompatPendingCmd));
                if (const uint32_t ra = getRegU32(ctx, 6))
                    sta_bridge::guestWriteU32(rdram, ra, static_cast<uint32_t>(g_mcCompatPendingRes));
                setReturnS32(ctx, 1);
                return;
            }
        }
        int cmd = 0, res = 0;
        const int r = ::sceMcSync(getRegS32(ctx, 4), &cmd, &res);
        if (r == 1)
        {
            if (const uint32_t ca = getRegU32(ctx, 5))
                sta_bridge::guestWriteU32(rdram, ca, static_cast<uint32_t>(cmd));
            if (const uint32_t ra = getRegU32(ctx, 6))
                sta_bridge::guestWriteU32(rdram, ra, static_cast<uint32_t>(res));
        }
        setReturnS32(ctx, r);
    }

    static void finishCompatMc(R5900Context *ctx, int func, int result)
    {
        std::lock_guard<std::mutex> lock(g_mcCompatMutex);
        g_mcCompatHasPending = true;
        g_mcCompatPendingCmd = func;
        g_mcCompatPendingRes = result;
        setReturnS32(ctx, 0);
    }

    void sceMcFlush(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; finishCompatMc(ctx, 0x0A, 0); }
    void sceMcSetFileInfo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; finishCompatMc(ctx, 0x0E, 0); }
    void sceMcRename(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; finishCompatMc(ctx, 0x10, 0); }
    void sceMcUnformat(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; finishCompatMc(ctx, 0x12, 0); }
    void sceMcGetEntSpace(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; finishCompatMc(ctx, 0x15, 64); }
    void mceGetInfoApdx(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void mceIntrReadFixAlign(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void mceStorePwd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }

    // ---- libipu + libmpeg ----
    void sceIpuInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        *EE_HW(volatile int *, 0x10002010u) = 0;
        setReturnS32(ctx, 0);
    }

    void sceIpuSync(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        port_ipu_dma_sync();
        setReturnS32(ctx, 0);
    }

    void sceIpuStopDMA(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        *D4_CHCR = *D4_CHCR & ~0x100;
        port_ipu_dma_sync();
        setReturnS32(ctx, 0);
    }

    void sceIpuRestartDMA(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        (void)ctx;
        *D4_CHCR = *D4_CHCR | 0x100;
        port_ipu_dma_sync();
        setReturnS32(ctx, 0);
    }

    void sceMpegInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        ::sceMpegInit();
        setReturnS32(ctx, 0);
    }

    void sceMpegCreate(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t mpAddr = getRegU32(ctx, 4);
        void *workArea = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const int workSize = getRegS32(ctx, 6);
        MpegBridgeSlot *slot = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_mpegMutex);
            slot = findMpegSlot(mpAddr);
            if (!slot)
            {
                for (auto &s : g_mpegSlots)
                {
                    if (!s.used)
                    {
                        slot = &s;
                        break;
                    }
                }
            }
            if (!slot)
            {
                setReturnS32(ctx, 0);
                return;
            }
            if (slot->used && slot->hostMp.sys != nullptr)
                ::sceMpegDelete(&slot->hostMp);
            const uint32_t savedScratch = slot->cbScratchGuest;
            *slot = MpegBridgeSlot{};
            slot->used = true;
            slot->guestMpAddr = mpAddr;
            slot->cbScratchGuest = savedScratch;
            ensureMpegScratch(*slot, runtime);
        }
        const int r = ::sceMpegCreate(&slot->hostMp, workArea, workSize);
        syncMpegToGuest(rdram, *slot);
        setReturnS32(ctx, r);
    }

    void sceMpegReset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t mpAddr = getRegU32(ctx, 4);
        MpegBridgeSlot *slot = findMpegSlot(mpAddr);
        if (slot)
        {
            ::sceMpegReset(&slot->hostMp);
            syncMpegToGuest(rdram, *slot);
        }
        setReturnS32(ctx, 0);
    }

    void sceMpegAddCallback(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const uint32_t mpAddr = getRegU32(ctx, 4);
        const int type = getRegS32(ctx, 5);
        const uint32_t func = getRegU32(ctx, 6);
        const uint32_t data = getRegU32(ctx, 7);
        MpegBridgeSlot *slot = findMpegSlot(mpAddr);
        if (!slot || type < 0 || type >= kMpegCbCount)
        {
            setReturnU32(ctx, 0u);
            return;
        }
        const uint32_t prev = slot->cbFuncs[type];
        slot->cbFuncs[type] = func;
        slot->cbData[type] = data;
        slot->cbGp[type] = getRegU32(ctx, 28);
        ::sceMpegAddCallback(&slot->hostMp, type, func ? hostMpegSimpleCb : nullptr, reinterpret_cast<void *>(static_cast<uintptr_t>(type)));
        setReturnU32(ctx, prev);
    }

    void sceMpegAddStrCallback(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const uint32_t mpAddr = getRegU32(ctx, 4);
        const int type = getRegS32(ctx, 5);
        const int ch = getRegS32(ctx, 6);
        const uint32_t func = getRegU32(ctx, 7);
        const uint32_t data = getRegU32(ctx, 8);
        MpegBridgeSlot *slot = findMpegSlot(mpAddr);
        if (!slot)
        {
            setReturnS32(ctx, 0);
            return;
        }
        int idx = -1;
        for (int i = 0; i < kMaxMpegStreams; ++i)
        {
            if (slot->streams[i].used && slot->streams[i].type == type && slot->streams[i].ch == ch)
            {
                idx = i;
                break;
            }
            if (idx < 0 && !slot->streams[i].used)
                idx = i;
        }
        if (idx >= 0)
        {
            slot->streams[idx].used = true;
            slot->streams[idx].type = type;
            slot->streams[idx].ch = ch;
            slot->streams[idx].func = func;
            slot->streams[idx].data = data;
            slot->streams[idx].gp = getRegU32(ctx, 28);
            ::sceMpegAddStrCallback(&slot->hostMp, type, ch, func ? hostMpegStrCb : nullptr, reinterpret_cast<void *>(static_cast<uintptr_t>(idx)));
        }
        setReturnS32(ctx, 0);
    }

    void sceMpegDemuxPssRing(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t mpAddr = getRegU32(ctx, 4);
        void *buf = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const int size = getRegS32(ctx, 6);
        void *ring = sta_bridge::guestPtr(rdram, getRegU32(ctx, 7));
        const int ringSize = getRegS32(ctx, 8);
        MpegBridgeSlot *slot = findMpegSlot(mpAddr);
        if (!slot || !buf || !ring)
        {
            setReturnS32(ctx, 0);
            return;
        }
        const int consumed = ::sceMpegDemuxPssRing(&slot->hostMp, buf, size, ring, ringSize);
        syncMpegToGuest(rdram, *slot);
        setReturnS32(ctx, consumed);
    }

    void sceMpegGetPicture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t mpAddr = getRegU32(ctx, 4);
        void *rgb32 = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const int mbcount = getRegS32(ctx, 6);
        MpegBridgeSlot *slot = findMpegSlot(mpAddr);
        if (!slot || !rgb32)
        {
            setReturnS32(ctx, 0);
            return;
        }
        const int r = ::sceMpegGetPicture(&slot->hostMp, rgb32, mbcount);
        syncMpegToGuest(rdram, *slot);
        setReturnS32(ctx, r);
    }

    void sceMpegAddBs(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 1); }
    void sceMpegClearRefBuff(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceMpegFlush(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { sceMpegReset(rdram, ctx, runtime); }
    void sceMpegGetDecodeMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { (void)rdram; (void)runtime; setReturnS32(ctx, 0); }
    void sceMpegGetPictureRAW8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { sceMpegGetPicture(rdram, ctx, runtime); }
    void sceMpegGetPictureRAW8xy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime) { sceMpegGetPicture(rdram, ctx, runtime); }

    // ---- libvu0 ----
    void sceVu0ApplyMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *m = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        void *v = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        if (dst && m && v)
            ::sceVu0ApplyMatrix(dst, m, v);
    }

    void sceVu0MulMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *m0 = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        void *m1 = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        if (dst && m0 && m1)
            ::sceVu0MulMatrix(dst, m0, m1);
    }

    void sceVu0InnerProduct(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *a = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *b = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        setReturnF32(ctx, (a && b) ? ::sceVu0InnerProduct(a, b) : 0.0f);
    }

    void sceVu0Normalize(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0Normalize(dst, src);
    }

    void sceVu0TransposeMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0TransposeMatrix(dst, src);
    }

    void sceVu0InversMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0InversMatrix(dst, src);
    }

    void sceVu0DivVector(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0DivVector(dst, src, ctx->f[12]);
    }

    void sceVu0DivVectorXYZ(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0DivVectorXYZ(dst, src, ctx->f[12]);
    }

    void sceVu0TransMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        void *t = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        if (dst && src && t)
            ::sceVu0TransMatrix(dst, src, t);
    }

    void sceVu0CopyMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0CopyMatrix(dst, src);
    }

    void sceVu0UnitMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *m = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        if (m)
            ::sceVu0UnitMatrix(m);
    }

    void sceVu0RotMatrixX(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0RotMatrixX(dst, src, ctx->f[12]);
    }

    void sceVu0RotMatrixY(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0RotMatrixY(dst, src, ctx->f[12]);
    }

    void sceVu0RotMatrixZ(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        if (dst && src)
            ::sceVu0RotMatrixZ(dst, src, ctx->f[12]);
    }

    void sceVu0RotMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *src = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const auto *rot = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        if (dst && src && rot)
        {
            float tmp[16];
            ::sceVu0RotMatrixZ(tmp, src, rot[2]);
            ::sceVu0RotMatrixY(tmp, tmp, rot[1]);
            ::sceVu0RotMatrixX(dst, tmp, rot[0]);
        }
    }

    void sceVu0ViewScreenMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *dst = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        if (dst)
        {
            ps2_port_hooks::applyViewScreenMatrix(rdram,
                                                  getRegU32(ctx, 4),
                                                  ctx->f[12],
                                                  ctx->f[13],
                                                  ctx->f[14],
                                                  ctx->f[15],
                                                  ctx->f[16],
                                                  ctx->f[17],
                                                  ctx->f[18],
                                                  ctx->f[19],
                                                  getFloatArg(ctx, rdram, 8, 0));
        }
    }

    void sceVu0CameraMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *m = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        void *p = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        void *zd = sta_bridge::guestPtr(rdram, getRegU32(ctx, 6));
        void *yd = sta_bridge::guestPtr(rdram, getRegU32(ctx, 7));
        if (m && p && zd && yd)
        {
            float m0[4][4], x[4], y[4], z[4];
            ::sceVu0UnitMatrix(m0);
            ::sceVu0OuterProduct(x, yd, zd);
            ::sceVu0Normalize(x, x);
            ::sceVu0Normalize(z, zd);
            ::sceVu0OuterProduct(y, z, x);
            for (int i = 0; i < 3; ++i)
            {
                m0[0][i] = x[i];
                m0[1][i] = y[i];
                m0[2][i] = z[i];
                m0[3][i] = static_cast<const float *>(p)[i];
            }
            ::sceVu0InversMatrix(m, m0);
        }
    }

    void sceVu0ClampVector(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *dst = reinterpret_cast<float *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const auto *src = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        if (dst && src)
        {
            const float lo = ctx->f[12];
            const float hi = ctx->f[13];
            for (int i = 0; i < 4; ++i)
                dst[i] = Vu_FMini(Vu_FMax(src[i], lo), hi);
        }
    }

    void sceVu0InterVector(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *v0 = reinterpret_cast<float *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const auto *v1 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const auto *v2 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        if (v0 && v1 && v2)
        {
            const float t = ctx->f[12];
            const float s = Vu_FSub(1.0f, t);
            for (int i = 0; i < 4; ++i)
                v0[i] = Vu_FAdd(Vu_FMul(v1[i], t), Vu_FMul(v2[i], s));
        }
    }

    void sceVu0InterVectorXYZ(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *v0 = reinterpret_cast<float *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const auto *v1 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const auto *v2 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        if (v0 && v1 && v2)
        {
            const float t = ctx->f[12];
            const float s = Vu_FSub(1.0f, t);
            const float w = v1[3];
            for (int i = 0; i < 3; ++i)
                v0[i] = Vu_FAdd(Vu_FMul(v1[i], t), Vu_FMul(v2[i], s));
            v0[3] = w;
        }
    }

    void sceVu0NormalLightMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *m = reinterpret_cast<float(*)[4]>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const auto *l0 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const auto *l1 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        const auto *l2 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 7)));
        if (m && l0 && l1 && l2)
        {
            float v[4][4] = {};
            for (int i = 0; i < 3; ++i)
            {
                v[0][i] = -l0[i];
                v[1][i] = -l1[i];
                v[2][i] = -l2[i];
            }
            v[3][3] = 1.0f;
            ::sceVu0TransposeMatrix(m, v);
        }
    }

    void sceVu0LightColorMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *m = reinterpret_cast<float(*)[4]>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const auto *c0 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const auto *c1 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        const auto *c2 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 7)));
        const auto *a = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 8)));
        if (m && c0 && c1 && c2 && a)
        {
            ::sceVu0CopyVector(m[0], const_cast<float *>(c0));
            ::sceVu0CopyVector(m[1], const_cast<float *>(c1));
            ::sceVu0CopyVector(m[2], const_cast<float *>(c2));
            ::sceVu0CopyVector(m[3], const_cast<float *>(a));
        }
    }

    void sceVu0DropShadowMatrix(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        void *m = sta_bridge::guestPtr(rdram, getRegU32(ctx, 4));
        const auto *lp = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        if (m && lp)
        {
            const float a = ctx->f[12], b = ctx->f[13], c = ctx->f[14];
            const int mode = getRegS32(ctx, 6);
            float mat[4][4] = {};
            const float dot = a * lp[0] + b * lp[1] + c * lp[2];
            mat[0][0] = dot - a * lp[0];
            mat[0][1] = -a * lp[1];
            mat[0][2] = -a * lp[2];
            mat[1][0] = -b * lp[0];
            mat[1][1] = dot - b * lp[1];
            mat[1][2] = -b * lp[2];
            mat[2][0] = -c * lp[0];
            mat[2][1] = -c * lp[1];
            mat[2][2] = dot - c * lp[2];
            if (mode)
            {
                mat[3][0] = lp[0];
                mat[3][1] = lp[1];
                mat[3][2] = lp[2];
                mat[3][3] = 0.0f;
            }
            else
            {
                mat[3][3] = dot;
            }
            std::memcpy(m, mat, sizeof(mat));
        }
    }

    static void rotTransPersOne(int32_t out[4], void *m, const float in[4], int mode)
    {
        float tv[4];
        float v[4] = {in[0], in[1], in[2], 1.0f};
        ::sceVu0ApplyMatrix(tv, m, v);
        const float q = (tv[3] != 0.0f) ? (1.0f / tv[3]) : 1.0f;
        out[0] = static_cast<int32_t>(tv[0] * q * 16.0f);
        out[1] = static_cast<int32_t>(tv[1] * q * 16.0f);
        out[2] = static_cast<int32_t>(tv[2] * q * 16.0f);
        if (mode)
            out[2] >>= 4;
        out[3] = static_cast<int32_t>(q * 4096.0f);
    }

    void sceVu0RotTransPers(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *v0 = reinterpret_cast<int32_t *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        void *m0 = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const auto *v1 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        const int mode = getRegS32(ctx, 7);
        if (v0 && m0 && v1)
            rotTransPersOne(v0, m0, v1, mode);
    }

    void sceVu0RotTransPersN(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        auto *v0 = reinterpret_cast<int32_t *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        void *m0 = sta_bridge::guestPtr(rdram, getRegU32(ctx, 5));
        const auto *v1 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        const int n = getRegS32(ctx, 7);
        const int mode = getRegS32(ctx, 8);
        if (v0 && m0 && v1)
        {
            for (int i = 0; i < n; ++i)
                rotTransPersOne(v0 + i * 4, m0, v1 + i * 4, mode);
        }
    }

    void sceVu0ClipScreen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const auto *v0 = reinterpret_cast<const int32_t *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        if (!v0)
        {
            setReturnS32(ctx, 0);
            return;
        }
        const int clip = (v0[0] < 0 || v0[0] > 0xFFFF || v0[1] < 0 || v0[1] > 0xFFFF) ? 1 : 0;
        setReturnS32(ctx, clip);
    }

    void sceVu0ClipScreen3(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const auto *v0 = reinterpret_cast<const int32_t *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const auto *v1 = reinterpret_cast<const int32_t *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const auto *v2 = reinterpret_cast<const int32_t *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        auto isOut = [](const int32_t *v) {
            return !v || v[0] < 0 || v[0] > 0xFFFF || v[1] < 0 || v[1] > 0xFFFF;
        };
        setReturnS32(ctx, (isOut(v0) && isOut(v1) && isOut(v2)) ? 1 : 0);
    }

    void sceVu0ClipAll(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const auto *v0 = reinterpret_cast<const float *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const int n = getRegS32(ctx, 5);
        if (!v0 || n <= 0)
        {
            setReturnS32(ctx, 0);
            return;
        }
        int allMask = 0x3F;
        for (int i = 0; i < n; ++i)
        {
            const float x = v0[i * 4 + 0], y = v0[i * 4 + 1], z = v0[i * 4 + 2], w = v0[i * 4 + 3];
            int m = 0;
            if (x < -w) m |= 0x01;
            if (x > w)  m |= 0x02;
            if (y < -w) m |= 0x04;
            if (y > w)  m |= 0x08;
            if (z < -w) m |= 0x10;
            if (z > w)  m |= 0x20;
            allMask &= m;
        }
        setReturnS32(ctx, allMask);
    }


    // ---- Additional Shadow Tower Abyss C/Newlib & PS2 SDK stubs ----
    void __malloc_lock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)ctx; (void)runtime;
    }

    void __malloc_unlock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)ctx; (void)runtime;
    }

    void malloc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        const uint32_t size = getRegU32(ctx, 4);
        setReturnU32(ctx, runtime ? runtime->guestMalloc(size, 16u) : 0u);
    }

    void free(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        if (runtime)
            runtime->guestFree(getRegU32(ctx, 4));
    }

    void memalign_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        const uint32_t align = std::max<uint32_t>(16u, getRegU32(ctx, 5));
        const uint32_t size = getRegU32(ctx, 6);
        setReturnU32(ctx, runtime ? runtime->guestMalloc(size, align) : 0u);
    }

    void realloc_r(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        const uint32_t oldPtr = getRegU32(ctx, 5);
        const uint32_t newSize = getRegU32(ctx, 6);
        setReturnU32(ctx, runtime ? runtime->guestRealloc(oldPtr, newSize, 16u) : 0u);
    }

    void fabs(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        const uint64_t bits = GPR_U64(ctx, 4) & 0x7FFFFFFFFFFFFFFFULL;
        setReturnU64(ctx, bits);
    }

    void fread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnU32(ctx, 0u);
    }

    void memcmp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint8_t *a = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4));
        const uint8_t *b = sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5));
        const uint32_t n = getRegU32(ctx, 6);
        if (n == 0u || a == b)
        {
            setReturnS32(ctx, 0);
            return;
        }
        if (!a || !b)
        {
            setReturnS32(ctx, a ? 1 : -1);
            return;
        }
        setReturnS32(ctx, std::memcmp(a, b, n));
    }

    void snprintf(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        char *dst = reinterpret_cast<char *>(sta_bridge::guestPtr(rdram, getRegU32(ctx, 4)));
        const uint32_t cap = getRegU32(ctx, 5);
        const char *fmt = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 6)));
        FormatArgCursor cur{rdram, ctx, false, 3, 0u};
        const std::string s = formatGuestPrintf(fmt, cur);
        if (dst && cap > 0u)
        {
            const size_t copyLen = std::min<size_t>(s.size(), static_cast<size_t>(cap - 1u));
            if (copyLen > 0u)
                std::memcpy(dst, s.data(), copyLen);
            dst[copyLen] = '\0';
        }
        setReturnS32(ctx, static_cast<int32_t>(s.size()));
    }

    void strcasecmp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *a = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const char *b = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        if (!a || !b)
        {
            setReturnS32(ctx, (a == b) ? 0 : (a ? 1 : -1));
            return;
        }
        while (*a && *b)
        {
            const int ca = std::tolower(static_cast<unsigned char>(*a));
            const int cb = std::tolower(static_cast<unsigned char>(*b));
            if (ca != cb)
            {
                setReturnS32(ctx, ca - cb);
                return;
            }
            ++a;
            ++b;
        }
        setReturnS32(ctx, std::tolower(static_cast<unsigned char>(*a)) - std::tolower(static_cast<unsigned char>(*b)));
    }

    void strchr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t sAddr = getRegU32(ctx, 4);
        const char *s = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, sAddr));
        const int target = getRegS32(ctx, 5) & 0xFF;
        if (!s)
        {
            setReturnU32(ctx, 0u);
            return;
        }
        const char *found = std::strchr(s, target);
        setReturnU32(ctx, found ? (sAddr + static_cast<uint32_t>(found - s)) : 0u);
    }

    void strncmp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const char *a = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 4)));
        const char *b = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, getRegU32(ctx, 5)));
        const uint32_t n = getRegU32(ctx, 6);
        if (n == 0u || a == b)
        {
            setReturnS32(ctx, 0);
            return;
        }
        if (!a || !b)
        {
            setReturnS32(ctx, a ? 1 : -1);
            return;
        }
        setReturnS32(ctx, std::strncmp(a, b, n));
    }

    void strrchr(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t sAddr = getRegU32(ctx, 4);
        const char *s = reinterpret_cast<const char *>(sta_bridge::guestConstPtr(rdram, sAddr));
        const int target = getRegS32(ctx, 5) & 0xFF;
        if (!s)
        {
            setReturnU32(ctx, 0u);
            return;
        }
        const char *found = std::strrchr(s, target);
        setReturnU32(ctx, found ? (sAddr + static_cast<uint32_t>(found - s)) : 0u);
    }

    void sceCdDelayThread(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceCdStSeekF(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, ::sceCdStSeek(getRegU32(ctx, 4)));
    }

    void sceDmaPause(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        DmaChan *ch = guestDmaChan(getRegU32(ctx, 4));
        if (!ch)
        {
            setReturnS32(ctx, -1);
            return;
        }
        const int old = ch->chcr;
        ch->chcr = old & ~0x100;
        setReturnS32(ctx, (old & 0x100) ? 1 : 0);
    }

    void sceFsReset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceFsSemInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceGifPkAddGsAD(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t pktAddr = getRegU32(ctx, 4);
        const uint64_t reg = static_cast<uint64_t>(getRegU32(ctx, 5) & 0xFFu);
        const uint64_t val = GPR_U64(ctx, 6);
        const uint32_t curAddr = sta_bridge::guestReadU32(rdram, pktAddr + 0x00u);
        if (uint8_t *curPtr = sta_bridge::guestPtr(rdram, curAddr))
        {
            std::memcpy(curPtr + 0x00u, &val, sizeof(val));
            std::memcpy(curPtr + 0x08u, &reg, sizeof(reg));
            sta_bridge::guestWriteU32(rdram, pktAddr + 0x00u, curAddr + 16u);
        }
    }

    void sceGifPkCloseGifTag(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)runtime;
        const uint32_t pktAddr = getRegU32(ctx, 4);
        const uint32_t curAddr = sta_bridge::guestReadU32(rdram, pktAddr + 0x00u);
        const uint32_t tagAddr = sta_bridge::guestReadU32(rdram, pktAddr + 0x0Cu);
        if (tagAddr != 0u && curAddr > tagAddr + 16u)
        {
            const uint32_t qwords = (curAddr - tagAddr - 16u) >> 4;
            const uint32_t loWord = sta_bridge::guestReadU32(rdram, tagAddr + 0x00u);
            const uint32_t hiWord = sta_bridge::guestReadU32(rdram, tagAddr + 0x04u);
            const uint32_t flg = (hiWord >> 26) & 3u;
            uint32_t nreg = (hiWord >> 28) & 0xFu;
            if (nreg == 0u)
                nreg = 16u;
            uint32_t nloop = qwords;
            if (flg == 0u)
                nloop = qwords / nreg;
            else if (flg == 1u)
                nloop = (qwords * 2u) / nreg;
            sta_bridge::guestWriteU32(rdram, tagAddr + 0x00u, (loWord & ~0x7FFFu) | (nloop & 0x7FFFu));
        }
        setReturnU32(ctx, tagAddr);
    }

    void sceMcChangeThreadPriority(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceMcEnd(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceMcGetSlotMax(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 1);
    }

    void scePadEnterPressMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 1);
    }

    void scePadExitPressMode(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 1);
    }

    void scePadGetFrameCount(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        static std::atomic<uint32_t> s_padFrames{1u};
        setReturnU32(ctx, s_padFrames.fetch_add(1u, std::memory_order_relaxed));
    }

    void scePadSetWarningLevel(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceSifAllocSysMemory(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        const int mode = getRegS32(ctx, 4);
        const uint32_t size = getRegU32(ctx, 5);
        const uint32_t addr = getRegU32(ctx, 6);
        if (mode == 2 && addr != 0u)
        {
            setReturnU32(ctx, addr);
            return;
        }
        setReturnU32(ctx, ::sceSifAllocIopHeap(static_cast<int>(size)));
    }

    void sceSifLoadFileReset(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram; (void)runtime;
        setReturnS32(ctx, 0);
    }

    void sceVu0ecossin(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const float a = ctx->f[12];
        setReturnF32(ctx, std::cosf(a));
    }

    void exit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        (void)rdram;
        (void)runtime;
        const int code = getRegS32(ctx, 4);
        std::fprintf(stderr, "[sta-stub] guest exit(%d)\n", code);
        std::exit(code);
    }
} // namespace ps2_stubs

namespace sta_bridge
{
    void syncStubsState(PortStateIo *io)
    {
        uint32_t randSeed = g_randSeed.load(std::memory_order_relaxed);
        uint32_t cdCbFunc = g_cdCallbackFunc.load(std::memory_order_relaxed);
        uint32_t cdCbGp = g_cdCallbackGp.load(std::memory_order_relaxed);
        uint32_t cdEeCbFunc = g_cdEeCbFunc.load(std::memory_order_relaxed);
        uint32_t cdLastReason = g_cdLastReason.load(std::memory_order_relaxed);
        PORT_STATE(io, randSeed);
        PORT_STATE(io, cdCbFunc);
        PORT_STATE(io, cdCbGp);
        PORT_STATE(io, cdEeCbFunc);
        PORT_STATE(io, cdLastReason);
        if (io->loading)
        {
            g_randSeed.store(randSeed, std::memory_order_release);
            g_cdCallbackFunc.store(cdCbFunc, std::memory_order_release);
            g_cdCallbackGp.store(cdCbGp, std::memory_order_release);
            g_cdEeCbFunc.store(cdEeCbFunc, std::memory_order_release);
            g_cdLastReason.store(cdLastReason, std::memory_order_release);
        }
        {
            std::lock_guard<std::mutex> lock(g_mcCompatMutex);
            PORT_STATE(io, g_mcCompatPendingCmd);
            PORT_STATE(io, g_mcCompatPendingRes);
            PORT_STATE(io, g_mcCompatHasPending);
        }
    }
} // namespace sta_bridge
