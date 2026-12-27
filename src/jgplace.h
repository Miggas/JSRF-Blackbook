/* m46: a graffiti moved: laid on another surface, turned and slid on the one
 * it's on. All of it goes together, as a stiff thing: its paint (the matrix in
 * the .dat), where it can be sprayed from, its arrow, its marks and their
 * cameras. Its paint keeps the shape it was cut to, so one that goes round a
 * corner or a curve only fits another just like it: jg_lies tells. */
#pragma once
#include "jgraf.h"
#include "jstage.h"

#define JG_OFF 0.45f        /* the game's paint is this far in front of the surface it's on (all of Stg11's) */

typedef struct {
    float at[3];            /* the middle of its paint */
    float n[3];             /* the way it faces */
    float up[3];            /* its top, on the surface */
} JGSpot;

int  jg_spot(const JGraf *g, int tag, JGSpot *s);   /* where it is: 0, or -1 its paint wasn't read */
/* the spot for `from` on a surface at a point, facing n: upright on a wall, its top away from the viewer (looking
 * along `fwd`) on a floor or ceiling; as it was turned, on a surface as steep as its own. Turned `deg` more. 0, or
 * -1 not a place for it: a graffiti stop only goes on a floor */
int  jg_lay(const JGraf *g, int from, const float at[3], const float n[3], const float fwd[3], float deg, JGSpot *s);
void jg_spot_turn(JGSpot *s, float deg);            /* round the way it faces */
void jg_place(JGraf *g, int to, int from, const JGSpot *s);     /* `to` (jg_copy of it) is `from`, put at s */
/* how much of its paint has a surface that is drawn within `slack` behind or in front of it, 0 to 1 */
float jg_lies(const JGraf *g, int tag, const JStage *st, float slack);
/* the corners of the box it can be sprayed from; 0, or -1 when it isn't one */
int  jg_box(const JGraf *g, int tag, float c[8][3]);
