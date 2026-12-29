#pragma once
#include <dolphin/types.h>
typedef struct DVDCommandBlock {
    void* userData;
} DVDCommandBlock;
typedef struct DVDFileInfo {
    DVDCommandBlock cb;
    u32 startAddr, length;
} DVDFileInfo;
typedef struct DVDDiskID DVDDiskID;
typedef void (*DVDCallback)(s32 result, DVDFileInfo* info);
