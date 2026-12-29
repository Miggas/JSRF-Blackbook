/* m60: a stage's collision reshaped in its files: faces taken out, corners moved, a box cut out of it or put
 * in it, what is seen (the .dat files' stage models) with it. What stays is as it was, byte for byte; a
 * face a box goes through keeps the parts outside it. */
#pragma once
#include "jsbuild.h"

/* an upright box: `at` the middle of its front's lower edge, from there w wide, h high, and d deep the way `yaw` (degrees, 0 +z) */
typedef struct { float at[3], yaw, w, h, d; } JSBox;
void jsh_corners(const JSBox *x, float v[8][3]);        /* bit 0 right, bit 1 up, bit 2 deep */

/* the box's own sides, looked at from inside (a passage) or outside (a block) */
enum { JSH_NONE, JSH_OPEN, JSH_CLOSED, JSH_BLOCK };     /* none; a passage's floor, walls and ceiling; and its end; a block's six sides */

typedef struct { int model, tri; } JSFace;              /* a collision model (as in the file), a triangle of its */
int  jsh_delete(JSBin *b, const JSFace *f, int n);      /* 0, -1 no memory */
int  jsh_move(JSBin *b, const float from[3], const float to[3]);    /* every corner at `from`: how many triangles have it, -1 no memory */
/* the box cut out (not with JSH_BLOCK), and its sides put in, in the area of model `like`. Floors in
 * it stay unless it gets one. How many triangles were cut or put in; -1 no memory or no room */
int  jsh_box(JSBin *b, const JSBox *x, int sides, int like);
/* the areas: the game draws what's on the list of the one the camera is in, and nothing in none. Those the passage goes through see
 * what is seen from before it, too; and where it's in none there's one more. 1 changed, 0 no need, -1 */
int  jsh_area(JSBin *b, const JSBox *x);

/* what a new side looks like: a corner's bytes to start from, and its texture's place on the box's side */
typedef struct { int model, group; uint8_t vert[64]; float uv0[2], right[2], up[2]; } JSLook;
/* the .dat's stage models: the same box. look: the model and group the sides go in (its texture), or NULL. How many triangles changed, -1 */
int  jsh_seen(JSDat *d, const JSBox *x, int sides, const JSLook *look);
