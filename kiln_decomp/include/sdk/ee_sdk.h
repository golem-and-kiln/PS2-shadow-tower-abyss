/* Clean-room PS2 EE SDK type declarations and public prototypes (`include/sdk/ee_sdk.h`).
 * Kept under `include/sdk/` so clean-room exports build standalone after `--export-decomp` strips `src/sce/`. */
#ifndef SDK_EE_SDK_H
#define SDK_EE_SDK_H

#include "common.h"

/* VU0 vector / matrix primitives */
typedef f32 sceVu0FVECTOR[4];
typedef s32 sceVu0IVECTOR[4];
typedef f32 sceVu0FMATRIX[4][4];

/* DMAC structs */
typedef struct SceDmaTag {
    u16 qwc;
    u8 mark;
    u8 id;
    struct SceDmaTag *next;
    u32 p[2];
} sceDmaTag;

typedef struct SceDmaChan {
    u32 chcr;
    u32 padr[3];
    void *madr;
    u32 padr2[3];
    u32 qwc;
    u32 padr3[3];
    sceDmaTag *tadr;
    u32 padr4[3];
    sceDmaTag *as0;
    u32 padr5[3];
    sceDmaTag *as1;
    u32 padr6[11];
    u32 sadr;
} sceDmaChan;

/* Graphics / GIF / GS basic handles */
typedef struct SceGifTag {
    u64 nloop_eop;
    u64 regs;
} sceGifTag;

typedef struct SceGsDBuff {
    u64 draw0[8];
    u64 draw1[8];
    u64 clear0[8];
    u64 clear1[8];
} sceGsDBuff;

/* SIF / CDVD / MC / Pad basic descriptors */
typedef struct SceSifClientData {
    u32 serve[8];
} sceSifClientData;

typedef struct SceCdRMode {
    u8 trycount;
    u8 spindlctrl;
    u8 datapattern;
    u8 pad;
} sceCdRMode;

typedef struct SceCdlFILE {
    u32 lsn;
    u32 size;
    char name[16];
    u8 date[8];
} sceCdlFILE;

/* EE Kernel */
s32 CreateThread(void *param);
s32 StartThread(s32 thid, void *arg);
s32 TerminateThread(s32 thread_id);
s32 DeleteThread(s32 thread_id);
s32 ExitThread(void);
s32 ExitDeleteThread(void);
s32 SleepThread(void);
s32 WakeupThread(s32 thid);
s32 RotateThreadReadyQueue(s32 priority);
s32 GetThreadId(void);
s32 CreateSema(void *param);
s32 DeleteSema(s32 sid);
s32 SignalSema(s32 sid);
s32 WaitSema(s32 sid);
s32 PollSema(s32 sid);
void FlushCache(s32 mode);
void SyncDCache(void *start, void *end);
s32 DIntr(void);
s32 EIntr(void);
s32 AddIntcHandler(s32 cause, s32 (*handler)(s32), s32 next);
s32 RemoveIntcHandler(s32 cause, s32 handler_id);
s32 AddDmacHandler(s32 channel, s32 (*handler)(s32), s32 next);
s32 RemoveDmacHandler(s32 channel, s32 handler_id);
s32 DisableIntc(s32 cause);
s32 EnableIntc(s32 cause);
s32 DisableDmac(s32 channel);
s32 EnableDmac(s32 channel);

/* VU0 */
void sceVu0UnitMatrix(sceVu0FMATRIX m);
void sceVu0CopyMatrix(sceVu0FMATRIX m0, const sceVu0FMATRIX m1);
void sceVu0MulMatrix(sceVu0FMATRIX m0, const sceVu0FMATRIX m1, const sceVu0FMATRIX m2);
void sceVu0TransposeMatrix(sceVu0FMATRIX m0, const sceVu0FMATRIX m1);
void sceVu0InversMatrix(sceVu0FMATRIX m0, const sceVu0FMATRIX m1);
void sceVu0RotMatrixX(sceVu0FMATRIX m0, const sceVu0FMATRIX m1, f32 rx);
void sceVu0RotMatrixY(sceVu0FMATRIX m0, const sceVu0FMATRIX m1, f32 ry);
void sceVu0RotMatrixZ(sceVu0FMATRIX m0, const sceVu0FMATRIX m1, f32 rz);
void sceVu0RotMatrix(sceVu0FMATRIX m0, const sceVu0FMATRIX m1, const sceVu0FVECTOR rot);
void sceVu0TransMatrix(sceVu0FMATRIX m0, const sceVu0FMATRIX m1, const sceVu0FVECTOR tv);
void sceVu0CameraMatrix(sceVu0FMATRIX m, const sceVu0FVECTOR p, const sceVu0FVECTOR zd, const sceVu0FVECTOR yd);
void sceVu0ViewScreenMatrix(sceVu0FMATRIX m, f32 scrz, f32 ax, f32 ay, f32 cx, f32 cy, f32 zmin, f32 zmax, f32 nearz, f32 farz);
void sceVu0NormalLightMatrix(sceVu0FMATRIX m, const sceVu0FVECTOR l0, const sceVu0FVECTOR l1, const sceVu0FVECTOR l2);
void sceVu0LightColorMatrix(sceVu0FMATRIX m, const sceVu0FVECTOR c0, const sceVu0FVECTOR c1, const sceVu0FVECTOR c2, const sceVu0FVECTOR a);
void sceVu0ApplyMatrix(sceVu0FVECTOR v0, const sceVu0FMATRIX m, const sceVu0FVECTOR v1);
void sceVu0CopyVector(sceVu0FVECTOR v0, const sceVu0FVECTOR v1);
void sceVu0CopyVectorXYZ(sceVu0FVECTOR v0, const sceVu0FVECTOR v1);
void sceVu0AddVector(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, const sceVu0FVECTOR v2);
void sceVu0SubVector(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, const sceVu0FVECTOR v2);
void sceVu0ScaleVector(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, f32 s);
void sceVu0ScaleVectorXYZ(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, f32 s);
void sceVu0InterVector(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, const sceVu0FVECTOR v2, f32 r);
void sceVu0InterVectorXYZ(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, const sceVu0FVECTOR v2, f32 r);
void sceVu0Normalize(sceVu0FVECTOR v0, const sceVu0FVECTOR v1);
f32 sceVu0InnerProduct(const sceVu0FVECTOR v0, const sceVu0FVECTOR v1);
void sceVu0OuterProduct(sceVu0FVECTOR v0, const sceVu0FVECTOR v1, const sceVu0FVECTOR v2);
void sceVu0RotTransPers(sceVu0IVECTOR v0, const sceVu0FMATRIX m, const sceVu0FVECTOR v1, s32 mode);
void sceVu0RotTransPersN(sceVu0IVECTOR *v0, const sceVu0FMATRIX m, const sceVu0FVECTOR *v1, s32 n, s32 mode);
void sceVu0FTOI0Vector(sceVu0IVECTOR v0, const sceVu0FVECTOR v1);
void sceVu0FTOI4Vector(sceVu0IVECTOR v0, const sceVu0FVECTOR v1);
void sceVu0ITOF0Vector(sceVu0FVECTOR v0, const sceVu0IVECTOR v1);
void sceVu0ITOF4Vector(sceVu0FVECTOR v0, const sceVu0IVECTOR v1);
void sceVu0ClipScreen3(const sceVu0FVECTOR v0, const sceVu0FVECTOR v1, const sceVu0FVECTOR v2);
s32 sceVu0ClipAll(const sceVu0FVECTOR minv, const sceVu0FVECTOR maxv, const sceVu0FMATRIX ms, const sceVu0FVECTOR *vm, s32 n);

/* DMA / GS */
s32 sceDmaReset(s32 mode);
sceDmaChan *sceDmaGetChan(s32 id);
void sceDmaSend(sceDmaChan *chan, void *tag);
void sceDmaSendN(sceDmaChan *chan, void *addr, s32 size);
s32 sceDmaSync(sceDmaChan *chan, s32 mode, s32 timeout);
void sceGsResetPath(void);
void sceGsResetGraph(s16 mode, s16 inter, s16 omode, s16 ffmode);
s32 sceGsSyncV(s32 mode);
s32 sceGsSyncPath(s32 mode, u16 timeout);
void sceGsSwapDBuff(sceGsDBuff *db, s32 id);
void sceGsSetDefDispEnv(void *disp, s16 psm, s16 w, s16 h, s16 dx, s16 dy);
s32 sceGsPutDispEnv(const void *disp);
void sceGsSetDefDrawEnv(void *draw, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm);
s32 sceGsPutDrawEnv(const void *draw);
void sceGsSetDefDBuff(sceGsDBuff *db, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm, s16 clear);
void sceGsSetDefClear(void *clear, s16 ztest, s16 x, s16 y, s16 w, s16 h, u8 r, u8 g, u8 b, u8 a, u32 z);
void sceGsSetDefLoadImage(void *lp, s16 dbp, s16 dbw, s16 dpsm, s16 x, s16 y, s16 w, s16 h);
void sceGsExecLoadImage(void *lp, const void *src);

/* SIF / CDVD / MC / Pad / SPU */
void sceSifInitRpc(s32 mode);
s32 sceSifBindRpc(sceSifClientData *cd, u32 sid, u32 mode);
s32 sceSifCallRpc(sceSifClientData *cd, u32 fno, u32 mode, void *send, s32 ssize, void *recv, s32 rsize, void *func, void *para);
s32 sceSifCheckStatRpc(void *cd);
void sceSifSetRpcQueue(void *queue_data, s32 thread_id);
void *sceSifRegisterRpc(void *serve_data, u32 server_id, void *rpc_func, void *recv_buf, void *cb_func, void *cb_buf, void *queue_data);
void sceSifRpcLoop(void *queue_data);
void *sceSifRemoveRpc(void *serve_data, void *queue_data);
void *sceSifRemoveRpcQueue(void *queue_data);
void *sceSifAllocIopHeap(u32 size);
s32 sceSifFreeIopHeap(void *addr);
s32 sceSifFreeIopHeapSync(void *addr);
s32 sceSifSetDma(void *dma_desc, s32 desc_count);
s32 sceSifDmaStat(s32 dma_id);
s32 sceSifLoadModule(const char *filename, s32 args, const char *argp);
s32 sceSifLoadModuleBuffer(void *iop_addr, s32 args, s32 argp);
s32 sceSifSearchModuleByName(const char *modulename);
s32 sceSifRebootIop(const char *img);
s32 sceSifSyncIop(void);
void sceSifInitIopHeap(void);
void sceSifLoadFileReset(void);
void sceFsReset(void);
void *memalign(size_t align, size_t size);
s32 sceCdInit(s32 mode);
s32 sceCdMmode(s32 media);
s32 sceCdDiskReady(s32 mode);
s32 sceCdGetError(void);
s32 sceCdBreak(void);
s32 sceCdStatus(void);
s32 sceCdSearchFile(sceCdlFILE *fp, const char *name);
s32 sceCdRead(u32 lsn, u32 sectors, void *buf, sceCdRMode *mode);
s32 sceCdSync(s32 mode);
s32 sceCdStStop(void);
s32 sceOpen(const char *filename, s32 flag);
s32 sceClose(s32 fd);
s32 sceLseek(s32 fd, s32 offset, s32 where);
s32 sceRead(s32 fd, void *buf, s32 count);
s32 sceMcInit(void);
s32 sceMcEnd(void);
s32 sceMcGetInfo(s32 port, s32 slot, s32 *type, s32 *free, s32 *format);
s32 sceMcGetSlotMax(s32 port);
s32 sceMcOpen(s32 port, s32 slot, const char *name, s32 mode);
s32 sceMcClose(s32 fd);
s32 sceMcSeek(s32 fd, s32 offset, s32 origin);
s32 sceMcRead(s32 fd, void *buff, s32 size);
s32 sceMcWrite(s32 fd, const void *buff, s32 size);
s32 sceMcGetDir(s32 port, s32 slot, const char *name, u32 mode, s32 maxent, void *table);
s32 sceMcDelete(s32 port, s32 slot, const char *name);
s32 sceMcFormat(s32 port, s32 slot);
s32 sceMcMkdir(s32 port, s32 slot, const char *name);
s32 sceMcChdir(s32 port, s32 slot, const char *name, char *pwd);
s32 sceMcFlush(s32 fd);
s32 sceMcSync(s32 mode, s32 *cmd, s32 *result);
s32 scePadInit(s32 mode);
s32 scePadInit2(s32 a, s32 b, s32 c, s32 d);
s32 scePadPortOpen(s32 port, s32 slot, void *addr);
s32 scePadRead(s32 port, s32 slot, u8 *rdata);
s32 scePadGetState(s32 port, s32 slot);
s32 scePadGetReqState(s32 port, s32 slot);
s32 scePadInfoAct(s32 port, s32 slot, s32 actno, s32 term);
s32 scePadInfoMode(s32 port, s32 slot, s32 term, s32 offs);
s32 scePadSetMainMode(s32 port, s32 slot, s32 offs, s32 lock);
s32 scePadSetActDirect(s32 port, s32 slot, const u8 *data);
s32 scePadSetActAlign(s32 port, s32 slot, const u8 *data);
s32 scePadInfoPressMode(s32 port, s32 slot);
s32 scePadEnterPressMode(s32 port, s32 slot);
s32 scePadExitPressMode(s32 port, s32 slot);
s32 sceMpegCreate(void *mpeg, void *work_buf, s32 work_size);
s32 sceMpegDelete(void *mpeg);
s32 sceMpegIsEnd(void *mpeg);
s32 sceMpegDemuxPssRing(void *mpeg, void *data, s32 size, void *ring_base, s32 ring_size);
void *sceMpegAddCallback(void *mpeg, s32 type, void *cb_func, void *cb_data);
void *sceMpegAddStrCallback(void *mpeg, s32 type, s32 sub_id, void *cb_func, void *cb_data);
s32 sceSdRemoteInit(void);
s32 sceSdRemote(s32 arg, ...);
s32 sceMpegGetPicture(void *mpeg, void *data, s32 length);
s32 Sce_Sdk_Helper_00109D50(void *mpeg);
s32 sceMpegReset(void *mpeg);
s32 sceCdStInit(u32 bufmax, u32 bankmax, u32 iop_bufaddr);
s32 sceCdStStart(u32 lsn, sceCdRMode *mode);
s32 sceCdStSeek(u32 lsn);
s32 sceCdStRead(u32 sectors, u32 *buf, u32 mode, u32 *err);

s32 sceMcUnformat(s32 port, s32 slot);
s32 sceIoctl(s32 fd, s32 cmd, void *arg);
s32 sceCdReadClock(void *clock_out);

void Sce_Sdk_Helper_001017A0(void *draw_env, s16 center_x, s16 center_y, s16 half_offset);

void sceDevVif0Reset(void);
void Sce_Sdk_Helper_00102088(void);

#endif /* SDK_EE_SDK_H */
