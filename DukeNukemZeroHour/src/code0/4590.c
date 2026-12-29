#include "common.h"
#ifdef OVERCLOCKED
#include "code0/4590.h"
#endif
#include "code0/controller.h"
#include "code0/code0.h"
#ifdef OVERCLOCKED
#include "overclocked.h"
#endif

/*.comm*/
/*8012F6FC*/ volatile u16 gButton[MAXPLAYERS];
/*8011A670*/ volatile s16 gStickX[MAXPLAYERS];
/*8013A43C*/ volatile s16 gStickY[MAXPLAYERS];

/*.text*/

/*80003990*/
void func_80003990(u8 playernum)
{
#ifdef OVERCLOCKED
    /* Live input and native demos use actions. The ROM attract demo supplies gButton. */
    gButton[playernum] = 0;
    input_tick_player(playernum);
    gStickX[playernum] = input_turn_axis(playernum);
    gStickY[playernum] = input_look_axis(playernum);
#else
    gButton[playernum] = gController[playernum].button;
    gStickX[playernum] = gController[playernum].stick_x;
    gStickY[playernum] = gController[playernum].stick_y;
#endif
}
