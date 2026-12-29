/* m63: a Wavefront .obj read whole, with its materials: faces cut into triangles, and its lines. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct { char name[128]; char map[1024]; float kd[3], d; } JOMat;       /* map: its texture's file, found or as written; "" none */
typedef struct { int v[3], t[3], n[3]; int mat, obj; } JOTri;       /* places in v, vt and vn (-1 none); its material and object (-1) */
typedef struct { int at, n, obj; } JOLine;                          /* n places in v, from lv[at] */
typedef struct {
    float (*v)[3], (*vt)[2], (*vn)[3]; int nv, nvt, nvn;
    JOTri *t; int nt;
    JOLine *l; int nl; int *lv; int nlv;
    JOMat *m; int nm;
    char (*o)[128]; int no;                 /* the names of its objects and groups */
    int first;                              /* 1 the tool's own export, 2 one from before m63 (not turned round for other programs) */
    int nomtl;                              /* it names a material file that isn't there */
} JObj;

int  jobj_read(const char *path, JObj *o, char *err, size_t errn);  /* 0, -1 with why */
void jobj_free(JObj *o);
