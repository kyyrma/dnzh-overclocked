#ifndef _EB300_H_
#define _EB300_H_

#include "common.h"
#include "static/mapinfo.h"
#include "code1/code1.h"

s32 random(s16 range);
f32 func_801C1024(f32);
f32 tangentf(f32 angle);
void func_801C10C8(void);
void func_801C1218(f32 xEye, f32 yEye, f32 zEye, f32 xAt, f32 yAt, f32 zAt, f32 xUp, f32 yUp, f32 zUp);
void func_801C146C(void);
void func_801C14D4(void);
void func_801C15CC(void);
void func_801C1950(void);
void func_801C2BE8(code1UnkStruct6 *);
#ifdef OVERCLOCKED
s32 chapter_picture_block(s32 chapter);
void _menuEnter(void);
void func_801C37B8(void);
void func_801C3874(void);
void _menuBack(void);
void func_801C392C(void);
void func_801C399C(void);
void func_801C39C4(void);
void func_801C3A88(s32 arg0);
void func_801C7574(void);
void func_801C8650(void);
#endif
void func_801C3370(void);
void func_801C3524(void);
void func_801C363C(u8 playernum, u16, u8);
void func_801C3E08(void);
void func_801C4B34(void);
void configInitialize(void);
void func_801C542C(void);
void func_801C63CC(void);
void func_801C6560(void);
void func_801C66D8(void);
void func_801C764C(void);
void func_801C899C(void);
void func_801C8F54(void);
#ifdef OVERCLOCKED
void func_801C936C(s32 source);
#else
void func_801C936C(void);
#endif
void func_801C97F0(void);
void func_801C97F8(void);
void func_801C9924(void);
void func_801C9B28(void);
void func_801C9B48(void);
void func_801C9D68(void);
void func_801C9E7C(void);
void func_801C9F74(void);

extern f32 D_801CA144;
extern code1UnkStruct6 D_801CB6E0;
extern code1UnkStruct6 D_801CB870;
extern code1UnkStruct6 D_801CB8F0;
#ifdef OVERCLOCKED
extern code1UnkStruct6 D_801CB0BC;
extern code1UnkStruct6 *D_801CE5A8;
extern s32 D_801CC8C0;
extern s32 D_801CC910;
extern u16 D_801CDA90;
#endif
extern MapChapter gMapChapter[MAP_NUM+1];
#ifdef OVERCLOCKED
extern code1UnkStruct6 D_801CA60C;
extern code1UnkStruct6 D_801CA670;
extern code1UnkStruct6 D_801CA7A8;
extern code1UnkStruct6 D_801CA7F0;
extern code1UnkStruct6 D_801CA838;
extern code1UnkStruct6 D_801CA880;
extern code1UnkStruct6 D_801CA970;
extern code1UnkStruct6 D_801CAA1C;
extern code1UnkStruct6 D_801CAD88;
extern code1UnkStruct6 D_801CAE78;
extern code1UnkStruct6 D_801CB48C;
extern code1UnkStruct6 D_801CB698;
extern char _mainMenuGameName[20];
void menuBindings(void);
#else
extern code1UnkStruct5 D_801CB538[9];
#endif
extern u8 *D_801CBCE8[12];

#endif
