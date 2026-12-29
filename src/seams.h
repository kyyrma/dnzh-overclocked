#ifndef SEAMS_H
#define SEAMS_H

#include "common.h"

/* The level's walls, floors and ceilings meet at T-junctions: one polygon's corner in the middle of another's
   edge. The GPU can fill the two sides differently and let the sky show through as dots. For each view,
   collect the visible geometry before splitting eligible edges at its corners, within the vertex budget. */

void seams_collect(Vtx *vertices, s32 count);
/* room counts vertices. The return value counts triangles. */
s32 seams_split(const Vtx *triangle, Vtx *out, s32 room);

#endif
