/* Let libc declare random(void) before the game declares its own random(s16). */
#include <stdlib.h>
#define random game_random
