#include <string.h>
#include <ultra64.h>
#include <PR/sched.h>

/* The US game probes expansion memory independently of the size of its cache. */
u32 osMemSize = 8 * 1024 * 1024;
s32 osTvType = OS_TV_NTSC;
OSViMode osViModeTable[OS_VI_MPAL_HPF2 + 1];

uintptr_t osVirtualToPhysical(void *address)
{
    return (uintptr_t)address;
}

s32 osAiSetFrequency(u32 hz)
{
    if (hz < AI_NTSC_MIN_FREQ || hz > AI_NTSC_MAX_FREQ)
        return -1;
    return VI_NTSC_CLOCK / ((VI_NTSC_CLOCK + hz / 2) / hz);
}

/* Both the game and libmus submit reads into host memory. No PI worker runs,
   so even the blocking waits that follow a transfer have nothing left to do. */
void osCreateMesgQueue(OSMesgQueue *queue, OSMesg *storage, s32 count)
{
    *queue = (OSMesgQueue){ .msgCount = count, .msg = storage };
}

s32 osEPiStartDma(OSPiHandle *device, OSIoMesg *request, s32 direction)
{
    if (direction != OS_READ)
        return -1;
    memcpy(request->dramAddr, (const void *)request->devAddr, request->size);
    return 0;
}

s32 osPiStartDma(OSIoMesg *request, s32 priority, s32 direction, uintptr_t source,
                 void *destination, u32 bytes, OSMesgQueue *reply)
{
    request->hdr.pri = priority;
    request->hdr.retQueue = reply;
    request->dramAddr = destination;
    request->devAddr = source;
    request->size = bytes;
    return osEPiStartDma(NULL, request, direction);
}

OSPiHandle *osCartRomInit(void)
{
    static OSPiHandle cart;
    return &cart;
}

s32 osRecvMesg(OSMesgQueue *queue, OSMesg *message, s32 flags)
{
    return 0;
}

s32 osEepromProbe(OSMesgQueue *queue) { return 0; }
s32 osEepromLongRead(OSMesgQueue *queue, u8 page, u8 *data, int bytes) { return -1; }
s32 osEepromLongWrite(OSMesgQueue *queue, u8 page, u8 *data, int bytes) { return -1; }
s32 osMotorInit(OSMesgQueue *queue, OSPfs *motor, int index) { return PFS_ERR_DEVICE; }
s32 __osMotorAccess(OSPfs *motor, s32 enabled) { return PFS_ERR_DEVICE; }

/* No Controller Pak is attached. */
s32 osPfsInitPak(OSMesgQueue *queue, OSPfs *pak, int channel) { return 0; }
s32 osPfsNumFiles(OSPfs *pak, s32 *maximum, s32 *used) { *maximum = 16; *used = 0; return 0; }
s32 osPfsFreeBlocks(OSPfs *pak, s32 *bytes) { *bytes = 128 * 1024; return 0; }
s32 osPfsFileState(OSPfs *pak, s32 file, OSPfsState *state) { return PFS_ERR_INVALID; }
s32 osPfsDeleteFile(OSPfs *pak, u16 company, u32 game, u8 *name, u8 *extension) { return PFS_ERR_INVALID; }
s32 osPfsRepairId(OSPfs *pak) { return PFS_ERR_INVALID; }
s32 osPfsReadWriteFile(OSPfs *pak, s32 file, u8 flag, int offset, int size, u8 *data) { return PFS_ERR_INVALID; }
s32 osPfsAllocateFile(OSPfs *pak, u16 company, u32 game, u8 *name, u8 *extension, int size, s32 *file)
{
    return PFS_ERR_INVALID;
}
s32 osPfsFindFile(OSPfs *pak, u16 company, u32 game, u8 *name, u8 *extension, s32 *file) { return PFS_ERR_INVALID; }

/* Hardware tasks remain in the console translation units. Simulation is driven
   by loop_frame, audio by the software mixer and retraces by the tick clock. */
void osSetEventMesg(OSEvent event, OSMesgQueue *queue, OSMesg value) {}
void osCreateScheduler(OSSched *s, void *stack, OSPri pri, u8 mode, u8 fields) {}
void osCreateThread(OSThread *t, OSId id, void (*run)(void *), void *arg, void *stack, OSPri pri) {}
void osStartThread(OSThread *t) {}
void osScAddClient(OSSched *s, OSScClient *client, OSMesgQueue *queue) {}
OSIntMask osSetIntMask(OSIntMask mask) { return OS_IM_NONE; }
void osViSetSpecialFeatures(u32 features) {}
void osViSetMode(OSViMode *mode) {}
void osViBlack(u8 black) {}
void osInvalDCache(void *address, s32 bytes) {}
void osWritebackDCacheAll(void) {}
OSTime osGetTime(void) { return 0; }
u32 osGetCount(void)
{
    static u32 count;
    return count++;
}

/* Linker symbols for the unused console boot, task and interrupt paths. */
long long rspbootTextStart[1], rspbootTextEnd[1];
long long aspMainTextStart[1], aspMainDataStart[1];
long long gspF3DEX2_NoN_fifoDataStart[1], gspF3DLX2_NoN_fifoTextStart[1];
void func_80000000(s8 *buffer, s32 bytes) {}
void osInitialize(void) {}
void osCreatePiManager(OSPri pri, OSMesgQueue *queue, OSMesg *storage, s32 count) {}
void osSetThreadPri(OSThread *t, OSPri pri) {}
OSMesgQueue *osScGetCmdQ(OSSched *s) { return NULL; }
s32 osSendMesg(OSMesgQueue *queue, OSMesg message, s32 flags) { return 0; }
s32 osAfterPreNMI(void) { return 0; }
u32 osAiGetStatus(void) { return 0; }
u32 osAiGetLength(void) { return 0; }
s32 osAiSetNextBuffer(void *buffer, u32 bytes) { return 0; }
