/* m62: where a way out's own spawns and camera go, by a stage's collision. gone: its triangles that aren't there any more, or NULL */
#pragma once
#include "jstage.h"
#include "jzones.h"

float jway_clear(const JStage *st, int (*gone)(int), const float p[3], const float d[3], float len);       /* no wall from p, at the height of a chest: how far, up to len */
void  jway_along(const JStage *st, int (*gone)(int), const float p[3], const float d[3], float len, float out[3]); /* along the ground, short of walls and drops */
/* c: the line's corners; way: how it's crossed. at: to come in at, to skate to from there, to skate off to, and its middle on the ground */
void  jway_places(const JStage *st, int (*gone)(int), const float c[12], const float way[3], float at[4][3], JZBox *cam);
