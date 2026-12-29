#ifndef _7FCE0_H_
#define _7FCE0_H_

#include "common.h"
#include "code0/data/E0640.h"
#include "code0/code0.h"

void func_8007F0E0(void);
code0UnkStruct16 *func_8007FC08(_E0640UnkStruct *, void *, s32, s32, s32);
void func_8007FCC8(void);
void func_8007FD8C(_E0640UnkStruct *, s32);
void func_8007FE04(void *unused, s32 id, void *dst);
code0UnkStruct16 *func_8007FE2C(char *, s32, s32, s32, s32, s32);
void func_8007FEDC(char *src, u8);
void func_8007FF94(char *src, u8);
void func_80080060(void);
void func_800800A8(s32);
void func_8008011C(void);
#ifdef OVERCLOCKED
void func_8007F540(s32 arg0, u8 arg1, u8 arg2, s8 arg3);
void func_8007F71C(void);
void func_8007F7E8(_E0640UnkStruct *arg0, u8 *pal, f32 x, f32 y, f32 arg4);
s32 func_800800D8(u8 *arg0, s32 arg1);
_E0640UnkStruct *getFontGlyphs(s32 font);
s8 *getFontGlyphIndex(s32 font);
s8 *getFontGlyphAdvance(s32 font);
#endif
code0UnkStruct16 *func_800802C0(char *, s32, s32, s32, s32);
void func_8008036C(void);

#endif
