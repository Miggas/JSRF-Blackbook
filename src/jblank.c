/* m59: a blank stage: see jblank.h, and jstage.h and jsbuild.h for the files */
#include "jblank.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *b; size_t n, cap; int bad; } Buf;
static size_t add(Buf *o, const void *d, size_t n)      /* n bytes more (0 if no d): where */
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
static void u32(Buf *o, uint32_t v) { uint8_t b[4]; w32(b, v); add(o, b, 4); }
static void u16(Buf *o, uint32_t v) { const uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; add(o, b, 2); }
static void f32(Buf *o, float f) { uint32_t v; memcpy(&v, &f, 4); u32(o, v); }

/* ---- the shapes: flat sides of four corners ---- */

enum { FLOOR = 1, WALL = 4, PIPE = 128, CEILING = 256 };        /* what a side is to skate on: jst_surf */
enum { TEX_FLOOR = 0x59A10001, TEX_BLOCK };                     /* the two textures' numbers */
#define SIDES 80
typedef struct { float p[4][3]; int surf; } Side;
typedef struct { Side s[SIDES]; int n; uint32_t tex; } Shape;

static void side(Shape *s, int surf, const float a[3], const float b[3], const float c[3], const float d[3])     /* seen from where they go round anticlockwise */
{
    Side *q = &s->s[s->n++];
    memcpy(q->p[0], a, 12); memcpy(q->p[1], b, 12); memcpy(q->p[2], c, 12); memcpy(q->p[3], d, 12);
    q->surf = surf;
}

/* a box from lo to hi, its top's far side (z) raised by `rise` */
static void box(Shape *s, float x0, float y0, float z0, float x1, float y1, float z1, float rise)
{
    const float a[3] = { x0, y0, z0 }, b[3] = { x1, y0, z0 }, c[3] = { x1, y0, z1 }, d[3] = { x0, y0, z1 };
    const float e[3] = { x0, y1, z0 }, f[3] = { x1, y1, z0 }, g[3] = { x1, y1 + rise, z1 }, h[3] = { x0, y1 + rise, z1 };
    side(s, FLOOR, e, h, g, f);
    side(s, CEILING, a, b, c, d);
    side(s, WALL, d, c, g, h);
    side(s, WALL, a, d, h, e);
    side(s, WALL, b, f, g, c);
    side(s, WALL, a, e, f, b);
}

/* a quarter pipe: r high, w wide, up towards +z, with a back and a ledge */
static void pipe(Shape *s, float x, float z, float r, float w)
{
    const float back = z + r + 12;
    float y0 = 0, z0 = z;
    int i;
    for (i = 1; i <= 8; i++) {
        const float t = (float)i * 1.5707963f / 8, y1 = r * (1 - cosf(t)), z1 = z + r * sinf(t);
        const float a[3] = { x, y0, z0 }, b[3] = { x, y1, z1 }, c[3] = { x + w, y1, z1 }, d[3] = { x + w, y0, z0 };
        const float e[3] = { x, y0, back }, f[3] = { x, y1, back }, g[3] = { x + w, y1, back }, h[3] = { x + w, y0, back };
        side(s, PIPE, a, b, c, d);
        side(s, WALL, a, e, f, b);
        side(s, WALL, d, c, g, h);
        y0 = y1; z0 = z1;
    }
    {
        const float a[3] = { x, y0, z0 }, b[3] = { x, y0, back }, c[3] = { x + w, y0, back }, d[3] = { x + w, y0, z0 };
        const float e[3] = { x, 0, back }, h[3] = { x + w, 0, back };
        side(s, FLOOR, a, b, c, d);
        side(s, WALL, e, h, c, b);
    }
}

static void way(const Side *q, float n[3])
{
    float a[3], b[3], l;
    int k;
    for (k = 0; k < 3; k++) { a[k] = q->p[1][k] - q->p[0][k]; b[k] = q->p[2][k] - q->p[0][k]; }
    n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0];
    l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (k = 0; k < 3; k++) n[k] = l > 0 ? n[k] / l : 0;
}

static void bounds(const Shape *s, float lo[3], float hi[3])
{
    int i, j, k;
    for (k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; }
    for (i = 0; i < s->n; i++) for (j = 0; j < 4; j++) for (k = 0; k < 3; k++) {
        lo[k] = fminf(lo[k], s->s[i].p[j][k]);
        hi[k] = fmaxf(hi[k], s->s[i].p[j][k]);
    }
}

/* ---- a stage model: a block of the .dat ---- */

static void ball(Buf *o, const float lo[3], const float hi[3])
{
    float r = 0;
    int k;
    for (k = 0; k < 3; k++) { f32(o, (lo[k] + hi[k]) / 2); r += (hi[k] - lo[k]) * (hi[k] - lo[k]) / 4; }
    f32(o, sqrtf(r));
}

static void model(Buf *o, int id, const Shape *s, const float light[3])
{
    enum { HEAD = 0x94, LOOK = 0x80, GROUP = 0xB4, BALL = 0xD4, VERT = 0xE4 };          /* from the model's nodes */
    const size_t at = o->n;
    float lo[3], hi[3];
    int i, j, k;
    bounds(s, lo, hi);
    u32(o, 1); u32(o, (uint32_t)id); u32(o, 0); u32(o, 1); u32(o, 1); u32(o, s->tex);
    u32(o, 0); u32(o, 1); u32(o, 0); u32(o, 0);
    u32(o, HEAD); u32(o, LOOK); u32(o, 0); u32(o, 0);
    ball(o, lo, hi);
    add(o, NULL, 0x40 - 0x20);
    for (k = 0; k < 3; k++) f32(o, 1);                          /* its size */
    add(o, NULL, 0x6C - 0x4C);
    u32(o, 1); u32(o, GROUP); u32(o, 1);
    add(o, NULL, LOOK - 0x78);
    u32(o, 0xFFFFFFFFu); u32(o, 0); u32(o, 0x00FFFFFFu); u32(o, 0); f32(o, 50);
    u32(o, VERT); u32(o, 4 * (uint32_t)s->n); u32(o, 0x202); u32(o, 28); u32(o, VERT + 112 * (uint32_t)s->n); u32(o, 6 * (uint32_t)s->n); u32(o, 0);
    add(o, NULL, GROUP - 0xB0);
    u32(o, 2 * (uint32_t)s->n); add(o, NULL, 24); u32(o, BALL);
    ball(o, lo, hi);
    for (i = 0; i < s->n; i++) {
        float n[3], lit;
        way(&s->s[i], n);
        lit = 0.25f + 0.19f * (n[0] * light[0] + n[1] * light[1] + n[2] * light[2]);    /* the second texture is how light it is, from 0 */
        for (j = 0; j < 4; j++) {
            const float *p = s->s[i].p[j];
            for (k = 0; k < 3; k++) f32(o, p[k]);
            if (fabsf(n[1]) > 0.5f) { f32(o, p[0] / 32); f32(o, p[2] / 32); }
            else { f32(o, (fabsf(n[0]) > fabsf(n[2]) ? p[2] : p[0]) / 32); f32(o, -p[1] / 32); }
            f32(o, lit); f32(o, 0);
        }
    }
    for (i = 0; i < s->n; i++) {
        const uint32_t v = 4 * (uint32_t)i;
        u16(o, v); u16(o, v + 1); u16(o, v + 2); u16(o, v); u16(o, v + 2); u16(o, v + 3);
    }
    if (!o->bad) w32(o->b + at + 8, (uint32_t)(o->n - at - 24));
}

/* a 256 x 256 DXT1 texture and its smaller levels: a colour, with a line of another round it and through its middle */
static void texture(Buf *o, uint32_t id, uint32_t col, uint32_t line, uint32_t thin)
{
    const size_t at = o->n;
    int sz, x, y;
    u32(o, 0); u32(o, id);
    add(o, NULL, 16);
    u32(o, 256); u32(o, 0x0505); u32(o, 7);
    for (sz = 64; sz >= 1; sz /= 2)
        for (y = 0; y < sz; y++) for (x = 0; x < sz; x++) {
            const int edge = sz >= 16 && (!x || !y), mid = sz >= 32 && (x == sz / 2 || y == sz / 2);
            const uint32_t c = edge ? line : mid ? thin : col;
            u32(o, c | c << 16); u32(o, 0);
        }
    if (!o->bad) w32(o->b + at, (uint32_t)(o->n - at - 4));
}

/* ---- its collision: a model of the .bin ---- */

static int collide(JSBin *b, int at, const Shape *s)
{
    Buf v = { 0 }, t = { 0 }, h = { 0 };
    float lo[3], hi[3];
    int i, j, k, q;
    bounds(s, lo, hi);
    for (k = 0; k < 3; k++) f32(&h, lo[k]);
    for (k = 0; k < 3; k++) f32(&h, hi[k]);
    for (k = 0; k < 16; k++) f32(&h, k % 5 ? 0.0f : 1.0f);
    for (i = 0; i < s->n; i++) {
        for (j = 0; j < 4; j++) { for (k = 0; k < 3; k++) f32(&v, s->s[i].p[j][k]); u32(&v, 0); }
        for (q = 0; q < 2; q++) {
            const int c[3] = { 0, 1 + q, 2 + q };
            uint32_t fl = (uint32_t)s->s[i].surf;
            for (k = 0; k < 3; k++) {           /* which corner is its least and its most, each way */
                int mn = 0, mx = 0;
                for (j = 1; j < 3; j++) {
                    if (s->s[i].p[c[j]][k] < s->s[i].p[c[mn]][k]) mn = j;
                    if (s->s[i].p[c[j]][k] > s->s[i].p[c[mx]][k]) mx = j;
                }
                fl |= (uint32_t)mn << (16 + 4 * k) | (uint32_t)mx << (18 + 4 * k);
            }
            u32(&t, (uint32_t)(4 * i) | (uint32_t)(4 * i + c[1]) << 10 | (uint32_t)(4 * i + c[2]) << 20);
            u32(&t, fl);
        }
    }
    if (h.bad || v.bad || t.bad) { free(h.b); free(v.b); free(t.b); return -1; }
    memcpy(b->cm[at].head, h.b, 88);
    free(h.b);
    b->cm[at].vset = b->cm[at].tset = at;
    b->vs[at].p = v.b; b->vs[at].n = v.n;
    b->ts[at].p = t.b; b->ts[at].n = t.n;
    return 0;
}

/* ---- all of it ---- */

/* the box p (six points and the six ways out of it): is a place in it */
static int inside(const uint8_t *r, const float at[3])
{
    float v[36];
    int i;
    memcpy(v, r, sizeof v);
    for (i = 0; i < 6; i++)
        if ((at[0] - v[3 * i]) * v[18 + 3 * i] + (at[1] - v[3 * i + 1]) * v[19 + 3 * i] + (at[2] - v[3 * i + 2]) * v[20 + 3 * i] > 0) return 0;
    return 1;
}

static void whole(Buf *o)                       /* the same, round everything */
{
    static const float n[6][3] = { { 0, -1, 0 }, { 0, 0, -1 }, { 1, 0, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, 1, 0 } };
    const float w = 30000, d = -10000;
    const float p[6][3] = { { -w, d, -w }, { w, d, -w }, { w, d, w }, { -w, d, w }, { -w, d, -w }, { -w, w, -w } };
    int i, k;
    for (i = 0; i < 6; i++) for (k = 0; k < 3; k++) f32(o, p[i][k]);
    for (i = 0; i < 6; i++) for (k = 0; k < 3; k++) f32(o, n[i][k]);
}

static uint8_t *zeros(size_t n) { return (uint8_t *)calloc(1, n); }

int jbl_make(const JSBin *like, const float at[3], uint8_t **bin, size_t *nbin, uint8_t **dat, size_t *ndat)
{
    enum { N = 6 };
    Shape *s = (Shape *)calloc(N, sizeof *s);
    JSBin b;
    Buf d = { 0 }, pl = { 0 }, port = { 0 };
    float light[3] = { -0.4f, -0.7f, -0.6f };
    int i, j, k, from = 0, bad = !s;
    memset(&b, 0, sizeof b);
    *bin = *dat = NULL;
    if (!s) return -1;
    for (i = 0; i < 8; i++) for (j = 0; j < 8; j++) {
        const float g = JBL_HALF / 4, x = (float)(i - 4) * g, z = (float)(j - 4) * g;
        const float p[3] = { x, 0, z }, q[3] = { x, 0, z + g }, r[3] = { x + g, 0, z + g }, u[3] = { x + g, 0, z };
        side(&s[0], FLOOR, p, q, r, u);
    }
    box(&s[1], 128, 0, 128, 192, 48, 192, 0);        /* somebody is about 18 high */
    box(&s[2], -80, 0, 144, 16, 10, 208, 0);
    box(&s[3], -320, 0, 192, -128, 80, 204, 0);
    box(&s[4], -224, -4, -32, -160, 0, 64, 32);      /* its low end level with the floor */
    pipe(&s[5], 256, -64, 64, 160);
    s[0].tex = TEX_FLOOR;
    for (i = 1; i < N; i++) s[i].tex = TEX_BLOCK;

    for (i = like->nva - 1; i >= 0; i--) if (inside(like->va[i].rec, at)) from = i;
    if (like->nva) memcpy(light, like->va[from].rec + 160, 12);

    /* the .dat: the models, a 0, the textures, a 0 */
    for (i = 0; i < N; i++) model(&d, i, &s[i], light);
    u32(&d, 0);
    texture(&d, TEX_FLOOR, 0x9CD3, 0x632C, 0x8C71);
    texture(&d, TEX_BLOCK, 0xDE34, 0x9B6B, 0xCD92);
    u32(&d, 0);

    /* the .bin */
    w32(b.head + 24, N);
    for (i = 1; i < 33; i++) w32(b.head + 28 + 4 * i, 1);      /* one .dat, in every group's reckoning */
    for (k = 0; k < 3; k++) b.padn[k] = -1;
    b.chead.p = zeros(0x20); b.chead.n = 0x20;
    b.ca = (JCArea *)calloc(1, sizeof *b.ca); b.cm = (JCModel *)calloc(N, sizeof *b.cm);
    b.vs = (JBytes *)calloc(N, sizeof *b.vs); b.ts = (JBytes *)calloc(N, sizeof *b.ts);
    b.pl = (JBytes *)calloc(1, sizeof *b.pl); b.va = (JVArea *)calloc(1, sizeof *b.va);
    b.rid = 4; b.dw0 = 12;
    for (i = 0; i < 1024; i++) b.slot[i] = -1;
    if (!b.chead.p || !b.ca || !b.cm || !b.vs || !b.ts || !b.pl || !b.va) bad = 1;
    else {
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        b.nca = b.nva = 1; b.ncm = b.nvs = b.nts = N;
        for (i = 0; i < N; i++) {
            float a[3], z[3];
            if (collide(&b, i, &s[i])) bad = 1;
            bounds(&s[i], a, z);
            for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], z[k]); }
        }
        memcpy(b.ca[0].box, lo, 12); memcpy(b.ca[0].box + 12, hi, 12);
        b.ca[0].count = N;
        for (i = 0; i < N; i++) {               /* each model is drawn, where it is */
            for (k = 0; k < 16; k++) f32(&pl, k % 5 ? 0.0f : 1.0f);
            u32(&pl, (uint32_t)i); u32(&pl, 0); u32(&pl, 1); u32(&pl, 0);
        }
        whole(&port);
        if (pl.bad || port.bad || !(b.va[0].vis.p = zeros(4))) bad = 1;
        else {
            if (like->nva) memcpy(b.va[0].rec, like->va[from].rec, 340);
            memcpy(b.va[0].rec, port.b, 144);
            memset(b.va[0].rec + 240, 0, 32);
            b.va[0].port.p = port.b; b.va[0].port.n = port.n; port.b = NULL;
            b.va[0].vis.n = 4;
            b.pl[0].p = pl.b; b.pl[0].n = pl.n; pl.b = NULL;
        }
    }
    if (!bad && !d.bad) { *bin = jsb_write(&b, 0, nbin); *dat = d.b; *ndat = d.n; d.b = NULL; }
    free(d.b); free(pl.b); free(port.b); free(s);
    jsb_free(&b);
    if (*bin && *dat) return 0;
    free(*bin); free(*dat);
    *bin = *dat = NULL;
    return -1;
}
