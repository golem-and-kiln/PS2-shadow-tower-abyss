/* Memory card async operation state machine, request dispatch, and slot status helpers. */
#ifndef STA_SAVE_MEMCARD_IO_CORE_H
#define STA_SAVE_MEMCARD_IO_CORE_H

#include "common.h"

s32 sceMcSeek(s32 fd, s32 offset, s32 origin);
s32 sceOpen(const char *filename, s32 flag);
s32 sceLseek(s32 fd, s32 offset, s32 where);
s32 sceRead(s32 fd, void *buf, s32 count);

s32 MemCard_StepWriteFile(void);
s32 MemCard_StepReadFile(void);
s32 MemCard_StepUpdateFile(void);
s32 MemCard_StepCopyHostFile(void);
s32 MemCard_StepReadRawFile(void);
s32 MemCard_StepFormat(void);
s32 MemCard_StepChdir(void);
s32 MemCard_StepMkdir(void);
s32 MemCard_StepCheckExists(void);
s32 MemCard_RequestGetDir(u32 port, u32 slot_index, const char *path, u32 mode, s32 max_entries, void *dir_table);
s32 MemCard_RequestWriteFile(u32 port, u32 slot_index, const char *path, const void *src_data, u32 data_size);
s32 MemCard_RequestReadFile(u32 port, u32 slot_index, const char *path, void *dst_data, u32 max_size);
s32 MemCard_RequestUpdateFile(u32 port, u32 slot_index, const char *path, const void *src_data, u32 data_size);
s32 MemCard_RequestCopyHostFile(u32 port, u32 slot_index, const char *dst_path, char *src_path, u32 file_size);
s32 MemCard_RequestReadRawFile(u32 port, u32 slot_index, const char *path, void *dst_data, u32 max_size);
s32 MemCard_RequestFormat(u32 port, u32 slot_index);
s32 MemCard_RequestChdir(u32 port, u32 slot_index, const char *dir_name, char *out_pwd);
s32 MemCard_RequestMkdir(u32 port, u32 slot_index, const char *dir_name);
s32 MemCard_RequestCheckExists(u32 port, u32 slot_index, const char *path);
s32 MemCard_UpdateOperation(void);
s32 MemCard_GetSlotStatus(u32 port, u32 slot_index);
s32 MemCard_InitSystem(void);
s32 MemCard_GetSlotProbeResult(u32 port, u32 slot_index);
s32 MemCard_GetSlotFreeBlocks(u32 port, u32 slot_index);
s32 MemCard_GetSlotType(u32 port, u32 slot_index);
s32 MemCard_GetDirEntryCount(void);

#define MEMCARD_OP_IDLE         0u
#define MEMCARD_OP_GET_INFO     3u
#define MEMCARD_OP_GET_DIR      4u
#define MEMCARD_OP_WRITE_FILE   5u
#define MEMCARD_OP_READ_FILE    6u
#define MEMCARD_OP_UPDATE_FILE  7u
#define MEMCARD_OP_COPY_HOST    8u
#define MEMCARD_OP_FORMAT       9u
#define MEMCARD_OP_CHDIR        10u
#define MEMCARD_OP_MKDIR        11u
#define MEMCARD_OP_READ_RAW     12u
#define MEMCARD_OP_CHECK_EXISTS 13u
#define MEMCARD_SLOT_TYPE_OFF   0x00u
#define MEMCARD_SLOT_FREE_OFF   0x20u
#define MEMCARD_SLOT_FORMAT_OFF 0x40u
#define MEMCARD_SLOT_RESULT_OFF 0x60u

s32 MemCard_ReadSlotWord(u32 table_offset, u32 port, u32 slot_index);
s32 MemCard_ProbeActiveSlot(u32 port, u32 slot_index);

#endif /* STA_SAVE_MEMCARD_IO_CORE_H */
