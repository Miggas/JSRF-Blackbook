/* m42: a stage's graffiti: see jgraf.h */
#include "jgraf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LISTS   0x44        /* the header's block 2, and the script's four */
#define SCRIPT  0x174
#define ENTRY   12
#define RECORD  0xB8
#define COMMAND 84
#define MARK    0xA8
#define OUTLINE 0x50
#define PAINTS  0x21C       /* how many the game reads from the .dat */
#define TAGS    80          /* the save's room for a stage's; the first 3 aren't counted */

const char *const jg_type[6] = { "SS", "S", "M", "L", "XL", "Graffiti stop" };

#define u32 jmf_u32
#define w32 jmf_w32
static float f32(const uint8_t *b) { uint32_t v = u32(b); float f; memcpy(&f, &v, 4); return f; }
static int fits(size_t n, uint32_t off, uint32_t cnt, uint32_t size) { return cnt < 100000 && (size_t)off + (size_t)cnt * size <= n; }

/* m46: where a record's places are in its file, in order: its box (6 points, 6 normals) and arrow; its marks
 * (each a box, its place, the camera's); its outline (5 points, a normal); its second box; its matrix. Their
 * number, 0 when they aren't in the file; floats: how many in all */
struct Places { uint32_t off, n; };
static int places(const uint8_t *b, size_t n, uint32_t rec, struct Places at[5], int *floats)
{
    static const int size[3] = { 18, 36, 16 };
    uint32_t marks;
    int k, q = 0;
    if (!rec || !fits(n, rec, 1, RECORD)) return 0;
    marks = u32(b + rec + 0xA0);
    if (marks > 10) return 0;
    at[q].off = rec; at[q++].n = 39;
    if (marks) { at[q].off = u32(b + rec + 0x9C); at[q++].n = 42 * marks; }
    for (k = 0; k < 3; k++) {
        uint32_t o = u32(b + rec + 0xAC + 4 * k);
        if (o) { at[q].off = o; at[q++].n = (uint32_t)size[k]; }
    }
    for (*floats = k = 0; k < q; k++) {
        if (!fits(n, at[k].off, at[k].n, 4)) return 0;
        *floats += (int)at[k].n;
    }
    return q;
}

static int has_of(const uint8_t *r) { return (u32(r + 0xAC) != 0) | (u32(r + 0xB0) != 0) << 1 | (u32(r + 0xB4) != 0) << 2; }

/* the graffiti of a record (b + rec): the one already known, or a new one */
static int tag_of(JGraf *g, const uint8_t *b, size_t n, uint32_t rec, int id)
{
    const uint8_t *r = b + rec;
    struct Places at[5];
    JTag t, *nt;
    int i, k, q, np;
    uint32_t j;
    memset(&t, 0, sizeof t);
    t.id = id; t.set = -1;
    for (k = 0; k < 3; k++) t.p[k] = f32(r + 0x90 + 4 * k);
    t.marks = (int)u32(r + 0xA0);
    t.type = (int)u32(r + 0xA4);
    t.dat = (int)u32(r + 0xA8);
    if (t.type < 0 || t.type > 5 || !(np = places(b, n, rec, at, &t.ngeo))) return -1;
    t.has = (uint8_t)has_of(r);
    t.geo = (float *)malloc(sizeof(float) * (size_t)t.ngeo);
    if (!t.geo) return -1;
    for (i = k = 0; k < np; k++) for (j = 0; j < at[k].n; j++) t.geo[i++] = f32(b + at[k].off + 4 * j);
    for (i = 0; i < g->ntag; i++) {
        const JTag *o = &g->tag[i];
        for (q = o->id == t.id && o->type == t.type && o->dat == t.dat && o->ngeo == t.ngeo && o->has == t.has, k = 0; q && k < t.ngeo; k++)
            q = !memcmp(&o->geo[k], &t.geo[k], 4);
        if (q) { free(t.geo); return i; }
    }
    nt = (JTag *)realloc(g->tag, sizeof t * (size_t)(g->ntag + 1));
    if (!nt) { free(t.geo); return -1; }
    g->tag = nt;
    g->tag[g->ntag] = t;
    return g->ntag++;
}

int jg_same(const JGraf *g, int a, int b)
{
    const JTag *p = &g->tag[a], *q = &g->tag[b];
    return a == b || (p->set == q->set && p->id == q->id && p->dat == q->dat);
}

/* what the script asks for: graffiti sprayed (command 7: so many; 8: all), and the lists it brings out: 132 to be
 * sprayed, 133 shown alone (the game's Tag::Exec0Default: never active), 134 as Graffiti Wars has them */
static void script_read(JGMission *m, const uint8_t *b, size_t n)
{
    int k;
    uint32_t i, spray = 0;
    for (k = 0; k < 4; k++) {
        uint32_t o = u32(b + SCRIPT + 8 * k), c = u32(b + SCRIPT + 4 + 8 * k);
        if (!o || !fits(n, o, c, COMMAND)) continue;
        for (i = 0; i < c; i++) {
            const uint8_t *q = b + o + COMMAND * i;
            uint32_t op = u32(q + 16), a = u32(q + 20);
            if (k == 1 && (op == 7 || op == 8)) {
                int want = op == 7 ? (int)u32(q + 24) : 1;
                if (want < 1) want = 1;
                if (want > m->need) m->need = want;
            } else if (k != 1 && op >= 132 && op <= 134 && a < 32) {
                m->spawned |= 1u << a;
                if (op != 133) spray |= 1u << a;
            }
        }
    }
    m->locked = m->spawned & ~spray;
}

static void mission_free(JGMission *m)
{
    free(m->list); free(m->ent); free(m->dat0);
}

/* m46: the set of a mission none of whose graffiti are where another has them (all of them moved in it, as where
 * there's just one): the one that lists the same ones, by their numbers in the save; -1 none */
static int set_like(const JGraf *g, const JGMission *m)
{
    int s, k, same;
    for (s = 0; s < g->nset; s++) {
        const JGMission *o = &g->mis[g->set[s]];
        if (o->nent != m->nent) continue;
        for (same = 0, k = 0; k < m->nent; k++) {
            const int a = m->ent[k].tag0, b = o->ent[k].tag0;
            if ((a < 0) != (b < 0)) break;
            if (a < 0) continue;
            if (g->tag[a].id < 0 || g->tag[a].id != g->tag[b].id || g->tag[a].dat != g->tag[b].dat) break;
            same++;
        }
        if (k == m->nent && same) return s;
    }
    return -1;
}

int jg_mission_add(JGraf *g, const char *file, int no, const uint8_t *b, size_t n)
{
    JGMission m, *nm;
    uint32_t i, j;
    int k, q;
    if (n < 0x220) return -1;
    memset(&m, 0, sizeof m);
    strncpy(m.file, file, sizeof m.file - 1);
    m.no = no;
    m.npaint = (int)u32(b + PAINTS);
    m.lists = u32(b + LISTS); m.nlist = (int)u32(b + LISTS + 4);
    if (!m.lists || m.nlist < 1 || m.nlist > 1000 || !fits(n, m.lists, (uint32_t)m.nlist, 8)) return -1;
    m.list = (struct JGList *)calloc((size_t)m.nlist, sizeof *m.list);
    if (!m.list) return -1;
    for (i = 0; i < (uint32_t)m.nlist; i++) {
        uint32_t o = u32(b + m.lists + 8 * i), c = u32(b + m.lists + 8 * i + 4);
        struct JGEnt *ne;
        if (c && !fits(n, o, c, ENTRY)) { mission_free(&m); return -1; }
        ne = (struct JGEnt *)realloc(m.ent, sizeof *ne * ((size_t)m.nent + c + 1));
        if (!ne) { mission_free(&m); return -1; }
        m.ent = ne;
        m.list[i].off = m.list[i].at = o; m.list[i].first = m.nent; m.list[i].n = m.list[i].now = (int)c;
        for (j = 0; j < c; j++) {
            struct JGEnt *e = &m.ent[m.nent++];
            uint32_t r;
            memset(e, 0, sizeof *e);
            e->list = (int)i;
            memcpy(e->b, b + o + ENTRY * j, ENTRY);
            r = u32(e->b + 8);
            e->tag = e->filed = e->tag0 = u32(e->b) == 0 ? tag_of(g, b, n, r, (int)u32(e->b + 4)) : -1;
            if (e->tag >= 0) { e->marks0 = u32(b + r + 0x9C); e->nmarks0 = g->tag[e->tag].marks; }
        }
    }
    script_read(&m, b, n);
    /* its set: the one its graffiti are in, or a new one */
    m.set = -1;
    for (k = 0; k < m.nent; k++) if (m.ent[k].tag >= 0 && g->tag[m.ent[k].tag].set >= 0) { m.set = g->tag[m.ent[k].tag].set; break; }
    if (m.set < 0) m.set = set_like(g, &m);
    nm = (JGMission *)realloc(g->mis, sizeof m * (size_t)(g->nmis + 1));
    if (!nm) { mission_free(&m); return -1; }
    g->mis = nm;
    for (q = k = 0; k < m.nent; k++) q += m.ent[k].tag >= 0;
    if (m.set < 0 && (q || (!m.nent && (m.spawned & ~m.locked)))) {        /* m59: or for its first */
        int *ns = (int *)realloc(g->set, sizeof(int) * (size_t)(g->nset + 1));
        if (!ns) { mission_free(&m); return -1; }
        g->set = ns;
        g->set[m.set = g->nset++] = g->nmis;
    }
    for (k = 0; k < m.nent; k++) if (m.ent[k].tag >= 0 && g->tag[m.ent[k].tag].set < 0) g->tag[m.ent[k].tag].set = m.set;
    g->mis[g->nmis++] = m;
    return 0;
}

/* a .dat: records of (number, bytes to the next, type, 0, a matrix) and a model at 0x60 with one mesh,
 * its head at 0x90: 0, where its vertices are, how many, their kind (0x1206), 32, where its indices are, how many */
#define MODEL 0x60
struct Paint { int no; size_t off; uint32_t size, nv, ni; };

/* a model's mesh, n bytes: 0, or -1 one of another kind */
static int mesh_of(const uint8_t *m, uint32_t n, uint32_t *vo, uint32_t *nv, uint32_t *io, uint32_t *ni)
{
    if (n < 0xB0) return -1;
    *vo = u32(m + 0x94); *nv = u32(m + 0x98); *io = u32(m + 0xA4); *ni = u32(m + 0xA8);
    return u32(m + 0x9C) != 0x1206 || u32(m + 0xA0) != 32 || !*nv || *nv >= 65536 || *ni >= 1000000
        || (size_t)*vo + 32 * (size_t)*nv > n || (size_t)*io + 2 * (size_t)*ni > n ? -1 : 0;
}

/* the record at *o, and *o past it: 0 read, 1 the file's end; ni 0: a mesh of another kind */
static int paint_next(const uint8_t *b, size_t n, size_t *o, struct Paint *p)
{
    const uint8_t *r = b + *o;
    uint32_t vo, io;
    if (*o + 0x110 > n) return 1;
    p->no = (int)u32(r); p->size = u32(r + 4); p->off = *o;
    if (p->no < 0 || p->size < 0x110 || *o + p->size > n) return 1;
    if (mesh_of(r + MODEL, p->size - MODEL, &vo, &p->nv, &io, &p->ni)) p->ni = 0;
    *o += p->size;
    return 0;
}

void jg_paint_place(JTag *t)
{
    uint32_t vo, nv, io, ni, k;
    int i;
    if (mesh_of(t->model, t->nmodel, &vo, &nv, &io, &ni)) return;
    for (k = 0; k < (uint32_t)t->nv; k++) {
        const uint8_t *q = t->model + io + 2 * k;
        const uint32_t v = (uint32_t)(q[0] | q[1] << 8);
        const uint8_t *s = t->model + vo + 32 * (v < nv ? v : 0);
        const float x = f32(s), y = f32(s + 4), z = f32(s + 8);
        for (i = 0; i < 3; i++) t->paint[3 * k + i] = x * t->mat[i] + y * t->mat[4 + i] + z * t->mat[8 + i] + t->mat[12 + i];
    }
}

const char *jg_paint_file(const JGraf *g, int mi, char *out, size_t n)
{
    size_t l;
    snprintf(out, n, "%s", g->mis[mi].file);
    l = strlen(out);
    if (l > 4) memcpy(out + l - 4, out[l - 1] >= 'A' && out[l - 1] <= 'Z' ? ".DAT" : ".dat", 4);
    return out;
}

int jg_paint_wanted(const JGraf *g, int mi)
{
    const JGMission *m = &g->mis[mi];
    int k;
    for (k = 0; k < m->nent; k++) if (m->ent[k].tag >= 0 && !g->tag[m->ent[k].tag].nv) return 1;
    return 0;
}

int jg_paint_add(JGraf *g, int mi, const uint8_t *b, size_t n)
{
    const JGMission *m = &g->mis[mi];
    struct Paint p;
    size_t o = 0;
    int got = 0, i, k;
    while (!paint_next(b, n, &o, &p)) {
        JTag *t = NULL;
        for (i = 0; i < m->nent && !t; i++)
            if (m->ent[i].tag >= 0 && g->tag[m->ent[i].tag].dat == p.no) t = &g->tag[m->ent[i].tag];
        if (!t || t->nv || p.ni < 3) continue;
        t->nmodel = p.size - MODEL;
        t->model = (uint8_t *)malloc(t->nmodel);
        t->nv = (int)(p.ni - p.ni % 3);
        t->paint = (float *)malloc(sizeof(float) * 3 * (size_t)t->nv);
        if (!t->model || !t->paint) { free(t->model); free(t->paint); t->model = NULL; t->paint = NULL; t->nv = 0; return got; }
        memcpy(t->model, b + p.off + MODEL, t->nmodel);
        for (k = 0; k < 16; k++) t->mat[k] = f32(b + p.off + 0x10 + 4 * k);
        jg_paint_place(t);
        got++;
    }
    return got;
}

/* the missions asked for */
static int first(int m) { return m < 0 ? 0 : m; }
static int last(const JGraf *g, int m) { return m < 0 ? g->nmis : m + 1; }

/* m67: the list it's in now */
static int list_of(const struct JGEnt *e) { return e->into ? e->into - 1 : e->list; }
static int brought(uint32_t lists, int l) { return l < 32 && (lists >> l & 1); }
static int is(const JGraf *g, const struct JGEnt *e, int tag) { return e->tag >= 0 && jg_same(g, e->tag, tag); }

static int in_mission(const JGraf *g, const JGMission *m, int tag)
{
    int k;
    for (k = 0; k < m->nent; k++) if (is(g, &m->ent[k], tag) && !m->ent[k].gone) return 1;
    return 0;
}

int jg_here(const JGraf *g, int m, int tag)
{
    int i, n = 0;
    for (i = first(m); i < last(g, m); i++) n += in_mission(g, &g->mis[i], tag);
    return n;
}

int jg_placed(const JGraf *g, int tag)
{
    int i, k, n = 0;
    for (i = 0; i < g->nmis; i++)
        for (k = 0; k < g->mis[i].nent; k++) if (g->mis[i].ent[k].tag == tag && !g->mis[i].ent[k].gone) { n++; break; }
    return n;
}

int jg_use(const JGraf *g, int mi, int tag)
{
    const JGMission *m = &g->mis[mi];
    int k, best = JG_NOT;
    for (k = 0; k < m->nent; k++) {
        const struct JGEnt *e = &m->ent[k];
        int u;
        if (e->tag != tag || e->gone) continue;
        u = !brought(m->spawned, list_of(e)) ? JG_UNUSED : brought(m->locked, list_of(e)) ? JG_LOCKED : JG_SPRAY;
        if (u > best) best = u;
    }
    return best;
}

int jg_needed(const JGraf *g, int mi, int tag)
{
    int i, k;
    if ((uint32_t)g->tag[tag].id < 3) return -1;        /* the game doesn't count these */
    for (i = first(mi); i < last(g, mi); i++) {
        const JGMission *m = &g->mis[i];
        int left = 0;
        if (!m->need || !in_mission(g, m, tag)) continue;
        for (k = 0; k < m->nent; k++) {
            const struct JGEnt *e = &m->ent[k];
            left += brought(m->spawned, list_of(e)) && e->tag >= 0 && !is(g, e, tag) && !e->gone && (uint32_t)g->tag[e->tag].id >= 3;
        }
        if (left < m->need) return m->no;
    }
    return -1;
}

void jg_remove(JGraf *g, int m, int tag)
{
    int i, k;
    for (i = first(m); i < last(g, m); i++)
        for (k = 0; k < g->mis[i].nent; k++) if (is(g, &g->mis[i].ent[k], tag)) g->mis[i].ent[k].gone = 1;
}

static void tag_free(JTag *t) { free(t->geo); free(t->paint); free(t->model); }

int jg_copy(JGraf *g, int tag)
{
    JTag *nt = (JTag *)realloc(g->tag, sizeof *nt * (size_t)(g->ntag + 1)), *t;
    const JTag *o;
    if (!nt) return -1;
    g->tag = nt;
    t = &g->tag[g->ntag];
    o = &g->tag[tag];
    *t = *o;
    t->moved = 1;
    t->geo = (float *)malloc(sizeof(float) * (size_t)t->ngeo);
    t->paint = (float *)malloc(sizeof(float) * 3 * (size_t)t->nv + 1);
    t->model = (uint8_t *)malloc(t->nmodel + 1);
    if (!t->geo || !t->paint || !t->model) { tag_free(t); return -1; }
    memcpy(t->geo, o->geo, sizeof(float) * (size_t)t->ngeo);
    if (t->nv) memcpy(t->paint, o->paint, sizeof(float) * 3 * (size_t)t->nv);
    if (t->nmodel) memcpy(t->model, o->model, t->nmodel);
    return g->ntag++;
}

void jg_drop_last(JGraf *g) { tag_free(&g->tag[--g->ntag]); }

int jg_was(const JGraf *g, int mi, int tag)
{
    const JGMission *m = &g->mis[mi];
    int k;
    for (k = 0; k < m->nent; k++) if (m->ent[k].tag == tag) return m->ent[k].tag0;
    return -1;
}

void jg_put(JGraf *g, int m, int tag)
{
    int i, k;
    for (i = first(m); i < last(g, m); i++)
        for (k = 0; k < g->mis[i].nent; k++) if (is(g, &g->mis[i].ent[k], tag)) g->mis[i].ent[k].tag = tag;
}

int jg_gone(const JGraf *g, int m)
{
    int i, k, n = 0;
    for (i = first(m); i < last(g, m); i++) for (k = 0; k < g->mis[i].nent; k++) n += g->mis[i].ent[k].gone;
    return n;
}

/* each mission's: how many graffiti it has, then them */
JGWas *jg_state(const JGraf *g)
{
    size_t n = 1;
    int i, k;
    JGWas *st, *o;
    for (i = 0; i < g->nmis; i++) n += (size_t)g->mis[i].nent + 1;
    o = st = (JGWas *)malloc(sizeof *st * n);
    for (i = 0; st && i < g->nmis; i++) {
        o->tag = g->mis[i].nent; o->gone = 0; o->into = 0; o++;
        for (k = 0; k < g->mis[i].nent; k++, o++) { o->tag = g->mis[i].ent[k].tag; o->gone = g->mis[i].ent[k].gone; o->into = g->mis[i].ent[k].into; }
    }
    return st;
}

void jg_set_state(JGraf *g, const JGWas *st)
{
    int i, k;
    for (i = 0; i < g->nmis; i++) {
        g->mis[i].nent = (st++)->tag;           /* m50: those added since, the last ones, go */
        for (k = 0; k < g->mis[i].nent; k++, st++) { g->mis[i].ent[k].tag = st->tag; g->mis[i].ent[k].gone = st->gone; g->mis[i].ent[k].into = st->into; }
    }
}

/* m50: new ones */

int jg_set_size(const JGraf *g, int tag)
{
    int i, n = 0;
    for (i = 0; i < g->nmis; i++) n += g->mis[i].set == g->tag[tag].set;
    return n;
}

int jg_add(JGraf *g, int mi, int list, int tag)
{
    JGMission *m = &g->mis[mi];
    struct JGEnt *ne, *e;
    if (list < 0 || list >= m->nlist) return -1;
    ne = (struct JGEnt *)realloc(m->ent, sizeof *ne * ((size_t)m->nent + 1));
    if (!ne) return -1;
    m->ent = ne;
    e = &m->ent[m->nent++];
    memset(e, 0, sizeof *e);
    e->tag = e->filed = e->tag0 = tag;
    e->list = list;
    e->added = 1;
    return 0;
}

/* m50: m's list for one more: to be sprayed there, and brought out (or shown) in most of the missions; then the longest. -1 none */
static int spray_list(const JGraf *g, const JGMission *m)
{
    int i, k, l, best = -1, bm = 0, bn = 0;
    for (l = 0; l < m->nlist && l < 32; l++) {
        int nm = 0, n = 0;
        if (!brought(m->spawned & ~m->locked, l)) continue;
        for (i = 0; i < g->nmis; i++) nm += g->mis[i].set == m->set && brought(g->mis[i].spawned, l);
        for (k = 0; k < m->nent; k++) n += list_of(&m->ent[k]) == l;
        if (best < 0 || nm > bm || (nm == bm && n > bn)) { best = l; bm = nm; bn = n; }
    }
    return best;
}

/* m66: whether another there has either of its numbers */
static int clash(const JGraf *g, const JGMission *m, int tag)
{
    const JTag *t = &g->tag[tag];
    int k;
    for (k = 0; k < m->nent; k++) {
        const JTag *o = m->ent[k].tag < 0 ? NULL : &g->tag[m->ent[k].tag];
        if (o && !is(g, &m->ent[k], tag) && (o->dat == t->dat || (t->id >= 0 && o->id == t->id))) return 1;
    }
    return 0;
}

int jg_elsewhere(const JGraf *g, int mi, int tag)
{
    int i, k, n = 0;
    if (g->tag[tag].set != g->mis[mi].set || in_mission(g, &g->mis[mi], tag)) return 0;
    for (i = 0; i < g->nmis; i++) for (k = 0; k < g->mis[i].nent; k++) n += g->mis[i].ent[k].tag == tag && !g->mis[i].ent[k].gone;
    for (k = 0; n && k < g->ntag; k++) {                /* of those moved apart, the one most have */
        int q = 0, e;
        if (k == tag || !jg_same(g, k, tag)) continue;
        for (i = 0; i < g->nmis; i++) for (e = 0; e < g->mis[i].nent; e++) q += g->mis[i].ent[e].tag == k && !g->mis[i].ent[e].gone;
        if (q > n || (q == n && k < tag)) return 0;
    }
    return n;
}

int jg_can_have(const JGraf *g, int mi) { return spray_list(g, &g->mis[mi]) >= 0; }

int jg_have(JGraf *g, int mi, int tag, int on)
{
    JGMission *m = &g->mis[mi];
    int k, l, spare = -1, n = 0, best = spray_list(g, m);
    if (best < 0) return -1;
    for (l = 0; l < m->nlist; l++) if (!brought(m->spawned, l) && (spare < 0 || m->list[l].n > m->list[spare].n)) spare = l;
    for (k = 0; k < m->nent; k++) {
        struct JGEnt *e = &m->ent[k];
        if (!is(g, e, tag)) continue;
        n++;
        if (on) {
            e->gone = 0; e->tag = tag;
            if (!brought(m->spawned, list_of(e))) e->into = brought(m->spawned, e->list) ? 0 : best + 1;
        } else if (!brought(m->spawned, e->list)) e->into = 0;      /* back where it was */
        else if (spare >= 0) e->into = spare + 1;
        else e->gone = 1;
    }
    if (!on || n) return 0;
    return clash(g, m, tag) ? -1 : jg_add(g, mi, best, tag);
}

int jg_add_all(JGraf *g, int mi, int tag)
{
    int i, k, list = -1, n = 0;
    for (k = 0; k < g->mis[mi].nent; k++) if (is(g, &g->mis[mi].ent[k], tag)) list = list_of(&g->mis[mi].ent[k]);
    for (i = 0; i < g->nmis; i++) {
        JGMission *m = &g->mis[i];
        if (m->set != g->tag[tag].set || in_mission(g, m, tag)) continue;
        for (k = 0; k < m->nent; k++) if (is(g, &m->ent[k], tag)) break;
        if (k == m->nent && clash(g, m, tag)) continue;
        if (k < m->nent) { m->ent[k].tag = tag; m->ent[k].gone = 0; n++; }     /* it was removed there */
        else {
            const int own = brought(m->spawned, list) ? -1 : spray_list(g, m);     /* m67: one it brings out */
            n += !jg_add(g, i, own < 0 ? list : own, tag);
        }
    }
    return n;
}

/* m59: the first, where there's none to go by: its paint a triangle of no size, with the head all of the game's have */
static int unpainted(JGraf *g)
{
    enum { HEAD = 0xB4, SIZE = HEAD + 3 * 32 + 3 * 2 };
    JTag *nt = (JTag *)realloc(g->tag, sizeof *nt * (size_t)(g->ntag + 1)), t;
    if (!nt) return -1;
    g->tag = nt;
    memset(&t, 0, sizeof t);
    t.model = (uint8_t *)calloc(1, SIZE);
    t.paint = (float *)calloc(9, sizeof(float));
    if (!t.model || !t.paint) { free(t.model); free(t.paint); return -1; }
    w32(t.model, 0x94); w32(t.model + 4, 0x80); w32(t.model + 0x80, 0xFFFFFFFFu);
    w32(t.model + 0x94, HEAD); w32(t.model + 0x98, 3); w32(t.model + 0x9C, 0x1206); w32(t.model + 0xA0, 32);
    w32(t.model + 0xA4, HEAD + 3 * 32); w32(t.model + 0xA8, 3);
    t.nmodel = SIZE; t.nv = 3;
    nt[g->ntag] = t;
    return g->ntag++;
}

int jg_new(JGraf *g, int mi, int type, int *list)
{
    static const int marks[5] = { 1, 1, 3, 6, 10 };
    static const float w[5] = { 8, 10, 26, 48, 96 }, h[5] = { 16, 20, 35, 48, 48 };
    const JGMission *m = &g->mis[mi];
    uint8_t used[TAGS] = { 0 };
    int i, k, best = spray_list(g, m), id = -1, dat = 0, like = -1;
    JTag t, *nt;
    float *q;
    if (best < 0 || m->set < 0) return -1;
    /* its numbers: in the save (none in the sets that aren't kept there), and in the .dat: free in all of the set's missions */
    for (i = 0; i < g->nmis; i++) {
        const JGMission *o = &g->mis[i];
        if (o->set != m->set) continue;
        if (o->npaint > dat) dat = o->npaint;
        for (k = 0; k < o->nent; k++) {
            const JTag *a;
            if (o->ent[k].tag < 0) continue;
            a = &g->tag[o->ent[k].tag];
            if (a->id >= 0) { id = 0; if (a->id < TAGS) used[a->id] = 1; }
            if (a->dat >= dat) dat = a->dat + 1;
            if (like < 0 && a->type < 5 && a->nv) like = o->ent[k].tag;
        }
    }
    if (like < 0 && m->nent) return -3;
    if (!id || like < 0) {                      /* m59: the first of all: kept in the save too */
        for (id = 3; id < TAGS && used[id]; id++) ;
        if (id == TAGS) return -2;
    }
    /* it, upright at 0, 0, 0, with another's paint till its own is cut */
    if ((k = like < 0 ? unpainted(g) : jg_copy(g, like)) < 0) return -4;
    memset(&t, 0, sizeof t);
    t.id = id; t.type = type; t.marks = marks[type]; t.dat = dat; t.set = m->set;
    t.has = 1;
    t.ngeo = 39 + 42 * t.marks + 18;
    t.ss = type ? 0 : h[0];
    t.geo = (float *)calloc((size_t)t.ngeo, sizeof(float));
    if (!t.geo) { jg_drop_last(g); return -4; }
    nt = &g->tag[k];
    t.model = nt->model; t.nmodel = nt->nmodel; t.paint = nt->paint; t.nv = nt->nv;
    free(nt->geo);
    for (i = 0; i < 4; i++) t.mat[5 * i] = 1;
    q = t.geo + 39 + 42 * t.marks;
    for (i = 0; i < 5; i++) q[3 * i] = w[type] * ((float)i / 2 - 1);
    q[17] = 2 * w[type] * h[type];              /* the outline's way: as long as its size is big, as the game's */
    t.spot.at[1] = h[type] / 2; t.spot.at[2] = -5;
    t.spot.n[2] = 1; t.spot.up[1] = 1;
    t.placed = 1;
    *nt = t;
    *list = best;
    return k;
}

/* m46: whether the file has e's graffiti as it was left there: 0, or -1 */
static int as_filed(const JGraf *g, const struct JGEnt *e, const uint8_t *b, size_t n)
{
    const JTag *was = &g->tag[e->filed];
    struct Places at[5];
    const uint32_t rec = u32(e->b + 8);
    int k, i, floats, np = places(b, n, rec, at, &floats);
    uint32_t j;
    if (!np || floats != was->ngeo || has_of(b + rec) != was->has || (int)u32(b + rec + 0xA4) != was->type) return -1;
    for (i = k = 0; k < np; k++)
        for (j = 0; j < at[k].n; j++, i++) {
            uint32_t v;
            memcpy(&v, &was->geo[i], 4);
            if (u32(b + at[k].off + 4 * j) != v) return -1;
        }
    return 0;
}

/* bytes at the end of a file being made */
struct Grow { uint8_t *b; size_t n, cap; };
static uint8_t *grow(struct Grow *g, size_t n)
{
    if (g->n + n > g->cap) {
        const size_t cap = 2 * (g->n + n);
        uint8_t *nb = (uint8_t *)realloc(g->b, cap);
        if (!nb) return NULL;
        g->b = nb; g->cap = cap;
    }
    g->n += n;
    return g->b + g->n - n;
}
/* graffiti t's record at rec: its size, its marks, its places */
static int write_record(const JTag *t, JMFile *f, uint32_t rec, uint32_t marks)
{
    struct Places at[5];
    uint32_t j;
    int k, i, floats, np;
    w32(f->b + rec + 0x9C, marks); w32(f->b + rec + 0xA0, (uint32_t)t->marks); w32(f->b + rec + 0xA4, (uint32_t)t->type);
    np = places(f->b, f->n, rec, at, &floats);
    if (!np || floats != t->ngeo || has_of(f->b + rec) != t->has) return -1;
    for (i = k = 0; k < np; k++)
        for (j = 0; j < at[k].n; j++, i++) {
            uint32_t w;
            memcpy(&w, &t->geo[i], 4);
            w32(f->b + at[k].off + 4 * j, w);
        }
    return 0;
}

static int nadded(const JGMission *m)
{
    int k, n = 0;
    for (k = 0; k < m->nent; k++) n += m->ent[k].added && !m->ent[k].gone;
    return n;
}
static int nmoved(const JGMission *m)               /* of those read */
{
    int k, n = 0;
    for (k = 0; k < m->nent; k++) n += !m->ent[k].added && m->ent[k].tag != m->ent[k].filed;
    return n;
}

int jg_moved(const JGraf *g, int mi) { return nmoved(&g->mis[mi]) || nadded(&g->mis[mi]) || g->mis[mi].addfiled; }

/* t's paint's record: what's before its model, and it */
static int put_paint(struct Grow *f, const JTag *t)
{
    uint8_t *w = grow(f, MODEL + (size_t)t->nmodel);
    uint32_t v;
    int k;
    if (!w) return -1;
    memset(w, 0, MODEL);
    w32(w, (uint32_t)t->dat);
    w32(w + 4, MODEL + t->nmodel);
    w32(w + 8, (uint32_t)t->type);
    w32(w + 0x54, 1);                           /* in all of the game's: the model's kind, or how many */
    for (k = 0; k < 16; k++) { memcpy(&v, &t->mat[k], 4); w32(w + 0x10 + 4 * k, v); }
    memcpy(w + MODEL, t->model, t->nmodel);
    return 0;
}

/* the .dat's sum, to tell whether something else changed it since */
static uint32_t sum_of(const uint8_t *b, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h ^ (uint32_t)n;
}

int jg_write_paint(JGraf *g, int mi, const uint8_t *b, size_t n, uint8_t **out, size_t *outn)
{
    JGMission *m = &g->mis[mi];
    struct Grow f = { NULL, 0, 0 };
    struct Paint p;
    size_t o = 0, from;
    uint32_t nv = 0, ni = 0;
    uint8_t *w;
    int k, done = 0;
    if (!m->dat0) {                                     /* m67: the first time, it's as it was read: always made from that */
        if (!(m->dat0 = (uint8_t *)malloc(n + 1))) return -1;
        memcpy(m->dat0, b, n);
        m->ndat0 = n;
    } else if (sum_of(b, n) != m->datsum) return -1;    /* another than was written */
    m->datnext = m->datsum = sum_of(b, n);
    for (from = 0; !paint_next(m->dat0, m->ndat0, &o, &p); from = o) {
        const struct JGEnt *e = NULL;
        const JTag *was;
        for (k = 0; k < m->nent && !(m->ent[k].added && !m->ent[k].gone && g->tag[m->ent[k].tag].dat == p.no); k++) ;
        if (k < m->nent) continue;                      /* m67: one that was taken out of the mission before, and is back: put below */
        for (k = 0; k < m->nent && !e; k++)
            if (!m->ent[k].added && m->ent[k].tag != m->ent[k].tag0 && g->tag[m->ent[k].tag].dat == p.no) e = &m->ent[k];
        if (!e) {
            if (!(w = grow(&f, p.size))) goto fail;
            memcpy(w, m->dat0 + from, p.size);
            continue;
        }
        was = &g->tag[e->tag0];
        if (was->nmodel != p.size - MODEL || memcmp(was->model, m->dat0 + from + MODEL, was->nmodel)) goto fail;   /* another paint than the one shown */
        if (put_paint(&f, &g->tag[e->tag])) goto fail;
        done++;
    }
    for (k = 0; k < m->nent; k++) done -= !m->ent[k].added && m->ent[k].tag != m->ent[k].tag0;
    if (done) goto fail;
    for (k = 0; k < m->nent; k++) if (m->ent[k].added && !m->ent[k].gone && put_paint(&f, &g->tag[m->ent[k].tag])) goto fail;
    for (o = 0; o < f.n && !paint_next(f.b, f.n, &o, &p); ) { nv += p.nv; ni += p.ni; }
    if (nv >= 0x10000 || ni >= 0x40000) goto fail;      /* the game puts all of a mission's in one buffer */
    if (!(w = grow(&f, m->ndat0 - from + 1))) goto fail;
    memcpy(w, m->dat0 + from, m->ndat0 - from);
    *out = f.b; *outn = f.n - 1;
    m->datnext = sum_of(f.b, *outn);
    return *outn != n || memcmp(f.b, b, n) != 0;
fail:
    free(f.b);
    return -1;
}

/* m50, m67: one that l has now and didn't have when read */
static int comes(const struct JGEnt *e, int l) { return !e->gone && list_of(e) == l && (e->added || e->list != l); }

int jg_write(JGraf *g, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    JGMission *m = &g->mis[mi];
    int l, k, pass, paints = m->npaint;
    if (n < 0x220 || u32(was + LISTS) != m->lists || (int)u32(was + LISTS + 4) != m->nlist || !fits(n, m->lists, (uint32_t)m->nlist, 8)) return -1;
    for (l = 0; l < m->nlist; l++)
        if (u32(was + m->lists + 8 * l) != m->list[l].at || (int)u32(was + m->lists + 8 * l + 4) != m->list[l].now
                || (m->list[l].n && !fits(n, m->list[l].off, (uint32_t)m->list[l].n, ENTRY))) return -1;
    for (k = 0; k < m->nent; k++)
        if (!m->ent[k].added && m->ent[k].tag >= 0 && m->ent[k].tag != m->ent[k].filed && as_filed(g, &m->ent[k], was, n)) return -1;
    for (k = 0; k < m->nent; k++) {                     /* m46: first: an entry's place in the lists may change after it */
        struct JGEnt *e = &m->ent[k];
        const JTag *t = e->tag >= 0 ? &g->tag[e->tag] : NULL;
        uint32_t rec = u32(e->b + 8), marks = e->marks0;
        if (!t || (e->added ? e->gone : e->tag == e->filed && t->marks <= e->nmarks0)) continue;
        if (e->added) {                                 /* m50: a new one, all of it after what the file had */
            uint32_t line;
            if (!(rec = jmf_tail(f, RECORD)) || !(line = jmf_tail(f, OUTLINE))) return -1;
            w32(f->b + rec + 0xA8, (uint32_t)t->dat);
            w32(f->b + rec + 0xAC, line);
            w32(e->b, 0); w32(e->b + 4, (uint32_t)t->id); w32(e->b + 8, rec);
            if (t->dat >= paints) paints = t->dat + 1;
        }
        if (t->marks > e->nmarks0 && !(marks = jmf_tail(f, MARK * (size_t)t->marks))) return -1;     /* m49: more than there was room for: there too */
        if (write_record(t, f, rec, marks)) return -1;
    }
    for (l = 0; l < m->nlist; l++) {
        struct JGList *li = &m->list[l];
        uint32_t at = li->off;
        int now = 0, more = 0;
        for (pass = 0; pass < 2; pass++)
            for (k = 0; k < li->n; k++) {
                const struct JGEnt *e = &m->ent[li->first + k];
                if ((e->gone || list_of(e) != l) != pass) continue;
                memcpy(f->b + at, e->b, ENTRY);
                at += ENTRY;
                now += !pass;
            }
        for (k = 0; k < m->nent; k++) more += comes(&m->ent[k], l);
        li->next = li->off;
        if (more) {                                     /* m50: with the new ones it's longer: a copy, after the rest */
            if (!(at = jmf_tail(f, ENTRY * (size_t)(now + more)))) return -1;
            li->next = at;
            memcpy(f->b + at, f->b + li->off, ENTRY * (size_t)now);
            at += ENTRY * (uint32_t)now;
            for (k = 0; k < m->nent; k++)
                if (comes(&m->ent[k], l)) { memcpy(f->b + at, m->ent[k].b, ENTRY); at += ENTRY; }
        }
        w32(f->b + m->lists + 8 * l, li->next);
        w32(f->b + m->lists + 8 * l + 4, (uint32_t)(now + more));
    }
    w32(f->b + PAINTS, (uint32_t)paints);
    return 0;
}

void jg_written(JGraf *g, int mi)
{
    JGMission *m = &g->mis[mi];
    int l, k;
    for (l = 0; l < m->nlist; l++) { m->list[l].now = 0; m->list[l].at = m->list[l].next; }
    for (k = 0; k < m->nent; k++) {
        m->ent[k].filed = m->ent[k].tag;
        m->list[list_of(&m->ent[k])].now += !m->ent[k].gone;
    }
    m->addfiled = nadded(m) > 0;
    m->datsum = m->datnext;
}

void jg_free(JGraf *g)
{
    int i;
    for (i = 0; i < g->nmis; i++) mission_free(&g->mis[i]);
    for (i = 0; i < g->ntag; i++) tag_free(&g->tag[i]);
    free(g->mis); free(g->tag); free(g->set);
    memset(g, 0, sizeof *g);
}
