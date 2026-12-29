/* m59: a blank stage: see jblank.h, and jstage.h and jsbuild.h for the files */
#include "jblank.h"
#include "jstgmake.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define add jm_add
#define u32 jm_u32
#define f32 jm_f32
typedef JMBuf Buf;
static void w32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }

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

static void model(Buf *o, int id, const Shape *s, const float light[3])
{
    static JMVert v[4 * SIDES];
    static uint16_t ix[6 * SIDES];
    int i, j;
    for (i = 0; i < s->n; i++) {
        const uint16_t a = (uint16_t)(4 * i), t[6] = { a, (uint16_t)(a + 1), (uint16_t)(a + 2), a, (uint16_t)(a + 2), (uint16_t)(a + 3) };
        float n[3];
        way(&s->s[i], n);
        for (j = 0; j < 4; j++) {
            const float *p = s->s[i].p[j];
            JMVert *q = &v[4 * i + j];
            memcpy(q->p, p, 12);
            if (fabsf(n[1]) > 0.5f) { q->uv[0] = p[0] / 32; q->uv[1] = p[2] / 32; }
            else { q->uv[0] = (fabsf(n[0]) > fabsf(n[2]) ? p[2] : p[0]) / 32; q->uv[1] = -p[1] / 32; }
            q->lit = jm_lit(n, light);
        }
        memcpy(ix + 6 * i, t, sizeof t);
    }
    jm_model(o, id, s->tex, v, 4 * s->n, ix, 2 * s->n);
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
    float v[4 * SIDES][3];
    JMTri t[2 * SIDES];
    int i, q;
    for (i = 0; i < s->n; i++) {
        memcpy(v[4 * i], s->s[i].p, 48);
        for (q = 0; q < 2; q++) {
            JMTri *a = &t[2 * i + q];
            a->c[0] = 4 * i; a->c[1] = 4 * i + 1 + q; a->c[2] = 4 * i + 2 + q; a->surf = (uint32_t)s->s[i].surf;
        }
    }
    return jm_collide(b, at, (const float (*)[3])v, 4 * s->n, t, 2 * s->n);
}

/* ---- all of it ---- */

int jbl_make(const JSBin *like, const float at[3], uint8_t **bin, size_t *nbin, uint8_t **dat, size_t *ndat)
{
    enum { N = 6 };
    Shape *s = (Shape *)calloc(N, sizeof *s);
    JSBin b;
    Buf d = { 0 }, pl = { 0 };
    float light[3];
    int i, j, k, from, bad = !s;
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

    from = jm_light(like, at, light);

    /* the .dat: the models, a 0, the textures, a 0 */
    for (i = 0; i < N; i++) model(&d, i, &s[i], light);
    u32(&d, 0);
    texture(&d, TEX_FLOOR, 0x9CD3, 0x632C, 0x8C71);
    texture(&d, TEX_BLOCK, 0xDE34, 0x9B6B, 0xCD92);
    u32(&d, 0);

    /* the .bin */
    if (jm_begin(&b, N, N, 1, 1)) bad = 1;
    else {
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        for (i = 0; i < N; i++) {
            float a[3], z[3];
            if (collide(&b, i, &s[i])) bad = 1;
            bounds(&s[i], a, z);
            for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], z[k]); }
        }
        memcpy(b.ca[0].box, lo, 12); memcpy(b.ca[0].box + 12, hi, 12);
        b.ca[0].count = N;
        for (i = 0; i < N; i++) jm_place(&pl, i, 0);     /* each model is drawn, where it is */
        if (jm_land(&b, like, from, &pl)) bad = 1;
    }
    if (!bad && !d.bad) { *bin = jsb_write(&b, 0, nbin); *dat = d.b; *ndat = d.n; d.b = NULL; }
    free(d.b); free(pl.b); free(s);
    jsb_free(&b);
    if (*bin && *dat) return 0;
    free(*bin); free(*dat);
    *bin = *dat = NULL;
    return -1;
}
