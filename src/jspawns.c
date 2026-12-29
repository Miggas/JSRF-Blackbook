/* m56: a stage's spawns: see jspawns.h */
#include "jspawns.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLACES  60          /* the header's blocks 1, 24, 2; its script (four lists); its exits */
#define FALLS   0xF4
#define TAGS    0x44
#define SCRIPT  0x174
#define EXITS   0x194
#define PLACE   44
#define FALL    48
#define COMMAND 84
#define EXIT    68
#define TURN    (65536.0f / 360)

enum { U_START, U_STOP, U_CHAR, U_PUT, U_DANCE, U_END };    /* what for */

static float f32(const uint8_t *b) { uint32_t v = jmf_u32(b); float f; memcpy(&f, &v, 4); return f; }
static void get3(const uint8_t *b, float p[3]) { int k; for (k = 0; k < 3; k++) p[k] = f32(b + 4 * k); }
static void put3(uint8_t *b, const float p[3]) { int k; for (k = 0; k < 3; k++) { uint32_t v; memcpy(&v, &p[k], 4); jmf_w32(b + 4 * k, v); } }

static int fits(size_t n, uint32_t off, uint32_t cnt, uint32_t size) { return off && cnt < 100000 && (size_t)off + (size_t)cnt * size <= n; }

/* a block's place and how many: 0 when it has none (or none that can be read) */
static int find(const uint8_t *b, size_t n, uint32_t at, uint32_t size, uint32_t *off)
{
    uint32_t c;
    if (n < 0x220) return 0;
    *off = jmf_u32(b + at); c = jmf_u32(b + at + 4);
    return c <= 1000 && fits(n, *off, c, size) ? (int)c : 0;
}

static void use_add(JSpotMis *m, int spot, int what, int a)
{
    JSpotUse *nu;
    int i;
    if (spot < 0 || spot >= m->cnt[0]) return;
    for (i = 0; i < m->nuse; i++) if (m->use[i].spot == spot && m->use[i].what == what && m->use[i].a == a) return;
    if (!(nu = (JSpotUse *)realloc(m->use, sizeof *nu * (size_t)(m->nuse + 1)))) return;
    m->use = nu;
    nu[m->nuse].spot = spot; nu[m->nuse].what = what; nu[m->nuse++].a = a;
}

/* what its own script and graffiti stops use them for */
static void uses(JSpotMis *m, const uint8_t *b, size_t n)
{
    uint32_t o, i, j;
    int k, c;
    for (k = 0; k < 4; k++) {
        const uint32_t so = jmf_u32(b + SCRIPT + 8 * k), sc = jmf_u32(b + SCRIPT + 8 * k + 4);
        if (k == 1 || !fits(n, so, sc, COMMAND)) continue;      /* 1: what it waits for */
        for (i = 0; i < sc; i++) {
            const uint8_t *q = b + so + COMMAND * i + 16;       /* the command, then what it's told */
            const int a0 = (int)jmf_u32(q + 4), a1 = (int)jmf_u32(q + 8), a2 = (int)jmf_u32(q + 12);
            switch (jmf_u32(q)) {
            case 72: use_add(m, a0, U_START, a0); break;        /* a player goes to the place of its own number, unless an exit said another */
            case 73: case 79: use_add(m, a2, U_CHAR, 0); break;
            case 74: use_add(m, a1, U_PUT, a2); break;        /* a2: with a word from the DJ, on being turned back */
            case 229: use_add(m, a1, U_DANCE, 0); break;
            case 247: use_add(m, a0, U_END, 0); break;
            }
        }
    }
    c = find(b, n, TAGS, 8, &o);
    for (i = 0; i < (uint32_t)c; i++) {
        const uint32_t lo = jmf_u32(b + o + 8 * i), lc = jmf_u32(b + o + 8 * i + 4);
        if (!fits(n, lo, lc, 12)) continue;
        for (j = 0; j < lc; j++) {              /* a graffiti stop's number is its place's */
            const uint8_t *q = b + lo + 12 * j;
            const uint32_t r = jmf_u32(q + 8);
            if (!jmf_u32(q) && fits(n, r, 1, 0xB8) && jmf_u32(b + r + 0xA4) == 5) use_add(m, (int)jmf_u32(q + 4), U_STOP, 0);
        }
    }
}

int jspot_mission_add(JSpots *c, int no, int group, const uint8_t *b, size_t n)
{
    JSpotMis m, *nm = (JSpotMis *)realloc(c->mis, sizeof m * (size_t)(c->nmis + 1));
    int i;
    if (!nm) return -1;
    c->mis = nm;
    memset(&m, 0, sizeof m);
    m.no = no; m.group = group;
    m.cnt[0] = find(b, n, PLACES, PLACE, &m.off[0]);
    m.cnt[1] = find(b, n, FALLS, FALL, &m.off[1]);
    m.s = (JSpot *)calloc((size_t)(m.cnt[0] + m.cnt[1] + 1), sizeof *m.s);
    m.was = (JSpot *)calloc((size_t)(m.cnt[0] + m.cnt[1] + 1), sizeof *m.s);
    if (!m.s || !m.was) { free(m.s); free(m.was); return -1; }
    for (i = 0; i < m.cnt[0]; i++) {
        const uint8_t *q = b + m.off[0] + PLACE * i;
        JSpot *s = &m.s[m.n++];
        s->kind = (int)jmf_u32(q); s->no = i;
        if (s->kind < 0 || s->kind > SP_ENTER) s->kind = SP_START;
        get3(q + 8, s->p); s->facing = (int)jmf_u32(q + 24); get3(q + 32, s->to);
    }
    for (i = 0; i < m.cnt[1]; i++) {
        const uint8_t *q = b + m.off[1] + FALL * i;
        JSpot *s = &m.s[m.n++];
        s->kind = SP_FALL; s->no = i;
        get3(q + 16, s->p); s->facing = (int)jmf_u32(q + 36);
    }
    memcpy(m.was, m.s, sizeof *m.s * (size_t)m.n);
    if (n >= 0x220) uses(&m, b, n);
    c->mis[c->nmis++] = m;
    return 0;
}

int jspot_exits(JSpots *c, const char *path)
{
    uint8_t h[EXITS + 8], e[12];
    uint32_t o, n, i;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (fread(h, 1, sizeof h, f) == sizeof h) {
        o = jmf_u32(h + EXITS); n = jmf_u32(h + EXITS + 4);
        for (i = 0; i < n && n < 1000; i++) {
            const uint32_t at = o + EXIT * i;
            JSpotExit *ne;
            if (at > 0x7FFFFFFFu || fseek(f, (long)at, SEEK_SET) || fread(e, 1, 12, f) != 12) break;
            if (jmf_u32(e) < 251 || jmf_u32(e) > 253 || jmf_u32(e + 8) > 1000) continue;    /* those that lead to a mission, at a place of its */
            if (!(ne = (JSpotExit *)realloc(c->ex, sizeof *ne * (size_t)(c->nex + 1)))) break;
            c->ex = ne;
            ne[c->nex].to = (int)jmf_u32(e + 4); ne[c->nex].spot = (int)jmf_u32(e + 8);
            ne[c->nex++].stage = (h[2] | h[3] << 8) * 10 + (h[0] | h[1] << 8);
        }
    }
    fclose(f);
    return 0;
}

int jspot_has(const JSpot *s, int end) { return end ? s->kind == SP_BACK || s->kind == SP_ENTER : s->kind != SP_BACK; }
float *jspot_at(JSpot *s, int end) { return end ? s->to : s->p; }

int jspot_with(const JSpots *c, int mi, int i, int end, int j)
{
    JSpot *a = &c->mis[mi].s[i], *b = &c->mis[mi].s[j];
    const float *p = jspot_at(a, end), *q = jspot_at(b, end);
    if (i == j) return 1;
    return (a->kind == SP_FALL) == (b->kind == SP_FALL) && jspot_has(a, end) && jspot_has(b, end)
           && hypotf(p[0] - q[0], p[2] - q[2]) < 1 && fabsf(p[1] - q[1]) < 6;
}

int jspot_use(const JSpots *c, int mi, int i, int k, char *out, size_t n)
{
    const JSpotMis *m = &c->mis[mi];
    const JSpot *s = &m->s[i];
    int u, v, x, y = 0;
    if (s->kind == SP_FALL) { if (!k) snprintf(out, n, "After falling out"); return !k; }
    for (u = 0; u < c->nex; u++) {              /* where from: each stage once */
        if (c->ex[u].to != m->no || c->ex[u].spot != s->no) continue;
        for (v = 0; v < u; v++) if (c->ex[v].to == m->no && c->ex[v].spot == s->no && c->ex[v].stage == c->ex[u].stage) break;
        if (v < u || y++ != k) continue;
        x = c->ex[u].stage;
        snprintf(out, n, x ? "Coming in from Stg%02d" : "Coming in from the Garage", x);
        return 1;
    }
    for (u = 0; u < m->nuse; u++) {
        if (m->use[u].spot != s->no || y++ != k) continue;
        switch (m->use[u].what) {
        case U_START: if (m->use[u].a) snprintf(out, n, "Player %d's start", m->use[u].a + 1); else snprintf(out, n, "The start"); break;
        case U_STOP: snprintf(out, n, "Back from the graffiti stop"); break;
        case U_CHAR: snprintf(out, n, "Somebody else's place"); break;
        case U_PUT: snprintf(out, n, s->kind != SP_BACK ? "Put here by the script" : m->use[u].a ? "Turned back to here" : "Skated to on crossing a line"); break;
        case U_DANCE: snprintf(out, n, "The victory dance"); break;
        default: snprintf(out, n, "The end of the test run"); break;
        }
        return 1;
    }
    if (!y && !k) { snprintf(out, n, "No use of it found"); return 1; }
    return 0;
}

static int wrap(float a) { return (((int)lroundf(a) + 0x8000) & 0xFFFF) - 0x8000; }

static void put_at(JSpot *s, int end, const float p[3])
{
    const float x0 = s->to[0] - s->p[0], z0 = s->to[2] - s->p[2];
    float x, z;
    memcpy(jspot_at(s, end), p, 12);
    if (s->kind != SP_ENTER) return;
    x = s->to[0] - s->p[0]; z = s->to[2] - s->p[2];
    if (x * x + z * z > 1e-6f && x0 * x0 + z0 * z0 > 1e-6f)
        s->facing = wrap((float)(s->facing % 65536) + (atan2f(x, z) - atan2f(x0, z0)) * 65536 / 6.2831853f);
}

void jspot_move(JSpots *c, int mi, int i, int end, const float p[3])
{
    JSpotMis *m = &c->mis[mi];
    float d[3];
    int j, k;
    if (!memcmp(p, jspot_at(&m->s[i], end), 12)) return;
    for (k = 0; k < 3; k++) d[k] = p[k] - jspot_at(&m->s[i], end)[k];
    for (j = 0; j < m->n; j++) {
        float q[3];
        if (j == i || !jspot_with(c, mi, i, end, j)) continue;
        for (k = 0; k < 3; k++) q[k] = jspot_at(&m->s[j], end)[k] + d[k];
        put_at(&m->s[j], end, q);
    }
    put_at(&m->s[i], end, p);
}

void jspot_put(JSpots *c, int mi, int i, int end, const float p[3]) { put_at(&c->mis[mi].s[i], end, p); }

void jspot_turn(JSpots *c, int mi, int i, float deg)
{
    JSpotMis *m = &c->mis[mi];
    int j;
    for (j = 0; j < m->n; j++) if (jspot_with(c, mi, i, 0, j)) m->s[j].facing = wrap((float)(m->s[j].facing % 65536) + deg * TURN);
}

static int near3(const float a[3], const float b[3]) { return fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]) < 1; }

static int like(const JSpot *a, const JSpot *b)     /* as read */
{
    return a->kind == b->kind && (!jspot_has(a, 0) || near3(a->p, b->p)) && (!jspot_has(a, 1) || near3(a->to, b->to));
}

/* are most of a's and b's places the same, number by number */
static int lists_like(const JSpotMis *a, const JSpotMis *b)
{
    const int n = a->cnt[0] < b->cnt[0] ? a->cnt[0] : b->cnt[0];
    int j, l = 0;
    for (j = 0; j < n; j++) l += like(&a->was[j], &b->was[j]);
    return 2 * l > n;
}

/* is k in mission b the one i is in a: the same place as read, or (none is, as after an edit in one alone) the same number in a list
 * that's else mostly the same */
static int is_it(const JSpotMis *a, int i, const JSpotMis *b, int k)
{
    int j;
    if (a == b) return i == k;
    if (a->group != b->group || a->was[i].kind != b->was[k].kind) return 0;
    if (like(&a->was[i], &b->was[k])) return 1;
    if (a->was[i].no != b->was[k].no || !lists_like(a, b)) return 0;
    for (j = 0; j < b->n; j++) if (like(&a->was[i], &b->was[j])) return 0;
    for (j = 0; j < a->n; j++) if (like(&a->was[j], &b->was[k])) return 0;
    return 1;
}

static int same(const JSpot *a, const JSpot *b)
{
    return (!jspot_has(a, 0) || (near3(a->p, b->p) && !((a->facing - b->facing) & 0xFFFF))) && (!jspot_has(a, 1) || near3(a->to, b->to));
}

int jspot_alike(const JSpots *c, int mi, int i)
{
    int m, k, n = 0;
    for (m = 0; m < c->nmis; m++)
        for (k = 0; k < c->mis[m].n; k++) if (is_it(&c->mis[mi], i, &c->mis[m], k)) { n++; break; }
    return n;
}

int jspot_same(const JSpots *c, int mi, int i)
{
    int m, k, n = 0;
    for (m = 0; m < c->nmis; m++) {
        int has = 0, all = 1;
        for (k = 0; k < c->mis[m].n; k++) if (is_it(&c->mis[mi], i, &c->mis[m], k)) { has = 1; all &= same(&c->mis[mi].s[i], &c->mis[m].s[k]); }
        n += has && all;
    }
    return n;
}

int jspot_to_all(JSpots *c, int mi, int i, int end)
{
    JSpotMis *a = &c->mis[mi];
    int m, k, j;
    for (j = 0; j < a->n; j++) {
        if (!jspot_with(c, mi, i, end, j)) continue;
        for (m = 0; m < c->nmis; m++)
            for (k = 0; m != mi && k < c->mis[m].n; k++)
                if (is_it(a, j, &c->mis[m], k) && !same(&a->s[j], &c->mis[m].s[k])) {
                    JSpot *s = &c->mis[m].s[k];
                    if (jspot_has(s, 0)) { memcpy(s->p, a->s[j].p, 12); s->facing = a->s[j].facing; }
                    if (jspot_has(s, 1)) memcpy(s->to, a->s[j].to, 12);
                }
    }
    return jspot_alike(c, mi, i);
}

/* a state: every mission's, one after another (their numbers never change) */
void *jspot_state(const JSpots *c)
{
    size_t n = 0;
    int m;
    JSpot *st;
    for (m = 0; m < c->nmis; m++) n += (size_t)c->mis[m].n;
    if (!(st = (JSpot *)malloc(sizeof *st * (n + 1)))) return NULL;
    for (m = 0, n = 0; m < c->nmis; n += (size_t)c->mis[m++].n) memcpy(st + n, c->mis[m].s, sizeof *st * (size_t)c->mis[m].n);
    return st;
}

void jspot_set_state(JSpots *c, const void *state)
{
    const JSpot *st = (const JSpot *)state;
    int m;
    for (m = 0; m < c->nmis; st += c->mis[m++].n) memcpy(c->mis[m].s, st, sizeof *st * (size_t)c->mis[m].n);
}

int jspot_write(const JSpots *c, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    const JSpotMis *m = &c->mis[mi];
    uint32_t off;
    int i;
    for (i = 0; i < 2; i++)
        if (m->cnt[i] && (find(was, n, i ? FALLS : PLACES, i ? FALL : PLACE, &off) != m->cnt[i] || off != m->off[i]
                          || (size_t)off + (size_t)m->cnt[i] * (i ? FALL : PLACE) > f->size0)) return -1;
    for (i = 0; i < m->n; i++) {
        const JSpot *s = &m->s[i];
        uint8_t *q = f->b + (s->kind == SP_FALL ? m->off[1] + FALL * s->no : m->off[0] + PLACE * s->no);
        if (s->kind == SP_FALL) { put3(q + 16, s->p); jmf_w32(q + 36, (uint32_t)s->facing); continue; }
        put3(q + 8, s->p); jmf_w32(q + 24, (uint32_t)s->facing); put3(q + 32, s->to);
    }
    return 0;
}

void jspot_free(JSpots *c)
{
    int i;
    for (i = 0; i < c->nmis; i++) { free(c->mis[i].s); free(c->mis[i].was); free(c->mis[i].use); }
    free(c->mis); free(c->ex);
    memset(c, 0, sizeof *c);
}
