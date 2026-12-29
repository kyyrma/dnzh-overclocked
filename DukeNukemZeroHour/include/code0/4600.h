#ifndef _4600_H_
#define _4600_H_

#include "common.h"
#ifdef OVERCLOCKED
#include "code0/engine.h"
#define SCAN_SECTOR_MAX (MAXSECTORS + 1)
#define SCAN_WALL_MAX   (MAXWALLS + 1)
#else
#define SCAN_SECTOR_MAX 128
#define SCAN_WALL_MAX   256
#endif

void scanSectors(s32 posx, s32 posy, s32 posz, f32 ang, s16 sectnum);
void floorUpdateZ(u16 sectnum);
void updateCeilZ(u16 sectnum);
void moveSectReset(void);
void moveSectAdd(u16 sectnum, s32 x, s32 y);
void moveSectUpdate(u16 sectnum, s16 ang, s32 x, s32 y);
void Bmemcpy(void *dst, void *src, u32 size);
void Bmemset(void *dst, u8 value, u32 size);

extern u16 gVisibleSectors[SCAN_SECTOR_MAX];
extern s32 gVisibleSectorCnt;
extern u16 gDrawCeilingList[SCAN_SECTOR_MAX];
extern s32 gDrawCeilCnt;
extern u16 gDrawFloorList[SCAN_SECTOR_MAX];
extern s32 gDrawFloorCnt;
extern u16 gDrawWallList[SCAN_WALL_MAX];
extern s32 gDrawWallCnt;

#endif
