/* m47: a graffiti's paint cut from the stage: see jgcut.h.
 *
 * All in the matrix's space, where the paint faces +z: each of the stage's triangles is clipped to the graffiti's size,
 * what others hide of it is taken away, and the rest is cut at the marks' strips. A vertex: x y z, its mark, and two
 * texture coordinates, whose layout is the same in all of the game's (found on 142 of them):
 *  - the first, the place in the mark texture: even over the whole graffiti;
 *  - the second, how marks meet: u the distance from half its height; v 0 where an even mark is alone, 1 an odd one,
 *    and between two of them the way from one to the other (on the strip of the one more to the right). */
#include "jgcut.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HEAD    0xB4        /* a paint's model: its head, then its vertices, then its indices */
#define VERTEX  32
#define MARK    0x101u      /* a mark's number, as the shader wants it: in each of the two low bytes */
#define FRONT   16.0f        /* surfaces this far in front of the main one are painted too ... */
#define BACK    40.0f       /* ... and this far behind it */
#define SAME    0.2f        /* surfaces closer than this are one on the other: just one is painted */
#define CORNERS 32          /* a piece has 10 at most (add), so what cutting it by another gives fits */
#define PIECES  3000        /* the game's largest has about a thousand triangles */

static const struct Layout {
    float w, h, u0, v0;     /* half its width, its height; the first coordinate's at x 0, y 0 */
    float du, dv;           /* how much of the texture its width and height take */
    float ramp, wide, next; /* where the first mark starts to give way to the second, over how much, and how far to the next */
} layout[5] = {
    { 5,  10, 0.9375f, 0.125f, 0.125f, 0.125f, 0, 0, 0 },       /* SS: some are 16 by 16 */
    { 10, 20, 0.9375f, 0.25f,  0.125f, 0.125f, 0, 0, 0 },
    { 26, 35, 0.6875f, 0.25f,  0.375f, 0.25f,  14, 8, 20 },
    { 48, 48, 0.25f,   0.25f,  0.5f,   0.25f,  264.0f / 7, 48.0f / 7, 120.0f / 7 },
    { 96, 48, 0.5f,    0.25f,  1.0f,   0.25f,  84, 8, 20 }
};

typedef struct { int n; float p[CORNERS][3]; } Poly;
typedef struct { Poly p; float a, b, c; float lo[2], hi[2]; } Face;     /* z = a x + b y + c on it */

static uint32_t u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static float f32(const uint8_t *b) { uint32_t v = u32(b); float f; memcpy(&f, &v, 4); return f; }
static void w32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static void wf(uint8_t *b, float f) { uint32_t v; memcpy(&v, &f, 4); w32(b, v); }

static int layout_of(const JTag *t, struct Layout *l)
{
    if (t->type < 0 || t->type > 4 || !t->model) return -1;
    *l = layout[t->type];
    if (!t->type) {                             /* which SS: by how much of the texture goes by in its height */
        const uint8_t *v = t->ss > 0 ? NULL : t->model + u32(t->model + 0x94);
        const uint32_t n = t->ss > 0 ? 0 : u32(t->model + 0x98);
        uint32_t i;
        float lo = 1e30f, hi = -1e30f, vlo = 0, vhi = 0;
        for (i = 0; i < n; i++, v += VERTEX) {
            const float y = f32(v + 4), c = f32(v + 20);
            if (y < lo) { lo = y; vlo = c; }
            if (y > hi) { hi = y; vhi = c; }
        }
        if (t->ss > 13 || (vlo - vhi > 1e-4f && (hi - lo) * 0.125f / (vlo - vhi) > 13)) { l->w = 8; l->h = 16; }
    }
    return 0;
}

int jg_size(const JTag *t, float *w, float *h)
{
    struct Layout l;
    if (layout_of(t, &l)) return -1;
    *w = l.w; *h = l.h;
    return 0;
}

/* what of p is where k[0] x + k[1] y + k[2] z + k[3] >= 0 */
static void clip(const Poly *p, const float k[4], Poly *o)
{
    Poly r;
    int i, j;
    r.n = 0;
    for (i = 0; i < p->n; i++) {
        const float *a = p->p[i], *b = p->p[(i + 1) % p->n];
        const float da = k[0] * a[0] + k[1] * a[1] + k[2] * a[2] + k[3], db = k[0] * b[0] + k[1] * b[1] + k[2] * b[2] + k[3];
        if (da >= 0 && r.n < CORNERS) memcpy(r.p[r.n++], a, 12);
        if ((da >= 0) != (db >= 0) && r.n < CORNERS) {
            const float s = da / (da - db);
            for (j = 0; j < 3; j++) r.p[r.n][j] = a[j] + (b[j] - a[j]) * s;
            r.n++;
        }
    }
    if (r.n < 3) r.n = 0;
    *o = r;
}

static float area(const Poly *p)                /* seen from the front */
{
    float s = 0;
    int i;
    for (i = 1; i + 1 < p->n; i++)
        s += (p->p[i][0] - p->p[0][0]) * (p->p[i + 1][1] - p->p[0][1]) - (p->p[i][1] - p->p[0][1]) * (p->p[i + 1][0] - p->p[0][0]);
    return s / 2;
}

static void bounds(const Poly *p, float lo[2], float hi[2])
{
    int i, k;
    for (k = 0; k < 2; k++) for (lo[k] = 1e30f, hi[k] = -1e30f, i = 0; i < p->n; i++) { lo[k] = fminf(lo[k], p->p[i][k]); hi[k] = fmaxf(hi[k], p->p[i][k]); }
}

/* a growing list of pieces, up to PIECES */
typedef struct { Poly *p; int n, full; } Pieces;
static void add(Pieces *s, const Poly *p)
{
    if (!p->n || area(p) < 1e-3f) return;
    if (p->n > 10) {                            /* in two */
        const int half = p->n / 2;
        Poly a = *p, b;
        a.n = half + 1;
        b.n = p->n - half + 1;
        memcpy(b.p, p->p + half, sizeof p->p[0] * (size_t)(p->n - half));
        memcpy(b.p[b.n - 1], p->p[0], sizeof p->p[0]);
        add(s, &a); add(s, &b);
        return;
    }
    if (s->n >= PIECES) { s->full = 1; return; }
    s->p[s->n++] = *p;
}

/* the pieces from `from` on (of face f), less what g hides of them; `first`: g wins where they're one on the other */
static void hide(Pieces *s, int from, const Face *f, const Face *g, int first)
{
    const float k[4] = { g->a - f->a, g->b - f->b, 0, g->c - f->c + (first ? SAME : -SAME) };
    Poly in;
    float lo[2], hi[2];
    int i, e, to = s->n;
    clip(&g->p, k, &in);                        /* the part of g that's in front */
    if (!in.n || area(&in) < 1e-3f) return;
    bounds(&in, lo, hi);
    for (i = from; i < to; i++) {
        Poly left = s->p[i], out;
        float plo[2], phi[2];
        bounds(&left, plo, phi);
        if (plo[0] >= hi[0] || phi[0] <= lo[0] || plo[1] >= hi[1] || phi[1] <= lo[1]) continue;
        {                                       /* cut only what is really hidden */
            Poly both = left;
            for (e = 0; e < in.n && both.n; e++) {
                const float *a = in.p[e], *b = in.p[(e + 1) % in.n];
                const float w[4] = { a[1] - b[1], b[0] - a[0], 0, a[0] * b[1] - b[0] * a[1] };
                clip(&both, w, &both);
            }
            if (!both.n || area(&both) < 1e-3f) continue;
        }
        for (e = 0; e < in.n && left.n; e++) {  /* outside each of its edges: kept; what's inside all of them: hidden */
            const float *a = in.p[e], *b = in.p[(e + 1) % in.n];
            const float w[4] = { a[1] - b[1], b[0] - a[0], 0, a[0] * b[1] - b[0] * a[1] };
            const float o[4] = { -w[0], -w[1], 0, -w[3] };
            clip(&left, o, &out);
            add(s, &out);
            clip(&left, w, &left);
        }
        s->p[i].n = 0;
    }
}

/* the stage's surfaces before and behind the graffiti, that face it, in its matrix's space. No props, as the game's
 * paint has none: they can be knocked over */
static Face *faces(const JTag *t, const JStage *st, const struct Layout *l, const JGSpot *s, int *n)
{
    const float *m = t->mat;
    const float sz = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    /* the main surface, z = a x + b y + c, so that a slope is as deep on both sides */
    const float nz = s->n[0] * m[8] + s->n[1] * m[9] + s->n[2] * m[10], tilt = fabsf(nz) < 0.2f * sz ? 0 : -1 / nz;
    const float a0 = tilt * (s->n[0] * m[0] + s->n[1] * m[1] + s->n[2] * m[2]), b0 = tilt * (s->n[0] * m[4] + s->n[1] * m[5] + s->n[2] * m[6]);
    const float at[3] = { s->at[0] - m[12], s->at[1] - m[13], s->at[2] - m[14] };
    const float c0 = (at[0] * m[8] + at[1] * m[9] + at[2] * m[10]) / (sz * sz) - b0 * l->h / 2;
    const float box[6][4] = { { 1, 0, 0, l->w }, { -1, 0, 0, l->w }, { 0, 1, 0, 0 }, { 0, -1, 0, l->h },
                              { -a0, -b0, 1, BACK / sz - c0 }, { a0, b0, -1, c0 + FRONT / sz } };
    float inv[3][3], det;
    Face *f = NULL;
    int i, j, k, cap = 0;
    *n = 0;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) {
            const int a = (i + 1) % 3, b = (i + 2) % 3, c = (j + 1) % 3, d = (j + 2) % 3;
            inv[j][i] = m[4 * a + c] * m[4 * b + d] - m[4 * a + d] * m[4 * b + c];
        }
    det = m[0] * inv[0][0] + m[1] * inv[1][0] + m[2] * inv[2][0];
    if (fabsf(det) < 1e-9f) return NULL;
    for (i = 0; i < st->nt; i++) {
        const uint32_t *ix = st->ix + 3 * (size_t)i;
        Poly p;
        Face q;
        float ar, x1, y1, z1, x2, y2, z2;
        if (st->tkind[i] >= JST_T_PROP || (st->tpiece && st->tpiece[i] >= 0 && st->pieces[st->tpiece[i]].removed)) continue;
        for (p.n = 3, j = 0; j < 3; j++) {
            const float *w = st->p + 3 * (size_t)ix[j], d[3] = { w[0] - m[12], w[1] - m[13], w[2] - m[14] };
            for (k = 0; k < 3; k++) p.p[j][k] = (d[0] * inv[0][k] + d[1] * inv[1][k] + d[2] * inv[2][k]) / det;
        }
        for (k = 0; k < 6; k++) {               /* most are all to one side */
            for (j = 0; j < 3; j++) if (box[k][0] * p.p[j][0] + box[k][1] * p.p[j][1] + box[k][2] * p.p[j][2] + box[k][3] > 0) break;
            if (j == 3) break;
        }
        if (k < 6) continue;
        ar = area(&p);
        if (ar < 0 != (det < 0)) continue;      /* seen from behind */
        if (fabsf(ar) < 1e-5f) continue;
        x1 = p.p[1][0] - p.p[0][0]; y1 = p.p[1][1] - p.p[0][1]; z1 = p.p[1][2] - p.p[0][2];
        x2 = p.p[2][0] - p.p[0][0]; y2 = p.p[2][1] - p.p[0][1]; z2 = p.p[2][2] - p.p[0][2];
        q.a = (z1 * y2 - z2 * y1) / (2 * ar);
        q.b = (x1 * z2 - x2 * z1) / (2 * ar);
        q.c = p.p[0][2] - q.a * p.p[0][0] - q.b * p.p[0][1];
        for (k = 0; k < 6 && p.n; k++) clip(&p, box[k], &p);
        if (!p.n || area(&p) < 1e-3f) continue;
        q.p = p;
        bounds(&p, q.lo, q.hi);
        if (*n == cap) {
            Face *nf = (Face *)realloc(f, sizeof *f * (size_t)(cap = cap ? 2 * cap : 128));
            if (!nf) { free(f); *n = 0; return NULL; }
            f = nf;
        }
        f[(*n)++] = q;
    }
    return f;
}

/* the paint being written: its vertices, each once */
typedef struct { uint8_t *v; uint16_t *ix; int nv, ni, cap; int *hash; int nhash; float off; } Out;

static void corner(Out *o, const struct Layout *l, const float p[3], int mark, int ramp)
{
    uint8_t b[VERTEX];
    const float half = fabsf(p[1] / l->h - 0.5f);
    float v2 = (float)(mark & 1);
    uint32_t h = 2166136261u;
    int i;
    if (ramp) {
        v2 = (l->ramp - l->next * (float)mark - p[0]) / l->wide;
        v2 = v2 < 0 ? 0 : v2 > 1 ? 1 : v2;
        if (mark & 1) v2 = 1 - v2;
    }
    wf(b, p[0]); wf(b + 4, p[1]); wf(b + 8, p[2] + o->off);
    w32(b + 12, MARK * (uint32_t)mark);
    wf(b + 16, l->u0 - l->du * p[0] / (2 * l->w));
    wf(b + 20, l->v0 - l->dv * p[1] / l->h);
    wf(b + 24, half > 0.5f ? 0.5f : half); wf(b + 28, v2);
    for (i = 0; i < VERTEX; i++) h = (h ^ b[i]) * 16777619u;
    for (i = (int)(h % (uint32_t)o->nhash); o->hash[i]; i = (i + 1) % o->nhash)
        if (!memcmp(o->v + VERTEX * (size_t)(o->hash[i] - 1), b, VERTEX)) { o->ix[o->ni++] = (uint16_t)(o->hash[i] - 1); return; }
    memcpy(o->v + VERTEX * (size_t)o->nv, b, VERTEX);
    o->hash[i] = ++o->nv;
    o->ix[o->ni++] = (uint16_t)(o->nv - 1);
}

/* a piece cut at half the height and at the marks' strips. 0, or -1 no room */
static int strips(Out *o, const struct Layout *l, int marks, const Poly *p)
{
    int s, half, i;
    const int n = l->next > 0 ? 2 * marks - 1 : 1;      /* a mark, the way to the next, the next ... */
    for (half = 0; half < 2; half++) {
        const float side[4] = { 0, half ? 1.0f : -1.0f, 0, half ? -l->h / 2 : l->h / 2 };
        Poly q;
        clip(p, side, &q);
        for (s = 0; s < n && q.n; s++) {
            const int mark = s / 2, ramp = s & 1;
            const float start = l->ramp - l->next * (float)mark;                /* where this mark gives way */
            const float hi = ramp ? start : start + l->next - l->wide, lo = ramp ? start - l->wide : start;
            const float right[4] = { -1, 0, 0, hi }, left[4] = { 1, 0, 0, -lo };
            Poly r = q;
            if (s > 0) clip(&r, right, &r);
            if (s + 1 < n && r.n) clip(&r, left, &r);
            if (!r.n || area(&r) < 1e-4f) continue;
            for (i = 1; i + 1 < r.n; i++) {
                if (o->nv + 3 > o->cap || o->ni + 3 > 3 * o->cap) return -1;
                corner(o, l, r.p[0], mark, ramp); corner(o, l, r.p[i], mark, ramp); corner(o, l, r.p[i + 1], mark, ramp);
            }
        }
    }
    return 0;
}

/* t gets the new paint: its model as the .dat has it, and its triangles in the world */
static int finish(JTag *t, const Out *o)
{
    const uint32_t size = HEAD + VERTEX * (uint32_t)o->nv + 2 * (uint32_t)o->ni;
    uint8_t *m = (uint8_t *)malloc(size);
    float *w = (float *)malloc(sizeof(float) * 3 * (size_t)o->ni), lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, r = 0;
    int i, k;
    if (!m || !w) { free(m); free(w); return -1; }
    memcpy(m, t->model, HEAD);
    memcpy(m + HEAD, o->v, VERTEX * (size_t)o->nv);
    for (i = 0; i < o->ni; i++) { m[HEAD + VERTEX * o->nv + 2 * i] = (uint8_t)o->ix[i]; m[HEAD + VERTEX * o->nv + 2 * i + 1] = (uint8_t)(o->ix[i] >> 8); }
    w32(m + 0x94, HEAD); w32(m + 0x98, (uint32_t)o->nv);
    w32(m + 0xA4, HEAD + VERTEX * (uint32_t)o->nv); w32(m + 0xA8, (uint32_t)o->ni);
    for (i = 0; i < o->nv; i++)                 /* the ball round it */
        for (k = 0; k < 3; k++) { const float v = f32(o->v + VERTEX * (size_t)i + 4 * k); lo[k] = fminf(lo[k], v); hi[k] = fmaxf(hi[k], v); }
    for (i = 0; i < o->nv; i++) {
        float d = 0;
        for (k = 0; k < 3; k++) { const float v = f32(o->v + VERTEX * (size_t)i + 4 * k) - (lo[k] + hi[k]) / 2; d += v * v; }
        r = fmaxf(r, d);
    }
    for (k = 0; k < 3; k++) wf(m + 0x10 + 4 * k, (lo[k] + hi[k]) / 2);
    wf(m + 0x1C, sqrtf(r));
    free(t->model); free(t->paint);
    t->model = m; t->nmodel = size;
    t->paint = w; t->nv = o->ni;
    jg_paint_place(t);
    return 0;
}

float jg_cut(JTag *t, const JStage *st, const JGSpot *at)
{
    struct Layout l;
    Pieces s;
    Out o;
    Face *f;
    float found = 0;
    int n, i, j, bad = 0;
    if (layout_of(t, &l)) return -1;
    f = faces(t, st, &l, at, &n);
    memset(&s, 0, sizeof s);
    memset(&o, 0, sizeof o);
    o.off = JG_OFF / sqrtf(t->mat[8] * t->mat[8] + t->mat[9] * t->mat[9] + t->mat[10] * t->mat[10]);
    o.cap = 4 * PIECES; o.nhash = 2 * o.cap + 1;
    s.p = (Poly *)malloc(sizeof(Poly) * PIECES);
    o.v = (uint8_t *)malloc(VERTEX * (size_t)o.cap);
    o.ix = (uint16_t *)malloc(sizeof(uint16_t) * 3 * (size_t)o.cap);
    o.hash = (int *)calloc((size_t)o.nhash, sizeof(int));
    if (!f || !s.p || !o.v || !o.ix || !o.hash) bad = 1;
    for (i = 0; i < n && !bad; i++) {
        s.n = 0;
        add(&s, &f[i].p);
        for (j = 0; j < n && s.n; j++)
            if (j != i && f[j].lo[0] < f[i].hi[0] && f[j].hi[0] > f[i].lo[0] && f[j].lo[1] < f[i].hi[1] && f[j].hi[1] > f[i].lo[1])
                hide(&s, 0, &f[i], &f[j], j < i);
        for (j = 0; j < s.n && !bad; j++) if (s.p[j].n) { found += area(&s.p[j]); bad = strips(&o, &l, t->marks, &s.p[j]) != 0; }
        bad |= s.full;
    }
    if (!bad && (!o.ni || finish(t, &o))) bad = 1;
    free(f); free(s.p); free(o.v); free(o.ix); free(o.hash);
    return bad ? -1 : found / (2 * l.w * l.h);
}
