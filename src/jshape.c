/* m60: a stage's collision, and what is seen, reshaped: see jshape.h */
#include "jshape.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define VERTS 256                               /* the most corners a collision model of the game's has (a triangle could name 1024) */
#define LIP 2.0f                                /* a cut starts this much before the box's front: walls aren't quite flat */
#define EPS 0.05f

static uint32_t rd(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static void wr(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static float rf(const uint8_t *b) { float f; memcpy(&f, b, 4); return f; }

static int put(JBytes *o, const void *d, size_t n)
{
    uint8_t *p = (uint8_t *)realloc(o->p, o->n + n + 1);
    if (!p) return -1;
    o->p = p;
    memcpy(p + o->n, d, n);
    o->n += n;
    return 0;
}

/* ---- the box ---- */

static void axes(const JSBox *x, float r[3], float f[3])
{
    const float a = x->yaw * 3.14159265f / 180;
    r[0] = cosf(a); r[1] = 0; r[2] = -sinf(a);
    f[0] = sinf(a); f[1] = 0; f[2] = cosf(a);
}
static void place(const JSBox *x, float right, float up, float deep, float out[3])
{
    float r[3], f[3];
    int k;
    axes(x, r, f);
    for (k = 0; k < 3; k++) out[k] = x->at[k] + r[k] * right + f[k] * deep + (k == 1 ? up : 0);
}
void jsh_corners(const JSBox *x, float v[8][3])
{
    int i;
    for (i = 0; i < 8; i++) place(x, (i & 1 ? 0.5f : -0.5f) * x->w, i & 2 ? x->h : 0, i & 4 ? x->d : 0, v[i]);
}

/* the box's sides, each four corners seen anticlockwise; what they are to skate on */
typedef struct { float p[4][3], n[3], at[4][2]; int surf; } Side;       /* at: a corner's place on it, for its texture */
static int sides_of(const JSBox *x, int kind, Side s[6])
{
    static const struct { uint8_t c[4]; uint8_t u, v, surf; } in[6] = {     /* corners as jsh_corners', the axes its texture goes along; seen from inside */
        { { 0, 4, 5, 1 }, 0, 2, 1 }, { { 2, 3, 7, 6 }, 0, 2, 0 }, { { 0, 2, 6, 4 }, 2, 1, 4 }, { { 1, 5, 7, 3 }, 2, 1, 4 }, { { 4, 6, 7, 5 }, 0, 1, 4 }, { { 0, 1, 3, 2 }, 0, 1, 4 },
    };
    const int n = kind == JSH_OPEN ? 4 : kind == JSH_CLOSED ? 5 : kind == JSH_BLOCK ? 6 : 0;
    const float size[3] = { x->w, x->h, x->d };
    float v[8][3];
    int i, j, k;
    jsh_corners(x, v);
    for (i = 0; i < n; i++) {
        float a[3], b[3], l;
        for (j = 0; j < 4; j++) {
            const int c = in[i].c[kind == JSH_BLOCK ? 3 - j : j];
            memcpy(s[i].p[j], v[c], 12);
            s[i].at[j][0] = (float)(c >> in[i].u & 1) * size[in[i].u];
            s[i].at[j][1] = (float)(c >> in[i].v & 1) * size[in[i].v];
        }
        for (k = 0; k < 3; k++) { a[k] = s[i].p[1][k] - s[i].p[0][k]; b[k] = s[i].p[2][k] - s[i].p[0][k]; }
        s[i].n[0] = a[1] * b[2] - a[2] * b[1]; s[i].n[1] = a[2] * b[0] - a[0] * b[2]; s[i].n[2] = a[0] * b[1] - a[1] * b[0];
        l = sqrtf(s[i].n[0] * s[i].n[0] + s[i].n[1] * s[i].n[1] + s[i].n[2] * s[i].n[2]);
        for (k = 0; k < 3; k++) s[i].n[k] = l > 0 ? s[i].n[k] / l : 0;
        s[i].surf = s[i].n[1] > 0.5f ? 1 : s[i].n[1] < -0.5f ? 256 : 4;
    }
    return n;
}

/* a triangle's parts outside the box: up to 6 pieces of up to 9 corners, each by how much of the triangle's three it is */
typedef struct { float w[9][3]; int n; } Part;
typedef struct { float o[3], r[3], f[3], lo[3], hi[3]; int floors; } Cut;
static Cut cut_of(const JSBox *x, int sides)
{
    Cut c;
    memcpy(c.o, x->at, 12);
    axes(x, c.r, c.f);
    c.lo[0] = -x->w / 2; c.hi[0] = x->w / 2;
    c.lo[1] = 0; c.hi[1] = x->h;
    c.lo[2] = -LIP; c.hi[2] = x->d;
    c.floors = sides != JSH_NONE;
    return c;
}
/* how many parts; -1 it isn't in the box */
static int cut_tri(const Cut *c, const float *const p[3], Part out[6])
{
    float q[3][3], lo[3] = { c->lo[0], c->lo[1], c->lo[2] }, n[3], l;
    Part in;
    int i, k, s, np = 0;
    for (i = 0; i < 3; i++) {                   /* in the box's own directions */
        const float d[3] = { p[i][0] - c->o[0], p[i][1] - c->o[1], p[i][2] - c->o[2] };
        q[i][0] = d[0] * c->r[0] + d[2] * c->r[2];
        q[i][1] = d[1];
        q[i][2] = d[0] * c->f[0] + d[2] * c->f[2];
    }
    {
        float a[3], b[3];
        for (k = 0; k < 3; k++) { a[k] = q[1][k] - q[0][k]; b[k] = q[2][k] - q[0][k]; }
        n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0];
        l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l < 1e-6f) return -1;
    }
    if (n[1] / l > 0.7f) {                      /* a floor: what's before the box stays; in it, one goes only for the box's own */
        if (!c->floors) return -1;
        lo[2] = 0; lo[1] = -1;
    }
    for (k = 0; k < 3; k++)
        if (fmaxf(q[0][k], fmaxf(q[1][k], q[2][k])) < lo[k] + EPS || fminf(q[0][k], fminf(q[1][k], q[2][k])) > c->hi[k] - EPS) return -1;
    memset(&in, 0, sizeof in);
    in.n = 3;
    for (i = 0; i < 3; i++) in.w[i][i] = 1;
    for (s = 0; s < 6; s++) {                   /* by each side: what's past it is kept, the rest goes on to the next */
        Part a = { { { 0 } }, 0 }, b = { { { 0 } }, 0 };
        float dist[9], most = 0;
        for (i = 0; i < in.n; i++) {
            const float at = in.w[i][0] * q[0][s / 2] + in.w[i][1] * q[1][s / 2] + in.w[i][2] * q[2][s / 2];
            dist[i] = s & 1 ? at - c->hi[s / 2] : lo[s / 2] - at;
            if (fabsf(dist[i]) < 0.001f) dist[i] = 0;
            most = fmaxf(most, dist[i]);
        }
        if (most <= 0) continue;
        for (i = 0; i < in.n; i++) {
            const int j = (i + 1) % in.n;
            if (dist[i] >= 0) memcpy(a.w[a.n++], in.w[i], 12);
            if (dist[i] <= 0) memcpy(b.w[b.n++], in.w[i], 12);
            if ((dist[i] > 0 && dist[j] < 0) || (dist[i] < 0 && dist[j] > 0)) {
                const float t = dist[i] / (dist[i] - dist[j]);
                for (k = 0; k < 3; k++) a.w[a.n][k] = b.w[b.n][k] = in.w[i][k] + (in.w[j][k] - in.w[i][k]) * t;
                a.n++; b.n++;
            }
        }
        if (a.n >= 3) out[np++] = a;
        if (b.n < 3) return -1;
        in = b;
    }
    {                                           /* what's in it is no more than a line */
        float x[3], y[3], z[3], area = 0;
        for (i = 1; i + 1 < in.n; i++) {
            for (k = 0; k < 3; k++) {
                x[k] = in.w[0][0] * q[0][k] + in.w[0][1] * q[1][k] + in.w[0][2] * q[2][k];
                y[k] = in.w[i][0] * q[0][k] + in.w[i][1] * q[1][k] + in.w[i][2] * q[2][k] - x[k];
                z[k] = in.w[i + 1][0] * q[0][k] + in.w[i + 1][1] * q[1][k] + in.w[i + 1][2] * q[2][k] - x[k];
            }
            area += fabsf(y[1] * z[2] - y[2] * z[1]) + fabsf(y[2] * z[0] - y[0] * z[2]) + fabsf(y[0] * z[1] - y[1] * z[0]);
        }
        if (area < 0.01f) return -1;
    }
    return np;
}
static int tiny(const Part *p, int i, const float *const v[3])      /* the i-th triangle of its fan is nothing */
{
    float c[3][3], a[3], b[3];
    const int at[3] = { 0, i, i + 1 };
    int j, k;
    for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) c[j][k] = p->w[at[j]][0] * v[0][k] + p->w[at[j]][1] * v[1][k] + p->w[at[j]][2] * v[2][k];
    for (k = 0; k < 3; k++) { a[k] = c[1][k] - c[0][k]; b[k] = c[2][k] - c[0][k]; }
    return fabsf(a[1] * b[2] - a[2] * b[1]) + fabsf(a[2] * b[0] - a[0] * b[2]) + fabsf(a[0] * b[1] - a[1] * b[0]) < 1e-4f;
}

/* ---- the collision ---- */

static void world(const JCModel *m, const float l[3], float out[3])
{
    float h[22];
    int k;
    memcpy(h, m->head, 88);
    for (k = 0; k < 3; k++) out[k] = (float)((double)h[18 + k] + (double)l[0] * h[6 + k] + (double)l[1] * h[10 + k] + (double)l[2] * h[14 + k]);
}
static void corner(const JSBin *b, const JCModel *m, uint32_t i, float out[3])
{
    float l[3];
    memcpy(l, b->vs[m->vset].p + 16 * (size_t)i, 12);
    world(m, l, out);
}
static int tris(const JSBin *b, int m) { return (int)(b->ts[b->cm[m].tset].n / 8); }
static int verts(const JSBin *b, int m) { return (int)(b->vs[b->cm[m].vset].n / 16); }
static int named(const JSBin *b, int m, int t, uint32_t c[3])       /* a triangle's corners' numbers; 0 they're all there */
{
    const uint32_t w = rd(b->ts[b->cm[m].tset].p + 8 * (size_t)t);
    c[0] = w & 1023; c[1] = w >> 10 & 1023; c[2] = w >> 20 & 1023;
    return (int)c[0] >= verts(b, m) || (int)c[1] >= verts(b, m) || (int)c[2] >= verts(b, m) ? -1 : 0;
}

/* a triangle's second word with which of its corners is least and most each way (jsbuild.h) */
static uint32_t noted(uint32_t w, float p[3][3])
{
    int k, j;
    w &= ~(0xFFFu << 16);
    for (k = 0; k < 3; k++) {
        int mn = 0, mx = 0;
        for (j = 1; j < 3; j++) { if (p[j][k] < p[mn][k]) mn = j; if (p[j][k] > p[mx][k]) mx = j; }
        w |= (uint32_t)mn << (16 + 4 * k) | (uint32_t)mx << (18 + 4 * k);
    }
    return w;
}

/* a list of its own for model m, where another has the same one; 0, -1 */
static int own(JSBin *b, int m, int corners)
{
    JBytes **all = corners ? &b->vs : &b->ts, *na;
    int *n = corners ? &b->nvs : &b->nts, *mine = corners ? &b->cm[m].vset : &b->cm[m].tset, i;
    for (i = 0; i < b->ncm; i++) if (i != m && (corners ? b->cm[i].vset : b->cm[i].tset) == *mine) break;
    if (i == b->ncm) return 0;
    if (!(na = (JBytes *)realloc(*all, sizeof *na * (size_t)(*n + 1)))) return -1;
    *all = na;
    memset(&na[*n], 0, sizeof *na);
    if (put(&na[*n], na[*mine].p, na[*mine].n)) return -1;
    *mine = (*n)++;
    return 0;
}

/* one more model, empty, after model `like` in its area, placed as it is (or where the world is). Its number, -1 */
static int model_new(JSBin *b, int like, int plain)
{
    JCModel *nc = (JCModel *)realloc(b->cm, sizeof *nc * (size_t)(b->ncm + 1));
    JBytes *nv, *nt;
    int i;
    if (!nc) return -1;
    b->cm = nc;
    if (!(nv = (JBytes *)realloc(b->vs, sizeof *nv * (size_t)(b->nvs + 1)))) return -1;
    b->vs = nv;
    if (!(nt = (JBytes *)realloc(b->ts, sizeof *nt * (size_t)(b->nts + 1)))) return -1;
    b->ts = nt;
    memset(&nv[b->nvs], 0, sizeof *nv); memset(&nt[b->nts], 0, sizeof *nt);
    if (put(&nv[b->nvs], "", 0) || put(&nt[b->nts], "", 0)) return -1;
    memmove(&nc[like + 2], &nc[like + 1], sizeof *nc * (size_t)(b->ncm - like - 1));
    nc[like + 1] = nc[like];
    nc[like + 1].vset = b->nvs++; nc[like + 1].tset = b->nts++;
    b->ncm++;
    if (plain) {
        float h[16];
        for (i = 0; i < 16; i++) h[i] = i % 5 ? 0.0f : 1.0f;
        memcpy(nc[like + 1].head + 24, h, 64);
    }
    for (i = 0; i < b->nca; i++) {
        JCArea *a = &b->ca[i];
        if (a->count && like >= a->first && like < a->first + a->count) a->count++;
        else if (a->first > like) a->first++;
    }
    return like + 1;
}

/* a model's box round what it has now, and its area's grown to hold it */
static void boxed(JSBin *b, int m)
{
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, a[6], p[3];
    int i, k, n = verts(b, m);
    if (!n) return;
    for (i = 0; i < n; i++) {
        corner(b, &b->cm[m], (uint32_t)i, p);
        for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], p[k]); hi[k] = fmaxf(hi[k], p[k]); }
    }
    memcpy(b->cm[m].head, lo, 12); memcpy(b->cm[m].head + 12, hi, 12);
    for (i = 0; i < b->nca; i++) {
        if (!b->ca[i].count || m < b->ca[i].first || m >= b->ca[i].first + b->ca[i].count) continue;
        memcpy(a, b->ca[i].box, 24);
        for (k = 0; k < 3; k++) { a[k] = fminf(a[k], lo[k]); a[3 + k] = fmaxf(a[3 + k], hi[k]); }
        memcpy(b->ca[i].box, a, 24);
    }
}

int jsh_delete(JSBin *b, const JSFace *f, int n)
{
    int m, i;
    for (m = 0; m < b->ncm; m++) {
        const int nt = tris(b, m);
        uint8_t *gone = NULL;
        JBytes *t;
        size_t o = 0;
        for (i = 0; i < n; i++) {
            if (f[i].model != m || f[i].tri < 0 || f[i].tri >= nt) continue;
            if (!gone && !(gone = (uint8_t *)calloc((size_t)nt, 1))) return -1;
            gone[f[i].tri] = 1;
        }
        if (!gone) continue;
        if (own(b, m, 0)) { free(gone); return -1; }
        t = &b->ts[b->cm[m].tset];
        for (i = 0; i < nt; i++) if (!gone[i]) { memmove(t->p + o, t->p + 8 * (size_t)i, 8); o += 8; }
        t->n = o;
        free(gone);
    }
    return 0;
}

int jsh_move(JSBin *b, const float from[3], const float to[3])
{
    int m, i, k, changed = 0;
    for (m = 0; m < b->ncm; m++) {
        uint8_t hit[1024] = { 0 };
        float h[22], p[3], d[3], l[3], det;
        const int n = verts(b, m) < 1024 ? verts(b, m) : 1024;
        int any = 0;
        for (i = 0; i < n; i++) {
            corner(b, &b->cm[m], (uint32_t)i, p);
            hit[i] = fabsf(p[0] - from[0]) < 0.02f && fabsf(p[1] - from[1]) < 0.02f && fabsf(p[2] - from[2]) < 0.02f;
            any |= hit[i];
        }
        if (!any) continue;
        if (own(b, m, 1) || own(b, m, 0)) return -1;
        memcpy(h, b->cm[m].head, 88);           /* back through its three rows */
        for (k = 0; k < 3; k++) d[k] = to[k] - h[18 + k];
#define DET(a, b_, c) ((a)[0] * ((b_)[1] * (c)[2] - (b_)[2] * (c)[1]) - (a)[1] * ((b_)[0] * (c)[2] - (b_)[2] * (c)[0]) + (a)[2] * ((b_)[0] * (c)[1] - (b_)[1] * (c)[0]))
        det = DET(h + 6, h + 10, h + 14);
        if (fabsf(det) < 1e-6f) continue;
        l[0] = DET(d, h + 10, h + 14) / det; l[1] = DET(h + 6, d, h + 14) / det; l[2] = DET(h + 6, h + 10, d) / det;
        for (i = 0; i < n; i++) if (hit[i]) memcpy(b->vs[b->cm[m].vset].p + 16 * (size_t)i, l, 12);
        for (i = 0; i < tris(b, m); i++) {
            uint8_t *t = b->ts[b->cm[m].tset].p + 8 * (size_t)i;
            uint32_t c[3];
            float q[3][3];
            if (named(b, m, i, c) || !(hit[c[0]] || hit[c[1]] || hit[c[2]])) continue;
            for (k = 0; k < 3; k++) corner(b, &b->cm[m], c[k], q[k]);
            wr(t + 4, noted(rd(t + 4), q));
            changed++;
        }
        boxed(b, m);
    }
    return changed;
}

/* triangle (three corners, as in the model's own list) put in the model *m, or one more like it when that's full. 0, -1 */
static int tri_put(JSBin *b, int *m, float l[3][3], uint32_t flags)
{
    uint8_t v[16] = { 0 }, t[8];
    uint32_t w = 0;
    float p[3][3];
    int k, i, n = verts(b, *m);
    if (n + 3 > VERTS) {
        if ((k = model_new(b, *m, 0)) < 0) return -1;
        *m = k; n = 0;
    }
    for (k = 0; k < 3; k++) {
        for (i = 0; i < n; i++) if (!memcmp(b->vs[b->cm[*m].vset].p + 16 * (size_t)i, l[k], 12)) break;
        if (i == n) {
            memcpy(v, l[k], 12);
            if (put(&b->vs[b->cm[*m].vset], v, 16)) return -1;
            n++;
        }
        w |= (uint32_t)i << (10 * k);
        world(&b->cm[*m], l[k], p[k]);
    }
    wr(t, w); wr(t + 4, noted(flags, p));
    return put(&b->ts[b->cm[*m].tset], t, 8);
}

int jsh_box(JSBin *b, const JSBox *x, int sides, int like)
{
    const Cut c = cut_of(x, sides);
    float v[8][3], lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    int m, i, j, k, q, ntri = 0;
    Side s[6];
    Part part[6];
    jsh_corners(x, v);
    for (i = 0; i < 8; i++) for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], v[i][k] - LIP - 1); hi[k] = fmaxf(hi[k], v[i][k] + LIP + 1); }
    for (m = 0; m < b->ncm && sides != JSH_BLOCK; m++) {
        float bx[6];
        const int nt = tris(b, m);
        int into = m, any = 0;
        JBytes was = { NULL, 0 };
        memcpy(bx, b->cm[m].head, 24);
        for (k = 0; k < 3; k++) if (bx[k] > hi[k] || bx[3 + k] < lo[k]) break;
        if (k < 3) continue;
        for (i = 0; i < nt; i++) {
            uint32_t cn[3], w1;
            float p[3][3], l[3][3], r[3][3];
            const float *pp[3] = { p[0], p[1], p[2] };
            int np;
            if (named(b, m, i, cn)) continue;
            for (k = 0; k < 3; k++) corner(b, &b->cm[m], cn[k], p[k]);
            if ((np = cut_tri(&c, pp, part)) < 0) continue;
            if (!any) {                         /* its first: the triangles as they were are read from a copy */
                if (own(b, m, 1) || own(b, m, 0) || put(&was, b->ts[b->cm[m].tset].p, 8 * (size_t)nt)) return -1;
                any = 1;
            }
            for (k = 0; k < 3; k++) memcpy(l[k], b->vs[b->cm[m].vset].p + 16 * (size_t)cn[k], 12);
            w1 = rd(was.p + 8 * (size_t)i + 4);
            memset(was.p + 8 * (size_t)i, 0xFF, 8);         /* it goes */
            ntri++;
            for (q = 0; q < np; q++)
                for (j = 1; j + 1 < part[q].n; j++) {
                    const int at[3] = { 0, j, j + 1 };
                    int e, z;
                    if (tiny(&part[q], j, pp)) continue;
                    for (e = 0; e < 3; e++) for (z = 0; z < 3; z++)
                        r[e][z] = part[q].w[at[e]][0] * l[0][z] + part[q].w[at[e]][1] * l[1][z] + part[q].w[at[e]][2] * l[2][z];
                    if (tri_put(b, &into, r, w1)) { free(was.p); return -1; }
                }
        }
        if (any) {                              /* its old ones less those cut, then the parts */
            JBytes *t = &b->ts[b->cm[m].tset];
            size_t o = 0;
            for (i = 0; i < nt; i++) if (rd(was.p + 8 * (size_t)i + 4) != 0xFFFFFFFFu) { memcpy(t->p + o, was.p + 8 * (size_t)i, 8); o += 8; }
            memmove(t->p + o, t->p + 8 * (size_t)nt, t->n - 8 * (size_t)nt);
            t->n -= 8 * (size_t)nt - o;
            for (i = m + 1; i <= into; i++) boxed(b, i);
            if (like > m) like += into - m;
            m = into;
        }
        free(was.p);
    }
    if (sides && like >= 0 && like < b->ncm) {
        const int n = sides_of(x, sides, s);
        if ((m = model_new(b, like, 1)) < 0) return -1;
        for (i = 0; i < n; i++) {
            if (sides != JSH_BLOCK && s[i].surf == 1)       /* the floor a little out of it, so nothing falls between */
                for (j = 0; j < 4; j++) if (s[i].at[j][1] == 0) for (k = 0; k < 3; k++) s[i].p[j][k] -= LIP * c.f[k];
            for (q = 0; q < 2; q++) {
                float l[3][3];
                memcpy(l[0], s[i].p[0], 12); memcpy(l[1], s[i].p[1 + q], 12); memcpy(l[2], s[i].p[2 + q], 12);
                if (tri_put(b, &m, l, (uint32_t)s[i].surf)) return -1;
                ntri++;
            }
        }
        boxed(b, m);
    }
    return ntri;
}

/* six points and six ways out of the box they make */
static int inside(const uint8_t *r, const float at[3])
{
    int i;
    for (i = 0; i < 6; i++) {
        const uint8_t *p = r + 12 * i, *n = r + 72 + 12 * i;
        if ((at[0] - rf(p)) * rf(n) + (at[1] - rf(p + 4)) * rf(n + 4) + (at[2] - rf(p + 8)) * rf(n + 8) > 0) return 0;
    }
    return 1;
}
static int area_at(const JSBin *b, const float at[3])       /* as the game finds it: in its box, and in one of its parts' */
{
    int i;
    size_t k;
    for (i = 0; i < b->nva; i++)
        if (inside(b->va[i].rec, at)) for (k = 0; k < b->va[i].port.n / 144; k++) if (inside(b->va[i].port.p + 144 * k, at)) return i;
    return -1;
}

/* area `to` sees all that's in `seen` too (a byte each). 1 it didn't, 0 it did, -1 */
static int sees(JSBin *b, int to, const uint8_t *seen)
{
    JBytes *v = &b->va[to].vis;
    uint8_t has[256] = { 0 }, w[4];
    size_t k;
    int i, more = 0;
    for (k = 0; k + 4 <= v->n; k += 4) if (rd(v->p + k) < 256) has[rd(v->p + k)] = 1;
    for (i = 0; i < 256; i++) {
        if (!seen[i] || has[i]) continue;
        wr(w, (uint32_t)i);
        if (put(v, w, 4)) return -1;
        more = 1;
    }
    return more;
}

int jsh_area(JSBin *b, const JSBox *x)
{
    float at[3], r[3], f[3], v[8][3], rec[36];
    uint8_t seen[256] = { 0 }, in[256] = { 0 };
    int i, k, from = -1, none = 0, changed = 0;
    size_t j;
    JBytes *np;
    JVArea *nv;
    if (!b->nva || b->nva > 256) return 0;
    for (i = 0; i < 8; i++) {                               /* what is seen from before it */
        int a;
        place(x, 0, x->h * 0.6f, -4 - 12.0f * (float)i, at);
        if ((a = area_at(b, at)) < 0) continue;
        from = a;                                           /* the farthest's light: the nearest can be the wall's other side */
        for (j = 0; j + 4 <= b->va[a].vis.n; j += 4) if (rd(b->va[a].vis.p + j) < 256) seen[rd(b->va[a].vis.p + j)] = 1;
    }
    if (from < 0) return 0;
    for (i = 0; i < 45; i++) {
        place(x, ((float)(i % 3) - 1) * 0.45f * x->w, ((float)(i / 3 % 3) * 0.45f + 0.05f) * x->h, ((float)(i / 9) * 0.24f + 0.01f) * x->d, at);
        k = area_at(b, at);
        if (k < 0) none = 1; else in[k] = 1;
    }
    for (i = 0; i < b->nva; i++) if (in[i]) { if ((k = sees(b, i, seen)) < 0) return -1; changed |= k; }
    if (!none) return changed;
    if (b->nva >= 256) return -1;                           /* the game's list of what is seen has no more */
    if (!(np = (JBytes *)realloc(b->pl, sizeof *np * (size_t)(b->nva + 1)))) return -1;
    b->pl = np;
    if (!(nv = (JVArea *)realloc(b->va, sizeof *nv * (size_t)(b->nva + 1)))) return -1;
    b->va = nv;
    memset(&np[b->nva], 0, sizeof *np); memset(&nv[b->nva], 0, sizeof *nv);
    memcpy(nv[b->nva].rec, nv[from].rec, 340);
    axes(x, r, f);
    jsh_corners(x, v);
    for (i = 0; i < 6; i++)                                 /* the box, 4 wider all round: the last area, so it's only for places in no other */
        for (k = 0; k < 3; k++) {
            const float n = (i & 1 ? 1.0f : -1.0f) * (i / 2 == 0 ? r[k] : i / 2 == 1 ? (float)(k == 1) : f[k]);
            rec[3 * i + k] = v[i & 1 ? 7 : 0][k] + 4 * n;
            rec[18 + 3 * i + k] = n;
        }
    memcpy(nv[b->nva].rec, rec, 144);
    if (put(&np[b->nva], "", 0) || put(&nv[b->nva].port, rec, 144) || sees(b, b->nva, seen) < 0) return -1;
    for (i = 0; i < 4; i++) {
        if (!nv[from].exn[i]) continue;
        if (put(&nv[b->nva].ex[i], nv[from].ex[i].p, nv[from].ex[i].n)) return -1;
        nv[b->nva].exn[i] = nv[from].exn[i];
    }
    b->nva++;
    return 1;
}

/* ---- what is seen ---- */

static int floats(uint32_t fvf, uint32_t size, int at)      /* a corner's 4 bytes at `at`: 1 a number to go between two, 0 a colour */
{
    const uint32_t col = 12 + (fvf & 0x10 ? 12 : 0);
    (void)size;
    return !((fvf & 0x40 && (uint32_t)at == col) || (fvf & 0x80 && (uint32_t)at == col + (fvf & 0x40 ? 4 : 0)));
}
static void ball_grow(uint8_t *s, const float p[3])
{
    const float d[3] = { p[0] - rf(s), p[1] - rf(s + 4), p[2] - rf(s + 8) }, r = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * 1.001f + 0.01f;
    if (r > rf(s + 12)) memcpy(s + 12, &r, 4);
}

/* one stage model's block. How many triangles changed, -1 */
static int seen(JBytes *blk, const Cut *c, const JSBox *x, int sides, const JSLook *look)
{
    const uint32_t ntex = rd(blk->p + 16);
    const size_t D = 20 + 4 * (size_t)ntex, B = D + 16;
    uint32_t mh, vo, vc, fvf, vs, io, ic, strip, go, gc, g, i;
    JBytes v = { NULL, 0 }, ix = { NULL, 0 };
    uint32_t *gn = NULL, *gf = NULL;
    int changed = 0, k, bad = -1;
    if (blk->n < D + 0x90) return 0;
    mh = rd(blk->p + D + 16);
    if (B + mh + 32 > blk->n) return 0;
#define H(o) rd(blk->p + B + mh + (o))
    vo = H(0); vc = H(4); fvf = H(8); vs = H(12); io = H(16); ic = H(20); strip = H(24);
    go = rd(blk->p + D + 0x80); gc = rd(blk->p + D + 0x84);
    if (fvf == 0x42 || vs < 12 || vs > 64 || vs % 4 || !vc || !gc || io != vo + vc * vs || B + io + 2 * (size_t)ic > blk->n || B + go + 32 * (size_t)gc > blk->n) return 0;
    gn = (uint32_t *)calloc(gc, 4); gf = (uint32_t *)calloc(gc, 4);
    if (!gn || !gf || put(&v, blk->p + B + vo, (size_t)vc * vs)) goto out;
    for (g = 0; g < gc; g++) {
        const uint8_t *e = blk->p + B + go + 32 * (size_t)g;
        const uint32_t cnt = rd(e), first = rd(e + 4), so = rd(e + 28);
        gf[g] = (uint32_t)(ix.n / 2);
        if (!cnt) continue;
        if ((size_t)first + (strip ? cnt + 2 : 3 * (size_t)cnt) > ic) { bad = 0; goto out; }
        for (i = 0; i < cnt; i++) {
            const uint32_t s = first + (strip ? i : 3 * i);
            uint16_t n[3];
            float p[3][3];
            const float *pp[3] = { p[0], p[1], p[2] };
            Part part[6];
            int np = -1, q, j, e2;
            for (k = 0; k < 3; k++) { const uint8_t *w = blk->p + B + io + 2 * (size_t)(s + (uint32_t)k); n[k] = (uint16_t)(w[0] | w[1] << 8); }
            if (n[0] >= vc || n[1] >= vc || n[2] >= vc) { bad = 0; goto out; }
            if (strip) {
                if (n[0] == n[1] || n[1] == n[2] || n[0] == n[2]) continue;     /* a strip's turn */
                if (i & 1) { const uint16_t z = n[0]; n[0] = n[1]; n[1] = z; }
            }
            for (k = 0; k < 3; k++) memcpy(p[k], v.p + (size_t)n[k] * vs, 12);
            if (sides != JSH_BLOCK) np = cut_tri(c, pp, part);
            if (np < 0) { if (put(&ix, n, 6)) goto out; gn[g]++; continue; }
            changed++;
            for (q = 0; q < np; q++) {
                uint16_t w[9];
                for (j = 0; j < part[q].n; j++) {           /* its corners: one it had, or one between */
                    uint8_t nv[64];
                    for (k = 0; k < 3; k++) if (part[q].w[j][k] == 1) break;
                    if (k < 3) { w[j] = n[k]; continue; }
                    for (k = 0; k < (int)vs; k += 4) {
                        const uint8_t *a[3];
                        for (e2 = 0; e2 < 3; e2++) a[e2] = v.p + (size_t)n[e2] * vs + k;
                        if (floats(fvf, vs, k)) {
                            const float f = part[q].w[j][0] * rf(a[0]) + part[q].w[j][1] * rf(a[1]) + part[q].w[j][2] * rf(a[2]);
                            memcpy(nv + k, &f, 4);
                        } else for (e2 = 0; e2 < 4; e2++)
                            nv[k + e2] = (uint8_t)fminf(255, fmaxf(0, part[q].w[j][0] * a[0][e2] + part[q].w[j][1] * a[1][e2] + part[q].w[j][2] * a[2][e2] + 0.5f));
                    }
                    if (v.n / vs >= 65535) goto out;
                    w[j] = (uint16_t)(v.n / vs);
                    if (put(&v, nv, vs)) goto out;
                }
                for (j = 1; j + 1 < part[q].n; j++) {
                    const uint16_t t[3] = { w[0], w[j], w[j + 1] };
                    if (tiny(&part[q], j, pp)) continue;
                    if (put(&ix, t, 6)) goto out;
                    gn[g]++;
                }
            }
        }
        if (look && look->group == (int)g) {                /* the box's own sides, at the group's end */
            Side s[6];
            const int n = sides_of(x, sides, s);
            int q, j;
            for (q = 0; q < n; q++) {
                const uint16_t at = (uint16_t)(v.n / vs), t[6] = { at, (uint16_t)(at + 1), (uint16_t)(at + 2), at, (uint16_t)(at + 2), (uint16_t)(at + 3) };
                if (v.n / vs > 65530) goto out;
                for (j = 0; j < 4; j++) {
                    uint8_t nv[64];
                    const uint32_t uv = 12 + (fvf & 0x10 ? 12 : 0) + (fvf & 0x40 ? 4 : 0) + (fvf & 0x80 ? 4 : 0);
                    memcpy(nv, look->vert, vs);
                    memcpy(nv, s[q].p[j], 12);
                    if (fvf & 0x10) memcpy(nv + 12, s[q].n, 12);
                    if (uv + 8 <= vs) for (k = 0; k < 2; k++) {
                        const float f = look->uv0[k] + look->right[k] * s[q].at[j][0] + look->up[k] * s[q].at[j][1];
                        memcpy(nv + uv + 4 * k, &f, 4);
                    }
                    if (put(&v, nv, vs)) goto out;
                    if (so && B + so + 16 <= blk->n) ball_grow(blk->p + B + so, s[q].p[j]);
                    ball_grow(blk->p + D + 32, s[q].p[j]);
                }
                if (put(&ix, t, 12)) goto out;
                gn[g] += 2; changed += 2;
            }
        }
        if (!gn[g]) { const uint16_t none[3] = { 0, 0, 0 }; if (put(&ix, none, 6)) goto out; gn[g] = 1; }  /* never an empty draw */
    }
    bad = 0;
    if (changed) {                                          /* written again from its corners on: they're a block's end */
        uint8_t *p;
        const size_t n = (B + vo + v.n + ix.n + 3) & ~(size_t)3;
        bad = -1;
        if (!(p = (uint8_t *)realloc(blk->p, n > blk->n ? n : blk->n))) goto out;
        blk->p = p;
        memset(p + B + vo, 0, n - B - vo);
        memcpy(p + B + vo, v.p, v.n);
        memcpy(p + B + vo + v.n, ix.p, ix.n);
        blk->n = n;
        wr(p + 8, (uint32_t)(n - D));
        wr(p + B + mh + 4, (uint32_t)(v.n / vs)); wr(p + B + mh + 16, (uint32_t)(vo + v.n));
        wr(p + B + mh + 20, (uint32_t)(ix.n / 2)); wr(p + B + mh + 24, 0);
        for (g = 0; g < gc; g++) { wr(p + B + go + 32 * (size_t)g, gn[g]); wr(p + B + go + 32 * (size_t)g + 4, gf[g]); }
        bad = 0;
    }
#undef H
out:
    free(v.p); free(ix.p); free(gn); free(gf);
    return bad ? -1 : changed;
}

int jsh_seen(JSDat *d, const JSBox *x, int sides, const JSLook *look)
{
    const Cut c = cut_of(x, sides);
    int i, n = 0;
    for (i = 0; i < d->nblk; i++) {
        const int id = d->blk[i].n >= 20 && rd(d->blk[i].p) == 1 ? (int)rd(d->blk[i].p + 4) : -1;
        int r;
        if (id < 0 || (rd(d->blk[i].p + 12) != 1 && rd(d->blk[i].p + 12) != 2)) continue;
        r = seen(&d->blk[i], &c, x, sides, look && look->model == id ? look : NULL);
        if (r < 0) return -1;
        n += r;
    }
    return n;
}
