#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <mutex>

extern "C" {
#include "port/audio.h"
}

namespace sta_audio_se
{
    // libsd SPU2 register encodings (matches third_party/ico-audio/spu2_sd.h)
    inline constexpr uint32_t SPU2_SD_VPARAM_VOLL  = (0x00u << 8);
    inline constexpr uint32_t SPU2_SD_VPARAM_VOLR  = (0x01u << 8);
    inline constexpr uint32_t SPU2_SD_VPARAM_PITCH = (0x02u << 8);
    inline constexpr uint32_t SPU2_SD_VPARAM_ADSR1 = (0x03u << 8);
    inline constexpr uint32_t SPU2_SD_VPARAM_ADSR2 = (0x04u << 8);
    inline constexpr uint32_t SPU2_SD_VPARAM_ENVX  = (0x05u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_PMON  = (0x13u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_NON   = (0x14u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_KON   = (0x15u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_KOFF  = (0x16u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_ENDX  = (0x17u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_VMIXL = (0x18u << 8);
    inline constexpr uint32_t SPU2_SD_SWITCH_VMIXR = (0x1Au << 8);
    inline constexpr uint32_t SPU2_SD_VADDR_SSA    = (0x20u << 8);
    inline constexpr uint32_t SPU2_SD_VOICE(uint32_t core, uint32_t v) noexcept { return core | (v << 1); }

    inline constexpr int kMaxBanks = 16;
    inline constexpr int kMaxSqSlots = 8;
    inline constexpr int kMaxHwVoices = 24; // Core 0 voices 0..23 reserved for Channel 4 SE

    struct HdBankInfo
    {
        bool loaded = false;
        uint32_t bdSpuAddr = 0u;
        uint32_t hdIopAddr = 0u;
    };

    struct SqBankInfo
    {
        bool bound = false;
        uint32_t sqIopAddr = 0u;
    };

    struct HwVoiceSlot
    {
        bool active = false;
        bool looping = false;
        uint8_t bankChan = 0u;   // 0..7 (matches voices[slot].channel_id)
        uint8_t staChan = 0u;    // 0..63 (EE sound channel index)
        uint16_t basePitch = 0x1000u;
        uint16_t defVol = 0x7Fu;
        uint8_t defPan = 0x40u;
        uint32_t pollAge = 0u;
        uint32_t minPolls = 2u;
    };

    struct ResolvedNote
    {
        uint16_t vagiIdx = 0u;
        uint8_t hdBankIdx = 0u;
        uint8_t vel = 100u;
        uint8_t pan = 64u;
        uint8_t trackVol = 100u;
        uint16_t adsr1 = 0x80FFu;
        uint16_t adsr2 = 0x5FC0u;
        uint32_t spuOffset = 0u;
        uint16_t sampleRate = 22050u;
        bool isLoop = false;
        bool valid = false;
    };

    inline uint16_t readU16(const uint8_t *p, uint32_t ofs) noexcept
    {
        uint16_t v = 0u;
        std::memcpy(&v, p + ofs, sizeof(v));
        return v;
    }

    inline uint32_t readU32(const uint8_t *p, uint32_t ofs) noexcept
    {
        uint32_t v = 0u;
        std::memcpy(&v, p + ofs, sizeof(v));
        return v;
    }

    inline int32_t readS32(const uint8_t *p, uint32_t ofs) noexcept
    {
        int32_t v = 0;
        std::memcpy(&v, p + ofs, sizeof(v));
        return v;
    }

    class SeEngine
    {
    public:
        static SeEngine &instance() noexcept
        {
            static SeEngine eng;
            return eng;
        }

        void setMasterVolume(uint32_t masterVol) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            m_masterVol = static_cast<uint16_t>(std::min<uint32_t>(masterVol, 0x3FFFu));
            const uint32_t mvL[2] = {0u | 0x0980u, m_masterVol};
            const uint32_t mvR[2] = {0u | 0x0A80u, m_masterVol};
            (void)::port_sdrdrv_call(0x8010, mvL);
            (void)::port_sdrdrv_call(0x8010, mvR);
        }

        void bindHdBank(uint32_t slot, uint32_t bdSpu, uint32_t hdIop) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (slot < static_cast<uint32_t>(kMaxBanks))
            {
                m_banks[slot].loaded = (bdSpu != 0u && hdIop != 0u);
                m_banks[slot].bdSpuAddr = bdSpu;
                m_banks[slot].hdIopAddr = hdIop;
            }
        }

        void bindSqBank(uint32_t chanId, uint32_t sqIop) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (chanId < static_cast<uint32_t>(kMaxSqSlots))
            {
                m_sq[chanId].bound = (sqIop != 0u);
                m_sq[chanId].sqIopAddr = sqIop;
            }
        }

        void allNoteOff(uint32_t chanId) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            uint32_t koffMask = 0u;
            for (int v = 0; v < kMaxHwVoices; ++v)
            {
                if (m_voices[v].active && m_voices[v].bankChan == static_cast<uint8_t>(chanId & 0xFFu))
                {
                    koffMask |= (1u << v);
                    m_voices[v].active = false;
                }
            }
            if (koffMask != 0u)
            {
                const uint32_t a[2] = {0u | SPU2_SD_SWITCH_KOFF, koffMask};
                (void)::port_sdrdrv_call(0x8030, a);
            }
        }

        void keyOffMasks(uint32_t core0Mask, uint32_t core1Mask) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            const uint32_t m0 = core0Mask & 0xFFFFFFu;
            if (m0 != 0u)
            {
                const uint32_t a[2] = {0u | SPU2_SD_SWITCH_KOFF, m0};
                (void)::port_sdrdrv_call(0x8030, a);
                for (int v = 0; v < kMaxHwVoices; ++v)
                {
                    if ((m0 & (1u << v)) != 0u)
                        m_voices[v].active = false;
                }
            }
            const uint32_t m1 = core1Mask & 0xFFFFFFu;
            if (m1 != 0u)
            {
                const uint32_t a[2] = {1u | SPU2_SD_SWITCH_KOFF, m1};
                (void)::port_sdrdrv_call(0x8030, a);
            }
        }

        void flushCmdQueue(const uint8_t *sendCopy, int copyBytes, uint8_t *recvPtr, int recvSize) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (!recvPtr || recvSize <= 0)
                return;

            const int maxEntries = (recvSize - 1) / 3;
            const int cmdCount = (copyBytes >= 1) ? static_cast<int>(sendCopy[0]) : 0;
            int srcPos = 1;
            int outCount = 0;

            ensureCore0OutputEnabled();

            for (int ci = 0; ci < cmdCount && srcPos < copyBytes; ++ci)
            {
                const uint8_t op = sendCopy[srcPos++];
                if (op == 1u)
                {
                    if (srcPos + 5 > copyBytes)
                        break;
                    const uint8_t staChan = sendCopy[srcPos + 0];
                    const uint8_t voiceSlot = sendCopy[srcPos + 1];
                    const uint8_t seqSetIdx = sendCopy[srcPos + 2];
                    const uint8_t trackIdx = sendCopy[srcPos + 3];
                    const uint8_t packed = sendCopy[srcPos + 4];
                    srcPos += 5;

                    const uint8_t bankChan = packed & 0x0Fu;
                    const bool loopFlag = ((packed >> 4) & 0x0Fu) != 0u;

                    ResolvedNote notes[4];
                    const int noteCount = resolveTrackNotes(bankChan, voiceSlot, seqSetIdx, trackIdx, notes, 4);
                    int assignedSlot = -1;
                    for (int ni = 0; ni < noteCount; ++ni)
                    {
                        if (!notes[ni].valid)
                            continue;
                        const bool voiceLoop = loopFlag || notes[ni].isLoop;
                        const int hw = startHwVoice(notes[ni].hdBankIdx, bankChan, staChan, notes[ni], voiceLoop);
                        if (hw >= 0 && assignedSlot < 0)
                            assignedSlot = hw;
                    }

                    if (outCount < maxEntries)
                    {
                        recvPtr[1 + outCount * 3 + 0] = staChan;
                        recvPtr[1 + outCount * 3 + 1] = voiceSlot;
                        recvPtr[1 + outCount * 3 + 2] = (assignedSlot >= 0) ? static_cast<uint8_t>(assignedSlot) : 0xFFu;
                        ++outCount;
                    }
                }
                else if (op == 2u)
                {
                    if (srcPos + 2 > copyBytes)
                        break;
                    const uint8_t progSlot = sendCopy[srcPos + 0];
                    const uint8_t chanId = sendCopy[srcPos + 1];
                    srcPos += 2;
                    if (progSlot < kMaxHwVoices && m_voices[progSlot].active &&
                        m_voices[progSlot].bankChan == chanId)
                    {
                        const uint32_t a[2] = {0u | SPU2_SD_SWITCH_KOFF, (1u << progSlot)};
                        (void)::port_sdrdrv_call(0x8030, a);
                        m_voices[progSlot].active = false;
                    }
                }
                else
                {
                    break;
                }
            }
            recvPtr[0] = static_cast<uint8_t>(outCount);
        }

        void pollActiveVoices(uint32_t *outWords, int wordCount) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (!outWords || wordCount <= 0)
                return;

            const uint32_t endx = static_cast<uint32_t>(
                ::port_sdrdrv_call(0x8040, reinterpret_cast<const uint32_t *>(&kEndxQueryArg)));

            for (int v = 0; v < kMaxHwVoices; ++v)
            {
                HwVoiceSlot &s = m_voices[v];
                if (!s.active)
                    continue;
                ++s.pollAge;
                if (s.pollAge <= s.minPolls)
                    continue;

                if (!s.looping)
                {
                    const uint32_t vSel = SPU2_SD_VOICE(0u, static_cast<uint32_t>(v));
                    const uint32_t envArgs[1] = {vSel | SPU2_SD_VPARAM_ENVX};
                    const int envx = ::port_sdrdrv_call(0x8020, envArgs);
                    const bool endedBit = ((endx & (1u << v)) != 0u);
                    if (endedBit || envx <= 0 || s.pollAge >= 90u)
                    {
                        const uint32_t koffArgs[2] = {0u | SPU2_SD_SWITCH_KOFF, (1u << v)};
                        (void)::port_sdrdrv_call(0x8030, koffArgs);
                        s.active = false;
                    }
                }
            }

            std::memset(outWords, 0, static_cast<size_t>(wordCount) * sizeof(uint32_t));
            for (int v = 0; v < kMaxHwVoices; ++v)
            {
                if (m_voices[v].active)
                {
                    const int c = m_voices[v].bankChan;
                    if (c >= 0 && c < wordCount)
                        outWords[c] |= (1u << v);
                }
            }
        }

        void flushVoiceUpdates(const uint8_t *packet, int copyBytes) noexcept
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (!packet || copyBytes < 4)
                return;

            const int32_t count = std::clamp<int32_t>(readS32(packet, 0u), 0, 63);
            if (count <= 0)
                return;

            // StaIopVoiceUpdate: count(4), left_gains[63](126), right_gains[63](126), voice_keys[63](126), flags[63](126)
            for (int i = 0; i < count; ++i)
            {
                const uint32_t lOfs = 4u + static_cast<uint32_t>(i) * 2u;
                const uint32_t rOfs = 4u + 126u + static_cast<uint32_t>(i) * 2u;
                const uint32_t kOfs = 4u + 252u + static_cast<uint32_t>(i) * 2u;
                const uint32_t fOfs = 4u + 378u + static_cast<uint32_t>(i) * 2u;
                if (static_cast<int>(kOfs + 2u) > copyBytes)
                    break;

                const uint16_t rawL = readU16(packet, lOfs);
                const uint16_t rawR = readU16(packet, rOfs);
                const uint16_t key = readU16(packet, kOfs);
                const uint8_t bankChan = static_cast<uint8_t>(key & 0xFFu);
                const uint8_t hw = static_cast<uint8_t>((key >> 8) & 0xFFu);

                if (hw >= kMaxHwVoices || !m_voices[hw].active || m_voices[hw].bankChan != bankChan)
                    continue;

                const uint32_t vSel = SPU2_SD_VOICE(0u, static_cast<uint32_t>(hw));
                const uint16_t scaledL = decodeSfxGain(rawL);
                const uint16_t scaledR = decodeSfxGain(rawR);
                const uint32_t vl[2] = {vSel | SPU2_SD_VPARAM_VOLL, scaledL};
                const uint32_t vr[2] = {vSel | SPU2_SD_VPARAM_VOLR, scaledR};
                (void)::port_sdrdrv_call(0x8010, vl);
                (void)::port_sdrdrv_call(0x8010, vr);

                if (static_cast<int>(fOfs + 2u) <= copyBytes)
                {
                    const uint16_t pitchMul = readU16(packet, fOfs);
                    if (pitchMul >= 0x20u && pitchMul <= 0x800u)
                    {
                        const uint32_t p = std::clamp<uint32_t>(
                            (static_cast<uint32_t>(m_voices[hw].basePitch) * pitchMul) >> 8,
                            0x0040u, 0x3FFFu);
                        const uint32_t vp[2] = {vSel | SPU2_SD_VPARAM_PITCH, p};
                        (void)::port_sdrdrv_call(0x8010, vp);
                    }
                }
            }
        }

    private:
        SeEngine() = default;

        static inline constexpr uint32_t kEndxQueryArg = 0u | SPU2_SD_SWITCH_ENDX;

        void ensureCore0OutputEnabled() noexcept
        {
            const uint16_t mv = m_masterVol ? m_masterVol : 0x3FFFu;
            const uint32_t c0Mmix[2] = {0u | 0x0800u, 0x0FF0u};
            const uint32_t c0MvolL[2] = {0u | 0x0980u, mv};
            const uint32_t c0MvolR[2] = {0u | 0x0A80u, mv};
            const uint32_t c1Mmix[2] = {1u | 0x0800u, 0x0FFCu};
            const uint32_t c1AvolL[2] = {1u | 0x0D80u, 0x7FFFu};
            const uint32_t c1AvolR[2] = {1u | 0x0E80u, 0x7FFFu};
            const uint32_t c1MvolL[2] = {1u | 0x0980u, 0x3FFFu};
            const uint32_t c1MvolR[2] = {1u | 0x0A80u, 0x3FFFu};
            (void)::port_sdrdrv_call(0x8010, c0Mmix);
            (void)::port_sdrdrv_call(0x8010, c0MvolL);
            (void)::port_sdrdrv_call(0x8010, c0MvolR);
            (void)::port_sdrdrv_call(0x8010, c1Mmix);
            (void)::port_sdrdrv_call(0x8010, c1AvolL);
            (void)::port_sdrdrv_call(0x8010, c1AvolR);
            (void)::port_sdrdrv_call(0x8010, c1MvolL);
            (void)::port_sdrdrv_call(0x8010, c1MvolR);
        }

        uint16_t decodeSfxGain(uint16_t encoded) const noexcept
        {
            // EE IopRpc_EncodeSpuVolume uses bit 14 for negative phase; magnitude is bits 0..13 (0..0x3FFF)
            uint32_t mag = encoded & 0x3FFFu;
            mag = (mag * (m_masterVol ? m_masterVol : 0x3FFFu)) >> 14;
            return static_cast<uint16_t>(std::min<uint32_t>(mag, 0x3FFFu));
        }

        int resolveTrackNotes(uint8_t bankChan, uint8_t voiceSlot, uint8_t seqSetIdx, uint8_t trackIdx,
                              ResolvedNote *outNotes, int maxNotes) noexcept
        {
            uint32_t hdIdx = bankChan;
            if (hdIdx >= static_cast<uint32_t>(kMaxBanks) || !m_banks[hdIdx].loaded)
                hdIdx = voiceSlot;
            if (hdIdx >= static_cast<uint32_t>(kMaxBanks) || !m_banks[hdIdx].loaded)
                return 0;

            uint32_t sqIdx = bankChan;
            if (sqIdx >= static_cast<uint32_t>(kMaxSqSlots) || !m_sq[sqIdx].bound)
                sqIdx = voiceSlot;
            if (sqIdx >= static_cast<uint32_t>(kMaxSqSlots) || !m_sq[sqIdx].bound)
                return 0;

            const uint8_t *hd = static_cast<const uint8_t *>(::port_iop_ptr(m_banks[hdIdx].hdIopAddr));
            const uint8_t *sq = static_cast<const uint8_t *>(::port_iop_ptr(m_sq[sqIdx].sqIopAddr));
            if (!hd || !sq)
                return 0;

            const uint32_t sqTotalSz = readU32(sq, 0x1Cu);
            if (sqTotalSz < 0x40u || sqTotalSz > 0x100000u)
                return 0;

            const uint32_t sesqOff = readU32(sq, 0x28u);
            if (sesqOff == 0xFFFFFFFFu || sesqOff + 0x24u > sqTotalSz)
                return 0;
            const uint8_t *sesq = sq + sesqOff;
            const uint32_t maxSet = readU32(sesq, 0x0Cu);
            if (seqSetIdx > maxSet || 0x20u + (seqSetIdx + 1u) * 4u > sqTotalSz - sesqOff)
                return 0;

            const uint32_t setOff = readU32(sesq, 0x20u + static_cast<uint32_t>(seqSetIdx) * 4u);
            if (setOff == 0xFFFFFFFFu || sesqOff + setOff + 0x14u > sqTotalSz)
                return 0;
            const uint8_t *setPtr = sesq + setOff;
            const uint32_t maxTrack = readU32(setPtr, 0x00u);
            if (trackIdx > maxTrack || sesqOff + setOff + 0x10u + (trackIdx + 1u) * 4u > sqTotalSz)
                return 0;

            const int32_t trkOff = readS32(setPtr, 0x10u + static_cast<uint32_t>(trackIdx) * 4u);
            if (trkOff < 0 || sesqOff + static_cast<uint32_t>(trkOff) + 0x10u > sqTotalSz)
                return 0;
            const uint8_t *trk = sesq + trkOff;
            const uint32_t evOff = readU32(trk, 0x00u);
            const uint8_t trkVol = trk[4];
            const uint8_t trkPan = trk[5];
            const uint32_t evLen = readU32(trk, 0x08u);
            const uint32_t trkAbs = sesqOff + static_cast<uint32_t>(trkOff);
            if (evOff > sqTotalSz - trkAbs || evLen > sqTotalSz - (trkAbs + evOff))
                return 0;

            const uint32_t vagiOff = readU32(hd, 0x30u);
            const uint32_t setbOff = readU32(hd, 0x34u);
            if (vagiOff == 0xFFFFFFFFu || setbOff == 0xFFFFFFFFu)
                return 0;
            const uint8_t *vagi = hd + vagiOff;
            const uint8_t *setb = hd + setbOff;
            const uint32_t vagiMax = readU32(vagi, 0x0Cu);
            const uint32_t setbTableOff = readU32(setb, 0x18u);
            const uint8_t *setbSub = setb + setbTableOff;
            const uint32_t setbEntriesOff = readU32(setbSub, 0x00u);
            const uint16_t setbStride = readU16(setbSub, 0x04u);
            const uint8_t setbMaxEntry = setbSub[6];
            if (setbStride < 0x14u)
                return 0;

            const uint8_t *ev = trk + evOff;
            uint32_t pos = 0u;
            int found = 0;
            while (pos < evLen && found < maxNotes)
            {
                // Skip VLQ delta time
                while (pos < evLen && (ev[pos] & 0x80u) != 0u)
                    ++pos;
                if (pos < evLen)
                    ++pos;
                if (pos >= evLen)
                    break;

                const uint8_t st = ev[pos++];
                if (st == 0xFFu)
                    break;

                if ((st & 0xF0u) == 0x90u && pos + 3u <= evLen)
                {
                    const uint8_t setbId = ev[pos + 1];
                    const uint8_t vel = ev[pos + 2];
                    pos += 3u;

                    if (setbId <= setbMaxEntry)
                    {
                        const uint8_t *sbEntry = setbSub + setbEntriesOff + static_cast<uint32_t>(setbId) * setbStride;
                        const uint16_t vIdx = readU16(sbEntry, 0x00u);
                        if (vIdx <= vagiMax)
                        {
                            const uint32_t veOff = readU32(vagi, 0x10u + static_cast<uint32_t>(vIdx) * 4u);
                            if (veOff != 0xFFFFFFFFu)
                            {
                                const uint8_t *ve = vagi + veOff;
                                const uint32_t spuOff = readU32(ve, 0x00u);
                                if (spuOff != 0xFFFFFFFFu)
                                {
                                    ResolvedNote &rn = outNotes[found++];
                                    rn.vagiIdx = vIdx;
                                    rn.hdBankIdx = static_cast<uint8_t>(hdIdx);
                                    rn.vel = vel ? vel : 100u;
                                    rn.trackVol = trkVol ? trkVol : 100u;
                                    rn.pan = trkPan;
                                    rn.adsr1 = readU16(sbEntry, 0x0Eu);
                                    rn.adsr2 = readU16(sbEntry, 0x10u);
                                    rn.spuOffset = spuOff;
                                    rn.sampleRate = readU16(ve, 0x04u);
                                    rn.isLoop = (ve[6] & 0x01u) != 0u;
                                    rn.valid = true;
                                }
                            }
                        }
                    }
                }
                else
                {
                    break;
                }
            }
            return found;
        }

        int startHwVoice(uint32_t hdIdx, uint8_t bankChan, uint8_t staChan, const ResolvedNote &rn, bool voiceLoop) noexcept
        {
            if (hdIdx >= static_cast<uint32_t>(kMaxBanks) || !m_banks[hdIdx].loaded)
                return -1;

            int freeIdx = -1;
            int oldestNonLoop = -1;
            uint32_t maxAge = 0u;
            for (int v = 0; v < kMaxHwVoices; ++v)
            {
                if (!m_voices[v].active)
                {
                    freeIdx = v;
                    break;
                }
                if (!m_voices[v].looping && m_voices[v].pollAge >= maxAge)
                {
                    maxAge = m_voices[v].pollAge;
                    oldestNonLoop = v;
                }
            }
            if (freeIdx < 0)
                freeIdx = (oldestNonLoop >= 0) ? oldestNonLoop : 0;

            const uint32_t vSel = SPU2_SD_VOICE(0u, static_cast<uint32_t>(freeIdx));
            const uint32_t ssa = m_banks[hdIdx].bdSpuAddr + rn.spuOffset;
            const uint16_t pitch = static_cast<uint16_t>(std::clamp<uint32_t>(
                (static_cast<uint32_t>(rn.sampleRate ? rn.sampleRate : 22050u) << 12) / 48000u,
                0x0080u, 0x3FFFu));

            // Compute linear gain in [0..0x3FFF]
            uint32_t baseGain = (static_cast<uint32_t>(rn.trackVol) * static_cast<uint32_t>(rn.vel)) >> 1;
            baseGain = std::clamp<uint32_t>(baseGain, 0x0400u, 0x3FFFu);
            baseGain = (baseGain * (m_masterVol ? m_masterVol : 0x3FFFu)) >> 14;
            uint32_t gainL = baseGain;
            uint32_t gainR = baseGain;
            if (rn.pan < 64u)
                gainR = (baseGain * rn.pan) >> 6;
            else if (rn.pan > 64u)
                gainL = (baseGain * (127u - rn.pan)) >> 6;

            m_vmixMask |= (1u << freeIdx);
            const uint32_t vml[2] = {0u | SPU2_SD_SWITCH_VMIXL, m_vmixMask};
            const uint32_t vmr[2] = {0u | SPU2_SD_SWITCH_VMIXR, m_vmixMask};
            const uint32_t non[2] = {0u | SPU2_SD_SWITCH_NON, 0u};
            const uint32_t pmn[2] = {0u | SPU2_SD_SWITCH_PMON, 0u};
            (void)::port_sdrdrv_call(0x8030, vml);
            (void)::port_sdrdrv_call(0x8030, vmr);
            (void)::port_sdrdrv_call(0x8030, non);
            (void)::port_sdrdrv_call(0x8030, pmn);

            const uint32_t aSsa[2] = {vSel | SPU2_SD_VADDR_SSA, ssa};
            const uint32_t aPitch[2] = {vSel | SPU2_SD_VPARAM_PITCH, pitch};
            const uint32_t aAdsr1[2] = {vSel | SPU2_SD_VPARAM_ADSR1, rn.adsr1 ? rn.adsr1 : 0x80FFu};
            const uint32_t aAdsr2[2] = {vSel | SPU2_SD_VPARAM_ADSR2, rn.adsr2 ? rn.adsr2 : 0x5FC0u};
            const uint32_t aVolL[2] = {vSel | SPU2_SD_VPARAM_VOLL, gainL};
            const uint32_t aVolR[2] = {vSel | SPU2_SD_VPARAM_VOLR, gainR};
            const uint32_t aKon[2] = {0u | SPU2_SD_SWITCH_KON, (1u << freeIdx)};
            (void)::port_sdrdrv_call(0x8050, aSsa);
            (void)::port_sdrdrv_call(0x8010, aPitch);
            (void)::port_sdrdrv_call(0x8010, aAdsr1);
            (void)::port_sdrdrv_call(0x8010, aAdsr2);
            (void)::port_sdrdrv_call(0x8010, aVolL);
            (void)::port_sdrdrv_call(0x8010, aVolR);
            (void)::port_sdrdrv_call(0x8030, aKon);

            HwVoiceSlot &slot = m_voices[freeIdx];
            slot.active = true;
            slot.looping = voiceLoop;
            slot.bankChan = bankChan;
            slot.staChan = staChan;
            slot.basePitch = pitch;
            slot.defVol = static_cast<uint16_t>(baseGain);
            slot.defPan = rn.pan;
            slot.pollAge = 0u;
            slot.minPolls = 2u;
            return freeIdx;
        }

        std::mutex m_mtx;
        std::array<HdBankInfo, kMaxBanks> m_banks{};
        std::array<SqBankInfo, kMaxSqSlots> m_sq{};
        std::array<HwVoiceSlot, kMaxHwVoices> m_voices{};
        uint32_t m_vmixMask = 0u;
        uint16_t m_masterVol = 0x3FFFu;
    };
} // namespace sta_audio_se
