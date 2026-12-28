/* m46: a graffiti moved: see jgplace.h */
#include "jgplace.h"
#include "jgmarks.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STOP 5              /* a graffiti stop's type: its paint is on the floor, not on what it faces */

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static float norm(float v[3])
{
    float l = sqrtf(dot(v, v));
    int k;
    if (l > 1e-9f) for (k = 0; k < 3; k++) v[k] /= l;
    return l;
}
/* what of v lies on the surface facing n, length 1; its length before */
static float flatten(const float v[3], const float n[3], float o[3])
{
    const float d = dot(v, n);
    int k;
    for (k = 0; k < 3; k++) o[k] = v[k] - d * n[k];
    return norm(o);
}
static void spin(const float v[3], const float n[3], float a, float o[3])    /* v, across n, turned round it */
{
    float s[3];
    int k;
    cross(n, v, s);
    for (k = 0; k < 3; k++) o[k] = v[k] * cosf(a) + s[k] * sinf(a);
}

/* three axes as rows: across, up, facing */
static void axes(const float n[3], const float up[3], float f[3][3])
{
    memcpy(f[2], n, 12);
    memcpy(f[1], up, 12);
    cross(f[1], f[2], f[0]);
}
/* the turn (row vectors: o = v * r) that takes one set of axes to another */
static void turn_of(float a[3][3], float b[3][3], float r[3][3])
{
    int i, j, k;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) for (r[i][j] = 0, k = 0; k < 3; k++) r[i][j] += a[k][i] * b[k][j];
}
static void turned(const float v[3], float r[3][3], float o[3])
{
    float t[3];
    int j;
    for (j = 0; j < 3; j++) t[j] = v[0] * r[0][j] + v[1] * r[1][j] + v[2] * r[2][j];
    memcpy(o, t, 12);
}

static int is_floor(const float n[3]) { return fabsf(n[1]) > 0.9f; }
/* which way is up on a surface when nothing else says: on a floor, a way that's always the same */
static void upright(const float n[3], float o[3])
{
    static const float y[3] = { 0, 1, 0 }, z[3] = { 0, 0, 1 };
    flatten(is_floor(n) ? z : y, n, o);
}

/* triangle i of the paint p: the way it faces; its area (twice) */
static float facing(const float *p, float n[3])
{
    float a[3], b[3];
    int k;
    for (k = 0; k < 3; k++) { a[k] = p[3 + k] - p[k]; b[k] = p[6 + k] - p[k]; }
    cross(a, b, n);
    return norm(n);
}

/* it faces as the largest flat part of its paint does, when that's most of it: what's left goes round an edge.
 * Else, a round one, as all of it does together */
int jg_spot(const JGraf *g, int tag, JGSpot *s)
{
    const JTag *t = &g->tag[tag];
    const float *p = t->paint;
    const int nt = t->nv / 3;
    float all = 0, best = 0, n[3], m[3], sum[3] = { 0, 0, 0 }, on = 0, w, h;
    int i, j, k;
    if (t->placed) { *s = t->spot; return 0; }
    memset(s, 0, sizeof *s);
    for (i = 0; i < nt; i++) {
        const float *q = p + 9 * i, l = facing(q, n);
        all += l;
        for (k = 0; k < 3; k++) { sum[k] += l * n[k]; s->at[k] += l * (q[k] + q[3 + k] + q[6 + k]) / 3; }
    }
    if (all < 1e-6f || norm(sum) < 1e-6f) return -1;
    for (k = 0; k < 3; k++) s->at[k] /= all;
    for (i = 0; i < nt && best < all / 2; i++) {
        float part = 0;
        if (facing(p + 9 * i, n) < 1e-6f) continue;
        for (j = 0; j < nt; j++) {
            const float l = facing(p + 9 * j, m);
            if (dot(n, m) > 0.9998f && fabsf(dot(n, p + 9 * j) - dot(n, p + 9 * i)) < 0.1f) part += l;
        }
        if (part > best) { best = part; memcpy(s->n, n, 12); on = dot(n, p + 9 * i); }
    }
    if (best < all / 2) { memcpy(s->n, sum, 12); on = dot(sum, s->at); }
    if (!jg_size(t, &w, &h)) {                  /* m47: the middle of its size, on that part: its paint may be cut short */
        const float d = dot(s->n, t->mat + 8);
        float c[3];
        for (k = 0; k < 3; k++) c[k] = t->mat[12 + k] + h / 2 * t->mat[4 + k];
        if (fabsf(d) > 1e-3f) for (on = (on - dot(s->n, c)) / d, k = 0; k < 3; k++) s->at[k] = c[k] + on * t->mat[8 + k];
    } else for (on -= dot(s->n, s->at), k = 0; k < 3; k++) s->at[k] += on * s->n[k];
    if (flatten(t->mat + 4, s->n, s->up) < 0.3f * sqrtf(dot(t->mat + 4, t->mat + 4)))    /* on the floor, its matrix upright */
        flatten(t->mat + 8, s->n, s->up);
    return 0;
}

void jg_spot_turn(JGSpot *s, float deg)
{
    float u[3];
    spin(s->up, s->n, deg * 3.14159265f / 180.0f, u);
    flatten(u, s->n, s->up);
}

static int as_steep(const float a[3], const float b[3]) { return fabsf(a[1] - b[1]) < 0.15f; }

int jg_lay(const JGraf *g, int from, const float at[3], const float n[3], const float fwd[3], float deg, JGSpot *s)
{
    JGSpot was;
    float u[3], side[3];
    int k;
    if (jg_spot(g, from, &was)) return -1;
    if (g->tag[from].type == STOP && n[1] < 0.7f) return -1;
    memcpy(s->n, n, 12);
    norm(s->n);
    for (k = 0; k < 3; k++) s->at[k] = at[k] + JG_OFF * s->n[k];
    upright(s->n, s->up);
    if (as_steep(was.n, s->n)) {
        upright(was.n, u);
        cross(was.n, u, side);
        spin(s->up, s->n, atan2f(dot(was.up, side), dot(was.up, u)), u);
        memcpy(s->up, u, 12);
    } else if (is_floor(s->n) && flatten(fwd, s->n, u) > 0.05f) memcpy(s->up, u, 12);
    jg_spot_turn(s, deg);
    return 0;
}

/* n points (or ways, which don't move) turned, and moved from a to b */
static void carry(float *p, int n, float r[3][3], const float a[3], const float b[3])
{
    int k;
    for (; n > 0; n--, p += 3) {
        float v[3];
        for (k = 0; k < 3; k++) v[k] = p[k] - (a ? a[k] : 0);
        turned(v, r, p);
        for (k = 0; k < 3; k++) p[k] += b ? b[k] : 0;
    }
}
static void carry_mat(float *m, float r[3][3], const float a[3], const float b[3])
{
    int i;
    for (i = 0; i < 3; i++) carry(m + 4 * i, 1, r, NULL, NULL);
    carry(m + 12, 1, r, a, b);
}

void jg_place(JGraf *g, int to, int from, const JGSpot *s, const JStage *st)
{
    const JTag *o = &g->tag[from];
    JTag *t = &g->tag[to];
    JGSpot was;
    float fa[3][3], fb[3][3], r[3][3], z[3], w, h, got = -1, *q;
    const int cut = !jg_size(o, &w, &h);
    uint8_t *model;
    float *paint;
    int k;
    if (jg_spot(g, from, &was)) return;
    axes(was.n, was.up, fa);
    axes(s->n, s->up, fb);
    turn_of(fa, fb, r);
    /* it's sprayed from the way its paint faces, but for some on slopes, from the level: these too on a surface
     * as steep; on another, the way the paint does */
    memcpy(z, o->mat + 8, 12);
    norm(z);
    if (cut && dot(z, was.n) < 0.97f && !as_steep(was.n, s->n)) {
        float up[3];
        flatten(o->mat + 4, z, up);
        axes(z, up, fa);
        turn_of(fa, fb, r);
    }
    memcpy(t->geo, o->geo, sizeof(float) * (size_t)t->ngeo);
    q = t->geo;
    carry(q, 6, r, was.at, s->at); carry(q + 18, 6, r, NULL, NULL); carry(q + 36, 1, r, was.at, s->at);   /* the box, the arrow */
    memcpy(t->p, q + 36, 12);
    q += 39;
    for (k = 0; k < t->marks; k++, q += 42) {
        carry(q, 6, r, was.at, s->at); carry(q + 18, 6, r, NULL, NULL); carry(q + 36, 2, r, was.at, s->at);
    }
    if (t->has & 1) { carry(q, 5, r, was.at, s->at); carry(q + 15, 1, r, NULL, NULL); q += 18; }
    if (t->has & 2) { carry(q, 6, r, was.at, s->at); carry(q + 18, 6, r, NULL, NULL); q += 36; }
    if (t->has & 4) carry_mat(q, r, was.at, s->at);
    memcpy(t->mat, o->mat, sizeof t->mat);
    carry_mat(t->mat, r, was.at, s->at);
    t->spot = *s;
    t->placed = 1;
    /* its paint: as it was, then cut from what's there */
    model = (uint8_t *)malloc(o->nmodel);
    paint = (float *)malloc(sizeof(float) * 3 * (size_t)o->nv);
    if (!model || !paint) { free(model); free(paint); return; }
    memcpy(model, o->model, o->nmodel);
    free(t->model); free(t->paint);
    t->model = model; t->nmodel = o->nmodel;
    t->paint = paint; t->nv = o->nv;
    jg_paint_place(t);
    if (cut) got = jg_cut(t, st, s);
    t->cut = got >= 0;
    if (got >= 0) jg_marks(t, st);              /* m48 */
    t->found = got >= 0 ? got : jg_lies(g, to, st, JG_OFF + 0.15f);
}

int jg_resize(JGraf *g, int to, int from, int type, int like, const JStage *st)
{
    static const int marks[5] = { 1, 1, 3, 6, 10 };
    const JTag *o = &g->tag[from], *l = like >= 0 && g->tag[like].type == type ? &g->tag[like] : NULL;
    JTag *t = &g->tag[to];
    JGSpot s;
    float f[3][3], z[3], up[3], big[3] = { 1, 1, 1 }, w, h, *geo, got;
    const int rest = o->ngeo - 39 - 42 * o->marks;      /* its outline, second box and matrix */
    int k, i;
    if (type < 0 || type > 4 || o->type > 4 || jg_spot(g, from, &s)) return -1;
    if (l) for (i = 0; i < 3; i++) big[i] = sqrtf(dot(l->mat + 4 * i, l->mat + 4 * i));
    if (!(geo = (float *)calloc((size_t)(39 + 42 * marks[type] + rest), sizeof(float)))) return -1;
    memcpy(geo + 39 + 42 * marks[type], o->geo + 39 + 42 * o->marks, sizeof(float) * (size_t)rest);
    free(t->geo);
    t->geo = geo;
    t->ngeo = 39 + 42 * marks[type] + rest;
    t->marks = marks[type];
    t->type = type;
    t->ss = type ? 0 : l && !jg_size(l, &w, &h) ? h : 16;
    if (jg_size(t, &w, &h)) return -1;
    /* its matrix: the way it faced, its middle where it was */
    memcpy(z, o->mat + 8, 12);
    norm(z);
    flatten(o->mat + 4, z, up);
    axes(z, up, f);
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 3; k++) t->mat[4 * i + k] = big[i] * f[i][k];
        t->mat[12 + i] = s.at[i] + 5 * f[2][i] - h / 2 * big[1] * f[1][i];
    }
    if (t->has & 1) for (k = 0; k < 3; k++) geo[39 + 42 * t->marks + 15 + k] = 2 * w * h * big[0] * big[1] * f[2][k];  /* the outline's way: as long as the size is wide, times high */
    t->spot = s;
    t->placed = 1;
    if ((got = jg_cut(t, st, &s)) < 0) return -1;
    t->found = got;
    jg_marks(t, st);
    return 0;
}

/* how far along n from p to the triangle v, either way (or 1e30) */
static float reach(const float p[3], const float n[3], const float *v[3])
{
    float a[3], b[3], q[3], h[3], w[3], det, i, j;
    int k;
    for (k = 0; k < 3; k++) { a[k] = v[1][k] - v[0][k]; b[k] = v[2][k] - v[0][k]; q[k] = p[k] - v[0][k]; }
    cross(n, b, h);
    det = dot(a, h);
    if (fabsf(det) < 1e-9f) return 1e30f;
    i = dot(q, h) / det;
    cross(q, a, w);
    j = dot(n, w) / det;
    if (i < -0.001f || j < -0.001f || i + j > 1.001f) return 1e30f;
    return fabsf(dot(b, w) / det);
}

/* how much of t's paint has one of the n triangles within slack, by area; each of its own is tried at 4 points */
static float on_any(const JTag *t, const float *tri, int n, float slack)
{
    float all = 0, on = 0;
    int i, j, k, q;
    for (i = 0; i + 2 < t->nv; i += 3) {
        const float *p = t->paint + 3 * i;
        float m[3], area = facing(p, m);
        if (area < 1e-6f) continue;
        all += area;
        for (q = 0; q < 4; q++) {
            float at[3];
            for (k = 0; k < 3; k++) at[k] = q == 3 ? (p[k] + p[3 + k] + p[6 + k]) / 3 : 0.7f * p[3 * q + k] + 0.15f * (p[3 * ((q + 1) % 3) + k] + p[3 * ((q + 2) % 3) + k]);
            for (j = 0; j < n; j++) {
                const float *v[3] = { tri + 9 * (size_t)j, tri + 9 * (size_t)j + 3, tri + 9 * (size_t)j + 6 };
                if (reach(at, m, v) <= slack) { on += area / 4; break; }
            }
        }
    }
    return all > 0 ? on / all : 1;
}

float jg_on(const JTag *a, const JTag *b, float slack) { return on_any(a, b->paint, b->nv / 3, slack); }

float jg_lies(const JGraf *g, int tag, const JStage *st, float slack)
{
    const JTag *t = &g->tag[tag];
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, *near = NULL, on;
    int nn = 0, cap = 0, i, k;
    for (i = 0; i < 3 * t->nv; i++) { lo[i % 3] = fminf(lo[i % 3], t->paint[i]); hi[i % 3] = fmaxf(hi[i % 3], t->paint[i]); }
    for (i = 0; i < st->nt; i++) {
        const uint32_t *ix = st->ix + 3 * (size_t)i;
        if (st->tkind[i] >= JST_T_PROP || (st->tpiece && st->tpiece[i] >= 0 && st->pieces[st->tpiece[i]].removed)) continue;
        for (k = 0; k < 3; k++) {
            const float a = st->p[3 * (size_t)ix[0] + k], b = st->p[3 * (size_t)ix[1] + k], c = st->p[3 * (size_t)ix[2] + k];
            if (fmaxf(a, fmaxf(b, c)) < lo[k] - slack || fminf(a, fminf(b, c)) > hi[k] + slack) break;
        }
        if (k < 3) continue;
        if (nn == cap) {
            float *nr = (float *)realloc(near, sizeof(float) * 9 * (size_t)(cap = cap ? 2 * cap : 256));
            if (!nr) break;
            near = nr;
        }
        for (k = 0; k < 3; k++) memcpy(near + 9 * (size_t)nn + 3 * k, st->p + 3 * (size_t)ix[k], 12);
        nn++;
    }
    on = on_any(t, near, nn, slack);
    free(near);
    return on;
}

int jg_box(const JGraf *g, int tag, float c[8][3])
{
    const float *p = g->tag[tag].geo, *n = p + 18;          /* six planes: 0 to 2, and 3 to 5 across from them */
    int q, k;
    for (q = 0; q < 8; q++) {
        const int f[3] = { q & 1 ? 3 : 0, q & 2 ? 4 : 1, q & 4 ? 5 : 2 };
        float x[3][3], d[3], det;
        for (k = 0; k < 3; k++) {
            cross(n + 3 * f[(k + 1) % 3], n + 3 * f[(k + 2) % 3], x[k]);
            d[k] = dot(p + 3 * f[k], n + 3 * f[k]);
        }
        det = dot(n + 3 * f[0], x[0]);
        if (fabsf(det) < 1e-6f) return -1;
        for (k = 0; k < 3; k++) c[q][k] = (d[0] * x[0][k] + d[1] * x[1][k] + d[2] * x[2][k]) / det;
    }
    return 0;
}
