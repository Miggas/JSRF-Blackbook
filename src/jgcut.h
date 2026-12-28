/* m47: a graffiti's paint cut again from the stage's own surfaces, as the
 * game's were: what it is laid over, seen from the front, within its size;
 * so it goes round corners and curves, and stops where the wall does. */
#pragma once
#include "jgraf.h"
#include "jstage.h"

#define JG_OFF 0.45f        /* the game's paint is this far in front of the surfaces it's on, toward the way it faces */

/* t's size, in its matrix's space: x from -w to w, y from 0 to h. 0, or -1 one that isn't cut: a graffiti stop */
int  jg_size(const JTag *t, float *w, float *h);
/* t's paint cut where its matrix puts it, from what is round the surface that it's on at s. The part of its size that
 * found a surface, 0 to 1; -1 when it can't (no surface, too many pieces, no memory): then t is as it was */
float jg_cut(JTag *t, const JStage *st, const JGSpot *s);
