/* m63: a stage's files made from an .obj: its faces as stage models by material and place, their textures, its collision
 * and rails, and where to start and leave. What a face is comes from the name of its material, or its object or group:
 *   collision, collider, col_...   solid and not seen            nocol, no_col, ghost   seen and not solid
 *   halfpipe, wallride, stairs, ramp, untouchable                that kind of surface; surf_32: that number, and not seen
 *   spawn, start                   not a thing: where you start
 * else floor, wall or ceiling, by the way it faces. A line is a grind rail: concrete or cable in its name, else metal. */
#pragma once
#include "jnewmis.h"
#include "jobj.h"
#include "jsbuild.h"

#define JIMP_FILES 60
typedef struct { float scale; int zup, mirror, both, texmost, stage; } JIOpt;       /* times; z is up in it; left for right; faces from both sides; the biggest a texture may be; the stage's number */
typedef struct {
    uint8_t *bin; size_t nbin;
    struct { uint8_t *b; size_t n; } dat[JIMP_FILES]; int ndat;
    JNMStart start;
    int seen, solid, rails, textures, models;   /* how many it has: faces seen and solid, ... */
    int missing; char lost[64];                 /* textures that can't be read; one of them */
    int dense;                                  /* the most collision faces about any place (100 each way): the game has room for 1500 in all */
} JIOut;

void jimp_box(const JObj *o, const JIOpt *p, float lo[3], float hi[3]);     /* as big as it would be */
float jimp_scale(const JObj *o);                                            /* a likely one: 1 for the game's own, 10 for metres */
/* col, rails: the solid faces and the lines, when they're in files of their own (or NULL). like, eye: the stage whose light it gets, and a place in it.
 * 0, or -1 with why */
int  jimp_make(const JObj *o, const JObj *col, const JObj *rails, const JIOpt *p, const JSBin *like, const float eye[3], JIOut *out, char *err, size_t errn);
void jimp_free(JIOut *out);
