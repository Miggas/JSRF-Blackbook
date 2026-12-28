/* m46: a graffiti moved: laid on another surface, turned and slid on the one
 * it's on. Where it can be sprayed from, its arrow, its marks and their
 * cameras go together, as a stiff thing. m47: its paint is cut again from the
 * surfaces where it lands (jgcut.h), m48: and its marks laid out on them
 * (jgmarks.h), but a graffiti stop's, which keeps its shape: a flat piece of
 * floor. */
#pragma once
#include "jgraf.h"
#include "jgcut.h"

int  jg_spot(const JGraf *g, int tag, JGSpot *s);   /* where it is: 0, or -1 its paint wasn't read */
/* the spot for `from` on a surface at a point, facing n: upright on a wall, its top away from the viewer (looking
 * along `fwd`) on a floor or ceiling; as it was turned, on a surface as steep as its own. Turned `deg` more. 0, or
 * -1 not a place for it: a graffiti stop only goes on a floor */
int  jg_lay(const JGraf *g, int from, const float at[3], const float n[3], const float fwd[3], float deg, JGSpot *s);
void jg_spot_turn(JGSpot *s, float deg);            /* round the way it faces */
/* `to` (jg_copy of it) is `from`, put at s (where nothing is there to be painted it keeps the shape it had) */
void jg_place(JGraf *g, int to, int from, const JGSpot *s, const JStage *st);
float jg_on(const JTag *a, const JTag *b, float slack);     /* how much of a's paint has b's within slack (tests) */
/* m49: `to` (jg_copy of it) is `from`, of another size (0 SS to 4 XL), in the same middle; as big as `like` when that's of
 * the size (-1: as most of the game's). 0, or -1 no wall there, or one that can't be: a graffiti stop */
int  jg_resize(JGraf *g, int to, int from, int type, int like, const JStage *st);
/* how much of its paint has a surface that is drawn within `slack` behind or in front of it, 0 to 1 */
float jg_lies(const JGraf *g, int tag, const JStage *st, float slack);
/* the corners of the box it can be sprayed from; 0, or -1 when it isn't one */
int  jg_box(const JGraf *g, int tag, float c[8][3]);
