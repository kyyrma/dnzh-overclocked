#ifndef _FDE0_H_
#define _FDE0_H_

#include "common.h"
#include "code0/code0.h"
#include "code0/data/modelinfo.h"

typedef struct
{
    /*0x00*/ f32 unk0;
    /*0x04*/ f32 unk4;
    /*0x08*/ f32 unk8;
    /*0x0C*/ u8 unused[12];
    /*0x18*/ s16 unk18;
}_FDE0UnkStruct1;

typedef struct {
    /*0x00*/ u8 unk0;
    /*0x02*/ s16 unk2; /*count of unk4/unk8*/
    /*0x04*/ ModelInfo **model_list;
    /*0x08*/ _FDE0UnkStruct1 *unk8;
}_FDE0UnkStruct2;

void func_8000F1E0(void);
#ifdef OVERCLOCKED
void func_8000F474(s16 spritenum, f32 arg1, f32 arg2, f32 arg3);
void func_800124EC(s16);
void func_80012630(void);
void setLight1Ligth2Color(s16 r1, s16 g1, s16 b1, s16 r2, s16 g2, s16 b2);
#else
/*Skip following declaration so it defaults to s32*/
/*void setLight1Ligth2Color(s16 r1, s16 g1, s16 b1, s16 r2, s16 g2, s16 b2);*/
#endif
void computeFrustumPlanes(void);
void drawModel(ModelInfo *model);
void func_80011DA8(void);
void func_80012174(void);
void func_80012318(void);
void func_80013FFC(_FDE0UnkStruct2 *);
_FDE0UnkStruct2 *func_80014040(s16 picnum);
void func_80015DE0(s32 spritenum);

extern s32 D_800BD788;
#ifdef OVERCLOCKED
extern s16 D_8012FD86;
extern Matrix4f D_801AFDE0; /*the right hand, as func_80015DE0 leaves it*/
#endif

#endif
