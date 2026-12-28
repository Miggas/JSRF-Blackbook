/* m48: a graffiti's marks laid out on the surfaces its paint was cut from, as
 * the game's are: each mark's arrow just before the wall where that mark is,
 * the point aimed at behind it, the zone it's sprayed from down to the ground;
 * the graffiti's own arrow and zone; and the line the player is turned along. */
#pragma once
#include "jgraf.h"
#include "jstage.h"

void jg_marks(JTag *t, const JStage *st);           /* for a paint of jg_cut's: not a graffiti stop */
/* mark k's arrow, in the world; 0, or -1 no such mark */
int  jg_mark_at(const JTag *t, int k, float p[3]);
