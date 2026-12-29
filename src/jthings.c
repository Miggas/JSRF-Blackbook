/* m57: what a mission places on its stage: see jthings.h */
#include "jthings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCRIPT  0x174       /* the header's four lists of commands, then its exits */
#define EXITS   0x194
#define COMMAND 84
#define EXIT    68
#define FALL    48          /* a fall-out point; its areas' place and count at 4 */
#define QUAD    48
#define CAR     48
#define WALKER  20          /* model, what they do, ?, points; the points' place; three angles */
#define PI      3.14159265f

static const uint32_t s_block[JT_KINDS] = { 100, 0xF4, 148, 156 };     /* in the header: 6, 24, 12, 13 */
static const uint32_t s_out[JT_KINDS] = { 92, 108, 96, 102 };           /* the commands that put them out */
enum { U_LEAVE, U_BACK, U_OTHER };

static float f32(const uint8_t *b) { uint32_t v = jmf_u32(b); float f; memcpy(&f, &v, 4); return f; }
static void wf32(uint8_t *b, float f) { uint32_t v; memcpy(&v, &f, 4); jmf_w32(b, v); }
static int fits(size_t n, uint32_t off, uint32_t cnt, uint32_t size) { return cnt < 100000 && (size_t)off + (size_t)cnt * size <= n; }

/* ---- sets ---- */

static void set_free(JTSet *s) { if (s && !--s->ref) { free(s->t); free(s->p); free(s); } }

static JTSet *set_new(void) { JTSet *s = (JTSet *)calloc(1, sizeof *s); if (s) s->ref = 1; return s; }

/* room for k things and q points more */
static int set_room(JTSet *s, int k, int q)
{
    JThing *t = (JThing *)realloc(s->t, sizeof *t * (size_t)(s->n + k + 1));
    if (!t) return -1;
    s->t = t;
    if (s->np + q + 1 > s->cap) {
        const int cap = (s->np + q + 1) * 3 / 2;
        float *p = (float *)realloc(s->p, sizeof(float) * 3 * (size_t)cap);
        if (!p) return -1;
        s->p = p; s->cap = cap;
    }
    return 0;
}

/* t (its points at p) at the end */
static int set_add(JTSet *s, const JThing *t, const float *p)
{
    JThing *e;
    if (set_room(s, 1, t->n)) return -1;
    e = &s->t[s->n++];
    *e = *t;
    e->at = s->np;
    memcpy(s->p + 3 * s->np, p, sizeof(float) * 3 * (size_t)t->n);
    s->np += t->n;
    return 0;
}

/* a mission's set, its own: to be changed */
static JTSet *own(JTMis *m)
{
    JTSet *s;
    int i;
    if (m->now->ref == 1) return m->now;
    if (!(s = set_new())) return NULL;
    if (set_room(s, m->now->n, m->now->np)) { set_free(s); return NULL; }
    for (i = 0; i < m->now->n; i++) set_add(s, &m->now->t[i], m->now->p + 3 * m->now->t[i].at);     /* points left over by what was removed stay behind */
    set_free(m->now);
    return m->now = s;
}

/* ---- reading ---- */

static void use_add(JTMis *m, int spot, int what, int a)
{
    JTUse *nu;
    int i;
    for (i = 0; i < m->nuse; i++) if (m->use[i].spot == spot && m->use[i].what == what && m->use[i].a == a) return;
    if (!(nu = (JTUse *)realloc(m->use, sizeof *nu * (size_t)(m->nuse + 1)))) return;
    m->use = nu;
    nu[m->nuse].spot = spot; nu[m->nuse].what = what; nu[m->nuse++].a = a;
}

/* do two lists of flags (place and count at a and b) have one in common */
static int flags_meet(const uint8_t *b, size_t n, const uint8_t *x, const uint8_t *y)
{
    const uint32_t xo = jmf_u32(x), xn = jmf_u32(x + 4), yo = jmf_u32(y), yn = jmf_u32(y + 4);
    uint32_t i, j;
    if (!fits(n, xo, xn, 4) || !fits(n, yo, yn, 4)) return 0;
    for (i = 0; i < xn; i++) for (j = 0; j < yn; j++) if (jmf_u32(b + xo + 4 * i) == jmf_u32(b + yo + 4 * j)) return 1;
    return 0;
}

/* what the script puts out; and what crossing each line does: a command that waits for it (1) sets flags, others wait for those */
static void script(JTMis *m, const uint8_t *b, size_t n)
{
    const uint32_t lo = jmf_u32(b + SCRIPT + 8), lc = jmf_u32(b + SCRIPT + 12), eo = jmf_u32(b + EXITS), ec = jmf_u32(b + EXITS + 4);
    uint32_t i, j;
    int k, q;
    for (k = 0; k < 4; k++) {
        const uint32_t so = jmf_u32(b + SCRIPT + 8 * k), sc = jmf_u32(b + SCRIPT + 8 * k + 4);
        if (k == 1 || !so || !fits(n, so, sc, COMMAND)) continue;
        for (i = 0; i < sc; i++) {
            const uint8_t *cmd = b + so + COMMAND * i;
            const uint32_t op = jmf_u32(cmd + 16), a0 = jmf_u32(cmd + 20);
            for (q = 0; q < JT_KINDS; q++) if (op == s_out[q] && a0 < 32) m->out[q] |= 1u << a0;
            if (op == 0xFFFFFFFFu || !lo || !fits(n, lo, lc, COMMAND)) continue;
            for (j = 0; j < lc; j++) {
                const uint8_t *w = b + lo + COMMAND * j;
                if (jmf_u32(w + 16) != 1 || !flags_meet(b, n, w + 8, cmd)) continue;
                if (op == 230) use_add(m, (int)jmf_u32(w + 28), U_LEAVE, eo && a0 < ec && fits(n, eo, ec, EXIT)
                                       && jmf_u32(b + eo + EXIT * a0) >= 251 && jmf_u32(b + eo + EXIT * a0) <= 253 ? (int)jmf_u32(b + eo + EXIT * a0 + 4) : -1);
                else if (op == 74) use_add(m, (int)jmf_u32(w + 28), U_BACK, 0);
                else use_add(m, (int)jmf_u32(w + 28), U_OTHER, 0);
            }
        }
    }
}

static int read_list(JTMis *m, int kind, int l, const uint8_t *b, size_t n)
{
    JTList *li = &m->list[kind][l];
    const uint32_t size = kind == JT_WALKER ? WALKER : QUAD;
    JTSet *s = m->now;
    int i, k;
    if (li->n0 && !fits(n, li->off, (uint32_t)li->n0, size)) return -1;
    if (kind == JT_WALKER && li->n0) {          /* the last ends the list */
        if (b[li->off + WALKER * (li->n0 - 1)] != 0xFF) return -1;
        li->n0--;
        li->end = 1;
        for (i = 0; i < li->n0; i++) if (b[li->off + WALKER * i] == 0xFF) return -1;
    }
    if (set_room(s, li->n0, 0)) return -1;
    for (i = 0; i < li->n0; i++) {
        const uint8_t *q = b + li->off + size * i, *pp = q;
        JThing t;
        memset(&t, 0, sizeof t);
        t.kind = kind; t.list = l; t.id = i;
        t.n = kind == JT_CAR ? 1 : kind == JT_WALKER ? q[3] : 4;
        if (kind >= JT_CAR) memcpy(t.rec, q, size);
        if (kind == JT_WALKER) {
            const uint32_t at = jmf_u32(q + 4);
            if (!t.n || !fits(n, at, (uint32_t)t.n, 12)) return -1;
            m->path[m->npath++] = at;
            pp = b + at;
        }
        if (set_room(s, 1, t.n)) return -1;
        t.at = s->np;
        for (k = 0; k < 3 * t.n; k++) s->p[3 * s->np + k] = f32(pp + 4 * k);
        s->np += t.n;
        s->t[s->n++] = t;
    }
    return 0;
}

/* a kind's lists; one that can't be read as it should be isn't there */
static void read_kind(JTMis *m, int kind, const uint8_t *b, size_t n)
{
    const uint32_t o = jmf_u32(b + s_block[kind]), c = jmf_u32(b + s_block[kind] + 4);
    const int n0 = m->now->n, np0 = m->now->np;
    int l;
    if (!o || !c || c > 1000 || !fits(n, o, c, kind == JT_FALL || kind == JT_EXIT ? 48 : 8)) return;
    m->nlist[kind] = kind == JT_EXIT ? 1 : (int)c;
    if (!(m->list[kind] = (JTList *)calloc((size_t)m->nlist[kind], sizeof(JTList)))) { m->nlist[kind] = 0; return; }
    m->table[kind] = o;
    for (l = 0; l < m->nlist[kind]; l++) {
        JTList *li = &m->list[kind][l];
        const uint32_t at = kind == JT_FALL ? o + FALL * l + 4 : o + 8 * l;
        li->off = li->at = kind == JT_EXIT ? o : jmf_u32(b + at);
        li->n0 = kind == JT_EXIT ? (int)c : (int)jmf_u32(b + at + 4);
        if (li->n0 < 0 || li->n0 > 100000 || read_list(m, kind, l, b, n)) {
            m->nlist[kind] = 0; m->now->n = n0; m->now->np = np0;
            return;
        }
        li->now = li->n0;
    }
}

static float *pts(const JTSet *s, int i) { return s->p + 3 * (size_t)s->t[i].at; }

/* ---- which are alike ---- */

static int rec_same(const JThing *a, const JThing *b)
{
    if (a->kind == JT_CAR) return !memcmp(a->rec + 12, b->rec + 12, CAR - 12);
    return a->kind != JT_WALKER || (!memcmp(a->rec, b->rec, 3) && !memcmp(a->rec + 8, b->rec + 8, 12));
}

/* the same things in the same places, whichever lists they're in */
static int like(const JTSet *a, int i, const JTSet *b, int j)
{
    const float *p = pts(a, i), *q = pts(b, j);
    int k;
    if (a->t[i].kind != b->t[j].kind || a->t[i].n != b->t[j].n || !rec_same(&a->t[i], &b->t[j])) return 0;
    for (k = 0; k < 3 * a->t[i].n; k++) if (!(fabsf(p[k] - q[k]) < 0.1f)) return 0;
    return 1;
}

int jthing_mission_add(JThings *c, int no, int group, const uint8_t *b, size_t n)
{
    JTMis m, *nm = (JTMis *)realloc(c->mis, sizeof m * (size_t)(c->nmis + 1));
    int k;
    if (!nm) return -1;
    c->mis = nm;
    memset(&m, 0, sizeof m);
    m.no = no; m.group = group;
    m.cars = -1;
    m.path = (uint32_t *)malloc(sizeof(uint32_t) * (n / WALKER + 1));
    if (!m.path || !(m.now = set_new())) { free(m.path); return -1; }
    if (n >= 0x220) {
        const uint32_t fo = jmf_u32(b + 52), fc = jmf_u32(b + 56);
        uint32_t i;
        for (k = 0; k < JT_KINDS; k++) read_kind(&m, k, b, n);
        for (i = 0; fo && fits(n, fo, fc, 32) && i < fc && m.cars < 0; i++) if (jmf_u32(b + fo + 32 * i) == 7) m.cars = (int)jmf_u32(b + fo + 32 * i + 4) - 1;     /* what it loads: 7 a CarObj */
        script(&m, b, n);
    }
    m.was = m.now;
    m.was->ref++;
    c->mis[c->nmis++] = m;
    return 0;
}

void jthing_stage(JThings *c, int no, int stage)
{
    int *ns = (int *)realloc(c->stage, sizeof(int) * 2 * (size_t)(c->nstage + 1));
    if (!ns) return;
    c->stage = ns;
    ns[2 * c->nstage] = no; ns[2 * c->nstage++ + 1] = stage;
}

void jthing_free(JThings *c)
{
    int i, k;
    for (i = 0; i < c->nmis; i++) {
        for (k = 0; k < JT_KINDS; k++) free(c->mis[i].list[k]);
        free(c->mis[i].path); free(c->mis[i].use);
        set_free(c->mis[i].now); set_free(c->mis[i].was);
    }
    free(c->mis); free(c->stage);
    memset(c, 0, sizeof *c);
}

/* ---- what they are ---- */

int jthing_count(const JThings *c, int mi, int kind)
{
    const JTSet *s = c->mis[mi].now;
    int i, n = 0;
    for (i = 0; i < s->n; i++) n += s->t[i].kind == kind;
    return n;
}

float *jthing_points(const JThings *c, int mi, int i) { return pts(c->mis[mi].now, i); }

static void middle(const JTSet *s, int i, float out[3])
{
    const float *p = pts(s, i);
    int k, j;
    for (k = 0; k < 3; k++) {
        out[k] = 0;
        for (j = 0; j < s->t[i].n; j++) out[k] += p[3 * j + k] / (float)s->t[i].n;
    }
}
void jthing_middle(const JThings *c, int mi, int i, float out[3]) { middle(c->mis[mi].now, i, out); }

int jthing_exit_use(const JThings *c, int mi, int i, int k, char *out, size_t n)
{
    const JTMis *m = &c->mis[mi];
    const int no = m->now->t[i].id;
    int u, v, y = 0;
    if (!(m->out[JT_EXIT] >> (no & 31) & 1) || no > 31) { if (!k) snprintf(out, n, "Not used in this mission"); return !k; }
    for (u = 0; u < m->nuse; u++) {
        if (m->use[u].spot != no || y++ != k) continue;
        switch (m->use[u].what) {
        case U_LEAVE:
            for (v = 0; v < c->nstage && c->stage[2 * v] != m->use[u].a; v++) ;
            if (v < c->nstage && c->stage[2 * v + 1]) snprintf(out, n, "Leaves to Stg%02d", c->stage[2 * v + 1]);
            else snprintf(out, n, v < c->nstage ? "Leaves to the Garage" : "Leaves the stage");
            break;
        case U_BACK: snprintf(out, n, "Turns you back"); break;
        default: snprintf(out, n, "Starts something in the script"); break;
        }
        return 1;
    }
    if (!y && !k) { snprintf(out, n, "No use of it found"); return 1; }
    return 0;
}

void jthing_exit_way(const JThings *c, int mi, int i, float o[3])
{
    const float *p = jthing_points(c, mi, i);
    float a[3], b[3], l;
    int k;
    for (k = 0; k < 3; k++) { a[k] = p[3 + k] - p[k]; b[k] = p[6 + k] - p[k]; }
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
    l = sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
    for (k = 0; k < 3; k++) o[k] = l > 1e-6f ? o[k] / l : 0;
}

/* ---- the changes ---- */

int jthing_move(JThings *c, int mi, int i, int pt, const float d[3])
{
    JTSet *s = own(&c->mis[mi]);
    float *p;
    int j, k;
    if (!s) return -1;
    p = pts(s, i);
    for (j = 0; j < s->t[i].n; j++) if (pt < 0 || j == pt) for (k = 0; k < 3; k++) p[3 * j + k] += d[k];
    return 0;
}

static int wrap(float a) { return (((int)lroundf(a) + 0x8000) & 0xFFFF) - 0x8000; }
static int near_half(int a) { a &= 0xFFFF; return a > 0x8000 - 300 && a < 0x8000 + 300; }

/* a record's angles (at `at`): the way it faces, in degrees. One turned half round on both other axes is the same as one the other way */
static float facing(const uint8_t *r, int at)
{
    int y = (int)jmf_u32(r + at + 4);
    if (near_half((int)jmf_u32(r + at + 8))) y = 0x8000 - y;
    return (float)wrap((float)(y % 65536)) * 360 / 65536;
}

float jthing_dir(const JThings *c, int mi, int i)
{
    const JThing *t = &c->mis[mi].now->t[i];
    return t->kind == JT_CAR ? facing(t->rec, 12) : t->kind == JT_WALKER ? facing(t->rec, 8) : 0;
}

static void face(uint8_t *r, int at, float deg)
{
    int x = (int)jmf_u32(r + at), z = (int)jmf_u32(r + at + 8);
    if (near_half(z)) {                         /* the same, said the plain way */
        jmf_w32(r + at, (uint32_t)wrap((float)(x % 65536) + 0x8000));
        jmf_w32(r + at + 8, (uint32_t)wrap((float)(z % 65536) + 0x8000));
    }
    jmf_w32(r + at + 4, (uint32_t)wrap(deg * 65536 / 360));
}

int jthing_turn(JThings *c, int mi, int i, float deg)
{
    JTSet *s = own(&c->mis[mi]);
    const float a = deg * PI / 180, ca = cosf(a), sa = sinf(a);
    float mid[3], *p;
    int j;
    if (!s) return -1;
    if (s->t[i].kind == JT_CAR) { face(s->t[i].rec, 12, jthing_dir(c, mi, i) + deg); return 0; }
    if (s->t[i].kind == JT_WALKER) face(s->t[i].rec, 8, jthing_dir(c, mi, i) + deg);
    middle(s, i, mid);
    p = pts(s, i);
    for (j = 0; j < s->t[i].n && s->t[i].n > 1; j++) {
        const float x = p[3 * j] - mid[0], z = p[3 * j + 2] - mid[2];
        p[3 * j] = mid[0] + x * ca + z * sa;
        p[3 * j + 2] = mid[2] + z * ca - x * sa;
    }
    return 0;
}

float jthing_side(const JThings *c, int mi, int i, int side)
{
    const float *p = jthing_points(c, mi, i), *q = p + (side ? 9 : 3);
    return sqrtf((q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]));
}

/* stretched from the middle along that side */
int jthing_size(JThings *c, int mi, int i, int side, float len)
{
    JTSet *s = own(&c->mis[mi]);
    const float l = jthing_side(c, mi, i, side);
    float mid[3], d[3], *p;
    int j, k;
    if (!s || l < 1e-3f) return -1;
    middle(s, i, mid);
    p = pts(s, i);
    for (k = 0; k < 3; k++) d[k] = (p[(side ? 9 : 3) + k] - p[k]) / l;
    for (j = 0; j < 4; j++) {
        const float at = (p[3 * j] - mid[0]) * d[0] + (p[3 * j + 1] - mid[1]) * d[1] + (p[3 * j + 2] - mid[2]) * d[2];
        for (k = 0; k < 3; k++) p[3 * j + k] += d[k] * at * (len / l - 1);
    }
    return 0;
}

int jthing_slope(JThings *c, int mi, int i, const float up[3])
{
    JTSet *s = own(&c->mis[mi]);
    const float dir = jthing_dir(c, mi, i), a = dir * PI / 180;
    uint8_t *r;
    if (!s) return -1;
    if (up[1] < 0.3f) return 0;
    r = s->t[i].rec;
    jmf_w32(r + 12, (uint32_t)wrap(atanf((up[0] * sinf(a) + up[2] * cosf(a)) / up[1]) * 32768 / PI));   /* nose up is less than 0 */
    jmf_w32(r + 16, (uint32_t)wrap(dir * 65536 / 360));
    jmf_w32(r + 20, 0);
    return 0;
}

int jthing_type(const JThings *c, int mi, int i, int which)
{
    const JThing *t = &c->mis[mi].now->t[i];
    return t->kind == JT_CAR ? (int)jmf_u32(t->rec + 36) & 1023 : t->rec[which ? 1 : 0];
}

int jthing_car_file(const JThings *c, int mi, int i) { return (int)(jmf_u32(c->mis[mi].now->t[i].rec + 36) >> 10); }

int jthing_set_type(JThings *c, int mi, int i, int which, int v)
{
    JTSet *s = own(&c->mis[mi]);
    if (!s) return -1;
    if (s->t[i].kind == JT_CAR) jmf_w32(s->t[i].rec + 36, (jmf_u32(s->t[i].rec + 36) & ~1023u) | (uint32_t)v);     /* above: which cars' file */
    else s->t[i].rec[which ? 1 : 0] = (uint8_t)v;
    return 0;
}

int jthing_copy(JThings *c, int mi, int i)
{
    JTSet *s = own(&c->mis[mi]);
    JThing t;
    if (!s || s->t[i].kind == JT_EXIT || set_room(s, 1, s->t[i].n)) return -1;
    t = s->t[i];
    t.id = JT_NEW + c->next++;
    return set_add(s, &t, pts(s, i)) ? -1 : s->n - 1;
}

int jthing_make(JThings *c, int mi, int kind, const float p[3])
{
    JTMis *m = &c->mis[mi];
    JTSet *s;
    JThing t;
    int l, i, best = -1, bn = -1, like = -1;
    for (l = 0; l < m->nlist[kind] && l < 32; l++)      /* the longest it puts out */
        if ((m->out[kind] >> l & 1) && m->list[kind][l].n0 > bn && (kind != JT_WALKER || m->list[kind][l].end)) { best = l; bn = m->list[kind][l].n0; }
    if (best < 0 || !(s = own(m))) return -1;
    memset(&t, 0, sizeof t);
    t.kind = kind; t.list = best; t.n = 1; t.id = JT_NEW + c->next++;
    if (kind == JT_CAR) {
        for (i = 0; i < m->was->n && like < 0; i++) if (m->was->t[i].kind == kind && m->was->t[i].list == best) like = i;
        if (like < 0 && m->cars < 0) return -1;
        if (like >= 0) memcpy(t.rec, m->was->t[like].rec, CAR);        /* its cars' file and size */
        else {                                          /* m59: none there: as all the game's are */
            for (i = 24; i < 36; i += 4) jmf_w32(t.rec + i, 0x3F800000);
            jmf_w32(t.rec + 36, (uint32_t)m->cars << 10); jmf_w32(t.rec + 40, 10);
        }
        jmf_w32(t.rec + 12, 0); jmf_w32(t.rec + 16, 0); jmf_w32(t.rec + 20, 0);
    } else { t.rec[0] = 0; t.rec[1] = 6; }              /* somebody standing */
    return set_add(s, &t, p) ? -1 : s->n - 1;
}

int jthing_del(JThings *c, int mi, int i)
{
    JTSet *s = own(&c->mis[mi]);
    if (!s || s->t[i].kind == JT_EXIT) return -1;
    memmove(s->t + i, s->t + i + 1, sizeof *s->t * (size_t)(s->n - i - 1));
    s->n--;
    return 0;
}

int jthing_point_add(JThings *c, int mi, int i, int pt)
{
    JTSet *s = own(&c->mis[mi]);
    JThing t;
    float *p;
    int k;
    if (!s || s->t[i].kind != JT_WALKER || s->t[i].n >= 250 || set_room(s, 0, s->t[i].n + 1)) return -1;
    t = s->t[i];
    if (pt < 0 || pt >= t.n) pt = t.n - 1;
    p = s->p + 3 * s->np;
    memcpy(p, pts(s, i), sizeof(float) * 3 * (size_t)(pt + 1));
    memcpy(p + 3 * (pt + 2), pts(s, i) + 3 * (pt + 1), sizeof(float) * 3 * (size_t)(t.n - pt - 1));
    for (k = 0; k < 3; k++)                     /* half way to the next, or on from the last */
        p[3 * (pt + 1) + k] = pt + 1 < t.n ? (p[3 * pt + k] + p[3 * (pt + 2) + k]) / 2 : t.n > 1 ? 2 * p[3 * pt + k] - p[3 * (pt - 1) + k] : p[3 * pt + k];
    if (t.n == 1) {                             /* somebody who stood: off the way they faced, walking */
        const float a = jthing_dir(c, mi, i) * PI / 180;
        p[3] += 20 * sinf(a); p[5] += 20 * cosf(a);
        s->t[i].rec[1] = 0;
    }
    s->t[i].at = s->np;
    s->t[i].n++;
    s->np += t.n + 1;
    return pt + 1;
}

int jthing_point_del(JThings *c, int mi, int i, int pt)
{
    JTSet *s = own(&c->mis[mi]);
    float *p;
    if (!s || s->t[i].kind != JT_WALKER || s->t[i].n < 2 || pt < 0 || pt >= s->t[i].n) return -1;
    p = pts(s, i);
    memmove(p + 3 * pt, p + 3 * (pt + 1), sizeof(float) * 3 * (size_t)(s->t[i].n - pt - 1));
    if (--s->t[i].n == 1) s->t[i].rec[1] = 6;   /* left standing */
    return 0;
}

/* ---- undo ---- */

typedef struct { int n; JTSet *s[1]; } State;

void *jthing_state(JThings *c)
{
    State *st = (State *)malloc(sizeof *st + sizeof(JTSet *) * (size_t)c->nmis);
    int i;
    if (!st) return NULL;
    st->n = c->nmis;
    for (i = 0; i < c->nmis; i++) { st->s[i] = c->mis[i].now; st->s[i]->ref++; }
    return st;
}

void jthing_set_state(JThings *c, const void *state)
{
    const State *st = (const State *)state;
    int i;
    for (i = 0; i < c->nmis && i < st->n; i++) { st->s[i]->ref++; set_free(c->mis[i].now); c->mis[i].now = st->s[i]; }
}

void jthing_state_free(void *state)
{
    State *st = (State *)state;
    int i;
    for (i = 0; st && i < st->n; i++) set_free(st->s[i]);
    free(st);
}

/* ---- the other missions ---- */

static int find(const JTSet *a, int i, const JTSet *b)       /* the one like it; of several the same, the one in its place in the list */
{
    int k, first = -1;
    for (k = 0; k < b->n; k++) if (like(a, i, b, k)) { if (b->t[k].list == a->t[i].list && b->t[k].id == a->t[i].id) return k; if (first < 0) first = k; }
    return first;
}

int jthing_find(const JThings *c, int mi, int i, int m)
{
    return m == mi ? i : find(c->mis[mi].now, i, c->mis[m].now);
}

static int by_id(const JTSet *s, const JThing *t)
{
    int k;
    for (k = 0; k < s->n && (s->t[k].kind != t->kind || s->t[k].list != t->list || s->t[k].id != t->id); k++) ;
    return k < s->n ? k : -1;
}

/* m's list for a new one like now's i: the one that has what the list i is in had; -1 none */
static int list_there(const JTSet *was, const JThing *t, const JTMis *m)
{
    int i, k;
    for (i = 0; i < was->n; i++) if (was->t[i].kind == t->kind && was->t[i].list == t->list && (k = find(was, i, m->now)) >= 0) return m->now->t[k].list;
    return t->list < m->nlist[t->kind] && t->list < 32 && (m->out[t->kind] >> t->list & 1) ? t->list : -1;     /* an empty one */
}

int jthing_spread(JThings *c, int mi, const void *before)
{
    const State *st = (const State *)before;
    JTSet *now = c->mis[mi].now, *was;
    int m, i, k, done = 1;
    now->ref++;
    jthing_set_state(c, before);
    set_free(c->mis[mi].now); c->mis[mi].now = now;     /* the others as they were: the last of a run of changes counts */
    was = st->s[mi];
    for (m = 0; m < c->nmis; m++) {
        int hit = 0;
        if (m == mi || c->mis[m].group != c->mis[mi].group) continue;
        for (i = 0; i < was->n; i++) {          /* changed, or taken out */
            const int n = by_id(now, &was->t[i]);
            JTSet *s;
            if ((n >= 0 && like(was, i, now, n)) || (k = find(was, i, c->mis[m].now)) < 0 || !(s = own(&c->mis[m]))) continue;
            hit = 1;
            if (n < 0) { memmove(s->t + k, s->t + k + 1, sizeof *s->t * (size_t)(s->n - k - 1)); s->n--; continue; }
            if (set_room(s, 0, now->t[n].n)) continue;
            memcpy(s->p + 3 * s->np, pts(now, n), sizeof(float) * 3 * (size_t)now->t[n].n);
            s->t[k].at = s->np; s->t[k].n = now->t[n].n;
            s->np += now->t[n].n;
            memcpy(s->t[k].rec, now->t[n].rec, sizeof s->t[k].rec);
        }
        for (i = 0; i < now->n; i++) {          /* added */
            JThing t = now->t[i];
            JTSet *s;
            if (by_id(was, &t) >= 0 || find(now, i, c->mis[m].now) >= 0 || (t.list = list_there(was, &t, &c->mis[m])) < 0 || !(s = own(&c->mis[m]))) continue;
            t.id = JT_NEW + c->next++;
            hit |= !set_add(s, &t, pts(now, i));
        }
        done += hit;
    }
    return done;
}

/* ---- writing ---- */

/* where a walker's points were read and how many they were; 0 it's a new one */
static uint32_t path_was(const JTMis *m, int l, int id, int *n)
{
    int k, at = id;
    if (id >= m->list[JT_WALKER][l].n0) return 0;
    for (k = 0; k < l; k++) at += m->list[JT_WALKER][k].n0;
    for (k = 0; k < m->was->n; k++) if (m->was->t[k].kind == JT_WALKER) break;
    *n = m->was->t[k + at].n;
    return m->path[at];
}

static int write_list(const JTMis *m, int kind, int l, JMFile *f)
{
    JTList *li = &m->list[kind][l];
    const uint32_t size = kind == JT_WALKER ? WALKER : QUAD;
    const JTSet *s = m->now;
    uint32_t at = li->off;
    int i, k, n = 0;
    for (i = 0; i < s->n; i++) n += s->t[i].kind == kind && s->t[i].list == l;
    li->nnext = n;
    li->next = at;
    if (kind == JT_EXIT && n != li->n0) return -1;
    if (n > li->n0 && !(li->next = at = jmf_tail(f, size * (size_t)(n + (kind == JT_WALKER))))) return -1;
    if (!n && !li->n0) return 0;
    for (i = 0; i < s->n; i++) {
        const JThing *t = &s->t[i];
        uint32_t to = at;
        if (t->kind != kind || t->list != l) continue;
        if (kind >= JT_CAR) memcpy(f->b + at, t->rec, size);
        if (kind == JT_WALKER) {
            int had = 0;
            to = path_was(m, l, t->id, &had);
            if ((!to || t->n > had) && !(to = jmf_tail(f, 12 * (size_t)t->n))) return -1;
            f->b[at + 3] = (uint8_t)t->n;
            jmf_w32(f->b + at + 4, to);
        }
        for (k = 0; k < 3 * t->n; k++) wf32(f->b + to + 4 * k, pts(s, i)[k]);
        at += size;
    }
    if (kind == JT_WALKER) { memset(f->b + at, 0, WALKER); f->b[at] = 0xFF; }
    return 0;
}

int jthing_write(JThings *c, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    JTMis *m = &c->mis[mi];
    int k, l;
    for (k = 0; k < JT_KINDS; k++) {
        if (!m->nlist[k]) continue;
        if (n < 0x220 || jmf_u32(was + s_block[k]) != m->table[k]
            || (int)jmf_u32(was + s_block[k] + 4) != (k == JT_EXIT ? m->list[k][0].n0 : m->nlist[k])) return -1;
        for (l = 0; l < m->nlist[k]; l++) {
            JTList *li = &m->list[k][l];
            const uint32_t e = m->table[k] + (k == JT_FALL ? FALL * (uint32_t)l + 4 : 8 * (uint32_t)l);
            if (k != JT_EXIT && (!fits(n, e, 1, 8) || jmf_u32(was + e) != li->at || (int)jmf_u32(was + e + 4) != li->now + li->end)) return -1;
            if (write_list(m, k, l, f)) return -1;
            if (k == JT_EXIT) continue;
            jmf_w32(f->b + e, li->next);
            jmf_w32(f->b + e + 4, (uint32_t)(li->nnext + li->end));
        }
    }
    return 0;
}

void jthing_written(JThings *c, int mi)
{
    JTMis *m = &c->mis[mi];
    int k, l;
    for (k = 0; k < JT_KINDS; k++) for (l = 0; l < m->nlist[k]; l++) { m->list[k][l].at = m->list[k][l].next; m->list[k][l].now = m->list[k][l].nnext; }
}
