#ifndef PS2_RUNTIME_H
#define PS2_RUNTIME_H

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <immintrin.h>
#include <smmintrin.h>
#endif

extern "C" {
#include "port/host.h"
struct PortStateIo;
}

static inline constexpr uint32_t PS2_RAM_SIZE = 0x02000000u;
static inline constexpr uint32_t PS2_RAM_MASK = 0x01FFFFFFu;
static inline constexpr uint32_t PS2_SCRATCHPAD_BASE = 0x70000000u;
static inline constexpr uint32_t PS2_SCRATCHPAD_SIZE = 0x4000u;
static inline constexpr uint32_t PS2_IO_BASE = 0x10000000u;
static inline constexpr uint32_t PS2_IO_SIZE = 0x10000u;
static inline constexpr uint32_t PS2_VU0_CODE_BASE = 0x11000000u;
static inline constexpr uint32_t PS2_VU0_DATA_BASE = 0x11004000u;
static inline constexpr uint32_t PS2_VU1_CODE_BASE = 0x11008000u;
static inline constexpr uint32_t PS2_VU1_DATA_BASE = 0x1100C000u;
static inline constexpr uint32_t PS2_GS_PRIV_REG_BASE = 0x12000000u;
static inline constexpr uint32_t PS2_GS_PRIV_REG_SIZE = 0x2000u;
static inline constexpr uint32_t PS2_BIOS_BASE = 0x1FC00000u;
static inline constexpr uint32_t PS2_BIOS_SIZE = 0x400000u;

static inline constexpr uint32_t PS2_CALLBACK_RETURN_PC = 0x00000004u;
static inline constexpr uint32_t PS2_GUEST_HEAP_LIMIT = 0x01F00000u;
static inline constexpr uint32_t PS2_MAIN_STACK_TOP = 0x01FC0000u;
static inline constexpr uint32_t PS2_CALLBACK_STACK_TOP = 0x01F40000u;

enum PS2Exception
{
    EXCEPTION_TLB_REFILL = 0x02,
    EXCEPTION_ADDRESS_ERROR_LOAD = 0x04,
    EXCEPTION_ADDRESS_ERROR_STORE = 0x05,
    EXCEPTION_SYSCALL = 0x08,
    EXCEPTION_BREAKPOINT = 0x09,
    EXCEPTION_RESERVED_INSTRUCTION = 0x0A,
    EXCEPTION_INTEGER_OVERFLOW = 0x0C,
    EXCEPTION_TRAP = 0x0D,
};

struct alignas(16) R5900Context
{
    __m128i r[32];

    uint32_t pc;
    uint64_t insn_count;
    uint64_t hi, lo;
    uint64_t hi1, lo1;
    uint32_t sa;

    __m128 vu0_vf[32];
    uint16_t vi[16];
    float vu0_q;
    float vu0_p;
    float vu0_i;
    __m128 vu0_r;
    __m128 vu0_acc;
    uint16_t vu0_status;
    uint32_t vu0_mac_flags;
    uint32_t vu0_clip_flags;
    uint32_t vu0_clip_flags2;
    uint32_t vu0_cmsar0;
    uint32_t vu0_cmsar1;
    uint32_t vu0_cmsar2;
    uint32_t vu0_cmsar3;
    uint32_t vu0_vpu_stat;
    uint32_t vu0_vpu_stat2;
    uint32_t vu0_vpu_stat3;
    uint32_t vu0_vpu_stat4;
    uint32_t vu0_tpc;
    uint32_t vu0_tpc2;
    uint32_t vu0_fbrst;
    uint32_t vu0_fbrst2;
    uint32_t vu0_fbrst3;
    uint32_t vu0_fbrst4;
    uint32_t vu0_itop;
    uint32_t vu0_top;
    uint32_t vu0_info;
    uint32_t vu0_xitop;
    uint32_t vu0_pc;
    float vu0_cf[4];

    uint32_t cop0_index;
    uint32_t cop0_random;
    uint32_t cop0_entrylo0;
    uint32_t cop0_entrylo1;
    uint32_t cop0_context;
    uint32_t cop0_pagemask;
    uint32_t cop0_wired;
    uint32_t cop0_badvaddr;
    uint32_t cop0_count;
    uint32_t cop0_entryhi;
    uint32_t cop0_compare;
    uint32_t cop0_status;
    uint32_t cop0_cause;
    uint32_t cop0_epc;
    uint32_t cop0_prid;
    uint32_t cop0_config;
    uint32_t cop0_badpaddr;
    uint32_t cop0_debug;
    uint32_t cop0_perf;
    uint32_t cop0_taglo;
    uint32_t cop0_taghi;
    uint32_t cop0_errorepc;

    uint32_t llbit;
    uint32_t lladdr;

    bool in_delay_slot;
    uint32_t branch_pc;

    uint32_t cop2_ccr[32];

    float f[32];
    float f_acc;
    uint32_t fcr31;

    R5900Context()
    {
        std::memset(this, 0, sizeof(*this));
        vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);
        vu0_q = 1.0f;
        cop0_random = 47;
        cop0_status = 0x00010001u; // EIE | IE
        cop0_prid = 0x00002e20u;   // R5900
    }
};

inline uint32_t getRegU32(const R5900Context *ctx, int reg)
{
    if (reg <= 0 || reg > 31)
        return 0u;
    return static_cast<uint32_t>(_mm_extract_epi32(ctx->r[reg], 0));
}

inline int32_t getRegS32(const R5900Context *ctx, int reg)
{
    return static_cast<int32_t>(getRegU32(ctx, reg));
}

inline void setReturnU32(R5900Context *ctx, uint32_t value)
{
    ctx->r[2] = _mm_set_epi64x(0, static_cast<int64_t>(static_cast<int32_t>(value)));
}

inline void setReturnS32(R5900Context *ctx, int32_t value)
{
    ctx->r[2] = _mm_set_epi64x(0, static_cast<int64_t>(value));
}

inline void setReturnU64(R5900Context *ctx, uint64_t value)
{
    ctx->r[2] = _mm_set_epi64x(0, static_cast<int64_t>(value));
    ctx->r[3] = _mm_set_epi64x(0, static_cast<int64_t>(static_cast<uint32_t>(value >> 32)));
}

inline void setReturnF32(R5900Context *ctx, float value)
{
    ctx->f[0] = value;
}

inline void ps2TraceGuestWrite(uint8_t *, uint32_t, uint32_t, uint64_t, uint64_t, const char *, const R5900Context *) {}
inline void ps2TraceGuestRangeWrite(uint8_t *, uint32_t, uint32_t, const char *, const R5900Context *) {}

struct PS2MemoryBridge
{
    uint8_t *getVU0Data() const
    {
        return static_cast<uint8_t *>(ee_hw_ptr(PS2_VU0_DATA_BASE));
    }
};

class PS2Runtime
{
public:
    using RecompiledFunction = void (*)(uint8_t *, R5900Context *, PS2Runtime *);

    enum class GuestBranchKind
    {
        DirectJump,
        DirectCall,
        IndirectJump,
        IndirectCall,
        Return,
    };

    PS2Runtime() = default;
    ~PS2Runtime() = default;

    static inline bool isSpecialAddress(uint32_t addr) noexcept
    {
        if (addr >= 0x80000000u)
            return true;
        const uint32_t phys = addr;
        if ((phys - PS2_IO_BASE) < PS2_IO_SIZE)
            return true;
        if ((phys - PS2_GS_PRIV_REG_BASE) < PS2_GS_PRIV_REG_SIZE)
            return true;
        if ((phys - PS2_SCRATCHPAD_BASE) < PS2_SCRATCHPAD_SIZE)
            return true;
        if ((phys - PS2_VU0_CODE_BASE) < 0x10000u)
            return true;
        if ((phys - PS2_BIOS_BASE) < PS2_BIOS_SIZE)
            return true;
        return false;
    }

    RecompiledFunction lookupFunction(uint32_t pc) const noexcept;
    bool hasFunction(uint32_t pc) const noexcept { return lookupFunction(pc) != nullptr; }

    bool dispatchGuestBranch(uint8_t *rdram,
                             R5900Context *ctx,
                             uint32_t targetPc,
                             uint32_t sourcePc,
                             uint32_t fallthroughPc,
                             GuestBranchKind kind,
                             const char *debugName);

    void runLoop(uint8_t *rdram, R5900Context *ctx, uint32_t stopPc = PS2_CALLBACK_RETURN_PC);
    uint32_t callGuestFunction(uint8_t *rdram,
                               uint32_t funcPc,
                               uint32_t gp,
                               uint32_t a0 = 0,
                               uint32_t a1 = 0,
                               uint32_t a2 = 0,
                               uint32_t a3 = 0);

    bool eeCheckpointDue(uint32_t cycles = 32u) noexcept;
    void handleSyscall(uint8_t *rdram, R5900Context *ctx, uint32_t encodedSyscallId = 0u);
    void handleBreak(uint8_t *rdram, R5900Context *ctx, uint32_t code = 0u);
    void handleTrap(uint8_t *rdram, R5900Context *ctx, uint32_t code = 0u) noexcept { (void)rdram; (void)ctx; (void)code; }
    void handleTLBP(uint8_t *rdram, R5900Context *ctx) noexcept { (void)rdram; (void)ctx; }
    void handleTLBR(uint8_t *rdram, R5900Context *ctx) noexcept { (void)rdram; (void)ctx; }
    void handleTLBWI(uint8_t *rdram, R5900Context *ctx) noexcept { (void)rdram; (void)ctx; }
    void handleTLBWR(uint8_t *rdram, R5900Context *ctx) noexcept { (void)rdram; (void)ctx; }
    void clearLLBit(R5900Context *ctx) noexcept { if (ctx) ctx->llbit = 0u; }
    void SignalException(R5900Context *ctx, PS2Exception exception);
    void vu0StartMicroProgram(uint8_t *rdram, R5900Context *ctx, uint32_t address);

    uint8_t Load8(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr);
    uint16_t Load16(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr);
    uint32_t Load32(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr);
    uint64_t Load64(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr);
    __m128i Load128(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr);

    void Store8(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint8_t value);
    void Store16(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint16_t value);
    void Store32(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint32_t value);
    void Store64(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, uint64_t value);
    void Store128(uint8_t *rdram, R5900Context *ctx, uint32_t vaddr, __m128i value);

    void configureGuestHeap(uint32_t guestBase, uint32_t guestLimit);
    uint32_t guestMalloc(uint32_t size, uint32_t alignment = 16u);
    uint32_t guestCalloc(uint32_t count, uint32_t size, uint32_t alignment = 16u);
    uint32_t guestRealloc(uint32_t guestAddr, uint32_t newSize, uint32_t alignment = 16u);
    void guestFree(uint32_t guestAddr);
    uint32_t guestHeapLimit() const noexcept { return m_guestHeapLimit; }

    void setDefaultGp(uint32_t gp) noexcept { m_defaultGp = gp; }
    uint32_t defaultGp() const noexcept { return m_defaultGp; }

    void setActiveContext(R5900Context *ctx) noexcept { m_activeCtx = ctx; }
    R5900Context *activeContext() const noexcept;

    void requestStop() noexcept { m_stopRequested.store(true, std::memory_order_release); }
    bool isStopRequested() const noexcept { return m_stopRequested.load(std::memory_order_acquire); }

    PS2MemoryBridge &memory() noexcept { return m_memory; }
    const PS2MemoryBridge &memory() const noexcept { return m_memory; }

    static PS2Runtime *instance() noexcept;
    void syncState(PortStateIo *io);

private:
    PS2MemoryBridge m_memory;
    R5900Context *m_activeCtx = nullptr;
    R5900Context *m_threadCtx[64] = {};
    uint32_t m_defaultGp = 0x00209B70u;
    uint32_t m_guestHeapBase = 0x004C0000u;
    uint32_t m_guestHeapLimit = PS2_GUEST_HEAP_LIMIT;
    uint32_t m_checkpointCounter = 0;
    std::atomic<bool> m_stopRequested{false};
};

extern const uint32_t g_ps2RecompiledFunctionTableBase;
extern const uint32_t g_ps2RecompiledFunctionTableEnd;
extern const uint32_t g_ps2RecompiledFunctionTableSlotCount;
extern PS2Runtime::RecompiledFunction g_ps2RecompiledFunctionTable[];

namespace sta_bridge
{
    inline uint32_t normalizePhys(uint32_t vaddr) noexcept
    {
        if (vaddr >= 0x80000000u && vaddr < 0xC0000000u)
            return vaddr & 0x1FFFFFFFu;
        if ((vaddr & 0xE0000000u) == 0x20000000u)
            return ((vaddr & 0x0FFFFFFFu) < PS2_RAM_SIZE) ? (vaddr & 0x0FFFFFFFu) : (vaddr & 0x1FFFFFFFu);
        return vaddr;
    }

    inline uint8_t *guestPtr(uint8_t *rdram, uint32_t addr) noexcept
    {
        if (addr == 0u)
            return nullptr;
        const uint32_t phys = normalizePhys(addr);
        if ((phys & 0xFFFFC000u) == 0x70000000u)
        {
            const uint32_t off = phys - 0x70000000u;
            return (off < 0x4000u) ? (ee_scratchpad + off) : nullptr;
        }
        if (phys < PS2_RAM_SIZE)
        {
            return rdram + phys;
        }
        return nullptr;
    }

    inline const uint8_t *guestConstPtr(const uint8_t *rdram, uint32_t addr) noexcept
    {
        return guestPtr(const_cast<uint8_t *>(rdram), addr);
    }

    inline uint32_t guestReadU32(const uint8_t *rdram, uint32_t addr) noexcept
    {
        const uint8_t *p = guestConstPtr(rdram, addr);
        if (!p)
            return 0u;
        uint32_t v = 0;
        std::memcpy(&v, p, sizeof(v));
        return v;
    }

    inline void guestWriteU32(uint8_t *rdram, uint32_t addr, uint32_t val) noexcept
    {
        uint8_t *p = guestPtr(rdram, addr);
        if (p)
            std::memcpy(p, &val, sizeof(val));
    }

    inline uint32_t guestDmaWord(uint32_t addr) noexcept
    {
        if (addr == 0u)
            return 0u;
        if ((addr & 0xF0000000u) == 0x70000000u)
        {
            return 0x80000000u | (addr & 0x3FFFu);
        }
        if (addr & 0x80000000u)
        {
            return addr;
        }
        if ((addr & 0xE0000000u) == 0x20000000u)
        {
            return addr & PS2_RAM_MASK;
        }
        return addr;
    }

    void deleteMpegByGuestAddr(uint8_t *rdram, uint32_t mpAddr);
    void syncSyscallsState(PortStateIo *io);
    void syncStubsState(PortStateIo *io);
} // namespace sta_bridge

#endif // PS2_RUNTIME_H
