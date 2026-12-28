/* m48: a graffiti's marks: see jgmarks.h. The distances are what the game's
 * own have (measured on the graffiti of four missions). */
#include "jgmarks.h"
#include "jgcut.h"
#include <math.h>
#include <string.h>

#define ARROW     6.7f      /* a mark's arrow before the paint */
#define AIM       15.0f     /* the point aimed at, behind its arrow */
#define MIDDLE    12.0f     /* the graffiti's arrow, shown from afar, before the paint */
#define LINE      11.0f     /* the line the player is turned along, before the paint */
#define SIDE      30.0f     /* a zone: to each side of its mark ... */
#define BEHIND    2.3f      /* ... from just behind the wall ... */
#define OUT       37.7f     /* ... out to where the player can be */
#define ABOVE     20.0f
#define BELOW     28.0f     /* ... or to under the ground, when the mark is within REACH of it */
#define UNDER     5.0f
#define REACH     45.0f
#define STEEP     0.7f      /* a wall: what faces less up or down than this */

static uint32_t u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static float f32(const uint8_t *b) { uint32_t v = u32(b); float f; memcpy(&f, &v, 4); return f; }
static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float unit(float v[3])
{
    const float l = sqrtf(dot(v, v));
    int k;
    if (l > 1e-9f) for (k = 0; k < 3; k++) v[k] /= l;
    return l;
}

/* the paint in its matrix's space, as its model has it */
typedef struct { const uint8_t *v, *ix; int n; } Paint;
static int tri_of(const Paint *p, int i, float c[3][3])     /* the mark triangle i is of */
{
    int j, k, mark = 0;
    for (j = 0; j < 3; j++) {
        const uint8_t *q = p->ix + 2 * (3 * i + j), *v = p->v + 32 * (size_t)(q[0] | q[1] << 8);
        for (k = 0; k < 3; k++) c[j][k] = f32(v + 4 * k);
        mark = v[12];
    }
    return mark;
}

/* how deep the paint is at x, y: 0, or -1 none there */
static int depth_at(const Paint *p, float x, float y, float *z)
{
    int i, got = -1;
    for (i = 0; i < p->n; i++) {
        float c[3][3], d, u, v, s;
        tri_of(p, i, c);
        d = (c[1][0] - c[0][0]) * (c[2][1] - c[0][1]) - (c[1][1] - c[0][1]) * (c[2][0] - c[0][0]);
        if (fabsf(d) < 1e-9f) continue;
        u = ((x - c[0][0]) * (c[2][1] - c[0][1]) - (y - c[0][1]) * (c[2][0] - c[0][0])) / d;
        v = ((c[1][0] - c[0][0]) * (y - c[0][1]) - (c[1][1] - c[0][1]) * (x - c[0][0])) / d;
        if (u < -0.001f || v < -0.001f || u + v > 1.001f) continue;
        s = c[0][2] + u * (c[1][2] - c[0][2]) + v * (c[2][2] - c[0][2]);
        if (got || s > *z) *z = s;
        got = 0;
    }
    return got;
}

/* the furthest out it comes round x, y */
static int front_at(const Paint *p, float x, float y, float r, float *z)
{
    int i, j, got = -1;
    float s;
    for (i = -1; i <= 1; i++)
        for (j = -1; j <= 1; j++)
            if (!depth_at(p, x + r * (float)i, y + r * (float)j, &s)) { if (got || s > *z) *z = s; got = 0; }
    return got;
}

/* x, y put where mark k (or, when it has none, any) has paint nearest to them */
static void to_paint(const Paint *p, int k, float *x, float *y)
{
    float best = 1e30f, bx = *x, by = *y;
    int i, any;
    for (any = 0; any < 2 && best > 1e29f; any++)
        for (i = 0; i < p->n; i++) {
            float c[3][3], mx, my, d;
            if (tri_of(p, i, c) != k && !any) continue;
            mx = (c[0][0] + c[1][0] + c[2][0]) / 3; my = (c[0][1] + c[1][1] + c[2][1]) / 3;
            d = (mx - *x) * (mx - *x) + (my - *y) * (my - *y);
            if (d < best) { best = d; bx = mx; by = my; }
        }
    *x = bx; *y = by;
}

/* the deepest mark k's paint goes */
static float back_of(const Paint *p, int k, float z)
{
    int i, j;
    for (i = 0; i < p->n; i++) {
        float c[3][3];
        if (tri_of(p, i, c) != k) continue;
        for (j = 0; j < 3; j++) z = fminf(z, c[j][2]);
    }
    return z;
}

/* the ground under a point: 0, or -1 none within `down` */
static int ground(const JStage *st, const float at[3], float down, float *y)
{
    int i, k, got = -1;
    for (i = 0; i < st->nct; i++) {
        const uint32_t *ix = st->cix + 3 * (size_t)i;
        const float *a = st->cp + 3 * (size_t)ix[0], *b = st->cp + 3 * (size_t)ix[1], *c = st->cp + 3 * (size_t)ix[2];
        float e[3], f[3], n[3], d, u, v, h;
        if (fminf(a[0], fminf(b[0], c[0])) > at[0] || fmaxf(a[0], fmaxf(b[0], c[0])) < at[0]
                || fminf(a[2], fminf(b[2], c[2])) > at[2] || fmaxf(a[2], fmaxf(b[2], c[2])) < at[2]) continue;
        for (k = 0; k < 3; k++) { e[k] = b[k] - a[k]; f[k] = c[k] - a[k]; }
        n[0] = e[1] * f[2] - e[2] * f[1]; n[1] = e[2] * f[0] - e[0] * f[2]; n[2] = e[0] * f[1] - e[1] * f[0];
        if (fabsf(n[1]) < 0.5f * sqrtf(dot(n, n)) || fabsf(n[1]) < 1e-9f) continue;     /* not a wall */
        d = e[0] * f[2] - e[2] * f[0];
        u = ((at[0] - a[0]) * f[2] - (at[2] - a[2]) * f[0]) / d;
        v = (e[0] * (at[2] - a[2]) - e[2] * (at[0] - a[0])) / d;
        if (u < 0 || v < 0 || u + v > 1) continue;
        h = a[1] + u * e[1] + v * f[1];
        if (h > at[1] || h < at[1] - down || (!got && h <= *y)) continue;
        *y = h;
        got = 0;
    }
    return got;
}

/* a zone: points and ways of six planes, from its reach along three axes as far as `mid` is along them */
static void zone(float *g, float ax[3][3], const float mid[3], float lo[3], float hi[3])
{
    int i, k;
    for (i = 0; i < 3; i++)
        for (k = 0; k < 3; k++) {
            g[3 * i + k] = mid[k] + lo[0] * ax[0][k] + lo[1] * ax[1][k] + lo[2] * ax[2][k];
            g[9 + 3 * i + k] = mid[k] + hi[0] * ax[0][k] + hi[1] * ax[1][k] + hi[2] * ax[2][k];
            g[18 + 3 * i + k] = -ax[i][k];
            g[27 + 3 * i + k] = ax[i][k];
        }
}

static void world(const float *m, float x, float y, float z, float o[3])
{
    int k;
    for (k = 0; k < 3; k++) o[k] = x * m[k] + y * m[4 + k] + z * m[8 + k] + m[12 + k];
}

void jg_marks(JTag *t, const JStage *st)
{
    static const float first[5] = { 0, 0, 17, 40, 86.4f }, next[5] = { 0, 0, 17, 16, 19.2f };
    const float *m = t->mat;
    const float sz = sqrtf(dot(m + 8, m + 8));
    const Paint p = { t->model + u32(t->model + 0x94), t->model + u32(t->model + 0xA4), (int)(u32(t->model + 0xA8) / 3) };
    float ax[3][3], mid[3], w, h, z = 0, x, y, lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, *g = t->geo;
    int i, j, k, wall;
    if (jg_size(t, &w, &h) || !p.n) return;
    /* a zone's axes: out from the paint; on a wall upright, however the paint is turned */
    memcpy(ax[2], m + 8, 12); unit(ax[2]);
    wall = fabsf(ax[2][1]) < STEEP;
    memcpy(ax[1], m + 4, 12);
    if (wall) { ax[1][0] = ax[1][2] = 0; ax[1][1] = 1; }
    { const float d = dot(ax[1], ax[2]); for (k = 0; k < 3; k++) ax[1][k] -= d * ax[2][k]; }
    unit(ax[1]);
    for (k = 0; k < 3; k++) ax[0][k] = ax[1][(k + 1) % 3] * ax[2][(k + 2) % 3] - ax[1][(k + 2) % 3] * ax[2][(k + 1) % 3];
    world(m, 0, h / 2, 0, mid);
    /* the marks */
    for (i = 0; i < t->marks; i++) {
        float *q = g + 39 + 42 * i, d[3], a[3], b[3], out[3], at[3], gy, back;
        x = first[t->type] - next[t->type] * (float)i; y = h / 2;
        if (depth_at(&p, x, y, &z)) to_paint(&p, i, &x, &y);
        front_at(&p, x, y, 4, &z);
        back = back_of(&p, i, z);
        world(m, x, y, z + ARROW / sz, q + 36);
        world(m, x, y, z + (ARROW - AIM) / sz, q + 39);
        world(m, x, y, z, at);
        for (k = 0; k < 3; k++) d[k] = at[k] - mid[k];
        for (k = 0; k < 3; k++) a[k] = b[k] = dot(d, ax[k]);
        a[0] -= SIDE; b[0] += SIDE; a[1] -= BELOW; b[1] += ABOVE; a[2] += (back - z) * sz - BEHIND; b[2] += OUT;
        for (k = 0; k < 3; k++) out[k] = q[36 + k] + 8 * ax[2][k];      /* where the player may stand */
        if (wall && !ground(st, out, REACH, &gy)) a[1] = fminf(a[1], (gy - UNDER - mid[1]) / ax[1][1] - fminf(fabsf(ax[2][1]) * OUT, 10.0f));
        zone(q, ax, mid, a, b);
        for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], b[k]); }
    }
    /* all of it: round its marks' */
    zone(g, ax, mid, lo, hi);
    x = 0; y = h / 2;
    if (depth_at(&p, x, y, &z)) to_paint(&p, -1, &x, &y);
    front_at(&p, x, y, 8, &z);
    world(m, x, y, z + MIDDLE / sz, g + 36);
    memcpy(t->p, g + 36, 12);
    /* the line: its five points from side to side, the way they went */
    if (t->has & 1) {
        float *q = g + 39 + 42 * t->marks, way = 0, depth[5];
        for (k = 0; k < 3; k++) way += (q[12 + k] - q[k]) * m[k];
        for (i = 0; i < 5; i++) {
            float s[9], c;
            int n = 0;
            x = w * 0.95f * ((float)i / 2 - 1) * (way < 0 ? -1.0f : 1.0f);
            for (j = 0; j < 9; j++) if (!depth_at(&p, x, h * (float)(j + 1) / 10, &c)) {     /* in order: the one in the middle, past signs and ledges */
                for (k = n++; k > 0 && s[k - 1] > c; k--) s[k] = s[k - 1];
                s[k] = c;
            }
            depth[i] = n ? s[n / 2] : 1e30f;
        }
        for (i = 0; i < 5; i++) {
            float d = depth[i];
            for (j = 1; j < 5 && d > 1e29f; j++) {                      /* no wall there: as next to it */
                if (i - j >= 0 && depth[i - j] < 1e29f) d = depth[i - j];
                else if (i + j < 5 && depth[i + j] < 1e29f) d = depth[i + j];
            }
            if (d > 1e29f) d = z;
            world(m, w * ((float)i / 2 - 1) * (way < 0 ? -1.0f : 1.0f), 0, d + LINE / sz, q + 3 * i);
        }
    }
}

int jg_mark_at(const JTag *t, int k, float p[3])
{
    if (k < 0 || k >= t->marks || t->ngeo < 39 + 42 * t->marks) return -1;
    memcpy(p, t->geo + 39 + 42 * k + 36, 12);
    return 0;
}
