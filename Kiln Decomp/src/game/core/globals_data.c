/* Canonical global variable definitions for Shadow Tower Abyss. */
#include "common.h"
#include "globals.h"
#include "game_protos.h"

const StaVec4f kUnitOriginVec4 = { 0.0f, 0.0f, 0.0f, 1.0f };

const StaMat44 kIdentityMat44 = {{
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 0.0f, 0.0f, 0.0f, 1.0f }
}};

const s16 gAreaIdTable[42] = {
    10,  11,  12,  13,  22,  33,  40,  41,  42,  43,
    50,  51,  52,  53,  60,  61,  62,  63,  64,  70,
    71,  80,  81,  82,  83,  90,  91,  92,  100, 101,
    110, 111, 112, 120, 121, 122, 123, 130, 131, 132,
    140, 150
};

static StaAreaFlagRecord sAreaFlagRecordPool[42];

s32 gAudioOutputMode = 3;
u32 gRngStatePrimary = 0x74915435u;
u32 gRngStateSecondary = 0xE8353554u;
StaAreaFlagRecord *gAreaFlagRecords = sAreaFlagRecordPool;
StaChannelRegistry gChannelRegistry;
u32 gAnimActiveSlotIndex = 0u;
StaAudioDriver *gAudioDriver = NULL;
s32 gAudioMonoEnabled = 0;
s32 gScriptStackDepth = 0;
StaResourceDirectory **gResourceDirHandle = NULL;
StaPlayerSession *gPlayerSession = NULL;
s32 gStreamSystemReady = 0;
u32 gStreamSlotIndex = 0u;

u8 *gScratchHeapBase = NULL;
u8 *gScratchHeapCursor = NULL;
u8 *gScratchHeapPrevCursor = NULL;
StaAudioBankEnvelope gAudioBankEnvelope;
StaAudioVoice gAudioVoices[16];
StaRingChannel gRingChannels[24];
u32 gScriptStack[256];
StaSceneEntity gSceneEntities[16];
StaFadeController gFadeController;
StaStreamSlot gStreamSlots[2];

u8 gEquipSystemFlags = 0u;
s32 gIopRpcThreadId = -1;
s32 gIopRpcInitialized = 0;
s32 gIopRpcServerStarted = 0;
s32 gIopRpcStreamParam = 0;
u16 gIopRpcChannelPaused = 0u;
u8 gIopRpcServerReplyBuf[256];
u8 gIopRpcServerRecvBuf[512];
u8 gIopRpcTransferBuf[512];
u8 gIopRpcServeData[80];
u8 gIopRpcQueueData[32];
StaIopRpcCallback gIopRpcCallbacks[16];
u8 gIopRpcThreadStack[8192];
StaIopRpcClient gIopRpcClient;
StaIopStreamBufferSlot gIopStreamBuffers[4];
const s16 gHudGaugeLookupTable[128] = {
    0x0000, 0x00CA, 0x0195, 0x025F, 0x032A, 0x03F4, 0x04BE, 0x0588,
    0x0652, 0x071C, 0x07E5, 0x08AE, 0x0976, 0x0A3F, 0x0B06, 0x0BCE,
    0x0C95, 0x0D5B, 0x0E21, 0x0EE6, 0x0FAB, 0x106F, 0x1133, 0x11F6,
    0x12B8, 0x1379, 0x143A, 0x14FA, 0x15B9, 0x1677, 0x1734, 0x17F1,
    0x18AC, 0x1967, 0x1A20, 0x1AD9, 0x1B90, 0x1C46, 0x1CFC, 0x1DB0,
    0x1E63, 0x1F14, 0x1FC5, 0x2074, 0x2122, 0x21CF, 0x227A, 0x2324,
    0x23CD, 0x2474, 0x251A, 0x25BF, 0x2661, 0x2703, 0x27A3, 0x2841,
    0x28DE, 0x2979, 0x2A12, 0x2AAA, 0x2B41, 0x2BD5, 0x2C68, 0x2CF9,
    0x2D88, 0x2E16, 0x2EA1, 0x2F2B, 0x2FB3, 0x3039, 0x30BE, 0x3140,
    0x31C1, 0x323F, 0x32BC, 0x3336, 0x33AF, 0x3425, 0x349A, 0x350C,
    0x357C, 0x35EA, 0x3657, 0x36C1, 0x3728, 0x378E, 0x37F2, 0x3853,
    0x38B2, 0x390F, 0x396A, 0x39C2, 0x3A18, 0x3A6C, 0x3ABE, 0x3B0D,
    0x3B5A, 0x3BA4, 0x3BED, 0x3C33, 0x3C76, 0x3CB8, 0x3CF6, 0x3D33,
    0x3D6D, 0x3DA5, 0x3DDA, 0x3E0D, 0x3E3D, 0x3E6B, 0x3E97, 0x3EC0,
    0x3EE6, 0x3F0A, 0x3F2C, 0x3F4B, 0x3F68, 0x3F82, 0x3F9A, 0x3FAF,
    0x3FC2, 0x3FD2, 0x3FE0, 0x3FEB, 0x3FF4, 0x3FFA, 0x3FFE, 0x3FFF
};

StaActorAiSession *gActorAiSession = NULL;
const StaVec2f kDefaultTrackOffsetVec2 = { 5000.0f, 0.0f };
StaVec4f gActorFocusVec4;
const StaVec4f kUnitXAxisVec4 = { 1.0f, 0.0f, 0.0f, 0.0f };
const StaVec4f kUnitYAxisVec4 = { 0.0f, 1.0f, 0.0f, 0.0f };
const StaVec4f kUnitZAxisVec4 = { 0.0f, 0.0f, 1.0f, 0.0f };
u32 gFrameCounter = 0u;
s32 gControlLockCount = 0;
const f32 kFontTexelBias = 0.062499996f;
const f32 kFontFrameMs60Hz = 16.666666f;
const f32 kFontFrameMs30Hz = 33.333332f;
StaFontAuxContext *gFontContext = NULL;
StaFontAuxDrawState *gFontDrawState = NULL;
StaFontAuxTexManager gFontTexManager;
u64 gFontTexCallbackState = 0ull;
s32 gFontTexMode[6];
const f32 gFontThirdScale = 0.3333333134651184f;
u8 *gFontWorkMemCursor = NULL;

s32 gCoreMenuTransitionCode = 0;
s32 gCoreSessionModeFlag = 0;
s32 gCoreModalLockFlag = 0;
s32 gInputLockState = 0;
s32 gCoreModalActiveFlag = 0;
s32 gCoreUiRepeatMode = 0;
u8 gSoundBankSlotLoaded[4] = { 0 };
s32 gSoundTargetAreaId = 0;
void **gSoundAreaPackNodePtr = NULL;
u8 *gSoundBufferBase = NULL;
StaSoundEmitterSlot gSoundEmitterSlots[64];
StaSoundBankSlotMap gSoundBankSlotMap = { { 0 }, { 0 } };
u8 gSoundBgmVolume = 0;
u8 gSoundMasterSeVolume = 0;
s32 gSoundBankGroupHint = 0;
u8 gSoundStereoPanEnabled = 0;
u8 gSoundFadeOutPending = 0;
u8 gSoundBgmPlayPending = 0;
u8 gSoundReloadRequested = 0;
s32 gSoundLoadedBankGroup = 0;
s32 gSoundLoadedAreaId = 0;
u8 gSoundBgmActive = 0;
s8 gSoundBgmFadeLevel = 0;
s8 gSoundBgmFadeMode = 0;
s32 gSoundPendingBgmTrackId = 0;
u8 gSoundBankStatusFlags[4] = { 0 };
s32 gSoundTransferBusy = 0;
s16 gSoundLoadActive = 0;
s16 gSoundLoadStage = 0;
StaSoundEmitterMixSlot gSoundEmitterMixSlots[63] = { 0 };
s32 gSoundStreamCursor = 0;
u8 gSoundSpatialEnabled = 1u;
StaBatchChunk *gSoundBootChunkPtr = NULL;
f32 gSoundDefaultMaxDist = 0.0f;
f32 gSoundDefaultMinDist = 0.0f;
StaSoundEmitterSlot *gSoundReservedChannel = NULL;
s32 gSoundZoneResetPending = 0;
u32 gSoundEntryTable[10240];
s8 gSoundBankAuxIds[8];
u8 gSoundStreamActive = 0u;
u32 gSoundStreamVolume = 0u;
u32 gSoundIopBankAddrs[8];
f32 gSoundListenerPos[4];
StaSoundStreamEntry gSoundStreamInfo;
StaSoundBankSlot gSoundBankSlots[4];
u32 gSoundTransferOffset = 0u;
u32 gSoundTransferChunkBytes = 0u;
u32 gSoundTransferRemaining = 0u;
u8 gSoundTransferBuffer[262144];
f32 gSoundListenerInvMatrix[4][4];
StaSoundSource3D gSoundSources3D[64];
f32 gCameraViewMatrix[4][4];
StaVec4f gWorldZeroVec4 = { 0.0f, 0.0f, 0.0f, 0.0f };
u8 gEquipGlobalActionLock = 0u;
u8 gEquipFocusTargetLock = 0u;
s32 gIopAudioCmdWeight = 1;
u8 *gIopAudioCmdCursor = NULL;
s32 gIopAudioUploadStateA = 0;
s32 gIopAudioUploadStateB = 0;
u8 gIopAudioCmdBuf[512];
StaIopStreamTransferState gIopStreamTransfer;
StaIopAudioState gIopAudioState;
u32 gIopAudioInitWord = 0u;
u32 gIopSpuAllocBase = 0u;
u32 gIopSpuAllocCursor = 0u;
u32 gIopAudioStageAddr = 0u;
u32 gIopAudioMasterVol = 0u;
u16 gIopAudioStreamReady = 0u;
u16 gIopAudioStreamActive = 0u;
StaIopDmaQueueState gIopDmaQueue;
StaSifDmaData gIopDmaDesc;
u8 *gIopBgmRingBuf = NULL;
u32 gIopBgmRingSize = 0u;
u8 *gIopBgmRingRawBuf = NULL;
s32 gIopBgmCallbackResult = 0;
s32 gIopVoiceGainLeft = 0;
s32 gIopVoiceGainRight = 0;
StaIopBgmState gIopBgmState;
StaIopSifDmaData gIopBgmSifDmaData;
u32 gIopVoiceStatusWords[16];
u32 gIopAudioStatusWords[40];
StaIopVoiceBatchPacket gIopVoiceBatchPacket;
f32 gMovieOverlaySrcRect[4] = { 0.0f, 0.0f, 640.0f, 448.0f };
f32 gMovieOverlayTexRect[4] = { 0.0f, 0.0f, 256.0f, 256.0f };
s32 gMovieAudioEnabled = 1;
s32 gMovieSceneResourceSlot = -1;
s32 gMovieActivePlayback = 0;
s32 gMovieVblankCounter = 0;
s32 gMovieFrameReadyFlag = 0;
f32 gMovieIntroOverlayAlpha = 0.0f;
f32 gMovieMenuLogoAlpha = 0.0f;
f32 gMovieMenuLogoHoldTimer = 0.0f;
s32 gMovieMenuLogoPhase = 0;
f32 gMovieEndingOverlayAlpha = 0.0f;
f32 gMovieEndingLogoAlpha = 0.0f;
f32 gMovieEndingHoldTimer = 0.0f;
s32 gMovieEndingPhase = 0;
u8 gMovieFadeColorRed = 0u;
u8 gMovieFadeColorGreen = 0u;
u8 gMovieFadeColorBlue = 0u;
u8 gMovieFadeAlphaByte = 0u;
s32 gMovieFadeDurationFrames = 0;
s32 gMovieFadeStartFrame = 0;
StaMovieFadeWork gMovieFadeWork;
StaMovieCscOutputSlot *gMovieCscOutPtr = NULL;
StaMovieCscInputSlot *gMovieCscInPtr = NULL;
s32 gMovieCscWriteIndex = 0;
s32 gMovieCscReadIndex = 0;
s32 gMovieCscSlotCount = 0;
StaMovieAudioDec gMovieAudioDec;
StaMovieVideoDec gMovieVideoDec;
s32 gMovieDmacHandlerId = 0;
s32 gMovieIntcHandlerId = 0;
u32 gMovieWorkBase = 0u;
u32 gMovieWorkCursor = 0u;
u32 gMovieWorkEnd = 0u;
void *gMovieDefaultThreadStack = NULL;
void *gMovieVideoThreadStack = NULL;
void *gMovieMpegWorkBuf = NULL;
void *gMovieAudioWorkBuf = NULL;
void *gMovieViBufData = NULL;
void *gMovieViBufTagBuf = NULL;
void *gMovieCscOutWorkBuf = NULL;
void *gMovieCscInWorkBuf = NULL;
void *gMovieTimeStampBuf = NULL;
void *gMovieReservedWorkBuf = NULL;
StaMovieReadBuf *gMovieReadBuf = NULL;
s32 gMovieVideoThreadId = 0;
s32 gMovieDefaultThreadId = 0;
StaMovieStrFile gMovieStrFile;
StaMovieVoBuf gMovieVoBuf;
s32 gMovieVolume = 0;
s16 gMovieDispPosX = 0;
s16 gMovieDispPosY = 0;
s16 gMovieDispInterlace = 0;
StaMovieOverlayQuad gMovieOverlayQuad;
s32 gMemCardLastError = 0;
StaPadManager gPadManager;
u8 gIopRpcStageBuf[512];
s32 gSoundBankLoadSlot = -1;
StaStreamArenaSummary *gSeBankArena = NULL;
s32 gStreamQueueInitialized = 0;
u8 gSpatialSoundCount = 0u;
StaStreamArenaSummary *gSoundBankArena = NULL;
u8 gSoundSystemFlags = 0u;
u8 gStreamReadBuffer[524288];
StaStreamQueueOps gStreamQueueOps;
u8 *gStreamQueueBase = NULL;
u32 gStreamQueueStride = 0u;
u32 gStreamQueueCount = 0u;
u32 gStreamQueueState = 0u;
StaStreamQueueCallback *gStreamQueueCallbacks = NULL;
u32 gStreamQueueCallbackCount = 0u;
s32 gStreamQueueActiveSlot = 0;
u8 gStreamQueueFlags = 0u;
u8 gStreamQueueSubFlags = 0u;
StaSpatialSoundSlot gSpatialSoundSlots[16];
StaSoundBankChunkRef gSoundBankChunkRefs[16];
StaSoundStreamBankSlot gSoundStreamBankSlots[16];
StaSeBankLoader gSeBankLoader;

const StaVec4f kRayProbeUpAxisVec4 = { 0.0f, 1.0f, 0.0f, 0.0f };
const u16 kRayProbeDefaultEquipCodes[4] = { 0x6400u, 0x6400u, 0x6400u, 0x6400u };
u8 gRayProbeAvoidDirMode = 1u;
u8 gRayProbeUnitCounter;
f32 gRayProbeBlendFactor;
const char kIopRpImagePath[] = "cdrom0:\\IOPRP250.IMG;1";
const StaVec4f kLightDefaultAuxVec = { 1.0f, 0.0f, 0.0f, 0.0f };
const StaVec4f kLightDefaultBaseParams = { 2.0f, 0.0f, 1.0f, 0.0f };
const StaVec4f kLightDefaultAngles[4] = { { 0.0f, -90.0f, 0.0f, 0.7f }, { 0.0f, 0.0f, 0.0f, 0.7f }, { 0.0f, 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 0.0f, -1.0f } };
const StaVec4f kLightDefaultColors[4] = { { 128.0f, 128.0f, 128.0f, 128.0f }, { 1.0f, 1.0f, 1.0f, 128.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
const StaVec4f kLightDefaultAmbient = { 1.0f, 0.0f, 0.0f, 128.0f };
StaVec4f gLightAuxParams = { 1.0f, 0.0f, 1.0f, 0.0f };
s32 gEffectSequenceCounter = 0x00532525;
u32 gIopAvailableHeapBytes = 0u;
f32 gFogViewMatrix[4][4];
StaFogState gFogState;
StaLightRig gDefaultLightRig;
StaSpatialVoiceManager gSpatialVoiceManager;
StaSpatialVoiceSlot gSpatialVoiceSlots[256];
s32 gTimer0IntcHandlerId = -1;
u32 gTimer0TotalTicks = 0u;
u32 gTimer0OverflowCount = 0u;
u32 gTimer0AuxCounter = 0u;
u8 gLzBitAvail = 0u;
u32 gLzBitBuffer = 0u;
u8 gEventTriggerStageMode = 0u;
u8 gEventTriggerCmdMode = 0u;
u32 gVramPoolStartBlock = 0u;
u32 gVramPoolSizeBlocks = 0u;
u8 gDmaZeroSprBuf[0x3000];
u16 gLzOffsetTable[1024];
static StaAreaSaveWorkBuffer sAreaSaveWorkPool; StaAreaSaveWorkBuffer *gSaveWorkBuffer = &sAreaSaveWorkPool;
static StaAreaSysSectionBuffer sAreaSysSectionPool; StaAreaSysSectionBuffer *gSaveSysSectionBuffer = &sAreaSysSectionPool;
StaAreaSoundConfig *gSoundConfig = &sAreaSysSectionPool.options;
StaBatchSummary *gZoneBatchSummary = NULL;
void *gZoneStageResource = NULL;
StaAreaEnvTable *gAreaEnvTable = NULL;
void *gZoneUnitSlots[129];
u16 gZoneUnitFreeCount = 0u;
u16 gZoneUnitFreeIndices[129];
StaLightTexPacket *gLightTexActivePacket = NULL;
u32 gLightTexVramOffset = 0u;
u32 gLightTexDrawCount = 0u;
StaLightTexSlot *gLightTexSlotHandle = NULL;
StaTriggerScriptGrid *gTriggerScriptGrid = NULL;
StaLightTexBank gLightTexBank;
StaVec4f gLightTexNormalTable[256];
void *gTriggerLowBases[16] = { 0 };
void *gTriggerMidBases[16] = { 0 };
void *gTriggerHighBases[32] = { 0 };
const StaMat44 kModelIdentityMat44 = {{
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f}
}};
const char kTexChunkTag[8] = "TTIX";
const char kTexMixTag[8] = "TXMI";
u32 gTexSubChunkTag = 0x43494454u;
void *gModelDefaultCameraCtx = NULL;
s32 gVifBlendTablesInitialized = 0;
void *gModelActiveCameraCtx = NULL;
u32 gDrawQueueUsedNodes = 0u;
StaDrawLastKey gDrawQueueLastKey = { NULL, 0 };
s32 gTexAllocDebugFlag = 0;
s16 gTexClutOverrideSlot = 0;
StaVifCommandPair gVifBlendBaseTable[40];
StaVifCommandPair gVifBlendModeTable[40][32];
StaEffectManager gEffectSlotManager;
s32 gTexParseTotalQwords = 0;
s32 gTexParseBaseQwords = 0;
s32 gTexParseClutQwords = 0;
u16 gTexParseWidth = 0u;
u16 gTexParseHeight = 0u;
u16 gTexParseClutWidth = 0u;
u16 gTexParseClutHeight = 0u;
s32 gTexParseBpp = 0;
u8 gDrawBucketActiveFlags[64];
StaDrawBucketHead gDrawBucketHeads[3266];
StaDrawQueueNode gDrawQueueNodes[16384];
StaTexBankReg gTexBankRegistry[8];
StaVramBlockNode gTexVramBlocks[256];
StaTexEntry gTexEntries[256];
StaIdxListHead gTexFreeList;
StaIdxListHead gTexActiveList;
StaIdxListHead gVramNodePoolList;
StaIdxListHead gVramPhysList;
StaIdxListHead gVramFreeList;
StaIdxListHead gVramLruList;
s32 gTexFrameUploadCount = 0;
s32 gTexFrameClutCount = 0;
s32 gTexFrameBindCount = 0;
s32 gTexFrameTotalBindCount = 0;
s32 gDrawQueueActiveFlag = 0;
s32 gDrawQueueFlushState = 0;
s32 gMemCardWriteAlignedSize = 0;
u32 gMemCardWriteOffset = 0u;
s32 gMemCardWriteChunkSize = 0;
u32 gMemCardReadOffset = 0u;
u32 gMemCardReadTotalSize = 0u;
s32 gMemCardReadChunkSize = 0;
s32 gMemCardReadAlignedSize = 0;
u32 gMemCardUpdateOffset = 0u;
s32 gMemCardUpdateChunkSize = 0;
s32 gMemCardHostFd = 0;
s32 gMemCardHostReadBytes = 0;
s32 gMemCardHostFileSize = 0;
s32 gMemCardHostCopiedBytes = 0;
u32 gMemCardRawReadOffset = 0u;
s32 gMemCardOpResult = 0;
s32 gMemCardDirEntryCount = 0;
s32 gMemCardRetryCount = 0;
const char *gMemCardPathPrimary = NULL;
char *gMemCardPathSecondary = NULL;
u32 gMemCardDataSize = 0u;
u32 gMemCardOpParam = 0u;
void *gMemCardDirTablePtr = NULL;
u8 *gMemCardReadBuffer = NULL;
const u8 *gMemCardWriteBuffer = NULL;
s32 gMemCardFileHandle = 0;
u8 gMemCardIoBuffer[1056];
StaMemCardDirEntry gMemCardDirEntry;

const s16 kWorldBoundsEffectTrackIds[16] = { 475, 475, 475, 474, 476, 478, 477, -1, 475, 475, -1, -1, -1, -1, 477, -1 };
const s16 kWorldBoundsEffectPresetA[16] = { 480, 480, 480, 481, 486, 482, 483, 485, 480, 480, -1, -1, -1, -1, 484, -1 };
const s16 kWorldBoundsEffectPresetB[8] = { 500, 501, 502, 500, 501, 502, 0, 0 };
const s16 kWorldBoundsEffectPresetC[8] = { 505, 506, 507, 505, 506, 507, 0, 0 };
const StaVec4f kWorldBoundsUnitScaleVec4 = { 1.0f, 1.0f, 1.0f, 0.0f };
u8 gWorldBoundsUpdatePhase;
u8 gWorldBoundsDebugFlags;
f32 gNoiseCachedH = -1000.0f;
f32 gNoiseNormScale = 1.0f;
s32 gNoiseCacheDirty = 1;
f32 gNoiseExponentTable[12];
f32 gNoiseGrad1[514];
f32 gNoiseGrad2[514][2];
f32 gNoiseGrad3[514][3];
s32 gNoisePerm[514];
StaInputPadState gInputPadStates[2];
StaRumbleChannel gRumbleChannels[16];
u8 gRumbleStatusFlags = 0u;
const s8 kStatusProbeAdjustTable[24][7] = {
    { 2, 6, 8, -2, -2, -8, 4 },
    { 4, 4, -8, -4, -4, 2, 4 },
    { 4, 4, -8, 4, 4, 8, 4 },
    { 4, 4, 8, -8, 6, 6, 1 },
    { 4, 4, 8, 6, -8, 6, 1 },
    { -8, 2, 8, 4, 4, -8, -1 },
    { 2, 6, 8, -4, -4, -8, -8 },
    { 6, 8, -4, -2, -2, -8, 1 },
    { 6, 8, -4, -2, -2, -8, 1 },
    { 4, 8, 2, -4, -4, -8, -2 },
    { 4, 2, -8, 6, -4, 8, -2 },
    { -4, 4, 8, -4, -4, -8, -4 },
    { 2, 6, 8, -4, -4, -8, -8 },
    { 6, 8, -4, -2, -2, -8, 1 },
    { 6, 8, -4, -2, -2, -8, 1 },
    { 4, 2, -8, -4, 6, 8, -2 },
    { 4, 8, 2, -4, -4, -8, -2 },
    { -4, 4, 8, -4, -4, -8, -4 },
    { 2, 6, 8, -8, -8, -8, -8 },
    { 6, 8, 8, -8, -8, -8, -8 },
    { 4, 8, 1, -8, -8, -8, -8 },
    { 4, 8, 1, -8, -8, -8, -8 },
    { 4, 8, 1, -8, -8, -8, -8 },
    { 4, 8, 1, -8, -8, -8, -8 }
};
f32 gGfxLetterboxInset = 0.0f;
u8 gMovieAudioStateFlags = 0u;
s16 gMovieAudioFadeStep = 0;
s16 gMovieAudioVolume = 0;
s32 gSoundEmitterAllocCursor = 0;
u32 gGfxOffscreenBaseAddr = 0u;
u32 gGfxOffscreenTexBlock = 0u;
u32 gGfxOffscreenFbBlock = 0u;
u32 gGfxOffscreenZbufByteAddr = 0u;
u32 gGfxOffscreenZbufWordAddr = 0u;
u32 gGfxOffscreenZbufBlock = 0u;
u32 gGfxOffscreenWidth = 0u;
u32 gGfxOffscreenHeight = 0u;
u8 gGfxOffscreenActive = 0u;
u8 *gSaveEnemyFlags = sAreaSaveWorkPool.enemy_flags;
StaAreaStageItemSlot *gStageItemActiveSlot = NULL;
s32 gStageItemStreamAbortFlag = 0;
StaAreaBatchContext *gStageItemStreamBatchCtx = NULL;
void *gStageItemModelArena = NULL;
StaAreaStageItemRecord *gStageItemRecordTable = NULL;
StaAreaStageItemSlot gStageItemSlotsGroupA[4];
StaAreaStageItemSlot gStageItemSlotsGroupB[16];
StaAreaStageItemSlot gStageItemSlotsGroupC[16];
StaAreaStageItemSlot gStageItemSlotsGroupD[64];
StaAreaStageItemSlot gStageItemSlotsGroupE[64];
s32 gStageItemStreamReadyFlag = 0;
StaStreamQueueSlot *gStageItemStreamSlot = NULL;
u32 gStageItemStreamSize = 0u;
u32 gStageItemStreamOffset = 0u;
StaAreaStreamChunk *gStageItemStreamChunk = NULL;
StaAreaLoadedModelEntry *gStageItemLoadedModel = NULL;
s32 gStageItemLzInitialized = 0;
StaTriggerOpHandler gTriggerOpTable2[100] = { 0 };
StaTriggerOpHandler gTriggerOpTable0[100] = { 0 };
StaTriggerOpHandler gTriggerOpTable3[100] = { 0 };
u16 gSceneSpriteHeadIndex = 0xFFFFu;
u32 gSceneSpriteCount = 0u;
StaSceneSpriteEntry *gSceneSpritePool = NULL;
StaSceneSpriteDrawEntry *gSceneSpriteDrawPool = NULL;
StaSceneSpriteLink *gSceneSpriteLinks = NULL;
StaMat44 gSceneViewProjMatrix;
StaTriggerOpHandler gTriggerOpTable1[100];
StaVec4f gSceneOffsetAccum;
StaSceneNode gSceneNodePool[256];
const char kMeshTexFxTag[8] = "TXFN";
const char kMeshAnimTag[8] = "TANI";
const f32 kMeshCullUnitScale = 1.0f;
const f32 kMeshCullMaxRange = 655500.0f;
const u8 kMeshAlphaRefTable[4] = { 0x00u, 0x10u, 0x20u, 0x40u };
void *gModelFallbackCameraCtx = NULL;
u32 gModelBlendProgAddr = 0u;
u32 gModelPoseProgAddr = 0u;
void *gMeshLightFxTarget = NULL;
StaMeshMaterialDesc gMeshFallbackMaterial;
s16 gMeshDebugSinglePrim = 0;
f32 gMeshFovScale = 0.0f;
u8 gMeshRenderFlagsPrimary = 0u;
StaMat44 gModelViewMatrix;
StaEquipItemStatEntry gEquipItemStats[9];

u32 gGfxClearQuadRgba = 0x80000000u;
f32 gMeshCullFarDist = 3000.0f;
u32 gMeshSweepSubdivCount;
u32 gGfxAltViewportFlag;
f32 gFrustumInnerY;
f32 gFrustumInnerYW;
f32 gFrustumInnerX;
f32 gFrustumInnerXW;
f32 gFrustumOuterY;
f32 gFrustumOuterYW;
f32 gFrustumOuterX;
f32 gFrustumOuterXW;
s16 gMeshDebugSingleTri;
StaMat44 gCullViewMatrixAlt;
StaMat44 gCullViewMatrixMain;
s32 gGfxLayerDepth;
u8 *gGfxLayerTop;
u8 *gGfxLayerStack[16];
u8 *gGfxLayerBase;
u16 gSceneSpriteFreeCount = 0u;
u16 gSceneSpriteModelCount = 0u;
StaModelArena gSceneSpriteModelArena;
StaSceneModeHandler gSceneModeUpdateTable[44] = { 0 };
StaSceneModeHandler gSceneModeDrawTable[44] = { 0 };
StaSceneModeHandler gSceneModePreDrawTable[44] = { 0 };
f32 gSceneFontDesignSize = 22.0f;
s32 gSceneCurrentMode = -1;
s32 gSceneGlyphQuadCount = 0;
StaBatchSummary *gSceneFontArchiveSummary = NULL;
StaSceneFontTable *gSceneFontTable = NULL;
StaSceneFontTable **gSceneFontDataHandle = NULL;
void *gSceneFontTexBank = NULL;
f32 gSceneElapsedFrames = 0.0f;
StaBatchSummary *gSceneAssetSummary = NULL;
u8 gSceneScratchPairBuf[8];
u32 gSceneOverlayMask = 0u;
f32 gScenePrimaryFadeAlpha = 0.0f;
f32 gSceneSubFadeAlpha = 0.0f;
f32 gSceneMasterFadeAlpha = 0.0f;
StaTexEntry *gSceneFontTexEntries[3] = { NULL, NULL, NULL };
u16 gSceneFontWideBuf[1024];
StaSceneGlyphQuad gSceneGlyphQuads[1024];
u32 gSceneDrawSlotA = 0u;
u32 gSceneDrawSlotB = 0u;
s32 gSceneTargetFps = 0;
StaVec4f gSceneScreenTint;
StaSceneControlState gSceneControlState;
u8 gMapGeometryFlags = 0u;
StaMapStreamLoaderState gMapStreamLoaderState;
const s16 kObjectBehaviorSubtypeTable[32] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 1, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 3, 3, 0, 0, 0, 0
};
StaObjectBehaviorOps gObjectBehaviorTable[29] = { { 0 } };
const f32 kObjectBehaviorMaxRange = 100000.0f;
u32 gMeshParseGeomCount = 0u;
u32 gMeshParseSeqCount = 0u;
u32 gMeshParseTrackCount = 0u;
u32 gMeshParseHitCount = 0u;
u32 gMeshParseBoxCount = 0u;
u32 gMeshParseAggCount = 0u;
u32 gMeshParseMxtCount = 0u;
void *gMeshParseGeomTable = NULL;
void *gMeshParseSeqTable = NULL;
void *gMeshParseTrackTable = NULL;
void *gMeshParseHitBoxTable = NULL;
void *gMeshParseAggTable = NULL;
void *gMeshParseMxtTable = NULL;
const u8 *gMeshParseGeomBase = NULL;
s32 gMeshParseInMold = 0;
s32 gSaveWorkParamB = 0;
s32 gSaveWorkParamA = 0;
s32 gSaveWorkProgress = 0;
s32 gSaveWorkSubState = 0;
s32 gSaveWorkRetryCount = 0;
s32 gSaveWorkPhase = 0;
s32 gSaveWorkOpMode = 0;
s32 gSaveWorkTargetSlot = 0;
s32 gSaveWorkResultFlags = 0;
s32 gMovieVblankPendingMask = 0;
s32 gMovieVblankFieldFlag = 0;
s32 gMovieVblankSyncRet = 0;
u8 gSaveWorkIconBuf[0x380] = { 0 };
u32 gSaveWorkTransferBuf[0xF4] = { 0 };
u8 gMovieClearGifBuffer[0x1C0] = { 0 };
u8 gMovieInitDispBuffer[0x180] = { 0 };
u8 gMovieAudioZeroBuf[0x800] = { 0 };

const char kShaderFxStamTag[8] = "STAM";
s32 gShaderFxDistCullEnabled = 1;
u16 gShaderFxAltSpriteHead = 0xFFFFu;
u16 gShaderFxFreeSpriteHead = 0xFFFFu;
u32 gShaderFxStsiTag = 0x49535453u;
u32 gShaderFxAttrTag = 0x61545452u;
u32 gShaderFxLayerTag = 0x61495450u;
u32 gShaderFxStamMeshTag = 0x4D584653u;
u32 gShaderFxSpriteProgAddr = 0u;
s32 gShaderFxActiveNodeCount = 0;
u8 gShaderFxRenderMode = 0u;
u32 gShaderFxSlotTarget = 0u;
void **gShaderFxStamBankHandle = NULL;
u32 gShaderFxLastPoseCtrl = 0u;
s32 gShaderFxPassActive = 0;
u32 gShaderFxActiveLayerId = 0u;
s32 gShaderFxPassDirty = 0;
void *gShaderFxActiveChanPtr = NULL;
void *gShaderFxModelHeapBase = NULL;
u32 gShaderFxModelHeapSize = 0u;
u32 gShaderFxEffectOffsetTable[1024];
void *gShaderFxSharedModelTable[64];
StaShaderFxPoolSummary gShaderFxBatchSummary;
f32 gActorTrigCosLut[629] = { 0.0f };
f32 gSceneOverlayBarLevels[4] = { -2.89f, -2.89f, -2.89f, -2.89f };
const f32 kSceneDefaultQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kSceneSlotQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const s32 kSceneDefaultSlotMap[8] = { -1, 0, 0, 0, 0, 0, 0, 0 };
s32 gScenePrevStepMode = -1;
f32 gSceneModeStartFrame = 0.0f;
u64 gSceneInputHoldMask = 0ULL;
s32 gSceneInputHoldFrames = 0;
f32 gSceneTransitionFadeAlpha = 0.0f;
f32 gSceneModeWaitFrames = 0.0f;
void *gSceneActiveSummary = NULL;
f32 gSceneSaveScrollAlpha = 0.0f;
s32 gSceneSaveSlotStateIds[2] = { 0, 0 };
StaSceneSaveCardCache gSceneSaveCardCaches[2];
u32 gSceneModeResetFlags[2] = { 0u, 0u };
StaSceneModeSubCounter gSceneModeSubCounter;
char gScenePromptTextBuf[1028];
s32 gScenePromptPhase = 0;
f32 gScenePromptTimer = 0.0f;
u8 gScenePromptFlags = 0u;
StaSceneTextDrawDesc gScenePromptTextDesc;
StaSceneSaveMenuState gSceneSaveMenuState;
s32 gSceneSaveTargetIndex = 0;
s32 gSceneSaveScrollMode = 0;
f32 gSceneSaveListFadeAlpha = 0.0f;
f32 gSceneSaveScrollDelay = 0.0f;
u8 gSceneSaveListFlags[16];
StaVec4f gRadialBlurOriginVec = { 0.0f, 0.0f, 0.0f, 1.0f };
const u32 gGfxVu1MicrocodePacket[3904] = { 0x10000001u, 0x00000000u, 0x01000404u, 0x20000000u };
s32 gGfxKickPending = -1;
f32 gGfxVu1Const64 = 3.141592025756836f;
f32 gGfxVu1Const68 = 3.0f;
f32 gGfxVu1Const6C = 0.03125f;
f32 gGfxVu1Const70 = 3.141592025756836f;
f32 gGfxVu1Const74 = 3.0f;
f32 gGfxVu1Const78 = 0.03125f;
f32 gGfxVu1WavePhasePrimary = 0.0f;
f32 gGfxVu1WavePhaseSecondary = 0.0f;
u32 gGfxVu1ProgUnk3C70 = 0u;
u32 gGfxVu1ProgTriPass = 0u;
u32 gGfxVu1ProgUnk2770 = 0u;
s32 gCameraWorldDirtyFlag = 0;
s8 gStageEnvTintMode = 0;
StaVec4f gGfxVu1FrameWaveBlockA = { 0 };
StaVec4f gGfxVu1FrameWaveBlockB = { 0 };
StaGfxGsQword gGfxVu1FrameGifSetupBlock[2] = { { { 0 } } };
StaGfxDisplayPair gGfxAltDisplayPair = { 0 };
StaGfxDisplayPair gGfxMainDisplayPair = { 0 };
StaMat44 gCameraInvViewMatrix = { { { 0 } } };
StaMat44 gCameraScreenMatrixAlt = { { { 0 } } };
StaMat44 gCameraScreenMatrixMain = { { { 0 } } };
StaMat44 gCameraProjectionMatrix = { { { 0 } } };
void *gGfxDmaPoolBase = NULL;
u32 gGfxDmaPoolSize = 0u;
u8 *gGfxLayerChainA = NULL;
u8 *gGfxLayerChainB = NULL;
u32 gGfxDmaHalfScratchSlots = 0u;
u8 *gGfxScratchLimit = NULL;
StaStageEnvRippleBank gStageEnvRippleBank = { 0 };
f32 gStageEnvRipplePhase = 0.0f;
StaVec4f gWorldCameraOriginVec = { 0 };
void *gPortalActiveChannelUnit = NULL;
s32 gPortalHudCompassOffsetY = 0;
StaPortalHudMarker gPortalHudMarkers[2];
u32 gStreamQueueRegisteredCallbackCount = 0u;
StaStreamQueueCallback gStreamQueueRegisteredCallbacks[8] = { NULL };
StaStreamQueueFileSlot gStreamQueueFileSlots[8] = { { 0 } };
const StaVec4f kMovieOverlayBarRectSecondary = { 40.0f, 83.0f, 52.0f, 157.0f };
const StaVec4f kMovieOverlayBarRectPrimary = { 40.0f, 180.0f, 52.0f, 254.0f };
f32 gMovieOverlayBlendSecondary = 0.0f;
f32 gMovieOverlayBlendPrimary = 0.0f;
StaRingOpsBatchSummary gMovieWorkBatchSummary = {0};
s32 gMovieOverlayOscPhase = 0;
f32 gMovieOverlayOffsetX = 0.0f;
f32 gMovieOverlayOffsetY = 0.0f;

const StaVec4f kActorMotionGravityVec = { 0.0f, 980.0f, 0.0f, 0.0f };
StaMapStreamStageSlot gStageDefaultSlot = { { 0.0f, 0.0f, 0.0f, 30000.0f }, { 0.0f, 0.0f, 0.0f, 100.0f }, { 1000.0f, 15000.0f, 0.0f, 1.0f }, 1.0f, 0.1f, { 0u, 0u } };
s32 gMapStreamLastAreaId = 0;
void *gMapStreamModelArena = NULL;
s32 gCameraChannelSlotIndex = 0;
s32 gCoreInteractLockFlag = 0;
s32 gPlayerPickupBlendStep = 0;
StaMat44 gPlayerCameraMatrix = { 0 };
StaVec4f gPlayerWallTargetPos = { 0 };
StaVec4f gPlayerWallTargetNormal = { 0 };
const u32 gPlayerStatusDurationTable[2][8] = {
    { 0x00000708u, 0x00000096u, 0x00000E10u, 0x00000708u, 0x00000A8Cu, 0x00000708u, 0x00000000u, 0x00000000u },
    { 0x00000A8Cu, 0x000001C2u, 0x00001518u, 0x00000A8Cu, 0x00000E10u, 0x00000A8Cu, 0x00000000u, 0x00000000u }
};
const char kPlayerTexNameRifle01[8] = "RIFLE01";
const char kPlayerTexNameJyo[8] = "JYO";
const char kPlayerTexNameDm09[8] = "DM_09";
const char kPlayerTexNameDm10[8] = "DM_10";
const char kPlayerTexNameTen[8] = "TEN";
StaPadToggleState gPlayerToggleStateStorage = { 0 };
StaPadToggleState *gPlayerToggleState = &gPlayerToggleStateStorage;
u8 gPlayerOverlayActiveFlag = 0x80u;
StaVec4f gPlayerHudStateVec = { 0 };
StaVec3f gPlayerOverlayOriginVec = { 0 };
s32 gSaveSlotRetryCounter = 0;
u32 gSaveSlotReadMask = 0u;
u32 gSaveSlotWriteMask = 0u;
char gSaveSlotPathBuf[64] = { 0 };
const StaVec4f kStageEnvOriginVec4 = { 0.0f, 0.0f, 0.0f, 1.0f };
u64 gGsDitherMatrix = 0ULL;
s32 gAudioSystemInitialized = 0;
s32 gAudioDriverBusy = 0;
u8 gStageEnvEffectFlags = 0u;
StaMat44 gStageEnvPrevViewMatrix = { 0 };
StaMat44 gStageLightViewMatrix = { 0 };
StaStageLightState gStageLightState = { 0 };
const f32 kHudTitleLogoQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kHudPushStartQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kHudStageBannerQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kHudRingMenuQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kHudShopRingQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kHudStorageRingQuadMatrixA[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kHudStorageRingQuadMatrixB[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
s16 gHudPushStartBlinkStep = 2;
f32 gHudPushStartAlphaA = -128.0f;
f32 gHudPushStartAlphaB = -128.0f;
const char *gHudPushStartLabel = "PUSH START";
s32 gHudCachedModeLabelId = -1;
f32 gHudTitleTimerFrames = 0.0f;
f32 gHudTitleFadeStartFrame = 0.0f;
s16 gHudPushStartPulseAlpha = 0;
s32 gHudTitleBgmStarted = 0;
f32 gHudPushStartFadeValue = 0.0f;
u8 gHudTitlePhaseState = 0u;
s16 gHudTitleLogoAlphas[4] = { 0 };
s32 gHudStageBannerAlpha = 0;
f32 gHudRingPulsePhase = 0.0f;
f32 gHudModeLabelStartTime = 0.0f;
f32 gHudRingLabelPosY = 0.0f;
f32 gHudRingLabelPosX = 0.0f;
f32 gHudRingGlowPosY = 0.0f;
f32 gHudRingGlowPosX = 0.0f;
s32 gHudGaugeRingKind = 0;
s32 gHudRingActiveSlot = 0;
u8 gSystemClockCurrBytes[8] = { 0 };
u8 gSystemClockBaseBytes[8] = { 0 };
s32 gSystemClockPausedFlag = 0;
u8 gSystemClockPlayTimeBytes[8] = { 0 };
u8 gSystemClockHwBytes[8] = { 0 };
char gHudGaugeTextScratchBuf[256] = { 0 };
StaMovieOverlayQuad gHudShopSlotOverlayQuad = { 0 };
s32 gHudGaugePrevSlotIds[6] = { 0 };
s32 gHudGaugeSlotFadeAlphas[6] = { 0 };
StaMovieOverlayQuad gHudStorageSlotOverlayQuad = { 0 };

StaAreaStageItemSlot *gWorldSectorAnimEventSlot = NULL;
StaWorldSectorSlotRegistry gWorldSectorSlotRegistry = { 0 };
f32 gPlayerClimbSfxAccumDist = 0.0f;
u32 gPlayerStatusTickIntervals[2] = { 90u, 45u };
void *gEquipOverlayItemSlot = NULL;
s32 gEquipOverlayPhase = 0;
s32 gEquipOverlayStep = 0;
StaVec4f gEquipOverlayPos = { 0 };
StaVec4f gEquipOverlayRot = { 0 };
const u32 kPlayerHitIndicatorColors[9] = {
    STA_GS_RGBA(0x40u, 0x20u, 0x00u, 0x80u),
    STA_GS_RGBA(0x32u, 0x32u, 0x00u, 0x80u),
    STA_GS_RGBA(0x32u, 0x40u, 0x00u, 0x80u),
    STA_GS_RGBA(0x00u, 0x28u, 0x00u, 0x80u),
    STA_GS_RGBA(0x00u, 0x10u, 0x32u, 0x80u),
    STA_GS_RGBA(0x10u, 0x00u, 0x2Au, 0x80u),
    STA_GS_RGBA(0x00u, 0x00u, 0x00u, 0x80u),
    STA_GS_RGBA(0x40u, 0x40u, 0x40u, 0x80u),
    STA_GS_RGBA(0x00u, 0x00u, 0x00u, 0x80u)
};
u8 gPlayerSlotOverlayAlphas[2] = { 0x40u, 0x60u };
f32 gPlayerLightFadeTimer = 0.0f;
s8 gPlayerMenuInputBlockFlag = 0;
StaVec4f gPlayerHudDirVec0 = { 0 };
StaVec4f gPlayerHudDirVec1 = { 0 };
StaVec4f gPlayerHudDirVec2 = { 0 };
StaVec4f gPlayerHudDirVec3 = { 0 };
StaVec4f gPlayerHudColor0 = { 0 };
StaVec4f gPlayerHudColor1 = { 0 };
StaVec4f gPlayerHudColor2 = { 0 };
StaVec4f gPlayerHudColor3 = { 0 };
StaVec3f gPlayerHudAmbientVec = { 0 };
f32 gPlayerHudAmbientAlpha = 0.0f;
f32 gPlayerOverlayOriginAlpha = 0.0f;
const StaRingOpsKeyframe kDialogStorageChannelKeyframes[8] = { { -3.0f, 0x0FA6u }, { -2.0f, 0x0FA5u }, { -1.0f, 0x0FA4u }, { 0.0f, 0x0FA3u }, { 1.0f, 0x0FA2u }, { 2.0f, 0x0FA1u }, { 3.0f, 0x0FA0u }, { 0.0f, 0x0000u } };
const StaRingOpsChannelTarget kDialogStorageChannelTarget = { 0, 5, 0u, kDialogStorageChannelKeyframes, 7u, -3.0f, NULL, NULL };
char *kDialogMainMenuLabels[8] = { "BUY ITEM", "SELL ITEM", "PUT ITEM", "DRAW ITEM", NULL, NULL, NULL, NULL };
const u32 kDialogMainMenuSlotIndices[4] = { 0u, 1u, 2u, 3u };
const StaRingOpsKeyframe kDialogMainMenuChannelKeyframes[8] = { { -3.0f, 0x0FA6u }, { -2.0f, 0x0FA5u }, { -1.0f, 0x0FA4u }, { 0.0f, 0x0FA3u }, { 1.0f, 0x0FA2u }, { 2.0f, 0x0FA1u }, { 3.0f, 0x0FA0u }, { 0.0f, 0x0000u } };
const StaRingOpsChannelTarget kDialogMainMenuChannelTarget = { 0, 5, 0u, kDialogMainMenuChannelKeyframes, 7u, -3.0f, NULL, NULL };
const StaVec4f kDialogIntroBackdropRect = { 0.0f, 0.0f, 639.0f, 447.0f };
const char kDialogOpeningMoviePath[] = "cdrom0:\\TARGET\\OPENING.PSS;1";
s32 *gDialogRingSlotItemIds = gDialogRingSlotItemIdsBuf;
f32 *gDialogRingSlotAngleTargets = gDialogRingSlotAngleTargetsBuf;
f32 gDialogStorageRingSlide = -2.99f;
f32 gDialogStorageMenuFade = -2.99f;
f32 gDialogStorageOverlaySlide = -2.99f;
f32 gDialogMainMenuFade = -2.99f;
s32 gDialogMemCardPromptId = -1;
f32 gDialogMemCardPromptPosY = -20.0f;
f32 gDialogMemCardWaitTimer = 30.0f;
s32 gDialogRingScrollDirection = 0;
s32 gDialogVisibleItemCount = 0;
f32 gDialogEquipListFade = 0.0f;
f32 gDialogEquipListHoldTimer = 0.0f;
s32 gDialogRingEvalMode = 0;
s32 gDialogSavedItemCount = 0;
s32 gDialogPanelMode = 0;
s32 gDialogMemCardStep = 0;
s32 gDialogMemCardSlot0Valid = 0;
s32 gDialogMemCardSlot1Valid = 0;
s32 gDialogMemCardSlot0HasSave = 0;
s32 gDialogMemCardSlot1HasSave = 0;
s32 gDialogMemCardSavedFlag = 0;
s32 gDialogMemCardUnusedFlag = 0;
s32 gDialogMemCardCursorIndex = 0;
s32 gDialogMemCardConfirmResult = 0;
s32 gDialogMemCardCancelResult = 0;
f32 gDialogIntroFrameTimer = 0.0f;
s32 gDialogRingSlotItemIdsBuf[1024] = { 0 };
f32 gDialogRingSlotAngleTargetsBuf[1024] = { 0 };
StaSceneSaveMenuState gDialogMenuOverlayState = { 0 };
s16 gDialogSelectedItemId = 0;
s16 gDialogItemQuantity = 0;
s32 gDialogPendingActionType = 0;
s32 gDialogActiveActionType = 0;
s32 gDialogActionKind = 0;
f32 gDialogInputCooldown = 0.0f;
u8 gDialogPanelFlags = 0u;
u32 gDialogNewBadgeFlags[1024] = { 0 };
s32 gDialogCursorIndex = 0;
s32 gDialogListFadeTrigger = 0;
f32 gDialogRingCooldown = 0.0f;
u8 gDialogStorageFlags = 0u;
s32 gDialogMainMenuCursor = 0;
StaSceneSaveMenuState gDialogMemCardSaveMenuState = { 0 };
s32 gDialogOpeningStateMode = 0;
s32 gDialogOpeningStageStep = 0;
u8 gDialogOpeningOverlayPhase = 0u;
u8 gDialogOpeningStatusFlags = 0u;
const f32 kEquipMenuRingStartTime = 0.0f;
const StaRingOpsKeyframe kEquipMenuRingKeyframesA[4] = { 0 };
const StaRingOpsKeyframe kEquipMenuRingKeyframesB[4] = { 0 };
const u32 kEquipMenuRingSpritesC[4] = { 0 };
const char *const kEquipMenuModeLabelsA[4] = { 0 };
const u32 kEquipMenuRingSpritesB[4] = { 0 };
const u32 kEquipMenuRingSpritesA[4] = { 0 };
const char *const kEquipMenuModeLabelsB[4] = { 0 };
const char *const kEquipMenuOptionLabels[8] = { 0 };
const char *const kEquipMenuItemStrings[24] = { 0 };
const f32 kEquipMenuQuadMatrixGauge[6] = { 0 };
const f32 kEquipMenuQuadMatrixItem[6] = { 0 };
const f32 kEquipMenuQuadMatrixSound[6] = { 0 };
const f32 kEquipMenuQuadMatrixOption[6] = { 0 };
const f32 kEquipMenuQuadMatrixCategory[6] = { 0 };
const f32 kEquipMenuQuadMatrixMain[6] = { 0 };
const u32 kEquipMenuRingSlotIdsSecondary[3] = { 0 };
const StaRingOpsChannelTarget kEquipMenuRingTargetSecondary = { 0 };
const StaRingOpsChannelTarget kEquipMenuRingTargetPrimary = { 0 };
const f32 kSaveMenuSlotQuadMatrix[6] = { 0 };
const s32 kSaveMenuSlotRemapInit[5] = { 0 };
const f32 kSaveCardQuadMatrix[6] = { 0 };
const s8 kEquipMenuSlotLabelMap[8][13] = { 0 };
const char kEquipMenuGaugeLabelLow[8] = { 0 };
const char kEquipMenuGaugeLabelHigh[8] = { 0 };
const char kSaveMenuFmtSlotNumber[16] = { 0 };
const char kSaveMenuFmtHpRatio[16] = { 0 };
const char kSaveMenuFmtMpRatio[16] = { 0 };
const char kSaveMenuPlayTimeHeader[24] = { 0 };
const char kSaveMenuFmtPlayTime[24] = { 0 };
const char kSaveMenuEmptySlotLabel[8] = { 0 };
const char kSaveMenuDashLabel[16] = { 0 };
const char kSaveCardFmtNumber[16] = { 0 };
u32 gEquipMenuRingSlotSpritesPrimary[2] = { 0 };
const char *gEquipMenuToggleLabels[2] = { 0 };
u32 gEquipMenuRingSlotIdsC[1] = { 0 };
u32 gEquipMenuRingSlotIdsA[2] = { 0 };
u32 gEquipMenuRingSlotIdsB[1] = { 0 };
s32 gEquipMenuRingScrollMode = 0;
s32 gEquipMenuRingScrollActiveA = 0;
s32 gEquipMenuRingScrollActiveB = 0;
f32 gSaveMenuScrollPos = 0.0f;
s32 gSaveCardSubModeEnabled = 0;
u8 gEquipMenuOptionLevelC = 0u;
u8 gEquipMenuSoundMode = 0u;
u8 gEquipMenuOptionMode = 0u;
u8 gEquipMenuCategoryToggle = 0u;
u8 gEquipMenuSoundLevelA = 0u;
u8 gEquipMenuSoundLevelB = 0u;
u8 gEquipMenuCategoryMode = 0u;
u8 gEquipMenuOptionToggle = 0u;
f32 gEquipMenuRingSlotAngles[4] = { 0 };
f32 gEquipMenuArrowOffsetLeft = 0.0f;
f32 gEquipMenuArrowOffsetRight = 0.0f;
s32 gEquipMenuRingCenterSlot = 0;
s32 gEquipMenuItemDimmedFlag = 0;
u8 gEquipMenuExitFlags = 0u;
StaSceneSaveMenuState gSaveMenuPromptState = { 0 };
s32 gSaveMenuSelectedSlot = 0;
s32 gSaveMenuConfirmStepA = 0;
s32 gSaveMenuWritePhase = 0;
s32 gSaveMenuScrollState = 0;
s32 gSaveMenuConfirmStepB = 0;
f32 gSaveMenuBrightness = 0.0f;
f32 gSaveMenuScrollTimer = 0.0f;
u8 gSaveMenuStatusFlags = 0u;
StaSceneSaveMenuState gSaveCardPromptState = { 0 };
s32 gSaveCardSelectedSlot = 0;
s32 gSaveCardStepState = 0;
s32 gSaveCardConfirmState = 0;
f32 gSaveCardAlphaLevel = 0.0f;
f32 gSaveCardPulsePhase = 0.0f;
u8 gSaveCardModeFlags = 0u;
u32 gSaveCardStatusFlags[2] = { 0 };
const f32 kMovieRingSpriteQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kMovieOverlaySpriteQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const u32 kHudDebugFontPalette[16] = {
    STA_GS_RGBA(0x00u, 0x00u, 0x00u, 0x80u), STA_GS_RGBA(0x10u, 0x10u, 0x10u, 0x80u),
    STA_GS_RGBA(0x20u, 0x20u, 0x20u, 0x80u), STA_GS_RGBA(0x30u, 0x30u, 0x30u, 0x80u),
    STA_GS_RGBA(0x40u, 0x40u, 0x40u, 0x80u), STA_GS_RGBA(0x50u, 0x50u, 0x50u, 0x80u),
    STA_GS_RGBA(0x60u, 0x60u, 0x60u, 0x80u), STA_GS_RGBA(0x70u, 0x70u, 0x70u, 0x80u),
    STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u), STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u),
    STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u), STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u),
    STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u), STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u),
    STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u), STA_GS_RGBA(0xFFu, 0xFFu, 0xFFu, 0x80u)
};
s32 gHudItemIconIds[12] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
const f32 kMovieCursorQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kMovieSpriteBaseMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const u32 kHudDebugFontPixels[1024] = {
    0x00000000u, 0x00000000u, 0x00F00000u, 0x00000000u, 0x00000000u, 0x000F0000u, 0x00000F00u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x0000F000u, 0x0F000F0Fu, 0x0FFF000Fu, 0x0000FF00u, 0x00000FF0u, 0x0000F000u, 0x0000F000u, 0xF00000F0u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x0FFFF0F0u, 0xF000FF00u, 0xFFF00FFFu, 0x0FF0000Fu, 0x000FFFF0u,
    0x0000F000u, 0xFFF00F0Fu, 0x00FF00FFu, 0x00F0FF00u, 0x00000F0Fu, 0x0000F000u, 0xF000F000u, 0xF000F0F0u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x0F00F0FFu, 0x0000F000u, 0x00000F00u, 0x0F0F000Fu, 0x000000F0u,
    0x0000F000u, 0x0F000000u, 0x00F0000Fu, 0x000F0000u, 0x000000F0u, 0x0000F000u, 0x0000F000u, 0xFFF00FFFu,
    0x000000FFu, 0x000FFFF0u, 0xF0000000u, 0x0F00F00Fu, 0xF000F000u, 0xFFF00FFFu, 0x0F00F00Fu, 0x000FFFF0u,
    0x0000F000u, 0x0F000000u, 0x0FF0000Fu, 0x0000F000u, 0x0000F0FFu, 0x0000F000u, 0xF000F000u, 0xF000F0F0u,
    0x00FF0000u, 0x00000000u, 0xFF000000u, 0x0F00F000u, 0xF000F000u, 0x00000000u, 0x0F00F00Fu, 0x000F0000u,
    0x00000000u, 0xFFF00000u, 0x0FFF00FFu, 0x00FF0F00u, 0xF0000F0Fu, 0x0000F000u, 0x0000F000u, 0xF00000F0u,
    0x00F00000u, 0x00000000u, 0x0FF0000Fu, 0x0F00F000u, 0xF000F000u, 0x00000000u, 0xFFFFF00Fu, 0x000F0000u,
    0x0000F000u, 0x0F000000u, 0x00F0000Fu, 0x00FF0000u, 0xF000FFF0u, 0x000F0000u, 0x00000F00u, 0x00000000u,
    0x000F0000u, 0x00000000u, 0x00F00000u, 0x0FFFF000u, 0xF000F000u, 0xFFF00FFFu, 0x0F00000Fu, 0x000FFFF0u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0xFF0000FFu,
    0x0000000Fu, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0xF00FFFF0u, 0xFFF00FFFu, 0x0FFFF00Fu, 0x00000000u, 0x00000000u, 0x00000000u, 0xF0000000u, 0x00F00F00u,
    0x0FFF00F0u, 0x000FFFF0u, 0xFFF00FFFu, 0x0FFFF00Fu, 0x000FFFF0u, 0x00F00FFFu, 0x0FFF000Fu, 0x000F0000u,
    0x000000F0u, 0x00F00F00u, 0x0F00F00Fu, 0x0000F000u, 0xF000000Fu, 0x00000000u, 0xF0000F00u, 0xF0F00F00u,
    0xF000F0FFu, 0xF0F000F0u, 0x00F0F000u, 0x0000F0F0u, 0xF00000F0u, 0x00F0F000u, 0x00F0000Fu, 0x000F0000u,
    0x000FFFF0u, 0xFFF00F00u, 0x0FFFF00Fu, 0x00000000u, 0x0F000000u, 0x0FFF0000u, 0x0000F000u, 0xF0F000F0u,
    0xF000F0F0u, 0xF00FFFF0u, 0x00F00000u, 0x0FFFF0F0u, 0xF000FFF0u, 0xFFF00000u, 0x00F0000Fu, 0x000F0000u,
    0x000F00F0u, 0x00F00F00u, 0x0F00000Fu, 0x00000000u, 0x00F00000u, 0x00000000u, 0x000F0000u, 0xF0F000F0u,
    0xFFFFF0F0u, 0xF0F000F0u, 0x00F00000u, 0x0000F0F0u, 0xF00000F0u, 0x00F0FF00u, 0x00F0000Fu, 0x000F0000u,
    0x000F00F0u, 0x00F00F00u, 0x0F00000Fu, 0x0000F000u, 0x0F00000Fu, 0x0FFF0000u, 0x0000F000u, 0x00F00000u,
    0xF000F00Fu, 0xF0F000F0u, 0x00F0F000u, 0x0000F0F0u, 0xF00000F0u, 0x00F0F000u, 0x00F0000Fu, 0x000F00F0u,
    0x000FFFF0u, 0xFFF00F00u, 0x0FFFF00Fu, 0xF0000000u, 0xF0000000u, 0x00000000u, 0x00000F00u, 0xFF0000F0u,
    0xF000F0FFu, 0x000FFFF0u, 0xFFF00FFFu, 0x0FFFF00Fu, 0x000000F0u, 0x00F0FFFFu, 0x0FFF000Fu, 0x0000FFF0u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x000F0000u, 0x00000000u,
    0xF00F00F0u, 0x00F00000u, 0xF00FF0F0u, 0xF00FFF00u, 0xFF000FFFu, 0x0FFFF00Fu, 0xF00FFF00u, 0x00F0FFFFu,
    0xF000F0F0u, 0xF0F0F0F0u, 0x00F0F000u, 0x0FFFF0F0u, 0xF000FF00u, 0xF0000000u, 0x00F0F00Fu, 0x00000000u,
    0xF000F0F0u, 0x0FF00000u, 0xF00FF0FFu, 0xF0F000F0u, 0x00F0F000u, 0xF000F0F0u, 0x00F000F0u, 0x00F000F0u,
    0xF000F0F0u, 0x00F0F0F0u, 0x0F000F0Fu, 0x0F00000Fu, 0xF0000F00u, 0x0000000Fu, 0x0000000Fu, 0x00000000u,
    0xF0000FF0u, 0xFFF00000u, 0xF0F0F0FFu, 0xF0F000F0u, 0x00F0F000u, 0xF000F0F0u, 0x00000F00u, 0x00F000F0u,
    0x0F0F00F0u, 0x00F0F0F0u, 0xF00000F0u, 0x00F00000u, 0x00000F00u, 0x000000FFu, 0x0000000Fu, 0x00000000u,
    0xF0000FF0u, 0xF0F00000u, 0xF0F0F0F0u, 0xF0F000F0u, 0xF0F00FFFu, 0x0FFFF0F0u, 0x000FF000u, 0x00F000F0u,
    0x0F0F00F0u, 0x00F0F0F0u, 0xF00000F0u, 0x000F0000u, 0x00000F00u, 0x00000FF0u, 0x0000000Fu, 0x00000000u,
    0xF000F0F0u, 0xF0F00000u, 0xFF00F0F0u, 0xF0F000F0u, 0x00F00000u, 0xF000F00Fu, 0x00F000F0u, 0x00F000F0u,
    0x00F000F0u, 0x000F0F00u, 0xF0000F0Fu, 0x0000F000u, 0x00000F00u, 0x0000FF00u, 0x0000000Fu, 0x00000000u,
    0xF00F00F0u, 0x00F00FFFu, 0xFF00F0F0u, 0xF00FFF00u, 0xFF000000u, 0xF000F0F0u, 0x000FFF00u, 0xFF0000F0u,
    0x00F0000Fu, 0xF00F0F00u, 0xF000F000u, 0x0FFFF000u, 0x0000FF00u, 0xF000F000u, 0x0000000Fu, 0x000FFFF0u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000100u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000100u, 0x00010000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000100u, 0x00000001u, 0x00000000u, 0x00000101u, 0x00000000u,
    0x00000000u, 0x00F00000u, 0x00000000u, 0x000F0000u, 0xF0000000u, 0x0000000Fu, 0x000000F0u, 0xF00000F0u,
    0x000F0000u, 0x0000F000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x000000F0u, 0x00F000FFu, 0x00000000u, 0x000F0000u, 0x0F0000FFu, 0x00FF0000u, 0x000000F0u, 0x00000000u,
    0x000F0000u, 0x0000F000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x0FFF0000u, 0x00000F00u,
    0x00000F00u, 0xFFF00F00u, 0x0FFF0000u, 0xF00FFF00u, 0xFFF00F00u, 0x0F00F00Fu, 0x0000FFF0u, 0xF00000F0u,
    0x0F0F0000u, 0xF000F000u, 0xFF000FFFu, 0x00FF0000u, 0x0000FFF0u, 0x0F000FFFu, 0x0000F00Fu, 0x0000FFF0u,
    0x00000000u, 0x00F00FFFu, 0x0000F00Fu, 0xF00F00F0u, 0x0F000FFFu, 0x0F00F000u, 0x000F00F0u, 0xF00000F0u,
    0x00FF0000u, 0xF000F000u, 0x0F00F0F0u, 0x0F00F00Fu, 0xF00F00F0u, 0xFF000F00u, 0x00FF0000u, 0x00000F00u,
    0xF0000000u, 0x00F00F00u, 0x0000F10Fu, 0xF00F00F0u, 0x0F000000u, 0x0FFF0000u, 0x000F00F0u, 0xF00000F0u,
    0x0F0F0000u, 0xF000F000u, 0x0F00F0F0u, 0x0F00F00Fu, 0xF00F00F0u, 0x0F000F00u, 0x0F000000u, 0x00000F00u,
    0xF0000000u, 0xFFF00FFFu, 0x0FFF0000u, 0x000FFF00u, 0x0F000FFFu, 0x0F00F000u, 0x000F00F0u, 0xF00000F0u,
    0x0F0F0000u, 0xF000F000u, 0x0F00F0F0u, 0x00FF000Fu, 0x0000FFF0u, 0x0F000FFFu, 0x00FFF000u, 0x0000FF00u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00FF0000u, 0x00000000u, 0x0F000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x000000F0u, 0x00000F00u, 0x00000000u, 0x00000000u,
    0x01000000u, 0x00000001u, 0x00000000u, 0x00000100u, 0xF0000000u, 0x00000100u, 0x01000F00u, 0x00000001u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x01000100u, 0x00000000u, 0x00000000u, 0x00010000u, 0x0F000000u, 0x000F0000u, 0x0000F000u, 0x00000000u,
    0x01000000u, 0x00010100u, 0x00000000u, 0x00000101u, 0x00000100u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000100u, 0xF0F000F0u, 0x0F000FFFu, 0x000F0000u, 0x0000F000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0xF00F00F0u, 0xF0F0F000u, 0x0F00F0F0u, 0x00F000F0u, 0x00F00F00u, 0x000F0000u, 0x000F0000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0xF00F00F0u, 0xF0F0F000u, 0x000F00F0u, 0x000F0F00u, 0x0F0000F0u, 0x000F0000u, 0x0000F000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x000F00F0u, 0x0F000F0Fu, 0x00F0000Fu, 0x0000F000u, 0x0F00000Fu, 0x000F0000u, 0x0000F000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x000FFF00u, 0x0F0000F0u, 0x0F00F00Fu, 0xF0000F00u, 0xF0000FFFu, 0x00000000u, 0x00000F00u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x000000F0u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u
};
s32 gHudRingBadgeSlotIdA = -2;
s32 gHudRingBadgeSlotIdB = -2;
f32 gHudDebugFontCharScale = 16.0f;
void *gMovieQuadBoundTex = (void *)(intptr_t)-1;
s32 gMovieBrightnessLimit = 128;
s32 gHudItemIconOverlayId = -1;
s32 gHudCharPortraitOverlayId = -1;
s32 gHudAreaMapOverlayId = -1;
s32 gHudResourceOverlayId = -1;
s32 gHudStreamPollPhase = 0;
const s32 *gHudRingSlotActiveTable = NULL;
const s32 *gHudRingSlotReserveTable = NULL;
const s32 *gHudRingSlotHighlightTable = NULL;
const s32 *gHudRingSlotAuxTable = NULL;
f32 gMovieOverlayBarFillWidth = 0.0f;
f32 gMovieOverlayBarAlpha = 0.0f;
s32 gHudDebugTextCharCount = 0;
s32 gHudDebugColorRunCount = 0;
StaHudDebugColorSpan *gHudDebugColorRunCursor = NULL;
s32 gMovieQuadQueueCount = 0;
void *gHudStatusArenaHandle = NULL;
f32 gMovieScrollBarFillWidth = 0.0f;
f32 gMovieCursorPulsePhase = 0.0f;
StaHudRgbaColor gHudOverlayTintColor = { 0 };
StaSoundBankChunkRef *gHudOverlayBankPtr = NULL;
u8 gHudDebugTextChars[4096] = { 0 };
StaHudDebugColorSpan gHudDebugColorSpans[128] = { 0 };
StaHudDebugTextPos gHudDebugCharCoords[4096] = { 0 };
StaHudQuadPacket gMovieQuadStagingBuf[17] = { 0 };
StaHudTexSlotLayout gHudOverlayTexSlot = { 0 };
StaSoundBankChunkRef *gHudItemIconBanks[12] = { 0 };
StaHudRgbaColor gHudItemIconColors[12] = { 0 };
StaHudTexSlotLayout gHudItemIconTexSlots[10] = { 0 };
const StaRingOpsKeyframe kShopDbRingKeyframes[8] = {
    { -3.0f, 4006u },
    { -2.0f, 4005u },
    { -1.0f, 4004u },
    { 0.0f, 4003u },
    { 1.0f, 4002u },
    { 2.0f, 4001u },
    { 3.0f, 4000u },
    { 0.0f, 0u }
};
const StaRingOpsChannelTarget kShopDbRingChannelTarget = {
    0,
    5,
    0u,
    kShopDbRingKeyframes,
    7u,
    -3.0f,
    NULL,
    NULL
};
const u32 kShopDbRingSlotIds[4] = { 0u, 1u, 2u, 0u };
const char * const kShopDbCategoryNames[4] = { "MAP", "CREATURE", "ITEM", NULL };
const char kShopMenuEmptyText[8] = "";
u8 gShopDbRingTargetModes[4] = { 0x19u, 0x1Au, 0x1Bu, 0x00u };
const char *gShopDbAreaLabelPrimary = kShopMenuEmptyText;
const char *gShopDbAreaLabelSecondary = kShopMenuEmptyText;
f32 gShopGalleryPanelPosY = -2.99f;
void *gStaffRollTexBank = NULL;
void *gStaffRollFontData = NULL;
StaRingOpsBatchChunk *gStaffRollTexChunk = NULL;
void **gStaffRollFontHandle = NULL;
s32 gShopDbCategoryIndex = 0;
StaShopTextDir **gShopDbMapTextHandle = NULL;
StaShopTextDir **gShopDbItemTextHandle = NULL;
StaShopTextDir **gShopDbCharTextHandle = NULL;
StaShopCreatureTable **gShopDbCreatureTableHandle = NULL;
StaShopAreaMapEntry **gShopDbAreaMapHandle = NULL;

s32 gMcIconBgColor[4][4] = { { 0, 0, 0, 0 }, { 8, 64, 32, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
f32 gMcIconLightDir[3][4] = { { 0.5f, 0.0f, 0.2f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
f32 gMcIconLightCol[3][4] = { { 0.250980407f, 0.501960814f, 0.392156869f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
f32 gMcIconLightAmbient[4] = { 0.062745102f, 0.062745102f, 0.062745102f, 0.0f };
const char *gMcIconFilenames[3] = { "sta_abyss.ico", "sta_abyss.ico", "sta_abyss.ico" };
StaVec4f gMenuCamTargetOffset = { 0.0f, -100.0f, -1350.0f, 1.0f };
f32 gMainLoopLightRangeA = 15000.0f;
f32 gMainLoopLightRangeB = 32000.0f;
f32 gMainLoopLightScale = 0.499999493f;
f32 gMainLoopLightUnused = 0.0f;
StaVec4f gMenuCamUpVecAlt = { 0.0f, 0.0f, 1.0f, 1.0f };
StaVec4f gMenuCamForwardVecAlt = { 0.0f, 1.0f, 0.0f, 1.0f };
StaVec4f gMenuCamLookDir = { 0.0f, 0.0f, 1.0f, 1.0f };
StaVec4f gMenuCamUpDir = { 0.0f, 1.0f, 0.0f, 1.0f };
const char gMcIconMagicHeader[8] = "PS2D";
const char gMcIconTitleSjis[32] = "\x83\x56\x83\x83\x83\x68\x83\x45\x83\x5e\x83\x8f\x81\x5b\x83\x41\x83\x72\x83\x58";
const char gTargetElfPath[20] = "\\TARGET\\STAZ.STZ";
u32 gMainHeapAllocBytes = 0x01900000u;
f32 gCameraScrZ = 450.0f;
u32 gCameraZMin = 1u;
u32 gCameraZMax = 0x000FFFF0u;
f32 gMenuCamPitchBias = 1.570796371f;
s32 gInitialSessionMode = 10;
u32 gInitialAreaId = 9999u;
s32 gShaderFxInitializedFlag = 0;
f32 gMenuCamYawOffset = 0.0f;
u8 gStagePostEffectsPassEnabled = 0u;
u8 gIconSaveDataBuffer[0x470];
StaBatchSummary gBootWorkBatchSummary;
u32 gPerfFrameTicksTotal = 0u;
u32 gPerfFrameTicksLogic = 0u;
u32 gPerfMapTicksUpdate = 0u;
u32 gPerfWorldTicksUpdate = 0u;
u32 gPerfSectorTicksUpdate = 0u;
u32 gPerfShaderFxTicksUpdate = 0u;
u32 gPerfRenderTicksTotal = 0u;
StaMat44 gMainLoopIdentityCacheMat;
f32 gMenuViewProjectionMat[4][4];
f32 gMenuCameraScreenMat[4][4];
f32 gPrimaryViewportScreenMat[4][4];
f32 gPrimaryClipMat[4][4];
f32 gPrimaryProjScreenMat[4][4];
f32 gSecondaryViewportScreenMat[4][4];
f32 gSecondaryClipMat[4][4];
s16 gMainLoopMapDrawEnable = 0;
s16 gMainLoopDebugValA = 0;
u32 gMainLoopDebugStatA = 0u;
u32 gMainLoopDebugStatB = 0u;
u32 gMainLoopDebugStatC = 0u;
u32 gMainLoopDebugStatD = 0u;
s32 gScratchUsedQwordsLastFrame = 0;
StaStageBlurOffset *gPrimaryBlurOffsetEntry = NULL;
StaStageBlurOffset *gSecondaryBlurOffsetEntry = NULL;
StaStageLensEffect *gPrimaryLensEffectEntry = NULL;
StaStageLensEffect *gSecondaryLensEffectEntry = NULL;
f32 gCameraFovHalfRadInvScale = 0.0f;
u64 gSavedDisp0DisplayReg = 0ULL;
u64 gSavedDisp1DisplayReg = 0ULL;
u64 gSavedDisp0FbReg = 0ULL;
u64 gSavedDisp1FbReg = 0ULL;
StaModelArena gMainModelArena;
void *gModelArenaActivePtr = &gMainModelArena;
StaRingOpsBatchSummary gMainWorkBatchSummary;
u8 *gMainSceneHeapBase = NULL;
u8 *gGsDmaBufferHeapBase = NULL;
u8 *gMovieWorkHeapBase = NULL;
u8 *gShaderFxHeapBase = NULL;
u8 *gWorldEntryHeapBase = NULL;
u32 gMainSceneHeapSize = 0u;
u32 gSoundBufferHeapSize = 0u;
u32 gGsDmaBufferHeapSize = 0u;
u32 gMovieWorkHeapSize = 0u;
u32 gShaderFxHeapSize = 0u;
u32 gWorldEntryHeapSize = 0u;
f32 gCameraClipMatrixSecondary[4][4];
f32 gCameraScreenMatrixSecondary[4][4];
f32 gCameraWorldClipMatrix[4][4];
f32 gCameraWorldViewProjMatrix[4][4];
f32 gCameraViewClipMatrixSecondary[4][4];
f32 gCameraScreenMatrixCopy[4][4];
const StaVec4f kZoneUnitScaleOneVec4 = { 1.0f, 1.0f, 1.0f, 1.0f };
const StaRingOpsKeyframe kZoneOpeningKeyframes[8] = { { -3.0f, 0x0FA6u }, { -2.0f, 0x0FA5u }, { -1.0f, 0x0FA4u }, { 0.0f, 0x0FA3u }, { 1.0f, 0x0FA2u }, { 2.0f, 0x0FA1u }, { 3.0f, 0x0FA0u }, { 0.0f, 0x0000u } };
const StaRingOpsChannelTarget kZoneOpeningChannelTarget = { 0, 5, 0u, kZoneOpeningKeyframes, 7u, -3.0f, NULL, NULL };
char gZoneTitleNewGameLabel[16] = "NEW GAME";
char gZoneTitleLoadGameLabel[16] = "LOAD GAME";
StaZoneUnitInitFn gZoneUnitInitCallbacks[256] = { PlayerSession_Init };
const StaVec4f kZoneHitFlashColor = { 128.0f, 128.0f, 128.0f, 1.0f };
const char kZoneOpeningAdxPath[32] = "\\TARGET\\STA_TI.ADX";
const char kZonePrologueMoviePath[32] = "cdrom0:\\TARGET\\PROLOGUE.PSS;1";
const StaVec4f kZoneStatusTintColors[4] = { { 128.0f, 0.0f, 128.0f, 100.0f }, { 0.0f, 0.0f, 0.0f, 100.0f }, { 128.0f, 128.0f, 128.0f, 100.0f }, { 128.0f, 128.0f, 0.0f, 100.0f } };
const f32 kZoneStatusBlendScales[4] = { 0.3f, 0.4f, 0.3f, 0.3f };
const s8 kZoneStciChunkTagBytes[4] = { 'S', 'T', 'C', 'I' };
const char kZoneUnitStreamFmt[20] = "chr/c%4.04dm.stm";
u32 gZoneOpeningSlotIds[2] = { 0u, 1u };
s32 gZoneActiveLoadSlot = -1;
f32 gZoneHitFlashScale = 1.0f;
s32 gZoneOpeningSaveSlot = 0;
s32 gZoneOpeningSavePhase = 0;
s32 gZoneProloguePending = 0;
s32 gZoneUnitIterCursor = 0;
f32 gZoneOpeningFrameTimer = 0.0f;
s16 gZoneOpeningFlagParam = 0;
StaZoneUnitStreamSlot gZoneUnitStreamSlots[11] = { { 0 } };
StaUnitController *gZoneCurrentUnit = NULL;
const f32 kLoadCardQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kNowLoadingQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const StaRingOpsKeyframe kPauseMainRingKeyframes[6] = { { -2.0f, 0x0FA0u }, { -1.0f, 0x0FA1u }, { 0.0f, 0x0FA2u }, { 1.0f, 0x0FA3u }, { 2.0f, 0x0FA4u }, { 0.0f, 0x0000u } };
const u32 kPauseMainSlotIds[4] = { 0u, 1u, 2u, 3u };
const StaRingOpsChannelTarget kPauseMainChannelTarget = { 0 };
const u32 kPauseSoundSlotIds[4] = { 0u, 1u, 2u, 0u };
const StaRingOpsChannelTarget kPauseSoundChannelTarget = { 0 };
const StaVec4f kPauseBackdropSrcRect = { 0.0f, 0.0f, 640.0f, 480.0f };
const StaVec4f kPauseBackdropTexRect = { 0.0f, 0.0f, 128.0f, 128.0f };
const char kLoadCardSlotLabelFormat[8] = "SLOT %d";
const char kNowLoadingLabelText[24] = "\x82\x6D\x82\x6E\x82\x76 \x82\x6B\x82\x6E\x82\x60\x82\x63\x82\x68\x82\x6D\x82\x66";
f32 gPauseMenuFadeAlpha = -1.0f;
u8 gPauseBackdropColor[4] = { 0 };
s32 gPauseMenuSubMode = 0;
StaSceneSaveMenuState gLoadSlotPromptState = { 0 };
s32 gLoadSlotStepA = 0;
s32 gLoadSlotTaskPhase = 0;
s32 gLoadSlotStepB = 0;
StaSceneSaveMenuState gLoadCardPromptState = { 0 };
s32 gLoadCardSelectedSlot = 0;
s32 gLoadCardConfirmStep = 0;
s32 gLoadCardTaskPhase = 0;
f32 gLoadCardAlphaLevel = 0.0f;
f32 gLoadCardPulsePhase = 0.0f;
u32 gLoadCardStatusFlags[2] = { 0 };
StaSceneSaveMenuState gPauseExitPromptState = { 0 };
s32 gPauseRingAnimStep = 0;
f32 gPauseMenuTimer = 0.0f;
s32 gPauseSoundSelectedSlot = 0;
s32 gPauseOptionSelectedSlot = 0;
s32 gPauseCategorySelectedSlot = 0;
const f32 kMenuStatsCompBarQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kMenuStatsCompIconQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kMenuStatsCompGaugeQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const char * const kMenuStatsStatusLabelTable[6] = { "", "", "", "", "", "" };
const f32 kMenuStatsAttrQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kMenuStatsVitalsQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const StaVec4f kMenuStatsScrollBarBounds = { 0 };
const f32 kMenuStatsSlotGridQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kMenuStatsDetailQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const char kMenuStatsFmtCount[8] = "%3d";
const char kMenuStatsDashLabel[8] = "---";
const char kMenuStatsZeroCountText[8] = "0";
const char kMenuStatsFmtCountLeft[8] = "%d";
const char kMenuStatsFmtWeight[8] = "%3.1f";
const char kMenuStatsFmtVitalHpRatio[16] = "%3d/%3d";
const char kMenuStatsFmtVitalMpRatio[16] = "%3d/%3d";
const char kMenuStatsFmtVitalDeltaNeg[8] = " %d";
const char kMenuStatsFmtVitalDeltaPos[8] = " +%d";
const char kMenuStatsFmtMaxWeight[8] = "/%3.1f";
const char kMenuStatsFmtCompDeltaNeg[8] = " %d";
const char kMenuStatsFmtCompDeltaPos[8] = " +%d";
const char kMenuStatsFmtCompDeltaZero[16] = "  0";
const StaVec4f kMenuStatsLogoJitterPrimary[9] = { { 0 } };
const StaVec4f kMenuStatsLogoJitterSecondary[9] = { { 0 } };
s32 gMenuStatsStatusFadeDir = 0;
s32 gMenuStatsActiveStatusIndex = 0;
s32 gMenuStatsDeltaHp = 0;
s32 gMenuStatsDeltaMp = 0;
f32 gMenuStatsPulseTimer = 0.0f;
f32 gMenuStatsOrbitAngle = 0.0f;
f32 gMenuStatsOrbitTarget = 0.0f;
f32 gMenuStatsOrbitPosA = 0.0f;
f32 gMenuStatsOrbitPosB = 0.0f;
f32 gMenuStatsOrbitPosC = 0.0f;
f32 gMenuStatsOrbitPosD = 0.0f;
f32 gMenuStatsCursorTargetY = 0.0f;
f32 gMenuStatsCursorTargetX = 0.0f;
f32 gMenuStatsCursorPosY = 0.0f;
f32 gMenuStatsCursorPosX = 0.0f;
char gMenuStatsTextScratch[256] = { 0 };
s32 gMenuStatsPrevPrimaryVals[16] = { 0 };
s32 gMenuStatsPrevSecondaryVals[16] = { 0 };
s32 gMenuStatsPrimaryAlphas[16] = { 0 };
s32 gMenuStatsSecondaryAlphas[16] = { 0 };
f32 gMenuStatsStatusAlphas[8] = { 0 };
StaMovieOverlayQuad gMenuStatsItemIconQuad = { 0 };
StaMovieOverlayQuad gMenuStatsOverlayQuad = { 0 };
const StaRingOpsKeyframe kPauseSoulChannelKeyframes[8] = {
    { -3.0f, 0x0FA6u },
    { -2.0f, 0x0FA5u },
    { -1.0f, 0x0FA4u },
    { 0.0f, 0x0FA3u },
    { 1.0f, 0x0FA2u },
    { 2.0f, 0x0FA1u },
    { 3.0f, 0x0FA0u },
    { 0.0f, 0x0000u }
};
const StaRingOpsChannelTarget kPauseSoulChannelTarget = { 0, 5, 0u, kPauseSoulChannelKeyframes, 7u, -3.0f, NULL, NULL };
const f32 kPausePodQuadTransform[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const f32 kPauseSoulQuadTransform[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const StaVec4f kPauseSoulBackdropSrcRect = { 0.0f, 0.0f, 640.0f, 480.0f };
const StaVec4f kPauseSoulBackdropTexRect = { 0.0f, 0.0f, 640.0f, 480.0f };
char *kPauseQuickMenuLabels[6] = { "ITEM", "EQUIPMENT", "DATABOOK", "LOAD GAME", "OPTION", NULL };
const u32 kPauseQuickMenuSlotIds[5] = { 0u, 1u, 2u, 3u, 4u };
const StaRingOpsKeyframe kPauseQuickChannelKeyframes[8] = {
    { -3.0f, 0x0FA6u },
    { -2.0f, 0x0FA5u },
    { -1.0f, 0x0FA4u },
    { 0.0f, 0x0FA3u },
    { 1.0f, 0x0FA2u },
    { 2.0f, 0x0FA1u },
    { 3.0f, 0x0FA0u },
    { 0.0f, 0x0000u }
};
const StaRingOpsChannelTarget kPauseQuickChannelTarget = { 0, 5, 0u, kPauseQuickChannelKeyframes, 7u, -3.0f, NULL, NULL };
const f32 kPauseQuitQuadTransform[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const StaVec4f kPauseDialogBackdropSrcRect = { 0.0f, 0.0f, 640.0f, 448.0f };
const StaVec4f kPauseDialogBackdropTexRect = { 0.0f, 0.0f, 128.0f, 128.0f };
const u16 kPauseEquipSlotOrder[7] = { 2u, 3u, 6u, 5u, 4u, 1u, 0u };
const char kPauseFmtPlusInt[] = "+%d";
const char kPauseFmtDurabilityPct[] = "%3d";
const char kPauseFmtPlusLevel[] = "(+%d)";
const char kPauseFmtWeightTenths[] = "%3.1f";
const char kPauseBannerTitleText[] = "\x82\x6F\x82\x60\x82\x74\x82\x72\x82\x64";
const char kPauseQuitPromptTitleText[] = "\x82\x66\x82\x60\x82\x6C\x82\x64\x81\x40\x82\x6E\x82\x75\x82\x64\x82\x71";
const char kPauseGameOverAdxPath[] = "\\TARGET\\STA_GO.ADX";
const char kPauseFmtInt[] = "%d";
const char kPauseFmtTildeInt[] = "\x81\x7E %d";
const char kPauseFmtCurrencyInt[] = "\x82\x62 %d";
s32 *gPauseSoulSlotItemIds = gDialogRingSlotItemIdsBuf;
f32 *gPauseSoulSlotAngles = gDialogRingSlotAngleTargetsBuf;
f32 gPauseSoulSlideOffset = -2.99f;
f32 gPauseSoulPanelPosX = -300.0f;
f32 gPauseQuickSlideOffset = -2.99f;
s32 gPauseSoulAttrCursor = 0;
s32 gPauseSoulDrawScratchFlag = 0;
s32 gPauseSoulPanelStage = 0;
s32 gPauseSoulRemainingPoints = 0;
s32 gPauseSoulMaxPoints = 0;
s32 gPauseSoulRingEvalMode = 0;
s32 gPauseSoulItemCount = 0;
s32 gPauseSoulRepeatTimer = 0;
s32 gPauseSoulBackdropAlpha = 0;
s32 gPauseQuickExitFlag = 0;
s32 gPauseQuickMenuPhase = 0;
s32 gPauseQuitCursorIndex = 0;
s32 gPauseQuitPromptStep = 0;
s32 gPauseQuitFadeInCounter = 0;
s32 gPauseQuitPromptAlpha = 0;
f32 gPauseQuitPulsePhase = 0.0f;
char gPauseOverlayTextBuf[256] = { 0 };
StaMovieOverlayQuad gPauseOverlayIconQuad = { 0 };
s32 gPauseSoulItemCursor = 0;
s32 gPauseSoulPendingTransition = 0;
f32 gPauseSoulTransitionDelay = 0.0f;
u8 gPauseSoulInputFlags = 0u;
u16 gPauseSoulStatBonuses[8] = { 0 };
f32 gPauseQuickChannelOffsets[6] = { 0 };
s32 gPauseQuickMenuCursor = 0;
f32 gPauseQuickMenuCooldown = 0.0f;
s32 gPauseDialogBackdropAlpha = 0;
const StaRingOpsKeyframe kShopCharRingKeyframes[8] = {
    { -3.0f, 0x0FA6u },
    { -2.0f, 0x0FA5u },
    { -1.0f, 0x0FA4u },
    { 0.0f, 0x0FA3u },
    { 1.0f, 0x0FA2u },
    { 2.0f, 0x0FA1u },
    { 3.0f, 0x0FA0u },
    { 0.0f, 0u }
};
const StaRingOpsChannelTarget kShopCharRingChannelTarget = {
    0,
    5,
    0u,
    kShopCharRingKeyframes,
    7u,
    -3.0f,
    NULL,
    NULL
};
const f32 kShopCharSlotQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const StaRingOpsKeyframe kShopItemRingKeyframes[8] = {
    { -3.0f, 0x0FA6u },
    { -2.0f, 0x0FA5u },
    { -1.0f, 0x0FA4u },
    { 0.0f, 0x0FA3u },
    { 1.0f, 0x0FA2u },
    { 2.0f, 0x0FA1u },
    { 3.0f, 0x0FA0u },
    { 0.0f, 0u }
};
const StaRingOpsChannelTarget kShopItemRingChannelTarget = {
    0,
    5,
    0u,
    kShopItemRingKeyframes,
    7u,
    -3.0f,
    NULL,
    NULL
};
const f32 kShopItemSlotQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
f32 *gShopDbRingSlotAngleTargets = gDialogRingSlotAngleTargetsBuf;
f32 gShopCharPanelPosY = -2.99f;
s32 gShopItemRingChannelId = 6;
s32 *gShopItemRingSlotIds = gDialogRingSlotItemIdsBuf;
f32 gShopItemPanelPosY = -2.99f;
void *gShopDbArchiveSummary = NULL;
s16 **gShopDbItemSortTableHandle = NULL;
s16 *gShopDbItemSortTable = NULL;
StaShopItemMenuGroup **gShopDbItemMenuTableHandle = NULL;
StaShopItemMenuGroup *gShopDbItemMenuTable = NULL;
s32 gShopCharDiscoveryPct = 0;
s32 gShopCharSelectedHp = 0;
s32 gShopCharRingSlotCount = 0;
s32 gShopItemDiscoveryPct = 0;
s32 gShopItemFilterKind = 0;
s32 gShopItemRingSlotCount = 0;
f32 gShopItemStatSlidePosY = 0.0f;
f32 gShopItemStatHoldTimer = 0.0f;
s32 gShopCharSlotIds[128] = { 0 };
StaMovieOverlayQuad gShopCharOverlayQuad = { 0 };
s32 gShopCharRingCursor = 0;
StaMovieOverlayQuad gShopItemOverlayQuad = { 0 };
s32 gShopItemRingCursor = 0;
s32 gShopItemFilterActive = 0;
s32 gShopItemFilterMode = 0;
f32 gShopItemInputCooldown = 0.0f;
f32 gShopItemOverlayAlpha = 0.0f;
u8 gShopItemSubFlags = 0u;
const StaRingOpsChannelTarget kStatusAreaRingTarget = { 0 };
const f32 kStatusAreaQuadMatrix[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
const StaRingOpsChannelTarget kStatusEquipRingTarget = { 0 };
f32 gStatusPrimaryAlpha = 0.0f;
f32 gStatusPrimaryFadeTimer = 0.0f;
u8 gStatusPrimaryFadeFlags = 0u;
f32 gStatusSecondaryAlpha = 0.0f;
f32 gStatusSecondaryFadeTimer = 0.0f;
u8 gStatusSecondaryFadeFlags = 0u;
const char kStatusFmtClearedCount[8] = "%d ";
const char kStatusLabelCleared[16] = "@@Cleared";
const char kStatusLabelDash[16] = "--- ";
const char kStatusFmtPctLow[8] = "%3d ";
const char kStatusFmtPctHigh[8] = "%3d ";
const char kStatusLabelMaxCleared[16] = "@Max Cleared";
const char kStatusFmtMaxPctLow[8] = "%3d ";
const char kStatusFmtMaxPctHigh[8] = "%3d ";
const char kStatusFmtAreaRingName[8] = "  %s";
const char kStatusLabelHpPrefix[8] = "HP";
const char kStatusFmtVitalSlash[8] = "%4d/";
const char kStatusFmtVitalValue[8] = "%4d";
const char kStatusLabelMpPrefix[16] = "MP";
f32 gStatusAreaSlidePos = 0.0f;
s32 gStatusActiveRingChannel = 0;
s32 *gStatusItemIdList = NULL;
f32 *gStatusItemAngleList = NULL;
f32 gStatusRingAlphaX = 0.0f;
f32 gStatusPanelSlideY = 0.0f;
f32 gStatusOverviewSlidePos = 0.0f;
s32 gStatusCachedEquippedId = 0;
u32 gStatusCachedToggleBit = 0u;
s32 gStatusClearedAreaCount = 0;
s32 gStatusAreaTotalCount = 0;
s32 gStatusRingEvalMode = 0;
s32 gStatusRingScrollStep = 0;
s32 gStatusItemListCount = 0;
f32 gStatusCompareFadeAlpha = 0.0f;
f32 gStatusCompareHoldTimer = 0.0f;
s32 gStatusMenuActiveFlag = 0;
f32 gStatusHpBarRatio = 0.0f;
f32 gStatusMpBarRatio = 0.0f;
s32 gStatusScreenOpenFlag = 0;
f32 gStatusLowDurabilityTimer = 0.0f;
s32 gStatusCurrentHp = 0;
s32 gStatusCurrentMp = 0;
s32 gStatusAreaIdList[200] = { 0 };
char gStatusAreaDisplayName[256] = { 0 };
StaHudSpriteDesc gStatusAreaQuadDesc = { 0 };
s32 gStatusAreaCursor = 0;
f32 gStatusAreaRepeatTimer = 0.0f;
s32 gStatusFilterFlags[1024] = { 0 };
s32 gStatusRingCursor = 0;
s32 gStatusRingScrollActive = 0;
s32 gStatusPendingRingChannel = 0;
f32 gStatusScrollHoldTimer = 0.0f;
u32 gStatusRingModeFlags = 0u;
StaStatusEquipSlotEntry gStatusEquipEntriesA[64] = { { 0 } };
StaStatusEquipSlotEntry gStatusEquipEntriesB[64] = { { 0 } };
StaStatusHudBadgeSlot gStatusHudBadgeSlots[7] = { { 0 } };
