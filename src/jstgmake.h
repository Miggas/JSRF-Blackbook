/* m63: the parts of a stage's files made from nothing, for the blank one (jblank.h) and one from an OBJ file (jimport.h). The
 * files are described in jstage.h and jsbuild.h. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "jsbuild.h"

typedef struct { uint8_t *b; size_t n, cap; int bad; } JMBuf;      /* bad: there was no memory */
size_t jm_add(JMBuf *o, const void *d, size_t n);                   /* n bytes more (0 if no d): where */
void jm_u32(JMBuf *o, uint32_t v);
void jm_u16(JMBuf *o, uint32_t v);
void jm_f32(JMBuf *o, float f);

typedef struct { float p[3], uv[2], lit; } JMVert;                  /* lit: from 0, the brightest, to 1 */
float jm_lit(const float n[3], const float light[3]);               /* by the way it faces, and the way the light goes */
/* a stage model: a block of the .dat, before its textures. ix: 3 a triangle, seen where they go round anticlockwise */
void jm_model(JMBuf *o, int id, uint32_t tex, const JMVert *v, int nv, const uint16_t *ix, int nt);
void jm_place(JMBuf *o, int id, int see);                           /* its placement (80 bytes); see: its texture is seen through */

typedef struct { int c[3]; uint32_t surf; } JMTri;                  /* surf: jst_surf's flag */
int  jm_collide(JSBin *b, int at, const float (*v)[3], int nv, const JMTri *t, int nt);     /* collision model `at` of a .bin's that has room for it. 0, -1 no memory */

/* a .bin with room for so many: models, collision models, their areas, .dat files; 0, -1 no memory (jsb_free either way) */
int  jm_begin(JSBin *b, int nmodel, int ncollide, int narea, int ndat);
int  jm_light(const JSBin *like, const float at[3], float light[3]);        /* the area of another stage's that place is in, and its light's way */
int  jm_land(JSBin *b, const JSBin *like, int area, JMBuf *place);  /* its one area, round everything, lit as that one, with those placements (taken). 0, -1 */
