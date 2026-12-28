/* m54: a stage's graffiti souls: see jsouls.h */
#include "jsouls.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SOULS 0xAC          /* the header's block 15 */
#define SOUL  48
#define NEAR  13.0f         /* the nearest the game's own cameras are */

static void get3(const uint8_t *b, float p[3]) { int k; for (k = 0; k < 3; k++) { uint32_t v = jmf_u32(b + 4 * k); memcpy(&p[k], &v, 4); } }
static void put3(uint8_t *b, const float p[3]) { int k; for (k = 0; k < 3; k++) { uint32_t v; memcpy(&v, &p[k], 4); jmf_w32(b + 4 * k, v); } }

/* where they are in a file and how many: 0 when it has none (or none that can be read) */
static int find(const uint8_t *b, size_t n, uint32_t *off)
{
    uint32_t c;
    if (n < 0x220) return 0;
    *off = jmf_u32(b + SOULS); c = jmf_u32(b + SOULS + 4);
    return !*off || c > 1000 || (size_t)*off + (size_t)c * SOUL > n ? 0 : (int)c;
}

int jsoul_mission_add(JSouls *c, const uint8_t *b, size_t n)
{
    JSMis m, *nm = (JSMis *)realloc(c->mis, sizeof m * (size_t)(c->nmis + 1));
    int i;
    if (!nm) return -1;
    c->mis = nm;
    memset(&m, 0, sizeof m);
    m.n = find(b, n, &m.off);
    if (!(m.s = (JSl *)calloc((size_t)m.n + 1, sizeof *m.s))) return -1;
    for (i = 0; i < m.n; i++) {
        const uint8_t *q = b + m.off + SOUL * i;
        get3(q, m.s[i].p); get3(q + 16, m.s[i].cam[0]); get3(q + 32, m.s[i].cam[1]);
        m.s[i].id = (int)jmf_u32(q + 12);
    }
    c->mis[c->nmis++] = m;
    return 0;
}

void jsoul_name(int id, char *out, size_t n)
{
    static const char *const size[5] = { "SS", "S", "M", "L", "XL" };
    if (id >= 0 && id < 5 * 28) snprintf(out, n, "%s #%02d", size[id / 28], id % 28 + 1);
    else snprintf(out, n, "number %d", id);
}

static JSl *same_soul(const JSouls *c, int m, int id)
{
    int i;
    for (i = 0; i < c->mis[m].n; i++) if (c->mis[m].s[i].id == id) return &c->mis[m].s[i];
    return NULL;
}

int jsoul_alike(const JSouls *c, int mi, int i)
{
    int m, n = 0;
    for (m = 0; m < c->nmis; m++) n += same_soul(c, m, c->mis[mi].s[i].id) != NULL;
    return n;
}

int jsoul_same(const JSouls *c, int mi, int i)
{
    int m, n = 0;
    for (m = 0; m < c->nmis; m++) {
        const JSl *s = same_soul(c, m, c->mis[mi].s[i].id);
        n += s && !memcmp(s, &c->mis[mi].s[i], sizeof *s);
    }
    return n;
}

int jsoul_to_all(JSouls *c, int mi, int i)
{
    int m, n = 0;
    for (m = 0; m < c->nmis; m++) {
        JSl *s = same_soul(c, m, c->mis[mi].s[i].id);
        if (s) { *s = c->mis[mi].s[i]; n++; }
    }
    return n;
}

/* does the line from a to b go through any of the collision */
static int blocked(const JStage *st, const float a[3], const float b[3])
{
    float d[3], lo[3], hi[3];
    int i, k;
    for (k = 0; k < 3; k++) { d[k] = b[k] - a[k]; lo[k] = fminf(a[k], b[k]); hi[k] = fmaxf(a[k], b[k]); }
    for (i = 0; i < st->nct; i++) {
        const uint32_t *ix = st->cix + 3 * (size_t)i;
        const float *v0 = st->cp + 3 * (size_t)ix[0], *v1 = st->cp + 3 * (size_t)ix[1], *v2 = st->cp + 3 * (size_t)ix[2];
        float e[3], f[3], p[3], q[3], t[3], det, u, v, w;
        for (k = 0; k < 3; k++)
            if (fminf(v0[k], fminf(v1[k], v2[k])) > hi[k] || fmaxf(v0[k], fmaxf(v1[k], v2[k])) < lo[k]) break;
        if (k < 3) continue;
        for (k = 0; k < 3; k++) { e[k] = v1[k] - v0[k]; f[k] = v2[k] - v0[k]; t[k] = a[k] - v0[k]; }
        p[0] = d[1] * f[2] - d[2] * f[1]; p[1] = d[2] * f[0] - d[0] * f[2]; p[2] = d[0] * f[1] - d[1] * f[0];
        det = e[0] * p[0] + e[1] * p[1] + e[2] * p[2];
        if (fabsf(det) < 1e-9f) continue;
        u = (t[0] * p[0] + t[1] * p[1] + t[2] * p[2]) / det;
        if (u < 0 || u > 1) continue;
        q[0] = t[1] * e[2] - t[2] * e[1]; q[1] = t[2] * e[0] - t[0] * e[2]; q[2] = t[0] * e[1] - t[1] * e[0];
        v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det;
        if (v < 0 || u + v > 1) continue;
        w = (f[0] * q[0] + f[1] * q[1] + f[2] * q[2]) / det;
        if (w >= 0 && w <= 1) return 1;
    }
    return 0;
}

int jsoul_seen(const JSl *s, const JStage *st)
{
    float past[3];                              /* a little past the camera, not right against a wall */
    int c, k;
    for (c = 0; c < 2; c++) {
        float l = 0;
        for (k = 0; k < 3; k++) l += (s->cam[c][k] - s->p[k]) * (s->cam[c][k] - s->p[k]);
        l = 1 + 4 / (sqrtf(l) + 1);
        for (k = 0; k < 3; k++) past[k] = s->p[k] + (s->cam[c][k] - s->p[k]) * l;
        if (blocked(st, s->p, past)) return 0;
    }
    return !blocked(st, s->cam[0], s->cam[1]);
}

/* s's cameras as from's, turned by deg and at `near` of the distance (never nearer than the game's) */
static void cameras(JSl *s, const JSl *from, float deg, float near)
{
    const float a = deg * 3.14159265f / 180, ca = cosf(a), sa = sinf(a);
    int c;
    for (c = 0; c < 2; c++) {
        const float x = from->cam[c][0] - from->p[0], y = from->cam[c][1] - from->p[1], z = from->cam[c][2] - from->p[2], l = sqrtf(x * x + z * z);
        const float k = l > NEAR ? fmaxf(near, NEAR / l) : 1;
        s->cam[c][0] = s->p[0] + (x * ca + z * sa) * k;
        s->cam[c][1] = s->p[1] + y * k;
        s->cam[c][2] = s->p[2] + (z * ca - x * sa) * k;
    }
}

int jsoul_place(JSl *s, const JSl *from, const float p[3], const JStage *st)
{
    static const float near[4] = { 1, 0.7f, 0.45f, 0.25f };
    int n, i;
    if (!memcmp(p, from->p, 12)) { *s = *from; return 0; }      /* back where it was */
    memcpy(s->p, p, 12);
    for (n = 0; n < 4; n++)
        for (i = 0; i < 24; i++) {              /* 0, 15, -15, 30 ... */
            cameras(s, from, 15.0f * (float)((i + 1) / 2) * (i & 1 ? 1 : -1), near[n]);
            if (jsoul_seen(s, st)) return 0;
        }
    cameras(s, from, 0, 1);
    return -1;
}

void jsoul_turn(JSl *s, float deg)
{
    const JSl from = *s;
    cameras(s, &from, deg, 1);
}

void jsoul_aim(JSl *s, const float end[3])
{
    const JSl from = *s;
    const float x0 = from.cam[1][0] - from.p[0], z0 = from.cam[1][2] - from.p[2], x = end[0] - from.p[0], z = end[2] - from.p[2];
    if (x * x + z * z > 1e-6f && x0 * x0 + z0 * z0 > 1e-6f) {
        const float a = atan2f(x, z) - atan2f(x0, z0), ca = cosf(a), sa = sinf(a);
        const float sx = from.cam[0][0] - from.p[0], sz = from.cam[0][2] - from.p[2];
        s->cam[0][0] = from.p[0] + sx * ca + sz * sa;
        s->cam[0][2] = from.p[2] + sz * ca - sx * sa;
    }
    memcpy(s->cam[1], end, 12);
}

void jsoul_start(JSl *s, float far)
{
    float x = s->cam[0][0] - s->p[0], z = s->cam[0][2] - s->p[2], l = sqrtf(x * x + z * z);
    if (l < 1e-3f) { x = s->cam[1][0] - s->p[0]; z = s->cam[1][2] - s->p[2]; l = sqrtf(x * x + z * z); }
    if (l < 1e-3f) { x = 0; z = l = 1; }
    s->cam[0][0] = s->p[0] + x / l * far;
    s->cam[0][2] = s->p[2] + z / l * far;
}

/* a state: every mission's, one after another (their numbers never change) */
void *jsoul_state(const JSouls *c)
{
    size_t n = 0;
    int m;
    JSl *st;
    for (m = 0; m < c->nmis; m++) n += (size_t)c->mis[m].n;
    if (!(st = (JSl *)malloc(sizeof *st * (n + 1)))) return NULL;
    for (m = 0, n = 0; m < c->nmis; n += (size_t)c->mis[m++].n) memcpy(st + n, c->mis[m].s, sizeof *st * (size_t)c->mis[m].n);
    return st;
}

void jsoul_set_state(JSouls *c, const void *state)
{
    const JSl *st = (const JSl *)state;
    int m;
    for (m = 0; m < c->nmis; st += c->mis[m++].n) memcpy(c->mis[m].s, st, sizeof *st * (size_t)c->mis[m].n);
}

int jsoul_write(const JSouls *c, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    const JSMis *m = &c->mis[mi];
    uint32_t off;
    int i;
    if (!m->n) return 0;
    if (find(was, n, &off) != m->n || off != m->off || (size_t)off + (size_t)m->n * SOUL > f->size0) return -1;
    for (i = 0; i < m->n; i++) {
        uint8_t *q = f->b + off + SOUL * i;
        if ((int)jmf_u32(was + off + SOUL * i + 12) != m->s[i].id) return -1;
        put3(q, m->s[i].p); put3(q + 16, m->s[i].cam[0]); put3(q + 32, m->s[i].cam[1]);
    }
    return 0;
}

void jsoul_free(JSouls *c)
{
    int i;
    for (i = 0; i < c->nmis; i++) free(c->mis[i].s);
    free(c->mis);
    memset(c, 0, sizeof *c);
}
