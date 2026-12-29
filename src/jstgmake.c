/* m63: a stage's files made from nothing: see jstgmake.h */
#include "jstgmake.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

size_t jm_add(JMBuf *o, const void *d, size_t n)
{
    if (o->n + n > o->cap) {
        const size_t cap = 2 * (o->n + n) + 256;
        uint8_t *nb = o->bad ? NULL : (uint8_t *)realloc(o->b, cap);
        if (!nb) { o->bad = 1; return 0; }
        o->b = nb; o->cap = cap;
    }
    if (d) memcpy(o->b + o->n, d, n); else memset(o->b + o->n, 0, n);
    o->n += n;
    return o->n - n;
}
static void w32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
void jm_u32(JMBuf *o, uint32_t v) { uint8_t b[4]; w32(b, v); jm_add(o, b, 4); }
void jm_u16(JMBuf *o, uint32_t v) { const uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; jm_add(o, b, 2); }
void jm_f32(JMBuf *o, float f) { uint32_t v; memcpy(&v, &f, 4); jm_u32(o, v); }
#define u32 jm_u32
#define f32 jm_f32
#define add jm_add

float jm_lit(const float n[3], const float light[3])            /* the game's second texture is how light it is, from 0 */
{
    return 0.25f + 0.19f * (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]);
}

static void ball(JMBuf *o, const float lo[3], const float hi[3])
{
    float r = 0;
    int k;
    for (k = 0; k < 3; k++) { f32(o, (lo[k] + hi[k]) / 2); r += (hi[k] - lo[k]) * (hi[k] - lo[k]) / 4; }
    f32(o, sqrtf(r));
}

void jm_model(JMBuf *o, int id, uint32_t tex, const JMVert *v, int nv, const uint16_t *ix, int nt)
{
    enum { HEAD = 0x94, LOOK = 0x80, GROUP = 0xB4, BALL = 0xD4, VERT = 0xE4 };          /* from the model's nodes */
    const size_t at = o->n;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    int i, k;
    for (i = 0; i < nv; i++) for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], v[i].p[k]); hi[k] = fmaxf(hi[k], v[i].p[k]); }
    u32(o, 1); u32(o, (uint32_t)id); u32(o, 0); u32(o, 1); u32(o, 1); u32(o, tex);
    u32(o, 0); u32(o, 1); u32(o, 0); u32(o, 0);
    u32(o, HEAD); u32(o, LOOK); u32(o, 0); u32(o, 0);
    ball(o, lo, hi);
    add(o, NULL, 0x40 - 0x20);
    for (k = 0; k < 3; k++) f32(o, 1);                          /* its size */
    add(o, NULL, 0x6C - 0x4C);
    u32(o, 1); u32(o, GROUP); u32(o, 1);
    add(o, NULL, LOOK - 0x78);
    u32(o, 0xFFFFFFFFu); u32(o, 0); u32(o, 0x00FFFFFFu); u32(o, 0); f32(o, 50);
    u32(o, VERT); u32(o, (uint32_t)nv); u32(o, 0x202); u32(o, 28); u32(o, VERT + 28 * (uint32_t)nv); u32(o, 3 * (uint32_t)nt); u32(o, 0);
    add(o, NULL, GROUP - 0xB0);
    u32(o, (uint32_t)nt); add(o, NULL, 24); u32(o, BALL);
    ball(o, lo, hi);
    for (i = 0; i < nv; i++) {
        for (k = 0; k < 3; k++) f32(o, v[i].p[k]);
        f32(o, v[i].uv[0]); f32(o, v[i].uv[1]); f32(o, v[i].lit); f32(o, 0);
    }
    for (i = 0; i < 3 * nt; i++) jm_u16(o, ix[i]);
    while (!o->bad && (o->n - at) % 4) add(o, NULL, 1);
    if (!o->bad) w32(o->b + at + 8, (uint32_t)(o->n - at - 24));
}

void jm_place(JMBuf *o, int id, int see)
{
    int k;
    for (k = 0; k < 16; k++) f32(o, k % 5 ? 0.0f : 1.0f);
    u32(o, (uint32_t)id); u32(o, see ? 3 : 0); u32(o, 1); u32(o, 0);
}

static void whole(JMBuf *o)                         /* the planes of an area round everything */
{
    static const float n[6][3] = { { 0, -1, 0 }, { 0, 0, -1 }, { 1, 0, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, 1, 0 } };
    const float w = 30000, d = -10000;
    const float p[6][3] = { { -w, d, -w }, { w, d, -w }, { w, d, w }, { -w, d, w }, { -w, d, -w }, { -w, w, -w } };
    int i, k;
    for (i = 0; i < 6; i++) for (k = 0; k < 3; k++) f32(o, p[i][k]);
    for (i = 0; i < 6; i++) for (k = 0; k < 3; k++) f32(o, n[i][k]);
}

int jm_collide(JSBin *b, int at, const float (*p)[3], int nv, const JMTri *tr, int nt)
{
    JMBuf v = { 0 }, t = { 0 }, h = { 0 };
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    int i, j, k;
    for (i = 0; i < nv; i++) {
        for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], p[i][k]); hi[k] = fmaxf(hi[k], p[i][k]); f32(&v, p[i][k]); }
        u32(&v, 0);
    }
    for (k = 0; k < 3; k++) f32(&h, lo[k]);
    for (k = 0; k < 3; k++) f32(&h, hi[k]);
    for (k = 0; k < 16; k++) f32(&h, k % 5 ? 0.0f : 1.0f);
    for (i = 0; i < nt; i++) {
        const int *c = tr[i].c;
        uint32_t fl = tr[i].surf & 0xFFFF;
        for (k = 0; k < 3; k++) {               /* which corner is its least and its most, each way */
            int mn = 0, mx = 0;
            for (j = 1; j < 3; j++) {
                if (p[c[j]][k] < p[c[mn]][k]) mn = j;
                if (p[c[j]][k] > p[c[mx]][k]) mx = j;
            }
            fl |= (uint32_t)mn << (16 + 4 * k) | (uint32_t)mx << (18 + 4 * k);
        }
        u32(&t, (uint32_t)c[0] | (uint32_t)c[1] << 10 | (uint32_t)c[2] << 20);
        u32(&t, fl);
    }
    if (h.bad || v.bad || t.bad) { free(h.b); free(v.b); free(t.b); return -1; }
    memcpy(b->cm[at].head, h.b, 88);
    free(h.b);
    b->cm[at].vset = b->cm[at].tset = at;
    b->vs[at].p = v.b; b->vs[at].n = v.n;
    b->ts[at].p = t.b; b->ts[at].n = t.n;
    return 0;
}

/* the box r (six points and the six ways out of it): is a place in it */
static int inside(const uint8_t *r, const float at[3])
{
    float v[36];
    int i;
    memcpy(v, r, sizeof v);
    for (i = 0; i < 6; i++)
        if ((at[0] - v[3 * i]) * v[18 + 3 * i] + (at[1] - v[3 * i + 1]) * v[19 + 3 * i] + (at[2] - v[3 * i + 2]) * v[20 + 3 * i] > 0) return 0;
    return 1;
}

int jm_light(const JSBin *like, const float at[3], float light[3])
{
    static const float none[3] = { -0.4f, -0.7f, -0.6f };
    int i, from = 0;
    memcpy(light, none, 12);
    for (i = like->nva - 1; i >= 0; i--) if (inside(like->va[i].rec, at)) from = i;
    if (like->nva) memcpy(light, like->va[from].rec + 160, 12);
    return from;
}

int jm_begin(JSBin *b, int nmodel, int ncollide, int narea, int ndat)
{
    int i;
    memset(b, 0, sizeof *b);
    w32(b->head + 24, (uint32_t)nmodel);
    for (i = 1; i < 33; i++) w32(b->head + 28 + 4 * i, (uint32_t)ndat);     /* all the .dat files, in every group's reckoning */
    for (i = 0; i < 3; i++) b->padn[i] = -1;
    b->chead.p = (uint8_t *)calloc(1, 0x20);
    b->ca = (JCArea *)calloc((size_t)narea + 1, sizeof *b->ca); b->cm = (JCModel *)calloc((size_t)ncollide + 1, sizeof *b->cm);
    b->vs = (JBytes *)calloc((size_t)ncollide + 1, sizeof *b->vs); b->ts = (JBytes *)calloc((size_t)ncollide + 1, sizeof *b->ts);
    b->pl = (JBytes *)calloc(1, sizeof *b->pl); b->va = (JVArea *)calloc(1, sizeof *b->va);
    b->rid = 4; b->dw0 = 12;
    for (i = 0; i < 1024; i++) b->slot[i] = -1;
    if (!b->chead.p || !b->ca || !b->cm || !b->vs || !b->ts || !b->pl || !b->va) return -1;
    b->chead.n = 0x20;
    b->nva = 1; b->nca = narea; b->ncm = b->nvs = b->nts = ncollide;
    return 0;
}

int jm_land(JSBin *b, const JSBin *like, int area, JMBuf *place)
{
    JMBuf port = { 0 };
    whole(&port);
    if (place->bad || port.bad || !(b->va[0].vis.p = (uint8_t *)calloc(1, 4))) { free(port.b); return -1; }
    if (like->nva) memcpy(b->va[0].rec, like->va[area].rec, 340);
    memcpy(b->va[0].rec, port.b, 144);
    memset(b->va[0].rec + 240, 0, 32);
    b->va[0].port.p = port.b; b->va[0].port.n = port.n;
    b->va[0].vis.n = 4;
    b->pl[0].p = place->b; b->pl[0].n = place->n;
    memset(place, 0, sizeof *place);
    return 0;
}
